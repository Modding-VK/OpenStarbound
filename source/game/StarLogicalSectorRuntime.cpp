#include "StarLogicalSectorRuntime.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

namespace Star {

struct LogicalSectorRuntime::Impl {
  LogicalSectorHost& host;
  mutable std::mutex mutex;
  std::condition_variable wake;
  std::map<std::pair<unsigned, unsigned>, std::thread> threads;
  std::map<std::pair<unsigned, unsigned>, bool> published;
  std::map<std::pair<unsigned, unsigned>, LogicalSectorFact> facts;
  std::atomic<bool> stopping{false};
  std::atomic<bool> paused{true};
  std::atomic<unsigned> busy{0};
  uint64_t epoch = 0;
  float pendingDt = 0.0f;

  explicit Impl(LogicalSectorHost& host) : host(host) {}

  static std::pair<unsigned, unsigned> key(Vec2U const& region) {
    return {region.x(), region.y()};
  }

  void publishFact(LogicalSectorFact const& fact) {
    facts[{fact.sector.x(), fact.sector.y()}] = fact;
  }

  bool neighborsReady(Vec2U const& sector) {
    auto self = facts.find({sector.x(), sector.y()});
    uint8_t selfGeneration = self == facts.end() ? 0 : self->second.generationLevel;
    // BaseTiles does not wait for neighbor generation. Later stages need the
    // previous generation level on the physical 3×3, including the sector.
    if (selfGeneration == 0)
      return true;
    uint8_t required = selfGeneration;
    for (auto const& neighbor : host.adjacentPhysicalSectors(sector)) {
      auto found = facts.find({neighbor.x(), neighbor.y()});
      if (found == facts.end() || found->second.generationLevel < required)
        return false;
      if (found->second.epoch != epoch)
        return false;
    }
    return true;
  }

  void runRegion(Vec2U region) {
    auto sectors = host.physicalSectors(region);
    bool regionPublished = false;
    {
      std::lock_guard<std::mutex> lock(mutex);
      auto found = published.find(key(region));
      regionPublished = found != published.end() && found->second;
    }
    for (auto const& sector : sectors) {
      if (regionPublished)
        host.renewPhysicalSector(sector);
      else
        host.servicePhysicalSectorLifetime(sector, pendingDt);
    }
    if (!regionPublished)
      return;

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(4);
    for (auto const& sector : sectors) {
      if (std::chrono::steady_clock::now() >= deadline)
        break;
      bool ready = false;
      {
        std::lock_guard<std::mutex> lock(mutex);
        ready = neighborsReady(sector);
      }
      if (!ready)
        continue;
      host.advancePhysicalSector(sector);
      auto fact = host.captureFact(sector);
      fact.epoch = epoch;
      std::lock_guard<std::mutex> lock(mutex);
      publishFact(fact);
    }
  }

  void threadMain(Vec2U region) {
    while (!stopping.load()) {
      busy.fetch_add(1);
      try {
        runRegion(region);
      } catch (...) {
      }
      busy.fetch_sub(1);
      std::unique_lock<std::mutex> lock(mutex);
      wake.wait_for(lock, std::chrono::milliseconds(1), [&] { return stopping.load(); });
    }
  }
};

LogicalSectorRuntime::LogicalSectorRuntime(LogicalSectorHost& host)
  : m_impl(new Impl(host)) {}

LogicalSectorRuntime::~LogicalSectorRuntime() {
  stop();
  delete m_impl;
}

void LogicalSectorRuntime::publishLogicalRegions(List<Vec2U> const& regions, uint64_t epoch) {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  m_impl->epoch = epoch;
  for (auto& entry : m_impl->published)
    entry.second = false;
  for (auto const& region : regions) {
    auto regionKey = Impl::key(region);
    m_impl->published[regionKey] = true;
    if (m_impl->threads.find(regionKey) == m_impl->threads.end() && !m_impl->stopping.load()) {
      m_impl->threads.emplace(regionKey, std::thread([this, region] { m_impl->threadMain(region); }));
    }
  }
  m_impl->wake.notify_all();
}

void LogicalSectorRuntime::pause() {
  // The world update serializes live writes with the host lock. Threads finish
  // the current host call and then block on that same lock.
  m_impl->paused.store(true);
}

void LogicalSectorRuntime::resume(float dt) {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  m_impl->pendingDt = dt;
  m_impl->paused.store(false);
  m_impl->wake.notify_all();
}

void LogicalSectorRuntime::stop() {
  if (!m_impl)
    return;
  m_impl->stopping.store(true);
  m_impl->paused.store(false);
  m_impl->wake.notify_all();
  for (auto& entry : m_impl->threads) {
    if (entry.second.joinable())
      entry.second.join();
  }
  m_impl->threads.clear();
}

size_t LogicalSectorRuntime::threadCount() const {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  return m_impl->threads.size();
}

List<Vec2U> LogicalSectorRuntime::publishedRegions() const {
  List<Vec2U> regions;
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  for (auto const& entry : m_impl->published) {
    if (entry.second)
      regions.append(Vec2U(entry.first.first, entry.first.second));
  }
  return regions;
}

MaybeLogicalFact LogicalSectorRuntime::fact(Vec2U const& sector) const {
  MaybeLogicalFact result;
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  auto found = m_impl->facts.find({sector.x(), sector.y()});
  if (found == m_impl->facts.end())
    return result;
  result.present = true;
  result.value = found->second;
  return result;
}

void LogicalSectorRuntime::runRegionPass(Vec2U const& region) {
  m_impl->runRegion(region);
}

}
