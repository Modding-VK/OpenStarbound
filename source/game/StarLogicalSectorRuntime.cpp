#include "StarLogicalSectorRuntime.hpp"
#include "StarException.hpp"
#include "StarLogging.hpp"
#include "StarLogicalGenerationMetrics.hpp"
#include "StarGameTypes.hpp"
#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarSectorQueuePriority.hpp"
#include "StarThread.hpp"
#include "StarTime.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace {
thread_local bool g_logicalRegionThread = false;
}

namespace Star {

struct LogicalSectorRuntime::Impl {
  LogicalSectorHost& host;
  mutable std::mutex mutex;
  std::condition_variable wake;
  uint64_t wakeEpoch = 0;
  struct RegionWorker {
    std::thread thread;
    std::shared_ptr<std::atomic<bool>> done;
  };
  std::vector<RegionWorker> workers;
  std::map<std::pair<unsigned, unsigned>, bool> published;
  std::map<std::pair<unsigned, unsigned>, bool> draining;
  std::map<std::pair<unsigned, unsigned>, bool> claimed;
  Maybe<std::pair<unsigned, unsigned>> scheduleCursor;
  std::map<std::pair<unsigned, unsigned>, LogicalSectorFact> facts;
  std::atomic<bool> stopping{false};
  std::atomic<bool> paused{false};
  std::atomic<bool> failed{false};
  std::atomic<unsigned> lastRegionPassDeadlineMilliseconds{LogicalSectorLegacyRegionPassDeadlineMilliseconds};
  std::atomic<size_t> lastRegionAdvanceCeiling{1};
  std::mutex gateMutex;
  std::condition_variable gateWake;
  size_t gateLimit = 1;
  size_t gateInFlight = 0;
  String failure;
  uint64_t epoch = 0;
  float pendingDt = 0.0f;
  std::function<void(Vec2U const&)> regionExitHook;
  std::function<void(Vec2U const&)> pauseWaitHook;

  explicit Impl(LogicalSectorHost& host) : host(host) {}

  static std::pair<unsigned, unsigned> key(Vec2U const& region) {
    return {region.x(), region.y()};
  }

  void publishFact(LogicalSectorFact const& fact) {
    facts[{fact.sector.x(), fact.sector.y()}] = fact;
  }

  void clearFact(Vec2U const& sector) {
    facts.erase({sector.x(), sector.y()});
  }

  bool regionIsPublished(Vec2U const& region) const {
    auto found = published.find(key(region));
    return found != published.end() && found->second;
  }

  bool neighborsReady(Vec2U const& sector, List<Vec2U> const& adjacent) {
    uint8_t selfGeneration = 0;
    {
      std::lock_guard<std::mutex> lock(mutex);
      auto self = facts.find({sector.x(), sector.y()});
      selfGeneration = self == facts.end() ? 0 : self->second.generationLevel;
    }
    // BaseTiles does not wait for neighbor generation. Later stages need the
    // previous generation level on the physical 3×3, which is the current
    // level of this sector before it advances.
    // Terraforming starts from a complete sector, and its neighbors outside
    // the terraformed zone stay one level below it.
    if (selfGeneration == 0 || selfGeneration > 4)
      return true;
    for (auto const& neighbor : adjacent) {
      // Host mapping may take the live lock. Do not hold the runtime mutex
      // across that call: the world thread publishes while holding the live
      // lock and then takes this mutex.
      auto region = host.logicalRegionForPhysicalSector(neighbor);
      bool neighborPublished = false;
      {
        std::lock_guard<std::mutex> lock(mutex);
        neighborPublished = region && regionIsPublished(*region);
      }
      // Unpublished neighbor: the edge cannot wait for a fact that no thread
      // will publish. A published neighbor that is still behind keeps waiting.
      if (!neighborPublished)
        continue;
      std::lock_guard<std::mutex> lock(mutex);
      auto found = facts.find({neighbor.x(), neighbor.y()});
      if (found == facts.end())
        return false;
      if (found->second.generationLevel < selfGeneration)
        return false;
    }
    return true;
  }

  // Region queue order:
  // 1. With player samples: nearer to the closest player, then the sector
  //    ahead of that player's movement, then generation level, y, x.
  // 2. With no player samples: generation level, then y, then x.
  // The sector under the player is the nearest. The sector ahead of movement
  // beats a sector behind at the same distance. No fixed radius is used.
  List<Vec2U> orderedQueue(List<Vec2U> const& sectors, List<SectorPlayerFocus> const& players, float worldWidth) {
    List<Vec2U> queue = sectors;
    std::stable_sort(queue.begin(), queue.end(), [&](Vec2U const& left, Vec2U const& right) {
      if (!players.empty()) {
        float const sectorSize = static_cast<float>(WorldSectorSize);
        SectorPlayerFocus const* samples = players.empty() ? nullptr : &players[0];
        auto const leftScore = sectorQueueScore(
            sectorCenterCoordinate(left.x(), sectorSize),
            sectorCenterCoordinate(left.y(), sectorSize),
            samples, players.size(), worldWidth);
        auto const rightScore = sectorQueueScore(
            sectorCenterCoordinate(right.x(), sectorSize),
            sectorCenterCoordinate(right.y(), sectorSize),
            samples, players.size(), worldWidth);
        if (leftScore.distance != rightScore.distance || leftScore.ahead != rightScore.ahead)
          return sectorServesPlayerFirst(leftScore, rightScore);
      }
      auto leftFact = facts.find({left.x(), left.y()});
      auto rightFact = facts.find({right.x(), right.y()});
      uint8_t leftLevel = leftFact == facts.end() ? 0 : leftFact->second.generationLevel;
      uint8_t rightLevel = rightFact == facts.end() ? 0 : rightFact->second.generationLevel;
      if (leftLevel != rightLevel)
        return leftLevel < rightLevel;
      if (left.y() != right.y())
        return left.y() < right.y();
      return left.x() < right.x();
    });
    return queue;
  }

  void setGateLimit(size_t limit) {
    std::lock_guard<std::mutex> lock(gateMutex);
    gateLimit = std::max<size_t>(limit, 1);
    gateWake.notify_all();
  }

  // Waits for a generation/load slot. Returns false when the pass deadline
  // or a stop ends the wait. The caller does not hold the runtime mutex.
  bool acquireAdvance(std::chrono::steady_clock::time_point deadline) {
    std::unique_lock<std::mutex> lock(gateMutex);
    while (gateInFlight >= gateLimit) {
      if (stopping.load() || failed.load() || paused.load())
        return false;
      if (gateWake.wait_until(lock, deadline) == std::cv_status::timeout && gateInFlight >= gateLimit)
        return false;
    }
    if (stopping.load() || failed.load())
      return false;
    ++gateInFlight;
    return true;
  }

  void releaseAdvance() {
    std::lock_guard<std::mutex> lock(gateMutex);
    if (gateInFlight > 0)
      --gateInFlight;
    gateWake.notify_all();
  }

  // Returns false when the region thread should exit after drain.
  bool runRegion(Vec2U region) {
    auto sectors = host.physicalSectors(region);
    bool regionPublished = false;
    float dt = 0.0f;
    uint64_t currentEpoch = 0;
    {
      std::lock_guard<std::mutex> lock(mutex);
      auto found = published.find(key(region));
      regionPublished = found != published.end() && found->second;
      dt = pendingDt;
      currentEpoch = epoch;
    }

    for (auto const& sector : sectors) {
      auto fact = host.captureFact(sector);
      bool loaded = host.physicalSectorLoaded(sector);
      fact.epoch = currentEpoch;
      std::lock_guard<std::mutex> lock(mutex);
      if (loaded || fact.generationLevel != 0 || fact.loadLevel != 0)
        publishFact(fact);
      else
        clearFact(sector);
    }

    if (regionPublished) {
      for (auto const& sector : sectors)
        host.renewPhysicalSector(sector);
    } else {
      for (auto const& sector : sectors)
        host.servicePhysicalSectorLifetime(sector, dt);
      bool anyLoaded = false;
      for (auto const& sector : sectors) {
        bool loaded = host.physicalSectorLoaded(sector);
        if (loaded)
          anyLoaded = true;
        else {
          std::lock_guard<std::mutex> lock(mutex);
          clearFact(sector);
        }
      }
      if (!anyLoaded) {
        std::lock_guard<std::mutex> lock(mutex);
        // Published again since this pass began. Leaving now would strand
        // the region, because the publish does not start a worker per region.
        if (regionIsPublished(region))
          return true;
        published[key(region)] = false;
      }
      return anyLoaded;
    }

    List<Vec2U> queue;
    size_t threadCountNow = 0;
    List<SectorPlayerFocus> players;
    host.collectPlayerFocus(players);
    float const worldWidth = host.worldWidthTiles();
    {
      std::lock_guard<std::mutex> lock(mutex);
      queue = orderedQueue(sectors, players, worldWidth);
      threadCountNow = workers.size();
    }
    if (LogicalGenerationMetrics::enabled()) {
      double now = Time::monotonicTime();
      size_t incomplete = 0;
      double oldestAge = 0;
      for (auto const& sector : sectors) {
        auto fact = host.captureFact(sector);
        bool pending = fact.generationLevel != 4;
        if (pending)
          ++incomplete;
        LogicalGenerationMetrics::noteQueue((int)sector.x(), (int)sector.y(), pending, now);
        if (pending)
          oldestAge = std::max(oldestAge, LogicalGenerationMetrics::queuedSectorAge((int)sector.x(), (int)sector.y(), now));
      }
      LogicalGenerationMetrics::noteThreadQueue(region.x(), region.y(), incomplete, oldestAge);
      LogicalGenerationMetrics::noteQueueDepth(incomplete);
      LogicalGenerationMetrics::noteLogicalThreads(threadCountNow);
    }
    // Live performanceMode may change between passes. The next published pass
    // reads the current mode. The worker count is the published set capped by
    // the advance ceiling. Regions above that cap share the workers.
    // The same ceiling limits how many advances generate or load together,
    // including the disk read that happens inside the advance.
    auto const budget = logicalSectorPerformanceBudget(
        host.performanceMode().utf8(), Thread::numberOfProcessors(), host.reservedSystemWorkers());
    lastRegionPassDeadlineMilliseconds.store(budget.regionPassDeadlineMilliseconds);
    size_t advanceCeiling = budget.regionAdvanceCeiling;
    if (size_t const overrideCeiling = host.regionAdvanceCeilingOverride())
      advanceCeiling = overrideCeiling;
    lastRegionAdvanceCeiling.store(advanceCeiling);
    setGateLimit(advanceCeiling);
    auto deadline = std::chrono::steady_clock::now()
        + std::chrono::milliseconds(budget.regionPassDeadlineMilliseconds);
    for (auto const& sector : queue) {
      if (std::chrono::steady_clock::now() >= deadline)
        break;
      auto adjacent = host.adjacentPhysicalSectors(sector);
      bool ready = neighborsReady(sector, adjacent);
      if (!ready) {
        if (LogicalGenerationMetrics::enabled())
          LogicalGenerationMetrics::noteNeighborBlocked((int)sector.x(), (int)sector.y(), Time::monotonicTime());
        continue;
      }
      if (LogicalGenerationMetrics::enabled())
        LogicalGenerationMetrics::noteNeighborReady((int)sector.x(), (int)sector.y(), Time::monotonicTime());
      if (!acquireAdvance(deadline))
        break;
      try {
        host.advancePhysicalSector(sector);
      } catch (...) {
        releaseAdvance();
        throw;
      }
      releaseAdvance();
      auto fact = host.captureFact(sector);
      fact.epoch = currentEpoch;
      std::lock_guard<std::mutex> lock(mutex);
      publishFact(fact);
    }
    return true;
  }

  void noteWakeLocked() {
    ++wakeEpoch;
    wake.notify_all();
  }

  void noteWake() {
    std::lock_guard<std::mutex> lock(mutex);
    noteWakeLocked();
  }

  bool regionAvailableLocked() const {
    for (auto const& entry : published) {
      if (!entry.second)
        continue;
      auto claimedFound = claimed.find(entry.first);
      if (claimedFound == claimed.end() || !claimedFound->second)
        return true;
    }
    for (auto const& entry : draining) {
      if (!entry.second)
        continue;
      auto claimedFound = claimed.find(entry.first);
      if (claimedFound == claimed.end() || !claimedFound->second)
        return true;
    }
    return false;
  }

  bool publishedWorkRemains() {
    if (host.logicalWorkPending())
      return true;
    struct RegionWork {
      Vec2U region;
      bool published = false;
      bool draining = false;
    };
    std::vector<RegionWork> regions;
    {
      std::lock_guard<std::mutex> lock(mutex);
      for (auto const& entry : published) {
        if (!entry.second)
          continue;
        RegionWork work;
        work.region = Vec2U(entry.first.first, entry.first.second);
        work.published = true;
        regions.push_back(work);
      }
      for (auto const& entry : draining) {
        if (!entry.second)
          continue;
        RegionWork work;
        work.region = Vec2U(entry.first.first, entry.first.second);
        work.draining = true;
        regions.push_back(work);
      }
    }
    for (auto const& work : regions) {
      for (auto const& sector : host.physicalSectors(work.region)) {
        if (work.draining && host.physicalSectorLoaded(sector))
          return true;
        if (!work.published)
          continue;
        // A republish after drain leaves the sector unloaded. Some hosts keep
        // the last generation level in the fact, so load level alone can look
        // complete while the sector still has to be loaded again.
        if (!host.physicalSectorLoaded(sector))
          return true;
        auto fact = host.captureFact(sector);
        if (fact.loadLevel < 2 || fact.generationLevel != 4)
          return true;
      }
    }
    return false;
  }

  void recordFailure(Vec2U region, String message) {
    String logged;
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (!failed.load()) {
        failure = message.empty() ? String("logical region thread failed") : std::move(message);
        failed.store(true);
      } else if (!message.empty() && failure == "logical region thread failed") {
        failure = std::move(message);
      }
      logged = failure;
      noteWakeLocked();
    }
    Logger::error("Logical region thread exception in region {}: {}", region, logged);
  }

  size_t workCountLocked() const {
    size_t count = 0;
    for (auto const& entry : published) {
      if (entry.second)
        ++count;
    }
    for (auto const& entry : draining) {
      if (entry.second)
        ++count;
    }
    return count;
  }

  bool pickRegionLocked(Vec2U& region) {
    // One worker serves every published region in turn. Always taking the
    // first key would starve the rest, and a later stage waits for those
    // neighbors.
    std::vector<std::pair<unsigned, unsigned>> candidates;
    for (auto const& entry : published) {
      if (entry.second && !claimed[entry.first])
        candidates.push_back(entry.first);
    }
    for (auto const& entry : draining) {
      if (!entry.second || claimed[entry.first])
        continue;
      bool seen = false;
      for (auto const& candidate : candidates) {
        if (candidate == entry.first)
          seen = true;
      }
      if (!seen)
        candidates.push_back(entry.first);
    }
    if (candidates.empty())
      return false;
    std::sort(candidates.begin(), candidates.end());
    auto chosen = candidates.front();
    if (scheduleCursor) {
      for (auto const& candidate : candidates) {
        if (candidate > *scheduleCursor) {
          chosen = candidate;
          break;
        }
      }
    }
    scheduleCursor = chosen;
    claimed[chosen] = true;
    region = Vec2U(chosen.first, chosen.second);
    return true;
  }

  void workerMain(std::shared_ptr<std::atomic<bool>> done) {
    struct RegionThreadFlag {
      RegionThreadFlag() { g_logicalRegionThread = true; }
      ~RegionThreadFlag() { g_logicalRegionThread = false; }
    } flag;
    while (!stopping.load()) {
      if (failed.load()) {
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait(lock, [&] { return stopping.load(); });
        break;
      }
      Vec2U region;
      bool haveRegion = false;
      {
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait(lock, [&] {
          if (stopping.load() || failed.load() || !paused.load())
            return true;
          if (pauseWaitHook)
            pauseWaitHook(Vec2U());
          return false;
        });
        if (stopping.load())
          break;
        if (failed.load())
          continue;
        haveRegion = pickRegionLocked(region);
        if (!haveRegion && workCountLocked() == 0)
          break;
      }
      if (!haveRegion) {
        // Another worker holds every region that still has work. Wait until
        // that worker releases one. A 1 ms timed wait is about 15 ms on Windows.
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait(lock, [&] {
          if (stopping.load() || paused.load() || failed.load() || workCountLocked() == 0)
            return true;
          // Do not claim here. A claim inside the predicate is dropped by the
          // continue below, and the region stays marked busy.
          return regionAvailableLocked();
        });
        continue;
      }
      bool keepRunning = true;
      try {
        keepRunning = runRegion(region);
      } catch (std::exception const& e) {
        recordFailure(region, printException(e, true));
        std::lock_guard<std::mutex> lock(mutex);
        claimed[key(region)] = false;
        noteWakeLocked();
        continue;
      } catch (...) {
        recordFailure(region, "unknown exception");
        std::lock_guard<std::mutex> lock(mutex);
        claimed[key(region)] = false;
        noteWakeLocked();
        continue;
      }
      if (!keepRunning && regionExitHook)
        regionExitHook(region);
      bool noRegionsLeft = false;
      {
        std::lock_guard<std::mutex> lock(mutex);
        claimed[key(region)] = false;
        if (!keepRunning) {
          draining[key(region)] = false;
          auto publishedFound = published.find(key(region));
          if (publishedFound != published.end() && !publishedFound->second)
            published.erase(publishedFound);
        }
        noteWakeLocked();
        noRegionsLeft = workCountLocked() == 0;
      }
      // The last drain leaves no published region. Idle waiting here would
      // keep the thread alive, because nothing else bumps the wake epoch.
      if (noRegionsLeft)
        continue;
      // A published sector that is not complete yet needs another pass. Waiting
      // 1 ms here costs about 15 ms on Windows, and the legacy ceiling runs
      // those passes on one worker, so the waits add up past the test limit.
      uint64_t seen = 0;
      {
        std::lock_guard<std::mutex> lock(mutex);
        seen = wakeEpoch;
      }
      if (publishedWorkRemains()) {
        Thread::yield();
        continue;
      }
      std::unique_lock<std::mutex> lock(mutex);
      // Publish, terraform, and unclaim bump wakeEpoch under this mutex. A
      // notify that arrives before the wait still changes the epoch, so the
      // worker does not sleep through new work.
      wake.wait(lock, [&] {
        return stopping.load() || paused.load() || failed.load() || wakeEpoch != seen;
      });
    }
    done->store(true);
  }

  std::vector<std::thread> takeFinishedThreads() {
    std::vector<std::thread> done;
    for (auto it = workers.begin(); it != workers.end();) {
      if (it->done->load() && it->thread.joinable()) {
        done.push_back(std::move(it->thread));
        it = workers.erase(it);
      } else {
        ++it;
      }
    }
    return done;
  }

  void ensureWorkersLocked(size_t ceiling) {
    size_t const want = workCountLocked() == 0 ? 0 : std::min(workCountLocked(), std::max<size_t>(ceiling, 1));
    size_t live = 0;
    for (auto const& worker : workers) {
      if (!worker.done->load())
        ++live;
    }
    while (live < want && !stopping.load() && !failed.load()) {
      RegionWorker worker;
      worker.done = std::make_shared<std::atomic<bool>>(false);
      worker.thread = std::thread([this, done = worker.done] { workerMain(done); });
      workers.push_back(std::move(worker));
      ++live;
    }
  }

  void joinThreads(std::vector<std::thread>& done) {
    for (auto& thread : done) {
      if (thread.joinable())
        thread.join();
    }
  }
};

LogicalSectorRuntime::LogicalSectorRuntime(LogicalSectorHost& host)
  : m_impl(std::make_unique<Impl>(host)) {}

LogicalSectorRuntime::~LogicalSectorRuntime() {
  // stop() joins the region threads. If it throws, the unique_ptr still
  // destroys Impl after this destructor body, so the block is not left behind.
  try {
    stop();
  } catch (std::exception const& error) {
    Logger::error("Logical sector runtime stop failed: {}", error.what());
  } catch (...) {
    Logger::error("Logical sector runtime stop failed");
  }
}

void LogicalSectorRuntime::publishLogicalRegions(List<Vec2U> const& regions, uint64_t epoch) {
  auto const budget = logicalSectorPerformanceBudget(
      m_impl->host.performanceMode().utf8(), Thread::numberOfProcessors(), m_impl->host.reservedSystemWorkers());
  size_t ceiling = budget.regionAdvanceCeiling;
  if (size_t const overrideCeiling = m_impl->host.regionAdvanceCeilingOverride())
    ceiling = overrideCeiling;
  m_impl->lastRegionAdvanceCeiling.store(ceiling);

  std::vector<std::thread> done;
  {
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    done = m_impl->takeFinishedThreads();
    m_impl->epoch = epoch;
    for (auto& entry : m_impl->published) {
      if (entry.second)
        m_impl->draining[entry.first] = true;
      entry.second = false;
    }
    for (auto const& region : regions) {
      auto regionKey = Impl::key(region);
      m_impl->published[regionKey] = true;
      m_impl->draining[regionKey] = false;
    }
    m_impl->ensureWorkersLocked(ceiling);
    m_impl->noteWakeLocked();
  }
  m_impl->joinThreads(done);
}

void LogicalSectorRuntime::pause() {
  {
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->paused.store(true);
    m_impl->noteWakeLocked();
  }
  m_impl->gateWake.notify_all();
}

void LogicalSectorRuntime::resume(float dt) {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  m_impl->pendingDt = dt;
  m_impl->paused.store(false);
  m_impl->noteWakeLocked();
}

void LogicalSectorRuntime::stop() {
  if (!m_impl)
    return;
  std::vector<Impl::RegionWorker> workers;
  {
    // Change the wait condition under the mutex. Otherwise a paused thread
    // that has already seen it false, but is not asleep yet, misses the
    // notification and join never returns.
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->stopping.store(true);
    m_impl->paused.store(false);
    workers.swap(m_impl->workers);
    m_impl->noteWakeLocked();
    m_impl->gateWake.notify_all();
  }
  // Join without the mutex: the threads need it to leave. Finish every join
  // even if one throws, so a later thread is not left running against Impl.
  std::exception_ptr joinError;
  for (auto& worker : workers) {
    if (!worker.thread.joinable())
      continue;
    try {
      worker.thread.join();
    } catch (...) {
      if (!joinError)
        joinError = std::current_exception();
    }
  }
  if (joinError)
    std::rethrow_exception(joinError);
}

size_t LogicalSectorRuntime::threadCount() const {
  std::vector<std::thread> done;
  size_t count = 0;
  {
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    done = m_impl->takeFinishedThreads();
    count = m_impl->workers.size();
  }
  m_impl->joinThreads(done);
  return count;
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

void LogicalSectorRuntime::noteFailure(String message) {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  if (!m_impl->failed.load()) {
    m_impl->failure = message.empty() ? String("logical region thread failed") : std::move(message);
    m_impl->failed.store(true);
  } else if (!message.empty() && m_impl->failure == "logical region thread failed") {
    m_impl->failure = std::move(message);
  }
  m_impl->noteWakeLocked();
}

void LogicalSectorRuntime::wakeWorkers() {
  if (!m_impl)
    return;
  m_impl->noteWake();
}

bool LogicalSectorRuntime::failed() const {
  return m_impl->failed.load();
}

String LogicalSectorRuntime::failure() const {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  return m_impl->failure;
}

void LogicalSectorRuntime::setRegionExitHook(std::function<void(Vec2U const&)> hook) {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  m_impl->regionExitHook = std::move(hook);
}

void LogicalSectorRuntime::setPauseWaitHook(std::function<void(Vec2U const&)> hook) {
  std::lock_guard<std::mutex> lock(m_impl->mutex);
  m_impl->pauseWaitHook = std::move(hook);
}

bool LogicalSectorRuntime::currentThreadIsRegionThread() {
  return g_logicalRegionThread;
}

void LogicalSectorRuntime::runRegionPass(Vec2U const& region) {
  {
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->published[Impl::key(region)] = true;
  }
  m_impl->runRegion(region);
}

unsigned LogicalSectorRuntime::lastRegionPassDeadlineMilliseconds() const {
  return m_impl->lastRegionPassDeadlineMilliseconds.load();
}

size_t LogicalSectorRuntime::lastRegionAdvanceCeiling() const {
  return m_impl->lastRegionAdvanceCeiling.load();
}

}
