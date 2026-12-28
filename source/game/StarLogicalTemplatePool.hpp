#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace Star {

// Lends a bounded number of slots to the logical sector threads, one thread at
// a time. A slot keeps its contents between leases.
//
// Compute leases wait in arrival order, so never ask for one while holding a
// lock that a lease holder may need. The commit lease has a slot of its own and
// never waits, because the caller holds the live world lock.
//
// The pool must outlive its leases.
template <typename Slot>
class LogicalTemplatePool {
  enum class LeaseKind { Compute, Commit, Overflow };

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

  explicit LogicalTemplatePool(size_t computeLeases) : m_computeLimit(std::max<size_t>(computeLeases, 1)) {
    // Giving a slot back must not allocate.
    m_idle.reserve(m_computeLimit + 1);
  }
  LogicalTemplatePool(LogicalTemplatePool const&) = delete;
  LogicalTemplatePool& operator=(LogicalTemplatePool const&) = delete;

  // Waits for a free slot. Returns an empty lease once the pool is closed.
  Lease acquireCompute() {
    std::unique_lock<std::mutex> lock(m_mutex);
    if (m_closed)
      return {};
    if (m_computeLeases < m_computeLimit) {
      auto slot = takeSlot();
      ++m_computeLeases;
      return Lease(this, std::move(slot), LeaseKind::Compute);
    }
    Waiter waiter;
    m_waiters.push_back(&waiter);
    waiter.wake.wait(lock, [&] { return waiter.done; });
    if (!waiter.slot)
      return {};
    return Lease(this, std::move(waiter.slot), LeaseKind::Compute);
  }

  // Works on a closed pool too: a stage already computed must still commit.
  Lease acquireCommit() {
    std::lock_guard<std::mutex> lock(m_mutex);
    // The live lock serializes commits, so the reserved slot is free here. If
    // that ever changes, exceed the limit for one commit instead of waiting
    // with the live lock held.
    if (m_commitLeased)
      return Lease(this, std::make_unique<Slot>(), LeaseKind::Overflow);
    auto slot = takeSlot();
    m_commitLeased = true;
    return Lease(this, std::move(slot), LeaseKind::Commit);
  }

  // Refuses new compute leases and wakes every waiter with an empty one.
  void close() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_closed = true;
    for (auto waiter : m_waiters) {
      waiter->done = true;
      waiter->wake.notify_one();
    }
    m_waiters.clear();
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

  Usage usage() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return {m_computeLeases, m_commitLeased ? 1u : 0u, m_idle.size(), m_waiters.size()};
  }

private:
  struct Waiter {
    std::condition_variable wake;
    std::unique_ptr<Slot> slot;
    bool done = false;
  };

  std::unique_ptr<Slot> takeSlot() {
    if (m_idle.empty())
      return std::make_unique<Slot>();
    auto slot = std::move(m_idle.back());
    m_idle.pop_back();
    return slot;
  }

  void giveBack(std::unique_ptr<Slot> slot, LeaseKind kind) noexcept {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (kind == LeaseKind::Overflow)
      return;
    if (kind == LeaseKind::Commit) {
      m_commitLeased = false;
    } else if (!m_waiters.empty()) {
      // The lease passes on directly. A new arrival cannot overtake the queue.
      auto waiter = m_waiters.front();
      m_waiters.pop_front();
      waiter->slot = std::move(slot);
      waiter->done = true;
      waiter->wake.notify_one();
      return;
    } else {
      --m_computeLeases;
    }
    m_idle.push_back(std::move(slot));
  }

  size_t const m_computeLimit;
  mutable std::mutex m_mutex;
  std::vector<std::unique_ptr<Slot>> m_idle;
  std::deque<Waiter*> m_waiters;
  size_t m_computeLeases = 0;
  bool m_commitLeased = false;
  bool m_closed = false;
};

}
