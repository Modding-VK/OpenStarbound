#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Star {

// Lends a bounded number of slots to the logical sector threads, one thread at
// a time. A slot keeps its contents between leases.
//
// Compute leases and the commit lease wait in separate queues, each in arrival
// order. The commit lease has a slot of its own, and its holder goes on to take
// the live world lock. So never ask for either lease with that lock held, nor
// for the commit lease while holding a compute lease.
//
// The pool must outlive its leases.
template <typename Slot>
class LogicalTemplatePool {
  enum class LeaseKind { Compute, Commit };

public:
  static constexpr size_t MaximumComputeLeases = 8;

  static size_t computeLeasesFor(size_t processors) {
    return std::clamp<size_t>(processors, 1, MaximumComputeLeases);
  }

  struct Usage {
    size_t computeLeases = 0;
    size_t commitLeases = 0;
    size_t idle = 0;
    size_t waiting = 0;
    size_t commitWaiting = 0;
  };

  class Lease {
  public:
    Lease() = default;
    Lease(Lease&& other) noexcept
      : m_pool(std::exchange(other.m_pool, nullptr)), m_slot(std::move(other.m_slot)), m_kind(other.m_kind) {}
    Lease(Lease const&) = delete;
    Lease& operator=(Lease const&) = delete;
    Lease& operator=(Lease&&) = delete;
    ~Lease() {
      if (m_pool)
        m_pool->giveBack(std::move(m_slot), m_kind);
    }

    explicit operator bool() const {
      return bool(m_slot);
    }
    Slot& operator*() const {
      return *m_slot;
    }

  private:
    friend class LogicalTemplatePool;
    Lease(LogicalTemplatePool* pool, std::unique_ptr<Slot> slot, LeaseKind kind)
      : m_pool(pool), m_slot(std::move(slot)), m_kind(kind) {}

    LogicalTemplatePool* m_pool = nullptr;
    std::unique_ptr<Slot> m_slot;
    LeaseKind m_kind = LeaseKind::Compute;
  };

  // Declared before the acquire paths, which name these types.
  struct Waiter {
    std::condition_variable wake;
    std::unique_ptr<Slot> slot;
    bool done = false;
  };

  class WaiterGuard {
  public:
    WaiterGuard(std::deque<Waiter*>& queue, Waiter& waiter, std::unique_lock<std::mutex>& lock)
      : m_queue(&queue), m_waiter(&waiter), m_lock(&lock) {}
    WaiterGuard(WaiterGuard const&) = delete;
    WaiterGuard& operator=(WaiterGuard const&) = delete;
    ~WaiterGuard() {
      if (!m_waiter)
        return;
      try {
        if (!m_lock->owns_lock())
          m_lock->lock();
      } catch (...) {
        return;
      }
      auto found = std::find(m_queue->begin(), m_queue->end(), m_waiter);
      if (found != m_queue->end())
        m_queue->erase(found);
    }

  private:
    std::deque<Waiter*>* m_queue;
    Waiter* m_waiter;
    std::unique_lock<std::mutex>* m_lock;
  };

  explicit LogicalTemplatePool(size_t computeLeases) : m_computeLimit(std::max<size_t>(computeLeases, 1)) {
    // Giving a slot back must not allocate.
    m_idle.reserve(m_computeLimit + 1);
  }
  LogicalTemplatePool(LogicalTemplatePool const&) = delete;
  LogicalTemplatePool& operator=(LogicalTemplatePool const&) = delete;

  // Waits for a free slot. Returns an empty lease once the pool is closed.
  // A wake with no slot means the limit changed; the waiter asks again.
  Lease acquireCompute() {
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;) {
      if (m_closed)
        return {};
      if (m_computeLeases < m_computeLimit) {
        auto slot = takeSlot();
        ++m_computeLeases;
        return Lease(this, std::move(slot), LeaseKind::Compute);
      }
      Waiter waiter;
      m_waiters.push_back(&waiter);
      // Removes this waiter before the stack object is destroyed, including
      // when wait throws and the lock has already been released.
      WaiterGuard guard(m_waiters, waiter, lock);
      waitUntilDone(waiter, lock);
      if (waiter.slot)
        return Lease(this, std::move(waiter.slot), LeaseKind::Compute);
      if (m_closed)
        return {};
    }
  }

  // A later performanceMode change updates the live limit. Raising wakes
  // waiters so they can take the new slots. Lowering lets leases already
  // held finish; new acquires wait until the held count falls to the limit.
  void setComputeLimit(size_t computeLeases) {
    size_t const limit = std::max<size_t>(computeLeases, 1);
    std::lock_guard<std::mutex> lock(m_mutex);
    if (limit == m_computeLimit)
      return;
    bool const raised = limit > m_computeLimit;
    m_computeLimit = limit;
    m_idle.reserve(m_computeLimit + 1);
    if (raised)
      wakeAndClear(m_waiters);
  }

  // Waits for the reserved slot. Works on a closed pool too: a stage already
  // computed must still commit, and each holder leaves after one commit.
  Lease acquireCommit() {
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;) {
      if (!m_commitLeased) {
        auto slot = takeSlot();
        m_commitLeased = true;
        return Lease(this, std::move(slot), LeaseKind::Commit);
      }
      Waiter waiter;
      m_commitWaiters.push_back(&waiter);
      WaiterGuard guard(m_commitWaiters, waiter, lock);
      waitUntilDone(waiter, lock);
      if (waiter.slot)
        return Lease(this, std::move(waiter.slot), LeaseKind::Commit);
      // close() woke this waiter without a slot. The stage still has to
      // commit, so take the slot if it is free or wait again.
    }
  }

  // Refuses new compute leases and wakes every waiter. A compute waiter
  // leaves with an empty lease. A commit waiter wakes and asks again, so a
  // stage that already computed can still commit.
  void close() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_closed = true;
    wakeAndClear(m_waiters);
    wakeAndClear(m_commitWaiters);
  }

  // Test hook: the next wait throws after the waiter is already queued.
  void failNextWaitForTest() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_failNextWait = true;
  }

  void open() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_closed = false;
  }

  // Frees the slots that are not on loan.
  void releaseIdle() {
    std::vector<std::unique_ptr<Slot>> idle;
    idle.reserve(m_computeLimit + 1);
    std::lock_guard<std::mutex> lock(m_mutex);
    idle.swap(m_idle);
  }

  // Live compute limit. setComputeLimit changes it after construction.
  size_t computeLimit() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_computeLimit;
  }

  Usage usage() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return {m_computeLeases, m_commitLeased ? 1u : 0u, m_idle.size(), m_waiters.size(),
        m_commitWaiters.size()};
  }

private:
  void waitUntilDone(Waiter& waiter, std::unique_lock<std::mutex>& lock) {
    if (m_failNextWait) {
      m_failNextWait = false;
      throw std::runtime_error("logical template wait failed");
    }
    waiter.wake.wait(lock, [&] { return waiter.done; });
  }

  static void wakeAndClear(std::deque<Waiter*>& waiters) {
    for (auto waiter : waiters) {
      waiter->done = true;
      waiter->wake.notify_one();
    }
    waiters.clear();
  }

  std::unique_ptr<Slot> takeSlot() {
    if (m_idle.empty())
      return std::make_unique<Slot>();
    auto slot = std::move(m_idle.back());
    m_idle.pop_back();
    return slot;
  }

  void giveBack(std::unique_ptr<Slot> slot, LeaseKind kind) noexcept {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto& waiters = kind == LeaseKind::Commit ? m_commitWaiters : m_waiters;
    if (!waiters.empty()) {
      // The lease passes on directly. A new arrival cannot overtake the queue.
      auto waiter = waiters.front();
      waiters.pop_front();
      waiter->slot = std::move(slot);
      waiter->done = true;
      waiter->wake.notify_one();
      return;
    }
    if (kind == LeaseKind::Commit)
      m_commitLeased = false;
    else
      --m_computeLeases;
    m_idle.push_back(std::move(slot));
  }

  size_t m_computeLimit;
  mutable std::mutex m_mutex;
  std::vector<std::unique_ptr<Slot>> m_idle;
  std::deque<Waiter*> m_waiters;
  std::deque<Waiter*> m_commitWaiters;
  size_t m_computeLeases = 0;
  bool m_commitLeased = false;
  bool m_closed = false;
  bool m_failNextWait = false;
};

}
