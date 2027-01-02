#include "StarWorldGeneration.hpp"
#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarWorldGenerationLookupResolver.hpp"
#include "StarWorldGenerationBaseTileLiquid.hpp"
#include "StarWorldGenerationBaseTileInput.hpp"
#include "StarWorldGenerationMemoryEnvelope.hpp"
#include "StarWorldGenerationWorkerCache.hpp"
#include "StarWorldGenerationPayloadBuffer.hpp"
#include "StarWorldGenerationTemporaryMemory.hpp"
#include "StarBiomeItemSelection.hpp"
#include "StarWorldServer.hpp"
#include "StarExplorationProfile.hpp"
#include "StarMaterialItem.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarNpcDatabase.hpp"
#include "StarMonsterDatabase.hpp"
#include "StarNpc.hpp"
#include "StarBiome.hpp"
#include "StarSky.hpp"
#include "StarWorldTemplate.hpp"
#include "StarBiomePlacement.hpp"
#include "StarWireEntity.hpp"
#include "StarItemDrop.hpp"
#include "StarLogging.hpp"
#include "StarRoot.hpp"
#include "StarItemDatabase.hpp"
#include "StarProjectileDatabase.hpp"
#include "StarProjectile.hpp"
#include "StarObjectDatabase.hpp"
#include "StarObject.hpp"
#include "StarContainerObject.hpp"
#include "StarMonster.hpp"
#include "StarEntityMap.hpp"
#include "StarPlant.hpp"
#include "StarLiquidsDatabase.hpp"
#include "StarStagehand.hpp"
#include "StarVehicleDatabase.hpp"
#include "StarTime.hpp"
#include "StarTrace.hpp"
#include "StarXXHash.hpp"
#include "StarWorldGenerationCaveLiquidPlan.hpp"
#include "StarMicroDungeonSnapshot.hpp"

#include <thread>
#include <type_traits>

namespace Star {

static int const PlantAdjustmentLimit = 2;

namespace {

struct DistributionBackingSizer {
  template <typename Values>
  WorldGenerationBackingEstimate operator()(Values const& values) const {
    WorldGenerationBackingEstimate result;
    for (auto const& distribution : values) result.add(distribution.generationBackingEstimate());
    return result;
  }
};

struct CandidateBackingSizer {
  template <typename Candidate>
  WorldGenerationBackingEstimate operator()(Candidate const& value) const noexcept {
    return estimateBiomeItemGenerationBacking(value.first.item);
  }
};

bool crossesLiquidSector(WorldGeometry const& geometry, Vec2I a, Vec2I b) {
  a = geometry.xwrap(a);
  b = geometry.xwrap(b);
  if (a[1] < 0 || b[1] < 0 || static_cast<unsigned>(a[1]) >= geometry.height()
      || static_cast<unsigned>(b[1]) >= geometry.height())
    return false;
  return a[0] / WorldSectorSize != b[0] / WorldSectorSize
      || a[1] / WorldSectorSize != b[1] / WorldSectorSize;
}

bool isPreservedTileCollisionOverride(CollisionKind collision) {
  return collision == CollisionKind::None
      || collision == CollisionKind::Platform
      || collision == CollisionKind::Block;
}

CollisionKind biomeForegroundCollision(MaterialDatabaseConstPtr const& materialDatabase, MaterialId oldForeground, MaterialId newForeground, CollisionKind currentCollision) {
  CollisionKind oldCollision = materialDatabase->materialCollisionKind(oldForeground);
  CollisionKind newCollision = materialDatabase->materialCollisionKind(newForeground);

  if (currentCollision != oldCollision && isPreservedTileCollisionOverride(currentCollision))
    return currentCollision;

  return newCollision;
}

void prepareBaseTileArray(WorldTemplatePtr const& planet, MaterialDatabaseConstPtr const& materialDatabase,
    RectI const& sectorRegion, ServerTileSectorArray::Array& tiles) {
  STAR_TRACE_ZONE("Base tiles worker prepare");
  WorldGenerationLookupResolver resolver{*planet, *materialDatabase};
  for (int x = sectorRegion.xMin(); x < sectorRegion.xMax(); ++x) {
    for (int y = sectorRegion.yMin(); y < sectorRegion.yMax(); ++y) {
      ServerTile& tile = tiles(x - sectorRegion.xMin(), y - sectorRegion.yMin());
      auto blockInfo = planet->blockInfo(x, y);

      WorldGenerationBaseTileInput input{blockInfo.blockBiomeIndex, blockInfo.environmentBiomeIndex,
          blockInfo.biomeTransition, {blockInfo.foreground, blockInfo.foregroundMod},
          {blockInfo.background, blockInfo.backgroundMod}, blockInfo.oceanLiquid,
          blockInfo.oceanLiquidLevel, blockInfo.encloseLiquids, y};
      applyWorldGenerationBaseTile(tile, input, resolver);
    }
  }
}

auto cachedWorldTemplate(WorldGenerationWorkerCache<WorldTemplate, WorldTemplate>& cache,
    WorldTemplatePtr const& sourceTemplate, uint64_t sourceRevision, WorldGenerationJsonSnapshotPtr const& templateStore,
    WorldGenerationMemoryLedger& ledger, std::shared_ptr<WorldGenerationMemoryReservation> preparedMemory = {}) {
  auto measure = +[](WorldTemplate const& value) { return value.generationCacheStorageBytes(); };
  auto produce = [&] { return make_shared<WorldTemplate>(templateStore->value); };
  auto use = preparedMemory
      ? cache.getReserved(sourceTemplate, sourceRevision, ledger, sizeof(WorldTemplate), std::move(preparedMemory), measure, produce)
      : cache.get(sourceTemplate, sourceRevision, ledger, sizeof(WorldTemplate), measure, produce);
  if (!use) throw StarException("Could not track worker template storage");
  return use;
}

auto workerWorldTemplate(WorldTemplatePtr const& sourceTemplate,
    uint64_t sourceRevision, WorldGenerationJsonSnapshotPtr const& templateStore,
    WorldGenerationMemoryLedger& ledger, std::shared_ptr<WorldGenerationMemoryReservation> preparedMemory = {}) {
  static thread_local WorldGenerationWorkerCache<WorldTemplate, WorldTemplate> cache;
  return cachedWorldTemplate(cache, sourceTemplate, sourceRevision, templateStore, ledger, std::move(preparedMemory));
}

unsigned sectorGenerationWorkerCountFromConfig() {
  auto threadingConfig = Root::singleton().configuration()->get("worldThreading", JsonObject());
  unsigned sectorWorkers = threadingConfig.getUInt("sectorWorkers", 0);
  auto performanceMode = threadingConfig.getString("performanceMode", "legacy");
  unsigned hardwareWorkers = max(1u, std::thread::hardware_concurrency());
  unsigned reservedWorkers = threadingConfig.getUInt("reservedSystemWorkers", 1);
  unsigned maximumWorkers = threadingConfig.getUInt("maxSectorWorkers", 0);
  // Reservation ceiling leaves cores for the tick and the client. The previous
  // process-local cap of 32 is not applied. Explicit sectorWorkers remains
  // useful for A/B tests.
  return logicalSectorGenerationWorkerCount(
      sectorWorkers, performanceMode.utf8(), hardwareWorkers, reservedWorkers, maximumWorkers);
}

WorkerPool& sectorGenerationWorkerPool() {
  static WorkerPool pool("WorldSectorGeneration");
  static Mutex poolMutex;
  static unsigned appliedWorkers = ~0u;
  unsigned const desired = sectorGenerationWorkerCountFromConfig();
  MutexLocker locker(poolMutex);
  if (desired != appliedWorkers) {
    auto const state = pool.diagnosticState();
    // Growing adds workers without joining the ones already running. Shrinking
    // still joins, so it waits until the pool is idle.
    if (appliedWorkers == ~0u || desired > appliedWorkers
        || (state.active == 0 && state.queued == 0)) {
      pool.start(desired);
      appliedWorkers = desired;
    }
  }
  return pool;
}

JsonObject revisionReasonJson(ServerTileSectorArray::RevisionCounts const& counts, ExplorationProfile* profile, bool stale) {
  static char const* const reasonNames[] = {
    "other", "collisionQuery", "collisionCache", "worldGeneration", "liquid", "entity", "storage"
  };
  static char const* const staleCounterNames[] = {
    "generation.baseTiles.staleRevision.other", "generation.baseTiles.staleRevision.collisionQuery",
    "generation.baseTiles.staleRevision.collisionCache", "generation.baseTiles.staleRevision.worldGeneration",
    "generation.baseTiles.staleRevision.liquid", "generation.baseTiles.staleRevision.entity",
    "generation.baseTiles.staleRevision.storage"
  };
  static char const* const evictedCounterNames[] = {
    "generation.baseTiles.evictedRevision.other", "generation.baseTiles.evictedRevision.collisionQuery",
    "generation.baseTiles.evictedRevision.collisionCache", "generation.baseTiles.evictedRevision.worldGeneration",
    "generation.baseTiles.evictedRevision.liquid", "generation.baseTiles.evictedRevision.entity",
    "generation.baseTiles.evictedRevision.storage"
  };
  static_assert(sizeof(reasonNames) / sizeof(*reasonNames) == static_cast<size_t>(TileRevisionCause::Count),
      "Tile revision reason labels");
  static_assert(sizeof(staleCounterNames) / sizeof(*staleCounterNames) == static_cast<size_t>(TileRevisionCause::Count),
      "Stale revision counter labels");
  static_assert(sizeof(evictedCounterNames) / sizeof(*evictedCounterNames) == static_cast<size_t>(TileRevisionCause::Count),
      "Evicted revision counter labels");
  JsonObject reasons;
  for (size_t i = 0; i < counts.size(); ++i) {
    if (counts[i]) {
      reasons.set(reasonNames[i], counts[i]);
      profile->count(stale ? staleCounterNames[i] : evictedCounterNames[i], counts[i]);
    }
  }
  return reasons;
}

}

WorkerPool& worldSectorWorkerPool() {
  return sectorGenerationWorkerPool();
}

LiquidWorld::LiquidWorld(WorldServer* world) {
  m_worldServer = world;
  auto& root = Root::singleton();
  m_liquidsDatabase = root.liquidsDatabase();
  m_materialDatabase = root.materialDatabase();
}

Vec2I LiquidWorld::uniqueLocation(Vec2I const& location) const {
  return m_worldServer->geometry().xwrap(location);
}

float LiquidWorld::drainLevel(Vec2I const& location) const {
  if (location[1] > m_worldServer->worldTemplate()->undergroundLevel()) {
    auto const& tile = m_worldServer->getServerTile(location);
    if (!m_materialDatabase->blocksLiquidFlow(tile.background)) {
      auto const& belowTile = m_worldServer->getServerTile(location + Vec2I(0, -1));
      if (m_materialDatabase->blocksLiquidFlow(belowTile.background) || m_materialDatabase->blocksLiquidFlow(belowTile.foreground) || belowTile.liquid.source)
        return m_liquidsDatabase->backgroundDrain();
    }
  }
  return 0.0f;
}

CellularLiquidCell<LiquidId> LiquidWorld::cell(Vec2I const& location) const {
  auto const& tile = m_worldServer->getServerTile(location);
  if (m_materialDatabase->blocksLiquidFlow(tile.foreground)) {
    return CellularLiquidCollisionCell();
  } else {
    if (tile.liquid.source)
      return CellularLiquidSourceCell<LiquidId>{tile.liquid.liquid, tile.liquid.pressure};
    else if (tile.liquid.liquid != EmptyLiquidId)
      return CellularLiquidFlowCell<LiquidId>{tile.liquid.liquid, tile.liquid.level, tile.liquid.pressure};
    else
      return CellularLiquidFlowCell<LiquidId>{{}, 0.0f, 0.0f};
  }
}

void LiquidWorld::setFlow(Vec2I const& location, CellularLiquidFlowCell<LiquidId> const& flow) {
  if (flow.liquid) {
    m_worldServer->setLiquid(location, *flow.liquid, flow.level, flow.pressure);

    auto const& tile = m_worldServer->getServerTile(location);
    if (auto materialInteraction = m_materialDatabase->liquidMaterialInteraction(*flow.liquid, tile.background)) {
      if (!materialInteraction->topOnly && tile.liquid.level >= materialInteraction->consumeLiquid) {
        if (auto modifyTile = m_worldServer->modifyServerTile(location)) {
          modifyTile->liquid.take(materialInteraction->consumeLiquid);
          modifyTile->background = materialInteraction->transformTo;
          m_worldServer->activateLiquidLocation(location);
        }
      }
    }
    if (auto modInteraction = m_materialDatabase->liquidModInteraction(*flow.liquid, tile.backgroundMod)) {
      if (!modInteraction->topOnly && tile.liquid.level >= modInteraction->consumeLiquid) {
        if (auto modifyTile = m_worldServer->modifyServerTile(location)) {
          modifyTile->liquid.take(modInteraction->consumeLiquid);
          modifyTile->backgroundMod = modInteraction->transformTo;
          m_worldServer->activateLiquidLocation(location);
        }
      }
    }
  } else {
    m_worldServer->setLiquid(location, EmptyLiquidId, 0.0f, 0.0f);
  }
}

void LiquidWorld::liquidInteraction(Vec2I const& a, LiquidId aLiquid, Vec2I const& b, LiquidId bLiquid) {
  auto profile = m_worldServer->explorationProfile();
  bool crosses = profile && crossesLiquidSector(m_worldServer->geometry(), a, b);
  auto handleInteraction = [this, profile, crosses](Vec2I const& target, Maybe<LiquidInteractionResult> interaction) {
    if (interaction) {
      if (interaction->isLeft()) {
        bool changed = m_worldServer->modifyTile(target, PlaceMaterial{TileLayer::Foreground, interaction->left(), 0}, false);
        if (crosses && changed)
          profile->count("liquid.crossSectorInteractionEffects");
      } else {
        auto liquidLevel = m_worldServer->liquidLevel(target);
        m_worldServer->setLiquid(target, interaction->right(), liquidLevel.level, liquidLevel.level);
        if (crosses)
          profile->count("liquid.crossSectorInteractionEffects");
      }
    }
  };

  handleInteraction(a, m_liquidsDatabase->interact(aLiquid, bLiquid));
  handleInteraction(b, m_liquidsDatabase->interact(bLiquid, aLiquid));
}

void LiquidWorld::liquidCollision(Vec2I const& liquidPos, LiquidId liquidId, Vec2I const& blockPos) {
  auto profile = m_worldServer->explorationProfile();
  bool crosses = profile && crossesLiquidSector(m_worldServer->geometry(), liquidPos, blockPos);
  auto const& blockTile = m_worldServer->getServerTile(blockPos);

  if (auto materialInteraction = m_materialDatabase->liquidMaterialInteraction(liquidId, blockTile.foreground)) {
    if ((!materialInteraction->topOnly || liquidPos[1] > blockPos[1]) && m_worldServer->liquidLevel(liquidPos).level >= materialInteraction->consumeLiquid) {
      auto modifyLiquidTile = m_worldServer->modifyServerTile(liquidPos);
      auto modifyBlockTile = m_worldServer->modifyServerTile(blockPos);
      if (modifyLiquidTile && modifyBlockTile) {
        if (crosses)
          profile->count("liquid.crossSectorCollisionEffects");
        modifyLiquidTile->liquid.take(materialInteraction->consumeLiquid);
        modifyBlockTile->foreground = materialInteraction->transformTo;
        if (!m_materialDatabase->isMultiColor(materialInteraction->transformTo))
          modifyBlockTile->foregroundColorVariant = DefaultMaterialColorVariant;
        m_worldServer->activateLiquidLocation(liquidPos);
      }
    }
  }
  if (auto modInteraction = m_materialDatabase->liquidModInteraction(liquidId, blockTile.foregroundMod)) {
    if ((!modInteraction->topOnly || liquidPos[1] > blockPos[1]) && m_worldServer->liquidLevel(liquidPos).level >= modInteraction->consumeLiquid) {
      auto modifyLiquidTile = m_worldServer->modifyServerTile(liquidPos);
      auto modifyBlockTile = m_worldServer->modifyServerTile(blockPos);
      if (modifyLiquidTile && modifyBlockTile) {
        if (crosses)
          profile->count("liquid.crossSectorCollisionEffects");
        modifyLiquidTile->liquid.take(modInteraction->consumeLiquid);
        modifyBlockTile->foregroundMod = modInteraction->transformTo;
        m_worldServer->activateLiquidLocation(liquidPos);
      }
    }
  }
}

FallingBlocksWorld::FallingBlocksWorld(WorldServer* w)
  : m_worldServer(w), m_materialDatabase(Root::singleton().materialDatabase()) {}

FallingBlockType FallingBlocksWorld::blockType(Vec2I const& pos, bool const& withSignal) {
  auto const& tile =  m_worldServer->getServerTile(pos, withSignal);
  if (tile.rootSource) {
    return FallingBlockType::Immovable;
  } else if (tile.foreground == EmptyMaterialId) {
    if (m_worldServer->tileIsOccupied(pos, TileLayer::Foreground))
      return FallingBlockType::Immovable;
    else
      return FallingBlockType::Open;
  } else if (m_materialDatabase->isCascadingFallingMaterial(tile.foreground)) {
    return FallingBlockType::Cascading;
  } else if (m_materialDatabase->isFallingMaterial(tile.foreground)) {
    return FallingBlockType::Falling;
  } else {
    return FallingBlockType::Immovable;
  }
}

void FallingBlocksWorld::moveBlock(Vec2I const& from, Vec2I const& to) {
  auto fromTile = m_worldServer->modifyServerTile(from, true);
  auto toTile = m_worldServer->modifyServerTile(to, true);
  if (!fromTile || !toTile)
    return;

  if (m_worldServer->isTileProtected(to)) {
    for (auto drop : m_worldServer->destroyBlock(TileLayer::Foreground, from, true, true))
      m_worldServer->addEntity(ItemDrop::createRandomizedDrop(drop, Vec2F(to)));
  } else {
    toTile->foreground = fromTile->foreground;
    toTile->foregroundMod = NoModId;
    toTile->foregroundHueShift = fromTile->foregroundHueShift;
    toTile->foregroundColorVariant = fromTile->foregroundColorVariant;
    toTile->updateCollision(m_materialDatabase->materialCollisionKind(toTile->foreground));

    fromTile->foreground = EmptyMaterialId;
    fromTile->foregroundMod = NoModId;
    fromTile->updateCollision(CollisionKind::None);

    m_worldServer->requestGlobalBreakCheck();
  }
}

DungeonGeneratorWorld::DungeonGeneratorWorld(WorldServer* worldServer, bool markForActivation, WorldTemplatePtr samplingTemplate)
  : m_worldServer(worldServer), m_markForActivation(markForActivation), m_samplingTemplate(std::move(samplingTemplate)) {}

WorldTemplatePtr DungeonGeneratorWorld::samplingTemplate() const {
  return m_samplingTemplate ? m_samplingTemplate : m_worldServer->worldTemplate();
}

WorldGeometry DungeonGeneratorWorld::getWorldGeometry() const {
  return m_worldServer->geometry();
}

void DungeonGeneratorWorld::recordMicroDungeonFacade(char const* counter, uint64_t amount) const {
  if (m_markForActivation)
    return;
  if (auto profile = m_worldServer->explorationProfile(); profile && profile->regionalDetailsEnabled())
    profile->count(counter, amount);
}

void DungeonGeneratorWorld::markRegion(RectI const& region) {
  recordMicroDungeonFacade("generation.microDungeonFacade.markRegion");
  if (!m_markForActivation)
    return;

  Logger::debug("Marking {} as dungeon region", region);

  m_worldServer->signalRegion(region);
  m_worldServer->activateLiquidRegion(region);
}

void DungeonGeneratorWorld::markTerrain(PolyF const& region) {
  recordMicroDungeonFacade("generation.microDungeonFacade.markTerrain");
  if (!m_markForActivation)
    return;

  Logger::debug("Marking poly as dungeon terrain region: {}", region);
  m_worldServer->worldTemplate()->addCustomTerrainRegion(region);
}

void DungeonGeneratorWorld::markSpace(PolyF const& region) {
  recordMicroDungeonFacade("generation.microDungeonFacade.markSpace");
  if (!m_markForActivation)
    return;

  Logger::debug("Marking poly as dungeon space region: {}", region);
  m_worldServer->worldTemplate()->addCustomSpaceRegion(region);
}

void DungeonGeneratorWorld::setForegroundMaterial(Vec2I const& position, MaterialId material, MaterialHue hueshift, MaterialColorVariant colorVariant) {
  recordMicroDungeonFacade("generation.microDungeonFacade.foregroundMaterialWrite");
  if (ServerTile* tile = m_worldServer->modifyServerTile(position)) {
    m_worldServer->modifyLiquid(position, EmptyLiquidId, 0);
    tile->foreground = material;
    tile->foregroundHueShift = hueshift;
    tile->foregroundColorVariant = colorVariant;
    tile->foregroundMod = NoModId;
    tile->foregroundModHueShift = MaterialHue();
    tile->collision = Root::singleton().materialDatabase()->materialCollisionKind(tile->foreground);
    tile->collisionCacheDirty = true;
  }
}

void DungeonGeneratorWorld::setBackgroundMaterial(Vec2I const& position, MaterialId material, MaterialHue hueshift, MaterialColorVariant colorVariant) {
  recordMicroDungeonFacade("generation.microDungeonFacade.backgroundMaterialWrite");
  if (ServerTile* tile = m_worldServer->modifyServerTile(position)) {
    m_worldServer->modifyLiquid(position, EmptyLiquidId, 0);
    tile->background = material;
    tile->backgroundHueShift = hueshift;
    tile->backgroundColorVariant = colorVariant;
    tile->backgroundMod = NoModId;
    tile->backgroundModHueShift = MaterialHue();
  }
}

void DungeonGeneratorWorld::placeObject(Vec2I const& pos, String const& objectName, Star::Direction direction, Json const& parameters) {
  recordMicroDungeonFacade("generation.microDungeonFacade.objectPlacement");
  ExplorationProfile::Scope phase(m_worldServer->explorationProfile(), "dungeon.object.signalRegion");
  m_worldServer->signalRegion(RectI::withSize(pos, {1, 1}));

  phase.next("dungeon.object.createForPlacement");
  auto objectDatabase = Root::singleton().objectDatabase();
  if (auto object = objectDatabase->createForPlacement(m_worldServer, objectName, pos, direction, parameters)) {
    phase.next("dungeon.object.addEntity");
    m_worldServer->addEntity(object);
  } else {
    phase.stop();
    Logger::warn("Failed to place dungeon object: {} direction: {} position: {}", objectName, (int)direction, pos);
  }
}

void DungeonGeneratorWorld::placeVehicle(Vec2F const& pos, String const& vehicleName, Json const& parameters) {
  recordMicroDungeonFacade("generation.microDungeonFacade.vehiclePlacement");
  m_worldServer->signalRegion(RectI::withSize(Vec2I(pos), {1, 1}));

  auto vehicleDatabase = Root::singleton().vehicleDatabase();
  auto vehicle = vehicleDatabase->create(vehicleName, parameters.opt().value(JsonObject{}).set("persistent", true));
  vehicle->setPosition(pos);
  m_worldServer->addEntity(vehicle);
}

void DungeonGeneratorWorld::placeSurfaceBiomeItems(Vec2I const& pos) {
  recordMicroDungeonFacade("generation.microDungeonFacade.surfaceBiomeItems");
  List<BiomeItemPlacement> surfaceItems = samplingTemplate()->potentialBiomeItemsAt(pos[0], pos[1]).surfaceBiomeItems;
  placeBiomeItems(pos, surfaceItems);
}

void DungeonGeneratorWorld::placeBiomeTree(Vec2I const& pos) {
  recordMicroDungeonFacade("generation.microDungeonFacade.biomeTree");
  if (auto biome = samplingTemplate()->blockBiome(pos[0], pos[1])) {
    m_worldServer->signalRegion(RectI::withSize(pos, {1, 1}));
    auto seed = samplingTemplate()->seedFor(pos[0], pos[1]);
    if (auto treeVariant = biome->surfacePlaceables.firstTreeType())
      placePlant(Root::singleton().plantDatabase()->createPlant(*treeVariant, seed), pos);
  }
}

// yay, copy paste coding, kyren WILL kill me
void DungeonGeneratorWorld::placePlant(PlantPtr const& plant, Vec2I const& position) {
  recordMicroDungeonFacade("generation.microDungeonFacade.plantPlacement");
  if (!plant)
    return;

  auto spaces = plant->spaces();
  auto roots = plant->roots();
  auto const& primaryRoot = plant->primaryRoot();

  auto background = m_worldServer->getServerTile(position).background;
  bool adjustBackground = background == EmptyMaterialId || background == NullMaterialId;

  auto withinAdjustment = [=](Vec2I const& pos) {
    return PlantAdjustmentLimit - std::abs(pos[0]) > 0 && PlantAdjustmentLimit - std::abs(pos[1]) > 0;
  };

  // Bail out if we don't have at least one free space, and root in the primary
  // root position, or if we're in a dungeon region.
  auto primaryTile = m_worldServer->getServerTile(position);
  auto rootTile = m_worldServer->getServerTile(position + primaryRoot);
  if (isConnectableMaterial(primaryTile.foreground) || !isConnectableMaterial(rootTile.foreground))
    return;

  // First bail out if we can't fit anything we're not adjusting
  for (auto space : spaces) {
    Vec2I pspace = space + position;

    if (withinAdjustment(space) && !m_worldServer->atTile<Plant>(pspace).empty())
      return;

    // Bail out if we hit a different plant's root tile, or if we're not in the
    // adjustment space and we hit a non-empty tile.
    auto tile = m_worldServer->getServerTile(pspace);
    if (tile.rootSource || (!withinAdjustment(space) && !(tile.foreground == EmptyMaterialId || tile.foreground == NullMaterialId)))
      return;
  }

  // Check all the roots outside of the adjustment limit
  for (auto root : roots) {
    root += position;
    if (!withinAdjustment(root) && !isConnectableMaterial(m_worldServer->getServerTile(root).foreground))
      return;
  }

  // Clear all the necessary blocks within the adjustment limit
  for (auto space : spaces) {
    if (!withinAdjustment(space))
      continue;

    space += position;
    if (auto tile = m_worldServer->modifyServerTile(space)) {
      if (isConnectableMaterial(tile->foreground))
        *tile = primaryTile;
      if (adjustBackground)
        tile->background = EmptyMaterialId;
      tile->collision = CollisionKind::None;
      tile->collision = Root::singleton().materialDatabase()->materialCollisionKind(tile->foreground);
      tile->collisionCacheDirty = true;
    } else {
      return;
    }
  }

  // Make all the root blocks a real material based on the primary root.
  for (auto root : roots) {
    root += position;
    if (auto tile = m_worldServer->modifyServerTile(root)) {
      if (!isRealMaterial(tile->foreground)) {
        *tile = rootTile;
        tile->collision = Root::singleton().materialDatabase()->materialCollisionKind(tile->foreground);
        tile->collisionCacheDirty = true;
      }
    } else {
      return;
    }
  }

  plant->setTilePosition(position);
  m_worldServer->addEntity(plant);
  return;
}

void DungeonGeneratorWorld::placeBiomeItems(Vec2I const& pos, List<BiomeItemPlacement>& potentialItems) {
  m_worldServer->signalRegion(RectI::withSize(pos, {1, 1}));
  sort(potentialItems);
  for (auto const& placement : potentialItems) {
    auto seed = samplingTemplate()->seedFor(placement.position[0], placement.position[1]);
    if (placement.item.is<GrassVariant>()) {
      auto& grass = placement.item.get<GrassVariant>();
      placePlant(Root::singleton().plantDatabase()->createPlant(grass, seed), placement.position);
    } else if (placement.item.is<BushVariant>()) {
      auto& bush = placement.item.get<BushVariant>();
      placePlant(Root::singleton().plantDatabase()->createPlant(bush, seed), placement.position);
    } else if (placement.item.is<TreePair>()) {
      auto& treePair = placement.item.get<TreePair>();
      TreeVariant treeVariant;
      if (seed % 2 == 0)
        treeVariant = treePair.first;
      else
        treeVariant = treePair.second;

      placePlant(Root::singleton().plantDatabase()->createPlant(treeVariant, seed), placement.position);
    } else if (placement.item.is<ObjectPool>()) {
      auto& objectPool = placement.item.get<ObjectPool>();
      auto direction = seed % 2 ? Direction::Left : Direction::Right;
      auto objectPair = objectPool.select(seed);
      if (auto object = Root::singleton().objectDatabase()->createForPlacement(
              m_worldServer, objectPair.first, placement.position, direction, objectPair.second))
        m_worldServer->addEntity(object);
    } else if (placement.item.is<TreasureBoxSet>()) {
      auto& treasureBoxSet = placement.item.get<TreasureBoxSet>();
      auto direction = seed % 2 ? Direction::Left : Direction::Right;
      if (auto treasureContainer = Root::singleton().treasureDatabase()->createTreasureChest(m_worldServer, treasureBoxSet, placement.position, direction, seed))
        m_worldServer->addEntity(treasureContainer);
    }
  }
}

void DungeonGeneratorWorld::addDrop(Vec2F const& position, ItemDescriptor const& item) {
  recordMicroDungeonFacade("generation.microDungeonFacade.dropSpawn");
  m_worldServer->addEntity(ItemDrop::createRandomizedDrop(item, position));
}

void DungeonGeneratorWorld::spawnNpc(Vec2F const& position, Json const& parameters) {
  recordMicroDungeonFacade("generation.microDungeonFacade.spawn");
  auto kind = parameters.getString("kind");
  if (kind.equals("npc", String::CaseInsensitive)) {
    recordMicroDungeonFacade("generation.microDungeonFacade.npcSpawn");
    auto npcDatabase = Root::singleton().npcDatabase();
    uint64_t seed = parameters.getUInt("seed", Random::randu64());
    String species = parameters.getString("species");
    String typeName = parameters.getString("typeName", "default");
    JsonObject uniqueParameters = parameters.getObject("parameters", {});
    if (!uniqueParameters.contains("persistent"))
      uniqueParameters["persistent"] = true;
    auto npc = npcDatabase->createNpc(npcDatabase->generateNpcVariant(species, typeName, m_worldServer->threatLevel(), seed, uniqueParameters));
    npc->setPosition(position - npc->feetOffset());
    m_worldServer->addEntity(npc);
  } else if (kind.equals("monster", String::CaseInsensitive)) {
    recordMicroDungeonFacade("generation.microDungeonFacade.monsterSpawn");
    auto monsterDatabase = Root::singleton().monsterDatabase();
    uint64_t seed = parameters.getUInt("seed", Random::randu64());
    String typeName = parameters.getString("typeName");
    JsonObject uniqueParameters = parameters.getObject("parameters", {});
    if (!uniqueParameters.contains("persistent"))
      uniqueParameters["persistent"] = true;
    auto monster = monsterDatabase->createMonster(monsterDatabase->monsterVariant(typeName, seed, uniqueParameters));
    monster->setPosition(position);
    m_worldServer->addEntity(monster);
  } else
    throw StarException(strf("Unknown spawnable kind '{}'", kind));
}

void DungeonGeneratorWorld::spawnStagehand(Vec2F const& position, Json const& definition) {
  recordMicroDungeonFacade("generation.microDungeonFacade.stagehandSpawn");
  auto stagehand = Root::singleton().stagehandDatabase()->createStagehand(definition.getString("type"), definition.get("parameters", Json()));
  stagehand->setPosition(position);
  m_worldServer->addEntity(stagehand);
}

void DungeonGeneratorWorld::setLiquid(Vec2I const& pos, LiquidStore const& liquid) {
  recordMicroDungeonFacade("generation.microDungeonFacade.liquidWrite");
  ServerTile* tile = m_worldServer->modifyServerTile(pos);
  starAssert(tile);
  if (tile)
    tile->liquid = liquid;
}

void DungeonGeneratorWorld::setPlayerStart(Vec2F const& startPosition) {
  recordMicroDungeonFacade("generation.microDungeonFacade.playerStart");
  m_worldServer->setPlayerStart(startPosition);
}

void DungeonGeneratorWorld::connectWireGroup(List<Vec2I> const& wireGroup) {
  recordMicroDungeonFacade("generation.microDungeonFacade.wireGroup");
  recordMicroDungeonFacade("generation.microDungeonFacade.wireEndpoints", wireGroup.size());
  List<WireConnection> outbounds;
  List<WireConnection> inbounds;

  for (auto entry : wireGroup) {
    bool found = false;
    Vec2F posf = centerOfTile(entry);
    RectF bounds = {posf - Vec2F(16, 16), posf + Vec2F(16, 16)};
    for (auto entity : m_worldServer->query<WireEntity>(bounds)) {
      for (size_t i = 0; i < entity->nodeCount(WireDirection::Input); ++i) {
        if (entity->tilePosition() + entity->nodePosition({WireDirection::Input, i}) == entry) {
          inbounds.append(WireConnection{entity->tilePosition(), i});
          found = true;
        }
      }
      for (size_t i = 0; i < entity->nodeCount(WireDirection::Output); ++i) {
        if (entity->tilePosition() + entity->nodePosition({WireDirection::Output, i}) == entry) {
          outbounds.append(WireConnection{entity->tilePosition(), i});
          found = true;
        }
      }
    }
    if (!found)
      Logger::warn("Dungeon wire endpoint not found. {}", entry);
  }

  if (!outbounds.size() || !inbounds.size()) {
    Logger::warn("Dungeon wires did not make a circuit.");
    return;
  }

  for (auto outbound : outbounds) {
    auto out = m_worldServer->atTile<WireEntity>(outbound.entityLocation).first();
    for (auto inbound : inbounds) {
      auto in = m_worldServer->atTile<WireEntity>(inbound.entityLocation).first();
      in->addNodeConnection({WireDirection::Input, inbound.nodeIndex}, outbound);
      out->addNodeConnection({WireDirection::Output, outbound.nodeIndex}, inbound);
    }
  }
}

void DungeonGeneratorWorld::setForegroundMod(Vec2I const& position, ModId mod, MaterialHue hueshift) {
  recordMicroDungeonFacade("generation.microDungeonFacade.foregroundModWrite");
  ServerTile* tile = m_worldServer->modifyServerTile(position);
  if (tile) {
    tile->foregroundMod = mod;
    tile->foregroundModHueShift = hueshift;
  }
}

void DungeonGeneratorWorld::setBackgroundMod(Vec2I const& position, ModId mod, MaterialHue hueshift) {
  recordMicroDungeonFacade("generation.microDungeonFacade.backgroundModWrite");
  ServerTile* tile = m_worldServer->modifyServerTile(position);
  if (tile) {
    tile->backgroundMod = mod;
    tile->foregroundModHueShift = hueshift;
  }
}

void DungeonGeneratorWorld::setTileProtection(DungeonId dungeonId, bool isProtected) {
  recordMicroDungeonFacade("generation.microDungeonFacade.tileProtectionWrite");
  m_worldServer->setTileProtection(dungeonId, isProtected);
}

bool DungeonGeneratorWorld::checkSolid(Vec2I const& position, TileLayer layer) {
  recordMicroDungeonFacade("generation.microDungeonFacade.solidRead");
  auto const& tile = m_worldServer->getServerTile(position);
  return tile.material(layer) != EmptyMaterialId && tile.material(layer) != NullMaterialId;
}

bool DungeonGeneratorWorld::checkOpen(Vec2I const& position, TileLayer layer) {
  recordMicroDungeonFacade("generation.microDungeonFacade.openRead");
  auto const& tile = m_worldServer->getServerTile(position);
  return tile.material(layer) == EmptyMaterialId || tile.material(layer) == NullMaterialId;
}

bool DungeonGeneratorWorld::checkOceanLiquid(Vec2I const& position) {
  recordMicroDungeonFacade("generation.microDungeonFacade.oceanRead");
  auto const& block = samplingTemplate()->blockInfo(position[0], position[1]);
  return block.oceanLiquid != EmptyLiquidId && position[1] < block.oceanLiquidLevel;
}

DungeonId DungeonGeneratorWorld::getDungeonIdAt(Vec2I const& position) {
  recordMicroDungeonFacade("generation.microDungeonFacade.dungeonIdRead");
  return m_worldServer->getServerTile(position).dungeonId;
}

void DungeonGeneratorWorld::setDungeonIdAt(Vec2I const& position, DungeonId dungeonId) {
  recordMicroDungeonFacade("generation.microDungeonFacade.dungeonIdWrite");
  if (auto tile = m_worldServer->modifyServerTile(position))
    tile->dungeonId = dungeonId;
}

void DungeonGeneratorWorld::clearTileEntities(RectI const& bounds, Set<Vec2I> const& positions, bool clearAnchoredObjects) {
  recordMicroDungeonFacade("generation.microDungeonFacade.clearTileEntities");
  recordMicroDungeonFacade("generation.microDungeonFacade.clearTilePositions", positions.size());
  if (clearAnchoredObjects)
    recordMicroDungeonFacade("generation.microDungeonFacade.clearAnchoredObjects");
  auto entities = m_worldServer->entityQuery(RectF(bounds).padded(1), entityTypeFilter<TileEntity>());
  auto geometry = m_worldServer->geometry();
  entities.filter([positions, geometry, clearAnchoredObjects](EntityPtr entity) {
      auto tileEntity = as<TileEntity>(entity);
      for (auto pos : tileEntity->spaces()) {
        if (positions.contains(geometry.xwrap(pos + tileEntity->tilePosition())))
          return true;
      }
      if (clearAnchoredObjects) {
        for (auto pos : tileEntity->roots()) {
          if (positions.contains(geometry.xwrap(pos + tileEntity->tilePosition())))
            return true;
        }
        if (auto object = as<Object>(entity)) {
          for (auto pos : object->anchorPositions()) {
            if (positions.contains(geometry.xwrap(pos)))
              return true;
          }
        }
      }

      return false;
    });

  for (auto entity : entities)
    m_worldServer->removeEntity(entity->entityId(), false);
}

SpawnerWorld::SpawnerWorld(WorldServer* server)
  : m_worldServer(server) {}

WorldGeometry SpawnerWorld::geometry() const {
  return m_worldServer->geometry();
}

List<RectF> SpawnerWorld::clientWindows() const {
  List<RectF> windows;
  for (auto clientId : m_worldServer->clientIds())
    windows.append(m_worldServer->clientWindow(clientId));
  return windows;
}

bool SpawnerWorld::signalRegion(RectF const& region) const {
  return m_worldServer->signalRegion(RectI::integral(region));
}

CollisionKind SpawnerWorld::collision(Vec2I const& position) const {
  return m_worldServer->getServerTile(position + Vec2I(0, 1)).collision;
}

bool SpawnerWorld::isFreeSpace(RectF const& area) const {
  return !m_worldServer->polyCollision(PolyF(area));
}

bool SpawnerWorld::isBackgroundEmpty(Vec2I const& pos) const {
  return m_worldServer->getServerTile(pos).background == EmptyMaterialId;
}

LiquidLevel SpawnerWorld::liquidLevel(Vec2I const& position) const {
  return m_worldServer->liquidLevel(position);
}

bool SpawnerWorld::spawningProhibited(RectF const& area) const {
  RectI region = RectI::integral(area);

  // Don't spawn the entity if its region overlaps with a dungeon
  for (int x = region.xMin(); x < region.xMax(); ++x) {
    for (int y = region.yMin(); y < region.yMax(); ++y) {
      auto const& tile = m_worldServer->getServerTile({x, y});
      if (tile.getCollision() == CollisionKind::Null || tile.dungeonId != NoDungeonId)
        return true;
    }
  }

  return false;
}

uint64_t SpawnerWorld::spawnSeed() const {
  return m_worldServer->worldTemplate()->worldSeed();
}

SpawnProfile SpawnerWorld::spawnProfile(Vec2F const& position) const {
  Vec2I ipos = Vec2I::floor(position);
  // Block biome, *not* environment biome, includes things like detached
  // biomes.
  if (auto biome = m_worldServer->worldTemplate()->blockBiome(ipos[0], ipos[1])) {
    // Dungeons, including ConstructionDungeonId (player constructed areas)
    // should be immune from spawning.
    auto tile = m_worldServer->getServerTile(ipos);
    if (tile.dungeonId == NoDungeonId)
      return biome->spawnProfile;
  }
  return {};
}

float SpawnerWorld::dayLevel() const {
  return m_worldServer->sky()->dayLevel();
}

float SpawnerWorld::threatLevel() const {
  return m_worldServer->threatLevel();
}

EntityId SpawnerWorld::spawnEntity(EntityPtr entity) const {
  m_worldServer->addEntity(entity);
  return entity->entityId();
}

void SpawnerWorld::despawnEntity(EntityId entityId) {
  m_worldServer->removeEntity(entityId, false);
}

EntityPtr SpawnerWorld::getEntity(EntityId entityId) const {
  return m_worldServer->entity(entityId);
}

namespace {

// Lease count for the live performanceMode. sectorWorkers is not an input.
size_t logicalTemplateComputeLeasesNow() {
  String performanceMode = "legacy";
  unsigned reservedWorkers = LogicalSectorDefaultReservedSystemWorkers;
  if (RootBase::singletonPtr()) {
    auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
    performanceMode = threading.getString("performanceMode", "legacy");
    reservedWorkers = threading.getUInt("reservedSystemWorkers", LogicalSectorDefaultReservedSystemWorkers);
  }
  return logicalSectorPerformanceBudget(
      performanceMode.utf8(), Thread::numberOfProcessors(), reservedWorkers).computeLeases;
}

}

WorldGenerator::WorldGenerator(WorldServer* server)
  : m_worldServer(server),
    m_logicalTemplates(logicalTemplateComputeLeasesNow()) {
  m_microDungeonFactory = make_shared<MicroDungeonFactory>();
}

WorldGenerator::~WorldGenerator() {
  // Workers may still be inside a CaveLiquid or Finalize snapshot. Wait before
  // this generator and its world template leases go away.
  for (auto& entry : m_pendingOwnerStages) {
    if (!entry.second.promise)
      continue;
    try {
      entry.second.promise->get();
    } catch (...) {}
  }
  m_pendingOwnerStages.clear();
  for (auto& entry : m_pendingMicroDungeonFactories) {
    if (!entry.second.promise)
      continue;
    try {
      entry.second.promise->get();
    } catch (...) {}
  }
  m_pendingMicroDungeonFactories.clear();
}

void WorldGenerator::logicalGenerationStarting() {
  m_logicalTemplates.open();
}

void WorldGenerator::logicalGenerationStopping() {
  m_logicalTemplates.close();
}

void WorldGenerator::logicalGenerationStopped() {
  m_logicalTemplates.releaseIdle();
}

void WorldGenerator::refreshLogicalComputeLeases() {
  m_logicalTemplates.setComputeLimit(logicalTemplateComputeLeasesNow());
}

size_t WorldGenerator::logicalComputeLeaseLimit() const {
  const_cast<WorldGenerator*>(this)->refreshLogicalComputeLeases();
  return m_logicalTemplates.computeLimit();
}

uint64_t WorldGenerator::ownerStagesComputedOnWorkers() const {
  return m_ownerStagesOnWorkers.load(std::memory_order_relaxed);
}

uint64_t WorldGenerator::baseTilesComputedOnWorkers() const {
  return m_baseTilesOnWorkers.load(std::memory_order_relaxed);
}

uint64_t WorldGenerator::microDungeonFactoriesComputedOnWorkers() const {
  return m_microDungeonFactoriesOnWorkers.load(std::memory_order_relaxed);
}

WorldGenerator::LogicalSamplingTemplate WorldGenerator::borrowLogicalTemplate(LogicalTemplates::Lease lease,
    LogicalGenerationSnapshot const& snapshot) {
  if (!lease)
    return {};
  auto use = cachedWorldTemplate(*lease, snapshot.templateSource, snapshot.templateRevision,
      snapshot.templateStore, worldGenerationMemoryLedger());
  return LogicalSamplingTemplate(std::move(lease), std::move(use));
}

bool WorldGenerator::prepareLogicalBaseTiles(WorldStorage* worldStorage, LogicalGenerationSnapshot const& snapshot,
    ServerTileSectorArray::Array& tiles) {
  refreshLogicalComputeLeases();
  auto materialDatabase = Root::singleton().materialDatabase();
  auto planet = borrowLogicalTemplate(m_logicalTemplates.acquireCompute(), snapshot);
  if (!planet)
    return false;
  prepareBaseTileArray(planet.value(), materialDatabase, worldStorage->tileArray()->sectorRegion(snapshot.sector), tiles);
  return true;
}

namespace {

RectI snapshotSectorRegion(LogicalGenerationSnapshot const& snapshot, ServerTileSectorArray::Sector const& sector) {
  Vec2I corner((int)sector[0] * (int)WorldSectorSize, (int)sector[1] * (int)WorldSectorSize);
  return RectI::withSize(corner, {
      min<int>((int)WorldSectorSize, (int)snapshot.worldSize[0] - corner[0]),
      min<int>((int)WorldSectorSize, (int)snapshot.worldSize[1] - corner[1])});
}

ServerTile logicalSnapshotTile(WorldStorage*, LogicalGenerationSnapshot const& snapshot, Vec2I const& position) {
  if (snapshot.worldSize[0] == 0 || snapshot.worldSize[1] == 0)
    return snapshot.defaultTile;
  if (position[1] < 0 || position[1] >= (int)snapshot.worldSize[1])
    return snapshot.defaultTile;
  Vec2I wrapped(pmod<int>(position[0], (int)snapshot.worldSize[0]), position[1]);
  ServerTileSectorArray::Sector sector(
      (unsigned)wrapped[0] / WorldSectorSize, (unsigned)wrapped[1] / WorldSectorSize);
  auto tiles = snapshot.sectors.ptr(sector);
  if (!tiles || !*tiles)
    return snapshot.defaultTile;
  auto region = snapshotSectorRegion(snapshot, sector);
  return (**tiles)((size_t)(wrapped[0] - region.xMin()), (size_t)(wrapped[1] - region.yMin()));
}

}

void WorldGenerator::captureLogicalGenerationSnapshot(WorldStorage* worldStorage, LogicalGenerationSnapshot& snapshot) {
  MutexLocker locker(m_logicalStageMutex);
  if (snapshot.stage == SectorGenerationLevel::MicroDungeons)
    m_logicalQueuedPlacements[snapshot.sector] = queuedPlacementSnapshot();
  snapshot.templateSource = m_worldServer->worldTemplate();
  snapshot.templateRevision = snapshot.templateSource->generationRevision();
  snapshot.templateStore = templateStoreSnapshot(m_microDungeonTemplateCache,
      snapshot.templateSource, snapshot.templateRevision);
  snapshot.commitSamplesTemplate = !worldStorage->floatingDungeonWorld()
      && (snapshot.stage == SectorGenerationLevel::MicroDungeons || snapshot.stage == SectorGenerationLevel::Finalize);
  if (auto tileArray = worldStorage->tileArray()) {
    snapshot.worldSize = Vec2U(tileArray->size());
    snapshot.defaultTile = tileArray->defaultTile();
  }
  snapshot.floatingDungeonWorld = worldStorage->floatingDungeonWorld();
}

LogicalGenerationResult WorldGenerator::prepareLogicalGenerationStage(WorldStorage* worldStorage,
    LogicalGenerationSnapshot const& snapshot) {
  refreshLogicalComputeLeases();
  LogicalGenerationResult result;
  result.sector = snapshot.sector;
  result.stage = snapshot.stage;
  if (snapshot.worldSize[0] == 0 || !snapshot.sectors.contains(snapshot.sector))
    return result;

  if (snapshot.floatingDungeonWorld && snapshot.stage != SectorGenerationLevel::Finalize) {
    result.ready = true;
    return result;
  }

  if (snapshot.stage == SectorGenerationLevel::MicroDungeons) {
    List<QueuedMicroDungeonPlacementSnapshot> queued;
    {
      MutexLocker locker(m_logicalStageMutex);
      queued = m_logicalQueuedPlacements.value(snapshot.sector);
    }
    RectI sectorTiles = snapshotSectorRegion(snapshot, snapshot.sector);
    MicroDungeonPlanSnapshot planSnapshot{{}, {}, snapshot.templateRevision, snapshot.sector,
        sectorTiles, sectorTiles.padded(WorldSectorSize - 1), {}, {}, queued};
    List<MicroDungeonPlan> stored;
    {
      auto samplingTemplate = borrowLogicalTemplate(m_logicalTemplates.acquireCompute(), snapshot);
      if (!samplingTemplate)
        return result;
      auto plans = planMicroDungeons(samplingTemplate.value(), planSnapshot,
          MicroDungeonPlanAllocator(worldGenerationMemoryLedger(), WorldGenerationMemoryClass::MicroDungeonPlanBuffer),
          worldGenerationMemoryLedger());
      stored.reserve(plans.size());
      for (auto const& plan : plans)
        stored.append(plan);
    }
    {
      MutexLocker locker(m_logicalStageMutex);
      m_logicalMicroDungeonPlans[snapshot.sector] = std::move(stored);
    }
    result.ready = true;
    return result;
  }

  if (snapshot.stage == SectorGenerationLevel::CaveLiquid) {
    Set<Vec2I> openNodes;
    WorldTemplate::BlockInfo blockInfo;
    MaterialId biomeBlock = EmptyMaterialId;
    {
      // The flood below works on the snapshot only. Do not keep the loan for it.
      auto planet = borrowLogicalTemplate(m_logicalTemplates.acquireCompute(), snapshot);
      if (!planet)
        return result;
      RectI sectorTiles = snapshotSectorRegion(snapshot, snapshot.sector);
      auto samplePoint = sectorTiles.center();
      blockInfo = planet->blockInfo(samplePoint[0], samplePoint[1]);
      float seedDensity = blockInfo.caveLiquidSeedDensity;
      int frequency = worldGenerationCaveLiquidSeedFrequency(seedDensity);
      if (frequency > 0) {
        for (int y = frequency * floor(sectorTiles.min()[1] / frequency); y < sectorTiles.max()[1]; y += frequency) {
          for (int x = frequency * floor(sectorTiles.min()[0] / frequency); x < sectorTiles.max()[0]; x += frequency) {
            if (sectorTiles.contains(Vec2I(x, y)))
              openNodes.add(Vec2I(x, y));
          }
        }
      }
      if (openNodes.size())
        biomeBlock = planet->biome(logicalSnapshotTile(worldStorage, snapshot, samplePoint).blockBiomeIndex)->mainBlock;
    }
    if (!openNodes.size()) {
      result.ready = true;
      return result;
    }

    Vec2I dimensions(snapshot.worldSize);
    auto wrapCoords = [=](Vec2I const& coord) -> Vec2I { return Vec2I{pmod<int>(coord[0], dimensions[0]), coord[1]}; };
    RectI sectorTiles = snapshotSectorRegion(snapshot, snapshot.sector);
    RectI bounds = sectorTiles.padded(Vec2I(WorldSectorSize - 1, WorldSectorSize - 1));
    bounds.min()[1] = clamp<int>(bounds.min()[1], 0, dimensions[1] - 1);
    bounds.max()[1] = clamp<int>(bounds.max()[1], 0, dimensions[1] - 1);
    auto materialDatabase = Root::singleton().materialDatabase();
    LiquidId fillLiquid = blockInfo.caveLiquid;
    bool fillMicrodungeons = blockInfo.fillMicrodungeons;
    bool encloseLiquids = blockInfo.encloseLiquids;
    Set<Vec2I> badNodes;
    for (int i = bounds.xMin(); i <= bounds.xMax(); i++) {
      badNodes.add({i, bounds.yMin()});
      badNodes.add({i, bounds.yMax()});
    }
    for (int i = bounds.yMin(); i <= bounds.yMax(); i++) {
      badNodes.add({bounds.xMin(), i});
      badNodes.add({bounds.xMax(), i});
    }
    Set<Vec2I> candidateNodes;
    auto propose = [&](Vec2I const& position) {
      if (!bounds.contains(position))
        return;
      if (candidateNodes.contains(position))
        return;
      if (badNodes.contains(position))
        return;
      auto tile = logicalSnapshotTile(worldStorage, snapshot, wrapCoords(position));
      starAssert(tile.foreground != NullMaterialId);
      if (tile.foreground != EmptyMaterialId) {
        if (!BlockCollisionSet.contains(materialDatabase->materialCollisionKind(tile.foreground)))
          badNodes.add(position);
        return;
      }
      if ((tile.dungeonId != NoDungeonId && (!fillMicrodungeons || tile.dungeonId != BiomeMicroDungeonId))
          || (!encloseLiquids && tile.background == EmptyMaterialId)
          || (tile.liquid.liquid != fillLiquid && tile.liquid.liquid != EmptyLiquidId)) {
        badNodes.add(position);
        return;
      }
      candidateNodes.add(position);
      openNodes.add(position);
    };
    while (openNodes.size()) {
      auto node = *openNodes.begin();
      openNodes.remove(node);
      propose(node + Vec2I(-1, 0));
      propose(node + Vec2I(1, 0));
      propose(node + Vec2I(0, -1));
    }
    Set<Vec2I> visitedNodes;
    auto poison = [&](Vec2I position) {
      if (!bounds.contains(position))
        return;
      if (visitedNodes.contains(position))
        return;
      visitedNodes.add(position);
      auto tile = logicalSnapshotTile(worldStorage, snapshot, wrapCoords(position));
      starAssert(tile.foreground != NullMaterialId);
      if (tile.foreground != EmptyMaterialId)
        return;
      badNodes.add(position);
    };
    while (badNodes.size()) {
      auto node = *badNodes.begin();
      badNodes.remove(node);
      candidateNodes.remove(node);
      poison(node + Vec2I(-1, 0));
      poison(node + Vec2I(1, 0));
      poison(node + Vec2I(0, 1));
    }
    Set<Vec2I> solidSurroundings(candidateNodes);
    auto solids = [&](Vec2I position) {
      auto tile = logicalSnapshotTile(worldStorage, snapshot, wrapCoords(position));
      starAssert(tile.foreground != NullMaterialId);
      if (tile.foreground != EmptyMaterialId)
        solidSurroundings.add(position);
    };
    for (auto position : candidateNodes) {
      solids(position + Vec2I(1, 0));
      solids(position + Vec2I(-1, 0));
      solids(position + Vec2I(0, 1));
      solids(position + Vec2I(0, -1));
    }
    Map<Vec2I, float> drops = determineLiquidLevel(candidateNodes, solidSurroundings);
    for (auto iter = drops.begin(); iter != drops.end(); ++iter) {
      auto position = wrapCoords(iter->first);
      auto tile = logicalSnapshotTile(worldStorage, snapshot, position);
      if (iter->second)
        tile.liquid = LiquidStore::filled(fillLiquid, 1.0f, iter->second);
      if (encloseLiquids && tile.background == EmptyMaterialId)
        tile.background = biomeBlock;
      result.extraTiles.append({position, tile});
    }
    result.ready = true;
    return result;
  }

  if (snapshot.stage == SectorGenerationLevel::Finalize) {
    auto materialDatabase = Root::singleton().materialDatabase();
    auto planet = borrowLogicalTemplate(m_logicalTemplates.acquireCompute(), snapshot);
    if (!planet)
      return result;
    RectI sectorTiles = snapshotSectorRegion(snapshot, snapshot.sector);
    auto source = snapshot.sectors.ptr(snapshot.sector);
    if (!source || !*source)
      return result;
    result.tiles = make_unique<ServerTileSectorArray::Array>(**source);
    bool floating = snapshot.floatingDungeonWorld;
    for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
      for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y) {
        Vec2I position(x, y);
        ServerTile& tile = (*result.tiles)((size_t)(x - sectorTiles.xMin()), (size_t)(y - sectorTiles.yMin()));
        starAssert(tile.foreground != NullMaterialId);
        if (!floating) {
          if (tile.liquid.source) {
            auto blockInfo = planet->blockInfo(position[0], position[1]);
            if (!isRealDungeon(tile.dungeonId) && tile.background != EmptyMaterialId)
              tile.liquid.source = false;
            if (blockInfo.oceanLiquid != EmptyLiquidId && position[1] < blockInfo.oceanLiquidLevel)
              tile.liquid.pressure = blockInfo.oceanLiquidLevel - position[1];
          }
          if (!isRealMaterial(tile.foreground))
            tile.foregroundColorVariant = DefaultMaterialColorVariant;
          if (!isRealMaterial(tile.background))
            tile.backgroundColorVariant = DefaultMaterialColorVariant;
        }
        replaceBiomeBlocks(&tile, planet.value());
        placeBiomeGrassFromTiles(&tile, position,
            logicalSnapshotTile(worldStorage, snapshot, position + Vec2I(0, 1)),
            logicalSnapshotTile(worldStorage, snapshot, position + Vec2I(0, -1)), planet.value());
        tile.updateCollision(biomeForegroundCollision(materialDatabase, tile.foreground, tile.foreground, tile.collision));
      }
    }
    result.ready = true;
    return result;
  }

  return result;
}

void WorldGenerator::prepareLogicalCommit(LogicalGenerationSnapshot const& snapshot, LogicalGenerationResult& result) {
  if (!snapshot.commitSamplesTemplate)
    return;
  if (snapshot.stage == SectorGenerationLevel::MicroDungeons) {
    MutexLocker locker(m_logicalStageMutex);
    auto plans = m_logicalMicroDungeonPlans.ptr(snapshot.sector);
    if (!plans || plans->empty())
      return;
  }
  result.commitTemplate = make_shared<LogicalCommitTemplate>(LogicalCommitTemplate{
      borrowLogicalTemplate(m_logicalTemplates.acquireCommit(), snapshot)});
}

bool WorldGenerator::logicalTemplateCurrent(LogicalGenerationSnapshot const& snapshot) const {
  auto live = m_worldServer->worldTemplate();
  return live == snapshot.templateSource && live->generationRevision() == snapshot.templateRevision;
}

bool WorldGenerator::commitLogicalGenerationStage(WorldStorage* worldStorage, LogicalGenerationResult const& result) {
  if (!worldStorage || !result.ready)
    return false;
  if (worldStorage->floatingDungeonWorld() && result.stage != SectorGenerationLevel::Finalize) {
    MutexLocker locker(m_logicalStageMutex);
    m_logicalMicroDungeonPlans.remove(result.sector);
    m_logicalQueuedPlacements.remove(result.sector);
    return true;
  }
  if (result.stage == SectorGenerationLevel::MicroDungeons) {
    List<MicroDungeonPlan> plans;
    WorldTemplatePtr samplingTemplate;
    {
      MutexLocker locker(m_logicalStageMutex);
      auto stored = m_logicalMicroDungeonPlans.ptr(result.sector);
      if (!stored || stored->empty()) {
        m_logicalMicroDungeonPlans.remove(result.sector);
        m_logicalQueuedPlacements.remove(result.sector);
        return true;
      }
      if (!result.commitTemplate || !result.commitTemplate->lent || !result.commitTemplate->lent.value())
        return false;
      samplingTemplate = result.commitTemplate->lent.value();
      if (!samplingTemplate)
        return false;
      plans = *stored;
      m_logicalMicroDungeonPlans.remove(result.sector);
      m_logicalQueuedPlacements.remove(result.sector);
    }
    auto facade = make_shared<DungeonGeneratorWorld>(m_worldServer, false, samplingTemplate);
    HashSet<WorldGenerationPlacementId> queuedIds;
    List<MicroDungeonFactoryPlan> factoryPlans;
    for (auto const& plan : plans) {
      if (plan.queuedPlacementId && m_queuedPlacements.contains(*plan.queuedPlacementId))
        queuedIds.add(*plan.queuedPlacementId);
      MicroDungeonFactoryPlan factoryPlan;
      factoryPlan.bounds = plan.bounds;
      factoryPlan.position = plan.position;
      factoryPlan.seed = plan.seed;
      if (plan.dungeonName)
        factoryPlan.dungeonName = plan.dungeonName->value();
      factoryPlan.queuedPlacementId = plan.queuedPlacementId;
      factoryPlans.append(std::move(factoryPlan));
    }
    auto templateStore = templateStoreSnapshot(m_microDungeonTemplateCache, samplingTemplate, samplingTemplate->generationRevision());
    auto capture = captureMicroDungeonFactory(m_worldServer, worldStorage, templateStore, std::move(factoryPlans), std::move(queuedIds));
    auto product = computeMicroDungeonFactories(std::move(capture));
    installMicroDungeonProduct(worldStorage, *facade, *product);
    size_t count = min(plans.size(), product->results.size());
    for (size_t i = 0; i < count; ++i)
      publishMicroDungeonPlan(worldStorage, plans[i], product->results[i].generated, product->results[i].footprint,
          m_worldServer->explorationProfile(), false);
    return true;
  }
  if (result.stage == SectorGenerationLevel::CaveLiquid) {
    for (auto const& entry : result.extraTiles) {
      if (auto* tile = worldStorage->tileArray()->modifyTile(entry.first))
        *tile = entry.second;
    }
    return true;
  }
  if (result.stage == SectorGenerationLevel::Finalize) {
    if (!worldStorage->floatingDungeonWorld()
        && (!result.commitTemplate || !result.commitTemplate->lent || !result.commitTemplate->lent.value()))
      return false;
    if (result.tiles)
      worldStorage->tileArray()->loadSector(result.sector, make_unique<ServerTileSectorArray::Array>(*result.tiles));
    if (!worldStorage->floatingDungeonWorld())
      placeSectorBiomeItems(worldStorage, result.sector, result.commitTemplate->lent.value());
    RectI sectorTiles = worldStorage->tileArray()->sectorRegion(result.sector);
    for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
      for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y) {
        if (auto* tile = worldStorage->tileArray()->modifyTile({x, y}))
          tile->collisionCacheDirty = true;
      }
    }
    m_worldServer->activateLiquidRegion(sectorTiles);
  }
  return true;
}

SectorGenerationResult WorldGenerator::generateSectorLevel(WorldStorage* worldStorage, Sector const& sector,
    SectorGenerationLevel generationLevel, bool allowAsync) {
  STAR_TRACE_ZONE("Generate sector level");
  TileRevisionScope revisionScope(TileRevisionCause::WorldGeneration,
      worldStorage->tileArray()->revisionTrackingEnabled());
  if (generationLevel == SectorGenerationLevel::BaseTiles) {
    STAR_TRACE_ZONE("Generate base tiles");
    return prepareTilesAsync(worldStorage, sector, allowAsync);
  } else if (generationLevel == SectorGenerationLevel::MicroDungeons) {
    STAR_TRACE_ZONE("Generate microdungeons");
    if (!worldStorage->floatingDungeonWorld())
      return generateMicroDungeons(worldStorage, sector, allowAsync);
  } else if (generationLevel == SectorGenerationLevel::CaveLiquid) {
    STAR_TRACE_ZONE("Generate cave liquid");
    if (!worldStorage->floatingDungeonWorld()) {
      // Preview off: the flood reads a snapshot on a worker. The owner only
      // installs the tiles that the flood decided to fill.
      if (!worldStorage->logicalWindowPreviewEnabled() && worldSectorWorkerPool().getWorkerCount() > 0)
        return generateOwnerStageAsync(worldStorage, sector, generationLevel, allowAsync);
      generateCaveLiquid(worldStorage, sector);
    }
  } else if (generationLevel == SectorGenerationLevel::Finalize) {
    STAR_TRACE_ZONE("Finalize sector");
    // Preview off: tile normalization runs on the snapshot, including a
    // floating dungeon world. Biome entities and the liquid region are
    // installed afterwards, on this thread.
    if (!worldStorage->logicalWindowPreviewEnabled() && worldSectorWorkerPool().getWorkerCount() > 0)
      return generateOwnerStageAsync(worldStorage, sector, generationLevel, allowAsync);
    if (!worldStorage->floatingDungeonWorld())
      prepareSector(worldStorage, sector);
    else
      prepareSectorBiomeBlocks(worldStorage, sector);
    m_worldServer->activateLiquidRegion(worldStorage->tileArray()->sectorRegion(sector));
  }
  return {true, {}};
}

void WorldGenerator::sectorLoadLevelChanged(WorldStorage* worldStorage, Sector const& sector, SectorLoadLevel loadLevel) {
  if (loadLevel == SectorLoadLevel::None) {
    if (auto pending = m_pendingBaseTiles.ptr(sector)) {
      // Keep the key until the producer finishes: reload must not start a
      // second job for the same sector. Null also prevents pointer ABA reuse.
      pending->sourceTiles = nullptr;
      pending->task->invalidate();
      if (auto profile = m_worldServer->explorationProfile()) {
        profile->count("generation.baseTiles.pendingInvalidatedOnUnload");
        profile->recordGenerationTask(pending->task->identity, "invalidated", pending->task->reservedBytes);
      }
      worldStorage->tileArray()->takeRevisionTracking(sector);
    }
    if (auto pending = m_pendingMicroDungeonPlans.ptr(sector)) {
      pending->task->invalidate();
      m_readyMicroDungeonPlans.remove(sector);
      if (auto profile = m_worldServer->explorationProfile()) {
        profile->count("generation.microDungeonPlan.pendingInvalidatedOnUnload");
        profile->recordGenerationTask(pending->task->identity, "invalidated", pending->task->reservedBytes);
      }
    }
    if (auto pending = m_pendingOwnerStages.ptr(sector))
      pending->cancelled = true;
    if (auto pending = m_pendingMicroDungeonFactories.ptr(sector))
      pending->cancelled = true;
  }

  if (loadLevel == SectorLoadLevel::Loaded) {
    if (worldStorage->sectorGenerationLevel(sector) == SectorGenerationLevel::Complete)
      m_worldServer->activateLiquidRegion(worldStorage->tileArray()->sectorRegion(sector));
  }
}

List<WorldGenerator::Sector> WorldGenerator::readyBaseTileSectors(WorldStorage* worldStorage) {
  List<Sector> ready;
  double now = Time::monotonicTime();
  profileGenerationMemory(now);
  eraseWhere(m_pendingBaseTiles, [&](auto& entry) {
    if (!entry.second.promise->done())
      return false;
    if (!entry.second.sourceTiles) {
      worldStorage->tileArray()->takeRevisionTracking(entry.first);
      retireBaseTileTask(entry.second.task, entry.second.task->state() == WorldGenerationTaskState::Failed
          ? WorldGenerationTaskOutcome::Failed : WorldGenerationTaskOutcome::Cancelled);
      bool wasReady = m_readyBaseTiles.remove(entry.first);
      if (auto profile = m_worldServer->explorationProfile()) {
        profile->count("generation.baseTiles.unloadedResultsDiscarded");
        if (wasReady)
          profile->count("generation.readyResults.cancelled");
      }
      return true;
    }
    if (!m_readyBaseTiles.contains(entry.first)) {
      m_readyBaseTiles[entry.first] = ReadyBaseTiles{entry.second.task, now};
      if (auto profile = m_worldServer->explorationProfile()) {
        profile->count("generation.readyResults.enqueued");
        profile->count("generation.readyResults.bytes", entry.second.task->reservedBytes);
        profile->recordGenerationTask(entry.second.task->identity, "ready", entry.second.task->reservedBytes);
      }
    }
    return false;
  });
  for (auto const& entry : m_readyBaseTiles)
    ready.append(entry.first);
  if (auto profile = m_worldServer->explorationProfile()) {
    profile->count("generation.readyResults.pendingSamples");
    profile->count("generation.readyResults.pendingTotal", m_readyBaseTiles.size());
  }
  eraseWhere(m_pendingMicroDungeonPlans, [&](auto& entry) {
    if (!entry.second.promise->done() || entry.second.task->valid())
      return false;
    try {
      entry.second.promise->get();
    } catch (...) {}
    retireBaseTileTask(entry.second.task, entry.second.task->state() == WorldGenerationTaskState::Failed
        ? WorldGenerationTaskOutcome::Failed : WorldGenerationTaskOutcome::Cancelled);
    if (auto profile = m_worldServer->explorationProfile())
      profile->count("generation.microDungeonPlan.unloadedResultsDiscarded");
    return true;
  });
  return ready;
}

List<WorldGenerator::Sector> WorldGenerator::readyMicroDungeonPlanSectors(WorldStorage* worldStorage) {
  List<Sector> ready;
  double now = Time::monotonicTime();
  eraseWhere(m_readyMicroDungeonPlans, [&](auto const& entry) {
    auto pending = m_pendingMicroDungeonPlans.ptr(entry.first);
    return !pending || pending->task != entry.second.task || !pending->task->valid();
  });
  for (auto const& entry : m_pendingMicroDungeonPlans) {
    auto const& pending = entry.second;
    if (!pending.promise->done() || !pending.task->valid())
      continue;
    if (!m_readyMicroDungeonPlans.contains(entry.first)) {
      m_readyMicroDungeonPlans[entry.first] = ReadyMicroDungeonPlan{pending.task, now};
      if (auto profile = m_worldServer->explorationProfile()) {
        profile->count("generation.microDungeonPlan.readyResultsEnqueued");
        profile->recordGenerationTask(pending.task->identity, "ready", pending.task->reservedBytes);
      }
    }
    ready.append(entry.first);
  }
  if (auto profile = m_worldServer->explorationProfile()) {
    profile->count("generation.microDungeonPlan.readyResultsPendingSamples");
    profile->count("generation.microDungeonPlan.readyResultsPendingTotal", ready.size());
  }
  return ready;
}

bool WorldGenerator::admitBaseTilesPreparation(WorldStorage* worldStorage, Sector const& sector) {
  // The feeder must only add new private work. Polling an existing promise can
  // apply its result, which remains exclusively the normal owner-thread drain
  // path in WorldStorage::generateQueue.
  auto tileArray = worldStorage->tileArray();
  bool tilesInstalled = worldStorage->sectorLoadLevel(sector) >= SectorLoadLevel::Tiles
      && static_cast<ServerTileSectorArray const&>(*tileArray).sectorArray(sector);
  if (m_pendingBaseTiles.contains(sector) || worldSectorWorkerPool().getWorkerCount() == 0 || !tilesInstalled) {
    if (!tilesInstalled) {
      if (auto profile = m_worldServer->explorationProfile())
        profile->count("generation.baseTiles.tilesUnavailable");
    }
    return false;
  }
  prepareTilesAsync(worldStorage, sector, true);
  return m_pendingBaseTiles.contains(sector);
}

void WorldGenerator::terraformQueueDrained() {
  if (m_worldServer)
    m_worldServer->applyPendingBiomeChanges();
}

bool WorldGenerator::terraformTemplateReady() {
  return !m_worldServer || !m_worldServer->biomeChangePending();
}

bool WorldGenerator::admitMicroDungeonPlanPreparation(WorldStorage* worldStorage, Sector const& sector) {
  // Never poll an existing promise here: consuming it applies dungeon changes,
  // entities and placement promises, which remain on the normal owner-thread
  // generation path. This feeder is scheduling-only.
  if (m_pendingMicroDungeonPlans.contains(sector) || worldSectorWorkerPool().getWorkerCount() == 0)
    return false;
  auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
  if (!threading.getBool("microDungeonPlanPreview", false)
      || !threading.getBool("microDungeonPlanningWorkerPreview", false))
    return false;
  auto tileArray = worldStorage->tileArray();
  if (worldStorage->sectorLoadLevel(sector) < SectorLoadLevel::Tiles
      || !static_cast<ServerTileSectorArray const&>(*tileArray).sectorArray(sector))
    return false;
  // The planning snapshot copies and revalidates the complete padded 3x3
  // halo. The dependency graph's cardinal stage rule alone is insufficient:
  // admitting while a diagonal is still preparing BaseTiles would almost
  // certainly make this private snapshot stale before its normal apply path.
  auto tileHalo = tileArray->sectorRegion(sector).padded(WorldSectorSize - 1);
  for (auto const& haloSector : tileArray->validSectorsFor(tileHalo)) {
    auto level = worldStorage->sectorGenerationLevel(haloSector);
    if (!level || *level < SectorGenerationLevel::BaseTiles) {
      if (auto profile = m_worldServer->explorationProfile())
        profile->count("generation.microDungeonPlan.haloBaseTilesUnavailable");
      return false;
    }
  }
  generateMicroDungeons(worldStorage, sector, true);
  if (auto pending = m_pendingMicroDungeonPlans.ptr(sector)) {
    pending->dependencyPrepared = true;
    return true;
  }
  return false;
}

void WorldGenerator::profileGenerationMemory(double now) {
  auto profile = m_worldServer->explorationProfile();
  if (!profile || now - m_lastGenerationMemoryProfileTime < 1.0)
    return;
  m_lastGenerationMemoryProfileTime = now;
  auto usage = worldGenerationMemoryLedger().snapshot();
  auto envelope = worldGenerationMemoryEnvelope(usage);
  profile->maximum("generation.memory.envelope.modelVersion", WorldGenerationMemoryEnvelope::ModelVersion);
  profile->count("generation.memory.envelope.samples");
  profile->count("generation.memory.envelope.partialHeapSamples");
  if (envelope.coherent) {
    profile->count("generation.memory.envelope.coherentSamples");
    profile->count("generation.memory.envelope.sampledArrayPayloadBytesTotal", envelope.arrayPayloadBytes);
    profile->count("generation.memory.envelope.sampledAllocatorRequestBytesTotal", envelope.allocatorRequestBytes);
    profile->count("generation.memory.envelope.sampledEstimatedBytesTotal", envelope.estimatedBytes);
    profile->count("generation.memory.envelope.sampledAlwaysEstimatedBytesTotal", envelope.alwaysEstimatedBytes);
    profile->count("generation.memory.envelope.sampledProfilingEstimatedBytesTotal", envelope.profilingEstimatedBytes);
    profile->count("generation.memory.envelope.sampledTrackedBytesTotal", envelope.trackedBytes);
  } else profile->count("generation.memory.envelope.incoherentSamples");
  profile->count("generation.memory.process.samples");
  profile->count("generation.memory.process.sampledReservedArrayBytesTotal", usage.reservedArrayBytes);
  profile->count("generation.memory.process.sampledResourcesTotal", usage.classResources[0] + usage.classResources[1]);
  profile->count("generation.memory.process.sampledBaseTilesArrayBytesTotal",
      usage.classBytes[static_cast<size_t>(WorldGenerationMemoryClass::BaseTilesArray)]);
  profile->count("generation.memory.process.sampledMicroDungeonHaloArrayBytesTotal",
      usage.classBytes[static_cast<size_t>(WorldGenerationMemoryClass::MicroDungeonHalo)]);
  profile->maximum("generation.memory.process.sampleMaximumReservedArrayBytes", usage.reservedArrayBytes);
  profile->maximum("generation.memory.process.lifetimePeakReservedArrayBytes", usage.peakReservedArrayBytes);
  profile->count("generation.memory.process.sampledEstimatedBytesTotal", usage.estimatedBytes);
  profile->count("generation.memory.process.sampledSharedJsonNodesTotal", usage.sharedResources);
  profile->count("generation.memory.process.sampledTemplateJsonEstimateTotal", usage.classBytes[2]);
  profile->count("generation.memory.process.sampledMetadataEstimateTotal", usage.classBytes[3]);
  profile->count("generation.memory.process.sampledPlanEstimateTotal", usage.classBytes[4]);
  profile->count("generation.memory.process.sampledWorkerTemplateEstimateTotal", usage.classBytes[5]);
  profile->count("generation.memory.process.sampledWorkerTemplatesTotal", usage.classResources[5]);
  profile->maximum("generation.memory.process.lifetimeIncompleteEstimateUpdates", usage.incompleteEstimateUpdates);
  profile->count("generation.memory.process.sampledReservedBufferBytesTotal", usage.reservedBufferBytes);
  profile->count("generation.memory.process.sampledPlanBufferRequestBytesTotal", usage.classBytes[6]);
  profile->count("generation.memory.process.sampledCandidateBufferRequestBytesTotal", usage.classBytes[7]);
  profile->count("generation.memory.process.sampledDistributionBufferRequestBytesTotal", usage.classBytes[8]);
  profile->count("generation.memory.process.sampledDistributionEstimateTotal", usage.classBytes[9]);
  profile->count("generation.memory.process.sampledNameBufferRequestBytesTotal", usage.classBytes[10]);
  profile->count("generation.memory.process.sampledNameEstimateTotal", usage.classBytes[11]);
  profile->count("generation.memory.process.sampledCandidatePayloadEstimateTotal", usage.classBytes[12]);
  profile->maximum("generation.memory.candidatePayloads.modelVersion", 2);
  profile->count("generation.memory.process.sampledTemporaryEstimateTotal", usage.classBytes[13]);
  profile->maximum("generation.memory.temporaries.modelVersion", 2);
  profile->count("generation.memory.process.sampledBufferResourcesTotal",
      usage.classResources[6] + usage.classResources[7] + usage.classResources[8] + usage.classResources[10]);
  profile->maximum("generation.memory.names.modelVersion", 1);
  profile->maximum("generation.memory.process.lifetimePeakReservedBufferBytes", usage.peakReservedBufferBytes);
  profile->maximum("generation.memory.buffers.modelVersion", 1);
  profile->maximum("generation.memory.process.lifetimePeakEstimatedBytes", usage.peakEstimatedBytes);
  profile->maximum("generation.memory.estimates.modelVersion", WorldGenerationSizeEstimate::ModelVersion);
  profile->maximum("generation.memory.estimates.workerCacheModelVersion", 1);
  if (profile->regionalDetailsEnabled()) profile->count("generation.memory.estimates.enabledSamples");
}

WorldGenerationJsonSnapshotPtr WorldGenerator::templateStoreSnapshot(TemplateStoreCache& cache,
    WorldTemplatePtr const& source, uint64_t revision) {
  auto profile = m_worldServer->explorationProfile();
  bool measure = profile && profile->regionalDetailsEnabled();
  bool changed = cache.source != source || cache.revision != revision || !cache.store;
  if (!changed && (!measure || cache.store->measured)) return cache.store;
  auto value = changed ? source->store() : cache.store->value;
  ExplorationProfile::Scope sizing(measure ? profile : nullptr, "generation.memory.estimates.templateSizing");
  auto store = captureWorldGenerationJson(worldGenerationMemoryLedger(), std::move(value), measure);
  // Publish cache identity only after capture succeeds. A failed allocation
  // must not tag an old/empty store as the new revision.
  cache.source = source;
  cache.revision = revision;
  cache.store = std::move(store);
  if (measure) {
    profile->maximum("generation.memory.estimates.jsonModelVersion", WorldGenerationSizeEstimate::JsonModelVersion);
    profile->count("generation.memory.estimates.templateMeasurements");
    profile->count("generation.memory.estimates.templateObjectKeys", cache.store->sizedObjectKeys);
    profile->count("generation.memory.estimates.templateOmittedObjects", cache.store->omittedObjects);
    if (!cache.store->complete) profile->count("generation.memory.estimates.templateIncomplete");
  }
  return cache.store;
}

shared_ptr<WorldGenerationMemoryReservation> WorldGenerator::trackMemoryEstimate(
    WorldGenerationMemoryClass kind, WorldGenerationSizeEstimate const& estimate) {
  auto profile = m_worldServer->explorationProfile();
  if (!profile || !profile->regionalDetailsEnabled()) return {};
  auto memory = estimate.complete ? worldGenerationMemoryLedger().reserve(kind, estimate.bytes) : nullptr;
  if (!memory) profile->count("generation.memory.estimates.reservationIncomplete");
  return memory;
}

void WorldGenerator::retireBaseTileTask(shared_ptr<WorldGenerationTask> const& task, WorldGenerationTaskOutcome outcome) {
  if (!m_generationTasks || !m_generationTasks->retire(task, outcome))
    throw StarException("Invalid generation task retirement");
  if (auto profile = m_worldServer->explorationProfile()) {
    char const* event = "failed";
    char const* counter = "generation.tasks.failed";
    switch (outcome) {
      case WorldGenerationTaskOutcome::Committed:
        event = "committed";
        counter = "generation.tasks.committed";
        break;
      case WorldGenerationTaskOutcome::Stale:
        event = "stale";
        counter = "generation.tasks.stale";
        break;
      case WorldGenerationTaskOutcome::Cancelled:
        event = "cancelled";
        counter = "generation.tasks.cancelled";
        break;
      case WorldGenerationTaskOutcome::Failed:
        break;
    }
    profile->count(counter);
    profile->recordGenerationTask(task->identity, event, task->reservedBytes);
  }
}

void WorldGenerator::terraformSector(WorldStorage* worldStorage, Sector const& sector) {
  // Logger::info("terraforming sector {}...", sector);
  reapplyBiome(worldStorage, sector);
}

void WorldGenerator::initEntity(WorldStorage*, EntityId entityId, EntityPtr const& entity) {
  entity->init(m_worldServer, entityId, EntityMode::Master);
  if (auto tileEntity = as<TileEntity>(entity))
    m_worldServer->updateTileEntityTiles(tileEntity, false, false);
}

void WorldGenerator::destructEntity(WorldStorage*, EntityPtr const& entity) {
  if (entity->isSlave())
    throw StarException("Cannot destruct slave entity in WorldStorage, something has gone wrong!");
  if (auto tileEntity = as<TileEntity>(entity))
    m_worldServer->updateTileEntityTiles(tileEntity, true, false);
  entity->uninit();
}

bool WorldGenerator::entityKeepAlive(WorldStorage*, EntityPtr const& entity) const {
  return entity->isSlave() || (entity->isMaster() && entity->keepAlive());
}

bool WorldGenerator::entityPersistent(WorldStorage*, EntityPtr const& entity) const {
  return entity->isMaster() && entity->persistent();
}

RpcPromise<Vec2I> WorldGenerator::enqueuePlacement(List<BiomeItemDistribution> distributions, Maybe<DungeonId> id) {
  auto profile = m_worldServer->explorationProfile();
  bool measure = profile && profile->regionalDetailsEnabled();
  WorldGenerationJsonSnapshotPtr json;
  {
    ExplorationProfile::Scope sizing(measure ? profile : nullptr, "generation.memory.distributions.jsonSizing");
    json = captureBiomeDistributionGenerationJson(worldGenerationMemoryLedger(),
        distributions.data(), distributions.size(), measure);
  }
  WorldGenerationSnapshotCache<BiomeItemDistribution, List<BiomeItemDistribution>> input(
      worldGenerationMemoryLedger(), std::move(distributions), DistributionBackingSizer{}, json);
  auto promise = RpcPromise<Vec2I>::createPair();
  m_queuedPlacements.append(QueuedPlacement {
    std::move(input),
    id,
    promise.second,
  });
  if (json) {
    profile->maximum("generation.memory.distributions.jsonModelVersion", WorldGenerationSizeEstimate::DistributionJsonModelVersion);
    profile->count("generation.memory.distributions.jsonCaptures");
    profile->count("generation.memory.distributions.jsonRoots", json->roots.size());
    profile->count("generation.memory.distributions.jsonVisitedValues", json->visitedValues);
    profile->count("generation.memory.distributions.jsonObjectKeys", json->sizedObjectKeys);
    profile->count("generation.memory.distributions.jsonOmittedObjects", json->omittedObjects);
    if (!json->rootsComplete) profile->count("generation.memory.distributions.jsonRootCollectionIncomplete");
    if (!json->complete) profile->count("generation.memory.distributions.jsonIncomplete");
  }
  return promise.first;
}

List<WorldGenerator::QueuedMicroDungeonPlacementSnapshot> WorldGenerator::queuedPlacementSnapshot() {
  List<QueuedMicroDungeonPlacementSnapshot> result;
  result.reserve(m_queuedPlacements.entries().size());
  auto profile = m_worldServer->explorationProfile();
  m_queuedPlacements.prepareSnapshots([&](WorldGenerationPlacementId id, QueuedPlacement& placement) {
    bool first = !placement.distributions.frozen();
    ExplorationProfile::Scope timing(first ? profile : nullptr, "generation.memory.distributions.freeze");
    auto distributions = placement.distributions.freeze(DistributionBackingSizer{});
    result.append({distributions, id});
    if (profile) {
      profile->count("generation.memory.distributions.sharedSnapshots");
      profile->maximum("generation.memory.distributions.modelVersion", 3);
      if (first) {
        profile->count("generation.memory.distributions.frozenBundles");
        profile->count("generation.memory.distributions.items", distributions->values().size());
        profile->count("generation.memory.distributions.opaqueItems", distributions->opaqueItems());
        if (!distributions->estimateComplete())
          profile->count("generation.memory.distributions.incomplete");
      }
    }
  });
  return result;
}

void WorldGenerator::replaceBiomeBlocks(ServerTile* tile, WorldTemplatePtr const& worldTemplate) {
  auto materialDatabase = Root::singleton().materialDatabase();
  MaterialId oldForeground = tile->foreground;

  if (auto blockBiome = worldTemplate->biome(tile->blockBiomeIndex)) {
    if (tile->foreground == BiomeMaterialId) {
      tile->foreground = blockBiome->mainBlock;
      tile->foregroundHueShift = worldTemplate->biomeMaterialHueShift(tile->blockBiomeIndex, tile->foreground);
    } else if ((tile->foreground >= Biome1MaterialId) && (tile->foreground <= Biome5MaterialId)) {
      auto& subblocks = blockBiome->subBlocks;
      if (subblocks.size())
        tile->foreground = subblocks[(tile->foreground - Biome1MaterialId) % subblocks.size()];
      else
        tile->foreground = blockBiome->mainBlock;
      tile->foregroundHueShift = worldTemplate->biomeMaterialHueShift(tile->blockBiomeIndex, tile->foreground);
    }

    if (tile->background == BiomeMaterialId) {
      tile->background = blockBiome->mainBlock;
      tile->backgroundHueShift =
          worldTemplate->biomeMaterialHueShift(tile->blockBiomeIndex, tile->background);
    } else if ((tile->background >= Biome1MaterialId) && (tile->background <= Biome5MaterialId)) {
      auto& subblocks = blockBiome->subBlocks;
      if (subblocks.size())
        tile->background = subblocks[(tile->background - Biome1MaterialId) % subblocks.size()];
      else
        tile->background = blockBiome->mainBlock;
      tile->backgroundHueShift = worldTemplate->biomeMaterialHueShift(tile->blockBiomeIndex, tile->background);
    }
  } else {
    if (isBiomeMaterial(tile->foreground)) {
      tile->foreground = EmptyMaterialId;
      tile->foregroundHueShift = 0;
    }
    if (isBiomeMod(tile->foregroundMod)) {
      tile->foregroundMod = NoModId;
      tile->foregroundModHueShift = 0;
    }
    if (isBiomeMaterial(tile->background)) {
      tile->background = EmptyMaterialId;
      tile->backgroundHueShift = 0;
    }
    if (isBiomeMod(tile->backgroundMod)) {
      tile->backgroundMod = NoModId;
      tile->backgroundModHueShift = 0;
    }
  }

  tile->updateCollision(biomeForegroundCollision(materialDatabase, oldForeground, tile->foreground, tile->collision));
}

void WorldGenerator::prepareTiles(WorldStorage* worldStorage, ServerTileSectorArray::Sector const& sector) {
  auto materialDatabase = Root::singleton().materialDatabase();
  auto planet = m_worldServer->worldTemplate();
  auto tileArray = worldStorage->tileArray();
  RectI sectorRegion = tileArray->sectorRegion(sector);
  auto tiles = tileArray->sectorArray(sector);
  starAssert(tiles);
  prepareBaseTileArray(planet, materialDatabase, sectorRegion, *tiles);
}

SectorGenerationResult WorldGenerator::prepareTilesAsync(WorldStorage* worldStorage,
    ServerTileSectorArray::Sector const& sector, bool allowAsync) {
  STAR_TRACE_ZONE("Prepare tiles async");
  double now = Time::monotonicTime();
  auto profile = m_worldServer->explorationProfile();
  if (profile && allowAsync) {
    profile->count("generation.baseTiles.pendingDepthSamples");
    profile->count("generation.baseTiles.pendingDepthTotal", m_pendingBaseTiles.size());
    if (now - m_lastPoolProfileTime >= 1.0) {
      auto state = worldSectorWorkerPool().diagnosticState();
      profile->count("generation.baseTiles.poolSamples");
      profile->count("generation.baseTiles.poolWorkersTotal", state.workers);
      profile->count("generation.baseTiles.poolActiveTotal", state.active);
      profile->count("generation.baseTiles.poolQueuedTotal", state.queued);
      m_lastPoolProfileTime = now;
    }
  }
  auto pending = m_pendingBaseTiles.ptr(sector);
  if (pending) {
    Maybe<double> readyAt;
    if (auto ready = m_readyBaseTiles.ptr(sector)) {
      if (ready->task == pending->task)
        readyAt = ready->readyAt;
    }
    if (allowAsync && !pending->promise->done()) {
      if (profile) {
        profile->count("generation.baseTiles.pendingPolls");
        profile->record("generation.baseTiles.pendingAge", now - pending->scheduledAt);
      }
      return {false, {}};
    }

    PreparedBaseTiles result;
    try {
      result = std::move(pending->promise->get());
    } catch (...) {
      retireBaseTileTask(pending->task, WorldGenerationTaskOutcome::Failed);
      m_readyBaseTiles.remove(sector);
      m_pendingBaseTiles.remove(sector);
      throw;
    }
    bool taskCurrent = m_generationTasks->contains(pending->task) && pending->task->valid()
        && pending->task->identity.worldEpoch == m_worldServer->instanceEpoch();
    bool tilesCurrent = taskCurrent && pending->sourceTiles && static_cast<ServerTileSectorArray const&>(*worldStorage->tileArray()).sectorArray(sector) == pending->sourceTiles;
    bool revisionCurrent = worldStorage->tileArray()->sectorRevision(sector) == pending->identity.tileRevision;
    bool templateCurrent = m_worldServer->worldTemplate().get() == pending->sourceTemplate;
    bool templateRevisionCurrent = m_worldServer->worldTemplate()->generationRevision() == pending->identity.templateRevision;
    bool productCurrent = pending->identity.matches(result.identity) && pending->identity.task == pending->task->identity
        && pending->identity.worldSize == worldStorage->tileArray()->size()
        && pending->identity.tileRegion == worldStorage->tileArray()->sectorRegion(sector);
    bool snapshotStillCurrent = tilesCurrent && revisionCurrent && templateCurrent && templateRevisionCurrent && productCurrent;
    if (profile) {
      auto revisions = worldStorage->tileArray()->takeRevisionTracking(sector);
      profile->count("generation.baseTiles.resultsReady");
      profile->record("generation.baseTiles.queueDelay", result.queueSeconds);
      profile->record("generation.baseTiles.commitDelay", Time::monotonicTime() - result.completedAt);
      profile->record("generation.baseTiles.resultAge", Time::monotonicTime() - pending->scheduledAt);
      if (!tilesCurrent)
        profile->count("generation.baseTiles.staleTiles");
      if (!revisionCurrent)
        profile->count("generation.baseTiles.staleRevision");
      if (!templateCurrent)
        profile->count("generation.baseTiles.staleTemplate");
      if (!templateRevisionCurrent)
        profile->count("generation.baseTiles.staleTemplateRevision");
      if (!productCurrent)
        profile->count("generation.baseTiles.staleProductIdentity");
      if (!snapshotStillCurrent) {
        auto currentRevision = worldStorage->tileArray()->sectorRevision(sector);
        profile->recordBaseTileOutcome(Vec2I((int)sector[0], (int)sector[1]), true,
            currentRevision - pending->identity.tileRevision,
            revisionReasonJson(revisions, profile, true), now - pending->scheduledAt);
      }
    }
    if (!snapshotStillCurrent) {
      retireBaseTileTask(pending->task, pending->task->valid()
          ? WorldGenerationTaskOutcome::Stale : WorldGenerationTaskOutcome::Cancelled);
      m_readyBaseTiles.remove(sector);
      m_pendingBaseTiles.remove(sector);
      if (profile) {
        profile->count("generation.baseTiles.staleResults");
        if (readyAt)
          profile->count("generation.readyResults.stale");
      }
      // A synchronous caller still needs BaseTiles from a worker when the
      // pool has one. Recalculating here would put that work back on the
      // thread that asked.
      if (!allowAsync)
        return prepareTilesAsync(worldStorage, sector, false);
      return prepareTilesAsync(worldStorage, sector, true);
    }
    auto tileArray = worldStorage->tileArray();
    tileArray->loadSector(sector, std::move(result.tiles->value));
    auto collisionRegion = tileArray->sectorRegion(sector).padded(CollisionGenerator::BlockInfluenceRadius);
    for (int x = collisionRegion.xMin(); x < collisionRegion.xMax(); ++x) {
      for (int y = collisionRegion.yMin(); y < collisionRegion.yMax(); ++y)
        tileArray->modifyCollisionCache({x, y}, [](bool& dirty, auto&) { dirty = true; });
    }
    if (profile) {
      profile->count("generation.baseTiles.resultsApplied");
      if (readyAt) {
        profile->count("generation.readyResults.committed");
        profile->record("generation.readyResults.commitDelay", Time::monotonicTime() - *readyAt);
      }
    }
    retireBaseTileTask(pending->task, WorldGenerationTaskOutcome::Committed);
    m_readyBaseTiles.remove(sector);
    m_pendingBaseTiles.remove(sector);
    return {true, result.elapsedSeconds};
  }

  auto tileArray = worldStorage->tileArray();
  if (worldStorage->sectorLoadLevel(sector) < SectorLoadLevel::Tiles
      || !static_cast<ServerTileSectorArray const&>(*tileArray).sectorArray(sector)) {
    if (profile)
      profile->count("generation.baseTiles.tilesUnavailable");
    return {false, {}};
  }

  auto& workerPool = worldSectorWorkerPool();
  if (workerPool.getWorkerCount() == 0) {
    prepareTiles(worldStorage, sector);
    return {true, {}};
  }

  auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
  bool baseTilesDeliveryCapacityPreview = threading.getBool("generationBaseTilesDeliveryCapacityPreview", false);
  unsigned baseTilesPendingMultiplier = baseTilesDeliveryCapacityPreview
      ? clamp<unsigned>(threading.getUInt("generationBaseTilesPendingMultiplier", 4), 2, 4)
      : 2;
  size_t pendingLimit = workerPool.getWorkerCount() * baseTilesPendingMultiplier;
  if (profile)
    profile->maximum("generation.baseTiles.pendingLimit", pendingLimit);
  if (m_pendingBaseTiles.size() >= pendingLimit) {
    // WorldStorage drains ready BaseTiles before requesting new work. Retain
    // completed results rather than evicting a neighbor needed by the queue.
    // WorldGenerationTasks bounds retained arrays, bytes and task identities.
    if (profile)
      profile->count("generation.baseTiles.admissionDeferred");
    if (!allowAsync)
      return prepareTilesSyncOnWorker(worldStorage, sector);
    return {false, {}};
  }

  auto maximumBytes = worldGenerationSnapshotBytes(pendingLimit,
      9 * WorldSectorSize * WorldSectorSize * sizeof(ServerTile));
  if (!maximumBytes) {
    if (!allowAsync)
      return prepareTilesSyncOnWorker(worldStorage, sector);
    return {false, {}};
  }
  if (!m_generationTasks) {
    m_generationTasks = make_unique<WorldGenerationTasks>(m_worldServer->instanceEpoch(),
        WorldRegionPartition(WorldGeometry(tileArray->size())), pendingLimit, *maximumBytes);
  }
  WorldGenerationTaskPreparation preparation(*m_generationTasks, Vec2U(sector),
      WorldGenerationTaskStage::BaseTiles, sizeof(ServerTileSectorArray::Array));
  auto task = preparation.task();
    if (!task) {
      if (profile)
        profile->count("generation.tasks.admissionDeferred");
      if (!allowAsync)
        return prepareTilesSyncOnWorker(worldStorage, sector);
      return {false, {}};
    }
    if (profile) {
      profile->count("generation.tasks.reserved");
      profile->recordGenerationTask(task->identity, "reserved", task->reservedBytes);
    }
  // The reservation outlives every private input declared below, so failed
  // preparation destroys its copies before reclaiming the unsubmitted bytes.
  auto sourceTiles = static_cast<ServerTileSectorArray const&>(*tileArray).sectorArray(sector);
  auto sourceTileRevision = tileArray->sectorRevision(sector);
  // BaseTiles mutates its private input in place and returns that same array.
  // Reserve it once, together with a potential worker-template replacement,
  // before copying anything. Old worker cache entries remain charged as overlap.
  auto memoryLedger = worldGenerationMemoryLedger().withDemand(WorldGenerationMemoryDemand::Visible);
  auto memory = memoryLedger.reserveBatch(std::array<WorldGenerationMemoryRequest, 2>{{
      {WorldGenerationMemoryClass::BaseTilesArray, sizeof(ServerTileSectorArray::Array)},
      {WorldGenerationMemoryClass::WorkerTemplateEstimate, sizeof(WorldTemplate)}}});
  if (!memory) {
    if (profile)
      profile->count("generation.memory.process.admissionDeferred");
    if (!allowAsync)
      return prepareTilesSyncOnWorker(worldStorage, sector);
    return {false, {}};
  }
  auto tilesHolder = std::make_shared<WorldGenerationTrackedResource<ServerTileSectorArray::ArrayPtr>>(std::move((*memory)[0]));
  tilesHolder->value = tileArray->copySector(sector);
  starAssert(sourceTiles);
  if (!tilesHolder->value)
    return {false, {}};
  auto sectorRegion = tileArray->sectorRegion(sector);
  auto planet = m_worldServer->worldTemplate();
  auto templateRevision = planet->generationRevision();
  WorldGenerationBaseTilesIdentity identity{task->identity, sourceTileRevision, templateRevision, tileArray->size(), sectorRegion};
  auto templateStore = templateStoreSnapshot(m_baseTileTemplateCache, planet, templateRevision);
  auto materialDatabase = Root::singleton().materialDatabase();
  double scheduledAt = profile ? Time::monotonicTime() : now;
  try {
    // Allocate the owner record before dispatch: a map allocation after the
    // pool accepted the producer must not orphan its promise/reservation.
    auto& pendingRecord = m_pendingBaseTiles[sector];
    WorldGenerationSizeEstimate metadata;
    metadata.add(sizeof(PendingBaseTiles));
    pendingRecord = PendingBaseTiles{trackMemoryEstimate(WorldGenerationMemoryClass::SnapshotMetadataEstimate, metadata),
        task, sourceTiles, planet.get(), identity, scheduledAt, {}};
    if (profile)
      tileArray->beginRevisionTracking(sector);
    auto promise = workerPool.addProducer<PreparedBaseTiles>(
      [task, planet, templateRevision, templateStore, materialDatabase, sectorRegion, tilesHolder, identity, scheduledAt,
          memoryLedger, workerMemory = std::move((*memory)[1]), counter = &m_baseTilesOnWorkers]() mutable {
        if (!task->start())
          throw StarException("Generation task started more than once");
        try {
          STAR_TRACE_ZONE("Base tiles worker");
          double start = Time::monotonicTime();
          // Invalidation keeps the reservation until this producer exits. A
          // queued task unloaded in the meantime need not calculate terrain.
          if (task->valid()) {
            auto workerPlanet = workerWorldTemplate(planet, templateRevision, templateStore, memoryLedger, std::move(workerMemory));
            prepareBaseTileArray(workerPlanet.value(), materialDatabase, sectorRegion, *tilesHolder->value);
            counter->fetch_add(1, std::memory_order_relaxed);
          }
          double completedAt = Time::monotonicTime();
          PreparedBaseTiles result{tilesHolder, identity, completedAt - start, start - scheduledAt, completedAt};
          if (!task->ready())
            throw StarException("Generation task completed in an invalid state");
          return result;
        } catch (...) {
          task->fail();
          throw;
        }
      });
    preparation.handoff();
    // The optional is empty; emplacement only moves a shared promise handle.
    static_assert(std::is_nothrow_move_constructible<WorkerPoolPromise<PreparedBaseTiles>>::value,
        "Generation promise handoff must not allocate or throw");
    pendingRecord.promise.emplace(std::move(promise));
  } catch (...) {
    if (preparation.task()) {
      m_pendingBaseTiles.remove(sector);
      if (profile)
        tileArray->takeRevisionTracking(sector);
    }
    // Unsubmitted inputs unwind before the preparation guard rolls back.
    // Once handed off, only normal promise completion/drain may retire it.
    throw;
  }
  if (profile)
    profile->count("generation.baseTiles.scheduled");
  // activateSector asks with allowAsync false and must return a prepared
  // sector. The calculation still runs on the worker; this thread only waits
  // and installs the tiles.
  if (!allowAsync)
    return prepareTilesAsync(worldStorage, sector, false);
  return {false, {}};
}

SectorGenerationResult WorldGenerator::prepareTilesSyncOnWorker(WorldStorage* worldStorage,
    ServerTileSectorArray::Sector const& sector) {
  auto tileArray = worldStorage->tileArray();
  auto copied = tileArray->copySector(sector);
  if (!copied)
    return {false, {}};
  auto holder = make_shared<ServerTileSectorArray::ArrayPtr>(std::move(copied));
  auto planet = m_worldServer->worldTemplate();
  auto templateRevision = planet->generationRevision();
  auto templateStore = templateStoreSnapshot(m_baseTileTemplateCache, planet, templateRevision);
  auto materialDatabase = Root::singleton().materialDatabase();
  auto sectorRegion = tileArray->sectorRegion(sector);
  auto counter = &m_baseTilesOnWorkers;
  auto promise = worldSectorWorkerPool().addProducer<shared_ptr<ServerTileSectorArray::ArrayPtr>>(
      [holder, planet, templateRevision, templateStore, materialDatabase, sectorRegion, counter]() {
        auto workerPlanet = workerWorldTemplate(planet, templateRevision, templateStore, worldGenerationMemoryLedger());
        prepareBaseTileArray(workerPlanet.value(), materialDatabase, sectorRegion, **holder);
        counter->fetch_add(1, std::memory_order_relaxed);
        return holder;
      });
  auto prepared = promise.get();
  tileArray->loadSector(sector, std::move(*prepared));
  auto collisionRegion = tileArray->sectorRegion(sector).padded(CollisionGenerator::BlockInfluenceRadius);
  for (int x = collisionRegion.xMin(); x < collisionRegion.xMax(); ++x) {
    for (int y = collisionRegion.yMin(); y < collisionRegion.yMax(); ++y)
      tileArray->modifyCollisionCache({x, y}, [](bool& dirty, auto&) { dirty = true; });
  }
  return {true, {}};
}

SectorGenerationResult WorldGenerator::generateMicroDungeons(WorldStorage* worldStorage,
    ServerTileSectorArray::Sector const& sector, bool allowAsync) {
  STAR_TRACE_ZONE("Microdungeon placements");
  auto profile = m_worldServer->explorationProfile();
  auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
  bool planPreview = threading.getBool("microDungeonPlanPreview", false);
  bool workerPreview = threading.getBool("microDungeonPlanningWorkerPreview", false);
  // Preview off already owns generation on the world thread. With workers,
  // planning leaves that thread even when the two planning previews are off.
  // Applying the plan still writes tiles and entities on the owner.
  bool previewOffWorkers = !worldStorage->logicalWindowPreviewEnabled()
      && worldSectorWorkerPool().getWorkerCount() > 0;
  double now = Time::monotonicTime();
  if (profile && workerPreview && allowAsync) {
    profile->count("generation.microDungeonPlan.pendingDepthSamples");
    profile->count("generation.microDungeonPlan.pendingDepthTotal", m_pendingMicroDungeonPlans.size());
  }

  if (auto pending = m_pendingMicroDungeonPlans.ptr(sector)) {
    if (allowAsync && !pending->promise->done()) {
      if (profile) {
        profile->count("generation.microDungeonPlan.pendingPolls");
        profile->record("generation.microDungeonPlan.pendingAge", now - pending->scheduledAt);
      }
      return {false, {}};
    }
    PreparedMicroDungeonPlan const* preparedResult = nullptr;
    try {
      preparedResult = &pending->promise->get();
    } catch (...) {
      retireBaseTileTask(pending->task, WorldGenerationTaskOutcome::Failed);
      m_pendingMicroDungeonPlans.remove(sector);
      m_readyMicroDungeonPlans.remove(sector);
      throw;
    }
    bool current = m_generationTasks->contains(pending->task) && pending->task->valid()
        && pending->task->identity.worldEpoch == m_worldServer->instanceEpoch()
        && m_worldServer->worldTemplate().get() == pending->sourceTemplate
        && m_worldServer->worldTemplate()->generationRevision() == pending->sourceTemplateRevision;
    {
      ExplorationProfile::Scope timing(profile, "generation.microDungeonPlan.apply.revalidate");
      for (auto const& revision : pending->sourceSectorRevisions)
        current = current && worldStorage->tileArray()->sectorRevision(revision.first) == revision.second;
    }
    if (!current) {
      bool dependencyPrepared = pending->dependencyPrepared;
      retireBaseTileTask(pending->task, pending->task->valid()
          ? WorldGenerationTaskOutcome::Stale : WorldGenerationTaskOutcome::Cancelled);
      m_pendingMicroDungeonPlans.remove(sector);
      m_readyMicroDungeonPlans.remove(sector);
      if (auto factory = m_pendingMicroDungeonFactories.ptr(sector)) {
        if (factory->promise) {
          try {
            factory->promise->get();
          } catch (...) {}
        }
        m_pendingMicroDungeonFactories.remove(sector);
      }
      if (profile) {
        profile->count("generation.microDungeonPlan.staleResults");
        if (dependencyPrepared)
          profile->count("generation.preparationFeeder.microDungeonPlanStale");
        profile->count("generation.microDungeonPlan.retry");
      }
      // activateSector asks with allowAsync false and must return a complete
      // sector. A stale plan is calculated again on a worker.
      return generateMicroDungeons(worldStorage, sector, allowAsync);
    }
    // A definition can take a long first load but requires no world mutation.
    // Keep this owner-thread-only preview separate from applying the plan so a
    // selected visible plan can warm its bounded list before the commit pass.
    // The time limit controls admission between definitions; an individual
    // asset read remains non-preemptible and is recorded as an overrun.
    auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
    bool definitionPrewarmPreview = allowAsync && planPreview && workerPreview
        && threading.getBool("generationMicroDungeonDefinitionPrewarmPreview", false);
    if (definitionPrewarmPreview && !pending->definitionsPrewarmed) {
      // Empty plans have no definition to materialize. Applying them now
      // avoids adding an otherwise useless owner-thread round trip.
      if (preparedResult->plans.empty()) {
        pending->definitionsPrewarmed = true;
        if (profile)
          profile->count("generation.microDungeonDefinitionPrewarm.skippedEmptyPlans");
      } else {
        unsigned prewarmMilliseconds = clamp<unsigned>(
            threading.getUInt("generationMicroDungeonDefinitionPrewarmMilliseconds", 1), 1, 8);
        unsigned prewarmCandidateLimit = clamp<unsigned>(
            threading.getUInt("generationMicroDungeonDefinitionPrewarmCandidateLimit", 1), 1, 8);
        double deadline = Time::monotonicTime() + prewarmMilliseconds / 1000.0;
        unsigned warmed = 0;
        if (profile)
          profile->count("generation.microDungeonDefinitionPrewarm.passes");
        while (pending->definitionPrewarmNextPlan < preparedResult->plans.size()
            && warmed < prewarmCandidateLimit && Time::monotonicTime() < deadline) {
          auto const& plan = preparedResult->plans[pending->definitionPrewarmNextPlan++];
          DungeonDefinitionLoadTiming definitionTiming;
          double started = Time::monotonicTime();
          Root::singleton().dungeonDefinitions()->get(plan.dungeonName->value(), &definitionTiming);
          double elapsed = Time::monotonicTime() - started;
          if (profile) {
            profile->count("generation.microDungeonDefinitionPrewarm.attempted");
            profile->count(definitionTiming.cacheHit
                ? "generation.microDungeonDefinitionPrewarm.cacheHits"
                : "generation.microDungeonDefinitionPrewarm.cacheMisses");
            if (definitionTiming.cacheEvicted)
              profile->count("generation.microDungeonDefinitionPrewarm.evictions");
            profile->record("generation.microDungeonDefinitionPrewarm.definition", elapsed);
            if (Time::monotonicTime() >= deadline)
              profile->count("generation.microDungeonDefinitionPrewarm.deadlineReached");
          }
          ++warmed;
        }
        pending->definitionsPrewarmed = pending->definitionPrewarmNextPlan >= preparedResult->plans.size();
        if (profile && !pending->definitionsPrewarmed)
          profile->count("generation.microDungeonDefinitionPrewarm.deferred");
        return {false, {}};
      }
    }
    // Keep the ready payload alive through owner callbacks without copying
    // its vectors/strings or destructively consuming it before apply succeeds.
    auto resultOwner = *pending->promise;
    auto const& result = resultOwner.get();
    auto task = pending->task;
    bool dependencyPrepared = pending->dependencyPrepared;
    if (profile && !result.memoryEstimateComplete)
      profile->count("generation.memory.estimates.planIncomplete");
    if (profile && result.memoryEstimateSeconds > 0)
      profile->record("generation.memory.estimates.planSizing", result.memoryEstimateSeconds);
    // The factory runs on a snapshot. The live world receives the finished
    // tiles, including when the preview is off and the worker pool is empty.
    {
      List<MicroDungeonPlan> plans;
      for (auto const& plan : result.plans)
        plans.append(plan);
      bool allowFactoryAsync = allowAsync && !worldStorage->logicalWindowPreviewEnabled()
          && worldSectorWorkerPool().getWorkerCount() > 0;
      auto applied = applyMicroDungeonFactoriesAsync(worldStorage, sector, std::move(plans), allowFactoryAsync, profile, planPreview);
      if (!applied.complete)
        return applied;
    }
    retireBaseTileTask(task, WorldGenerationTaskOutcome::Committed);
    m_pendingMicroDungeonPlans.remove(sector);
    Maybe<double> readyAt;
    if (auto ready = m_readyMicroDungeonPlans.ptr(sector))
      readyAt = ready->readyAt;
    m_readyMicroDungeonPlans.remove(sector);
    if (profile) {
      profile->count("generation.microDungeonPlan.resultsApplied");
      if (readyAt)
        profile->record("generation.microDungeonPlan.readyResultDelay", now - *readyAt);
      if (dependencyPrepared)
        profile->count("generation.preparationFeeder.microDungeonPlanCommitted");
      profile->record("generation.microDungeonPlan.queueDelay", result.queueSeconds);
    }
    return {true, result.elapsedSeconds};
  }

  auto& workerPool = worldSectorWorkerPool();
  if ((workerPreview || previewOffWorkers) && (allowAsync || previewOffWorkers) && workerPool.getWorkerCount() > 0) {
    size_t pendingLimit = workerPool.getWorkerCount() * 2;
    if (m_pendingMicroDungeonPlans.size() >= pendingLimit) {
      if (!allowAsync)
        return planAndApplyMicroDungeonsOnWorker(worldStorage, sector, profile, planPreview);
      return {false, {}};
    }
    auto tileArray = worldStorage->tileArray();
    RectI sectorTiles = tileArray->sectorRegion(sector);
    RectI tileHalo = sectorTiles.padded(WorldSectorSize - 1);
    auto haloSectors = tileArray->validSectorsFor(tileHalo);
    // Enumerate/check metadata without allocating the private tile buffers.
    for (auto const& haloSector : haloSectors) {
      if (!static_cast<ServerTileSectorArray const&>(*tileArray).sectorArray(haloSector))
        return {false, {}};
    }
    auto bytes = worldGenerationSnapshotBytes(haloSectors.size(), sizeof(ServerTileSectorArray::Array));
    bool baseTilesDeliveryCapacityPreview = threading.getBool("generationBaseTilesDeliveryCapacityPreview", false);
    unsigned baseTilesPendingMultiplier = baseTilesDeliveryCapacityPreview
        ? clamp<unsigned>(threading.getUInt("generationBaseTilesPendingMultiplier", 4), 2, 4)
        : 2;
    size_t taskPendingLimit = max(pendingLimit, workerPool.getWorkerCount() * (size_t)baseTilesPendingMultiplier);
    auto maximumBytes = worldGenerationSnapshotBytes(taskPendingLimit,
        9 * WorldSectorSize * WorldSectorSize * sizeof(ServerTile));
    if (!bytes || !maximumBytes) {
      if (!allowAsync)
        return planAndApplyMicroDungeonsOnWorker(worldStorage, sector, profile, planPreview);
      return {false, {}};
    }
    if (!m_generationTasks)
      m_generationTasks = make_unique<WorldGenerationTasks>(m_worldServer->instanceEpoch(),
          WorldRegionPartition(WorldGeometry(tileArray->size())), taskPendingLimit, *maximumBytes);
    WorldGenerationTaskPreparation preparation(*m_generationTasks, Vec2U(sector),
        WorldGenerationTaskStage::MicroDungeonPlan, *bytes);
    auto task = preparation.task();
    if (!task) {
      if (profile)
        profile->count("generation.tasks.admissionDeferred");
      if (!allowAsync)
        return planAndApplyMicroDungeonsOnWorker(worldStorage, sector, profile, planPreview);
      return {false, {}};
    }
    auto snapshotHolder = makeWorldGenerationTrackedResource<MicroDungeonPlanSnapshot>(
        worldGenerationMemoryLedger(), WorldGenerationMemoryClass::MicroDungeonHalo, *bytes);
    if (!snapshotHolder) {
      if (profile)
        profile->count("generation.memory.process.admissionDeferred");
      if (!allowAsync)
        return planAndApplyMicroDungeonsOnWorker(worldStorage, sector, profile, planPreview);
      return {false, {}};
    }
    auto templateSource = m_worldServer->worldTemplate();
    auto templateRevision = templateSource->generationRevision();
    auto templateStore = templateStoreSnapshot(m_microDungeonTemplateCache, templateSource, templateRevision);
    auto& snapshot = snapshotHolder->value;
    snapshot = MicroDungeonPlanSnapshot{{}, templateStore, templateRevision, sector,
        sectorTiles, tileHalo, {}, {}, {}};
    for (auto const& haloSector : haloSectors) {
      snapshot.sectorRevisions[haloSector] = tileArray->sectorRevision(haloSector);
      auto tiles = tileArray->copySector(haloSector);
      if (!tiles)
        return {false, {}};
      snapshot.haloTiles.append({haloSector, std::move(tiles)});
    }
    snapshot.queuedPlacements = queuedPlacementSnapshot();
    if (profile && profile->regionalDetailsEnabled()) {
      ExplorationProfile::Scope sizing(profile, "generation.memory.estimates.snapshotSizing");
      WorldGenerationSizeEstimate metadata;
      metadata.add(sizeof(MicroDungeonPlanSnapshot));
      metadata.add(snapshot.sectorRevisions.size(), sizeof(decltype(snapshot.sectorRevisions)::value_type));
      metadata.add(snapshot.haloTiles.capacity(), sizeof(decltype(snapshot.haloTiles)::value_type));
      metadata.add(snapshot.queuedPlacements.capacity(), sizeof(QueuedMicroDungeonPlacementSnapshot));
      // Distribution buffers/backing are retained once by their shared bundle.
      snapshot.metadataMemory = trackMemoryEstimate(WorldGenerationMemoryClass::SnapshotMetadataEstimate, metadata);
    }
    auto revisions = snapshot.sectorRevisions;
    WorldGenerationSizeEstimate pendingMetadata;
    pendingMetadata.add(sizeof(PendingMicroDungeonPlan));
    pendingMetadata.add(revisions.size(), sizeof(decltype(revisions)::value_type));
    auto pendingMemory = trackMemoryEstimate(WorldGenerationMemoryClass::SnapshotMetadataEstimate, pendingMetadata);
    bool measurePlan = profile && profile->regionalDetailsEnabled();
    auto planMemory = measurePlan
        ? trackMemoryEstimate(WorldGenerationMemoryClass::MicroDungeonPlanEstimate, {}) : nullptr;
    MicroDungeonPlanAllocator planAllocator(worldGenerationMemoryLedger(), WorldGenerationMemoryClass::MicroDungeonPlanBuffer);
    try {
      auto& pendingRecord = m_pendingMicroDungeonPlans[sector];
      pendingRecord = PendingMicroDungeonPlan{pendingMemory, task, std::move(revisions), templateSource.get(), templateRevision, now, {}};
      auto promise = workerPool.addProducer<PreparedMicroDungeonPlan>([task, templateSource, templateRevision, templateStore, snapshotHolder, planMemory, planAllocator, measurePlan, now,
          memoryLedger = worldGenerationMemoryLedger()]() mutable {
        if (!task->start())
          throw StarException("Generation task started more than once");
        try {
          double started = Time::monotonicTime();
          MicroDungeonPlans plans(planAllocator);
          if (task->valid()) {
            auto workerPlanet = workerWorldTemplate(templateSource, templateRevision, templateStore, memoryLedger);
            plans = planMicroDungeons(workerPlanet.value(), snapshotHolder->value, planAllocator, memoryLedger);
          }
          bool estimateComplete = true;
          double estimateSeconds = 0;
          if (measurePlan) {
            double sizingStarted = Time::monotonicTime();
            WorldGenerationSizeEstimate estimate;
            estimate.add(sizeof(PreparedMicroDungeonPlan));
            // Descriptor buffers and unique names already have their own tokens.
            estimateComplete = estimate.complete && planMemory && planMemory->resizeEstimate(estimate.bytes);
            estimateSeconds = Time::monotonicTime() - sizingStarted;
          }
          double completed = Time::monotonicTime();
          if (!task->ready())
            throw StarException("Generation task completed in an invalid state");
          return PreparedMicroDungeonPlan{planMemory, std::move(plans), completed - started,
              started - now, completed, estimateComplete, estimateSeconds};
        } catch (...) { task->fail(); throw; }
      });
      preparation.handoff();
      static_assert(std::is_nothrow_move_constructible<WorkerPoolPromise<PreparedMicroDungeonPlan>>::value,
          "Generation promise handoff must not allocate or throw");
      pendingRecord.promise.emplace(std::move(promise));
    } catch (...) {
      if (preparation.task())
        m_pendingMicroDungeonPlans.remove(sector);
      throw;
    }
    if (profile) {
      profile->count("generation.microDungeonPlan.scheduled");
      profile->count("generation.microDungeonPlan.snapshotBytes", *bytes);
      profile->recordGenerationTask(task->identity, "reserved", *bytes);
    }
    // A synchronous caller still needs the plan applied before it returns.
    // The wait is on the worker; applying the plan stays on this thread.
    if (!allowAsync)
      return generateMicroDungeons(worldStorage, sector, false);
    return {false, {}};
  }

  auto facade = make_shared<DungeonGeneratorWorld>(m_worldServer, false);
  ExplorationProfile::Scope phase(profile, "generation.microDungeonPlan.collect");

  auto templateSource = m_worldServer->worldTemplate();
  auto templateRevision = templateSource->generationRevision();
  auto templateStore = templateStoreSnapshot(m_microDungeonTemplateCache, templateSource, templateRevision);
  auto tileArray = worldStorage->tileArray();
  RectI sectorTiles = tileArray->sectorRegion(sector);
  MicroDungeonPlanSnapshot snapshot{{}, templateStore, templateRevision, sector,
      sectorTiles, sectorTiles.padded(WorldSectorSize - 1), {}, {}, {}};
  // Planning does not inspect tiles yet, but the captured halo and revisions
  // establish the revalidation footprint required before moving it to a
  // worker. The worker will receive copied tiles only when a private dungeon
  // writer can consume them without touching the live world.
  for (auto const& haloSector : tileArray->validSectorsFor(snapshot.tileHalo))
    snapshot.sectorRevisions[haloSector] = tileArray->sectorRevision(haloSector);
  snapshot.queuedPlacements = queuedPlacementSnapshot();

  phase.next("generation.microDungeonPlan.describe");
  auto plans = planMicroDungeons(templateSource, snapshot,
      MicroDungeonPlanAllocator(worldGenerationMemoryLedger(), WorldGenerationMemoryClass::MicroDungeonPlanBuffer),
      worldGenerationMemoryLedger());

  if (profile && planPreview) {
    profile->count("generation.microDungeonPlan.candidates", plans.size());
    for (auto const& plan : plans) {
      if (plan.queuedPlacementId)
        profile->count("generation.microDungeonPlan.queuedCandidates");
    }
  }

  // The factory below is the live-world boundary. Keep it explicit in the
  // profile: selection above is value-only, while this phase can write tiles,
  // create entities and fulfil placement promises.
  phase.next("generation.microDungeonPlan.apply");
  List<MicroDungeonPlan> planList;
  for (auto const& plan : plans)
    planList.append(plan);
  auto applied = applyMicroDungeonFactoriesAsync(worldStorage, snapshot.sector, std::move(planList), false, profile, planPreview);
  if (!applied.complete)
    return applied;

  return {true, {}};
}

SectorGenerationResult WorldGenerator::planAndApplyMicroDungeonsOnWorker(WorldStorage* worldStorage,
    Sector const& sector, ExplorationProfile* profile, bool planPreview) {
  auto tileArray = worldStorage->tileArray();
  RectI sectorTiles = tileArray->sectorRegion(sector);
  RectI tileHalo = sectorTiles.padded(WorldSectorSize - 1);
  auto haloSectors = tileArray->validSectorsFor(tileHalo);
  for (auto const& haloSector : haloSectors) {
    if (!static_cast<ServerTileSectorArray const&>(*tileArray).sectorArray(haloSector))
      return {false, {}};
  }
  auto templateSource = m_worldServer->worldTemplate();
  auto templateRevision = templateSource->generationRevision();
  auto templateStore = templateStoreSnapshot(m_microDungeonTemplateCache, templateSource, templateRevision);
  auto snapshot = make_shared<MicroDungeonPlanSnapshot>();
  *snapshot = MicroDungeonPlanSnapshot{{}, templateStore, templateRevision, sector,
      sectorTiles, tileHalo, {}, {}, {}};
  for (auto const& haloSector : haloSectors) {
    snapshot->sectorRevisions[haloSector] = tileArray->sectorRevision(haloSector);
    auto tiles = tileArray->copySector(haloSector);
    if (!tiles)
      return {false, {}};
    snapshot->haloTiles.append({haloSector, std::move(tiles)});
  }
  snapshot->queuedPlacements = queuedPlacementSnapshot();
  MicroDungeonPlanAllocator planAllocator(worldGenerationMemoryLedger(), WorldGenerationMemoryClass::MicroDungeonPlanBuffer);
  auto promise = worldSectorWorkerPool().addProducer<MicroDungeonPlans>(
      [templateSource, templateRevision, templateStore, snapshot, planAllocator]() mutable {
        auto workerPlanet = workerWorldTemplate(templateSource, templateRevision, templateStore, worldGenerationMemoryLedger());
        return planMicroDungeons(workerPlanet.value(), *snapshot, planAllocator, worldGenerationMemoryLedger());
      });
  MicroDungeonPlans planned = promise.get();
  List<MicroDungeonPlan> plans;
  for (auto const& plan : planned)
    plans.append(plan);
  return applyMicroDungeonFactoriesAsync(worldStorage, sector, std::move(plans), false, profile, planPreview);
}

WorldGenerator::MicroDungeonPlans WorldGenerator::planMicroDungeons(WorldTemplatePtr const& templateSource,
    MicroDungeonPlanSnapshot const& snapshot, MicroDungeonPlanAllocator const& allocator,
    WorldGenerationMemoryLedger& ledger) {
  STAR_TRACE_ZONE("Microdungeon plan candidates");
  starAssert(templateSource);
  RectI bounds = snapshot.sectorTiles.padded(WorldSectorSize - 1);
  using Candidate = pair<BiomeItemPlacement, Maybe<WorldGenerationPlacementId>>;
  WorldGenerationPayloadBuffer<Candidate, CandidateBackingSizer> candidates(ledger, CandidateBackingSizer{});
  WorldGenerationTemporaryMemory temporaryMemory(ledger);
  using Potential = WorldTemplate::PotentialBiomeItems;
  using PotentialScope = WorldGenerationScopedTemporary<Potential, PotentialBiomeItemBackingSizer>;
  WorldGenerationScopedTemporary<List<BiomeItemPlacement>, BiomeItemListBackingSizer> validItems(
      temporaryMemory, WorldGenerationTemporarySlot::Output, {},
      [] { return List<BiomeItemPlacement>{}; }, BiomeItemListBackingSizer{});
  for (int x = snapshot.sectorTiles.xMin(); x < snapshot.sectorTiles.xMax(); ++x) {
    for (int y = snapshot.sectorTiles.yMin(); y < snapshot.sectorTiles.yMax(); ++y) {
      PotentialScope potential(temporaryMemory, WorldGenerationTemporarySlot::Ambient, {},
          [&] { return templateSource->potentialBiomeItemsAt(x, y); }, PotentialBiomeItemBackingSizer{});
      auto validate = [&](Potential&& input, List<BiomeItemPlacement>& output) {
        templateSource->validBiomeItemsInto(x, y, std::move(input), output);
      };
      validateWorldGenerationTemporaryCopy(temporaryMemory, potential, validItems, validate);
      for (auto const& placement : validItems.value())
        candidates.append(estimateBiomeItemGenerationBacking(placement.item), [&] {
          return Candidate{placement, {}};
        });
      validItems.mutate([](auto& values) { values.clear(); }); // Keep only scratch capacity.
      for (auto const& queued : snapshot.queuedPlacements) {
        PotentialScope queuedItems(temporaryMemory, WorldGenerationTemporarySlot::Queued, {},
            [] { return Potential{}; }, PotentialBiomeItemBackingSizer{});
        auto const& distributions = queued.distributions->values();
        queuedItems.mutate([&](Potential& values) {
          templateSource->addPotentialBiomeItemsFromArray(x, y, values,
              distributions.data(), distributions.size(), BiomePlacementArea::Surface);
          templateSource->addPotentialBiomeItemsFromArray(x, y, values,
              distributions.data(), distributions.size(), BiomePlacementArea::Underground);
        });
        validateWorldGenerationTemporaryCopy(temporaryMemory, queuedItems, validItems, validate);
        for (auto placement : validItems.value())
          candidates.append(estimateBiomeItemGenerationBacking(placement.item), [&] {
            return Candidate{std::move(placement), queued.queuedPlacementId};
          });
        validItems.mutate([](auto& values) { values.clear(); });
      }
    }
  }
  candidates.sort();
  MicroDungeonPlans plans(allocator);
  auto planCount = std::count_if(candidates.begin(), candidates.end(), [](Candidate const& candidate) {
    return candidate.first.item.is<MicroDungeonNames>();
  });
  plans.reserve(planCount);
  WorldGenerationNamePool names(ledger);
  for (auto const& candidate : candidates) {
    auto const& placement = candidate.first;
    if (!placement.item.is<MicroDungeonNames>())
      continue;
    auto seed = templateSource->seedFor(placement.position[0], placement.position[1]);
    auto const& dungeonName = staticRandomFrom(placement.item.get<MicroDungeonNames>(), seed);
    starAssert(!dungeonName.empty());
    plans.push_back(MicroDungeonPlan{bounds, placement.position, seed, names.intern(dungeonName), candidate.second});
  }
  return plans;
}

void WorldGenerator::applyMicroDungeonPlan(WorldStorage* worldStorage, MicroDungeonPlan const& plan,
    DungeonGeneratorWorldPtr const& facade, ExplorationProfile* profile, bool planPreview) {
  // A plan may outlive other plans' successful placements. Never resolve an
  // asynchronous descriptor through an index into a compacted container.
  if (plan.queuedPlacementId && !m_queuedPlacements.contains(*plan.queuedPlacementId))
    return;

  // This is the only live-world generation call in the microdungeon pipeline.
  // Planning above is value-only; all tiles, entities and promises remain in
  // the legacy owner-thread path below.
  ExplorationProfile::Scope factoryTiming(profile, "generation.microDungeonPlan.apply.factory");
  double factoryStarted = profile ? Time::monotonicTime() : 0.0;
  MicroDungeonFactory::GenerationTiming factoryDetails;
  auto generateResult = m_microDungeonFactory->generate(plan.bounds, plan.dungeonName->value(), plan.position,
      plan.seed, m_worldServer->threatLevel(), facade, false,
      profile && profile->regionalDetailsEnabled() ? &factoryDetails : nullptr);
  factoryTiming.stop();
  double factorySeconds = profile ? Time::monotonicTime() - factoryStarted : 0.0;
  if (profile) {
    if (profile->regionalDetailsEnabled()) {
      profile->count(factoryDetails.definitionCacheHit
          ? "generation.microDungeonDefinitionCache.hits"
          : "generation.microDungeonDefinitionCache.misses");
      if (factoryDetails.definitionCacheEvicted)
        profile->count("generation.microDungeonDefinitionCache.evictions");
      profile->maximum("generation.microDungeonDefinitionCache.entries", factoryDetails.definitionCacheEntries);
      profile->maximum("generation.microDungeonDefinitionCache.capacity", factoryDetails.definitionCacheCapacity);
    }
    Vec2I sector(-1, -1);
    if (auto planSector = worldStorage->sectorForPosition(plan.position))
      sector = Vec2I((int)(*planSector)[0], (int)(*planSector)[1]);
    profile->recordSlowMicroDungeonFactory(xxHash3(plan.dungeonName->value()), sector,
        generateResult ? generateResult->second.size() : 0, bool(generateResult), factorySeconds,
        factoryDetails.definitionSeconds, factoryDetails.definitionCacheLookupSeconds,
        factoryDetails.definitionPathResolveSeconds, factoryDetails.definitionReadAndBuildSeconds,
        factoryDetails.definitionAssetJsonSeconds, factoryDetails.definitionMetadataSeconds,
        factoryDetails.definitionTilesetSeconds, factoryDetails.definitionPartsSeconds,
        factoryDetails.definitionImagePartsSeconds, factoryDetails.definitionTmxPartsSeconds,
        factoryDetails.definitionImagePartCount, factoryDetails.definitionTmxPartCount,
        factoryDetails.definitionTmxAssetJsonSeconds, factoryDetails.definitionTmxMapSeconds,
        factoryDetails.definitionTmxTilesetsSeconds, factoryDetails.definitionTmxTileLayersSeconds,
        factoryDetails.definitionTmxObjectGroupsSeconds, factoryDetails.definitionTmxMapCount,
        factoryDetails.definitionTmxTileLayerCount, factoryDetails.definitionTmxObjectGroupCount,
        factoryDetails.definitionCacheMiss, factoryDetails.anchorSeconds, factoryDetails.collisionSeconds,
        factoryDetails.canPlaceSeconds, factoryDetails.buildSeconds, factoryDetails.placementAttempts,
        factoryDetails.boundsRejected, factoryDetails.collisionRejected, factoryDetails.placementRejected,
        factoryDetails.anchorFound);
  }
  if (!generateResult)
    return;
  publishMicroDungeonPlan(worldStorage, plan, true, generateResult->second, profile, planPreview);
}

void WorldGenerator::publishMicroDungeonPlan(WorldStorage* worldStorage, MicroDungeonPlan const& plan,
    bool generated, Set<Vec2I> const& footprint, ExplorationProfile* profile, bool planPreview) {
  if (!generated)
    return;

  if (profile && planPreview) {
    profile->count("generation.microDungeonPlan.accepted");
    profile->count("generation.microDungeonPlan.footprintTiles", footprint.size());
    HashSet<WorldStorage::Sector> footprintSectors;
    for (auto const& position : footprint) {
      if (auto affectedSector = worldStorage->sectorForPosition(position))
        footprintSectors.add(*affectedSector);
    }
    profile->record("generation.microDungeonPlan.footprintSectors", footprintSectors.size());
    if (footprintSectors.size() > 1)
      profile->count("generation.microDungeonPlan.crossSectorAccepted");
  }

  Maybe<DungeonId> dungeonId;
  ExplorationProfile::Scope publishTiming(profile, "generation.microDungeonPlan.apply.publish");
  if (plan.queuedPlacementId) {
    // Reacquire only after the factory returns: its facade can enqueue more
    // placements. No pointer/reference into the registry crosses that call.
    auto queued = m_queuedPlacements.take(*plan.queuedPlacementId);
    starAssert(queued);
    dungeonId = queued->dungeonId;
    queued->promise.fulfill(plan.position);
  }
  for (auto position : footprint) {
    if (ServerTile* tile = m_worldServer->modifyServerTile(position)) {
      replaceBiomeBlocks(tile, m_worldServer->worldTemplate());
      tile->dungeonId = dungeonId.value(tile->dungeonId);
    }
  }
  publishTiming.stop();
}

SectorGenerationResult WorldGenerator::applyMicroDungeonFactoriesAsync(WorldStorage* worldStorage,
    Sector const& sector, List<MicroDungeonPlan> plans, bool allowAsync, ExplorationProfile* profile, bool planPreview) {
  if (auto pending = m_pendingMicroDungeonFactories.ptr(sector)) {
    if (pending->cancelled) {
      if (pending->promise) {
        try {
          pending->promise->get();
        } catch (...) {}
      }
      m_pendingMicroDungeonFactories.remove(sector);
      return {false, {}};
    }
    if (allowAsync && pending->promise && !pending->promise->done())
      return {false, {}};
    shared_ptr<MicroDungeonFactoryProduct> product;
    try {
      product = pending->promise->get();
    } catch (...) {
      m_pendingMicroDungeonFactories.remove(sector);
      throw;
    }
    auto revisions = pending->revisions;
    m_pendingMicroDungeonFactories.remove(sector);
    bool current = product != nullptr;
    if (current) {
      for (auto const& revision : revisions) {
        if (worldStorage->tileArray()->sectorRevision(revision.first) != revision.second) {
          current = false;
          break;
        }
      }
    }
    if (!current) {
      if (!allowAsync)
        return applyMicroDungeonFactoriesAsync(worldStorage, sector, std::move(plans), false, profile, planPreview);
      return {false, {}};
    }
    auto facade = make_shared<DungeonGeneratorWorld>(m_worldServer, false);
    installMicroDungeonProduct(worldStorage, *facade, *product);
    size_t count = min(plans.size(), product->results.size());
    for (size_t i = 0; i < count; ++i)
      publishMicroDungeonPlan(worldStorage, plans[i], product->results[i].generated, product->results[i].footprint, profile, planPreview);
    return {true, {}};
  }

  if (plans.empty())
    return {true, {}};

  HashSet<WorldGenerationPlacementId> queuedIds;
  for (auto const& plan : plans) {
    if (plan.queuedPlacementId && m_queuedPlacements.contains(*plan.queuedPlacementId))
      queuedIds.add(*plan.queuedPlacementId);
  }
  auto templateSource = m_worldServer->worldTemplate();
  auto templateStore = templateStoreSnapshot(m_microDungeonTemplateCache, templateSource, templateSource->generationRevision());
  List<MicroDungeonFactoryPlan> factoryPlans;
  for (auto const& plan : plans) {
    MicroDungeonFactoryPlan factoryPlan;
    factoryPlan.bounds = plan.bounds;
    factoryPlan.position = plan.position;
    factoryPlan.seed = plan.seed;
    if (plan.dungeonName)
      factoryPlan.dungeonName = plan.dungeonName->value();
    factoryPlan.queuedPlacementId = plan.queuedPlacementId;
    factoryPlans.append(std::move(factoryPlan));
  }
  auto capture = make_shared<MicroDungeonFactoryCapture>(captureMicroDungeonFactory(
      m_worldServer, worldStorage, templateStore, std::move(factoryPlans), std::move(queuedIds)));
  if (worldSectorWorkerPool().getWorkerCount() == 0) {
    auto product = computeMicroDungeonFactories(*capture);
    bool current = product != nullptr;
    if (current) {
      for (auto const& revision : capture->revisions) {
        if (worldStorage->tileArray()->sectorRevision(revision.first) != revision.second) {
          current = false;
          break;
        }
      }
    }
    if (!current)
      return {false, {}};
    auto facade = make_shared<DungeonGeneratorWorld>(m_worldServer, false);
    installMicroDungeonProduct(worldStorage, *facade, *product);
    size_t count = min(plans.size(), product->results.size());
    for (size_t i = 0; i < count; ++i)
      publishMicroDungeonPlan(worldStorage, plans[i], product->results[i].generated, product->results[i].footprint, profile, planPreview);
    return {true, {}};
  }
  auto& pendingRecord = m_pendingMicroDungeonFactories[sector];
  pendingRecord.revisions = capture->revisions;
  pendingRecord.cancelled = false;
  auto counter = &m_microDungeonFactoriesOnWorkers;
  try {
    pendingRecord.promise.emplace(worldSectorWorkerPool().addProducer<shared_ptr<MicroDungeonFactoryProduct>>(
        [capture, counter]() {
          counter->fetch_add(1, std::memory_order_relaxed);
          return computeMicroDungeonFactories(*capture);
        }));
  } catch (...) {
    m_pendingMicroDungeonFactories.remove(sector);
    throw;
  }
  if (!allowAsync)
    return applyMicroDungeonFactoriesAsync(worldStorage, sector, std::move(plans), false, profile, planPreview);
  return {false, {}};
}

void WorldGenerator::generateCaveLiquid(WorldStorage* worldStorage, ServerTileSectorArray::Sector const& sector) {
  Set<Vec2I> openNodes = caveLiquidSeeds(worldStorage, sector);

  if (!openNodes.size())
    return;

  auto tileArray = worldStorage->tileArray();

  Vec2I dimensions(tileArray->size());

  auto wrapCoords = [=](Vec2I const& coord) -> Vec2I { return Vec2I{pmod<int>(coord[0], dimensions[0]), coord[1]}; };

  RectI sectorTiles = tileArray->sectorRegion(sector);
  RectI bounds = sectorTiles.padded(Vec2I(WorldSectorSize - 1, WorldSectorSize - 1));

  bounds.min()[1] = clamp<int>(bounds.min()[1], 0, dimensions[1] - 1);
  bounds.max()[1] = clamp<int>(bounds.max()[1], 0, dimensions[1] - 1);

  auto materialDatabase = Root::singleton().materialDatabase();

  auto samplePoint = sectorTiles.center();
  auto blockInfo = m_worldServer->worldTemplate()->blockInfo(samplePoint[0], samplePoint[1]);
  LiquidId fillLiquid = blockInfo.caveLiquid;
  bool fillMicrodungeons = blockInfo.fillMicrodungeons;
  bool encloseLiquids = blockInfo.encloseLiquids;

  Set<Vec2I> badNodes;

  for (int i = bounds.xMin(); i <= bounds.xMax(); i++) {
    badNodes.add({i, bounds.yMin()});
    badNodes.add({i, bounds.yMax()});
  }
  for (int i = bounds.yMin(); i <= bounds.yMax(); i++) {
    badNodes.add({bounds.xMin(), i});
    badNodes.add({bounds.xMax(), i});
  }

  Set<Vec2I> candidateNodes;

  auto propose = [&](Vec2I const& position) {
    if (!bounds.contains(position))
      return;
    if (candidateNodes.contains(position))
      return;
    if (badNodes.contains(position))
      return;
    auto tile = tileArray->tile(wrapCoords(position));
    starAssert(tile.foreground != NullMaterialId);
    if (tile.foreground != EmptyMaterialId) {
      // Not sure why this doesn't poison solid materials, but it does (occasionally) encounter that case
      if (!BlockCollisionSet.contains(materialDatabase->materialCollisionKind(tile.foreground)))
        badNodes.add(position);
      return;
    }
    if ((tile.dungeonId != NoDungeonId && (!fillMicrodungeons || tile.dungeonId != BiomeMicroDungeonId))
        || (!encloseLiquids && tile.background == EmptyMaterialId)
        || (tile.liquid.liquid != fillLiquid && tile.liquid.liquid != EmptyLiquidId)) {
      badNodes.add(position);
      return;
    }
    candidateNodes.add(position);
    openNodes.add(position);
  };

  while (openNodes.size()) {
    auto node = *openNodes.begin();
    openNodes.remove(node);
    propose(node + Vec2I(-1, 0));
    propose(node + Vec2I(1, 0));
    propose(node + Vec2I(0, -1));
  }

  Set<Vec2I> visitedNodes;

  auto poison = [&](Vec2I position) {
    if (!bounds.contains(position))
      return;
    if (visitedNodes.contains(position))
      return;
    visitedNodes.add(position);
    auto tile = tileArray->tile(wrapCoords(position));
    starAssert(tile.foreground != NullMaterialId);
    if (tile.foreground != EmptyMaterialId)
      return;
    badNodes.add(position);
  };

  while (badNodes.size()) {
    auto node = *badNodes.begin();
    badNodes.remove(node);
    candidateNodes.remove(node);
    poison(node + Vec2I(-1, 0));
    poison(node + Vec2I(1, 0));
    poison(node + Vec2I(0, 1)); // upwards, not downwards
  }

  Set<Vec2I> solidSurroundings(candidateNodes);

  auto solids = [&](Vec2I position) {
    auto tile = tileArray->tile(wrapCoords(position));
    starAssert(tile.foreground != NullMaterialId);
    if (tile.foreground != EmptyMaterialId)
      solidSurroundings.add(position);
  };

  for (auto position : candidateNodes) {
    solids(position + Vec2I(1, 0));
    solids(position + Vec2I(-1, 0));
    solids(position + Vec2I(0, 1));
    solids(position + Vec2I(0, -1));
  }

  MaterialId biomeBlock = m_worldServer->worldTemplate()->biome(tileArray->tile(samplePoint).blockBiomeIndex)->mainBlock;
  Map<Vec2I, float> drops = determineLiquidLevel(candidateNodes, solidSurroundings);
  for (auto iter = drops.begin(); iter != drops.end(); ++iter) {
    auto tile = tileArray->modifyTile(wrapCoords(iter->first));
    starAssert(tile);
    if (!tile)
      continue;
    if (iter->second)
      tile->liquid = LiquidStore::filled(fillLiquid, 1.0f, iter->second);
    if (encloseLiquids && tile->background == EmptyMaterialId)
      tile->background = biomeBlock;
  }
}

void WorldGenerator::prepareSector(WorldStorage* worldStorage, ServerTileSectorArray::Sector const& sector) {
  auto materialDatabase = Root::singleton().materialDatabase();
  auto planet = m_worldServer->worldTemplate();
  auto tileArray = worldStorage->tileArray();
  RectI sectorTiles = tileArray->sectorRegion(sector);

  for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
    for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y) {
      Vec2I position(x, y);
      ServerTile* tile = tileArray->modifyTile(position);
      starAssert(tile);
      if (!tile)
        continue;
      starAssert(tile->foreground != NullMaterialId);

      if (tile->liquid.source) {
        auto blockInfo = planet->blockInfo(position[0], position[1]);
        // make sure that ocean liquid never exists on tiles without empty
        // background (except in real dungeons)
        if (!isRealDungeon(tile->dungeonId) && tile->background != EmptyMaterialId)
          tile->liquid.source = false;
        // pressurize liquid under the ocean
        if (blockInfo.oceanLiquid != EmptyLiquidId && position[1] < blockInfo.oceanLiquidLevel) {
          float pressure = blockInfo.oceanLiquidLevel - position[1];
          tile->liquid.pressure = pressure;
        }
      }

      if (!isRealMaterial(tile->foreground))
        tile->foregroundColorVariant = DefaultMaterialColorVariant;
      if (!isRealMaterial(tile->background))
        tile->backgroundColorVariant = DefaultMaterialColorVariant;

      replaceBiomeBlocks(tile, m_worldServer->worldTemplate());
      placeBiomeGrass(worldStorage, tile, position);

      tile->updateCollision(biomeForegroundCollision(materialDatabase, tile->foreground, tile->foreground, tile->collision));
    }
  }

  placeSectorBiomeItems(worldStorage, sector);

  for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
    for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y) {
      if (auto* tile = worldStorage->tileArray()->modifyTile({x, y}))
        tile->collisionCacheDirty = true;
    }
  }
}

void WorldGenerator::placeSectorBiomeItems(WorldStorage* worldStorage, ServerTileSectorArray::Sector const& sector,
    WorldTemplatePtr samplingTemplate) {
  if (!samplingTemplate)
    samplingTemplate = m_worldServer->worldTemplate();
  auto tileArray = worldStorage->tileArray();
  RectI sectorTiles = tileArray->sectorRegion(sector);
  List<BiomeItemPlacement> placementQueue;
  for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
    for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y) {
      auto tile = tileArray->tile(Vec2I(x, y));
      if (tile.dungeonId == NoDungeonId) {
        auto potential = samplingTemplate->potentialBiomeItemsAt(x, y);
        for (auto const& placement : samplingTemplate->validBiomeItems(x, y, potential))
          placementQueue.append(placement);
      }
    }
  }

  sort(placementQueue);
  for (auto const& placement : placementQueue) {
    auto seed = samplingTemplate->seedFor(placement.position[0], placement.position[1]);
    if (placement.item.is<GrassVariant>()) {
      auto& grass = placement.item.get<GrassVariant>();
      placePlant(worldStorage, Root::singleton().plantDatabase()->createPlant(grass, seed), placement.position);
    } else if (placement.item.is<BushVariant>()) {
      auto& bush = placement.item.get<BushVariant>();
      placePlant(worldStorage, Root::singleton().plantDatabase()->createPlant(bush, seed), placement.position);
    } else if (placement.item.is<TreePair>()) {
      auto& treePair = placement.item.get<TreePair>();
      TreeVariant treeVariant;
      if (seed % 2 == 0)
        treeVariant = treePair.first;
      else
        treeVariant = treePair.second;

      placePlant(worldStorage, Root::singleton().plantDatabase()->createPlant(treeVariant, seed), placement.position);
    } else if (placement.item.is<ObjectPool>()) {
      auto& objectPool = placement.item.get<ObjectPool>();
      auto direction = seed % 2 ? Direction::Left : Direction::Right;
      auto objectPair = objectPool.select(seed);
      if (auto object = Root::singleton().objectDatabase()->createForPlacement(
              m_worldServer, objectPair.first, placement.position, direction, objectPair.second))
        m_worldServer->addEntity(object);
    } else if (placement.item.is<TreasureBoxSet>()) {
      auto& treasureBoxSet = placement.item.get<TreasureBoxSet>();
      auto direction = seed % 2 ? Direction::Left : Direction::Right;
      if (auto treasureContainer = Root::singleton().treasureDatabase()->createTreasureChest(
              m_worldServer, treasureBoxSet, placement.position, direction, seed))
        m_worldServer->addEntity(treasureContainer);
    }
  }
}

bool WorldGenerator::captureOwnerStageSnapshot(WorldStorage* worldStorage, LogicalGenerationSnapshot& snapshot) {
  auto tileArray = worldStorage->tileArray();
  if (!tileArray || !tileArray->sectorValid(snapshot.sector))
    return false;
  int halo = snapshot.stage == SectorGenerationLevel::Finalize ? 1 : (int)WorldSectorSize - 1;
  auto haloSectors = tileArray->validSectorsFor(tileArray->sectorRegion(snapshot.sector).padded(halo));
  for (auto const& haloSector : haloSectors) {
    if (!tileArray->sectorLoaded(haloSector))
      return false;
    auto copied = tileArray->copySector(haloSector);
    if (!copied)
      return false;
    snapshot.sectors[haloSector] = shared_ptr<ServerTileSectorArray::Array>(std::move(copied));
    snapshot.revisions[haloSector] = tileArray->sectorRevision(haloSector);
  }
  captureLogicalGenerationSnapshot(worldStorage, snapshot);
  return snapshot.sectors.contains(snapshot.sector);
}

SectorGenerationResult WorldGenerator::generateOwnerStageAsync(WorldStorage* worldStorage, Sector const& sector,
    SectorGenerationLevel stage, bool allowAsync) {
  auto profile = m_worldServer->explorationProfile();
  if (auto pending = m_pendingOwnerStages.ptr(sector)) {
    if (pending->cancelled) {
      if (!pending->promise || !pending->promise->done())
        return {false, {}};
      try {
        pending->promise->get();
      } catch (...) {}
      m_pendingOwnerStages.remove(sector);
      return {false, {}};
    }
    if (pending->stage != stage) {
      if (!pending->promise || !pending->promise->done())
        return {false, {}};
      try {
        pending->promise->get();
      } catch (...) {}
      m_pendingOwnerStages.remove(sector);
    } else {
      if (allowAsync && pending->promise && !pending->promise->done())
        return {false, {}};
      shared_ptr<LogicalGenerationResult> result;
      try {
        result = pending->promise->get();
      } catch (...) {
        m_pendingOwnerStages.remove(sector);
        throw;
      }
      if (!result)
        result = make_shared<LogicalGenerationResult>();
      LogicalGenerationSnapshot snapshot = pending->snapshot;
      m_pendingOwnerStages.remove(sector);
      bool current = result->ready && logicalTemplateCurrent(snapshot);
      if (current) {
        for (auto const& entry : snapshot.revisions.pairs()) {
          if (worldStorage->tileArray()->sectorRevision(entry.first) != entry.second) {
            current = false;
            break;
          }
        }
      }
      if (!current) {
        if (profile)
          profile->count("generation.ownerStage.staleResults");
        if (!allowAsync)
          return generateOwnerStageAsync(worldStorage, sector, stage, false);
        return {false, {}};
      }
      // Template copy stays off the commit. Entity placement and the tile
      // writes are the short install on this thread.
      prepareLogicalCommit(snapshot, *result);
      if (!commitLogicalGenerationStage(worldStorage, *result))
        return {false, {}};
      if (stage == SectorGenerationLevel::Finalize)
        m_worldServer->activateLiquidRegion(worldStorage->tileArray()->sectorRegion(sector));
      if (profile)
        profile->count(stage == SectorGenerationLevel::CaveLiquid
            ? "generation.caveLiquid.workerCommitted" : "generation.finalize.workerCommitted");
      return {true, {}};
    }
  }

  auto& workerPool = worldSectorWorkerPool();
  if (workerPool.getWorkerCount() == 0)
    return {false, {}};
  size_t pendingLimit = workerPool.getWorkerCount() * 2;
  if (m_pendingOwnerStages.size() >= pendingLimit && allowAsync)
    return {false, {}};

  LogicalGenerationSnapshot snapshot;
  snapshot.sector = sector;
  snapshot.stage = stage;
  if (!captureOwnerStageSnapshot(worldStorage, snapshot))
    return {false, {}};

  auto snapshotHolder = make_shared<LogicalGenerationSnapshot>(std::move(snapshot));
  auto& pendingRecord = m_pendingOwnerStages[sector];
  pendingRecord.snapshot = *snapshotHolder;
  pendingRecord.stage = stage;
  pendingRecord.scheduledAt = Time::monotonicTime();
  pendingRecord.cancelled = false;
  try {
    pendingRecord.promise.emplace(workerPool.addProducer<shared_ptr<LogicalGenerationResult>>(
        [this, snapshotHolder, counter = &m_ownerStagesOnWorkers]() {
          STAR_TRACE_ZONE("Owner generation stage worker");
          counter->fetch_add(1, std::memory_order_relaxed);
          return make_shared<LogicalGenerationResult>(prepareLogicalGenerationStage(nullptr, *snapshotHolder));
        }));
  } catch (...) {
    m_pendingOwnerStages.remove(sector);
    throw;
  }
  if (profile)
    profile->count(stage == SectorGenerationLevel::CaveLiquid
        ? "generation.caveLiquid.workerScheduled" : "generation.finalize.workerScheduled");
  if (!allowAsync)
    return generateOwnerStageAsync(worldStorage, sector, stage, false);
  return {false, {}};
}

void WorldGenerator::prepareSectorBiomeBlocks(WorldStorage* worldStorage, ServerTileSectorArray::Sector const& sector) {
  auto tileArray = worldStorage->tileArray();
  auto materialDatabase = Root::singleton().materialDatabase();
  RectI sectorTiles = tileArray->sectorRegion(sector);

  for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
    for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y) {
      Vec2I position(x, y);
      ServerTile* tile = tileArray->modifyTile(position);

      replaceBiomeBlocks(tile, m_worldServer->worldTemplate());
      placeBiomeGrass(worldStorage, tile, position);

      tile->updateCollision(biomeForegroundCollision(materialDatabase, tile->foreground, tile->foreground, tile->collision));
    }
  }
}

void WorldGenerator::placeBiomeGrass(WorldStorage* worldStorage, ServerTile* tile, Vec2I const& position) {
  placeBiomeGrassFromTiles(tile, position,
      worldStorage->tileArray()->tile(position + Vec2I(0, 1)),
      worldStorage->tileArray()->tile(position + Vec2I(0, -1)), m_worldServer->worldTemplate());
}

void WorldGenerator::placeBiomeGrassFromTiles(ServerTile* tile, Vec2I const& position,
    ServerTile const& tileAbove, ServerTile const& tileBelow, WorldTemplatePtr const& worldTemplate) {
  if (auto blockBiome = worldTemplate->biome(tile->blockBiomeIndex)) {
    // determine layer for grass mod calculation
    TileLayer modLayer = tile->foreground != EmptyMaterialId ? TileLayer::Foreground : TileLayer::Background;

    // don't place mods in dungeons unless explicitly specified, also don't
    // touch non-grass mods
    if (tile->mod(modLayer) == BiomeModId || tile->mod(modLayer) == UndergroundBiomeModId
        || (tile->dungeonId == NoDungeonId && tile->mod(modLayer) == NoModId)) {
      // check whether we're floor or ceiling
      bool isFloor = (tile->foreground != EmptyMaterialId && tileAbove.foreground == EmptyMaterialId) || (tile->background != EmptyMaterialId && tileAbove.background == EmptyMaterialId);
      bool isCeiling = !isFloor && ((tile->foreground != EmptyMaterialId && tileBelow.foreground == EmptyMaterialId) || (tile->background != EmptyMaterialId && tileBelow.background == EmptyMaterialId));

      // get the appropriate placeables for above/below ground
      BiomePlaceables const* placeables;
      if ((isFloor && tileAbove.background != EmptyMaterialId) || (isCeiling && tileBelow.background != EmptyMaterialId))
        placeables = &blockBiome->undergroundPlaceables;
      else
        placeables = &blockBiome->surfacePlaceables;

      // determine the proper grass mod or lack thereof
      ModId grassModId = NoModId;
      if (isFloor) {
        auto grassChance = staticRandomFloat(worldTemplate->worldSeed(), position[0], position[1]);
        if (isRealMod(placeables->grassMod) && grassChance <= placeables->grassModDensity)
          grassModId = placeables->grassMod;
      } else if (isCeiling) {
        auto grassChance = staticRandomFloat(worldTemplate->worldSeed(), position[0], position[1]);
        if (isRealMod(placeables->ceilingGrassMod) && grassChance <= placeables->ceilingGrassModDensity)
          grassModId = placeables->ceilingGrassMod;
      }

      // set the selected grass mod
      if (modLayer == TileLayer::Foreground) {
        tile->foregroundMod = grassModId;
        tile->backgroundMod = NoModId;
      } else {
        tile->foregroundMod = NoModId;
        tile->backgroundMod = grassModId;
      }
    }

    // update hue shifts appropriately
    tile->foregroundModHueShift = worldTemplate->biomeModHueShift(tile->blockBiomeIndex, tile->foregroundMod);
    tile->backgroundModHueShift = worldTemplate->biomeModHueShift(tile->blockBiomeIndex, tile->backgroundMod);
  }
}

void WorldGenerator::reapplyBiome(WorldStorage* worldStorage, ServerTileSectorArray::Sector const& sector) {
  auto materialDatabase = Root::singleton().materialDatabase();
  auto planet = m_worldServer->worldTemplate();
  auto tileArray = worldStorage->tileArray();
  RectI sectorTiles = tileArray->sectorRegion(sector);

  // Logger::info("Reapplying biome in sector {}...", sectorTiles);

  auto entities = m_worldServer->entityQuery(RectF(sectorTiles.padded(1)));
  List<TileEntityPtr> biomeTileEntities;
  for (auto entity : entities) {
    if (auto plant = as<Plant>(entity)) {
      biomeTileEntities.append(as<TileEntity>(entity));
    } else if (auto object = as<Object>(entity)) {
      if (object->biomePlaced())
        biomeTileEntities.append(as<TileEntity>(entity));
    }
  }

  List<Vec2I> biomeItemTiles;

  for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
    for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y) {
      Vec2I position(x, y);
      ServerTile* tile = m_worldServer->modifyServerTile(position);
      starAssert(tile);
      if (!tile)
        continue;

      auto blockInfo = planet->blockBiomeInfo(position[0], position[1]);
      if (blockInfo.blockBiomeIndex != tile->blockBiomeIndex) {
        auto newBiome = planet->biome(blockInfo.blockBiomeIndex);
        auto oldBiome = planet->biome(tile->blockBiomeIndex);
        MaterialId oldForeground = tile->foreground;

        biomeTileEntities.filter([&, position](TileEntityPtr tileEntity) {
            if (tileEntity->tilePosition() == position) {
              m_worldServer->removeEntity(tileEntity->entityId(), false);
              return false;
            }
            return true;
          });

        // update biome index
        tile->blockBiomeIndex = blockInfo.blockBiomeIndex;
        tile->environmentBiomeIndex = blockInfo.environmentBiomeIndex;
        tile->biomeTransition = true;

        // replace biome blocks
        if (tile->foreground == oldBiome->mainBlock || oldBiome->subBlocks.contains(tile->foreground)) {
          tile->foreground = blockInfo.foreground;
          tile->foregroundColorVariant = DefaultMaterialColorVariant;
          if (tile->foreground == newBiome->mainBlock)
            tile->foregroundHueShift = newBiome->materialHueShift;
        }

        if (tile->background == oldBiome->mainBlock || oldBiome->subBlocks.contains(tile->background)) {
          tile->background = blockInfo.background;
          tile->backgroundColorVariant = DefaultMaterialColorVariant;
          if (tile->background == newBiome->mainBlock)
            tile->backgroundHueShift = newBiome->materialHueShift;
        }

        if (tile->foreground != EmptyMaterialId || tile->background != EmptyMaterialId) {
          // remove old biome mods
          if (tile->foregroundMod == oldBiome->surfacePlaceables.grassMod || tile->foregroundMod == oldBiome->surfacePlaceables.ceilingGrassMod ||
              tile->foregroundMod == oldBiome->undergroundPlaceables.grassMod || tile->foregroundMod == oldBiome->undergroundPlaceables.ceilingGrassMod) {

            tile->foregroundMod = NoModId;
            tile->foregroundModHueShift = 0;
          }

          if (tile->backgroundMod == oldBiome->surfacePlaceables.grassMod || tile->backgroundMod == oldBiome->surfacePlaceables.ceilingGrassMod ||
              tile->backgroundMod == oldBiome->undergroundPlaceables.grassMod || tile->backgroundMod == oldBiome->undergroundPlaceables.ceilingGrassMod) {

            tile->backgroundMod = NoModId;
            tile->backgroundModHueShift = 0;
          }

          // apply new biome mods
          TileLayer modLayer = tile->foreground != EmptyMaterialId ? TileLayer::Foreground : TileLayer::Background;

          if (tile->mod(modLayer) == NoModId) {
            // check whether we're floor or ceiling
            auto tileAbove = worldStorage->tileArray()->tile(position + Vec2I(0, 1));
            auto tileBelow = worldStorage->tileArray()->tile(position + Vec2I(0, -1));
            bool isFloor = tile->foreground != EmptyMaterialId && tileAbove.foreground == EmptyMaterialId;
            bool isCeiling = !isFloor && tile->foreground != EmptyMaterialId && tileBelow.foreground == EmptyMaterialId;
            bool isModFloor, isModCeiling;
            if (modLayer == TileLayer::Foreground) {
              isModFloor = isFloor;
              isModCeiling = isCeiling;
            } else {
              isModFloor = tile->background != EmptyMaterialId && tileAbove.background == EmptyMaterialId;
              isModCeiling = !isModFloor && tile->background != EmptyMaterialId && tileBelow.background == EmptyMaterialId;
            }

            // get the appropriate placeables for above/below ground
            BiomePlaceables const* placeables;
            if ((isFloor && tileAbove.background != EmptyMaterialId) || (isCeiling && tileBelow.background != EmptyMaterialId))
              placeables = &newBiome->undergroundPlaceables;
            else
              placeables = &newBiome->surfacePlaceables;

            // determine the proper grass mod or lack thereof
            ModId grassModId = NoModId;
            if (isModFloor) {
              auto grassChance = staticRandomFloat(m_worldServer->worldTemplate()->worldSeed(), position[0], position[1]);
              if (isRealMod(placeables->grassMod) && grassChance <= placeables->grassModDensity)
                grassModId = placeables->grassMod;
            } else if (isModCeiling) {
              auto grassChance = staticRandomFloat(m_worldServer->worldTemplate()->worldSeed(), position[0], position[1]);
              if (isRealMod(placeables->ceilingGrassMod) && grassChance <= placeables->ceilingGrassModDensity)
                grassModId = placeables->ceilingGrassMod;
            }

            // set the selected grass mod
            if (modLayer == TileLayer::Foreground && materialDatabase->supportsMod(tile->foreground, grassModId)) {
              tile->foregroundMod = grassModId;
              tile->backgroundMod = NoModId;
            } else if (modLayer == TileLayer::Background && materialDatabase->supportsMod(tile->background, grassModId)) {
              tile->foregroundMod = NoModId;
              tile->backgroundMod = grassModId;
            }
          }
        } else {
          tile->foregroundMod = NoModId;
          tile->backgroundMod = NoModId;
        }

        tile->updateCollision(biomeForegroundCollision(materialDatabase, oldForeground, tile->foreground, tile->collision));
      }

      if (tile->biomeTransition && !blockInfo.biomeTransition) {
        tile->biomeTransition = false;
        if (!isSolidColliding(tile->collision))
          biomeItemTiles.append(position);
      }
    }
  }

  auto simplePlacePlant = [&](PlantPtr const& plant, Vec2I const& position) {
      if (!plant)
        return false;

      auto spaces = plant->spaces();
      auto roots = plant->roots();
      auto const& primaryRoot = plant->primaryRoot();

      auto blockBiome = planet->worldLayout()->getBiome(worldStorage->tileArray()->tile(position).blockBiomeIndex);

      auto positionValid = [&](Vec2I const& pos) {
          auto primaryTile = worldStorage->tileArray()->tile(pos);
          auto primaryRootTile = worldStorage->tileArray()->tile(pos + primaryRoot);
          if (isConnectableMaterial(primaryTile.foreground) || !isConnectableMaterial(primaryRootTile.foreground))
            return false;

          for (auto root : roots) {
            auto rootTile = worldStorage->tileArray()->tile(root + pos);
            if (!isConnectableMaterial(rootTile.foreground) || rootTile.blockBiomeIndex != primaryTile.blockBiomeIndex ||
                (rootTile.foreground != blockBiome->mainBlock && !blockBiome->subBlocks.contains(rootTile.foreground)))
              return false;
          }

          for (auto space : spaces) {
            Vec2I pspace = space + pos;

            if (!m_worldServer->atTile<TileEntity>(pspace).empty())
              return false;

            auto tile = worldStorage->tileArray()->tile(pspace);
            if (tile.foreground != EmptyMaterialId)
              return false;
          }

          return true;
        };

      List<Vec2I> tryPositions = {
          position,
          position + Vec2I{-1, 0},
          position + Vec2I{1, 0},
          position + Vec2I{-2, 0},
          position + Vec2I{2, 0},
          position + Vec2I{-1, 1},
          position + Vec2I{-1, -1},
          position + Vec2I{1, 1},
          position + Vec2I{1, -1}
        };

      for (auto pos : tryPositions) {
        if (positionValid(pos)) {
          plant->setTilePosition(pos);
          m_worldServer->addEntity(plant);
          return true;
        }
      }

      return false;
    };

  auto placeBiomeItem = [&](BiomeItemPlacement biomeItemPlacement, Vec2I position) {
      auto seed = m_worldServer->worldTemplate()->seedFor(position[0], position[1]);
      if (biomeItemPlacement.item.is<GrassVariant>()) {
        auto& grass = biomeItemPlacement.item.get<GrassVariant>();
        simplePlacePlant(Root::singleton().plantDatabase()->createPlant(grass, seed), position);
      } else if (biomeItemPlacement.item.is<BushVariant>()) {
        auto& bush = biomeItemPlacement.item.get<BushVariant>();
        simplePlacePlant(Root::singleton().plantDatabase()->createPlant(bush, seed), position);
      } else if (biomeItemPlacement.item.is<TreePair>()) {
        auto& treePair = biomeItemPlacement.item.get<TreePair>();
        TreeVariant treeVariant;
        if (seed % 2 == 0)
          treeVariant = treePair.first;
        else
          treeVariant = treePair.second;

        simplePlacePlant(Root::singleton().plantDatabase()->createPlant(treeVariant, seed), position);
      } else if (biomeItemPlacement.item.is<ObjectPool>()) {
        auto& objectPool = biomeItemPlacement.item.get<ObjectPool>();
        auto direction = seed % 2 ? Direction::Left : Direction::Right;
        auto objectPair = objectPool.select(seed);
        if (auto object = Root::singleton().objectDatabase()->createForPlacement(m_worldServer, objectPair.first, position, direction, objectPair.second)) {
          if (object->biomePlaced())
            m_worldServer->addEntity(object);
        }
      }
    };

  for (auto position : biomeItemTiles) {
    ServerTile* tile = m_worldServer->modifyServerTile(position);

    auto blockBiome = planet->worldLayout()->getBiome(tile->blockBiomeIndex);
    auto tileAbove = m_worldServer->getServerTile(position + Vec2I{0, 1});
    auto tileBelow = m_worldServer->getServerTile(position + Vec2I{0, -1});

    if (tile->background != EmptyMaterialId) {
      for (auto const& itemDistribution : blockBiome->undergroundPlaceables.itemDistributions) {
        if (itemDistribution.mode() == BiomePlacementMode::Background) {
          if (auto itemToPlace = itemDistribution.itemToPlace(position[0], position[1]))
            placeBiomeItem(*itemToPlace, position);
        }
      }

      if (isSolidColliding(tileAbove.collision)) {
        for (auto const& itemDistribution : blockBiome->undergroundPlaceables.itemDistributions) {
          if (itemDistribution.mode() == BiomePlacementMode::Ceiling) {
            if (auto itemToPlace = itemDistribution.itemToPlace(position[0], position[1]))
              placeBiomeItem(*itemToPlace, position);
          }
        }
      }

      if (isSolidColliding(tileBelow.collision)) {
        for (auto const& itemDistribution : blockBiome->undergroundPlaceables.itemDistributions) {
          if (itemDistribution.mode() == BiomePlacementMode::Floor) {
            if (auto itemToPlace = itemDistribution.itemToPlace(position[0], position[1]))
              placeBiomeItem(*itemToPlace, position);
          }
        }
      }
    } else {
      if (isSolidColliding(tileBelow.collision)) {
        for (auto const& itemDistribution : blockBiome->surfacePlaceables.itemDistributions) {
          if (itemDistribution.mode() == BiomePlacementMode::Floor) {
            if (auto itemToPlace = itemDistribution.itemToPlace(position[0], position[1]))
              placeBiomeItem(*itemToPlace, position);
          }
        }
      }
    }
  }
}

Set<Vec2I> WorldGenerator::caveLiquidSeeds(WorldStorage* worldStorage, ServerTileSectorArray::Sector const& sector) {
  RectI sectorTiles = worldStorage->tileArray()->sectorRegion(sector);
  auto samplePoint = sectorTiles.center();
  auto blockInfo = m_worldServer->worldTemplate()->blockInfo(samplePoint[0], samplePoint[1]);
  float seedDensity = blockInfo.caveLiquidSeedDensity;
  Set<Vec2I> nodes;
  int frequency = worldGenerationCaveLiquidSeedFrequency(seedDensity);
  if (frequency > 0) {
    for (int y = frequency * floor(sectorTiles.min()[1] / frequency); y < sectorTiles.max()[1]; y += frequency) {
      for (int x = frequency * floor(sectorTiles.min()[0] / frequency); x < sectorTiles.max()[0]; x += frequency) {
        if (sectorTiles.contains(Vec2I(x, y)))
          nodes.add(Vec2I(x, y));
      }
    }
  }
  return nodes;
}

Map<Vec2I, float> WorldGenerator::determineLiquidLevel(Set<Vec2I> const& spots, Set<Vec2I> const& filled) {
  Set<Vec2I> openSet(spots);
  Map<Vec2I, float> results;

  auto geometry = m_worldServer->geometry();

  while (openSet.size() > 0) {
    Set<Vec2I> cluster;
    Set<Vec2I> openCluster;
    openCluster.add(*(openSet.begin()));
    while (openCluster.size() > 0) {
      Vec2I node = *(openCluster.begin());
      openCluster.remove(node);
      if (openSet.contains(node)) {
        openSet.remove(node);
        cluster.add(node);
        openCluster.add(geometry.xwrap(Vec2I(node.x(), node.y() + 1)));
        openCluster.add(geometry.xwrap(Vec2I(node.x(), node.y() - 1)));
        openCluster.add(geometry.xwrap(Vec2I(node.x() + 1, node.y())));
        openCluster.add(geometry.xwrap(Vec2I(node.x() - 1, node.y())));
      }
    }
    levelCluster(cluster, filled, results);
  }
  return results;
}

void WorldGenerator::levelCluster(Set<Vec2I>& cluster, Set<Vec2I> const& filled, Map<Vec2I, float>& results) {
  int maxY = std::numeric_limits<int>::min();
  int minY = std::numeric_limits<int>::max();
  for (auto iter = cluster.begin(); iter != cluster.end(); iter++) {
    auto droplet = (*iter);
    if (filled.contains(droplet + Vec2I(1, 0)) && filled.contains(droplet + Vec2I(-1, 0))
        && filled.contains(droplet + Vec2I(0, -1))) {
      if (droplet.y() > maxY)
        maxY = droplet.y();
      if (!filled.contains(droplet + Vec2I(0, 1))) {
        if (droplet.y() <= minY)
          minY = droplet.y();
      }
    } else {
      if (droplet.y() <= minY)
        minY = droplet.y() - 1;
    }
  }
  int liquidLevel = std::min(maxY, minY);
  for (auto iter = cluster.begin(); iter != cluster.end(); iter++) {
    int pressure = (liquidLevel - (*iter).y());
    if (pressure >= 0)
      results[*iter] = 1.0f + pressure;
  }
}

bool WorldGenerator::placePlant(WorldStorage* worldStorage, PlantPtr const& plant, Vec2I const& position) {
  if (!plant)
    return false;

  auto spaces = plant->spaces();
  auto roots = plant->roots();
  auto const& primaryRoot = plant->primaryRoot();

  auto background = m_worldServer->getServerTile(position).background;
  bool adjustBackground = background == EmptyMaterialId || background == NullMaterialId;

  auto withinAdjustment = [=](Vec2I const& pos) {
    return PlantAdjustmentLimit - std::abs(pos[0]) > 0 && PlantAdjustmentLimit - std::abs(pos[1]) > 0;
  };

  // Bail out if we don't have at least one free space, and root in the primary
  // root position, or if we're in a dungeon region.
  auto primaryTile = worldStorage->tileArray()->tile(position);
  auto rootTile = worldStorage->tileArray()->tile(position + primaryRoot);
  if (primaryTile.dungeonId != NoDungeonId || rootTile.dungeonId != NoDungeonId)
    return false;
  if (isConnectableMaterial(primaryTile.foreground) || !isConnectableMaterial(rootTile.foreground))
    return false;

  // First bail out if we can't fit anything we're not adjusting
  for (auto space : spaces) {
    Vec2I pspace = space + position;

    if (withinAdjustment(space) && !m_worldServer->atTile<Plant>(pspace).empty())
      return false;

    // Bail out if we hit a different plant's root tile, or if we're not in the
    // adjustment space and we hit a non-empty tile.
    auto tile = worldStorage->tileArray()->tile(pspace);
    if (tile.rootSource || (!withinAdjustment(space) && tile.foreground != EmptyMaterialId))
      return false;
  }

  // Check all the roots outside of the adjustment limit
  for (auto root : roots) {
    root += position;
    if (!withinAdjustment(root) && !isConnectableMaterial(worldStorage->tileArray()->tile(root).foreground))
      return false;
  }

  // Clear all the necessary blocks within the adjustment limit
  for (auto space : spaces) {
    if (!withinAdjustment(space))
      continue;

    space += position;
    if (auto tile = worldStorage->tileArray()->modifyTile(space)) {
      if (isConnectableMaterial(tile->foreground))
        *tile = primaryTile;
      if (adjustBackground)
        tile->background = EmptyMaterialId;
      tile->collision = CollisionKind::None;
      tile->collisionCacheDirty = true;
    } else {
      return false;
    }
  }

  // Make all the root blocks a real material based on the primary root.
  for (auto root : roots) {
    root += position;
    if (auto tile = worldStorage->tileArray()->modifyTile(root)) {
      if (!isRealMaterial(tile->foreground)) {
        *tile = rootTile;
        tile->collision = Root::singleton().materialDatabase()->materialCollisionKind(tile->foreground);
        tile->collisionCacheDirty = true;
      }
    } else {
      return false;
    }
  }

  plant->setTilePosition(position);
  m_worldServer->addEntity(plant);
  return true;
}

}
