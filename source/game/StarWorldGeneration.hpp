#pragma once

#include "StarDungeonGenerator.hpp"
#include "StarFallingBlocksAgent.hpp"
#include "StarSpawner.hpp"
#include "StarWorldStorage.hpp"
#include "StarMicroDungeon.hpp"
#include "StarCellularLiquid.hpp"
#include "StarBiomePlacement.hpp"
#include "StarWorkerPool.hpp"
#include "StarWorldGenerationTasks.hpp"
#include "StarWorldGenerationBaseTiles.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationBufferAllocator.hpp"
#include "StarWorldGenerationImmutableArray.hpp"
#include "StarWorldGenerationNamePool.hpp"
#include "StarWorldGenerationMemoryEstimate.hpp"
#include "StarWorldGenerationPlacementQueue.hpp"
#include "StarWorldGenerationWorkerCache.hpp"
#include "StarLogicalTemplatePool.hpp"

#include <atomic>
#include <optional>
#include <vector>

namespace Star {

STAR_CLASS(WorldServer);
WorkerPool& worldSectorWorkerPool();
STAR_CLASS(WorldTemplate);
STAR_CLASS(FallingBlocksWorld);
STAR_CLASS(DungeonGeneratorWorld);
STAR_CLASS(SpawnerWorld);
STAR_CLASS(WorldGenerator);
struct MicroDungeonFactoryProduct;
STAR_CLASS(Plant);
STAR_CLASS(LiquidsDatabase);

class LiquidWorld : public CellularLiquidWorld<LiquidId> {
public:
  LiquidWorld(WorldServer* world);

  Vec2I uniqueLocation(Vec2I const& location) const override;
  CellularLiquidCell<LiquidId> cell(Vec2I const& location) const override;
  float drainLevel(Vec2I const& location) const override;
  void setFlow(Vec2I const& location, CellularLiquidFlowCell<LiquidId> const& flow) override;
  void liquidInteraction(Vec2I const& a, LiquidId aLiquid, Vec2I const& b, LiquidId bLiquid) override;
  void liquidCollision(Vec2I const& pos, LiquidId liquid, Vec2I const& blockPos) override;

private:
  WorldServer* m_worldServer;
  LiquidsDatabaseConstPtr m_liquidsDatabase;
  MaterialDatabaseConstPtr m_materialDatabase;
};

class FallingBlocksWorld : public FallingBlocksFacade {
public:
  FallingBlocksWorld(WorldServer* world);

  FallingBlockType blockType(Vec2I const& pos, bool const& withSignal = true) override;
  void moveBlock(Vec2I const& from, Vec2I const& to) override;

private:
  WorldServer* m_worldServer;
  MaterialDatabaseConstPtr m_materialDatabase;
};

class DungeonGeneratorWorld : public DungeonGeneratorWorldFacade {
public:
  DungeonGeneratorWorld(WorldServer* worldServer, bool markForActivation, WorldTemplatePtr samplingTemplate = {});

  void markRegion(RectI const& region) override;
  void markTerrain(PolyF const& region) override;
  void markSpace(PolyF const& region) override;

  void setForegroundMaterial(Vec2I const& position, MaterialId material, MaterialHue hueshift, MaterialColorVariant colorVariant) override;
  void setBackgroundMaterial(Vec2I const& position, MaterialId material, MaterialHue hueshift, MaterialColorVariant colorVariant) override;
  void setForegroundMod(Vec2I const& position, ModId mod, MaterialHue hueshift) override;
  void setBackgroundMod(Vec2I const& position, ModId mod, MaterialHue hueshift) override;
  void placeObject(
      Vec2I const& pos, String const& objectName, Star::Direction direction, Json const& parameters) override;
  void placeVehicle(Vec2F const& pos, String const& vehicleName, Json const& parameters) override;
  void placeSurfaceBiomeItems(Vec2I const& pos) override;
  void placeBiomeTree(Vec2I const& pos) override;
  void addDrop(Vec2F const& position, ItemDescriptor const& item) override;
  void spawnNpc(Vec2F const& position, Json const& parameters) override;
  void spawnStagehand(Vec2F const& position, Json const& definition) override;
  void setLiquid(Vec2I const& pos, LiquidStore const& liquid) override;
  void setPlayerStart(Vec2F const& startPosition) override;
  void connectWireGroup(List<Vec2I> const& wireGroup) override;
  void setTileProtection(DungeonId dungeonId, bool isProtected) override;
  bool checkSolid(Vec2I const& position, TileLayer layer) override;
  bool checkOpen(Vec2I const& position, TileLayer open) override;
  bool checkOceanLiquid(Vec2I const& position) override;
  DungeonId getDungeonIdAt(Vec2I const& position) override;
  void setDungeonIdAt(Vec2I const& position, DungeonId dungeonId) override;
  void clearTileEntities(RectI const& bounds, Set<Vec2I> const& positions, bool clearAnchoredObjects) override;

  WorldGeometry getWorldGeometry() const override;

private:
  // Microdungeon-only, fixed-cardinality diagnostics. This never retains
  // world data or mod payloads and is disabled unless regional details are on.
  void recordMicroDungeonFacade(char const* counter, uint64_t amount = 1) const;
  void placePlant(PlantPtr const& plant, Vec2I const& position);
  void placeBiomeItems(Vec2I const& pos, List<BiomeItemPlacement>& potentialItems);
  WorldTemplatePtr samplingTemplate() const;

  WorldServer* m_worldServer;
  bool m_markForActivation;
  WorldTemplatePtr m_samplingTemplate;
};

class SpawnerWorld : public SpawnerFacade {
public:
  SpawnerWorld(WorldServer* worldServer);

  WorldGeometry geometry() const override;
  List<RectF> clientWindows() const override;
  bool signalRegion(RectF const& region) const override;
  CollisionKind collision(Vec2I const& position) const override;
  bool isFreeSpace(RectF const& area) const override;
  bool isBackgroundEmpty(Vec2I const& position) const override;
  LiquidLevel liquidLevel(Vec2I const& position) const override;
  bool spawningProhibited(RectF const& area) const override;
  uint64_t spawnSeed() const override;
  SpawnProfile spawnProfile(Vec2F const& position) const override;
  float dayLevel() const override;
  float threatLevel() const override;
  EntityId spawnEntity(EntityPtr entity) const override;
  void despawnEntity(EntityId entityId) override;
  EntityPtr getEntity(EntityId entityId) const override;

private:
  WorldServer* m_worldServer;
};

class WorldGenerator : public WorldGeneratorFacade {
public:
  WorldGenerator(WorldServer* server);
  ~WorldGenerator();

  SectorGenerationResult generateSectorLevel(WorldStorage* worldStorage, Sector const& sector,
      SectorGenerationLevel generationLevel, bool allowAsync) override;
  void sectorLoadLevelChanged(WorldStorage* worldStorage, Sector const& sector, SectorLoadLevel loadLevel) override;
  List<Sector> readyBaseTileSectors(WorldStorage* worldStorage) override;
  List<Sector> readyMicroDungeonPlanSectors(WorldStorage* worldStorage) override;
  bool admitBaseTilesPreparation(WorldStorage* worldStorage, Sector const& sector) override;
  void terraformQueueDrained() override;
  bool terraformTemplateReady() override;
  bool admitMicroDungeonPlanPreparation(WorldStorage* worldStorage, Sector const& sector) override;
  uint64_t ownerStagesComputedOnWorkers() const override;
  uint64_t baseTilesComputedOnWorkers() const override;
  uint64_t microDungeonFactoriesComputedOnWorkers() const override;
  bool prepareLogicalBaseTiles(WorldStorage* worldStorage, LogicalGenerationSnapshot const& snapshot, ServerTileSectorArray::Array& tiles) override;
  void captureLogicalGenerationSnapshot(WorldStorage* worldStorage, LogicalGenerationSnapshot& snapshot) override;
  LogicalGenerationResult prepareLogicalGenerationStage(WorldStorage* worldStorage, LogicalGenerationSnapshot const& snapshot) override;
  void prepareLogicalCommit(LogicalGenerationSnapshot const& snapshot, LogicalGenerationResult& result) override;
  bool logicalTemplateCurrent(LogicalGenerationSnapshot const& snapshot) const override;
  bool commitLogicalGenerationStage(WorldStorage* worldStorage, LogicalGenerationResult const& result) override;
  void logicalGenerationStarting() override;
  void logicalGenerationStopping() override;
  void logicalGenerationStopped() override;
  size_t logicalComputeLeaseLimit() const override;
  void refreshLogicalComputeLeases();
  void terraformSector(WorldStorage* worldStorage, Sector const& sector) override;
  void initEntity(WorldStorage* worldStorage, EntityId entityId, EntityPtr const& entity) override;
  void destructEntity(WorldStorage* worldStorage, EntityPtr const& entity) override;
  bool entityKeepAlive(WorldStorage* worldStorage, EntityPtr const& entity) const override;
  bool entityPersistent(WorldStorage* worldStorage, EntityPtr const& entity) const override;
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution> distributions, Maybe<DungeonId> id) override;

  void replaceBiomeBlocks(ServerTile* tile, WorldTemplatePtr const& worldTemplate);

private:
  struct QueuedPlacement {
    WorldGenerationSnapshotCache<BiomeItemDistribution, List<BiomeItemDistribution>> distributions;
    Maybe<DungeonId> dungeonId;
    RpcPromiseKeeper<Vec2I> promise;
  };

  // Immutable selection descriptor. It intentionally contains no world,
  // entity, Lua or facade reference, so a later planning worker can receive a
  // value snapshot without gaining write access to the live world.
  struct MicroDungeonPlan {
    RectI bounds;
    Vec2I position;
    uint64_t seed;
    WorldGenerationName dungeonName;
    Maybe<WorldGenerationPlacementId> queuedPlacementId;
  };
  using MicroDungeonPlanAllocator = WorldGenerationBufferAllocator<MicroDungeonPlan>;
  using MicroDungeonPlans = std::vector<MicroDungeonPlan, MicroDungeonPlanAllocator>;

  // Copy-only input for the future MicroDungeonPlan producer. It deliberately
  // excludes WorldServer, a live WorldTemplate, entities, Lua state and
  // promises: a worker receives only this data and its own WorldTemplate
  // reconstructed from templateStore.
  struct QueuedMicroDungeonPlacementSnapshot {
    shared_ptr<WorldGenerationImmutableArray<BiomeItemDistribution> const> distributions;
    WorldGenerationPlacementId queuedPlacementId;
  };

  struct MicroDungeonPlanSnapshot {
    shared_ptr<WorldGenerationMemoryReservation> metadataMemory;
    WorldGenerationJsonSnapshotPtr templateStore;
    uint64_t templateRevision;
    Sector sector;
    RectI sectorTiles;
    RectI tileHalo;
    HashMap<Sector, uint64_t> sectorRevisions;
    List<pair<Sector, ServerTileSectorArray::ArrayPtr>> haloTiles;
    List<QueuedMicroDungeonPlacementSnapshot> queuedPlacements;
  };

  struct PreparedMicroDungeonPlan {
    PreparedMicroDungeonPlan(shared_ptr<WorldGenerationMemoryReservation> memory, MicroDungeonPlans&& plans,
        double elapsed, double queue, double completed, bool complete, double sizing)
      : memory(std::move(memory)), plans(std::move(plans)), elapsedSeconds(elapsed),
        queueSeconds(queue), completedAt(completed), memoryEstimateComplete(complete), memoryEstimateSeconds(sizing) {}
    PreparedMicroDungeonPlan(PreparedMicroDungeonPlan const&) = delete;
    PreparedMicroDungeonPlan& operator=(PreparedMicroDungeonPlan const&) = delete;
    PreparedMicroDungeonPlan(PreparedMicroDungeonPlan&&) = default;
    PreparedMicroDungeonPlan& operator=(PreparedMicroDungeonPlan&&) = default;
    shared_ptr<WorldGenerationMemoryReservation> memory;
    MicroDungeonPlans plans;
    double elapsedSeconds;
    double queueSeconds;
    double completedAt;
    bool memoryEstimateComplete = true;
    double memoryEstimateSeconds = 0;
  };

  struct PreparedBaseTiles {
    shared_ptr<WorldGenerationTrackedResource<ServerTileSectorArray::ArrayPtr>> tiles;
    WorldGenerationBaseTilesIdentity identity;
    double elapsedSeconds;
    double queueSeconds;
    double completedAt;
  };

  struct PendingBaseTiles {
    shared_ptr<WorldGenerationMemoryReservation> metadataMemory;
    shared_ptr<WorldGenerationTask> task;
    ServerTileSectorArray::Array const* sourceTiles;
    WorldTemplate const* sourceTemplate;
    WorldGenerationBaseTilesIdentity identity;
    double scheduledAt;
    Maybe<WorkerPoolPromise<PreparedBaseTiles>> promise;
  };

  // Owner-thread queue entry. The completed payload remains in the promise
  // until the normal commit path consumes it; this record makes the ready
  // state, identity and wait time explicit without giving workers world access.
  struct ReadyBaseTiles {
    shared_ptr<WorldGenerationTask> task;
    double readyAt;
  };

  // Like ReadyBaseTiles, this is an owner-thread index over an already
  // completed private producer. The payload remains in its promise until the
  // regular MicroDungeons apply path revalidates and consumes it.
  struct ReadyMicroDungeonPlan {
    shared_ptr<WorldGenerationTask> task;
    double readyAt;
  };

  // The owning region keeps this record until the producer has returned and
  // its template and sector revisions have been revalidated.
  struct PendingMicroDungeonPlan {
    shared_ptr<WorldGenerationMemoryReservation> metadataMemory;
    shared_ptr<WorldGenerationTask> task;
    HashMap<Sector, uint64_t> sourceSectorRevisions;
    WorldTemplate const* sourceTemplate;
    uint64_t sourceTemplateRevision;
    double scheduledAt;
    Maybe<WorkerPoolPromise<PreparedMicroDungeonPlan>> promise;
    bool dependencyPrepared = false;
    size_t definitionPrewarmNextPlan = 0;
    bool definitionsPrewarmed = false;
  };

  void prepareTiles(WorldStorage* worldStorage, Sector const& sector);
  List<QueuedMicroDungeonPlacementSnapshot> queuedPlacementSnapshot();
  void profileGenerationMemory(double now);
  struct TemplateStoreCache {
    WorldTemplatePtr source;
    uint64_t revision = 0;
    WorldGenerationJsonSnapshotPtr store;
  };
  WorldGenerationJsonSnapshotPtr templateStoreSnapshot(TemplateStoreCache& cache,
      WorldTemplatePtr const& source, uint64_t revision);

  using LogicalTemplates = LogicalTemplatePool<WorldGenerationWorkerCache<WorldTemplate, WorldTemplate>>;
  // A private template on loan to one thread. Its block cache and selector
  // caches are mutable, so do not keep the pointer past this object.
  class LogicalSamplingTemplate {
  public:
    using Use = WorldGenerationWorkerCache<WorldTemplate, WorldTemplate>::Use;
    LogicalSamplingTemplate() = default;
    LogicalSamplingTemplate(LogicalTemplates::Lease lease, Use use)
      : m_lease(std::move(lease)), m_use(std::move(use)) {}

    explicit operator bool() const {
      return m_use.has_value();
    }
    WorldTemplatePtr const& value() const {
      return m_use->value();
    }
    WorldTemplate* operator->() const {
      return value().get();
    }

  private:
    // The use measures the template when it ends, so it must end first.
    LogicalTemplates::Lease m_lease;
    std::optional<Use> m_use;
  };
  friend struct LogicalCommitTemplate;
  // Empty when the lease is.
  LogicalSamplingTemplate borrowLogicalTemplate(LogicalTemplates::Lease lease, LogicalGenerationSnapshot const& snapshot);
  shared_ptr<WorldGenerationMemoryReservation> trackMemoryEstimate(
      WorldGenerationMemoryClass kind, WorldGenerationSizeEstimate const& estimate);
  void retireBaseTileTask(shared_ptr<WorldGenerationTask> const& task, WorldGenerationTaskOutcome outcome);
  SectorGenerationResult prepareTilesAsync(WorldStorage* worldStorage, Sector const& sector, bool allowAsync);
  SectorGenerationResult prepareTilesSyncOnWorker(WorldStorage* worldStorage, Sector const& sector);
  SectorGenerationResult generateMicroDungeons(WorldStorage* worldStorage, Sector const& sector, bool allowAsync);
  // Preview off, with workers. The factory runs on a snapshot; this thread
  // waits or polls, then replays the recorded writes on the live world.
  SectorGenerationResult applyMicroDungeonFactoriesAsync(WorldStorage* worldStorage, Sector const& sector,
      List<MicroDungeonPlan> plans, bool allowAsync, ExplorationProfile* profile, bool planPreview);
  static MicroDungeonPlans planMicroDungeons(WorldTemplatePtr const& templateSource,
      MicroDungeonPlanSnapshot const& snapshot, MicroDungeonPlanAllocator const& allocator,
      WorldGenerationMemoryLedger& ledger);
  // activateSector cannot return an incomplete sector. When the async plan
  // queue is full, the plan still runs on a worker and this thread waits.
  SectorGenerationResult planAndApplyMicroDungeonsOnWorker(WorldStorage* worldStorage, Sector const& sector,
      ExplorationProfile* profile, bool planPreview);
  void applyMicroDungeonPlan(WorldStorage* worldStorage, MicroDungeonPlan const& plan,
      DungeonGeneratorWorldPtr const& facade, ExplorationProfile* profile, bool planPreview);
  void publishMicroDungeonPlan(WorldStorage* worldStorage, MicroDungeonPlan const& plan,
      bool generated, Set<Vec2I> const& footprint, ExplorationProfile* profile, bool planPreview);
  void generateCaveLiquid(WorldStorage* worldStorage, Sector const& sector);
  void prepareSector(WorldStorage* worldStorage, Sector const& sector);
  // Preview off. Copies the halo, computes CaveLiquid or Finalize on a worker,
  // and commits the ready result on the calling owner thread.
  SectorGenerationResult generateOwnerStageAsync(WorldStorage* worldStorage, Sector const& sector,
      SectorGenerationLevel stage, bool allowAsync);
  bool captureOwnerStageSnapshot(WorldStorage* worldStorage, LogicalGenerationSnapshot& snapshot);
  void prepareSectorBiomeBlocks(WorldStorage* worldStorage, Sector const& sector);

  void placeBiomeGrass(WorldStorage* worldStorage, ServerTile* tile, Vec2I const& position);
  void placeBiomeGrassFromTiles(ServerTile* tile, Vec2I const& position, ServerTile const& tileAbove, ServerTile const& tileBelow,
      WorldTemplatePtr const& worldTemplate);
  void placeSectorBiomeItems(WorldStorage* worldStorage, Sector const& sector, WorldTemplatePtr samplingTemplate = {});

  void reapplyBiome(WorldStorage* worldStorage, Sector const& sector);

  Set<Vec2I> caveLiquidSeeds(WorldStorage* worldStorage, Sector const& sector);
  Map<Vec2I, float> determineLiquidLevel(Set<Vec2I> const& spots, Set<Vec2I> const& filled);
  void levelCluster(Set<Vec2I>& cluster, Set<Vec2I> const& filled, Map<Vec2I, float>& results);

  // Special plant placement routine that does slight terrain adjustments to
  // fit plants.
  bool placePlant(WorldStorage* worldStorage, PlantPtr const& plant, Vec2I const& position);

  WorldServer* m_worldServer;
  MicroDungeonFactoryPtr m_microDungeonFactory;
  WorldGenerationPlacementQueue<QueuedPlacement> m_queuedPlacements;
  HashMap<Sector, PendingBaseTiles> m_pendingBaseTiles;
  HashMap<Sector, ReadyBaseTiles> m_readyBaseTiles;
  HashMap<Sector, PendingMicroDungeonPlan> m_pendingMicroDungeonPlans;
  // One CaveLiquid or Finalize job per sector. The snapshot is private. The
  // promise is read only by the owner thread that commits the stage.
  struct PendingOwnerStage {
    LogicalGenerationSnapshot snapshot;
    SectorGenerationLevel stage = SectorGenerationLevel::None;
    double scheduledAt = 0.0;
    bool cancelled = false;
    Maybe<WorkerPoolPromise<shared_ptr<LogicalGenerationResult>>> promise;
  };
  HashMap<Sector, PendingOwnerStage> m_pendingOwnerStages;
  struct PendingMicroDungeonFactory {
    HashMap<Sector, uint64_t> revisions;
    bool cancelled = false;
    Maybe<WorkerPoolPromise<shared_ptr<MicroDungeonFactoryProduct>>> promise;
  };
  HashMap<Sector, PendingMicroDungeonFactory> m_pendingMicroDungeonFactories;
  std::atomic<uint64_t> m_ownerStagesOnWorkers{0};
  std::atomic<uint64_t> m_baseTilesOnWorkers{0};
  std::atomic<uint64_t> m_microDungeonFactoriesOnWorkers{0};
  Mutex m_logicalStageMutex;
  HashMap<Sector, List<MicroDungeonPlan>> m_logicalMicroDungeonPlans;
  HashMap<Sector, List<QueuedMicroDungeonPlacementSnapshot>> m_logicalQueuedPlacements;
  HashMap<Sector, ReadyMicroDungeonPlan> m_readyMicroDungeonPlans;
  unique_ptr<WorldGenerationTasks> m_generationTasks;
  double m_lastPoolProfileTime = 0;
  double m_lastGenerationMemoryProfileTime = 0;
  TemplateStoreCache m_baseTileTemplateCache;
  TemplateStoreCache m_microDungeonTemplateCache;
  LogicalTemplates m_logicalTemplates;
};

// Held by LogicalGenerationResult until the commit releases the live lock.
// The pointer in that result must designate one of these, not another type.
struct LogicalCommitTemplate {
  WorldGenerator::LogicalSamplingTemplate lent;
};

}
