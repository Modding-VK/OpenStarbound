#pragma once

#include <array>
#include <atomic>
#include <exception>
#include <thread>

#include "StarBTreeDatabase.hpp"
#include "StarVersioningDatabase.hpp"
#include "StarEntity.hpp"
#include "StarOrderedSet.hpp"
#include "StarWorldTiles.hpp"
#include "StarRpcPromise.hpp"
#include "StarBiomePlacement.hpp"
#include "StarExplorationProfile.hpp"
#include "StarWorldRegionCoordinator.hpp"
#include "StarWorkerPool.hpp"
#include "StarSectorWireBorder.hpp"
#include "StarThread.hpp"
#include "StarLogicalSectorRuntime.hpp"
#include "StarSectorQueuePriority.hpp"

namespace Star {

STAR_EXCEPTION(WorldStorageException, StarException);

STAR_CLASS(EntityMap);
STAR_STRUCT(WorldGeneratorFacade);
STAR_CLASS(WorldTemplate);
struct WorldGenerationJsonSnapshot;
struct LogicalCommitTemplate;
STAR_CLASS(WorldStorage);
class WorldSectorThreads;

typedef HashMap<ByteArray, Maybe<ByteArray>> WorldChunks;

enum class SectorLoadLevel : uint8_t {
  None = 0,
  Tiles = 1,
  Entities = 2,

  Loaded = 2
};

enum class SectorGenerationLevel : uint8_t {
  None = 0,
  BaseTiles = 1,
  MicroDungeons = 2,
  CaveLiquid = 3,
  Finalize = 4,

  Complete = 4,

  Terraform = 5
};

struct SectorGenerationResult {
  bool complete;
  Maybe<double> workerElapsedSeconds;
};

struct WorldGenerationQueueSnapshot {
  size_t queuedSectors = 0;
  size_t prefetchedSectors = 0;
  size_t overdueSectors = 0;
  double oldestQueuedSeconds = 0;
  size_t peakQueuedSectors = 0;
  size_t lateCompletedSectors = 0;
  double maximumQueuedSeconds = 0;
};

struct WorldSectorThreadMetrics {
  bool enabled = false;
  bool disabledAfterFailure = false;
  size_t current = 0;
  size_t peak = 0;
  size_t processCurrent = 0;
  size_t processPeak = 0;
  size_t loadedSectors = 0;
  size_t tilesOnly = 0;
  size_t withEntities = 0;
  uint64_t created = 0;
  uint64_t destroyed = 0;
  uint64_t failedCreations = 0;
  uint64_t runtimeFailures = 0;
  uint64_t rejectedDispatches = 0;
  uint64_t startTotalMicroseconds = 0;
  uint64_t stopTotalMicroseconds = 0;
  uint64_t startMaximumMicroseconds = 0;
  uint64_t stopMaximumMicroseconds = 0;
  uint64_t startP95Microseconds = 0;
  uint64_t startP99Microseconds = 0;
  uint64_t stopP95Microseconds = 0;
  uint64_t stopP99Microseconds = 0;
  bool mailboxEnabled = false;
  uint64_t submitted = 0;
  uint64_t completed = 0;
  uint64_t accepted = 0;
  uint64_t stale = 0;
  uint64_t cancelled = 0;
  uint64_t skippedBusy = 0;
  uint64_t queueWaitP95Microseconds = 0;
  uint64_t queueWaitP99Microseconds = 0;
  uint64_t computeP95Microseconds = 0;
  uint64_t computeP99Microseconds = 0;
  uint64_t ownerSampleP95Microseconds = 0;
  uint64_t ownerSampleP99Microseconds = 0;
  uint64_t ownerSampleMaximumMicroseconds = 0;
  uint64_t ownerSampleTotalMicroseconds = 0;
  uint64_t ownerSampleCount = 0;
};

// Private generation input. Sector threads fill the next stage from these
// copies and do not hold the world lock while the stage runs.
struct LogicalGenerationSnapshot {
  ServerTileSectorArray::Sector sector;
  SectorGenerationLevel stage = SectorGenerationLevel::None;
  HashMap<ServerTileSectorArray::Sector, shared_ptr<ServerTileSectorArray::Array>> sectors;
  HashMap<ServerTileSectorArray::Sector, uint64_t> revisions;
  // The live world template when the snapshot was taken, under the live lock.
  // Terraforming changes it in place, so sample a copy made from the store.
  WorldTemplatePtr templateSource;
  uint64_t templateRevision = 0;
  shared_ptr<WorldGenerationJsonSnapshot const> templateStore;
  // The commit samples the template too, not only the preparation.
  bool commitSamplesTemplate = false;
  // Copied with the tiles so a worker can finish the stage without the live array.
  Vec2U worldSize;
  ServerTile defaultTile;
  bool floatingDungeonWorld = false;
};

struct LogicalGenerationResult {
  bool ready = false;
  ServerTileSectorArray::Sector sector;
  SectorGenerationLevel stage = SectorGenerationLevel::None;
  ServerTileSectorArray::ArrayPtr tiles;
  List<pair<Vec2I, ServerTile>> extraTiles;
  // Destroy it after the live lock is released: the next commit waits for it.
  shared_ptr<LogicalCommitTemplate> commitTemplate;
};

struct WorldGeneratorFacade {
  typedef ServerTileSectorArray::Sector Sector;

  WorldGeneratorFacade() {}
  virtual ~WorldGeneratorFacade() {}

  // Should bring a given sector from generationLevel - 1 to generationLevel.
  // Brings a sector to the requested generation level. When allowAsync is
  // true, implementations may start isolated work and return false until its
  // result has been committed on the world thread.
  virtual SectorGenerationResult generateSectorLevel(WorldStorage* storage, Sector const& sector,
      SectorGenerationLevel generationLevel, bool allowAsync) = 0;

  virtual void sectorLoadLevelChanged(WorldStorage* storage, Sector const& sector, SectorLoadLevel loadLevel) = 0;

  // Completed BaseTiles jobs may be drained independently of higher-level
  // neighbor dependencies. Must not schedule jobs or load/activate sectors.
  virtual List<Sector> readyBaseTileSectors(WorldStorage*) { return {}; }

  // Completed MicroDungeons planning jobs are still immutable worker output.
  // The returned sectors must be applied only by the world owner through the
  // ordinary generation entry point; this query neither consumes a promise
  // nor mutates tiles, entities or placement promises.
  virtual List<Sector> readyMicroDungeonPlanSectors(WorldStorage*) { return {}; }

  // Admit a private BaseTiles task without polling, draining or applying an
  // existing result. The world owner has already loaded Tiles and remains
  // responsible for later validation and publication.
  virtual bool admitBaseTilesPreparation(WorldStorage*, Sector const&) { return false; }

  // Called when every sector queued for terraforming has reached Terraform.
  // The template change waits for this, so generation does not reapply the
  // previous biome.
  virtual void terraformQueueDrained() {}
  // False while a biome change is queued and the template has not changed.
  virtual bool terraformTemplateReady() { return true; }

  // Admit only the private MicroDungeons planning producer. The caller must
  // have established all BaseTiles prerequisites; applying a completed plan
  // remains exclusively in the normal generation path.
  virtual bool admitMicroDungeonPlanPreparation(WorldStorage*, Sector const&) { return false; }

  // CaveLiquid and Finalize stages whose calculation ran on a sector worker
  // while the logical window preview was off. The world thread only commits.
  virtual uint64_t ownerStagesComputedOnWorkers() const { return 0; }
  virtual uint64_t baseTilesComputedOnWorkers() const { return 0; }
  virtual uint64_t microDungeonFactoriesComputedOnWorkers() const { return 0; }

  // Fills a private tile array. Does not read or write WorldStorage tiles.
  // Returns false when the array was not filled and must be discarded.
  virtual bool prepareLogicalBaseTiles(WorldStorage*, LogicalGenerationSnapshot const&, ServerTileSectorArray::Array&) { return false; }

  // Called under the short snapshot lock, after the sector copies are taken.
  virtual void captureLogicalGenerationSnapshot(WorldStorage*, LogicalGenerationSnapshot&) {}
  // Runs MicroDungeons, CaveLiquid or Finalize on the snapshot. No world lock.
  virtual LogicalGenerationResult prepareLogicalGenerationStage(WorldStorage*, LogicalGenerationSnapshot const&) {
    return {};
  }
  // Gets what the commit of a ready stage needs. May wait for another commit to
  // finish, so the caller must not hold the live lock.
  virtual void prepareLogicalCommit(LogicalGenerationSnapshot const&, LogicalGenerationResult&) {}
  // Whether the live world template is still the one of the snapshot. The caller
  // holds the live lock. A result from an older template must not be published.
  virtual bool logicalTemplateCurrent(LogicalGenerationSnapshot const&) const { return true; }
  // Publishes a prepared stage. The caller holds the short commit lock. Returns
  // false, with nothing published, when the stage must be computed again.
  virtual bool commitLogicalGenerationStage(WorldStorage*, LogicalGenerationResult const&) { return true; }

  // Before the sector threads start, before they are joined and after they are
  // joined. Stopping must release every sector thread that waits on the facade.
  virtual void logicalGenerationStarting() {}
  virtual void logicalGenerationStopping() {}
  virtual void logicalGenerationStopped() {}

  // Live compute-lease limit. Facades without a template pool report 0.
  // A later performanceMode change updates the limit on the next read.
  virtual size_t logicalComputeLeaseLimit() const {
    return 0;
  }

  // Perform terraforming operations (biome reapplication) on the given sector
  virtual void terraformSector(WorldStorage* storage, Sector const& sector) = 0;

  // Called after an entity is loaded, but before the entity is added to the
  // EntityMap.
  virtual void initEntity(WorldStorage* storage, EntityId newEntityId, EntityPtr const& entity) = 0;

  // Called after the entity is removed from the entity map but before it is
  // stored.
  virtual void destructEntity(WorldStorage* storage, EntityPtr const& entity) = 0;

  // Should return true if this entity should maintain the sector, false
  // otherwise.
  virtual bool entityKeepAlive(WorldStorage* storage, EntityPtr const& entity) const = 0;

  // Should return true if this entity should be stored along with the world,
  // false otherwise.
  virtual bool entityPersistent(WorldStorage* storage, EntityPtr const& entity) const = 0;

  // Queues up a microdungeon. Fulfills the rpc promise with the position the
  // microdungeon was placed at
  virtual RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution> placements, Maybe<DungeonId> id) = 0;
};

// Handles paging entity and tile data in / out of disk backed storage for
// WorldServer and triggers initial generation.  Ties tile sectors to entity
// sectors, and allows for multiple stage generation of those sectors.  Sector
// generation is done in stages, so that lower generation stages are done in a
// one sector border around the higher generation stages.
//
// WorldStorage is designed so that once constructed, any exceptions triggered
// during loading, unloading, or generation that would result in an
// indeterminate world state cause the underlying database to be rolled back
// and then immediately closed.  The underlying database committed only when
// destructed without error, or a manual call to sync().
class WorldStorage {
public:
  typedef ServerTileSectorArray::Sector Sector;
  typedef ServerTileSectorArray::Array TileArray;
  typedef ServerTileSectorArray::ArrayPtr TileArrayPtr;

  static WorldChunks getWorldChunksUpdate(WorldChunks const& oldChunks, WorldChunks const& newChunks);
  // Both throw if the update could not be saved.
  static void applyWorldChunksUpdateToFile(String const& file, WorldChunks const& update);
  static void applyWorldChunksUpdate(IODevicePtr const& device, WorldChunks const& update);
  // An update only has the entries that changed, so later ones do not make up for
  // one that was lost. Applies everything in unsaved together with this update. If
  // that fails, logs it, keeps all of it in unsaved and returns false.
  static bool applyWorldChunksUpdateOrKeep(WorldChunks& unsaved, WorldChunks update, function<void(WorldChunks const&)> const& apply);
  static WorldChunks getWorldChunksFromFile(String const& file);
  static WorldChunks getWorldChunks(IODevicePtr const& device);
  // The content of a world file with these chunks.
  static ByteArray worldChunksToBytes(WorldChunks const& chunks);

  // Create a new world of the given size.
  WorldStorage(Vec2U const& worldSize, IODevicePtr const& device, WorldGeneratorFacadePtr const& generatorFacade);
  // Read an existing world.
  WorldStorage(IODevicePtr const& device, WorldGeneratorFacadePtr const& generatorFacade);
  // Read an in-memory world.
  WorldStorage(WorldChunks const& chunks, WorldGeneratorFacadePtr const& generatorFacade);
  ~WorldStorage();

  VersionedJson worldMetadata();
  void setWorldMetadata(VersionedJson const& metadata);

  ServerTileSectorArrayPtr const& tileArray() const;
  EntityMapPtr const& entityMap() const;

  Maybe<Sector> sectorForPosition(Vec2I const& position) const;
  List<Sector> sectorsForRegion(RectI const& region) const;
  Maybe<RectI> regionForSector(Sector sector) const;

  SectorLoadLevel sectorLoadLevel(Sector sector) const;
  // Returns the sector generation level if it is currently loaded, nothing
  // otherwise.
  Maybe<SectorGenerationLevel> sectorGenerationLevel(Sector sector) const;
  // Returns true if the sector is both loaded and fully generated.
  bool sectorActive(Sector) const;

  // Experimental preview: one OS thread per loaded 2x2 logical region,
  // optionally processing copied metadata. Physical 32x32 sectors remain the
  // storage and network unit. No live world state is accessed by workers.
  size_t sectorThreadCount() const;
  bool sectorThreadPreviewEnabled() const;
  WorldSectorThreadMetrics sectorThreadMetrics() const;
  // Optional immutable metadata round trip. Results are checked by the world
  // owner; workers never read WorldStorage or apply gameplay changes.
  void sampleSectorThreadMailbox();

  // logicalWindowPreview: the world thread publishes logical regions only.
  // Sector threads own generation. Gate off leaves m_generationQueue in charge.
  void setLogicalWindowPreview(bool enabled);
  bool logicalWindowPreviewEnabled() const;
  void publishLogicalWindow(List<Vec2U> const& regions, uint64_t epoch);
  // 0 when SectorThreadTerrain is off and no region runtime exists.
  unsigned lastLogicalRegionPassDeadlineMilliseconds() const;
  size_t logicalComputeLeaseLimit() const;
  uint64_t ownerStagesComputedOnWorkers() const;
  uint64_t baseTilesComputedOnWorkers() const;
  uint64_t microDungeonFactoriesComputedOnWorkers() const;
  void noteLogicalWindowInterest(List<Sector> const& sectors);
  // Replaces the sectors a client or an activation asked for on this update.
  // Until the first call, published sectors keep the previous lifetime.
  void noteSectorRequests(List<Sector> const& sectors);
  void noteSectorRequest(Sector const& sector);
  bool sectorRequested(Sector const& sector) const;
  // Load level of a sector that is not in metadata. Unlike sectorLoadLevel,
  // a missing sector reads as None.
  SectorLoadLevel sectorLoadLevelOrNone(Sector const& sector) const;
  // Player samples used by the region queue. The world thread writes them
  // before it publishes the window. Region threads only read the copy.
  void setLogicalPlayerFocus(List<SectorPlayerFocus> focus);
  List<SectorPlayerFocus> logicalPlayerFocus() const;
  float logicalWorldWidthTiles() const;
  List<Vec2U> takeLogicalWindowExtras();
  void lockLogicalWindowLive();
  void unlockLogicalWindowLive();
  bool logicalWindowLiveHeldByThisThread() const;
  void resumeLogicalWindowThreads(float dt);
  void setLogicalWindowDelta(float dt);
  List<Vec2U> logicalPhysicalSectors(Vec2U const& region);
  List<Vec2U> logicalAdjacentSectors(Sector const& sector);
  bool advanceLogicalPhysicalSector(Sector const& sector);
  // SectorThreadTerrain: tile bytes decoded without the live lock, before install.
  uint64_t logicalTileLoadsPreparedOutsideLiveLock() const;
  // Harness only. Holds the region thread after that decode so a test can take
  // the live lock. Packaged callers leave this unset.
  void setLogicalTilePrepareHold(bool hold);
  bool logicalTilePrepareHeld() const;
  // Harness only. Holds the disk thread after compression and before the
  // database insert, so a following read can observe the pending record.
  void setDiskWriteHold(bool hold);
  bool diskWriteHeld() const;
  LogicalSectorFact captureLogicalSectorFact(Sector const& sector);
  void renewLogicalPhysicalSector(Sector const& sector);
  void serviceLogicalPhysicalSector(Sector const& sector, float dt);
  bool logicalPhysicalSectorLoaded(Sector const& sector) const;
  Maybe<Vec2U> logicalRegionForPhysicalSector(Vec2U const& sector) const;
  bool logicalSectorRegionPublished(Sector const& sector) const;
  // Marks the logical window failed while the live lock is still held, so a
  // later save cannot commit a sector left half-updated by the exception.
  void noteLogicalRegionThreadFailure();
  bool logicalRegionThreadFailed() const;

  // Bounded, owner-thread-only metadata observation. No load, signal, or DB
  // access. Start a new observation frame only after retiring previous turns.
  Maybe<List<WorldRegionSnapshot>> captureRegionalSnapshots(uint64_t step);
  Maybe<WorldRegionSnapshot> captureRegionalSnapshot(Vec2U region, uint64_t step) const;
  void clearRegionalObservations();

  // Fully load the given sector and reset its TTL without triggering any
  // generation.
  void loadSector(Sector sector);
  // Harness/vivo: install default tiles + Tiles metadata without loadSector's
  // DB/config path or unloadAll dirty/Entities side effects (Desktop FAIL
  // JsonException @64a77b7b; 0xC0000409 @af659805). Enough for captureRegionalSnapshots.
  void loadHarnessSector(Sector sector);
  // Fully load, reset the TTL, and if necessary, fully generate the given
  // sector. With the preview off, this queues the sector and returns before
  // it is complete, including when the worker pool is empty. The generation
  // thread finishes it.
  void activateSector(Sector sector);
  // Preview off: the tick does not run generateQueue. The generation thread
  // does, including when the worker pool is empty, and callers that touch
  // the same storage take the same lock.
  void lockPreviewOffGeneration();
  void unlockPreviewOffGeneration();
  bool previewOffGenerationThreadRunning() const;
  void setPreviewOffGenerationBudget(Maybe<size_t> sectorGenerationLevelLimit, double timeLimit);
  void setPreviewOffGenerationOrdering(function<bool(Sector, Sector)> sectorOrdering);
  void stopPreviewOffGenerationThread();
  bool previewOffGenerationPending() const;
  // Queue the given sector for activation, if it is not already active.  If
  // the sector is loaded at all, also resets the TTL.
  void queueSectorActivation(Sector sector);
  // Prepare only base tiles outside the active area; entities stay unloaded.
  void queueSectorPrefetch(Sector sector);

  // Queues the sector for terraforming and returns. The generation thread, or
  // the region thread when the preview is on, loads it, generates it to
  // Complete, and flags Terraform. The caller does not generate.
  void triggerTerraformSector(Sector sector);
  void processTerraformQueue();
  bool terraformSectorFlagged(Sector const& sector) const;
  // True while a queued sector still has to be generated, or a flagged sector
  // still has to have the new biome reapplied.
  bool terraformWorkPending() const;
  // Wakes a thread that is waiting for preview-off generation or for a region
  // thread to advance a sector. Windows rounds a 1 ms sleep up to about 15 ms.
  void noteWorldGenerationProgress();
  void waitForWorldGenerationProgress();

  // Queues up a microdungeon. Fulfills the rpc promise with the position the
  // microdungeon was placed at
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution> placements, Maybe<DungeonId> id);

  // Return the remaining time to live for a sector, if loaded.  A sector's
  // time to live is reset when loaded or generated, and when the time to live
  // reaches zero, the sector is automatically unloaded.
  Maybe<float> sectorTimeToLive(Sector sector) const;
  // Set the given sector's time to live, if it is loaded at all.  Returns
  // false if the sector was not loaded so no action was taken.
  bool setSectorTimeToLive(Sector sector, float newTimeToLive);

  // W-st (etapa 3): apply a border WireInterest ticket. Does not create a
  // sector entry and never raises loadLevel / calls loadSectorToLevel.
  // ttl = max(current, min(desired, randomizedSectorTTL())). No-op when the
  // sector is absent from m_sectorMetadata. Default callers: none (flag off).
  void noteWireInterest(WireInterest const& interest);

  // Returns the position for a given unique entity if it exists in this world,
  // loaded or not.
  Maybe<Vec2F> findUniqueEntity(String const& uniqueId);
  // False while the unique index read, or a queued index write, is still open.
  // Does not wait for the disk thread.
  bool tryFindUniqueEntity(String const& uniqueId, Maybe<Vec2F>& position);

  // If the given unique entity is not loaded, starts its sector load and
  // returns the entity id only when that sector is already installed.
  // A later call advances the same load. This call does not wait.
  EntityId loadUniqueEntity(String const& uniqueId);
  // True while the unique index or the sector install is still unfinished.
  bool uniqueEntityLoadPending(String const& uniqueId);
  // Script-only. Waits until the unique load is finished, then returns the
  // live id or NullEntityId. The tick and other lookups do not use this.
  EntityId loadUniqueEntityAndWait(String const& uniqueId);
  // Applies finished unique-index reads and queued index writes.
  // wait is only for save and shutdown.
  void pumpUniqueIndex(bool wait);

  // Does any queued generation work, potentially limiting the total number of
  // increases of SectorGenerationLevel by the sectorGenerationLevelLimit, if
  // given.  If sectorOrdering is given, then it will be used to prioritize the
  // queued sectors.
  void generateQueue(Maybe<size_t> sectorGenerationLevelLimit, double timeLimit,
      function<bool(Sector, Sector)> sectorOrdering = {});
  // Enable opt-in timing of the individual terrain generation stages.
  void setGenerationProfilingEnabled(bool enabled);
  Json generationProfilingData() const;
  WorldGenerationQueueSnapshot generationQueueSnapshot(double overdueSeconds);
  // Owner-thread-only snapshot for the performance policy.  Unlike
  // generationQueueSnapshot, this does not reset performance-window counters.
  size_t generationQueueSize() const;
  // Extra 1 S2: push generation/prefetch queue weights into SectorHeatMapExtra (no-op if OFF).
  void sampleSectorHeatMapQueues() const;
  void setPerformanceSamplingEnabled(bool enabled);
  void setExplorationProfile(ExplorationProfilePtr profile);
  ExplorationProfile* explorationProfile() const { return m_explorationProfile.get(); }
  // Ticks down the TTL on sectors and generation queue entries, stores old
  // sectors, expires old generation queue entries, and unloads any zombie
  // entities.
  void tick(float dt, String const* worldId = nullptr);

  // Unload all sectors that can be unloaded (if force is specified, ALWAYS
  // unloads all sectors)
  void unloadAll(bool force = false);
  // Join logical sector threads before Lua or entity teardown. stop() waits
  // for an in-flight loadSectorToLevel, including Npc::init.
  void stopLogicalWindowThreads();
  void joinLogicalSectorRuntime(LogicalSectorRuntime& runtime);

  // Sync all active sectors without unloading them, and commits the underlying
  // database.
  void sync();

  // Syncs all active sectors to disk and stores the full content of the world
  // into memory.
  WorldChunks readChunks();

  // if this is set, all terrain generation is assumed to be handled by dungeon placement
  // and steps such as microdungeons, biome objects and grass mods will be skipped
  bool floatingDungeonWorld() const;
  void setFloatingDungeonWorld(bool floatingDungeonWorld);

private:
  struct GenerationProfileTiming {
    uint64_t samples = 0;
    double totalSeconds = 0.0;
    double maximumSeconds = 0.0;
  };

  static constexpr size_t GenerationProfileStageCount = 5;

  enum class StoreType : uint8_t {
    Metadata = 0,
    TileSector = 1,
    EntitySector = 2,
    UniqueIndex = 3,
    SectorUniques = 4
  };

  typedef pair<Sector, Vec2F> SectorAndPosition;

  struct WorldMetadataStore {
    Vec2U worldSize;
    VersionedJson userMetadata;
  };

  typedef List<VersionedJson> EntitySectorStore;
  // Map of uuid to entity's position and sector they were stored in.
  typedef HashMap<String, SectorAndPosition> UniqueIndexStore;
  // Set of unique ids that are stored in a given sector
  typedef HashSet<String> SectorUniqueStore;

  struct TileSectorStore {
    TileSectorStore();

    // Also store generation level along with tiles, simply because tiles are
    // the first things to be loaded and the last to be stored.
    SectorGenerationLevel generationLevel;

    VersionNumber tileSerializationVersion;
    TileArrayPtr tiles;
  };

  struct SectorMetadata {
    SectorMetadata();

    SectorLoadLevel loadLevel;
    SectorGenerationLevel generationLevel;
    float timeToLive;
  };

  static ByteArray metadataKey();
  static WorldMetadataStore readWorldMetadata(ByteArray const& data);
  static ByteArray writeWorldMetadata(WorldMetadataStore const& metadata);

  static ByteArray entitySectorKey(Sector const& sector);
  static EntitySectorStore readEntitySector(ByteArray const& data, ExplorationProfile* profile = nullptr);
  static ByteArray writeEntitySector(EntitySectorStore const& store);

  static ByteArray tileSectorKey(Sector const& sector);
  // Pure compressed-byte decoding. It deliberately performs no Root, asset,
  // database or live-world access so a later snapshot task can own it.
  static TileSectorStore deserializeTileSector(ByteArray const& data, ExplorationProfile* profile = nullptr);
  static void normalizeTileSector(TileSectorStore& store, ExplorationProfile* profile = nullptr);
  static TileSectorStore readTileSector(ByteArray const& data, ExplorationProfile* profile = nullptr);
  static ByteArray writeTileSector(TileSectorStore const& store);

  static ByteArray uniqueIndexKey(String const& uniqueId);
  static UniqueIndexStore readUniqueIndexStore(ByteArray const& data);
  static ByteArray writeUniqueIndexStore(UniqueIndexStore const& store);

  static ByteArray sectorUniqueKey(Sector const& sector);
  static SectorUniqueStore readSectorUniqueStore(ByteArray const& data);
  static ByteArray writeSectorUniqueStore(SectorUniqueStore const& store);

  static void openDatabase(BTreeDatabase& db, IODevicePtr device);

  WorldStorage();

  // Leaves the database closed, so readChunks refuses to return what is left.
  void closeAfterFailure();
  static void closeAfterFailure(BTreeDatabase& db);
  void throwIfLogicalRegionThreadFailed();
  bool advanceLogicalPhysicalSectorBody(Sector const& sector);
  // Caller holds the live lock. A complete sector that nobody requested
  // drops to tiles, unless an entity asks for the sector to stay.
  void releaseAdvanceOnlySector(Sector const& sector);
  // Exclusive decoded tiles. TileSectorStore owns a unique_ptr array; this
  // aggregate is Rule of Zero and is only moved into the live install.
  struct LogicalPreparedTileLoad {
    bool ready = true;
    bool found = false;
    size_t byteCount = 0;
    TileSectorStore store;
  };
  // Reads and decodes saved tiles. Caller must not hold the live lock.
  LogicalPreparedTileLoad prepareLogicalTileLoadOutsideLiveLock(Sector const& sector);
  // Installs a prepared tile sector. Caller holds the live lock.
  void installPreparedLogicalTiles(Sector const& sector, LogicalPreparedTileLoad prepared);

  bool belongsInSector(Sector const& sector, Vec2F const& position) const;

  // Generate a random TTL value in the configured range
  float randomizedSectorTTL() const;

  // Generate the given sector to the given generation level.  If
  // sectorGenerationLevelLimit is given, stops work as soon as the given
  // number of generation level changes has occurred.  Returns whether the
  // given sector was fully generated, and the total number of generation
  // levels increased.  If any sector's generation level is brought up at all,
  // it will also reset the TTL for that sector.
  pair<bool, size_t> generateSectorToLevel(Sector const& sector, SectorGenerationLevel targetGenerationLevel,
      size_t sectorGenerationLevelLimit, bool allowAsync, double generationDeadline);

  // Starts the disk read and decode for the sector and returns. Installation
  // happens on a later call, once the disk thread has finished. The caller
  // does not wait for that installation.
  void loadSectorToLevel(Sector const& sector, SectorLoadLevel targetLoadLevel);
  bool applySavedTileDecode(Sector const& sector);
  void cancelSavedTileDecode(Sector const& sector, char const* reason);

  // Store and unload the given sector to the given level, given the state of
  // the surrounding sectors.  If force is true, will always unload to the
  // given level.
  bool unloadSectorToLevel(Sector const& sector, SectorLoadLevel targetLoadLevel, bool force = false);

  // Sync this sector to disk without unloading it.
  void syncSector(Sector const& sector);
  bool tileSectorDirty(Sector const& sector) const;
  void markTileSectorSynced(Sector const& sector);

  // Returns the sectors within WorldSectorSize of the given sector.  This is
  // *not exactly the same* as the surrounding 9 sectors in a square pattern,
  // because first this does not return invalid sectors, and second, If a world
  // is not evenly divided by the sector size, this may return extra sectors on
  // one side because they are within range.
  List<Sector> adjacentSectors(Sector const& sector) const;

  void recordGenerationProfile(size_t stage, double elapsedSeconds);
  void recordGenerationRequest(Sector const& sector, char const* event);

  // Replace the sector uniques for this sector with the given set
  void updateSectorUniques(Sector const& sector, UniqueIndexStore const& sectorUniques);
  // Merge the stored sector uniques for this sector with the given set
  void mergeSectorUniques(Sector const& sector, UniqueIndexStore const& sectorUniques);

  Maybe<SectorAndPosition> getUniqueIndexEntry(String const& uniqueId);
  // False while that unique-index bucket is still being read.
  bool tryGetUniqueIndexEntry(String const& uniqueId, Maybe<SectorAndPosition>& entry);
  bool pollUniqueRecord(ByteArray const& key, Maybe<ByteArray>& bytes);
  void rememberUniqueRecord(ByteArray const& key, Maybe<ByteArray> bytes);
  struct PendingUniqueMutation;
  bool uniqueMutationReady(PendingUniqueMutation const& mutation);
  void applyUniqueMutation(PendingUniqueMutation const& mutation);
  bool applySectorUniqueUpdate(Sector const& sector, UniqueIndexStore const& sectorUniques, bool merge);
  bool applyUniqueIndexSet(String const& uniqueId, SectorAndPosition const& sectorAndPosition);
  bool applyUniqueIndexRemove(String const& uniqueId, Sector const& sector);
  void setUniqueIndexEntry(String const& uniqueId, SectorAndPosition const& sectorAndPosition);
  // Remove the index entry for this unique id, if the index entry found points
  // to the given sector
  void removeUniqueIndexEntry(String const& uniqueId, Sector const& sector);

  Vec2F m_sectorTimeToLive;
  float m_generationQueueTimeToLive;

  ServerTileSectorArrayPtr m_tileArray;
  EntityMapPtr m_entityMap;
  WorldGeneratorFacadePtr m_generatorFacade;
  unique_ptr<WorldRegionObservation> m_regionObservation;

  bool m_floatingDungeonWorld;

  bool m_generationProfilingEnabled = false;
  ExplorationProfilePtr m_explorationProfile;
  std::array<GenerationProfileTiming, GenerationProfileStageCount> m_generationProfile{};

  StableHashMap<Sector, SectorMetadata> m_sectorMetadata;
  struct SavedTileSectorSnapshot {
    Sector sector;
    uint64_t storageEpoch;
    uint64_t ticket;
    ByteArray bytes;
  };
  struct PendingSavedTileDecode {
    shared_ptr<SavedTileSectorSnapshot> snapshot;
    WorkerPoolPromise<shared_ptr<TileSectorStore>> promise;
  };
  // Workers retain only an immutable snapshot; the owner holds the promise.
  StableHashMap<Sector, PendingSavedTileDecode> m_pendingSavedTileDecodes;
  struct DiskDecodeJob;
  struct DiskReadJob;
  struct PendingSectorDiskLoad {
    shared_ptr<DiskReadJob> tileRead;
    shared_ptr<DiskDecodeJob> tileDecode;
    shared_ptr<DiskReadJob> entityRead;
    shared_ptr<DiskDecodeJob> entityDecode;
  };
  StableHashMap<Sector, PendingSectorDiskLoad> m_pendingSectorDiskLoads;
  HashSet<Sector> m_terraformQueue;
  uint64_t m_savedTileDecodeEpoch = 0;
  uint64_t m_nextSavedTileDecodeTicket = 0;
  unique_ptr<WorldSectorThreads> m_sectorThreads;
  unique_ptr<LogicalSectorHost> m_logicalHost;
  unique_ptr<LogicalSectorRuntime> m_logicalSectorRuntime;
  mutable Mutex m_logicalPlayerFocusMutex;
  List<SectorPlayerFocus> m_logicalPlayerFocus;
  // How many lockLogicalWindowLive holds the calling thread has. One thread can
  // hold the locks of two worlds, so each storage counts its own.
  unsigned logicalWindowLiveHolds() const;

  void ensurePreviewOffGenerationThread();
  void previewOffGenerationLoop();

  mutable RecursiveMutex m_previewOffGenerationMutex;
  Mutex m_worldGenerationProgressMutex;
  ConditionVariable m_worldGenerationProgressCv;
  uint64_t m_worldGenerationProgress = 0;
  ThreadFunction<void> m_previewOffGenerationThread;
  std::atomic<bool> m_previewOffGenerationStop{false};
  std::atomic<bool> m_previewOffGenerationRunning{false};
  std::atomic<std::thread::id> m_previewOffGenerationThreadId{};
  Mutex m_fullLoadMutex;
  ConditionVariable m_fullLoadCv;
  size_t m_fullLoadInFlight = 0;
  Maybe<size_t> m_previewOffGenerationLevelLimit;
  double m_previewOffGenerationTimeLimit = 0.008;
  function<bool(Sector, Sector)> m_previewOffGenerationOrdering;

  mutable RecursiveMutex m_logicalWindowLiveMutex;
  // Written only by the thread that holds the mutex.
  std::atomic<std::thread::id> m_logicalWindowLiveOwner{};
  unsigned m_logicalWindowLiveDepth = 0;
  // Changed under the live lock. Callers read it first, to decide whether to
  // take that lock.
  std::atomic<bool> m_logicalWindowPreview{false};
  std::atomic<uint64_t> m_logicalTileLoadsPreparedOutsideLiveLock{0};
  std::atomic<bool> m_logicalTilePrepareHold{false};
  std::atomic<unsigned> m_logicalTilePrepareHeld{0};
  // Survives stopLogicalWindowThreads. ~WorldServer joins the region threads
  // before unloadAll, so the runtime pointer is already gone by then.
  std::atomic<bool> m_logicalRegionThreadFailed{false};
  bool m_logicalNeighborRecursion = true;
  float m_logicalWindowDelta = 0.0f;
  uint64_t m_logicalWindowEpoch = 0;
  List<Vec2U> m_logicalWindowExtras;
  bool m_sectorRequestsTracked = false;
  HashSet<Sector> m_requestedSectors;
  HashSet<Sector> m_advanceOnlySectors;
  // Tile data exposes mutation revisions through TileSectorArray. Entity state
  // remains fully synchronized because scripts can mutate entities without
  // passing through WorldStorage.
  StableHashMap<Sector, uint64_t> m_syncedTileRevisions;
  OrderedHashMap<Sector, float> m_generationQueue;
  OrderedHashMap<Sector, float> m_prefetchQueue;
  struct GenerationRequest {
    uint64_t sequence;
    double queuedAt;
    // Profiling-only milestones. They are owner-thread state and make a
    // request's wait attributable to the first unavailable generation stage.
    bool tilesObserved = false;
    uint8_t generationLevelObserved = 0;
  };
  // Runtime identity survives HUD/profiling toggles and interest renewals.
  // Sequence is unique within this storage lifetime, not a BaseTiles task ID.
  uint64_t m_generationRequestEpoch = 0;
  uint64_t m_generationRequestSequence = 0;
  uint64_t m_generationFairnessPasses = 0;
  struct PersistentGenerationPriority {
    Sector sector;
    uint64_t sequence;
  };
  Maybe<PersistentGenerationPriority> m_generationPersistentPriority;
  // One-pass continuation after a visible Complete attempt advanced part of
  // its dependency chain. It is distinct from fairness persistence so a
  // newly productive sector cannot repeatedly monopolize the queue.
  Maybe<PersistentGenerationPriority> m_generationVisibleChainContinuation;
  HashMap<Sector, GenerationRequest> m_generationRequests;
  size_t m_lastOldestQueueDiagnosticBucket = 0;
  Maybe<Sector> m_oldestQueueDiagnosticSector;
  uint64_t m_oldestQueueDiagnosticSequence = 0;
  size_t m_oldestQueueAttempts = 0;
  size_t m_oldestQueueFullAttempts = 0;
  size_t m_oldestQueueAdvances = 0;
  bool m_traceOldestQueueAttempt = false;
  bool m_oldestQueueBlockRecorded = false;
  char const* m_oldestQueueBlockReason = "notSelected";
  Maybe<Sector> m_oldestQueueBlockingNeighbor;
  bool m_traceVisibleQueueAttempt = false;
  bool m_visibleQueueBlockRecorded = false;
  char const* m_visibleQueueBlockReason = "none";
  Maybe<Sector> m_visibleQueueBlockingNeighbor;
  bool m_performanceSamplingEnabled = false;
  size_t m_performancePeakQueuedSectors = 0;
  size_t m_performanceLateCompletedSectors = 0;
  double m_performanceMaximumQueuedSeconds = 0;
  // Saved-sector bytes, including a write that has been compressed and is not
  // yet in the database. The caller may wait for that compression.
  Maybe<ByteArray> findSectorRecord(ByteArray const& key);
  struct DiskReadJob;
  // Starts the read if needed. Returns false while the disk thread still owns
  // it. Does not wait.
  bool tryFindSectorRecord(ByteArray const& key, Maybe<ByteArray>& bytes, shared_ptr<DiskReadJob>& job);
  // Decode on the disk thread. Installation stays on the caller.
  TileSectorStore readSavedTileSector(ByteArray const& bytes);
  EntitySectorStore readSavedEntitySector(ByteArray const& bytes);
  shared_ptr<DiskReadJob> beginSectorRead(ByteArray const& key);
  bool sectorReadDone(shared_ptr<DiskReadJob> const& job);
  // Region-thread tile preparation waits here. The caller does not hold the
  // live lock, and the world thread does not use this wait.
  void waitForDiskRead(shared_ptr<DiskReadJob> const& job);
  void waitForDiskDecode(shared_ptr<DiskDecodeJob> const& job);
  shared_ptr<DiskDecodeJob> beginTileDecode(ByteArray const& bytes);
  shared_ptr<DiskDecodeJob> beginEntityDecode(ByteArray const& bytes);
  bool sectorDecodeDone(shared_ptr<DiskDecodeJob> const& job);
  // Starts the entity-sector read and decode on the disk thread.
  // Returns false while either is still running. Does not wait unless
  // unloadAll is finishing the save.
  bool pollSavedEntitySector(Sector const& sector, Maybe<EntitySectorStore>& store);
  void waitForSavedEntitySector(Sector const& sector, Maybe<EntitySectorStore>& store);
  void waitForDiskProgress();
  // Advances a load that is waiting on the disk thread. Returns false while
  // the read or decode is still running, so the caller can return.
  bool advancePendingSectorLoad(Sector const& sector, SectorLoadLevel targetLoadLevel);
  void enqueueTileSectorWrite(ByteArray key, TileSectorStore store);
  void enqueueEntitySectorWrite(ByteArray key, EntitySectorStore store);
  // Unique-index bytes are already compressed. The disk thread writes them.
  void enqueueRecordWrite(ByteArray key, ByteArray bytes);
  void enqueueRecordRemove(ByteArray key);
  bool acquireFullLoadSlot();
  void releaseFullLoadSlot();
  void flushDiskWrites();
  void stopDiskThread(bool flush);
  void diskThreadMain();
  void throwIfDiskFailed();

  struct PendingDiskWrite;
  struct DiskDecodeJob;
  struct DiskReadJob;
  void ensureDiskThread();
  void failDiskJobs();
  Mutex m_diskMutex;
  ConditionVariable m_diskCv;
  ThreadFunction<void> m_diskThread;
  bool m_diskStop = false;
  std::exception_ptr m_diskFailure;
  uint64_t m_nextDiskSequence = 0;
  HashMap<ByteArray, shared_ptr<PendingDiskWrite>> m_pendingDiskWrites;
  List<shared_ptr<DiskDecodeJob>> m_diskDecodeJobs;
  List<shared_ptr<DiskReadJob>> m_diskReadJobs;
  std::atomic<bool> m_diskWriteHold{false};
  std::atomic<bool> m_diskWriteHeld{false};

  struct PendingUniqueMutation {
    enum class Kind { UpdateSector, MergeSector, SetEntry, RemoveEntry };
    Kind kind = Kind::SetEntry;
    Sector sector;
    UniqueIndexStore sectorUniques;
    String uniqueId;
    SectorAndPosition entry;
  };
  mutable RecursiveMutex m_uniqueIndexMutex;
  HashMap<ByteArray, Maybe<ByteArray>> m_uniqueRecordCache;
  HashMap<ByteArray, shared_ptr<DiskReadJob>> m_uniqueRecordReads;
  List<PendingUniqueMutation> m_pendingUniqueMutations;
  bool m_applyingUniqueMutation = false;

  struct DiskDecodeJob;
  struct PendingLogicalTilePrepare {
    shared_ptr<DiskReadJob> read;
    shared_ptr<DiskDecodeJob> decode;
  };
  Mutex m_logicalTilePrepareMutex;
  StableHashMap<Sector, PendingLogicalTilePrepare> m_pendingLogicalTilePrepares;
  struct PendingSavedEntitySector {
    shared_ptr<DiskReadJob> read;
    shared_ptr<DiskDecodeJob> decode;
  };
  StableHashMap<Sector, PendingSavedEntitySector> m_pendingSavedEntitySectors;
  // Set only while unloadAll finishes the save. Tick and ordinary unload leave it false.
  bool m_finishSavedEntityStore = false;

  BTreeDatabase m_db;
};

}
