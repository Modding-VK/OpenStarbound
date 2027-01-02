#include "StarWorldStorage.hpp"
#include "StarWorldGeneration.hpp"
#include "StarWorldGenerationDependency.hpp"
#include "StarWorldGenerationPass.hpp"
#include "StarTrace.hpp"
#include "StarBuffer.hpp"
#include "StarFile.hpp"
#include "StarCompression.hpp"
#include "StarJsonExtra.hpp"
#include "StarDataStreamExtra.hpp"
#include "StarIterator.hpp"
#include "StarLogging.hpp"
#include "StarRoot.hpp"
#include "StarEntityMap.hpp"
#include "StarEntityFactory.hpp"
#include "StarAssets.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarLiquidsDatabase.hpp"
#include "StarThread.hpp"
#include "StarTime.hpp"
#include "StarSectorHeatMapExtra.hpp"
#include "StarLogicalSectorRuntime.hpp"
#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalGenerationMetrics.hpp"
#include "StarLogicalWindow.hpp"
#include "StarWorldRegionPartition.hpp"
#include "StarCollisionGenerator.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>

namespace Star {

namespace {
struct GenerationMetricCall {
  bool active = false;
  double start = 0.0;

  GenerationMetricCall() {
    active = LogicalGenerationMetrics::enabled();
    if (active) {
      LogicalGenerationMetrics::beginGenerate();
      start = Time::monotonicTime();
    }
  }

  void finish(SectorGenerationLevel stage, bool advanced, bool completed) {
    if (!active)
      return;
    double seconds = Time::monotonicTime() - start;
    LogicalGenerationMetrics::noteStage(logicalGenerationStageForLevel(static_cast<uint8_t>(stage)), seconds);
    LogicalGenerationMetrics::noteSectorCompute(seconds);
    LogicalGenerationMetrics::endGenerate();
    if (advanced)
      LogicalGenerationMetrics::noteAdvanced();
    if (completed)
      LogicalGenerationMetrics::noteCompleted();
    active = false;
  }

  ~GenerationMetricCall() {
    if (active)
      LogicalGenerationMetrics::endGenerate();
  }
};
}

// Experimental logical-region mailbox. One worker owns a 2x2 group of loaded
// physical sectors. It receives only copied metadata and never dereferences
// WorldStorage or tiles; simulation ownership is separate.
class WorldSectorThreads {
public:
  using Sector = WorldStorage::Sector;
  using Region = Vec2U;
  using SectorKey = std::pair<size_t, size_t>;
  using RegionKey = std::pair<size_t, size_t>;
  enum class PostResult { Accepted, Busy, Invalid };

  explicit WorldSectorThreads(bool mailboxEnabled) {
    m_metrics.mailboxEnabled = mailboxEnabled;
  }

  ~WorldSectorThreads() {
    for (auto& entry : m_threads)
      entry.second->requestStop();
    m_threads.clear();
  }

  void loaded(Sector const& sector, Vec2U const& worldSize) {
    if (m_metrics.disabledAfterFailure)
      return;
    auto region = regionFor(sector, worldSize);
    if (!region) {
      disableAfterFailure("invalid logical region for loaded sector", false, sector);
      return;
    }
    auto sectorKey = keyFor(sector);
    auto regionKey = keyForRegion(*region);
    auto existing = m_sectorRegions.find(sectorKey);
    if (existing != m_sectorRegions.end())
      return;
    auto it = m_threads.find(regionKey);
    if (it != m_threads.end()) {
      m_regionSectors[regionKey].insert(sectorKey);
      m_sectorRegions.emplace(sectorKey, regionKey);
      return;
    }
    STAR_TRACE_ZONE("Sector thread start");
    auto start = Time::monotonicMicroseconds();
    try {
      m_threads.emplace(regionKey, make_unique<Worker>(*region, ++m_nextIncarnation));
      m_regionSectors[regionKey].insert(sectorKey);
      m_sectorRegions.emplace(sectorKey, regionKey);
    } catch (std::exception const& e) {
      disableAfterFailure(e.what(), true);
      return;
    }
    auto elapsed = static_cast<uint64_t>(Time::monotonicMicroseconds() - start);
    m_startSamples.add(elapsed);
    m_metrics.startTotalMicroseconds += elapsed;
    m_metrics.startMaximumMicroseconds = std::max(m_metrics.startMaximumMicroseconds, elapsed);
    ++m_metrics.created;
    m_metrics.peak = std::max(m_metrics.peak, m_threads.size());
  }

  void unloaded(Sector const& sector) {
    auto sectorIt = m_sectorRegions.find(keyFor(sector));
    if (sectorIt == m_sectorRegions.end())
      return;
    auto regionKey = sectorIt->second;
    auto it = m_threads.find(regionKey);
    if (it == m_threads.end())
      return;
    auto members = m_regionSectors.find(regionKey);
    if (members != m_regionSectors.end())
      members->second.erase(sectorIt->first);
    m_sectorRegions.erase(sectorIt);
    if (members != m_regionSectors.end() && !members->second.empty())
      return;
    if (it->second->hasOutstanding())
      ++m_metrics.cancelled;
    STAR_TRACE_ZONE("Sector thread stop");
    auto start = Time::monotonicMicroseconds();
    m_threads.erase(it);
    m_regionSectors.erase(regionKey);
    m_sampledRegions.erase(regionKey);
    auto elapsed = static_cast<uint64_t>(Time::monotonicMicroseconds() - start);
    m_stopSamples.add(elapsed);
    m_metrics.stopTotalMicroseconds += elapsed;
    m_metrics.stopMaximumMicroseconds = std::max(m_metrics.stopMaximumMicroseconds, elapsed);
    ++m_metrics.destroyed;
  }

  size_t count() const {
    return m_threads.size();
  }

  bool mailboxEnabled() const {
    return m_metrics.mailboxEnabled && !m_metrics.disabledAfterFailure;
  }

  void recordOwnerSample(uint64_t elapsed) {
    m_ownerSampleTimes.add(elapsed);
    ++m_metrics.ownerSampleCount;
    m_metrics.ownerSampleTotalMicroseconds += elapsed;
    m_metrics.ownerSampleMaximumMicroseconds = std::max(m_metrics.ownerSampleMaximumMicroseconds, elapsed);
  }

  void sample(Sector const& sector, uint8_t loadLevel, uint8_t generationLevel,
      uint64_t contentRevision) {
    if (!m_metrics.mailboxEnabled || m_metrics.disabledAfterFailure)
      return;
    auto sectorIt = m_sectorRegions.find(keyFor(sector));
    if (sectorIt == m_sectorRegions.end())
      return;
    auto it = m_threads.find(sectorIt->second);
    if (it == m_threads.end())
      return;
    if (m_sampledRegions.find(sectorIt->second) != m_sampledRegions.end())
      return;
    m_sampledRegions.insert(sectorIt->second);
    auto& worker = *it->second;
    if (worker.hasFailed()) {
      disableAfterFailure("sector worker exited unexpectedly", false, sector);
      return;
    }
    Message result;
    if (worker.takeResult(result)) {
      ++m_metrics.completed;
      m_queueWaitSamples.add(static_cast<uint64_t>(result.startedAt - result.sentAt));
      m_computeSamples.add(static_cast<uint64_t>(result.doneAt - result.startedAt));
      if (result.sector == sector && result.region == regionFromKey(sectorIt->second)
          && result.sequence == worker.latestSequence
          && result.incarnation == worker.incarnation && result.contentRevision == contentRevision
          && result.loadLevel == loadLevel && result.generationLevel == generationLevel
          && result.signature == ticketSignature(result))
        ++m_metrics.accepted;
      else
        ++m_metrics.stale;
    }
    Message message;
    message.sector = sector;
    message.region = regionFromKey(sectorIt->second);
    message.sequence = ++m_nextSequence;
    message.incarnation = worker.incarnation;
    message.contentRevision = contentRevision;
    message.loadLevel = loadLevel;
    message.generationLevel = generationLevel;
    message.sentAt = Time::monotonicMicroseconds();
    auto posted = worker.post(message);
    if (posted == PostResult::Accepted)
      ++m_metrics.submitted;
    else if (posted == PostResult::Busy)
      ++m_metrics.skippedBusy;
    else {
      ++m_metrics.rejectedDispatches;
      disableAfterFailure("invalid sector mailbox dispatch", false, sector);
    }
  }

  WorldSectorThreadMetrics metrics() const {
    auto result = m_metrics;
    result.enabled = true;
    result.mailboxEnabled = mailboxEnabled();
    result.current = m_threads.size();
    result.processCurrent = s_processCurrent.load(std::memory_order_relaxed);
    result.processPeak = s_processPeak.load(std::memory_order_relaxed);
    result.startP95Microseconds = m_startSamples.percentile(95);
    result.startP99Microseconds = m_startSamples.percentile(99);
    result.stopP95Microseconds = m_stopSamples.percentile(95);
    result.stopP99Microseconds = m_stopSamples.percentile(99);
    result.queueWaitP95Microseconds = m_queueWaitSamples.percentile(95);
    result.queueWaitP99Microseconds = m_queueWaitSamples.percentile(99);
    result.computeP95Microseconds = m_computeSamples.percentile(95);
    result.computeP99Microseconds = m_computeSamples.percentile(99);
    result.ownerSampleP95Microseconds = m_ownerSampleTimes.percentile(95);
    result.ownerSampleP99Microseconds = m_ownerSampleTimes.percentile(99);
    return result;
  }

  void inspectFailures() {
    if (m_metrics.disabledAfterFailure)
      return;
    for (auto const& entry : m_threads) {
      if (entry.second->hasFailed()) {
        disableAfterFailure("sector worker exited unexpectedly", false,
            Sector(entry.first.first, entry.first.second));
        return;
      }
    }
  }

  void beginSampleCycle() {
    m_sampledRegions.clear();
  }

private:
  void disableAfterFailure(char const* reason, bool creation, Maybe<Sector> sector = {}) {
    if (creation)
      ++m_metrics.failedCreations;
    else
      ++m_metrics.runtimeFailures;
    m_metrics.disabledAfterFailure = true;
    for (auto& entry : m_threads)
      entry.second->requestStop();
    m_threads.clear();
    m_regionSectors.clear();
    m_sectorRegions.clear();
    m_sampledRegions.clear();
    if (sector)
      Logger::warn("Logical region thread preview disabled after failure near sector {}:{}: {}", (*sector)[0], (*sector)[1], reason);
    else
      Logger::warn("Logical region thread preview disabled after failure: {}", reason);
  }

  struct Message {
    Sector sector;
    Region region;
    uint64_t sequence = 0;
    uint64_t incarnation = 0;
    uint64_t contentRevision = 0;
    uint8_t loadLevel = 0;
    uint8_t generationLevel = 0;
    int64_t sentAt = 0;
    int64_t startedAt = 0;
    int64_t doneAt = 0;
    uint64_t signature = 0;
  };

  static uint64_t ticketSignature(Message const& message) {
    // A transport check for immutable metadata, not a hash of world tiles.
    return (message.sequence * 33u) ^ (message.incarnation * 65599u)
        ^ (uint64_t(message.sector[0]) << 32) ^ uint64_t(message.sector[1])
        ^ (uint64_t(message.region[0]) << 17) ^ (uint64_t(message.region[1]) << 49)
        ^ message.contentRevision ^ (uint64_t(message.loadLevel) << 16)
        ^ (uint64_t(message.generationLevel) << 24);
  }

  struct Samples {
    static constexpr size_t Capacity = 256;
    std::array<uint64_t, Capacity> values{};
    size_t count = 0;
    size_t next = 0;

    void add(uint64_t value) {
      values[next] = value;
      next = (next + 1) % Capacity;
      count = std::min(count + 1, Capacity);
    }

    uint64_t percentile(unsigned p) const {
      if (!count)
        return 0;
      auto sorted = values;
      std::sort(sorted.begin(), sorted.begin() + count);
      auto rank = (count * p + 99) / 100;
      return sorted[rank - 1];
    }
  };

  struct Worker {
    explicit Worker(Region region, uint64_t incarnation) : region(region), incarnation(incarnation) {
      thread = std::thread([this] {
        try {
#ifdef STAR_ENABLE_TRACY
          auto threadName = std::string("World region ") + std::to_string(this->region[0]) + ":" + std::to_string(this->region[1]);
          tracy::SetThreadName(threadName.c_str());
#endif
          std::unique_lock<std::mutex> lock(mutex);
          ready = true;
          wake.notify_one();
          while (true) {
            wake.wait(lock, [this] { return stopping || hasPending; });
            if (stopping)
              break;
            Message work = pending;
            hasPending = false;
            processing = true;
            lock.unlock();
            work.startedAt = Time::monotonicMicroseconds();
            {
              STAR_TRACE_ZONE("Logical region immutable metadata task");
              work.signature = WorldSectorThreads::ticketSignature(work);
            }
            work.doneAt = Time::monotonicMicroseconds();
            lock.lock();
            processing = false;
            if (!stopping) {
              result = work;
              hasResult = true;
            }
          }
        } catch (...) {
          failed.store(true, std::memory_order_release);
          {
            std::lock_guard<std::mutex> lock(mutex);
            ready = true;
          }
          wake.notify_one();
        }
      });
      auto processCount = WorldSectorThreads::s_processCurrent.fetch_add(1, std::memory_order_relaxed) + 1;
      auto previousPeak = WorldSectorThreads::s_processPeak.load(std::memory_order_relaxed);
      while (previousPeak < processCount && !WorldSectorThreads::s_processPeak.compare_exchange_weak(
          previousPeak, processCount, std::memory_order_relaxed)) {}
      try {
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait(lock, [this] { return ready; });
        if (failed.load(std::memory_order_acquire))
          throw std::runtime_error("sector worker failed during startup");
      } catch (...) {
        requestStop();
        thread.join();
        WorldSectorThreads::s_processCurrent.fetch_sub(1, std::memory_order_relaxed);
        throw;
      }
    }

    ~Worker() {
      requestStop();
      thread.join();
      WorldSectorThreads::s_processCurrent.fetch_sub(1, std::memory_order_relaxed);
    }

    void requestStop() {
      {
        std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
      }
      wake.notify_one();
    }

    PostResult post(Message const& message) {
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (stopping || failed.load(std::memory_order_acquire) || message.region != region || message.incarnation != incarnation
            || message.sequence <= latestSequence)
          return PostResult::Invalid;
        if (hasPending || processing || hasResult)
          return PostResult::Busy;
        pending = message;
        latestSequence = message.sequence;
        hasPending = true;
      }
      wake.notify_one();
      return PostResult::Accepted;
    }

    bool takeResult(Message& out) {
      std::lock_guard<std::mutex> lock(mutex);
      if (!hasResult)
        return false;
      out = result;
      hasResult = false;
      return true;
    }

    bool hasOutstanding() {
      std::lock_guard<std::mutex> lock(mutex);
      return hasPending || processing || hasResult;
    }

    bool hasFailed() const {
      return failed.load(std::memory_order_acquire);
    }

    Worker(Worker const&) = delete;
    Worker& operator=(Worker const&) = delete;

    std::mutex mutex;
    std::condition_variable wake;
    bool stopping = false;
    bool ready = false;
    bool hasPending = false;
    bool processing = false;
    bool hasResult = false;
    std::atomic<bool> failed{false};
    Message pending;
    Message result;
    Region const region;
    uint64_t const incarnation;
    uint64_t latestSequence = 0;
    std::thread thread;
  };

  static SectorKey keyFor(Sector const& sector) {
    return {sector[0], sector[1]};
  }

  static RegionKey keyForRegion(Region const& region) {
    return {region[0], region[1]};
  }

  static Region regionFromKey(RegionKey const& key) {
    return Region(key.first, key.second);
  }

  static Maybe<Region> regionFor(Sector const& sector, Vec2U const& worldSize) {
    return WorldRegionPartition(WorldGeometry(worldSize)).regionForSector(Vec2U(sector));
  }

  // The world owner thread alone changes these registries. Individual workers
  // only wait for shutdown, so they cannot race with world state or ownership.
  std::map<RegionKey, unique_ptr<Worker>> m_threads;
  std::map<RegionKey, std::set<SectorKey>> m_regionSectors;
  std::map<SectorKey, RegionKey> m_sectorRegions;
  std::set<RegionKey> m_sampledRegions;
  WorldSectorThreadMetrics m_metrics;
  Samples m_startSamples;
  Samples m_stopSamples;
  Samples m_queueWaitSamples;
  Samples m_computeSamples;
  Samples m_ownerSampleTimes;
  uint64_t m_nextIncarnation = 0;
  uint64_t m_nextSequence = 0;
  static std::atomic<size_t> s_processCurrent;
  static std::atomic<size_t> s_processPeak;
};

std::atomic<size_t> WorldSectorThreads::s_processCurrent{0};
std::atomic<size_t> WorldSectorThreads::s_processPeak{0};

WorldChunks WorldStorage::getWorldChunksUpdate(WorldChunks const& oldChunks, WorldChunks const& newChunks) {
  WorldChunks update;
  for (auto const& p : oldChunks) {
    if (!newChunks.contains(p.first))
      update[p.first] = {};
  }

  for (auto const& p : newChunks) {
    if (oldChunks.value(p.first) != p.second)
      update[p.first] = p.second;
  }
  return update;
}

void WorldStorage::applyWorldChunksUpdateToFile(String const& file, WorldChunks const& update) {
  bool existed = File::exists(file);
  auto device = File::open(file, IOMode::ReadWrite);
  bool wasEmpty = device->size() == 0;
  try {
    applyWorldChunksUpdate(device, update);
  } catch (...) {
    // An unfinished new file would not open again, so later saves would fail
    // too. Only take back what this call created.
    if (wasEmpty) {
      try {
        if (existed)
          device->open(IOMode::ReadWrite | IOMode::Truncate);
        else
          device->remove();
      } catch (std::exception const& e) {
        Logger::error("WorldStorage: Could not remove the unfinished file {}: {}", file, outputException(e, false));
      }
    }
    throw;
  }
}

void WorldStorage::applyWorldChunksUpdate(IODevicePtr const& device, WorldChunks const& update) {
  BTreeDatabase db;
  openDatabase(db, device);

  try {
    for (auto const& p : update) {
      if (p.second)
        db.insert(p.first, *p.second);
      else
        db.remove(p.first);
    }
    // The destructor would only log a failure.
    db.close();
  } catch (...) {
    // The destructor would save the part of the update that was applied.
    closeAfterFailure(db);
    throw;
  }
}

bool WorldStorage::applyWorldChunksUpdateOrKeep(WorldChunks& unsaved, WorldChunks update, function<void(WorldChunks const&)> const& apply) {
  if (unsaved.empty())
    unsaved = std::move(update);
  else
    unsaved.merge(update, true);

  if (unsaved.empty())
    return true;

  try {
    apply(unsaved);
  } catch (std::exception const& e) {
    Logger::error("WorldStorage: Could not save {} changed world entries, keeping them for the next save: {}", unsaved.size(), outputException(e, false));
    return false;
  }
  unsaved.clear();
  return true;
}

WorldChunks WorldStorage::getWorldChunksFromFile(String const& file) {
  return getWorldChunks(File::open(file, IOMode::Read));
}

WorldChunks WorldStorage::getWorldChunks(IODevicePtr const& device) {
  BTreeDatabase db;
  openDatabase(db, device);

  WorldChunks chunks;
  db.forAll([&chunks](ByteArray key, ByteArray value) { chunks.add(std::move(key), std::move(value)); });
  return chunks;
}

ByteArray WorldStorage::worldChunksToBytes(WorldChunks const& chunks) {
  auto buffer = make_shared<Buffer>();
  BTreeDatabase db;
  openDatabase(db, buffer);

  for (auto const& p : chunks) {
    if (p.second)
      db.insert(p.first, *p.second);
  }
  db.close();
  return buffer->takeData();
}

WorldStorage::WorldStorage(Vec2U const& worldSize, IODevicePtr const& device, WorldGeneratorFacadePtr const& generatorFacade)
  : WorldStorage() {
  m_tileArray = make_shared<ServerTileSectorArray>(worldSize);
  m_entityMap = make_shared<EntityMap>(worldSize, MinServerEntityId, MaxServerEntityId);
  m_generatorFacade = generatorFacade;
  m_floatingDungeonWorld = false;

  // Creating a new world, clear any existing data.
  device->resize(0);

  openDatabase(m_db, device);

  m_db.insert(metadataKey(), writeWorldMetadata(WorldMetadataStore{worldSize, VersionedJson()}));
  m_db.commit();
}

WorldStorage::WorldStorage(IODevicePtr const& device, WorldGeneratorFacadePtr const& generatorFacade) : WorldStorage() {
  m_generatorFacade = generatorFacade;
  m_floatingDungeonWorld = false;

  openDatabase(m_db, device);

  Vec2U worldSize = readWorldMetadata(*m_db.find(metadataKey())).worldSize;
  m_tileArray = make_shared<ServerTileSectorArray>(worldSize);
  m_entityMap = make_shared<EntityMap>(worldSize, MinServerEntityId, MaxServerEntityId);
}

WorldStorage::WorldStorage(WorldChunks const& chunks, WorldGeneratorFacadePtr const& generatorFacade) : WorldStorage() {
  m_generatorFacade = generatorFacade;
  m_floatingDungeonWorld = false;

  openDatabase(m_db, File::ephemeralFile());

  Vec2U worldSize;
  try {
    for (auto const& p : chunks) {
      if (p.second)
        m_db.insert(p.first, *p.second);
    }
    worldSize = readWorldMetadata(*m_db.find(metadataKey())).worldSize;
  } catch (std::exception const&) {
    // Otherwise the database would try to write again from its destructor.
    closeAfterFailure();
    throw;
  }
  m_tileArray = make_shared<ServerTileSectorArray>(worldSize);
  m_entityMap = make_shared<EntityMap>(worldSize, MinServerEntityId, MaxServerEntityId);
}

struct WorldStorage::PendingDiskWrite {
  uint64_t sequence = 0;
  ByteArray key;
  Maybe<TileSectorStore> tiles;
  Maybe<EntitySectorStore> entities;
  Maybe<ByteArray> compressed;
  bool removed = false;
};

struct WorldStorage::DiskDecodeJob {
  ByteArray bytes;
  bool tiles = true;
  Maybe<TileSectorStore> tileStore;
  Maybe<EntitySectorStore> entityStore;
  std::exception_ptr failure;
  bool done = false;
};

struct WorldStorage::DiskReadJob {
  ByteArray key;
  Maybe<ByteArray> result;
  std::exception_ptr failure;
  bool done = false;
};

WorldStorage::~WorldStorage() {
  stopPreviewOffGenerationThread();
  stopLogicalWindowThreads();
  // An exception leaving a destructor would end the whole server.
  try {
    if (m_db.isOpen()) {
      unloadAll(true);
      flushDiskWrites();
      m_db.close();
    }
  } catch (std::exception const& e) {
    Logger::error("WorldStorage: Could not save the world while closing it: {}", outputException(e, false));
    closeAfterFailure();
  }
  stopDiskThread(false);
}

VersionedJson WorldStorage::worldMetadata() {
  return readWorldMetadata(*m_db.find(metadataKey())).userMetadata;
}

void WorldStorage::setWorldMetadata(VersionedJson const& metadata) {
  m_db.insert(metadataKey(), writeWorldMetadata({Vec2U(m_tileArray->size()), metadata}));
}

Maybe<List<WorldRegionSnapshot>> WorldStorage::captureRegionalSnapshots(uint64_t step) {
  if (!m_regionObservation)
    m_regionObservation = make_unique<WorldRegionObservation>();
  m_regionObservation->reset();
  // loadedSectors() allocates the complete list, so enforce the cap first.
  if (m_tileArray->loadedSectorCount() > WorldRegionObservation::MaxSectors)
    return {};
  WorldRegionPartition partition{WorldGeometry(m_tileArray->size())};
  HashSet<Vec2U> regions;
  for (auto const& sector : m_tileArray->loadedSectors()) {
    auto region = partition.regionForSector(Vec2U(sector));
    if (!region)
      return {};
    regions.add(*region);
    if (regions.size() > WorldRegionCoordinator::MaxRegions)
      return {};
  }
  List<WorldRegionSnapshot> snapshots;
  for (auto const& region : regions) {
    auto bounds = *partition.regionBounds(region);
    for (int64_t x = bounds.xMin(); x < bounds.xMax(); x += WorldSectorSize) {
      for (int64_t y = bounds.yMin(); y < bounds.yMax(); y += WorldSectorSize) {
        if (!m_regionObservation->watch(Vec2U(x / WorldSectorSize, y / WorldSectorSize))) {
          m_regionObservation->reset();
          return {};
        }
      }
    }
    auto snapshot = captureRegionalSnapshot(region, step);
    if (!snapshot) {
      m_regionObservation->reset();
      return {};
    }
    snapshots.append(std::move(*snapshot));
  }
  return snapshots;
}

Maybe<WorldRegionSnapshot> WorldStorage::captureRegionalSnapshot(Vec2U region, uint64_t step) const {
  if (!m_regionObservation)
    return {};
  WorldRegionPartition partition{WorldGeometry(m_tileArray->size())};
  auto bounds = partition.regionBounds(region);
  if (!bounds)
    return {};
  WorldRegionSnapshot snapshot;
  snapshot.region = region;
  snapshot.captureStep = step;
  for (int64_t x = bounds->xMin(); x < bounds->xMax(); x += WorldSectorSize) {
    for (int64_t y = bounds->yMin(); y < bounds->yMax(); y += WorldSectorSize) {
      WorldRegionSectorState state;
      state.sector = Vec2U(x / WorldSectorSize, y / WorldSectorSize);
      auto revision = m_regionObservation->revision(state.sector);
      if (!revision)
        return {};
      state.incarnation = *revision;
      Sector sector(state.sector);
      state.loaded = m_tileArray->sectorLoaded(sector);
      state.contentRevision = m_tileArray->sectorRevision(sector);
      if (state.loaded) {
        auto metadata = m_sectorMetadata.ptr(sector);
        if (!metadata || metadata->loadLevel == SectorLoadLevel::None)
          return {};
        state.loadLevel = static_cast<uint8_t>(metadata->loadLevel);
        state.generationLevel = static_cast<uint8_t>(metadata->generationLevel);
      }
      snapshot.sectors.append(state);
    }
  }
  return snapshot;
}

void WorldStorage::clearRegionalObservations() {
  if (m_regionObservation)
    m_regionObservation->reset();
}

ServerTileSectorArrayPtr const& WorldStorage::tileArray() const {
  return m_tileArray;
}

EntityMapPtr const& WorldStorage::entityMap() const {
  return m_entityMap;
}

Maybe<WorldStorage::Sector> WorldStorage::sectorForPosition(Vec2I const& position) const {
  auto s = m_tileArray->sectorFor(position);
  if (m_tileArray->sectorValid(s))
    return s;
  return {};
}

List<WorldStorage::Sector> WorldStorage::sectorsForRegion(RectI const& region) const {
  return m_tileArray->validSectorsFor(region);
}

Maybe<RectI> WorldStorage::regionForSector(Sector sector) const {
  if (m_tileArray->sectorValid(sector))
    return m_tileArray->sectorRegion(sector);
  return {};
}

SectorLoadLevel WorldStorage::sectorLoadLevel(Sector sector) const {
  return m_sectorMetadata.value(sector).loadLevel;
}

Maybe<SectorGenerationLevel> WorldStorage::sectorGenerationLevel(Sector sector) const {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  if (auto p = m_sectorMetadata.ptr(sector))
    return p->generationLevel;
  return {};
}

size_t WorldStorage::generationQueueSize() const {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  return m_generationQueue.size();
}

bool WorldStorage::sectorActive(Sector sector) const {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  if (m_terraformQueue.contains(sector))
    return false;
  if (auto p = m_sectorMetadata.ptr(sector)) {
    if (p->loadLevel == SectorLoadLevel::Loaded && p->generationLevel == SectorGenerationLevel::Complete)
      return true;
  }
  return false;
}

size_t WorldStorage::sectorThreadCount() const {
  return m_sectorThreads ? m_sectorThreads->count() : 0;
}

bool WorldStorage::sectorThreadPreviewEnabled() const {
  return static_cast<bool>(m_sectorThreads);
}

WorldSectorThreadMetrics WorldStorage::sectorThreadMetrics() const {
  auto result = m_sectorThreads ? m_sectorThreads->metrics() : WorldSectorThreadMetrics{};
  result.loadedSectors = m_tileArray->loadedSectorCount();
  if (m_sectorThreads) {
    for (auto const& entry : m_sectorMetadata) {
      if (entry.second.loadLevel == SectorLoadLevel::Tiles)
        ++result.tilesOnly;
      else if (entry.second.loadLevel == SectorLoadLevel::Entities)
        ++result.withEntities;
    }
  }
  return result;
}

void WorldStorage::sampleSectorThreadMailbox() {
  if (!m_sectorThreads)
    return;
  auto startedAt = Time::monotonicMicroseconds();
  m_sectorThreads->inspectFailures();
  m_sectorThreads->beginSampleCycle();
  if (!m_sectorThreads->mailboxEnabled()) {
    m_sectorThreads->recordOwnerSample(static_cast<uint64_t>(Time::monotonicMicroseconds() - startedAt));
    return;
  }
  for (auto const& entry : m_sectorMetadata) {
    if (entry.second.loadLevel == SectorLoadLevel::None)
      continue;
    m_sectorThreads->sample(entry.first, static_cast<uint8_t>(entry.second.loadLevel),
        static_cast<uint8_t>(entry.second.generationLevel), m_tileArray->sectorRevision(entry.first));
  }
  m_sectorThreads->recordOwnerSample(static_cast<uint64_t>(Time::monotonicMicroseconds() - startedAt));
}

void WorldStorage::loadSector(Sector sector) {
  try {
    loadSectorToLevel(sector, SectorLoadLevel::Loaded);
    setSectorTimeToLive(sector, randomizedSectorTTL());
  } catch (std::exception const& e) {
    closeAfterFailure();
    throw WorldStorageException(strf("Failed to load sector {}", sector), e);
  }
}

void WorldStorage::loadHarnessSector(Sector sector) {
  if (!m_tileArray->sectorValid(sector))
    return;

  auto& metadata = m_sectorMetadata[sector];
  if (metadata.loadLevel != SectorLoadLevel::None && m_tileArray->sectorLoaded(sector)) {
    metadata.timeToLive = randomizedSectorTTL();
    return;
  }

  if (!m_tileArray->sectorLoaded(sector))
    m_tileArray->loadDefaultSector(sector);

  // Ephemeral harness tiles only: Tiles metadata satisfies
  // captureRegionalSnapshots (loadLevel != None). Do not mark dirty, bump
  // sectorThreads, or raise Loaded(=Entities) — Desktop FAIL @af659805
  // aborted 0xC0000409 on closeScratch unloadAll after those extras, while
  // oldbin loadDefaultSector-without-metadata reached ready=4 cleanly.
  metadata.loadLevel = SectorLoadLevel::Tiles;
  metadata.generationLevel = SectorGenerationLevel::None;
  metadata.timeToLive = randomizedSectorTTL();
}

void WorldStorage::lockPreviewOffGeneration() {
  m_previewOffGenerationMutex.lock();
}

void WorldStorage::unlockPreviewOffGeneration() {
  m_previewOffGenerationMutex.unlock();
}

bool WorldStorage::previewOffGenerationThreadRunning() const {
  return m_previewOffGenerationRunning.load(std::memory_order_relaxed);
}

void WorldStorage::setPreviewOffGenerationBudget(Maybe<size_t> sectorGenerationLevelLimit, double timeLimit) {
  RecursiveMutexLocker locker(m_previewOffGenerationMutex);
  m_previewOffGenerationLevelLimit = sectorGenerationLevelLimit;
  m_previewOffGenerationTimeLimit = timeLimit;
}

void WorldStorage::setPreviewOffGenerationOrdering(function<bool(Sector, Sector)> sectorOrdering) {
  RecursiveMutexLocker locker(m_previewOffGenerationMutex);
  m_previewOffGenerationOrdering = std::move(sectorOrdering);
}

void WorldStorage::ensurePreviewOffGenerationThread() {
  if (m_logicalWindowPreview)
    return;
  // A ship or custom world is opened without a generator. There is nothing
  // for this thread to generate, and generateQueue would dereference the facade.
  if (!m_generatorFacade)
    return;
  if (m_previewOffGenerationRunning.load(std::memory_order_relaxed))
    return;
  m_previewOffGenerationStop = false;
  m_previewOffGenerationRunning = true;
  m_previewOffGenerationThread = ThreadFunction<void>([this]() {
    m_previewOffGenerationThreadId.store(std::this_thread::get_id(), std::memory_order_relaxed);
    previewOffGenerationLoop();
    m_previewOffGenerationThreadId.store({}, std::memory_order_relaxed);
  }, "PreviewOffGeneration");
}

void WorldStorage::stopPreviewOffGenerationThread() {
  m_previewOffGenerationStop = true;
  noteWorldGenerationProgress();
  if (m_previewOffGenerationThread)
    m_previewOffGenerationThread.finish();
  m_previewOffGenerationRunning = false;
}

void WorldStorage::noteWorldGenerationProgress() {
  {
    MutexLocker locker(m_worldGenerationProgressMutex);
    ++m_worldGenerationProgress;
    m_worldGenerationProgressCv.broadcast();
  }
  // The region worker may be idle after the published sectors completed.
  // Terraform and a later activation have to wake it; a 1 ms poll used to
  // hide that wake, and that poll is about 15 ms on Windows.
  if (m_logicalSectorRuntime)
    m_logicalSectorRuntime->wakeWorkers();
}

void WorldStorage::waitForWorldGenerationProgress() {
  uint64_t seen = 0;
  {
    MutexLocker locker(m_worldGenerationProgressMutex);
    seen = m_worldGenerationProgress;
  }
  MutexLocker locker(m_worldGenerationProgressMutex);
  // A missed note must not hang the caller. The caller checks the sector again.
  if (!m_previewOffGenerationStop.load(std::memory_order_relaxed) && m_worldGenerationProgress == seen)
    m_worldGenerationProgressCv.wait(locker.mutex(), 50);
}

void WorldStorage::previewOffGenerationLoop() {
  while (!m_previewOffGenerationStop.load(std::memory_order_relaxed)) {
    // unloadAll holds this mutex and then joins this thread. Blocking on the
    // mutex would hide the stop flag and the join would not return.
    if (!m_previewOffGenerationMutex.tryLock()) {
      waitForWorldGenerationProgress();
      continue;
    }
    try {
      RecursiveMutexLocker locker(m_previewOffGenerationMutex);
      if (!m_logicalWindowPreview) {
        try {
          generateQueue(m_previewOffGenerationLevelLimit, m_previewOffGenerationTimeLimit, m_previewOffGenerationOrdering);
        } catch (std::exception const& e) {
          Logger::error("Preview-off generation thread failed: {}", outputException(e, true));
          closeAfterFailure();
          m_previewOffGenerationStop = true;
        }
      }
    } catch (...) {
      m_previewOffGenerationMutex.unlock();
      throw;
    }
    m_previewOffGenerationMutex.unlock();
    noteWorldGenerationProgress();
    if (m_previewOffGenerationStop.load(std::memory_order_relaxed))
      break;
    // The time budget already limits one pass. Sleeping 1 ms after that pass
    // costs about 15 ms on Windows and stretches sector activation.
    if (!m_previewOffGenerationMutex.tryLock()) {
      waitForWorldGenerationProgress();
      continue;
    }
    bool pending = false;
    try {
      RecursiveMutexLocker locker(m_previewOffGenerationMutex);
      pending = !m_generationQueue.empty() || !m_prefetchQueue.empty() || !m_terraformQueue.empty();
      if (!pending) {
        for (auto const& entry : m_sectorMetadata) {
          if (entry.second.generationLevel == SectorGenerationLevel::Terraform) {
            pending = true;
            break;
          }
        }
      }
    } catch (...) {
      m_previewOffGenerationMutex.unlock();
      throw;
    }
    m_previewOffGenerationMutex.unlock();
    if (!pending) {
      uint64_t seen = 0;
      {
        MutexLocker locker(m_worldGenerationProgressMutex);
        seen = m_worldGenerationProgress;
      }
      if (!m_previewOffGenerationStop.load(std::memory_order_relaxed)) {
        MutexLocker locker(m_worldGenerationProgressMutex);
        if (m_worldGenerationProgress == seen)
          m_worldGenerationProgressCv.wait(locker.mutex(), 50);
      }
    }
  }
}

void WorldStorage::activateSector(Sector sector) {
  try {
    throwIfLogicalRegionThreadFailed();
    noteSectorRequest(sector);
    if (m_logicalWindowPreview) {
      // Callers still require a complete sector on return. The world thread
      // only publishes the logical region; the sector thread generates it.
      if (!m_tileArray || !m_tileArray->sectorValid(sector))
        return;
      List<Sector> sectors;
      sectors.append(sector);
      noteLogicalWindowInterest(sectors);
      List<Vec2U> regions;
      {
        RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
        if (m_logicalSectorRuntime)
          regions = m_logicalSectorRuntime->publishedRegions();
        WorldRegionPartition partition(WorldGeometry(m_tileArray->size()));
        if (auto region = partition.regionForSector(Vec2U(sector[0], sector[1]))) {
          for (auto const& haloRegion : logicalRegionWithHalo(partition, *region)) {
            bool found = false;
            for (auto const& existing : regions) {
              if (existing == haloRegion)
                found = true;
            }
            if (!found)
              regions.append(haloRegion);
          }
        }
      }
      publishLogicalWindow(regions, ++m_logicalWindowEpoch);
      // WorldServerThread may hold the live lock across packet handling and
      // update. Release every hold so sector threads can finish this sector.
      unsigned heldDepth = logicalWindowLiveHolds();
      resumeLogicalWindowThreads(m_logicalWindowDelta);
      for (unsigned i = 0; i < heldDepth; ++i)
        unlockLogicalWindowLive();
      bool regionFailed = false;
      while (true) {
        {
          RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
          if (logicalRegionThreadFailed()) {
            regionFailed = true;
            break;
          }
          if (sectorActive(sector)) {
            setSectorTimeToLive(sector, randomizedSectorTTL());
            break;
          }
        }
        Thread::yield();
      }
      // The lock alone keeps sector threads out of live state. Do not pause
      // them here: no later step of the tick resumes them.
      for (unsigned i = 0; i < heldDepth; ++i)
        lockLogicalWindowLive();
      if (regionFailed)
        throwIfLogicalRegionThreadFailed();
      return;
    }
    // The requesting thread only queues the sector. The generation thread
    // publishes it later, including when the worker pool is empty. Waiting
    // here would keep activateSector, init and addClient on the sector until
    // Complete.
    RecursiveMutexLocker locker(m_previewOffGenerationMutex);
    ensurePreviewOffGenerationThread();
    queueSectorActivation(sector);
    setSectorTimeToLive(sector, randomizedSectorTTL());
    return;
  } catch (std::exception const& e) {
    closeAfterFailure();
    throw WorldStorageException(strf("Failed to load sector {}", sector), e);
  }
}

void WorldStorage::queueSectorActivation(Sector sector) {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  ensurePreviewOffGenerationThread();
  noteSectorRequest(sector);
  m_prefetchQueue.remove(sector);
  if (auto p = m_sectorMetadata.ptr(sector)) {
    p->timeToLive = randomizedSectorTTL();
    // Don't bother queueing the sector if it is already fully loaded
    if (p->loadLevel == SectorLoadLevel::Loaded && p->generationLevel == SectorGenerationLevel::Complete)
      return;
  }

  auto p = m_generationQueue.insert(sector, m_generationQueueTimeToLive);
  if (p.second || !m_generationRequests.ptr(sector)) {
    m_generationRequests[sector] = GenerationRequest{++m_generationRequestSequence, Time::monotonicTime()};
    if (p.second) {
      recordGenerationRequest(sector, "admitted");
    } else {
      // A queued sector must always have an identity.  Do not manufacture one
      // while merely observing the queue: a renewed activation is the safe
      // lifecycle boundary for recovering an orphaned entry.
      if (m_explorationProfile)
        m_explorationProfile->count("generation.requests.identityRecovered");
      recordGenerationRequest(sector, "identityRecovered");
    }
  }
  if (m_performanceSamplingEnabled)
    m_performancePeakQueuedSectors = max(m_performancePeakQueuedSectors, m_generationQueue.size());
  p.first->second = m_generationQueueTimeToLive;
  m_generationQueue.toFront(p.first);
  previewOffLocker.unlock();
  noteWorldGenerationProgress();
}

void WorldStorage::queueSectorPrefetch(Sector sector) {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  if (!m_tileArray->sectorValid(sector) || m_generationQueue.contains(sector))
    return;
  if (auto metadata = m_sectorMetadata.ptr(sector)) {
    if (metadata->generationLevel >= SectorGenerationLevel::BaseTiles)
      return;
  }
  auto inserted = m_prefetchQueue.insert(sector, m_generationQueueTimeToLive);
  inserted.first->second = m_generationQueueTimeToLive;
  if (!m_sectorRequestsTracked || !m_requestedSectors.contains(sector))
    m_advanceOnlySectors.add(sector);
  previewOffLocker.unlock();
  noteWorldGenerationProgress();
}

void WorldStorage::triggerTerraformSector(Sector sector) {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  if (!m_tileArray->sectorValid(sector))
    return;
  m_terraformQueue.add(sector);
  if (!m_logicalWindowPreview)
    ensurePreviewOffGenerationThread();
  previewOffLocker.unlock();
  noteWorldGenerationProgress();
}

bool WorldStorage::terraformWorkPending() const {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  if (!m_terraformQueue.empty())
    return true;
  for (auto const& entry : m_sectorMetadata) {
    if (entry.second.generationLevel == SectorGenerationLevel::Terraform)
      return true;
  }
  return false;
}

bool WorldStorage::terraformSectorFlagged(Sector const& sector) const {
  if (auto level = sectorGenerationLevel(sector))
    return *level == SectorGenerationLevel::Terraform || *level == SectorGenerationLevel::Complete;
  return false;
}

void WorldStorage::processTerraformQueue() {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  if (m_terraformQueue.empty())
    return;
  List<Sector> pending = m_terraformQueue.values();
  for (auto const& sector : pending) {
    try {
      loadSectorToLevel(sector, SectorLoadLevel::Loaded);
      auto metadata = m_sectorMetadata.ptr(sector);
      if (!metadata || metadata->loadLevel < SectorLoadLevel::Loaded)
        continue;
      if (metadata->generationLevel < SectorGenerationLevel::Complete)
        generateSectorToLevel(sector, SectorGenerationLevel::Complete, NPos, false, highest<double>());
      metadata = m_sectorMetadata.ptr(sector);
      if (!metadata || metadata->generationLevel < SectorGenerationLevel::Complete)
        continue;
      metadata->generationLevel = SectorGenerationLevel::Terraform;
      m_tileArray->markSectorDirty(sector);
      m_terraformQueue.remove(sector);
      // A sector that was already complete is not queued again by activation.
      // The biome is reapplied only after the template change, on a later pass.
      // Do not call queueSectorActivation here: this thread already holds the
      // generation lock, and request tracking takes the live lock. A waiter
      // that holds the live lock and then asks whether the sector is active
      // would deadlock.
      auto queued = m_generationQueue.insert(sector, m_generationQueueTimeToLive);
      queued.first->second = m_generationQueueTimeToLive;
      m_generationQueue.toFront(queued.first);
    } catch (std::exception const& e) {
      closeAfterFailure();
      throw WorldStorageException(strf("Failed to terraform sector {}", sector), e);
    }
  }
  if (m_terraformQueue.empty() && m_generatorFacade)
    m_generatorFacade->terraformQueueDrained();
}

RpcPromise<Vec2I> WorldStorage::enqueuePlacement(List<BiomeItemDistribution> distributions, Maybe<DungeonId> id) {
  return m_generatorFacade->enqueuePlacement(std::move(distributions), id);
}

void WorldStorage::setGenerationProfilingEnabled(bool enabled) {
  m_generationProfilingEnabled = enabled;
  m_generationProfile = {};
}

void WorldStorage::setExplorationProfile(ExplorationProfilePtr profile) {
  m_explorationProfile = std::move(profile);
}

void WorldStorage::setPerformanceSamplingEnabled(bool enabled) {
  m_performanceSamplingEnabled = enabled;
  m_performancePeakQueuedSectors = enabled ? m_generationQueue.size() : 0;
  m_performanceLateCompletedSectors = 0;
  m_performanceMaximumQueuedSeconds = 0;
}

Json WorldStorage::generationProfilingData() const {
  static constexpr std::array<char const*, GenerationProfileStageCount> stageNames{{
    "baseTiles",
    "microDungeons",
    "caveLiquid",
    "finalize",
    "terraform"
  }};

  JsonObject profile;
  for (size_t i = 0; i < stageNames.size(); ++i) {
    auto const& timing = m_generationProfile[i];
    JsonObject stage;
    stage.set("samples", timing.samples);
    stage.set("totalMilliseconds", timing.totalSeconds * 1000.0);
    stage.set("meanMilliseconds", timing.samples ? timing.totalSeconds * 1000.0 / timing.samples : 0.0);
    stage.set("maximumMilliseconds", timing.maximumSeconds * 1000.0);
    profile.set(stageNames[i], std::move(stage));
  }
  return profile;
}

void WorldStorage::sampleSectorHeatMapQueues() const {
  if (!SectorHeatMapExtra::enabled())
    return;
  // Rank weight: front of queue = higher load. Prefetch counts at half weight.
  size_t rank = m_generationQueue.size();
  for (auto const& entry : m_generationQueue) {
    float weight = (float)rank + max(0.0f, entry.second);
    SectorHeatMapExtra::noteSectorQueueLoad(entry.first[0], entry.first[1], weight);
    if (rank > 0)
      --rank;
  }
  for (auto const& entry : m_prefetchQueue) {
    SectorHeatMapExtra::noteSectorQueueLoad(entry.first[0], entry.first[1],
        0.5f + max(0.0f, entry.second) * 0.25f);
  }
}

WorldGenerationQueueSnapshot WorldStorage::generationQueueSnapshot(double overdueSeconds) {
  WorldGenerationQueueSnapshot snapshot;
  snapshot.queuedSectors = m_generationQueue.size();
  snapshot.prefetchedSectors = m_prefetchQueue.size();
  snapshot.peakQueuedSectors = m_performancePeakQueuedSectors;
  snapshot.lateCompletedSectors = m_performanceLateCompletedSectors;
  double now = Time::monotonicTime();
  for (auto const& entry : m_generationRequests) {
    if (!m_generationQueue.contains(entry.first))
      continue;
    double age = max(0.0, now - entry.second.queuedAt);
    snapshot.oldestQueuedSeconds = max(snapshot.oldestQueuedSeconds, age);
    if (age >= overdueSeconds)
      ++snapshot.overdueSectors;
  }
  snapshot.maximumQueuedSeconds = max(m_performanceMaximumQueuedSeconds, snapshot.oldestQueuedSeconds);
  m_performancePeakQueuedSectors = m_generationQueue.size();
  m_performanceLateCompletedSectors = 0;
  m_performanceMaximumQueuedSeconds = snapshot.oldestQueuedSeconds;
  return snapshot;
}

void WorldStorage::recordGenerationProfile(size_t stage, double elapsedSeconds) {
  if (!m_generationProfilingEnabled)
    return;

  auto& timing = m_generationProfile[stage];
  ++timing.samples;
  timing.totalSeconds += elapsedSeconds;
  timing.maximumSeconds = max(timing.maximumSeconds, elapsedSeconds);
}

Maybe<float> WorldStorage::sectorTimeToLive(Sector sector) const {
  if (auto p = m_sectorMetadata.ptr(sector))
    return p->timeToLive;
  return {};
}

bool WorldStorage::setSectorTimeToLive(Sector sector, float newTimeToLive) {
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  if (auto p = m_sectorMetadata.ptr(sector)) {
    p->timeToLive = newTimeToLive;
    return true;
  }
  return false;
}

void WorldStorage::noteWireInterest(WireInterest const& interest) {
  // Sector map keys are Vec2S (non-negative world sector coords).
  Sector sector((size_t)interest.sector.sx, (size_t)interest.sector.sy);
  auto* meta = m_sectorMetadata.ptr(sector);
  if (!meta)
    return; // do not create

  // Never call loadSectorToLevel here (even when loadLevel == None).
  float desired = (float)interest.desiredTtl;
  float randomizedCap = randomizedSectorTTL();
  float capped = desired < randomizedCap ? desired : randomizedCap;
  float next = meta->timeToLive > capped ? meta->timeToLive : capped;
  setSectorTimeToLive(sector, next);
}

Maybe<Vec2F> WorldStorage::findUniqueEntity(String const& uniqueId) {
  Maybe<Vec2F> position;
  if (!tryFindUniqueEntity(uniqueId, position))
    return {};
  return position;
}

bool WorldStorage::tryFindUniqueEntity(String const& uniqueId, Maybe<Vec2F>& position) {
  position = {};
  if (auto entity = m_entityMap->entity(m_entityMap->uniqueEntityId(uniqueId))) {
    position = entity->position();
    return true;
  }

  // Only return the unique index entry for the entity IF that stored sector is
  // not loaded, if the stored sector is loaded then the entity ought to have
  // been in the live entity map.
  Maybe<SectorAndPosition> sectorAndPosition;
  if (!tryGetUniqueIndexEntry(uniqueId, sectorAndPosition))
    return false;
  if (sectorAndPosition && m_sectorMetadata.value(sectorAndPosition->first).loadLevel < SectorLoadLevel::Entities)
    position = sectorAndPosition->second;
  return true;
}

EntityId WorldStorage::loadUniqueEntity(String const& uniqueId) {
  EntityId entityId = m_entityMap->uniqueEntityId(uniqueId);
  if (entityId != NullEntityId)
    return entityId;

  Maybe<SectorAndPosition> sectorAndPosition;
  if (!tryGetUniqueIndexEntry(uniqueId, sectorAndPosition) || !sectorAndPosition)
    return {};

  // One call starts or advances the disk load. Installation stays for a later
  // call, so this lookup does not wait until the sector is loaded.
  loadSector(sectorAndPosition->first);
  return m_entityMap->uniqueEntityId(uniqueId);
}

EntityId WorldStorage::loadUniqueEntityAndWait(String const& uniqueId) {
  // A pending index read makes loadUniqueEntity return NullEntityId. Keep
  // advancing until the entity is installed or the unique id is known missing.
  while (uniqueEntityLoadPending(uniqueId))
    waitForDiskProgress();
  return loadUniqueEntity(uniqueId);
}

void WorldStorage::waitForDiskProgress() {
  MutexLocker locker(m_diskMutex);
  if (m_diskFailure)
    std::rethrow_exception(m_diskFailure);
  if (m_diskStop)
    throw WorldStorageException("WorldStorage disk thread stopped before the unique entity load finished");
  // A short timeout covers a completion that raced with this wait, and a load
  // that is waiting on a free slot rather than on the disk thread.
  m_diskCv.wait(m_diskMutex, 5);
}

bool WorldStorage::uniqueEntityLoadPending(String const& uniqueId) {
  if (m_entityMap->uniqueEntityId(uniqueId) != NullEntityId)
    return false;

  Maybe<SectorAndPosition> sectorAndPosition;
  if (!tryGetUniqueIndexEntry(uniqueId, sectorAndPosition))
    return true;
  if (!sectorAndPosition)
    return false;

  if (sectorLoadLevel(sectorAndPosition->first) < SectorLoadLevel::Loaded)
    loadSector(sectorAndPosition->first);
  if (m_entityMap->uniqueEntityId(uniqueId) != NullEntityId)
    return false;
  return sectorLoadLevel(sectorAndPosition->first) < SectorLoadLevel::Loaded;
}

void WorldStorage::generateQueue(Maybe<size_t> sectorGenerationLevelLimit, double timeLimit,
    function<bool(Sector, Sector)> sectorOrdering) {
  if (m_logicalWindowPreview)
    return;
  RecursiveMutexLocker previewOffLocker(m_previewOffGenerationMutex);
  processTerraformQueue();
  STAR_TRACE_ZONE("WorldStorage generate queue");
  try {
    double visiblePassStart = Time::monotonicTime();
    size_t queueDepthAtStart = m_generationQueue.size();
    size_t readyCommittedThisPass = 0;
    size_t completedThisPass = 0;
    size_t levelsAdvancedThisPass = 0;
    double generationDeadline = Time::monotonicTime() + max(0.0, timeLimit);
    if (m_explorationProfile && !m_generationQueue.empty()) {
      m_explorationProfile->count("generation.queueDepthSamples");
      m_explorationProfile->count("generation.queueDepthTotal", m_generationQueue.size());
      double now = Time::monotonicTime();
      double oldestQueuedAt = now;
      uint64_t oldestSequence = 0;
      Maybe<Sector> oldestSector;
      for (auto const& entry : m_generationRequests) {
        if (!m_generationQueue.contains(entry.first))
          continue;
        if (!oldestSector || entry.second.sequence < oldestSequence) {
          oldestQueuedAt = entry.second.queuedAt;
          oldestSequence = entry.second.sequence;
          oldestSector = entry.first;
        }
      }
      m_explorationProfile->record("generation.oldestQueuedAge", now - oldestQueuedAt);
      if (oldestSector) {
        m_explorationProfile->recordQueuedSector(Vec2I((int)(*oldestSector)[0], (int)(*oldestSector)[1]),
            now - oldestQueuedAt);
        auto sequence = oldestSequence;
        if (!m_oldestQueueDiagnosticSector || *m_oldestQueueDiagnosticSector != *oldestSector
            || m_oldestQueueDiagnosticSequence != sequence) {
          m_oldestQueueDiagnosticSector = *oldestSector;
          m_oldestQueueDiagnosticSequence = sequence;
          m_lastOldestQueueDiagnosticBucket = 0;
          m_oldestQueueAttempts = 0;
          m_oldestQueueFullAttempts = 0;
          m_oldestQueueAdvances = 0;
          m_oldestQueueBlockReason = "notSelected";
          m_oldestQueueBlockingNeighbor.reset();
        }
        // One diagnostic per ten-second age band, including the exact sector
        // and its current generation level. The queue may contain other
        // sectors that continue to make progress meanwhile.
        size_t bucket = static_cast<size_t>((now - oldestQueuedAt) / 10.0);
        if (bucket >= 1 && bucket > m_lastOldestQueueDiagnosticBucket) {
          auto metadata = m_sectorMetadata.ptr(*oldestSector);
          auto blockerMetadata = m_oldestQueueBlockingNeighbor
              ? m_sectorMetadata.ptr(*m_oldestQueueBlockingNeighbor) : nullptr;
          Logger::info("[SectorQueue] oldest={} age={:.1f}s generationLevel={} loadLevel={} queued={} attempts={} fullAttempts={} advances={} lastBlock={} blocker={} blockerLevel={} requestEpoch={} requestSequence={}",
              *oldestSector, now - oldestQueuedAt,
              metadata ? static_cast<int>(metadata->generationLevel) : -1,
              metadata ? static_cast<int>(metadata->loadLevel) : -1,
              m_generationQueue.size(), m_oldestQueueAttempts, m_oldestQueueFullAttempts,
              m_oldestQueueAdvances, m_oldestQueueBlockReason,
              m_oldestQueueBlockingNeighbor,
              blockerMetadata ? static_cast<int>(blockerMetadata->generationLevel) : -1,
              m_generationRequestEpoch, sequence);
          m_oldestQueueAttempts = 0;
          m_oldestQueueFullAttempts = 0;
          m_oldestQueueAdvances = 0;
        }
        m_lastOldestQueueDiagnosticBucket = bucket;
      } else {
        m_lastOldestQueueDiagnosticBucket = 0;
        m_oldestQueueDiagnosticSector.reset();
      }
    }
    if (sectorOrdering) {
      ExplorationProfile::Scope timing(m_explorationProfile.get(), "generation.queueSort");
      m_generationQueue.sort([&sectorOrdering](auto const& a, auto const& b) {
          return sectorOrdering(a.first, b.first);
        });
    }
    // Ordering still runs so a caller can observe its own failure. Generation
    // itself needs the facade.
    if (!m_generatorFacade)
      return;

    // Keep proximity as the normal ordering.  At a bounded interval, give the
    // oldest still-requested sector one complete-generation opportunity.  The
    // existing recursive call is responsible for its prerequisites, so they
    // inherit this attempt without independently changing queue membership.
    auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
    bool fairnessPreview = threading.getBool("generationFairnessSchedulerPreview", false);
    bool dependencyPreview = threading.getBool("generationDependencySchedulerPreview", false);
    bool visibleCompletionPreview = threading.getBool("generationVisibleCompletionPreview", false);
    // Ready worker results are owner-thread commits. Keep the legacy ordering
    // unless this preview is enabled, then reuse the authoritative activation
    // queue order (which already includes fairness/dependency promotion)
    // instead of rediscovering priority from worker completion order.
    bool readyResultSchedulerPreview = threading.getBool("generationReadyResultSchedulerPreview", false);
    auto performanceMode = threading.getString("performanceMode", "legacy");
    bool workerPreparationEnabled = threading.getUInt("sectorWorkers", 0) > 0
        || performanceMode == "adaptive" || performanceMode == "aggressive" || performanceMode == "dynamic";
    // This preview admits only the private BaseTiles stage. It deliberately
    // does not commit a worker result or run a higher stage, so a blocked
    // Complete request cannot leave available worker capacity idle merely
    // because its neighbors are not ready yet.
    bool preparationFeederPreview = workerPreparationEnabled
        && threading.getBool("generationPreparationFeederPreview", false);
    unsigned preparationFeederMilliseconds = min<unsigned>(
        threading.getUInt("generationPreparationFeederMilliseconds", 2), 8);
    unsigned preparationFeederCandidateLimit = clamp<unsigned>(
        threading.getUInt("generationPreparationFeederCandidateLimit", 32), 1, 128);
    // A Complete request recursively depends on earlier stages in neighboring
    // sectors. Those sectors are deliberately not made visible requests: doing
    // so would change their lifetime and entity-loading semantics. This opt-in
    // feeder instead uses the value-only dependency graph to expose only their
    // private BaseTiles preparation, bounded by the same feeder deadline and
    // task reservations as normal visible candidates.
    bool dependencyPreparationPreview = preparationFeederPreview
        && threading.getBool("generationDependencyPreparationPreview", false);
    unsigned dependencyPreparationRootLimit = clamp<unsigned>(
        threading.getUInt("generationDependencyPreparationRootLimit", 1), 1, 4);
    // This is deliberately narrower than BaseTiles feeding: the graph must
    // already expose MicroDungeons as a runnable frontier stage, and only the
    // pure planning producer may run. Applying a plan remains serial.
    bool dependencyMicroDungeonPreparationPreview = dependencyPreparationPreview
        && threading.getBool("generationDependencyMicroDungeonPreparationPreview", false);
    unsigned dependencyMicroDungeonCandidateLimit = clamp<unsigned>(
        threading.getUInt("generationDependencyMicroDungeonCandidateLimit", 4), 1, 16);
    // Fairness already grants an old request a bounded reserved attempt. Keep
    // that grant across the next pass by default when fairness is explicitly
    // enabled; otherwise a preceding ready-result commit can consume the
    // deadline and leave the same request repeatedly reported as notSelected.
    // The explicit key remains available to disable persistence for an A/B
    // comparison while keeping the fairness promotion itself enabled.
    bool persistentPriorityPreview = threading.getBool("generationPersistentPriorityPreview", fairnessPreview);
    unsigned fairnessInterval = min<unsigned>(max<unsigned>(
        threading.getUInt("generationFairnessIntervalPasses", 4), 1), 60);
    unsigned fairnessReserveMilliseconds = min<unsigned>(
        threading.getUInt("generationFairnessReserveMilliseconds", 2), 8);
    // Fairness samples age periodically. A request can nevertheless reach its
    // queue TTL between samples when moving quickly through new sectors. This
    // preview reserves one normal owner-thread attempt for the request with
    // the least remaining TTL inside a bounded danger window. It never renews
    // the TTL or changes the request's generation target.
    bool expiryRiskPreview = threading.getBool("generationExpiryRiskSchedulerPreview", false);
    unsigned expiryRiskMilliseconds = clamp<unsigned>(
        threading.getUInt("generationExpiryRiskMilliseconds", 3000), 250, 12000);
    bool visibleChainContinuationPreview = threading.getBool("generationVisibleChainContinuationPreview", false);
    // A blocked visible sector used to force the rest of this pass into
    // BaseTiles-only scheduling. With ready results and private preparation,
    // later visible sectors may already be able to advance independently.
    // Keep this explicitly bounded and opt-in: it changes selection attempts,
    // never ownership or concurrent publication.
    bool visibleBlockedAdvancePreview = threading.getBool("generationVisibleBlockedAdvancePreview", false);
    unsigned visibleBlockedCandidateLimit = clamp<unsigned>(
        threading.getUInt("generationVisibleBlockedCandidateLimit", 4), 1, 16);
    Maybe<WorldGenerationDependencyNode> dependencyPriority;
    Maybe<Sector> fairnessReservedSector;
    Maybe<Sector> expiryRiskReservedSector;
    Maybe<Sector> visibleChainContinuationReservedSector;
    // A continuation is created only after a visible Complete attempt made
    // real progress. Give it exactly one follow-up before scanning another
    // near-expiry request; otherwise a dense queue with short TTLs promotes a
    // risk candidate every pass and makes continuation unreachable.
    if (visibleChainContinuationPreview && m_generationVisibleChainContinuation) {
      auto const& continuation = *m_generationVisibleChainContinuation;
      auto request = m_generationRequests.ptr(continuation.sector);
      if (m_generationQueue.contains(continuation.sector) && request && request->sequence == continuation.sequence) {
        m_generationQueue.toFront(continuation.sector);
        fairnessReservedSector = continuation.sector;
        visibleChainContinuationReservedSector = continuation.sector;
        if (m_explorationProfile) {
          m_explorationProfile->count("generation.visibleChainContinuation.resumed");
          recordGenerationRequest(continuation.sector, "visibleChainContinuationResumed");
        }
      } else {
        m_generationVisibleChainContinuation.reset();
        if (m_explorationProfile)
          m_explorationProfile->count("generation.visibleChainContinuation.dropped");
      }
    }
    if (!fairnessReservedSector && expiryRiskPreview && !m_generationQueue.empty()) {
      Maybe<Sector> atRisk;
      float remainingSeconds = 0.0f;
      uint64_t atRiskSequence = 0;
      for (auto const& entry : m_generationQueue) {
        auto request = m_generationRequests.ptr(entry.first);
        if (!request || entry.second * 1000.0f > expiryRiskMilliseconds)
          continue;
        if (!atRisk || entry.second < remainingSeconds
            || (entry.second == remainingSeconds && request->sequence < atRiskSequence)) {
          atRisk = entry.first;
          remainingSeconds = entry.second;
          atRiskSequence = request->sequence;
        }
      }
      if (atRisk) {
        m_generationQueue.toFront(*atRisk);
        fairnessReservedSector = *atRisk;
        expiryRiskReservedSector = *atRisk;
        if (m_explorationProfile) {
          m_explorationProfile->count("generation.expiryRisk.promoted");
          m_explorationProfile->record("generation.expiryRisk.remaining", remainingSeconds);
          recordGenerationRequest(*atRisk, "expiryRiskPromoted");
        }
      }
    }
    // A priority that missed its reserved attempt because a preceding stage
    // consumed the deadline must survive to the next pass. The stored sequence
    // makes a later re-entry of the same coordinates a different request.
    if (!fairnessReservedSector && persistentPriorityPreview && m_generationPersistentPriority) {
      auto const& priority = *m_generationPersistentPriority;
      auto request = m_generationRequests.ptr(priority.sector);
      if (m_generationQueue.contains(priority.sector) && request && request->sequence == priority.sequence) {
        m_generationQueue.toFront(priority.sector);
        fairnessReservedSector = priority.sector;
        if (m_explorationProfile) {
          m_explorationProfile->count("generation.persistentPriority.resumed");
          recordGenerationRequest(priority.sector, "persistentPriorityResumed");
        }
      } else {
        m_generationPersistentPriority.reset();
        if (m_explorationProfile)
          m_explorationProfile->count("generation.persistentPriority.dropped");
      }
    }
    if ((fairnessPreview || dependencyPreview) && !fairnessReservedSector && !m_generationQueue.empty()
        && ++m_generationFairnessPasses % fairnessInterval == 0) {
      Maybe<Sector> oldest;
      uint64_t oldestSequence = 0;
      for (auto const& entry : m_generationRequests) {
        if (!m_generationQueue.contains(entry.first))
          continue;
        if (!oldest || entry.second.sequence < oldestSequence) {
          oldest = entry.first;
          oldestSequence = entry.second.sequence;
        }
      }
      if (oldest) {
        if (dependencyPreview) {
          auto plan = WorldGenerationDependencyGraph::build(Vec2U(*oldest),
              static_cast<uint8_t>(SectorGenerationLevel::Complete),
              [this](Vec2U const& observed) {
                List<Vec2U> result;
                for (auto const& neighbor : adjacentSectors(Sector(observed[0], observed[1])))
                  result.append(Vec2U(neighbor));
                return result;
              });
          auto analysis = WorldGenerationDependencyGraph::analyze(plan, [this](Vec2U const& observed) {
              if (auto metadata = m_sectorMetadata.ptr(Sector(observed[0], observed[1])))
                return static_cast<uint8_t>(metadata->generationLevel);
              return uint8_t(0);
            });
          if (plan.truncated) {
            if (m_explorationProfile)
              m_explorationProfile->count("generation.dependencyScheduler.truncated");
          } else {
            for (auto const& candidate : analysis.frontier) {
              Sector sector(candidate.sector[0], candidate.sector[1]);
              if (!m_generationQueue.contains(sector))
                continue;
              if (!dependencyPriority || candidate.level < dependencyPriority->level
                  || (candidate.level == dependencyPriority->level && candidate < *dependencyPriority))
                dependencyPriority = candidate;
            }
          }
          if (dependencyPriority) {
            auto prioritySector = Sector(dependencyPriority->sector[0], dependencyPriority->sector[1]);
            m_generationQueue.toFront(prioritySector);
            fairnessReservedSector = prioritySector;
            if (m_explorationProfile) {
              m_explorationProfile->count("generation.dependencyScheduler.promoted");
              recordGenerationRequest(prioritySector, "dependencyPromoted");
            }
          } else if (m_explorationProfile) {
            m_explorationProfile->count("generation.dependencyScheduler.frontierUnavailable");
          }
        }
        if (!dependencyPriority) {
          auto selected = m_generationQueue.firstKey();
          if (selected != *oldest) {
            m_generationQueue.toFront(*oldest);
            fairnessReservedSector = *oldest;
            if (m_explorationProfile) {
              m_explorationProfile->count("generation.fairness.promoted");
              recordGenerationRequest(*oldest, "fairnessPromoted");
            }
          } else if (m_explorationProfile) {
            m_explorationProfile->count("generation.fairness.alreadySelected");
            fairnessReservedSector = *oldest;
          } else {
            fairnessReservedSector = *oldest;
          }
        }
      }
    }

    if (persistentPriorityPreview && fairnessReservedSector && !m_generationPersistentPriority
        && !visibleChainContinuationReservedSector) {
      if (auto request = m_generationRequests.ptr(*fairnessReservedSector)) {
        m_generationPersistentPriority = PersistentGenerationPriority{*fairnessReservedSector, request->sequence};
        if (m_explorationProfile) {
          m_explorationProfile->count("generation.persistentPriority.stored");
          recordGenerationRequest(*fairnessReservedSector, "persistentPriorityStored");
        }
      }
    }

    // Observe an oldest-request opportunity without changing execution order.
    // Identity exists without instrumentation; the extra scan is diagnostic only.
    if (m_explorationProfile && m_explorationProfile->regionalDetailsEnabled() && !m_generationQueue.empty()) {
      auto selected = m_generationQueue.firstKey();
      Maybe<Sector> oldest;
      uint64_t oldestSequence = 0;
      for (auto const& entry : m_generationRequests) {
        if (!m_generationQueue.contains(entry.first))
          continue;
        if (!oldest || entry.second.sequence < oldestSequence) {
          oldest = entry.first;
          oldestSequence = entry.second.sequence;
        }
      }
      m_explorationProfile->count("generation.selection.samples");
      if (!m_generationRequests.ptr(selected))
        m_explorationProfile->count("generation.selection.headWithoutIdentity");
      else
        recordGenerationRequest(selected, "selectedHead");
      if (oldest && *oldest != selected)
        m_explorationProfile->count("generation.selection.oldestDiffers");
      if (oldest)
        recordGenerationRequest(*oldest, "shadowOldest");
    }

    // This is a bounded shadow of the recursive prerequisite rule below.  It
    // observes a bounded prefix of queued sectors only and never changes queue order,
    // loading, generation or worker admission.  The data identifies whether a
    // future regional scheduler is blocked by stage prerequisites rather than
    // by its own policy.
    if (m_explorationProfile && m_explorationProfile->regionalDetailsEnabled() && !m_generationQueue.empty()) {
      ExplorationProfile::Scope timing(m_explorationProfile.get(), "generation.dependencies.observe");
      static constexpr size_t MaxObservedRoots = 8;
      List<WorldGenerationDependencyNode> roots;
      for (auto const& entry : m_generationQueue) {
        roots.append(WorldGenerationDependencyNode{Vec2U(entry.first), static_cast<uint8_t>(SectorGenerationLevel::Complete)});
        if (roots.size() == MaxObservedRoots)
          break;
      }
      auto rootCount = roots.size();
      auto plan = WorldGenerationDependencyGraph::build(std::move(roots),
          [this](Vec2U const& observed) {
            List<Vec2U> result;
            auto neighbors = adjacentSectors(Sector(observed[0], observed[1]));
            for (auto const& neighbor : neighbors)
              result.append(Vec2U(neighbor[0], neighbor[1]));
            return result;
          });
      auto analysis = WorldGenerationDependencyGraph::analyze(plan, [this](Vec2U const& observed) {
          if (auto metadata = m_sectorMetadata.ptr(Sector(observed[0], observed[1])))
            return static_cast<uint8_t>(metadata->generationLevel);
          return uint8_t(0);
        });
      m_explorationProfile->count("generation.dependencies.samples");
      m_explorationProfile->count("generation.dependencies.roots", rootCount);
      m_explorationProfile->count("generation.dependencies.nodes", plan.nodes.size());
      m_explorationProfile->count("generation.dependencies.edges", plan.edges.size());
      m_explorationProfile->count("generation.dependencies.satisfied", analysis.satisfiedNodes);
      m_explorationProfile->count("generation.dependencies.runnable", analysis.runnableNodes);
      m_explorationProfile->count("generation.dependencies.blocked", analysis.blockedNodes);
      m_explorationProfile->count("generation.dependencies.directBlockers", analysis.directBlockers);
      m_explorationProfile->count("generation.dependencies.frontier", analysis.frontier.size());
      if (plan.truncated)
        m_explorationProfile->count("generation.dependencies.truncated");
    }

    // Drain already loaded BaseTiles before admitting more work. These jobs
    // have no neighbor-generation prerequisites; routing them through
    // generateSectorToLevel would also load entities in prefetched sectors.
    auto readySectors = m_generatorFacade->readyBaseTileSectors(this);
    if (readyResultSchedulerPreview) {
      HashMap<Sector, size_t> queueRanks;
      size_t rank = 0;
      for (auto const& entry : m_generationQueue)
        queueRanks[entry.first] = rank++;
      // A visible request is committed in the same order the owner will use
      // for its next generation attempt. Background prefetch has no request
      // identity, so coordinates provide a stable deterministic tie-break.
      std::sort(readySectors.begin(), readySectors.end(), [&](Sector const& a, Sector const& b) {
        auto aRank = queueRanks.ptr(a);
        auto bRank = queueRanks.ptr(b);
        if (bool(aRank) != bool(bRank))
          return bool(aRank);
        if (aRank && *aRank != *bRank)
          return *aRank < *bRank;
        return a < b;
      });
    } else if (visibleCompletionPreview) {
      // A ready result for an activated sector unblocks its next generation
      // stage. Keep those results ahead of background prefetch results, while
      // retaining the normal distance order within each class.
      std::stable_sort(readySectors.begin(), readySectors.end(), [&](Sector const& a, Sector const& b) {
        bool aVisible = m_generationQueue.contains(a);
        bool bVisible = m_generationQueue.contains(b);
        if (aVisible != bVisible)
          return aVisible;
        return sectorOrdering ? sectorOrdering(a, b) : false;
      });
    } else if (sectorOrdering) {
      std::sort(readySectors.begin(), readySectors.end(), sectorOrdering);
    }
    // A promoted request used to be able to remain unattempted when commits
    // of already prepared BaseTiles consumed the complete generation budget.
    // Reserve only the tail of a promoted pass: the normal path keeps its
    // existing deadline and this remains bounded by generationDeadline.
    double readyResultDeadline = generationDeadline;
    if (fairnessReservedSector && fairnessReserveMilliseconds > 0) {
      readyResultDeadline = worldGenerationReadyResultDeadline(Time::monotonicTime(),
          generationDeadline, true, fairnessReserveMilliseconds);
      if (m_explorationProfile) {
        m_explorationProfile->count("generation.fairness.reservePasses");
        if (expiryRiskReservedSector)
          m_explorationProfile->count("generation.expiryRisk.reservePasses");
      }
    }
    Maybe<Sector> visibleReadySector;
    for (auto const& sector : readySectors) {
      if (sectorGenerationLevelLimit && *sectorGenerationLevelLimit == 0)
        break;
      if (Time::monotonicTime() >= readyResultDeadline) {
        if (fairnessReservedSector && readyResultDeadline < generationDeadline && m_explorationProfile)
          m_explorationProfile->count("generation.fairness.readyCommitDeferred");
        break;
      }
      auto metadata = m_sectorMetadata.ptr(sector);
      if (!metadata || metadata->loadLevel < SectorLoadLevel::Tiles
          || metadata->generationLevel >= SectorGenerationLevel::BaseTiles)
        continue;
      bool readyVisible = m_generationQueue.contains(sector);
      if (m_explorationProfile) {
        m_explorationProfile->count(readyVisible
            ? "generation.readyResults.selectedVisible"
            : "generation.readyResults.selectedPrefetch");
        if (readyResultSchedulerPreview && readyVisible)
          m_explorationProfile->count("generation.readyResults.selectedByQueuePriority");
      }
      ExplorationProfile::Scope timing(m_explorationProfile.get(), "generation.baseTiles");
      GenerationMetricCall metric;
      auto result = m_generatorFacade->generateSectorLevel(this, sector, SectorGenerationLevel::BaseTiles, true);
      metric.finish(SectorGenerationLevel::BaseTiles, result.complete, false);
      timing.stop();
      if (!result.complete)
        continue;
      metadata->generationLevel = SectorGenerationLevel::BaseTiles;
      m_tileArray->markSectorDirty(sector);
      m_prefetchQueue.remove(sector);
      if (sectorGenerationLevelLimit)
        --*sectorGenerationLevelLimit;
      if (result.workerElapsedSeconds) {
        recordGenerationProfile(0, *result.workerElapsedSeconds);
        if (m_explorationProfile)
          m_explorationProfile->record("generation.baseTiles.worker", *result.workerElapsedSeconds);
        if (SectorHeatMapExtra::enabled())
          SectorHeatMapExtra::noteSectorCpuTick(sector[0], sector[1], (float)*result.workerElapsedSeconds);
      }
      if (m_explorationProfile)
        m_explorationProfile->count("generation.baseTiles.readyResultsCommitted");
      if ((visibleCompletionPreview || readyResultSchedulerPreview) && readyVisible) {
        if (!visibleReadySector)
          visibleReadySector = sector;
        if (m_explorationProfile)
          m_explorationProfile->count("generation.visibleCompletion.readyResults");
      }
      ++readyCommittedThisPass;
      ++levelsAdvancedThisPass;
    }

    // A committed BaseTiles result satisfies the first prerequisite of its
    // activated sector. Promote the closest such sector for one normal
    // complete-generation attempt. Fairness reservations take precedence so
    // an old request cannot lose the budget it was explicitly granted.
    if (visibleReadySector && !fairnessReservedSector) {
      m_generationQueue.toFront(*visibleReadySector);
      if (m_explorationProfile) {
        m_explorationProfile->count("generation.visibleCompletion.promoted");
        recordGenerationRequest(*visibleReadySector, "baseTilesSatisfied");
      }
    }

    // A MicroDungeons worker already produced only an immutable plan. Draining
    // a completed plan here lets its visible sector continue immediately,
    // rather than waiting until a later full-queue traversal happens to poll
    // the same sector. The owner still revalidates and applies every tile,
    // entity and placement effect through generateSectorLevel.
    bool microDungeonReadyResultSchedulerPreview = readyResultSchedulerPreview
        && threading.getBool("generationMicroDungeonReadyResultSchedulerPreview", false);
    if (microDungeonReadyResultSchedulerPreview) {
      auto readyMicroDungeonSectors = m_generatorFacade->readyMicroDungeonPlanSectors(this);
      HashMap<Sector, size_t> queueRanks;
      size_t rank = 0;
      for (auto const& entry : m_generationQueue)
        queueRanks[entry.first] = rank++;
      std::sort(readyMicroDungeonSectors.begin(), readyMicroDungeonSectors.end(), [&](Sector const& a, Sector const& b) {
        auto aRank = queueRanks.ptr(a);
        auto bRank = queueRanks.ptr(b);
        if (bool(aRank) != bool(bRank))
          return bool(aRank);
        if (aRank && *aRank != *bRank)
          return *aRank < *bRank;
        return a < b;
      });
      for (auto const& sector : readyMicroDungeonSectors) {
        if ((sectorGenerationLevelLimit && *sectorGenerationLevelLimit == 0)
            || Time::monotonicTime() >= generationDeadline)
          break;
        // Only an activated sector is eligible. A speculative plan for a
        // support sector remains pending until the normal dependency path
        // owns that sector's generation lifetime.
        if (!m_generationQueue.contains(sector))
          continue;
        auto metadata = m_sectorMetadata.ptr(sector);
        if (!metadata || metadata->loadLevel < SectorLoadLevel::Tiles
            || metadata->generationLevel != SectorGenerationLevel::BaseTiles)
          continue;
        if (m_explorationProfile)
          m_explorationProfile->count("generation.microDungeonPlan.readyResultsSelectedVisible");
        ExplorationProfile::Scope timing(m_explorationProfile.get(), "generation.microDungeonPlan.readyResultApply");
        GenerationMetricCall metric;
        auto result = m_generatorFacade->generateSectorLevel(this, sector, SectorGenerationLevel::MicroDungeons, true);
        metric.finish(SectorGenerationLevel::MicroDungeons, result.complete, false);
        timing.stop();
        if (!result.complete)
          continue;
        metadata->generationLevel = SectorGenerationLevel::MicroDungeons;
        m_tileArray->markSectorDirty(sector);
        if (sectorGenerationLevelLimit)
          --*sectorGenerationLevelLimit;
        if (m_explorationProfile)
          m_explorationProfile->count("generation.microDungeonPlan.readyResultsCommitted");
        ++levelsAdvancedThisPass;
      }
    }

    // The regular queue traversal couples admission with attempts to advance
    // Complete and its neighbor prerequisites. Take a bounded snapshot of the
    // current order and admit independent BaseTiles separately. Loading only
    // to Tiles preserves the no-entity contract used by background prefetch;
    // the worker reservation remains the authority for task and byte limits.
    if (preparationFeederPreview && !m_generationQueue.empty() && preparationFeederMilliseconds > 0) {
      ExplorationProfile::Scope timing(m_explorationProfile.get(), "generation.preparationFeeder");
      List<Sector> candidates;
      List<Sector> microDungeonCandidates;
      auto appendCandidate = [&](Sector const& sector) {
        if (candidates.size() >= preparationFeederCandidateLimit
            || std::find(candidates.begin(), candidates.end(), sector) != candidates.end())
          return;
        candidates.append(sector);
      };
      auto appendMicroDungeonCandidate = [&](Sector const& sector) {
        if (microDungeonCandidates.size() >= dependencyMicroDungeonCandidateLimit
            || std::find(microDungeonCandidates.begin(), microDungeonCandidates.end(), sector) != microDungeonCandidates.end())
          return;
        microDungeonCandidates.append(sector);
      };
      if (dependencyPreparationPreview) {
        static constexpr size_t DependencyPreparationMaxNodes = 512;
        size_t roots = 0;
        for (auto const& entry : m_generationQueue) {
          if (roots++ >= dependencyPreparationRootLimit || candidates.size() >= preparationFeederCandidateLimit)
            break;
          // Preserve the activated root ahead of its support ring. This also
          // makes the preview useful for a sector whose neighbors were already
          // prepared before the graph observation.
          appendCandidate(entry.first);
          if (m_explorationProfile)
            m_explorationProfile->count("generation.preparationFeeder.dependencyRoots");
          auto plan = WorldGenerationDependencyGraph::build(Vec2U(entry.first),
              static_cast<uint8_t>(SectorGenerationLevel::Complete),
              [this](Vec2U const& observed) {
                List<Vec2U> result;
                for (auto const& neighbor : adjacentSectors(Sector(observed[0], observed[1])))
                  result.append(Vec2U(neighbor));
                return result;
              }, DependencyPreparationMaxNodes);
          if (plan.truncated) {
            // A partial graph must never authorize extra preparation: it may
            // omit an earlier dependency and would make observed priority
            // misleading. The ordinary visible feeder remains the fallback.
            if (m_explorationProfile)
              m_explorationProfile->count("generation.preparationFeeder.dependencyPlanTruncated");
            continue;
          }
          auto analysis = WorldGenerationDependencyGraph::analyze(plan, [this](Vec2U const& observed) {
              if (auto metadata = m_sectorMetadata.ptr(Sector(observed[0], observed[1])))
                return static_cast<uint8_t>(metadata->generationLevel);
              return uint8_t(0);
            });
          if (m_explorationProfile) {
            m_explorationProfile->count("generation.preparationFeeder.dependencyPlans");
            m_explorationProfile->count("generation.preparationFeeder.dependencyFrontier", analysis.frontier.size());
          }
          // Frontier nodes have all earlier graph prerequisites satisfied. Only
          // BaseTiles is worker-safe in this preview; later stages retain the
          // current owner-thread contract and will be attempted normally.
          for (auto const& node : analysis.frontier) {
            if (node.level == static_cast<uint8_t>(SectorGenerationLevel::BaseTiles))
              appendCandidate(Sector(node.sector[0], node.sector[1]));
            else if (dependencyMicroDungeonPreparationPreview
                && node.level == static_cast<uint8_t>(SectorGenerationLevel::MicroDungeons))
              appendMicroDungeonCandidate(Sector(node.sector[0], node.sector[1]));
          }
        }
      }
      for (auto const& entry : m_generationQueue) {
        appendCandidate(entry.first);
        if (candidates.size() >= preparationFeederCandidateLimit)
          break;
      }
      double feederDeadline = min(generationDeadline,
          Time::monotonicTime() + preparationFeederMilliseconds / 1000.0);
      if (m_explorationProfile)
        m_explorationProfile->count("generation.preparationFeeder.passes");
      for (auto const& sector : candidates) {
        if (Time::monotonicTime() >= feederDeadline) {
          if (m_explorationProfile)
            m_explorationProfile->count("generation.preparationFeeder.deadlineReached");
          break;
        }
        // Dependency candidates intentionally need not be queue members: they
        // inherit priority for private BaseTiles work only, not activation.
        if (m_explorationProfile)
          m_explorationProfile->count("generation.preparationFeeder.candidatesExamined");
        auto metadata = m_sectorMetadata.ptr(sector);
        if (metadata && metadata->generationLevel >= SectorGenerationLevel::BaseTiles)
          continue;
        loadSectorToLevel(sector, SectorLoadLevel::Tiles);
        metadata = m_sectorMetadata.ptr(sector);
        if (!metadata || metadata->loadLevel < SectorLoadLevel::Tiles
            || metadata->generationLevel >= SectorGenerationLevel::BaseTiles)
          continue;
        if (m_explorationProfile)
          m_explorationProfile->count("generation.preparationFeeder.baseTilesAttempted");
        if (m_generatorFacade->admitBaseTilesPreparation(this, sector)) {
          if (m_explorationProfile)
            m_explorationProfile->count("generation.preparationFeeder.baseTilesAdmitted");
        }
      }
      for (auto const& sector : microDungeonCandidates) {
        if (Time::monotonicTime() >= feederDeadline) {
          if (m_explorationProfile)
            m_explorationProfile->count("generation.preparationFeeder.deadlineReached");
          break;
        }
        auto metadata = m_sectorMetadata.ptr(sector);
        if (!metadata || metadata->generationLevel < SectorGenerationLevel::BaseTiles
            || metadata->generationLevel >= SectorGenerationLevel::MicroDungeons)
          continue;
        if (m_explorationProfile)
          m_explorationProfile->count("generation.preparationFeeder.microDungeonPlanAttempted");
        if (m_generatorFacade->admitMicroDungeonPlanPreparation(this, sector)) {
          if (m_explorationProfile)
            m_explorationProfile->count("generation.preparationFeeder.microDungeonPlanAdmitted");
        }
      }
    }

    bool schedulingOnly = false;
    size_t visitedSectors = 0;
    bool dependencyPriorityAttempted = false;
    bool fairnessReservedAttempted = false;
    bool expiryRiskReservedAttempted = false;
    bool visibleChainContinuationReservedAttempted = false;
    WorldGenerationPass<Sector> pass(visibleBlockedAdvancePreview, visibleBlockedCandidateLimit);
    size_t repeatedCandidates = 0;
    while (!m_generationQueue.empty()) {
      if ((sectorGenerationLevelLimit && *sectorGenerationLevelLimit == 0) || Time::monotonicTime() >= generationDeadline)
        break;

      auto sector = m_generationQueue.firstKey();
      if (!pass.tryVisit(sector)) {
        m_generationQueue.toBack(sector);
        if (m_explorationProfile)
          m_explorationProfile->count("generation.visibleBlockedAdvance.repeatedCandidateSkipped");
        if (++repeatedCandidates >= m_generationQueue.size()) {
          if (m_explorationProfile)
            m_explorationProfile->count("generation.visibleBlockedAdvance.distinctCandidatesExhausted");
          break;
        }
        continue;
      }
      repeatedCandidates = 0;
      bool dependencyTarget = !schedulingOnly && dependencyPriority && !dependencyPriorityAttempted
          && sector == Sector(dependencyPriority->sector[0], dependencyPriority->sector[1]);
      bool fairnessReservedTarget = !schedulingOnly && fairnessReservedSector && !fairnessReservedAttempted
          && sector == *fairnessReservedSector;
      bool expiryRiskReservedTarget = !schedulingOnly && expiryRiskReservedSector && !expiryRiskReservedAttempted
          && sector == *expiryRiskReservedSector;
      bool visibleChainContinuationReservedTarget = !schedulingOnly && visibleChainContinuationReservedSector
          && !visibleChainContinuationReservedAttempted && sector == *visibleChainContinuationReservedSector;
      auto targetLevel = schedulingOnly ? SectorGenerationLevel::BaseTiles
          : dependencyTarget ? static_cast<SectorGenerationLevel>(dependencyPriority->level)
                             : SectorGenerationLevel::Complete;
      m_traceOldestQueueAttempt = m_explorationProfile && m_oldestQueueDiagnosticSector
          && sector == *m_oldestQueueDiagnosticSector;
      if (m_traceOldestQueueAttempt) {
        ++m_oldestQueueAttempts;
        if (!schedulingOnly)
          ++m_oldestQueueFullAttempts;
        m_oldestQueueBlockReason = "none";
        m_oldestQueueBlockRecorded = false;
        m_oldestQueueBlockingNeighbor.reset();
      }
      // Unlike the oldest-request log, this bounded regional trace covers
      // every real Complete attempt. The recursive generator writes only the
      // first blocker, which is the prerequisite currently preventing visible
      // delivery rather than a later consequence of that block.
      m_traceVisibleQueueAttempt = m_explorationProfile && m_explorationProfile->regionalDetailsEnabled()
          && !schedulingOnly && targetLevel == SectorGenerationLevel::Complete;
      if (m_traceVisibleQueueAttempt) {
        m_visibleQueueBlockReason = "none";
        m_visibleQueueBlockRecorded = false;
        m_visibleQueueBlockingNeighbor.reset();
        m_explorationProfile->count("generation.visibleAttempt.completeAttempted");
        recordGenerationRequest(sector, "visibleCompleteAttempted");
      }
      auto p = generateSectorToLevel(sector, targetLevel,
          sectorGenerationLevelLimit.value(NPos), true, generationDeadline);
      if (m_traceVisibleQueueAttempt) {
        if (p.first) {
          m_explorationProfile->count("generation.visibleAttempt.completeFinished");
          recordGenerationRequest(sector, "visibleCompleteFinished");
        } else {
          auto reason = m_visibleQueueBlockReason;
          m_explorationProfile->count(strf("generation.visibleAttempt.blocked.{}", reason).c_str());
          recordGenerationRequest(sector, strf("visibleBlocked.{}", reason).c_str());
        }
      }
      m_traceVisibleQueueAttempt = false;
      if (dependencyTarget)
        dependencyPriorityAttempted = true;
      if (fairnessReservedTarget) {
        fairnessReservedAttempted = true;
        if (expiryRiskReservedTarget)
          expiryRiskReservedAttempted = true;
        if (visibleChainContinuationReservedTarget) {
          visibleChainContinuationReservedAttempted = true;
          m_generationVisibleChainContinuation.reset();
          if (m_explorationProfile)
            m_explorationProfile->count("generation.visibleChainContinuation.attempted");
        }
        if (persistentPriorityPreview && m_generationPersistentPriority
            && m_generationPersistentPriority->sector == sector) {
          m_generationPersistentPriority.reset();
          if (m_explorationProfile)
            m_explorationProfile->count("generation.persistentPriority.attempted");
        }
        if (m_explorationProfile) {
          m_explorationProfile->count("generation.fairness.reservedAttempted");
          if (p.second)
            m_explorationProfile->count("generation.fairness.reservedAdvanced");
          if (expiryRiskReservedTarget) {
            m_explorationProfile->count("generation.expiryRisk.reservedAttempted");
            if (p.second)
              m_explorationProfile->count("generation.expiryRisk.reservedAdvanced");
          }
        }
      }
      if (m_traceOldestQueueAttempt && p.second)
        ++m_oldestQueueAdvances;
      m_traceOldestQueueAttempt = false;
      bool scheduleVisibleChainContinuation = visibleChainContinuationPreview && !schedulingOnly
          && targetLevel == SectorGenerationLevel::Complete && !p.first && p.second > 0
          && m_generationQueue.contains(sector);
      if (scheduleVisibleChainContinuation) {
        if (auto request = m_generationRequests.ptr(sector)) {
          // Advancing other roots must not replace the first chain that
          // earned the next pass's reserved follow-up.
          if (pass.reserveContinuation()) {
            m_generationVisibleChainContinuation = PersistentGenerationPriority{sector, request->sequence};
            if (m_explorationProfile) {
              m_explorationProfile->count("generation.visibleChainContinuation.scheduled");
              recordGenerationRequest(sector, "visibleChainContinuationScheduled");
            }
          }
        }
      }
      bool stopForContinuation = false;
      if (!schedulingOnly && targetLevel == SectorGenerationLevel::Complete && p.first) {
        ++completedThisPass;
        // generateSectorToLevel can reach code that reprioritizes the queue.
        // Remove the sector actually processed, never whichever entry happens
        // to be first when it returns; otherwise the request map and queue can
        // describe different lifecycles.
        if (m_generationQueue.contains(sector)) {
          if (m_generationQueue.firstKey() != sector && m_explorationProfile)
            m_explorationProfile->count("generation.requests.completionHeadChanged");
          m_generationQueue.remove(sector);
        } else if (m_explorationProfile) {
          m_explorationProfile->count("generation.requests.completionMissingFromQueue");
        }
        if (auto request = m_generationRequests.ptr(sector)) {
          double wait = Time::monotonicTime() - request->queuedAt;
          if (m_explorationProfile) {
            m_explorationProfile->record("generation.sectorWait", wait);
            m_explorationProfile->recordCompletedSector(Vec2I((int)sector[0], (int)sector[1]), wait);
            m_explorationProfile->count("generation.sectorsCompleted");
          }
          if (m_performanceSamplingEnabled) {
            m_performanceMaximumQueuedSeconds = max(m_performanceMaximumQueuedSeconds, wait);
            if (wait >= 0.1)
              ++m_performanceLateCompletedSectors;
          }
          recordGenerationRequest(sector, "completed");
          m_generationRequests.remove(sector);
        } else if (m_explorationProfile) {
          m_explorationProfile->count("generation.requests.completedWithoutIdentity");
        }
      } else if (dependencyTarget) {
        // A dependency stage was given one bounded chance. Keep its activation
        // request alive, then return to normal distance ordering next pass.
        m_generationQueue.toBack(sector);
      } else if (!schedulingOnly) {
        auto decision = pass.afterBlockedVisible(targetLevel == SectorGenerationLevel::Complete,
            scheduleVisibleChainContinuation);
        stopForContinuation = decision.stopForContinuation;
        if (decision.continueVisible) {
          // Do not immediately retry the same blocked sector. Scan the next
          // ordered visible candidate, bounded above, so a ready independent
          // chain can use the remaining owner-thread budget.
          m_generationQueue.toBack(sector);
          if (m_explorationProfile)
            m_explorationProfile->count("generation.visibleBlockedAdvance.continued");
          if (scheduleVisibleChainContinuation && !stopForContinuation && m_explorationProfile)
            m_explorationProfile->count("generation.visibleBlockedAdvance.continuedWithContinuation");
        } else {
          // Preserve ordered processing of higher generation levels. Once the
          // first requested sector blocks on asynchronous base tiles, later
          // sectors may only schedule or commit their independent BaseTiles
          // stage during this pass.
          schedulingOnly = true;
          if (visibleBlockedAdvancePreview && targetLevel == SectorGenerationLevel::Complete
              && m_explorationProfile)
            m_explorationProfile->count("generation.visibleBlockedAdvance.limitReached");
          if (scheduleVisibleChainContinuation)
            m_generationQueue.toFront(sector);
          else
            m_generationQueue.toBack(sector);
        }
      } else {
        m_generationQueue.toBack(sector);
      }
      if (sectorGenerationLevelLimit)
        *sectorGenerationLevelLimit -= p.second;
      levelsAdvancedThisPass += p.second;
      // Stop only when policy requires it; a visible advance may use other
      // distinct roots without consuming this chain's reserved follow-up.
      if (stopForContinuation)
        break;
      if (schedulingOnly && ++visitedSectors >= m_generationQueue.size())
        break;
    }
    if (!m_generationQueue.empty() && Time::monotonicTime() >= generationDeadline && m_explorationProfile)
      m_explorationProfile->count("generation.timeBudgetExhausted");
    if (m_explorationProfile && queueDepthAtStart) {
      m_explorationProfile->count("generation.visiblePasses");
      m_explorationProfile->count("generation.visiblePassQueueDepthEndTotal", m_generationQueue.size());
      m_explorationProfile->count("generation.visiblePassSectorsCompleted", completedThisPass);
      m_explorationProfile->count("generation.visiblePassReadyCommitted", readyCommittedThisPass);
      m_explorationProfile->count("generation.visiblePassLevelsAdvanced", levelsAdvancedThisPass);
      m_explorationProfile->record("generation.visiblePass", Time::monotonicTime() - visiblePassStart);
      if (!completedThisPass && !levelsAdvancedThisPass)
        m_explorationProfile->count("generation.visiblePassesWithoutProgress");
      else if (!completedThisPass)
        m_explorationProfile->count("generation.visiblePassesWithPartialProgress");
    }
    // Background preparation uses only time left after visible sectors. It
    // never initializes entities or runs the shared microdungeon stages.
    size_t examined = 0;
    size_t pending = m_prefetchQueue.size();
    auto players = logicalPlayerFocus();
    float const worldWidth = logicalWorldWidthTiles();
    while (m_generationQueue.empty() && !m_prefetchQueue.empty()
        && examined++ < pending && Time::monotonicTime() < generationDeadline) {
      // Prefer the prefetch sector under the closest player, then the sector
      // ahead of that player's movement. With no player sample, keep queue order.
      Sector sector = m_prefetchQueue.firstKey();
      if (!players.empty()) {
        bool haveBest = false;
        SectorQueueScore bestScore;
        for (auto const& candidate : m_prefetchQueue.keys()) {
          auto region = regionForSector(candidate);
          if (!region)
            continue;
          Vec2F const center = RectF(*region).center();
          auto const score = sectorQueueScore(center[0], center[1], &players[0], players.size(), worldWidth);
          if (!haveBest || sectorServesPlayerFirst(score, bestScore)) {
            haveBest = true;
            bestScore = score;
            sector = candidate;
          }
        }
      }
      if (m_generationQueue.contains(sector)) {
        m_prefetchQueue.remove(sector);
        continue;
      }
      loadSectorToLevel(sector, SectorLoadLevel::Tiles);
      auto& metadata = m_sectorMetadata[sector];
      if (metadata.loadLevel >= SectorLoadLevel::Tiles
          && metadata.generationLevel < SectorGenerationLevel::BaseTiles) {
        GenerationMetricCall metric;
        auto result = m_generatorFacade->generateSectorLevel(this, sector, SectorGenerationLevel::BaseTiles, true);
        metric.finish(SectorGenerationLevel::BaseTiles, result.complete, false);
        if (result.complete) {
          metadata.generationLevel = SectorGenerationLevel::BaseTiles;
          m_tileArray->markSectorDirty(sector);
          if (m_explorationProfile)
            m_explorationProfile->count("generation.prefetchCompleted");
        }
      }
      if (metadata.generationLevel >= SectorGenerationLevel::BaseTiles)
        m_prefetchQueue.remove(sector);
      else
        m_prefetchQueue.toBack(sector);
    }
  } catch (std::exception const& e) {
    closeAfterFailure();
    throw WorldStorageException("WorldStorage generation failed while generating from queue", e);
  }
}

void WorldStorage::tick(float dt, String const* worldId) {
  try {
    throwIfLogicalRegionThreadFailed();
    pumpUniqueIndex(false);
    // Tick down generation queue entries, and erase any that are expired.
    eraseWhere(m_generationQueue, [this, dt](auto& p) {
        p.second -= dt;
        if (p.second <= 0.0f) {
          if (m_performanceSamplingEnabled) {
            if (auto request = m_generationRequests.ptr(p.first))
              m_performanceMaximumQueuedSeconds = max(m_performanceMaximumQueuedSeconds,
                  Time::monotonicTime() - request->queuedAt);
          }
          recordGenerationRequest(p.first, "expired");
          m_generationRequests.remove(p.first);
          if (m_explorationProfile)
            m_explorationProfile->count("generation.sectorsExpired");
          return true;
        }
        return false;
      });
    eraseWhere(m_prefetchQueue, [dt](auto& p) {
        p.second -= dt;
        return p.second <= 0.0f;
      });

    // Tick down sector TTL values. With the logical window preview, each
    // sector thread owns lifetime for its physical sectors.
    if (!m_logicalWindowPreview) {
      for (auto& p : m_sectorMetadata)
        p.second.timeToLive -= dt;
    }

    // Loop over every loaded sector, figure out whether the sector needs to be
    // unloaded, kept alive by a keep-alive entity, or has any entities that need
    // to be stored because they moved into an entity-unloaded sector (zombies).
    auto entityFactory = Root::singleton().entityFactory();
    unsigned unloaded = 0, skipped = 0;
    for (auto const& p : m_sectorMetadata.pairs()) {
      auto const& sector = p.first;
      auto const& metadata = p.second;

      bool needsUnload = !m_logicalWindowPreview && metadata.timeToLive <= 0.0f;

      // If it is not time to unload the sector, then we don't need to scan for
      // keep-alive entities.  If the sector is fully loaded, it can not have any
      // zombie entities.  If both of these are true, there is no work to do.
      if (!needsUnload && metadata.loadLevel == SectorLoadLevel::Entities)
        continue;

      bool keepAlive = false;
      List<EntityPtr> zombieEntities;
      m_entityMap->forEachEntity(RectF(m_tileArray->sectorRegion(sector)), [&](EntityPtr const& entity) {
          if (belongsInSector(sector, entity->position())) {
            if (!keepAlive && m_generatorFacade->entityKeepAlive(this, entity))
              keepAlive = true;
            else if (metadata.loadLevel < SectorLoadLevel::Entities)
              zombieEntities.append(entity);
          }
        });

      if (keepAlive) {
        if (needsUnload && m_explorationProfile)
          m_explorationProfile->count("storage.unloadDeferred.keepAlive");
        setSectorTimeToLive(sector, randomizedSectorTTL());
      } else if (needsUnload) {
        (unloadSectorToLevel(sector, SectorLoadLevel::None) ? unloaded : skipped)++;
      } else if (m_advanceOnlySectors.contains(sector)
          && !m_prefetchQueue.contains(sector) && !m_generationQueue.contains(sector)
          && (!m_sectorRequestsTracked || !m_requestedSectors.contains(sector))) {
        // Prefetch finished or expired and nobody asked for the sector.
        // Drop it now instead of keeping the advance-only tiles for the
        // ordinary sector lifetime. The sector was not loaded with entities.
        if (unloadSectorToLevel(sector, SectorLoadLevel::None)) {
          m_advanceOnlySectors.remove(sector);
          ++unloaded;
        } else {
          ++skipped;
        }
      } else if (!zombieEntities.empty()) {
        List<EntityPtr> zombiesToStore;
        List<EntityPtr> zombiesToRemove;
        for (auto const& entity : zombieEntities) {
          if (m_generatorFacade->entityPersistent(this, entity))
            zombiesToStore.append(entity);
          else
            zombiesToRemove.append(entity);
        }

        Maybe<EntitySectorStore> saved;
        if (!zombiesToStore.empty() && !pollSavedEntitySector(sector, saved))
          continue;

        for (auto const& entity : zombiesToRemove) {
          m_entityMap->removeEntity(entity->entityId());
          m_generatorFacade->destructEntity(this, entity);
        }

        if (!zombiesToStore.empty()) {
          EntitySectorStore sectorStore;
          if (saved)
            sectorStore = std::move(*saved);

          UniqueIndexStore storedUniques;
          for (auto const& entity : zombiesToStore) {
            m_entityMap->removeEntity(entity->entityId());
            m_generatorFacade->destructEntity(this, entity);
            if (auto uniqueId = entity->uniqueId())
              storedUniques.add(*uniqueId, {sector, entity->position()});
            sectorStore.append(entityFactory->storeVersionedEntity(entity));
          }
          enqueueEntitySectorWrite(entitySectorKey(sector), std::move(sectorStore));
          mergeSectorUniques(sector, storedUniques);
        }
      }
    }
    if (worldId) {
      LogMap::set(strf("server_{}_storage", *worldId),
        strf("{} active, {}/{} unloaded ({} held)", m_sectorMetadata.size(), unloaded, skipped + unloaded, skipped));
    }
  } catch (std::exception const& e) {
    closeAfterFailure();
    throw WorldStorageException("WorldStorage exception during tick", e);
  }
}

void WorldStorage::joinLogicalSectorRuntime(LogicalSectorRuntime& runtime) {
  if (m_generatorFacade)
    m_generatorFacade->logicalGenerationStopping();
  runtime.stop();
  if (m_generatorFacade)
    m_generatorFacade->logicalGenerationStopped();
}

void WorldStorage::stopLogicalWindowThreads() {
  // A harness hold must not keep join waiting: region threads leave the
  // prepare wait before this function joins them.
  m_logicalTilePrepareHold.store(false, std::memory_order_release);
  // The runtime holds LogicalSectorHost&. Declare the host first so the
  // runtime is destroyed first, and reset in that order after the join.
  unique_ptr<LogicalSectorHost> stoppingHost;
  unique_ptr<LogicalSectorRuntime> stoppingRuntime;
  {
    RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
    stoppingRuntime = std::move(m_logicalSectorRuntime);
    stoppingHost = std::move(m_logicalHost);
    m_logicalNeighborRecursion = true;
  }
  if (!stoppingRuntime) {
    stoppingHost.reset();
    return;
  }

  // Join outside the live lock. A sector thread may be blocked on that lock
  // or inside Npc::init on the shared LuaEngine. The caller may already hold
  // the lock, as WorldServerThread::update does, so release those holds too.
  unsigned heldDepth = logicalWindowLiveHolds();
  for (unsigned i = 0; i < heldDepth; ++i)
    unlockLogicalWindowLive();
  joinLogicalSectorRuntime(*stoppingRuntime);
  if (stoppingRuntime->failed())
    m_logicalRegionThreadFailed.store(true);
  destroyLogicalSectorRuntimeBeforeHost(stoppingRuntime, stoppingHost);
  for (unsigned i = 0; i < heldDepth; ++i)
    lockLogicalWindowLive();
}

void WorldStorage::unloadAll(bool force) {
  m_finishSavedEntityStore = true;
  // Save & Quit uninits Lua on this thread. Sector threads must already have
  // left loadSectorToLevel / Npc::init, or the shared LuaEngine is used after
  // another thread has begun destroying script state.
  stopPreviewOffGenerationThread();
  stopLogicalWindowThreads();
  // A region-thread failure can leave a sector half-updated in memory. The
  // shutdown save must keep the last commit, including a metadata insert that
  // ~WorldServer already made and that has not been committed yet.
  if (logicalRegionThreadFailed()) {
    m_finishSavedEntityStore = false;
    closeAfterFailure();
    return;
  }
  try {
    auto storageConfig = Root::singleton().assets()->json("/worldstorage.config");
    auto sectors = m_sectorMetadata.keys();

    // Entities can do some strange things during unload, such as repeatedly
    // creating new entities during uninit, or setting their bounding box null
    // or being entirely outside of the world geometry.  This limits the number
    // of tries to completely uninit and store all entities before giving up
    // and just letting some entities not be stored.
    if (m_entityMap) {
      unsigned forceUnloadTries = storageConfig.getUInt("forceUnloadTries");
      for (unsigned i = 0; i < forceUnloadTries; ++i) {
        for (auto& sector : sectors)
          unloadSectorToLevel(sector, SectorLoadLevel::Tiles, force);

        if (!force || m_entityMap->size() == 0)
          break;
      }
    }
    for (auto& sector : sectors)
      unloadSectorToLevel(sector, SectorLoadLevel::None, force);

    // Workers retain only snapshots, so dropping every owner-side promise is
    // sufficient to make teardown results unpublishable.
    for (auto const& sector : m_pendingSavedTileDecodes.keys())
      cancelSavedTileDecode(sector, "unloadAll");
    m_pendingSectorDiskLoads.clear();
    {
      MutexLocker locker(m_logicalTilePrepareMutex);
      m_pendingLogicalTilePrepares.clear();
    }
    pumpUniqueIndex(true);
    m_pendingSavedEntitySectors.clear();
    m_finishSavedEntityStore = false;

  } catch (std::exception const& e) {
    m_finishSavedEntityStore = false;
    closeAfterFailure();
    throw WorldStorageException("WorldStorage exception during unload", e);
  }
}

void WorldStorage::sync() {
  STAR_TRACE_ZONE("WorldStorage sync");
  ExplorationProfile::Scope timing(m_explorationProfile.get(), "storage.sync.total");
  try {
    throwIfLogicalRegionThreadFailed();
    for (auto const& pair : m_sectorMetadata)
      syncSector(pair.first);
    pumpUniqueIndex(true);
    flushDiskWrites();
    ExplorationProfile::Scope commitTiming(m_explorationProfile.get(), "storage.sync.commit");
    m_db.commit();
  } catch (std::exception const& e) {
    closeAfterFailure();
    throw WorldStorageException("WorldStorage exception during sync", e);
  }
}

WorldChunks WorldStorage::readChunks() {
  // Every storage failure rolls back and closes the database, but a closed
  // database can still be read. The result may lack entries, and callers would
  // take the missing ones as removed.
  if (!m_db.isOpen())
    throw WorldStorageException("WorldStorage::readChunks called after a storage failure closed the database");

  try {
    throwIfLogicalRegionThreadFailed();
    for (auto const& pair : m_sectorMetadata)
      syncSector(pair.first);
    pumpUniqueIndex(true);
    flushDiskWrites();

    WorldChunks chunks;
    m_db.forAll([&chunks](ByteArray k, ByteArray v) {
        chunks.add(std::move(k), std::move(v));
      });

    return WorldChunks(chunks);

  } catch (std::exception const& e) {
    closeAfterFailure();
    throw WorldStorageException("WorldStorage exception during readChunks", e);
  }
}

bool WorldStorage::floatingDungeonWorld() const {
  return m_floatingDungeonWorld;
}

void WorldStorage::setFloatingDungeonWorld(bool floatingDungeonWorld) {
  m_floatingDungeonWorld = floatingDungeonWorld;
}

WorldStorage::TileSectorStore::TileSectorStore()
  : tileSerializationVersion(ServerTile::CurrentSerializationVersion) {}

WorldStorage::SectorMetadata::SectorMetadata()
  : loadLevel(SectorLoadLevel::None), generationLevel(SectorGenerationLevel::None), timeToLive(0.0f) {}

ByteArray WorldStorage::metadataKey() {
  DataStreamBuffer metadata(5);
  metadata.write(StoreType::Metadata);
  return metadata.takeData();
}

WorldStorage::WorldMetadataStore WorldStorage::readWorldMetadata(ByteArray const& data) {
  DataStreamBuffer ds(uncompressData(data));

  WorldMetadataStore metadata;
  ds.read(metadata.worldSize);
  ds.read(metadata.userMetadata);
  VersionedJson::readSubVersioning(ds, metadata.userMetadata);
  return metadata;
}

ByteArray WorldStorage::writeWorldMetadata(WorldMetadataStore const& metadata) {
  DataStreamBuffer ds;

  ds.write(metadata.worldSize);
  ds.write(metadata.userMetadata);
  VersionedJson::writeSubVersioning(ds, metadata.userMetadata);
  return compressData(ds.data());
}

ByteArray WorldStorage::entitySectorKey(Sector const& sector) {
  DataStreamBuffer ds(5);
  ds.write(StoreType::EntitySector);
  ds.cwrite<uint16_t>(sector[0]);
  ds.cwrite<uint16_t>(sector[1]);
  return ds.takeData();
}

WorldStorage::EntitySectorStore WorldStorage::readEntitySector(ByteArray const& data, ExplorationProfile* profile) {
  ExplorationProfile::Scope timing(profile, "storage.entities.decompress");
  DataStreamBuffer ds(uncompressData(data));
  timing.next("storage.entities.deserialize");
  auto store = ds.read<EntitySectorStore>();
  for (auto& entity : store) {
    VersionedJson::readSubVersioning(ds, entity);
  }
  return store;
}

ByteArray WorldStorage::writeEntitySector(EntitySectorStore const& store) {
  DataStreamBuffer ds;
  ds.write(store);
  for (auto& entity : store) {
    VersionedJson::writeSubVersioning(ds, entity);
  }
  return compressData(ds.data());
}

ByteArray WorldStorage::tileSectorKey(Sector const& sector) {
  DataStreamBuffer ds(5);
  ds.write(StoreType::TileSector);
  ds.cwrite<uint16_t>(sector[0]);
  ds.cwrite<uint16_t>(sector[1]);
  return ds.takeData();
}

WorldStorage::TileSectorStore WorldStorage::deserializeTileSector(ByteArray const& data, ExplorationProfile* profile) {
  ExplorationProfile::Scope timing(profile, "storage.tiles.decompress");
  DataStreamBuffer ds(uncompressData(data));
  timing.next("storage.tiles.deserialize");
  TileSectorStore store;
  ds.vuread(store.generationLevel);
  ds.vuread(store.tileSerializationVersion);

  store.tiles.reset(new TileArray());
  for (size_t y = 0; y < WorldSectorSize; ++y) {
    for (size_t x = 0; x < WorldSectorSize; ++x) {
      ServerTile tile;
      tile.read(ds, store.tileSerializationVersion);
      (*store.tiles)(x, y) = tile;
    }
  }

  return store;
}

WorldStorage::TileSectorStore WorldStorage::readTileSector(ByteArray const& data, ExplorationProfile* profile) {
  auto store = deserializeTileSector(data, profile);
  normalizeTileSector(store, profile);
  return store;
}

void WorldStorage::normalizeTileSector(TileSectorStore& store, ExplorationProfile* profile) {
  auto& root = Root::singleton();
  auto matDatabase = root.materialDatabase();
  auto liqDatabase = root.liquidsDatabase();
  auto storageConfig = root.assets()->json("/worldstorage.config");
  ExplorationProfile::Scope timing(profile, "storage.tiles.normalize");
  for (size_t y = 0; y < WorldSectorSize; ++y) {
    for (size_t x = 0; x < WorldSectorSize; ++x) {
      auto& tile = (*store.tiles)(x, y);
      if (!matDatabase->isValidMaterialId(tile.foreground))
        tile.foreground = storageConfig.getUInt("replacementMaterialId");
      if (!matDatabase->isValidMaterialId(tile.background))
        tile.background = storageConfig.getUInt("replacementMaterialId");
      if (!matDatabase->isValidModId(tile.foregroundMod))
        tile.foregroundMod = storageConfig.getUInt("replacementModId");
      if (!matDatabase->isValidModId(tile.backgroundMod))
        tile.backgroundMod = storageConfig.getUInt("replacementModId");
      if (!liqDatabase->isValidLiquidId(tile.liquid.liquid)) {
        LiquidId replacementLiquid = storageConfig.getUInt("replacementLiquidId");
        if (replacementLiquid == EmptyLiquidId)
          tile.liquid = LiquidStore();
        else
          tile.liquid.liquid = replacementLiquid;
      }
    }
  }
}

ByteArray WorldStorage::writeTileSector(TileSectorStore const& store) {
  DataStreamBuffer ds;
  ds.vuwrite(store.generationLevel);
  ds.vuwrite(store.tileSerializationVersion);
  starAssert(store.tiles);
  for (size_t y = 0; y < WorldSectorSize; ++y) {
    for (size_t x = 0; x < WorldSectorSize; ++x)
      (*store.tiles)(x, y).write(ds);
  }
  return compressData(ds.takeData());
}

ByteArray WorldStorage::uniqueIndexKey(String const& uniqueId) {
  DataStreamBuffer ds(5);
  ds.write(StoreType::UniqueIndex);
  ds.write(xxHash32(uniqueId));
  return ds.takeData();
}

WorldStorage::UniqueIndexStore WorldStorage::readUniqueIndexStore(ByteArray const& data) {
  return DataStreamBuffer::deserializeMapContainer<UniqueIndexStore>(uncompressData(data),
      [](DataStream& ds, String& key, SectorAndPosition& value) {
        ds.read(key);
        ds.cread<uint16_t>(value.first[0]);
        ds.cread<uint16_t>(value.first[1]);
        ds.read(value.second);
      });
}

ByteArray WorldStorage::writeUniqueIndexStore(UniqueIndexStore const& store) {
  return compressData(DataStreamBuffer::serializeMapContainer(store,
      [](DataStream& ds, String const& key, SectorAndPosition const& value) {
        ds.write(key);
        ds.cwrite<uint16_t>(value.first[0]);
        ds.cwrite<uint16_t>(value.first[1]);
        ds.write(value.second);
      }));
}

ByteArray WorldStorage::sectorUniqueKey(Sector const& sector) {
  DataStreamBuffer ds(5);
  ds.write(StoreType::SectorUniques);
  ds.cwrite<uint16_t>(sector[0]);
  ds.cwrite<uint16_t>(sector[1]);
  return ds.takeData();
}

WorldStorage::SectorUniqueStore WorldStorage::readSectorUniqueStore(ByteArray const& data) {
  return DataStreamBuffer::deserialize<SectorUniqueStore>(uncompressData(data));
}

ByteArray WorldStorage::writeSectorUniqueStore(SectorUniqueStore const& store) {
  return compressData(DataStreamBuffer::serialize(store));
}

void WorldStorage::openDatabase(BTreeDatabase& db, IODevicePtr device) {
  db.setContentIdentifier("World4");
  db.setKeySize(5);
  db.setIODevice(std::move(device));
  db.setBlockSize(2048);
  db.setAutoCommit(false);
  db.open();

  if (db.contentIdentifier() != "World4" || db.keySize() != 5)
    throw WorldStorageException::format("World database format is too old or unrecognized!");
}

WorldStorage::WorldStorage() {
  static std::atomic<uint64_t> nextRequestEpoch{0};
  m_generationRequestEpoch = nextRequestEpoch.fetch_add(1, std::memory_order_relaxed) + 1;
  auto storageConfig = Root::singleton().assets()->json("/worldstorage.config");
  m_sectorTimeToLive = jsonToVec2F(storageConfig.get("sectorTimeToLive"));
  m_generationQueueTimeToLive = storageConfig.getFloat("generationQueueTimeToLive");
  auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
  bool lifecyclePreview = threading.getBool("logicalRegionThreadLifecyclePreview",
      threading.getBool("sectorThreadLifecyclePreview", false));
  if (lifecyclePreview) {
    bool mailboxPreview = threading.getBool("logicalRegionThreadMailboxPreview",
        threading.getBool("sectorThreadMailboxPreview", false));
    m_sectorThreads = make_unique<WorldSectorThreads>(mailboxPreview);
  }
}

void WorldStorage::closeAfterFailure() {
  // The generation thread calls this itself when generateQueue throws. Joining
  // that thread from inside it would not return.
  if (m_previewOffGenerationThreadId.load(std::memory_order_relaxed) != std::this_thread::get_id())
    stopPreviewOffGenerationThread();
  else
    m_previewOffGenerationStop = true;
  stopDiskThread(false);
  closeAfterFailure(m_db);
}

void WorldStorage::noteLogicalRegionThreadFailure() {
  m_logicalRegionThreadFailed.store(true);
  if (m_logicalSectorRuntime)
    m_logicalSectorRuntime->noteFailure({});
}

bool WorldStorage::logicalRegionThreadFailed() const {
  return m_logicalRegionThreadFailed.load()
      || (m_logicalSectorRuntime && m_logicalSectorRuntime->failed());
}

void WorldStorage::throwIfLogicalRegionThreadFailed() {
  if (!logicalRegionThreadFailed())
    return;
  String failure = m_logicalSectorRuntime ? m_logicalSectorRuntime->failure() : String("logical region thread failed");
  throw StarException(strf("Logical region thread failed: {}", failure));
}

void WorldStorage::closeAfterFailure(BTreeDatabase& db) {
  try {
    db.rollbackAndClose();
  } catch (std::exception const& e) {
    Logger::error("WorldStorage: Could not roll back after a failure: {}", outputException(e, false));
  }
}

bool WorldStorage::belongsInSector(Sector const& sector, Vec2F const& position) const {
  WorldGeometry geometry(m_tileArray->size());
  return RectF(m_tileArray->sectorRegion(sector)).belongs(geometry.limit(position));
}

void WorldStorage::recordGenerationRequest(Sector const& sector, char const* event) {
  if (!m_explorationProfile)
    return;
  if (auto request = m_generationRequests.ptr(sector)) {
    auto metadata = m_sectorMetadata.ptr(sector);
    m_explorationProfile->recordGenerationRequest(m_generationRequestEpoch, request->sequence,
        Vec2I((int)sector[0], (int)sector[1]), event,
        max(0.0, Time::monotonicTime() - request->queuedAt),
        metadata ? static_cast<int>(metadata->generationLevel) : -1);
  }
}

float WorldStorage::randomizedSectorTTL() const {
  return Random::randf(m_sectorTimeToLive[0], m_sectorTimeToLive[1]);
}

pair<bool, size_t> WorldStorage::generateSectorToLevel(Sector const& sector, SectorGenerationLevel targetGenerationLevel,
    size_t sectorGenerationLevelLimit, bool allowAsync, double generationDeadline) {
  STAR_TRACE_ZONE("WorldStorage generate sector");
  TileRevisionScope revisionScope(TileRevisionCause::WorldGeneration, m_tileArray->revisionTrackingEnabled());
  auto recordBlockedAttempt = [&](char const* reason, Maybe<Sector> blocker = {}, char const* oldestReason = nullptr) {
    if (m_traceOldestQueueAttempt && !m_oldestQueueBlockRecorded) {
      m_oldestQueueBlockReason = oldestReason ? oldestReason : reason;
      m_oldestQueueBlockingNeighbor = blocker;
      m_oldestQueueBlockRecorded = true;
    }
    if (m_traceVisibleQueueAttempt && !m_visibleQueueBlockRecorded) {
      m_visibleQueueBlockReason = reason;
      m_visibleQueueBlockingNeighbor = blocker;
      m_visibleQueueBlockRecorded = true;
    }
  };
  if (Time::monotonicTime() >= generationDeadline) {
    recordBlockedAttempt("deadline");
    if (m_explorationProfile)
      m_explorationProfile->count("generation.blocked.deadline");
    return {false, 0};
  }

  if (!m_tileArray->sectorValid(sector)) {
    recordBlockedAttempt("invalidSector", sector);
    if (m_explorationProfile)
      m_explorationProfile->count("generation.blocked.invalidSector");
    return {false, 0};
  }

  loadSectorToLevel(sector, SectorLoadLevel::Loaded);

  // Neighbor loads can insert metadata and move this map's storage.
  auto metadataPtr = m_sectorMetadata.ptr(sector);
  if (!metadataPtr || metadataPtr->loadLevel < SectorLoadLevel::Loaded)
    return {false, 0};
  auto& metadata = *metadataPtr;
  // Request lifecycle events are intentionally emitted only for activated
  // sectors. Recursive neighbor work remains implementation detail, while a
  // visible request gains an exact owner-thread timestamp when its prerequisites
  // first become available. The bounded profile recorder controls retention.
  auto observeRequestMilestones = [&]() {
    if (!m_explorationProfile)
      return;
    auto request = m_generationRequests.ptr(sector);
    if (!request)
      return;
    if (!request->tilesObserved && metadata.loadLevel >= SectorLoadLevel::Tiles) {
      request->tilesObserved = true;
      recordGenerationRequest(sector, "tilesAvailable");
    }
    static char const* const readyEvents[] = {
      nullptr, "baseTilesReady", "microDungeonsReady", "caveLiquidReady", "finalizeReady", "terraformReady"
    };
    auto observedLevel = min<uint8_t>(request->generationLevelObserved,
        static_cast<uint8_t>(SectorGenerationLevel::Terraform));
    auto currentLevel = min<uint8_t>(static_cast<uint8_t>(metadata.generationLevel),
        static_cast<uint8_t>(SectorGenerationLevel::Terraform));
    while (observedLevel < currentLevel) {
      ++observedLevel;
      request->generationLevelObserved = observedLevel;
      recordGenerationRequest(sector, readyEvents[observedLevel]);
    }
  };
  observeRequestMilestones();

  if (targetGenerationLevel == SectorGenerationLevel::Complete && metadata.generationLevel == SectorGenerationLevel::Terraform) {
    // The biome changes only after every queued sector is flagged. Reapplying
    // earlier would bake the old biome and then mark the sector complete.
    if (!m_generatorFacade || !m_generatorFacade->terraformTemplateReady())
      return {false, 0};
    ExplorationProfile::Scope timing(m_explorationProfile.get(), "generation.terraform");
    double profileStart = m_generationProfilingEnabled ? Time::monotonicTime() : 0.0;
    GenerationMetricCall metric;
    m_generatorFacade->terraformSector(this, sector);
    metric.finish(SectorGenerationLevel::Finalize, true, true);
    if (m_generationProfilingEnabled)
      recordGenerationProfile(4, Time::monotonicTime() - profileStart);
    m_sectorMetadata[sector].generationLevel = SectorGenerationLevel::Complete;
    m_tileArray->markSectorDirty(sector);
    m_sectorMetadata[sector].timeToLive = randomizedSectorTTL();
    return {true, 1};
  }

  if (metadata.generationLevel >= targetGenerationLevel)
    return {true, 0};

  metadata.timeToLive = randomizedSectorTTL();

  size_t totalGeneratedLevels = 0;
  for (uint8_t i = (uint8_t)metadata.generationLevel + 1; i <= (uint8_t)targetGenerationLevel; ++i) {
    SectorGenerationLevel currentGeneration = (SectorGenerationLevel)i;
    SectorGenerationLevel stepDownGeneration = (SectorGenerationLevel)(i - 1);

    if (stepDownGeneration != SectorGenerationLevel::None) {
      for (auto adjacentSector : adjacentSectors(sector)) {
        if (!m_logicalNeighborRecursion) {
          // Unpublished neighbor regions are outside this window. Waiting for
          // their generation level would stall the published edge forever.
          if (m_logicalWindowPreview && !logicalSectorRegionPublished(adjacentSector))
            continue;
          auto neighborLevel = sectorGenerationLevel(adjacentSector);
          if (!neighborLevel || *neighborLevel < stepDownGeneration) {
            recordBlockedAttempt("neighbor", adjacentSector);
            if (m_explorationProfile)
              m_explorationProfile->count("generation.blocked.neighbor");
            return {false, totalGeneratedLevels};
          }
          continue;
        }
        auto p = generateSectorToLevel(adjacentSector, stepDownGeneration,
            sectorGenerationLevelLimit - totalGeneratedLevels, allowAsync, generationDeadline);
        totalGeneratedLevels += p.second;
        if (!p.first || totalGeneratedLevels >= sectorGenerationLevelLimit) {
          recordBlockedAttempt(!p.first ? "neighbor" : "levelLimit", adjacentSector);
          if (m_explorationProfile)
            m_explorationProfile->count(!p.first ? "generation.blocked.neighbor" : "generation.blocked.levelLimit");
          return {false, totalGeneratedLevels};
        }
      }
    }

    static char const* const generationStages[] = {
      "generation.baseTiles", "generation.microDungeons", "generation.caveLiquid", "generation.finalize", "generation.terraform"
    };
    static char const* const workerStages[] = {
      "generation.baseTiles.worker", "generation.microDungeons.worker",
      "generation.caveLiquid.worker", "generation.finalize.worker", "generation.terraform.worker"
    };
    size_t stageIndex = (size_t)currentGeneration - 1;
    ExplorationProfile::Scope timing(m_explorationProfile.get(), generationStages[stageIndex]);
    double profileStart = m_generationProfilingEnabled ? Time::monotonicTime() : 0.0;
    GenerationMetricCall metric;
    auto generationResult = m_generatorFacade->generateSectorLevel(this, sector, currentGeneration, allowAsync);
    metric.finish(currentGeneration, generationResult.complete, false);
    if (!generationResult.complete) {
      static char const* const blockedReasonNames[] = {
        "baseTiles", "microDungeons", "caveLiquid", "finalize", "terraform"
      };
      recordBlockedAttempt(blockedReasonNames[stageIndex], sector, generationStages[stageIndex]);
      if (m_explorationProfile) {
        static char const* const blockedStages[] = {
          "generation.blocked.baseTiles", "generation.blocked.microDungeons",
          "generation.blocked.caveLiquid", "generation.blocked.finalize", "generation.blocked.terraform"
        };
        m_explorationProfile->count(blockedStages[stageIndex]);
      }
      timing.stop();
      return {false, totalGeneratedLevels};
    }
    timing.stop();
    if (generationResult.workerElapsedSeconds) {
      if (m_explorationProfile)
        m_explorationProfile->record(workerStages[stageIndex], *generationResult.workerElapsedSeconds);
      recordGenerationProfile(stageIndex, *generationResult.workerElapsedSeconds);
      if (SectorHeatMapExtra::enabled())
        SectorHeatMapExtra::noteSectorCpuTick(sector[0], sector[1], (float)*generationResult.workerElapsedSeconds);
    } else if (m_generationProfilingEnabled) {
      recordGenerationProfile(stageIndex, Time::monotonicTime() - profileStart);
    }
    // Neighbor generation inserts metadata, so write the level back through the map.
    m_sectorMetadata[sector].generationLevel = currentGeneration;
    // A generation stage can alter an array directly or update its persisted
    // generation level without passing through modifyTile().
    m_tileArray->markSectorDirty(sector);
    observeRequestMilestones();

    ++totalGeneratedLevels;
    if (totalGeneratedLevels >= sectorGenerationLevelLimit || Time::monotonicTime() >= generationDeadline) {
      recordBlockedAttempt(totalGeneratedLevels >= sectorGenerationLevelLimit ? "levelLimit" : "deadline");
      if (m_explorationProfile)
        m_explorationProfile->count(totalGeneratedLevels >= sectorGenerationLevelLimit
            ? "generation.blocked.levelLimit" : "generation.blocked.deadline");
      auto updated = m_sectorMetadata.ptr(sector);
      return {updated && updated->generationLevel == targetGenerationLevel, totalGeneratedLevels};
    }
  }

  return {true, totalGeneratedLevels};
}

bool WorldStorage::acquireFullLoadSlot() {
  if (LogicalSectorRuntime::currentThreadIsRegionThread())
    return false;
  auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
  unsigned reserved = threading.getUInt("reservedSystemWorkers", LogicalSectorDefaultReservedSystemWorkers);
  size_t ceiling = logicalSectorInFlightCeiling(Thread::numberOfProcessors(), reserved);
  MutexLocker locker(m_fullLoadMutex);
  // The caller does not wait for a free slot. A later call retries.
  if (m_fullLoadInFlight >= ceiling)
    return false;
  ++m_fullLoadInFlight;
  return true;
}

void WorldStorage::releaseFullLoadSlot() {
  MutexLocker locker(m_fullLoadMutex);
  if (m_fullLoadInFlight > 0)
    --m_fullLoadInFlight;
  m_fullLoadCv.broadcast();
}

void WorldStorage::loadSectorToLevel(Sector const& sector, SectorLoadLevel targetLoadLevel) {
  STAR_TRACE_ZONE("WorldStorage load sector");
  TileRevisionScope revisionScope(TileRevisionCause::Storage, m_tileArray->revisionTrackingEnabled());
  if (!m_tileArray->sectorValid(sector))
    return;

  // A full load starts the disk read and returns. Region threads already hold
  // an advance slot. Other callers take a slot from the same in-flight ceiling
  // and, if none is free, return without waiting.
  bool heldLoadSlot = false;
  if (targetLoadLevel >= SectorLoadLevel::Loaded && !LogicalSectorRuntime::currentThreadIsRegionThread()) {
    if (!acquireFullLoadSlot())
      return;
    heldLoadSlot = true;
  }
  struct LoadSlotRelease {
    WorldStorage* storage;
    bool held;
    ~LoadSlotRelease() {
      if (held)
        storage->releaseFullLoadSlot();
    }
  } loadSlot{this, heldLoadSlot};

  auto entityFactory = Root::singleton().entityFactory();

  // Neighbor loads insert metadata. A reference taken before that insert can
  // point at storage the map has already moved.
  if (m_sectorMetadata[sector].loadLevel >= targetLoadLevel)
    return;

  m_sectorMetadata[sector].timeToLive = randomizedSectorTTL();

  for (uint8_t i = (uint8_t)m_sectorMetadata[sector].loadLevel + 1; i <= (uint8_t)targetLoadLevel; ++i) {
    SectorLoadLevel currentLoad = (SectorLoadLevel)i;
    SectorLoadLevel stepDownLoad = (SectorLoadLevel)(i - 1);

    if (stepDownLoad != SectorLoadLevel::None) {
      for (auto adjacentSector : adjacentSectors(sector)) {
        if (!m_logicalNeighborRecursion) {
          if (m_logicalWindowPreview && !logicalSectorRegionPublished(adjacentSector))
            continue;
          if (sectorLoadLevel(adjacentSector) < stepDownLoad)
            return;
          continue;
        }
        loadSectorToLevel(adjacentSector, stepDownLoad);
        if (sectorLoadLevel(adjacentSector) < stepDownLoad)
          return;
      }
    }

    if (currentLoad == SectorLoadLevel::Tiles || currentLoad == SectorLoadLevel::Entities) {
      if (!advancePendingSectorLoad(sector, targetLoadLevel))
        return;
      if (m_sectorMetadata[sector].loadLevel < currentLoad)
        return;
    }
  }
}

bool WorldStorage::advancePendingSectorLoad(Sector const& sector, SectorLoadLevel targetLoadLevel) {
  auto& metadata = m_sectorMetadata[sector];
  auto& pending = m_pendingSectorDiskLoads[sector];

  if (metadata.loadLevel < SectorLoadLevel::Tiles) {
    if (applySavedTileDecode(sector)) {
      m_pendingSectorDiskLoads.remove(sector);
      return metadata.loadLevel >= SectorLoadLevel::Tiles;
    }
    if (m_pendingSavedTileDecodes.contains(sector))
      return false;

    if (!pending.tileRead)
      pending.tileRead = beginSectorRead(tileSectorKey(sector));
    if (!sectorReadDone(pending.tileRead))
      return false;

    auto res = pending.tileRead->result;
    if (res) {
      if (m_explorationProfile) {
        m_explorationProfile->count("tileSectorsFromStorage");
        m_explorationProfile->count("tileBytesFromStorage", res->size());
      }
      if (!pending.tileDecode)
        pending.tileDecode = beginTileDecode(*res);
      if (!sectorDecodeDone(pending.tileDecode))
        return false;
      TileSectorStore sectorStore = std::move(*pending.tileDecode->tileStore);
      m_tileArray->loadSector(sector, std::move(sectorStore.tiles));
      markTileSectorSynced(sector);
      metadata.generationLevel = sectorStore.generationLevel;
    } else {
      if (m_explorationProfile)
        m_explorationProfile->count("tileSectorsDefault");
      if (!m_tileArray->sectorLoaded(sector))
        m_tileArray->loadDefaultSector(sector);
      m_tileArray->markSectorDirty(sector);
      m_syncedTileRevisions.remove(sector);
    }

    metadata.loadLevel = SectorLoadLevel::Tiles;
    if (m_sectorThreads)
      m_sectorThreads->loaded(sector, m_tileArray->size());
    if (m_regionObservation)
      m_regionObservation->changed(Vec2U(sector));
    m_generatorFacade->sectorLoadLevelChanged(this, sector, SectorLoadLevel::Tiles);
    pending.tileRead.reset();
    pending.tileDecode.reset();
  }

  if (targetLoadLevel < SectorLoadLevel::Entities || metadata.loadLevel >= SectorLoadLevel::Entities) {
    if (metadata.loadLevel >= SectorLoadLevel::Entities)
      m_pendingSectorDiskLoads.remove(sector);
    return true;
  }

  if (!pending.entityRead)
    pending.entityRead = beginSectorRead(entitySectorKey(sector));
  if (!sectorReadDone(pending.entityRead))
    return false;

  List<EntityPtr> addedEntities;
  auto entityFactory = Root::singleton().entityFactory();
  if (auto res = pending.entityRead->result) {
    if (m_explorationProfile) {
      m_explorationProfile->count("entitySectorsFromStorage");
      m_explorationProfile->count("entityBytesFromStorage", res->size());
    }
    if (!pending.entityDecode)
      pending.entityDecode = beginEntityDecode(*res);
    if (!sectorDecodeDone(pending.entityDecode))
      return false;
    for (auto const& entityStore : *pending.entityDecode->entityStore) {
      try {
        addedEntities.append(entityFactory->loadVersionedEntity(entityStore));
      } catch (std::exception const& e) {
        Logger::warn("Failed to deserialize entity '{}'. {}", entityStore.toJson(), outputException(e, true));
      }
    }
  }

  if (m_explorationProfile)
    m_explorationProfile->count("entitiesLoaded", addedEntities.size());
  UniqueIndexStore readUniques;
  for (auto const& entity : addedEntities) {
    m_generatorFacade->initEntity(this, m_entityMap->reserveEntityId(), entity);
    m_entityMap->addEntity(entity);
    if (auto uniqueId = entity->uniqueId())
      readUniques.add(*uniqueId, {sector, entity->position()});
  }
  updateSectorUniques(sector, readUniques);

  metadata.loadLevel = SectorLoadLevel::Entities;
  if (m_regionObservation)
    m_regionObservation->changed(Vec2U(sector));
  m_generatorFacade->sectorLoadLevelChanged(this, sector, SectorLoadLevel::Entities);
  m_pendingSectorDiskLoads.remove(sector);
  m_pendingSavedEntitySectors.remove(sector);
  return true;
}

bool WorldStorage::applySavedTileDecode(Sector const& sector) {
  auto pending = m_pendingSavedTileDecodes.ptr(sector);
  if (!pending)
    return false;
  if (!pending->promise.poll())
    return false;

  // Copy the completed value before releasing the owner-side promise. The
  // worker owns no live-world pointer, so cancellation can safely just drop
  // this record while the worker finishes its private calculation.
  auto snapshot = pending->snapshot;
  auto store = pending->promise.get();
  m_pendingSavedTileDecodes.remove(sector);
  auto metadata = m_sectorMetadata.ptr(sector);
  bool valid = snapshot && snapshot->storageEpoch == m_savedTileDecodeEpoch
      && snapshot->sector == sector && metadata
      && metadata->loadLevel == SectorLoadLevel::None
      && !m_tileArray->sectorLoaded(sector);
  if (!valid) {
    if (m_explorationProfile)
      m_explorationProfile->count("storage.tiles.async.stale");
    return false;
  }

  ExplorationProfile::Scope timing(m_explorationProfile.get(), "storage.tiles.async.install");
  normalizeTileSector(*store, m_explorationProfile.get());
  m_tileArray->loadSector(sector, std::move(store->tiles));
  markTileSectorSynced(sector);
  metadata->generationLevel = store->generationLevel;
  metadata->loadLevel = SectorLoadLevel::Tiles;
  if (m_sectorThreads)
    m_sectorThreads->loaded(sector, m_tileArray->size());
  if (m_regionObservation)
    m_regionObservation->changed(Vec2U(sector));
  m_generatorFacade->sectorLoadLevelChanged(this, sector, SectorLoadLevel::Tiles);
  if (m_explorationProfile) {
    m_explorationProfile->count("storage.tiles.async.resultsApplied");
    m_explorationProfile->count("storage.tiles.async.ticketAccepted");
  }
  return true;
}

void WorldStorage::cancelSavedTileDecode(Sector const& sector, char const* reason) {
  if (!m_pendingSavedTileDecodes.remove(sector))
    return;
  if (m_explorationProfile) {
    m_explorationProfile->count("storage.tiles.async.cancelled");
    m_explorationProfile->count(String(reason) == "unload"
        ? "storage.tiles.async.cancelledUnload" : "storage.tiles.async.cancelledUnloadAll");
  }
}

bool WorldStorage::unloadSectorToLevel(Sector const& sector, SectorLoadLevel targetLoadLevel, bool force) {
  ExplorationProfile::Scope timing(m_explorationProfile.get(), "storage.unloadAttempt");
  if (!m_tileArray->sectorValid(sector) || targetLoadLevel == SectorLoadLevel::Loaded)
    return true;

  if (targetLoadLevel == SectorLoadLevel::None) {
    cancelSavedTileDecode(sector, "unload");
    m_pendingSectorDiskLoads.remove(sector);
  }

  auto& metadata = m_sectorMetadata[sector];
  bool entitiesOverlap = false;
  if (m_entityMap) {
    auto entityFactory = Root::singleton().entityFactory();
    List<EntityPtr> entitiesToStore;
    List<EntityPtr> entitiesToRemove;

    for (auto& entity : m_entityMap->entityQuery(RectF(m_tileArray->sectorRegion(sector)))) {
      // Only store / remove entities who belong to this sector.  If an entity
      // overlaps with this sector but does not belong to it, we may not want to
      // completely unload it.
      auto position = entity->position();
      if (!belongsInSector(sector, position)) {
        if (auto entitySector = sectorForPosition(Vec2I(position))) {
          if (auto p = m_sectorMetadata.ptr(*entitySector))
            entitiesOverlap |= p->timeToLive > 0.0f;
        }
        continue;
      }

      bool keepAlive = m_generatorFacade->entityKeepAlive(this, entity);
      if (keepAlive && !force) {
        if (m_explorationProfile)
          m_explorationProfile->count("storage.unloadDeferred.keepAlive");
        return false;
      }

      if (m_generatorFacade->entityPersistent(this, entity))
        entitiesToStore.append(std::move(entity));
      else
        entitiesToRemove.append(std::move(entity));
    }

    Maybe<EntitySectorStore> saved;
    if ((metadata.loadLevel == SectorLoadLevel::Entities || !entitiesToStore.empty())
        && metadata.loadLevel < SectorLoadLevel::Entities) {
      // Read and decode stay on the disk thread. The tick and an ordinary
      // unload return while that is unfinished, before any entity is removed.
      if (m_finishSavedEntityStore)
        waitForSavedEntitySector(sector, saved);
      else if (!pollSavedEntitySector(sector, saved))
        return false;
    }

    for (auto const& entity : entitiesToRemove) {
      m_entityMap->removeEntity(entity->entityId());
      m_generatorFacade->destructEntity(this, entity);
    }

    if (metadata.loadLevel == SectorLoadLevel::Entities || !entitiesToStore.empty()) {
      EntitySectorStore sectorStore;

      // If our current load level indicates that we might have entities that are
      // not loaded, we need to load and merge with them, otherwise we should be
      // overwriting them.
      if (saved)
        sectorStore = std::move(*saved);

      UniqueIndexStore storedUniques;
      for (auto const& entity : entitiesToStore) {
        m_entityMap->removeEntity(entity->entityId());
        m_generatorFacade->destructEntity(this, entity);
        auto position = entity->position();
        if (auto uniqueId = entity->uniqueId())
          storedUniques.add(*uniqueId, {sector, position});
        sectorStore.append(entityFactory->storeVersionedEntity(entity));
      }
      enqueueEntitySectorWrite(entitySectorKey(sector), std::move(sectorStore));
      if (metadata.loadLevel < SectorLoadLevel::Entities)
        mergeSectorUniques(sector, storedUniques);
      else
        updateSectorUniques(sector, storedUniques);

      if (metadata.loadLevel == SectorLoadLevel::Entities) {
        metadata.loadLevel = SectorLoadLevel::Tiles;
        if (m_regionObservation)
          m_regionObservation->changed(Vec2U(sector));
        m_generatorFacade->sectorLoadLevelChanged(this, sector, SectorLoadLevel::Tiles);
      }
    }
  }

  if (targetLoadLevel == SectorLoadLevel::None) {
    if (entitiesOverlap && m_explorationProfile)
      m_explorationProfile->count("storage.unloadDeferred.overlap");
    if (metadata.loadLevel > SectorLoadLevel::None && !entitiesOverlap) {
      TileSectorStore sectorStore;
      sectorStore.tiles = m_tileArray->unloadSector(sector);
      sectorStore.generationLevel = metadata.generationLevel;
      enqueueTileSectorWrite(tileSectorKey(sector), std::move(sectorStore));
      m_syncedTileRevisions.remove(sector);
      // Unloading does not remove existing queue interest. Preserve the request
      // identity and report an observation rather than a false terminal event.
      recordGenerationRequest(sector, "unloaded");
      m_sectorMetadata.remove(sector);
      if (m_regionObservation)
        m_regionObservation->changed(Vec2U(sector));
      if (m_sectorThreads)
        m_sectorThreads->unloaded(sector);
      m_generatorFacade->sectorLoadLevelChanged(this, sector, SectorLoadLevel::None);
      return true;
    }
    return false;
  }
  return true;
}

void WorldStorage::syncSector(Sector const& sector) {
  STAR_TRACE_ZONE("WorldStorage sync sector");
  ExplorationProfile::Scope timing(m_explorationProfile.get(), "storage.sync.sector");
  if (!m_tileArray->sectorValid(sector))
    return;

  auto entityFactory = Root::singleton().entityFactory();
  auto& metadata = m_sectorMetadata[sector];

  // Only sync the levels that we know are loaded.  It is possible that this
  // sector is at load level < Entities but has zombie entities in it,  but
  // storing those without unloading them will lead to duplication.  Zombie
  // entities will be unloaded in update eventually anyway.

  if (metadata.loadLevel >= SectorLoadLevel::Entities) {
    EntitySectorStore sectorStore;
    UniqueIndexStore storedUniques;
    for (auto const& entity : m_entityMap->entityQuery(RectF(m_tileArray->sectorRegion(sector)))) {
      if (!belongsInSector(sector, entity->position()))
        continue;

      if (m_generatorFacade->entityPersistent(this, entity)) {
        if (auto uniqueId = entity->uniqueId())
          storedUniques.add(*uniqueId, {sector, entity->position()});
        sectorStore.append(entityFactory->storeVersionedEntity(entity));
      }
    }
    enqueueEntitySectorWrite(entitySectorKey(sector), std::move(sectorStore));
    updateSectorUniques(sector, storedUniques);
  }

  if (metadata.loadLevel >= SectorLoadLevel::Tiles && tileSectorDirty(sector)) {
    ExplorationProfile::Scope tileTiming(m_explorationProfile.get(), "storage.sync.tiles");
    TileSectorStore sectorStore;
    sectorStore.tiles = m_tileArray->copySector(sector);
    sectorStore.generationLevel = metadata.generationLevel;
    enqueueTileSectorWrite(tileSectorKey(sector), std::move(sectorStore));
    markTileSectorSynced(sector);
    if (m_explorationProfile)
      m_explorationProfile->count("storage.sync.dirtyTiles");
  } else if (metadata.loadLevel >= SectorLoadLevel::Tiles && m_explorationProfile) {
    m_explorationProfile->count("storage.sync.cleanTiles");
  }
}

bool WorldStorage::tileSectorDirty(Sector const& sector) const {
  return m_tileArray->sectorRevision(sector) != m_syncedTileRevisions.value(sector, 0);
}

void WorldStorage::markTileSectorSynced(Sector const& sector) {
  m_syncedTileRevisions[sector] = m_tileArray->sectorRevision(sector);
}

List<WorldStorage::Sector> WorldStorage::adjacentSectors(Sector const& sector) const {
  auto tiles = m_tileArray->sectorRegion(sector);
  return m_tileArray->validSectorsFor(tiles.padded(WorldSectorSize));
}

bool WorldStorage::pollUniqueRecord(ByteArray const& key, Maybe<ByteArray>& bytes) {
  if (auto cached = m_uniqueRecordCache.ptr(key)) {
    bytes = *cached;
    return true;
  }
  shared_ptr<DiskReadJob>& job = m_uniqueRecordReads[key];
  if (!job)
    job = beginSectorRead(key);
  if (!sectorReadDone(job))
    return false;
  bytes = job->result;
  if (!m_uniqueRecordCache.contains(key))
    m_uniqueRecordCache[key] = bytes;
  else
    bytes = m_uniqueRecordCache.get(key);
  m_uniqueRecordReads.remove(key);
  return true;
}

void WorldStorage::rememberUniqueRecord(ByteArray const& key, Maybe<ByteArray> bytes) {
  m_uniqueRecordCache[key] = std::move(bytes);
  m_uniqueRecordReads.remove(key);
}

bool WorldStorage::uniqueMutationReady(PendingUniqueMutation const& mutation) {
  Maybe<ByteArray> bytes;
  if (mutation.kind == PendingUniqueMutation::Kind::UpdateSector
      || mutation.kind == PendingUniqueMutation::Kind::MergeSector) {
    if (!pollUniqueRecord(sectorUniqueKey(mutation.sector), bytes))
      return false;
    SectorUniqueStore previous;
    if (bytes)
      previous = readSectorUniqueStore(*bytes);
    if (mutation.kind == PendingUniqueMutation::Kind::UpdateSector) {
      for (auto const& uniqueId : previous) {
        if (!mutation.sectorUniques.contains(uniqueId) && !pollUniqueRecord(uniqueIndexKey(uniqueId), bytes))
          return false;
      }
    }
    for (auto const& entry : mutation.sectorUniques) {
      if (!pollUniqueRecord(uniqueIndexKey(entry.first), bytes))
        return false;
    }
    return true;
  }
  return pollUniqueRecord(uniqueIndexKey(mutation.uniqueId), bytes);
}

void WorldStorage::applyUniqueMutation(PendingUniqueMutation const& mutation) {
  m_applyingUniqueMutation = true;
  if (mutation.kind == PendingUniqueMutation::Kind::UpdateSector)
    applySectorUniqueUpdate(mutation.sector, mutation.sectorUniques, false);
  else if (mutation.kind == PendingUniqueMutation::Kind::MergeSector)
    applySectorUniqueUpdate(mutation.sector, mutation.sectorUniques, true);
  else if (mutation.kind == PendingUniqueMutation::Kind::SetEntry)
    applyUniqueIndexSet(mutation.uniqueId, mutation.entry);
  else
    applyUniqueIndexRemove(mutation.uniqueId, mutation.sector);
  m_applyingUniqueMutation = false;
}

void WorldStorage::pumpUniqueIndex(bool wait) {
  RecursiveMutexLocker locker(m_uniqueIndexMutex);
  while (true) {
    while (!m_pendingUniqueMutations.empty() && uniqueMutationReady(m_pendingUniqueMutations.first())) {
      PendingUniqueMutation mutation = m_pendingUniqueMutations.first();
      m_pendingUniqueMutations.eraseAt(0);
      applyUniqueMutation(mutation);
    }
    if (!wait || (m_pendingUniqueMutations.empty() && m_uniqueRecordReads.empty()))
      return;
    // Save and shutdown may wait. A tick or a lookup returns instead.
    MutexLocker diskLocker(m_diskMutex);
    if (!m_diskFailure && !m_diskStop)
      m_diskCv.wait(m_diskMutex);
    if (m_diskFailure)
      std::rethrow_exception(m_diskFailure);
    if (m_diskStop && !m_uniqueRecordReads.empty())
      throw WorldStorageException("WorldStorage disk thread stopped before the unique index read finished");
  }
}

bool WorldStorage::applySectorUniqueUpdate(Sector const& sector, UniqueIndexStore const& sectorUniques, bool merge) {
  Maybe<ByteArray> bytes;
  if (!pollUniqueRecord(sectorUniqueKey(sector), bytes))
    return false;

  SectorUniqueStore previous;
  if (bytes)
    previous = readSectorUniqueStore(*bytes);

  if (!merge) {
    for (auto const& uniqueId : previous) {
      if (!sectorUniques.contains(uniqueId) && !applyUniqueIndexRemove(uniqueId, sector))
        return false;
    }
    previous.clear();
  }

  for (auto const& entry : sectorUniques) {
    if (!applyUniqueIndexSet(entry.first, entry.second))
      return false;
    previous.add(entry.first);
  }

  if (previous.empty()) {
    enqueueRecordRemove(sectorUniqueKey(sector));
    rememberUniqueRecord(sectorUniqueKey(sector), {});
  } else {
    ByteArray written = writeSectorUniqueStore(previous);
    enqueueRecordWrite(sectorUniqueKey(sector), written);
    rememberUniqueRecord(sectorUniqueKey(sector), std::move(written));
  }
  return true;
}

void WorldStorage::updateSectorUniques(Sector const& sector, UniqueIndexStore const& sectorUniques) {
  RecursiveMutexLocker locker(m_uniqueIndexMutex);
  pumpUniqueIndex(false);
  PendingUniqueMutation ready;
  ready.kind = PendingUniqueMutation::Kind::UpdateSector;
  ready.sector = sector;
  ready.sectorUniques = sectorUniques;
  if (m_pendingUniqueMutations.empty() && uniqueMutationReady(ready) && applySectorUniqueUpdate(sector, sectorUniques, false))
    return;
  PendingUniqueMutation mutation;
  mutation.kind = PendingUniqueMutation::Kind::UpdateSector;
  mutation.sector = sector;
  mutation.sectorUniques = sectorUniques;
  m_pendingUniqueMutations.append(std::move(mutation));
}

void WorldStorage::mergeSectorUniques(Sector const& sector, UniqueIndexStore const& sectorUniques) {
  RecursiveMutexLocker locker(m_uniqueIndexMutex);
  pumpUniqueIndex(false);
  PendingUniqueMutation ready;
  ready.kind = PendingUniqueMutation::Kind::MergeSector;
  ready.sector = sector;
  ready.sectorUniques = sectorUniques;
  if (m_pendingUniqueMutations.empty() && uniqueMutationReady(ready) && applySectorUniqueUpdate(sector, sectorUniques, true))
    return;
  PendingUniqueMutation mutation;
  mutation.kind = PendingUniqueMutation::Kind::MergeSector;
  mutation.sector = sector;
  mutation.sectorUniques = sectorUniques;
  m_pendingUniqueMutations.append(std::move(mutation));
}

bool WorldStorage::tryGetUniqueIndexEntry(String const& uniqueId, Maybe<SectorAndPosition>& entry) {
  entry = {};
  RecursiveMutexLocker locker(m_uniqueIndexMutex);
  pumpUniqueIndex(false);
  if (!m_pendingUniqueMutations.empty())
    return false;
  Maybe<ByteArray> bytes;
  if (!pollUniqueRecord(uniqueIndexKey(uniqueId), bytes))
    return false;
  if (bytes)
    entry = readUniqueIndexStore(*bytes).maybe(uniqueId);
  return true;
}

auto WorldStorage::getUniqueIndexEntry(String const& uniqueId) -> Maybe<SectorAndPosition> {
  Maybe<SectorAndPosition> entry;
  if (!tryGetUniqueIndexEntry(uniqueId, entry))
    return {};
  return entry;
}

bool WorldStorage::applyUniqueIndexSet(String const& uniqueId, SectorAndPosition const& sectorAndPosition) {
  Maybe<ByteArray> bytes;
  if (!pollUniqueRecord(uniqueIndexKey(uniqueId), bytes))
    return false;
  UniqueIndexStore uniqueIndex;
  if (bytes)
    uniqueIndex = readUniqueIndexStore(*bytes);
  auto p = uniqueIndex.insert(uniqueId, sectorAndPosition);
  if (!p.second) {
    // Don't need to update the index if the entry was already there and the
    // sector and position haven't changed
    if (p.first->second == sectorAndPosition)
      return true;
    p.first->second = sectorAndPosition;
  }
  ByteArray written = writeUniqueIndexStore(uniqueIndex);
  enqueueRecordWrite(uniqueIndexKey(uniqueId), written);
  rememberUniqueRecord(uniqueIndexKey(uniqueId), std::move(written));
  return true;
}

void WorldStorage::setUniqueIndexEntry(String const& uniqueId, SectorAndPosition const& sectorAndPosition) {
  RecursiveMutexLocker locker(m_uniqueIndexMutex);
  pumpUniqueIndex(false);
  PendingUniqueMutation ready;
  ready.kind = PendingUniqueMutation::Kind::SetEntry;
  ready.uniqueId = uniqueId;
  if (m_pendingUniqueMutations.empty() && uniqueMutationReady(ready) && applyUniqueIndexSet(uniqueId, sectorAndPosition))
    return;
  PendingUniqueMutation mutation;
  mutation.kind = PendingUniqueMutation::Kind::SetEntry;
  mutation.uniqueId = uniqueId;
  mutation.entry = sectorAndPosition;
  m_pendingUniqueMutations.append(std::move(mutation));
}

namespace {

// Constructed after the live lock. Destroyed first on unwind, so the failure
// is visible before another thread can save the half-updated sector.
class LogicalRegionUnwindNote {
public:
  explicit LogicalRegionUnwindNote(WorldStorage& storage)
    : m_storage(storage), m_uncaught(std::uncaught_exceptions()) {}
  ~LogicalRegionUnwindNote() {
    if (std::uncaught_exceptions() > m_uncaught)
      m_storage.noteLogicalRegionThreadFailure();
  }

  LogicalRegionUnwindNote(LogicalRegionUnwindNote const&) = delete;
  LogicalRegionUnwindNote& operator=(LogicalRegionUnwindNote const&) = delete;

private:
  WorldStorage& m_storage;
  int m_uncaught;
};

class WorldStorageLogicalHost : public LogicalSectorHost {
public:
  explicit WorldStorageLogicalHost(WorldStorage& storage) : m_storage(storage) {}

  List<Vec2U> physicalSectors(Vec2U const& region) override {
    return m_storage.logicalPhysicalSectors(region);
  }
  static WorldStorage::Sector asSector(Vec2U const& sector) {
    return WorldStorage::Sector(sector.x(), sector.y());
  }
  List<Vec2U> adjacentPhysicalSectors(Vec2U const& sector) override {
    return m_storage.logicalAdjacentSectors(asSector(sector));
  }
  bool advancePhysicalSector(Vec2U const& sector) override {
    return m_storage.advanceLogicalPhysicalSector(asSector(sector));
  }
  LogicalSectorFact captureFact(Vec2U const& sector) override {
    return m_storage.captureLogicalSectorFact(asSector(sector));
  }
  void renewPhysicalSector(Vec2U const& sector) override {
    m_storage.renewLogicalPhysicalSector(asSector(sector));
  }
  void servicePhysicalSectorLifetime(Vec2U const& sector, float dt) override {
    m_storage.serviceLogicalPhysicalSector(asSector(sector), dt);
  }
  bool physicalSectorLoaded(Vec2U const& sector) override {
    return m_storage.logicalPhysicalSectorLoaded(asSector(sector));
  }
  bool logicalWorkPending() override {
    return m_storage.terraformWorkPending();
  }
  Maybe<Vec2U> logicalRegionForPhysicalSector(Vec2U const& sector) override {
    return m_storage.logicalRegionForPhysicalSector(sector);
  }
  String performanceMode() override {
    if (!RootBase::singletonPtr())
      return "legacy";
    return Root::singleton().configuration()->get("worldThreading", JsonObject())
        .getString("performanceMode", "legacy");
  }
  unsigned reservedSystemWorkers() override {
    if (!RootBase::singletonPtr())
      return 1;
    return Root::singleton().configuration()->get("worldThreading", JsonObject())
        .getUInt("reservedSystemWorkers", 1);
  }
  void collectPlayerFocus(List<SectorPlayerFocus>& players) override {
    players = m_storage.logicalPlayerFocus();
  }
  float worldWidthTiles() override {
    return m_storage.logicalWorldWidthTiles();
  }

private:
  WorldStorage& m_storage;
};

}

void WorldStorage::setLogicalWindowPreview(bool enabled) {
  {
    RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
    m_logicalWindowPreview = enabled;
  }
  // The option is already off here, so publishLogicalWindow cannot start a new
  // runtime while the threads of the old one finish.
  if (!enabled)
    stopLogicalWindowThreads();
  if (enabled)
    stopPreviewOffGenerationThread();
  else
    ensurePreviewOffGenerationThread();
}

bool WorldStorage::logicalWindowPreviewEnabled() const {
  return m_logicalWindowPreview;
}

unsigned WorldStorage::lastLogicalRegionPassDeadlineMilliseconds() const {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  if (!m_logicalSectorRuntime)
    return 0;
  return m_logicalSectorRuntime->lastRegionPassDeadlineMilliseconds();
}

size_t WorldStorage::logicalComputeLeaseLimit() const {
  if (!m_generatorFacade)
    return 0;
  return m_generatorFacade->logicalComputeLeaseLimit();
}

uint64_t WorldStorage::ownerStagesComputedOnWorkers() const {
  if (!m_generatorFacade)
    return 0;
  return m_generatorFacade->ownerStagesComputedOnWorkers();
}

uint64_t WorldStorage::baseTilesComputedOnWorkers() const {
  if (!m_generatorFacade)
    return 0;
  return m_generatorFacade->baseTilesComputedOnWorkers();
}

uint64_t WorldStorage::microDungeonFactoriesComputedOnWorkers() const {
  if (!m_generatorFacade)
    return 0;
  return m_generatorFacade->microDungeonFactoriesComputedOnWorkers();
}

void WorldStorage::publishLogicalWindow(List<Vec2U> const& regions, uint64_t epoch) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  if (!m_logicalWindowPreview)
    return;
  if (!m_logicalSectorRuntime) {
    if (m_generatorFacade)
      m_generatorFacade->logicalGenerationStarting();
    m_logicalHost = make_unique<WorldStorageLogicalHost>(*this);
    m_logicalSectorRuntime = make_unique<LogicalSectorRuntime>(*m_logicalHost);
  }
  m_logicalSectorRuntime->publishLogicalRegions(regions, epoch);
}

void WorldStorage::noteSectorRequests(List<Sector> const& sectors) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  m_sectorRequestsTracked = true;
  m_requestedSectors.clear();
  for (auto const& sector : sectors) {
    m_requestedSectors.add(sector);
    m_advanceOnlySectors.remove(sector);
  }
}

void WorldStorage::noteSectorRequest(Sector const& sector) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  m_sectorRequestsTracked = true;
  m_requestedSectors.add(sector);
  m_advanceOnlySectors.remove(sector);
}

bool WorldStorage::sectorRequested(Sector const& sector) const {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  if (!m_sectorRequestsTracked)
    return true;
  return m_requestedSectors.contains(sector);
}

SectorLoadLevel WorldStorage::sectorLoadLevelOrNone(Sector const& sector) const {
  if (auto metadata = m_sectorMetadata.ptr(sector))
    return metadata->loadLevel;
  return SectorLoadLevel::None;
}

void WorldStorage::releaseAdvanceOnlySector(Sector const& sector) {
  if (!m_sectorRequestsTracked || m_requestedSectors.contains(sector))
    return;
  auto metadata = m_sectorMetadata.ptr(sector);
  if (!metadata || metadata->generationLevel != SectorGenerationLevel::Complete)
    return;
  if (metadata->loadLevel <= SectorLoadLevel::Tiles)
    return;
  if (m_entityMap) {
    bool keepAlive = false;
    m_entityMap->forEachEntity(RectF(m_tileArray->sectorRegion(sector)), [&](EntityPtr const& entity) {
      if (!keepAlive && belongsInSector(sector, entity->position()) && m_generatorFacade->entityKeepAlive(this, entity))
        keepAlive = true;
    });
    if (keepAlive) {
      metadata->timeToLive = randomizedSectorTTL();
      return;
    }
  }
  unloadSectorToLevel(sector, SectorLoadLevel::Tiles);
}

void WorldStorage::noteLogicalWindowInterest(List<Sector> const& sectors) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  if (!m_tileArray)
    return;
  WorldRegionPartition partition(WorldGeometry(m_tileArray->size()));
  for (auto const& sector : sectors) {
    if (auto region = partition.regionForSector(Vec2U(sector[0], sector[1]))) {
      bool found = false;
      for (auto const& existing : m_logicalWindowExtras) {
        if (existing == *region)
          found = true;
      }
      if (!found)
        m_logicalWindowExtras.append(*region);
    }
  }
}

List<Vec2U> WorldStorage::takeLogicalWindowExtras() {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  auto extras = m_logicalWindowExtras;
  m_logicalWindowExtras.clear();
  return extras;
}

void WorldStorage::setLogicalPlayerFocus(List<SectorPlayerFocus> focus) {
  MutexLocker locker(m_logicalPlayerFocusMutex);
  m_logicalPlayerFocus = std::move(focus);
}

List<SectorPlayerFocus> WorldStorage::logicalPlayerFocus() const {
  MutexLocker locker(m_logicalPlayerFocusMutex);
  return m_logicalPlayerFocus;
}

float WorldStorage::logicalWorldWidthTiles() const {
  if (!m_tileArray)
    return 0;
  return static_cast<float>(m_tileArray->size()[0]);
}

void WorldStorage::lockLogicalWindowLive() {
  m_logicalWindowLiveMutex.lock();
  if (m_logicalWindowLiveDepth++ == 0)
    m_logicalWindowLiveOwner = std::this_thread::get_id();
}

void WorldStorage::unlockLogicalWindowLive() {
  starAssert(logicalWindowLiveHeldByThisThread());
  if (--m_logicalWindowLiveDepth == 0)
    m_logicalWindowLiveOwner = std::thread::id();
  m_logicalWindowLiveMutex.unlock();
}

bool WorldStorage::logicalWindowLiveHeldByThisThread() const {
  return logicalWindowLiveHolds() > 0;
}

unsigned WorldStorage::logicalWindowLiveHolds() const {
  // Only this thread stores its own id, so a match means the depth is ours.
  return m_logicalWindowLiveOwner == std::this_thread::get_id() ? m_logicalWindowLiveDepth : 0;
}

void WorldStorage::resumeLogicalWindowThreads(float dt) {
  if (m_logicalSectorRuntime)
    m_logicalSectorRuntime->resume(dt);
}

void WorldStorage::setLogicalWindowDelta(float dt) {
  m_logicalWindowDelta = dt;
}

List<Vec2U> WorldStorage::logicalPhysicalSectors(Vec2U const& region) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*this);
  if (!m_tileArray)
    return {};
  WorldRegionPartition partition(WorldGeometry(m_tileArray->size()));
  return physicalSectorsForLogicalRegion(partition, region);
}

List<Vec2U> WorldStorage::logicalAdjacentSectors(Sector const& sector) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*this);
  List<Vec2U> adjacent;
  if (!m_tileArray || !m_tileArray->sectorValid(sector))
    return adjacent;
  for (auto const& neighbor : adjacentSectors(sector))
    adjacent.append(Vec2U(neighbor[0], neighbor[1]));
  return adjacent;
}

bool WorldStorage::advanceLogicalPhysicalSector(Sector const& sector) {
  try {
    bool advanced = advanceLogicalPhysicalSectorBody(sector);
    noteWorldGenerationProgress();
    return advanced;
  } catch (...) {
    // Covers the unlocked preparation stages. Locked stages already noted the
    // failure before releasing the live lock.
    noteLogicalRegionThreadFailure();
    throw;
  }
}

WorldStorage::LogicalPreparedTileLoad WorldStorage::prepareLogicalTileLoadOutsideLiveLock(Sector const& sector) {
  starAssert(!logicalWindowLiveHeldByThisThread());
  LogicalPreparedTileLoad prepared;
  // Database reads already take their own lock. Decode uses Root databases and
  // no live tile array. ExplorationProfile is updated later, under the live lock.
  // The region thread waits for this read and decode. Returning not-ready made
  // every sector pay another region pass, and on Windows that pass sleeps about
  // 15 ms. World-thread callers of loadSector still do not wait.
  Maybe<ByteArray> res;
  shared_ptr<DiskReadJob> read;
  shared_ptr<DiskDecodeJob> decode;
  {
    MutexLocker locker(m_logicalTilePrepareMutex);
    auto& pending = m_pendingLogicalTilePrepares[sector];
    if (!pending.read)
      pending.read = beginSectorRead(tileSectorKey(sector));
    read = pending.read;
  }
  waitForDiskRead(read);
  {
    MutexLocker locker(m_logicalTilePrepareMutex);
    res = read->result;
    if (res) {
      auto& pending = m_pendingLogicalTilePrepares[sector];
      if (!pending.decode)
        pending.decode = beginTileDecode(*res);
      decode = pending.decode;
    } else {
      m_pendingLogicalTilePrepares.remove(sector);
    }
  }
  if (decode) {
    waitForDiskDecode(decode);
    MutexLocker locker(m_logicalTilePrepareMutex);
    prepared.found = true;
    prepared.byteCount = res->size();
    if (decode->tileStore)
      prepared.store = std::move(*decode->tileStore);
    m_pendingLogicalTilePrepares.remove(sector);
  }
  m_logicalTileLoadsPreparedOutsideLiveLock.fetch_add(1, std::memory_order_relaxed);
  // Harness hold: RAII so an exception cannot leave the held count stuck.
  struct PrepareHoldNote {
    WorldStorage& storage;
    bool active = false;
    explicit PrepareHoldNote(WorldStorage& owner) : storage(owner) {
      if (!storage.m_logicalTilePrepareHold.load(std::memory_order_acquire))
        return;
      active = true;
      storage.m_logicalTilePrepareHeld.fetch_add(1, std::memory_order_acq_rel);
      while (storage.m_logicalTilePrepareHold.load(std::memory_order_acquire))
        Thread::sleep(1);
    }
    ~PrepareHoldNote() {
      if (active)
        storage.m_logicalTilePrepareHeld.fetch_sub(1, std::memory_order_acq_rel);
    }
    PrepareHoldNote(PrepareHoldNote const&) = delete;
    PrepareHoldNote& operator=(PrepareHoldNote const&) = delete;
  } hold(*this);
  return prepared;
}

void WorldStorage::installPreparedLogicalTiles(Sector const& sector, LogicalPreparedTileLoad prepared) {
  starAssert(logicalWindowLiveHeldByThisThread());
  if (!m_tileArray || !m_tileArray->sectorValid(sector))
    return;
  auto& metadata = m_sectorMetadata[sector];
  if (metadata.loadLevel >= SectorLoadLevel::Tiles)
    return;

  TileRevisionScope revisionScope(TileRevisionCause::Storage, m_tileArray->revisionTrackingEnabled());
  if (prepared.found) {
    if (m_explorationProfile) {
      m_explorationProfile->count("tileSectorsFromStorage");
      m_explorationProfile->count("tileBytesFromStorage", prepared.byteCount);
    }
    m_tileArray->loadSector(sector, std::move(prepared.store.tiles));
    markTileSectorSynced(sector);
    metadata.generationLevel = prepared.store.generationLevel;
  } else {
    if (m_explorationProfile)
      m_explorationProfile->count("tileSectorsDefault");
    if (!m_tileArray->sectorLoaded(sector))
      m_tileArray->loadDefaultSector(sector);
    m_tileArray->markSectorDirty(sector);
    m_syncedTileRevisions.remove(sector);
  }

  metadata.loadLevel = SectorLoadLevel::Tiles;
  metadata.timeToLive = randomizedSectorTTL();
  if (m_sectorThreads)
    m_sectorThreads->loaded(sector, m_tileArray->size());
  if (m_regionObservation)
    m_regionObservation->changed(Vec2U(sector));
  m_generatorFacade->sectorLoadLevelChanged(this, sector, SectorLoadLevel::Tiles);
}

uint64_t WorldStorage::logicalTileLoadsPreparedOutsideLiveLock() const {
  return m_logicalTileLoadsPreparedOutsideLiveLock.load(std::memory_order_relaxed);
}

void WorldStorage::setLogicalTilePrepareHold(bool hold) {
  m_logicalTilePrepareHold.store(hold, std::memory_order_release);
}

bool WorldStorage::logicalTilePrepareHeld() const {
  return m_logicalTilePrepareHeld.load(std::memory_order_acquire) != 0;
}

bool WorldStorage::advanceLogicalPhysicalSectorBody(Sector const& sector) {
  // A full load starts the entity read and returns. The region thread waits
  // for that read here, outside the live lock, and installs it in the same
  // advance. Leaving the install for the next pass made terraforming miss the
  // 60 s test limit on Windows.
  for (unsigned diskAttempt = 0; diskAttempt < 4; ++diskAttempt) {
  SectorGenerationLevel level = SectorGenerationLevel::None;
  uint64_t revision = 0;
  ServerTileSectorArray::ArrayPtr prepared;
  LogicalGenerationSnapshot snapshot;
  bool havePreparedTiles = false;
  LogicalPreparedTileLoad preparedTiles;
  bool retryDisk = false;
  shared_ptr<DiskReadJob> pendingRead;
  shared_ptr<DiskDecodeJob> pendingDecode;
  // SectorThreadTerrain: disk read and tile decode stay off the live lock.
  // A caller that already holds that lock keeps the previous locked load.
  if (m_logicalWindowPreview && !logicalWindowLiveHeldByThisThread()) {
    bool needTiles = false;
    {
      RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
      LogicalRegionUnwindNote unwind(*this);
      if (!m_tileArray || !m_tileArray->sectorValid(sector))
        return false;
      if (!m_logicalSectorRuntime)
        return false;
      auto metadata = m_sectorMetadata.ptr(sector);
      needTiles = !metadata || metadata->loadLevel < SectorLoadLevel::Tiles;
    }
    if (needTiles) {
      preparedTiles = prepareLogicalTileLoadOutsideLiveLock(sector);
      if (!preparedTiles.ready)
        return false;
      havePreparedTiles = true;
    }
  }
  {
    RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
    LogicalRegionUnwindNote unwind(*this);
    if (!m_tileArray || !m_tileArray->sectorValid(sector))
      return false;
    // The window is stopping and no region counts as published any more, so
    // every neighbor would look like an open edge. Start nothing new.
    if (!m_logicalSectorRuntime)
      return false;
    if (havePreparedTiles)
      installPreparedLogicalTiles(sector, std::move(preparedTiles));
    // Generation, including terraform, needs this sector loaded. A sector
    // that is already complete and unrequested does not stay loaded.
    processTerraformQueue();
    bool requested = !m_sectorRequestsTracked || m_requestedSectors.contains(sector);
    if (!requested) {
      if (auto metadata = m_sectorMetadata.ptr(sector))
        level = metadata->generationLevel;
      if (level == SectorGenerationLevel::Complete && !m_terraformQueue.contains(sector)) {
        releaseAdvanceOnlySector(sector);
        return sectorActive(sector);
      }
    }
    m_logicalNeighborRecursion = false;
    try {
      loadSectorToLevel(sector, SectorLoadLevel::Loaded);
    } catch (...) {
      m_logicalNeighborRecursion = true;
      throw;
    }
    m_logicalNeighborRecursion = true;
    if (diskAttempt + 1 < 4 && LogicalSectorRuntime::currentThreadIsRegionThread()
        && sectorLoadLevelOrNone(sector) < SectorLoadLevel::Loaded) {
      if (auto pending = m_pendingSectorDiskLoads.ptr(sector)) {
        pendingRead = pending->entityRead ? pending->entityRead : pending->tileRead;
        pendingDecode = pending->entityDecode ? pending->entityDecode : pending->tileDecode;
        retryDisk = pendingRead || pendingDecode;
      }
    }
    if (!retryDisk) {
    if (auto metadata = m_sectorMetadata.ptr(sector))
      level = metadata->generationLevel;
    processTerraformQueue();
    if (auto metadata = m_sectorMetadata.ptr(sector))
      level = metadata->generationLevel;
    if (level == SectorGenerationLevel::Terraform) {
      if (!m_generatorFacade || !m_generatorFacade->terraformTemplateReady())
        return false;
      // The load above can stop early. Reapplying the biome replaces the
      // entities of this sector and reads the tiles around it, so wait for both.
      // Do not skip unpublished neighbors here: a requested region is published
      // with its halo, so only a sector at the outer edge keeps waiting.
      if (sectorLoadLevel(sector) != SectorLoadLevel::Loaded)
        return false;
      for (auto const& neighbor : adjacentSectors(sector)) {
        // A complete neighbor that nobody requested stays at tiles. Its tiles
        // are enough for this terraform. An unfinished neighbor still has to
        // be loaded.
        if (auto neighborMeta = m_sectorMetadata.ptr(neighbor)) {
          if (neighborMeta->generationLevel == SectorGenerationLevel::Complete
              && neighborMeta->loadLevel >= SectorLoadLevel::Tiles)
            continue;
        }
        if (sectorLoadLevel(neighbor) < SectorLoadLevel::Entities)
          return false;
      }
      // Reapplying the biome replaces entities, so all of it needs the lock.
      TileRevisionScope revisionScope(TileRevisionCause::WorldGeneration, m_tileArray->revisionTrackingEnabled());
      m_generatorFacade->terraformSector(this, sector);
      auto& metadata = m_sectorMetadata[sector];
      metadata.generationLevel = SectorGenerationLevel::Complete;
      m_tileArray->markSectorDirty(sector);
      metadata.timeToLive = randomizedSectorTTL();
      releaseAdvanceOnlySector(sector);
      return sectorActive(sector);
    }
    if (level == SectorGenerationLevel::Complete && !m_terraformQueue.contains(sector)) {
      releaseAdvanceOnlySector(sector);
      return sectorActive(sector);
    }
    if (level == SectorGenerationLevel::Complete && m_terraformQueue.contains(sector))
      return false;
    snapshot.sector = sector;
    if (level == SectorGenerationLevel::None) {
      snapshot.stage = SectorGenerationLevel::BaseTiles;
      prepared = m_tileArray->copySector(sector);
      revision = m_tileArray->sectorRevision(sector);
    } else {
      auto next = static_cast<SectorGenerationLevel>(static_cast<uint8_t>(level) + 1);
      if (next > SectorGenerationLevel::Complete)
        next = SectorGenerationLevel::Complete;
      for (auto const& neighbor : adjacentSectors(sector)) {
        // A neighbor whose region is not published has no thread and never
        // reaches this level. A published neighbor that is still behind keeps
        // blocking. Do not load or generate the unpublished region.
        if (!logicalSectorRegionPublished(neighbor))
          continue;
        auto neighborLevel = sectorGenerationLevel(neighbor);
        if (!neighborLevel || *neighborLevel < level) {
          if (LogicalGenerationMetrics::enabled())
            LogicalGenerationMetrics::noteNeighborBlocked(sector[0], sector[1], Time::monotonicTime());
          return false;
        }
      }
      snapshot.stage = next;
      int halo = next == SectorGenerationLevel::Finalize ? 1 : (int)WorldSectorSize - 1;
      auto haloSectors = m_tileArray->validSectorsFor(m_tileArray->sectorRegion(sector).padded(halo));
      for (auto const& haloSector : haloSectors) {
        if (!m_tileArray->sectorLoaded(haloSector)) {
          if (logicalSectorRegionPublished(haloSector))
            return false;
          // Snapshot-only boundary tiles. CaveLiquid asserts on NullMaterialId,
          // and these tiles are not installed into the unpublished sector.
          ServerTile boundary;
          boundary.foreground = EmptyMaterialId;
          boundary.background = EmptyMaterialId;
          snapshot.sectors[haloSector] = make_shared<ServerTileSectorArray::Array>(boundary);
          continue;
        }
        auto copied = m_tileArray->copySector(haloSector);
        if (!copied)
          return false;
        snapshot.sectors[haloSector] = shared_ptr<ServerTileSectorArray::Array>(std::move(copied));
        snapshot.revisions[haloSector] = m_tileArray->sectorRevision(haloSector);
      }
    }
    if (m_generatorFacade)
      m_generatorFacade->captureLogicalGenerationSnapshot(this, snapshot);
    }
  }

  if (retryDisk) {
    if (pendingRead && !sectorReadDone(pendingRead))
      waitForDiskRead(pendingRead);
    if (pendingDecode && !sectorDecodeDone(pendingDecode))
      waitForDiskDecode(pendingDecode);
    continue;
  }

  if (level == SectorGenerationLevel::None) {
    if (!prepared || !m_generatorFacade)
      return false;
    // Private BaseTiles preparation. Other sector threads do the same work
    // without holding the live lock.
    bool metrics = LogicalGenerationMetrics::enabled();
    if (metrics)
      LogicalGenerationMetrics::beginGenerate();
    double computeStart = metrics ? Time::monotonicTime() : 0.0;
    bool filled = m_generatorFacade->prepareLogicalBaseTiles(this, snapshot, *prepared);
    if (metrics) {
      double computeSeconds = Time::monotonicTime() - computeStart;
      LogicalGenerationMetrics::noteStage(LogicalGenerationStage::BaseTiles, computeSeconds);
      LogicalGenerationMetrics::noteSectorCompute(computeSeconds);
      LogicalGenerationMetrics::endGenerate();
    }
    if (!filled)
      return false;
    double commitStart = metrics ? Time::monotonicTime() : 0.0;
    RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
    LogicalRegionUnwindNote unwind(*this);
    auto metadata = m_sectorMetadata.ptr(sector);
    if (!metadata || metadata->generationLevel != SectorGenerationLevel::None) {
      if (metrics)
        LogicalGenerationMetrics::noteCommit(Time::monotonicTime() - commitStart);
      return sectorActive(sector);
    }
    if (m_tileArray->sectorRevision(sector) != revision || !m_generatorFacade->logicalTemplateCurrent(snapshot)) {
      if (metrics)
        LogicalGenerationMetrics::noteCommit(Time::monotonicTime() - commitStart);
      return false;
    }
    m_tileArray->loadSector(sector, std::move(prepared));
    auto collisionRegion = m_tileArray->sectorRegion(sector).padded(CollisionGenerator::BlockInfluenceRadius);
    for (int x = collisionRegion.xMin(); x < collisionRegion.xMax(); ++x) {
      for (int y = collisionRegion.yMin(); y < collisionRegion.yMax(); ++y)
        m_tileArray->modifyCollisionCache({x, y}, [](bool& dirty, auto&) { dirty = true; });
    }
    metadata->generationLevel = SectorGenerationLevel::BaseTiles;
    m_tileArray->markSectorDirty(sector);
    metadata->timeToLive = randomizedSectorTTL();
    if (metrics) {
      LogicalGenerationMetrics::noteCommit(Time::monotonicTime() - commitStart);
      LogicalGenerationMetrics::noteAdvanced();
    }
    return sectorActive(sector);
  }

  if (!m_generatorFacade || snapshot.stage == SectorGenerationLevel::None)
    return false;

  // Later stages run on the snapshot. Other sector threads do the same work
  // without holding the live lock. The lock returns only for the short commit.
  bool metrics = LogicalGenerationMetrics::enabled();
  if (metrics)
    LogicalGenerationMetrics::beginGenerate();
  double computeStart = metrics ? Time::monotonicTime() : 0.0;
  auto result = m_generatorFacade->prepareLogicalGenerationStage(this, snapshot);
  if (metrics) {
    double computeSeconds = Time::monotonicTime() - computeStart;
    LogicalGenerationMetrics::noteStage(logicalGenerationStageForLevel(static_cast<uint8_t>(snapshot.stage)), computeSeconds);
    LogicalGenerationMetrics::noteSectorCompute(computeSeconds);
    LogicalGenerationMetrics::endGenerate();
  }
  if (!result.ready)
    return false;

  double commitStart = metrics ? Time::monotonicTime() : 0.0;
  // Copying a world template takes tens of milliseconds. Do it before the lock.
  m_generatorFacade->prepareLogicalCommit(snapshot, result);
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*this);
  auto metadata = m_sectorMetadata.ptr(sector);
  if (!metadata || metadata->generationLevel != level) {
    if (metrics)
      LogicalGenerationMetrics::noteCommit(Time::monotonicTime() - commitStart);
    return sectorActive(sector);
  }
  for (auto const& entry : snapshot.revisions.pairs()) {
    if (m_tileArray->sectorRevision(entry.first) != entry.second) {
      if (metrics)
        LogicalGenerationMetrics::noteCommit(Time::monotonicTime() - commitStart);
      return false;
    }
  }
  TileRevisionScope revisionScope(TileRevisionCause::WorldGeneration, m_tileArray->revisionTrackingEnabled());
  if (!m_generatorFacade->logicalTemplateCurrent(snapshot) || !m_generatorFacade->commitLogicalGenerationStage(this, result)) {
    if (metrics)
      LogicalGenerationMetrics::noteCommit(Time::monotonicTime() - commitStart);
    return false;
  }
  metadata->generationLevel = snapshot.stage;
  m_tileArray->markSectorDirty(sector);
  metadata->timeToLive = randomizedSectorTTL();
  if (metrics) {
    LogicalGenerationMetrics::noteCommit(Time::monotonicTime() - commitStart);
    LogicalGenerationMetrics::noteAdvanced();
    if (metadata->generationLevel == SectorGenerationLevel::Complete)
      LogicalGenerationMetrics::noteCompleted();
  }
  releaseAdvanceOnlySector(sector);
  return sectorActive(sector);
  }
  return false;
}

LogicalSectorFact WorldStorage::captureLogicalSectorFact(Sector const& sector) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*this);
  LogicalSectorFact fact;
  fact.sector = Vec2U(sector[0], sector[1]);
  if (auto metadata = m_sectorMetadata.ptr(sector)) {
    fact.loadLevel = static_cast<uint8_t>(metadata->loadLevel);
    fact.generationLevel = static_cast<uint8_t>(metadata->generationLevel);
  }
  if (m_tileArray)
    fact.revision = m_tileArray->sectorRevision(sector);
  return fact;
}

void WorldStorage::renewLogicalPhysicalSector(Sector const& sector) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*this);
  auto metadata = m_sectorMetadata.ptr(sector);
  if (!metadata)
    return;
  bool requested = !m_sectorRequestsTracked || m_requestedSectors.contains(sector);
  if (requested) {
    metadata->timeToLive = randomizedSectorTTL();
    return;
  }
  // Generated ahead of any request. Tiles may stay while the region is
  // published, but a complete sector does not stay active.
  releaseAdvanceOnlySector(sector);
}

void WorldStorage::serviceLogicalPhysicalSector(Sector const& sector, float dt) {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*this);
  auto metadata = m_sectorMetadata.ptr(sector);
  if (!metadata)
    return;
  metadata->timeToLive -= dt > 0.0f ? dt : m_logicalWindowDelta;
  if (metadata->timeToLive > 0.0f)
    return;
  bool keepAlive = false;
  if (m_entityMap) {
    m_entityMap->forEachEntity(RectF(m_tileArray->sectorRegion(sector)), [&](EntityPtr const& entity) {
      if (!keepAlive && belongsInSector(sector, entity->position()) && m_generatorFacade->entityKeepAlive(this, entity))
        keepAlive = true;
    });
  }
  if (keepAlive) {
    metadata->timeToLive = randomizedSectorTTL();
    return;
  }
  unloadSectorToLevel(sector, SectorLoadLevel::None);
}

bool WorldStorage::logicalPhysicalSectorLoaded(Sector const& sector) const {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*const_cast<WorldStorage*>(this));
  if (auto metadata = m_sectorMetadata.ptr(sector))
    return metadata->loadLevel != SectorLoadLevel::None;
  return false;
}

Maybe<Vec2U> WorldStorage::logicalRegionForPhysicalSector(Vec2U const& sector) const {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  LogicalRegionUnwindNote unwind(*const_cast<WorldStorage*>(this));
  if (!m_tileArray)
    return {};
  WorldRegionPartition partition(WorldGeometry(m_tileArray->size()));
  return partition.regionForSector(sector);
}

bool WorldStorage::logicalSectorRegionPublished(Sector const& sector) const {
  RecursiveMutexLocker locker(m_logicalWindowLiveMutex);
  if (!m_logicalWindowPreview || !m_logicalSectorRuntime || !m_tileArray)
    return false;
  WorldRegionPartition partition(WorldGeometry(m_tileArray->size()));
  auto region = partition.regionForSector(Vec2U(sector[0], sector[1]));
  if (!region)
    return false;
  for (auto const& published : m_logicalSectorRuntime->publishedRegions()) {
    if (published == *region)
      return true;
  }
  return false;
}

bool WorldStorage::applyUniqueIndexRemove(String const& uniqueId, Sector const& sector) {
  Maybe<ByteArray> bytes;
  if (!pollUniqueRecord(uniqueIndexKey(uniqueId), bytes))
    return false;
  if (!bytes)
    return true;
  UniqueIndexStore uniqueIndex = readUniqueIndexStore(*bytes);
  if (auto sectorAndPosition = uniqueIndex.maybe(uniqueId)) {
    if (sectorAndPosition->first == sector) {
      uniqueIndex.remove(uniqueId);
      if (uniqueIndex.empty()) {
        enqueueRecordRemove(uniqueIndexKey(uniqueId));
        rememberUniqueRecord(uniqueIndexKey(uniqueId), {});
      } else {
        ByteArray written = writeUniqueIndexStore(uniqueIndex);
        enqueueRecordWrite(uniqueIndexKey(uniqueId), written);
        rememberUniqueRecord(uniqueIndexKey(uniqueId), std::move(written));
      }
    }
  }
  return true;
}

void WorldStorage::removeUniqueIndexEntry(String const& uniqueId, Sector const& sector) {
  RecursiveMutexLocker locker(m_uniqueIndexMutex);
  pumpUniqueIndex(false);
  PendingUniqueMutation ready;
  ready.kind = PendingUniqueMutation::Kind::RemoveEntry;
  ready.uniqueId = uniqueId;
  if (m_pendingUniqueMutations.empty() && uniqueMutationReady(ready) && applyUniqueIndexRemove(uniqueId, sector))
    return;
  PendingUniqueMutation mutation;
  mutation.kind = PendingUniqueMutation::Kind::RemoveEntry;
  mutation.uniqueId = uniqueId;
  mutation.sector = sector;
  m_pendingUniqueMutations.append(std::move(mutation));
}

void WorldStorage::setDiskWriteHold(bool hold) {
  m_diskWriteHold.store(hold, std::memory_order_release);
  MutexLocker locker(m_diskMutex);
  if (!hold)
    m_diskWriteHeld.store(false, std::memory_order_release);
  m_diskCv.broadcast();
}

bool WorldStorage::diskWriteHeld() const {
  return m_diskWriteHeld.load(std::memory_order_acquire);
}

void WorldStorage::throwIfDiskFailed() {
  std::exception_ptr failure;
  {
    MutexLocker locker(m_diskMutex);
    failure = m_diskFailure;
  }
  if (failure)
    std::rethrow_exception(failure);
}

void WorldStorage::ensureDiskThread() {
  if (!m_diskThread)
    m_diskThread = Thread::invoke("WorldStorageDisk", [this]() { diskThreadMain(); });
}

void WorldStorage::failDiskJobs() {
  auto stopped = std::make_exception_ptr(WorldStorageException("WorldStorage disk thread stopped"));
  for (auto& job : m_diskDecodeJobs) {
    if (!job->done) {
      job->failure = stopped;
      job->done = true;
    }
  }
  m_diskDecodeJobs.clear();
  for (auto& job : m_diskReadJobs) {
    if (!job->done) {
      job->failure = stopped;
      job->done = true;
    }
  }
  m_diskReadJobs.clear();
  m_diskCv.broadcast();
}

shared_ptr<WorldStorage::DiskReadJob> WorldStorage::beginSectorRead(ByteArray const& key) {
  throwIfDiskFailed();
  auto job = make_shared<DiskReadJob>();
  job->key = key;
  MutexLocker locker(m_diskMutex);
  ensureDiskThread();
  m_diskReadJobs.append(job);
  m_diskCv.broadcast();
  return job;
}

bool WorldStorage::sectorReadDone(shared_ptr<DiskReadJob> const& job) {
  MutexLocker locker(m_diskMutex);
  if (job->failure)
    std::rethrow_exception(job->failure);
  if (m_diskFailure)
    std::rethrow_exception(m_diskFailure);
  if (!job->done && m_diskStop)
    throw WorldStorageException("WorldStorage disk thread stopped before the sector read finished");
  return job->done;
}

void WorldStorage::waitForDiskRead(shared_ptr<DiskReadJob> const& job) {
  MutexLocker locker(m_diskMutex);
  while (!job->done && !job->failure && !m_diskFailure && !m_diskStop)
    m_diskCv.wait(m_diskMutex);
  if (job->failure)
    std::rethrow_exception(job->failure);
  if (m_diskFailure)
    std::rethrow_exception(m_diskFailure);
  if (!job->done)
    throw WorldStorageException("WorldStorage disk thread stopped before the sector read finished");
}

void WorldStorage::waitForDiskDecode(shared_ptr<DiskDecodeJob> const& job) {
  MutexLocker locker(m_diskMutex);
  while (!job->done && !job->failure && !m_diskFailure && !m_diskStop)
    m_diskCv.wait(m_diskMutex);
  if (job->failure)
    std::rethrow_exception(job->failure);
  if (m_diskFailure)
    std::rethrow_exception(m_diskFailure);
  if (!job->done)
    throw WorldStorageException("WorldStorage disk thread stopped before the sector decode finished");
}

shared_ptr<WorldStorage::DiskDecodeJob> WorldStorage::beginTileDecode(ByteArray const& bytes) {
  auto job = make_shared<DiskDecodeJob>();
  job->bytes = bytes;
  job->tiles = true;
  MutexLocker locker(m_diskMutex);
  ensureDiskThread();
  m_diskDecodeJobs.append(job);
  m_diskCv.broadcast();
  return job;
}

shared_ptr<WorldStorage::DiskDecodeJob> WorldStorage::beginEntityDecode(ByteArray const& bytes) {
  auto job = make_shared<DiskDecodeJob>();
  job->bytes = bytes;
  job->tiles = false;
  MutexLocker locker(m_diskMutex);
  ensureDiskThread();
  m_diskDecodeJobs.append(job);
  m_diskCv.broadcast();
  return job;
}

bool WorldStorage::pollSavedEntitySector(Sector const& sector, Maybe<EntitySectorStore>& store) {
  store = {};
  auto& pending = m_pendingSavedEntitySectors[sector];
  if (!pending.read)
    pending.read = beginSectorRead(entitySectorKey(sector));
  if (!sectorReadDone(pending.read))
    return false;
  if (!pending.read->result) {
    m_pendingSavedEntitySectors.remove(sector);
    return true;
  }
  if (!pending.decode)
    pending.decode = beginEntityDecode(*pending.read->result);
  if (!sectorDecodeDone(pending.decode))
    return false;
  store = std::move(*pending.decode->entityStore);
  m_pendingSavedEntitySectors.remove(sector);
  return true;
}

void WorldStorage::waitForSavedEntitySector(Sector const& sector, Maybe<EntitySectorStore>& store) {
  while (!pollSavedEntitySector(sector, store)) {
    MutexLocker locker(m_diskMutex);
    if (m_diskFailure)
      std::rethrow_exception(m_diskFailure);
    if (m_diskStop)
      throw WorldStorageException("WorldStorage disk thread stopped before the entity sector read finished");
    m_diskCv.wait(m_diskMutex);
  }
}

bool WorldStorage::sectorDecodeDone(shared_ptr<DiskDecodeJob> const& job) {
  MutexLocker locker(m_diskMutex);
  if (job->failure)
    std::rethrow_exception(job->failure);
  if (m_diskFailure)
    std::rethrow_exception(m_diskFailure);
  if (!job->done && m_diskStop)
    throw WorldStorageException("WorldStorage disk thread stopped before the sector decode finished");
  return job->done;
}

bool WorldStorage::tryFindSectorRecord(ByteArray const& key, Maybe<ByteArray>& bytes, shared_ptr<DiskReadJob>& job) {
  if (!job)
    job = beginSectorRead(key);
  if (!sectorReadDone(job))
    return false;
  bytes = job->result;
  return true;
}

Maybe<ByteArray> WorldStorage::findSectorRecord(ByteArray const& key) {
  auto job = beginSectorRead(key);
  MutexLocker locker(m_diskMutex);
  while (!job->done && !m_diskFailure && !m_diskStop)
    m_diskCv.wait(m_diskMutex);
  if (job->failure)
    std::rethrow_exception(job->failure);
  if (m_diskFailure)
    std::rethrow_exception(m_diskFailure);
  if (!job->done)
    throw WorldStorageException("WorldStorage disk thread stopped before the sector read finished");
  return job->result;
}

WorldStorage::TileSectorStore WorldStorage::readSavedTileSector(ByteArray const& bytes) {
  auto job = make_shared<DiskDecodeJob>();
  job->bytes = bytes;
  job->tiles = true;
  {
    MutexLocker locker(m_diskMutex);
    ensureDiskThread();
    m_diskDecodeJobs.append(job);
    m_diskCv.broadcast();
    while (!job->done && !m_diskFailure && !m_diskStop)
      m_diskCv.wait(m_diskMutex);
    if (job->failure)
      std::rethrow_exception(job->failure);
    if (m_diskFailure)
      std::rethrow_exception(m_diskFailure);
    if (!job->done)
      throw WorldStorageException("WorldStorage disk thread stopped before the tile decode finished");
  }
  return std::move(*job->tileStore);
}

WorldStorage::EntitySectorStore WorldStorage::readSavedEntitySector(ByteArray const& bytes) {
  auto job = make_shared<DiskDecodeJob>();
  job->bytes = bytes;
  job->tiles = false;
  {
    MutexLocker locker(m_diskMutex);
    ensureDiskThread();
    m_diskDecodeJobs.append(job);
    m_diskCv.broadcast();
    while (!job->done && !m_diskFailure && !m_diskStop)
      m_diskCv.wait(m_diskMutex);
    if (job->failure)
      std::rethrow_exception(job->failure);
    if (m_diskFailure)
      std::rethrow_exception(m_diskFailure);
    if (!job->done)
      throw WorldStorageException("WorldStorage disk thread stopped before the entity decode finished");
  }
  return std::move(*job->entityStore);
}

void WorldStorage::enqueueTileSectorWrite(ByteArray key, TileSectorStore store) {
  throwIfDiskFailed();
  auto pending = make_shared<PendingDiskWrite>();
  pending->key = key;
  pending->tiles = std::move(store);
  MutexLocker locker(m_diskMutex);
  ensureDiskThread();
  pending->sequence = ++m_nextDiskSequence;
  m_pendingDiskWrites[std::move(key)] = std::move(pending);
  m_diskCv.broadcast();
}

void WorldStorage::enqueueEntitySectorWrite(ByteArray key, EntitySectorStore store) {
  throwIfDiskFailed();
  auto pending = make_shared<PendingDiskWrite>();
  pending->key = key;
  pending->entities = std::move(store);
  MutexLocker locker(m_diskMutex);
  ensureDiskThread();
  pending->sequence = ++m_nextDiskSequence;
  m_pendingDiskWrites[std::move(key)] = std::move(pending);
  m_diskCv.broadcast();
}

void WorldStorage::enqueueRecordWrite(ByteArray key, ByteArray bytes) {
  throwIfDiskFailed();
  auto pending = make_shared<PendingDiskWrite>();
  pending->key = key;
  pending->compressed = std::move(bytes);
  MutexLocker locker(m_diskMutex);
  ensureDiskThread();
  pending->sequence = ++m_nextDiskSequence;
  m_pendingDiskWrites[std::move(key)] = std::move(pending);
  m_diskCv.broadcast();
}

void WorldStorage::enqueueRecordRemove(ByteArray key) {
  throwIfDiskFailed();
  auto pending = make_shared<PendingDiskWrite>();
  pending->key = key;
  pending->removed = true;
  MutexLocker locker(m_diskMutex);
  ensureDiskThread();
  pending->sequence = ++m_nextDiskSequence;
  m_pendingDiskWrites[std::move(key)] = std::move(pending);
  m_diskCv.broadcast();
}

void WorldStorage::flushDiskWrites() {
  if (!m_diskThread)
    return;
  MutexLocker locker(m_diskMutex);
  while ((!m_pendingDiskWrites.empty() || !m_diskDecodeJobs.empty() || !m_diskReadJobs.empty()) && !m_diskFailure)
    m_diskCv.wait(m_diskMutex);
  if (m_diskFailure)
    std::rethrow_exception(m_diskFailure);
}

void WorldStorage::stopDiskThread(bool flush) {
  if (!m_diskThread)
    return;
  if (flush) {
    try {
      flushDiskWrites();
    } catch (...) {
    }
  }
  {
    MutexLocker locker(m_diskMutex);
    m_diskStop = true;
    m_diskWriteHold.store(false, std::memory_order_release);
    m_diskWriteHeld.store(false, std::memory_order_release);
    m_diskCv.broadcast();
  }
  m_diskThread.finish();
  MutexLocker locker(m_diskMutex);
  failDiskJobs();
}

void WorldStorage::diskThreadMain() {
  while (true) {
    shared_ptr<DiskDecodeJob> decode;
    shared_ptr<DiskReadJob> read;
    shared_ptr<PendingDiskWrite> write;
    bool compress = false;
    {
      MutexLocker locker(m_diskMutex);
      while (true) {
        if (!m_diskDecodeJobs.empty()) {
          decode = m_diskDecodeJobs.takeLast();
          break;
        }

        for (auto const& pending : m_pendingDiskWrites) {
          if (!pending.second->compressed && !pending.second->removed) {
            write = pending.second;
            compress = true;
            break;
          }
        }
        if (write)
          break;

        if (!m_diskReadJobs.empty()) {
          read = m_diskReadJobs.takeLast();
          break;
        }

        if (!m_diskWriteHold.load(std::memory_order_acquire)) {
          for (auto const& pending : m_pendingDiskWrites) {
            write = pending.second;
            break;
          }
        }
        if (write)
          break;

        m_diskWriteHeld.store(m_diskWriteHold.load(std::memory_order_acquire) && !m_pendingDiskWrites.empty(),
            std::memory_order_release);
        if (m_diskStop)
          return;
        m_diskCv.wait(m_diskMutex);
      }
    }

    try {
      if (decode) {
        if (decode->tiles)
          decode->tileStore = readTileSector(decode->bytes, nullptr);
        else
          decode->entityStore = readEntitySector(decode->bytes, nullptr);
        MutexLocker locker(m_diskMutex);
        decode->done = true;
        m_diskCv.broadcast();
        continue;
      }

      if (compress) {
        ByteArray compressed = write->tiles ? writeTileSector(*write->tiles) : writeEntitySector(*write->entities);
        MutexLocker locker(m_diskMutex);
        auto current = m_pendingDiskWrites.ptr(write->key);
        if (current && (*current)->sequence == write->sequence)
          (*current)->compressed = std::move(compressed);
        m_diskCv.broadcast();
        continue;
      }

      if (read) {
        bool defer = false;
        Maybe<ByteArray> found;
        {
          MutexLocker locker(m_diskMutex);
          if (auto pending = m_pendingDiskWrites.ptr(read->key)) {
            if ((*pending)->removed)
              found = {};
            else if ((*pending)->compressed)
              found = *(*pending)->compressed;
            else
              defer = true;
          }
        }
        if (defer) {
          MutexLocker locker(m_diskMutex);
          m_diskReadJobs.append(read);
          continue;
        }
        if (!found)
          found = m_db.find(read->key);
        MutexLocker locker(m_diskMutex);
        // A write may have been queued while the database read ran.
        if (auto pending = m_pendingDiskWrites.ptr(read->key)) {
          if ((*pending)->removed) {
            found = {};
          } else if (!(*pending)->compressed) {
            m_diskReadJobs.append(read);
            m_diskCv.broadcast();
            continue;
          } else {
            found = *(*pending)->compressed;
          }
        }
        read->result = std::move(found);
        read->done = true;
        m_diskCv.broadcast();
        continue;
      }

      ByteArray key = write->key;
      uint64_t sequence = write->sequence;
      if (write->removed)
        m_db.remove(key);
      else
        m_db.insert(key, *write->compressed);
      MutexLocker locker(m_diskMutex);
      auto current = m_pendingDiskWrites.ptr(key);
      if (current && (*current)->sequence == sequence)
        m_pendingDiskWrites.remove(key);
      if (m_pendingDiskWrites.empty())
        m_diskWriteHeld.store(false, std::memory_order_release);
      m_diskCv.broadcast();
    } catch (...) {
      MutexLocker locker(m_diskMutex);
      if (decode) {
        decode->failure = std::current_exception();
        decode->done = true;
      } else if (read) {
        read->failure = std::current_exception();
        read->done = true;
      } else if (!m_diskFailure) {
        m_diskFailure = std::current_exception();
      }
      m_diskCv.broadcast();
    }
  }
}

}
