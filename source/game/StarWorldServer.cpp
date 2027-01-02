#include "StarWorldServer.hpp"
#include "StarTrace.hpp"
#include "StarLogging.hpp"
#include "StarIterator.hpp"
#include "StarTime.hpp"
#include "StarDataStreamExtra.hpp"
#include "StarDataStreamDevices.hpp"
#include "StarBiome.hpp"
#include "StarWireProcessor.hpp"
#include "StarWireEntity.hpp"
#include "StarWireDestroyDisconnect.hpp"
#include "StarWiring.hpp"
#include "StarEntityMap.hpp"
#include "StarRegionalSim.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarSectorSpawnIntent.hpp"
#include "StarSectorWireMutate.hpp"
#include "StarWorldImpl.hpp"
#include "StarWorldGeneration.hpp"
#include "StarWorldRegionCoordinator.hpp"
#include "StarWorldRegionRuntime.hpp"
#include "StarLogicalWindow.hpp"
#include "StarSectorSendBudget.hpp"
#include "StarSectorQueuePriority.hpp"
#include "StarLogicalSectorRuntime.hpp"
#include "StarWorldRegionPartition.hpp"
#include "StarItemDescriptor.hpp"
#include "StarItemDrop.hpp"
#include "StarObjectDatabase.hpp"
#include "StarObject.hpp"
#include "StarItemDatabase.hpp"
#include "StarContainerEntity.hpp"
#include "StarItemBag.hpp"
#include "StarPhysicsEntity.hpp"
#include "StarProjectile.hpp"
#include "StarPlayer.hpp"
#include "StarEntityFactory.hpp"
#include "StarBiomeDatabase.hpp"
#include "StarLiquidTypes.hpp"
#include "StarFallingBlocksAgent.hpp"
#include "StarWarpTargetEntity.hpp"
#include "StarUniverseSettings.hpp"
#include "StarUniverseServer.hpp"
#include "StarUniverseServerLuaBindings.hpp"
#include "StarStoryTrace.hpp"
#include "StarCelestialLuaBindings.hpp"
#include "StarSectorHeatMapExtra.hpp"
#include "StarSectorStepDriver.hpp"
#include "StarSectorCallBinder.hpp"
#include "StarSectorWirePhase.hpp"
#include "StarSectorWirePeer.hpp"
#include "StarSectorWireBorder.hpp"
#include "StarSectorLateOutput.hpp"
#include "StarWorldRegionPartition.hpp"
#include "StarFile.hpp"
#include "StarRoot.hpp"
#include "StarJson.hpp"

#include <atomic>
#include <cmath>
#include <limits>

namespace Star {

namespace {
std::atomic<uint64_t> NextWorldServerEpoch{1};
char const* const UpdateProfileStageNames[] = {
  "setupAndActions", "entities", "scriptContexts", "damage", "wiring",
  "sky", "weather", "liquids", "fallingBlocks", "blockDamage",
  "worldStorageTick", "worldStorageGeneration", "cleanupAndNetworking"
};

// F4: WirePeerFill over a region's sectorOwned batch (Active inside batch, stale outside).
class OwnerRegionWirePeerFill : public WirePeerFill {
public:
  OwnerRegionWirePeerFill(HashSet<SectorIndex> batchSectors,
      HashMap<Vec2I, List<List<WireConnection>>> outputsByTile,
      EntityMap const* entities)
    : m_batchSectors(std::move(batchSectors)), m_outputsByTile(std::move(outputsByTile)), m_entities(entities) {}

  void fill(SectorWirePublish& publish, List<PhaseInput> const& nodes) override {
    List<PeerEntityRef> refs;
    for (auto const& n : nodes) {
      PeerEntityRef r;
      r.entityId = n.entityId;
      r.tile = n.tile;
      r.sector = n.sector;
      refs.append(r);
    }
    // Loaded peers outside this 2×2 region are absent from the batch index.
    // Index them so discovery can keep the real entity id.
    HashSet<SectorIndex> loadedRemoteSectors;
    if (m_entities) {
      auto noteRemote = [&](Vec2I const& tile) {
        for (auto const& entity : m_entities->atTile<WireEntity>(tile)) {
          PeerEntityRef r;
          r.entityId = entity->entityId();
          r.tile = tile;
          r.sector = sectorIndexForTile(tile);
          refs.append(r);
          if (!m_batchSectors.contains(r.sector))
            loadedRemoteSectors.add(r.sector);
        }
      };
      for (auto const& n : nodes) {
        for (auto const& row : n.inputsByNode) {
          for (auto const& conn : row)
            noteRemote(conn.entityLocation);
        }
        if (auto const* outs = m_outputsByTile.ptr(n.tile)) {
          for (auto const& row : *outs) {
            for (auto const& conn : row)
              noteRemote(conn.entityLocation);
          }
        }
      }
    }
    PeerIndex index = indexEntities(refs);
    BorderFn border = [&](SectorIndex s) {
      SectorPresenceView view;
      view.sector = s;
      view.presence = peerPresenceForDiscovery(m_batchSectors.contains(s), loadedRemoteSectors.contains(s));
      view.timeToLive = 0;
      return decide(view, false);
    };
    for (auto const& n : nodes) {
      PeerFillInput in;
      in.localTile = n.tile;
      in.localSector = n.sector;
      in.inputsByNode = n.inputsByNode;
      if (auto const* outs = m_outputsByTile.ptr(n.tile))
        in.outputsByNode = *outs;
      PeerFillOutput filled = Star::fill(in, index, border);
      publish.inputPeers[n.tile] = publishConnections(filled.inputPeers);
      publish.outputPeers[n.tile] = publishConnections(filled.outputPeers);
    }
  }

private:
  static List<WirePeerSlot> publishConnections(List<List<WirePeerSlot>> const& byNode) {
    List<WirePeerSlot> flat;
    for (size_t node = 0; node < byNode.size(); ++node) {
      auto const& row = byNode[node];
      if (row.empty()) {
        WirePeerSlot empty;
        empty.localNode = (uint16_t)node;
        flat.append(empty);
        continue;
      }
      for (auto slot : row) {
        slot.localNode = (uint16_t)node;
        flat.append(slot);
      }
    }
    return flat;
  }

  HashSet<SectorIndex> m_batchSectors;
  HashMap<Vec2I, List<List<WireConnection>>> m_outputsByTile;
  EntityMap const* m_entities = nullptr;
};

void mergePhasePublishInto(SectorWirePublish& dst, SectorWirePublish const& src) {
  for (auto const& p : src.outputs.pairs())
    dst.outputs[p.first] = p.second;
  for (auto const& p : src.inputPeers.pairs())
    dst.inputPeers[p.first] = p.second;
  for (auto const& p : src.outputPeers.pairs())
    dst.outputPeers[p.first] = p.second;
}

void mergeNodeReadFromChanges(SectorNodeRead& dst, List<InputChange> const& changes) {
  for (auto const& ch : changes)
    writeNodeLevel(dst, ch.tile, ch.nodeIndex, ch.level, ch.stale);
}

// Holds the live lock of the given storage for one scope. Null takes nothing.
class LogicalWindowLiveGuard {
public:
  explicit LogicalWindowLiveGuard(WorldStorage* storage) : m_storage(storage) {
    if (m_storage)
      m_storage->lockLogicalWindowLive();
  }
  ~LogicalWindowLiveGuard() {
    if (m_storage)
      m_storage->unlockLogicalWindowLive();
  }
  LogicalWindowLiveGuard(LogicalWindowLiveGuard const&) = delete;
  LogicalWindowLiveGuard& operator=(LogicalWindowLiveGuard const&) = delete;

private:
  WorldStorage* m_storage;
};

// Preview off: the generation thread writes the same storage. Null takes nothing.
class PreviewOffGenerationGuard {
public:
  explicit PreviewOffGenerationGuard(WorldStorage* storage) : m_storage(storage) {
    if (m_storage)
      m_storage->lockPreviewOffGeneration();
  }
  ~PreviewOffGenerationGuard() {
    if (m_storage)
      m_storage->unlockPreviewOffGeneration();
  }
  PreviewOffGenerationGuard(PreviewOffGenerationGuard const&) = delete;
  PreviewOffGenerationGuard& operator=(PreviewOffGenerationGuard const&) = delete;

private:
  WorldStorage* m_storage;
};

WorldStorage* previewOffGenerationStorage(WorldStorage* storage) {
  if (storage && !storage->logicalWindowPreviewEnabled())
    return storage;
  return nullptr;
}

}

EnumMap<WorldServerFidelity> const WorldServerFidelityNames{
  {WorldServerFidelity::Minimum, "minimum"},
  {WorldServerFidelity::Low, "low"},
  {WorldServerFidelity::Medium, "medium"},
  {WorldServerFidelity::High, "high"}
};

WorldServer::WorldServer(WorldTemplatePtr const& worldTemplate, IODevicePtr storage) {
  m_worldTemplate = worldTemplate;
  m_worldStorage = make_shared<WorldStorage>(m_worldTemplate->size(), storage, make_shared<WorldGenerator>(this));
  m_adjustPlayerStart = true;
  m_respawnInWorld = false;
  m_tileProtectionEnabled = true;
  m_universeSettings = make_shared<UniverseSettings>();
  m_worldId = worldTemplate->worldName();
  m_expiryTimer = GameTimer(0.0f);

  init(true);
  writeMetadata();
}

WorldServer::WorldServer(Vec2U const& size, IODevicePtr storage)
  : WorldServer(make_shared<WorldTemplate>(size), storage) {}

WorldServer::WorldServer(IODevicePtr const& storage) {
  m_worldStorage = make_shared<WorldStorage>(storage, make_shared<WorldGenerator>(this));
  m_tileProtectionEnabled = true;
  m_universeSettings = make_shared<UniverseSettings>();
  m_worldId = "Nowhere";

  readMetadata();
  init(false);
}

WorldServer::WorldServer(WorldChunks const& chunks) {
  m_worldStorage = make_shared<WorldStorage>(chunks, make_shared<WorldGenerator>(this));
  m_tileProtectionEnabled = true;
  m_universeSettings = make_shared<UniverseSettings>();
  m_worldId = "Nowhere";

  readMetadata();
  init(false);
}

WorldServer::~WorldServer() {
  if (m_regionCoordinator) {
    for (auto const& turn : m_regionTurns) {
      m_explorationProfile->count("regional.shadow.cancelled");
      m_explorationProfile->recordRegionalTurn(*turn, "cancelled", m_currentStep);
    }
    m_regionCoordinator->cancelAll();
    m_regionTurns.clear();
    m_worldStorage->clearRegionalObservations();
  }
  // Cap KEEP: drop this world's handoff before tearing down its runtime.
  // Do not clear the process-global setter: another live world may own it.
  m_regionStepHandoff = {};
  m_wiringLocalShadowRuntime.reset();
  if (m_explorationProfile)
    m_explorationProfile->report(true);
  // World scripts and entity scripts share LuaRoot's LuaEngine. Join sector
  // threads before any uninit, including the later unloadAll path.
  m_worldStorage->stopPreviewOffGenerationThread();
  m_worldStorage->stopLogicalWindowThreads();
  for (auto& p : m_scriptContexts)
    p.second->uninit();

  m_spawner.uninit();
  // An exception leaving a destructor would end the whole server. The storage
  // is already closed here if the world stopped because it could not be saved.
  try {
    writeMetadata();
  } catch (std::exception const& e) {
    Logger::error("WorldServer: Could not save the metadata of world {} while closing it: {}", m_worldId, outputException(e, false));
  }
  m_scriptContexts.clear();
  try {
    m_worldStorage->unloadAll(true);
  } catch (std::exception const& e) {
    Logger::error("WorldServer: Could not save world {} while closing it: {}", m_worldId, outputException(e, false));
  }
}

void WorldServer::setWorldId(String worldId) {
  m_worldId = std::move(worldId);
  if (m_explorationProfile)
    m_explorationProfile->setContext(m_worldId);
}

String const& WorldServer::worldId() const {
  return m_worldId;
}

uint64_t WorldServer::instanceEpoch() const {
  return m_instanceEpoch;
}

List<pair<Vec2S, Maybe<uint64_t>>> WorldServer::pathSectorRevisions(RectI const& region) const {
  List<pair<Vec2S, Maybe<uint64_t>>> revisions;
  for (auto const& sector : m_tileArray->validSectorsFor(region)) {
    Maybe<uint64_t> revision;
    if (m_tileArray->sectorLoaded(sector))
      revision = m_tileArray->sectorRevision(sector);
    revisions.append({sector, revision});
  }
  return revisions;
}

void WorldServer::setUniverseSettings(UniverseSettingsPtr universeSettings) {
  m_universeSettings = std::move(universeSettings);
}

UniverseSettingsPtr WorldServer::universeSettings() const {
  return m_universeSettings;
}

void WorldServer::setReferenceClock(ClockPtr clock) {
  for (auto const& pair : m_weatherDomains)
    pair.second->setReferenceClock(clock);
  if (m_emptyWeather)
    m_emptyWeather->setReferenceClock(clock);
  m_sky->setReferenceClock(clock);
  m_referenceClock = clock;
}

void WorldServer::setupWeatherDomains(bool preserveNonSurface) {
  auto previousDomains = take(m_weatherDomains);
  m_weatherDomains.clear();

  auto effectsActive = [this](Vec2I const& pos) {
    auto const& tile = m_tileArray->tile(pos);
    return !isRealMaterial(tile.background);
  };

  for (auto const& domain : m_worldTemplate->weatherDomains()) {
    if (preserveNonSurface && domain.name != "surface" && previousDomains.contains(domain.name)) {
      m_weatherDomains.set(domain.name, previousDomains.get(domain.name));
      continue;
    }

    auto weather = make_shared<ServerWeather>();
    weather->setup(domain.pool, domain.effectsMinHeight, m_geometry, effectsActive);
    weather->setReferenceClock(m_referenceClock);
    m_weatherDomains.set(domain.name, take(weather));
  }

  m_emptyWeather = make_shared<ServerWeather>();
  m_emptyWeather->setup({}, 0, m_geometry, effectsActive);
  m_emptyWeather->setReferenceClock(m_referenceClock);

  for (auto const& pair : m_clientInfo) {
    pair.second->weatherDomain.reset();
    pair.second->weatherNetVersion = 0;
  }
}

ServerWeatherPtr WorldServer::weatherForDomain(Maybe<String> const& domain) const {
  if (domain && m_weatherDomains.contains(*domain))
    return m_weatherDomains.get(*domain);
  return m_emptyWeather;
}

ServerWeatherPtr WorldServer::weatherAt(Vec2F const& position) const {
  if (auto layer = m_worldTemplate->weatherLayerAt(Vec2I::floor(position)))
    return weatherForDomain(layer->domain);
  return m_emptyWeather;
}

ServerWeatherPtr WorldServer::surfaceWeather() const {
  return weatherForDomain(String("surface"));
}

void WorldServer::setPause(bool pause) {
  if (m_referenceClock && pause)
    m_referenceClock->stop();
  else if (m_referenceClock)
    m_referenceClock->start();
}

void WorldServer::stopSectorThreads() {
  m_worldStorage->stopLogicalWindowThreads();
}

void WorldServer::initLua(UniverseServer* universe) {
  // A script may generate terrain, which starts sector threads that share the
  // LuaEngine and the callbacks set here.
  LogicalWindowLiveGuard liveGuard(m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
  m_luaThreadCallbacks["universe"] = LuaBindings::makeUniverseServerCallbacks(universe);
  m_luaThreadCallbacks["celestial"] = LuaBindings::makeCelestialCallbacks(universe);
  m_luaRoot->addCallbacks("universe",m_luaThreadCallbacks["universe"]);
  m_luaRoot->addCallbacks("celestial",m_luaThreadCallbacks["celestial"]);
  auto assets = Root::singleton().assets();
  for (auto& p : assets->json("/worldserver.config:scriptContexts").toObject()) {
    auto scriptComponent = make_shared<ScriptComponent>();
    scriptComponent->setScripts(jsonToStringList(p.second.toArray()));
    if (m_scriptStorage.contains(p.first)) {
      scriptComponent->setScriptStorage(m_scriptStorage[p.first].toObject());
    }

    m_scriptContexts.set(p.first, scriptComponent);
    scriptComponent->init(this);
  }
}

void WorldServer::waitForGeneratedRegion(RectI const& region) {
  // The caller must not hold the preview-off generation lock: the generation
  // thread needs it to finish the sector.
  if (!m_worldStorage->previewOffGenerationThreadRunning())
    return;
  while (!regionActive(region))
    m_worldStorage->waitForWorldGenerationProgress();
}

static void queueCentralStructureRegions(WorldServer* server, WorldStructure const& structure) {
  for (auto const& block : structure.foregroundBlocks())
    server->generateRegion(RectI::withSize(block.position, {1, 1}));
  for (auto const& block : structure.backgroundBlocks())
    server->generateRegion(RectI::withSize(block.position, {1, 1}));
  for (auto const& structureObject : structure.objects())
    server->generateRegion(RectI::withSize(structureObject.position, {1, 1}));
}

static bool centralStructureRegionsReady(WorldServer* server, WorldStructure const& structure) {
  for (auto const& block : structure.foregroundBlocks()) {
    if (!server->regionActive(RectI::withSize(block.position, {1, 1})))
      return false;
  }
  for (auto const& block : structure.backgroundBlocks()) {
    if (!server->regionActive(RectI::withSize(block.position, {1, 1})))
      return false;
  }
  for (auto const& structureObject : structure.objects()) {
    if (!server->regionActive(RectI::withSize(structureObject.position, {1, 1})))
      return false;
  }
  return true;
}

void WorldServer::applyPendingCentralStructure() {
  if (m_pendingCentralRemoval) {
    queueCentralStructureRegions(this, *m_pendingCentralRemoval);
    if (!centralStructureRegionsReady(this, *m_pendingCentralRemoval))
      return;
    WorldStructure previous = std::move(*m_pendingCentralRemoval);
    m_pendingCentralRemoval.reset();
    // The live structure was already replaced. Remove the previous blocks now
    // that their sectors are active, without waiting on this thread.
    WorldStructure held = std::move(m_centralStructure);
    m_centralStructure = std::move(previous);
    m_pendingCentralRemoval.reset();
    removeCentralStructure();
    m_centralStructure = std::move(held);
    if (m_pendingCentralRemoval)
      return;
  }
  if (!m_pendingCentralPlacement)
    return;
  queueCentralStructureRegions(this, m_centralStructure);
  if (!centralStructureRegionsReady(this, m_centralStructure))
    return;

  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  auto materialDatabase = Root::singleton().materialDatabase();
  for (auto const& foregroundBlock : m_centralStructure.foregroundBlocks()) {
    if (auto tile = m_tileArray->modifyTile(foregroundBlock.position)) {
      if (tile->foreground == EmptyMaterialId) {
        tile->foreground = foregroundBlock.materialId;
        tile->foregroundColorVariant = foregroundBlock.materialColor;
        tile->foregroundHueShift = foregroundBlock.materialHue;
        tile->foregroundMod = foregroundBlock.materialMod;
        tile->updateCollision(materialDatabase->materialCollisionKind(foregroundBlock.materialId));
        queueTileUpdates(foregroundBlock.position);
        dirtyCollision(RectI::withSize(foregroundBlock.position, {1, 1}));
      }
    }
  }
  for (auto const& backgroundBlock : m_centralStructure.backgroundBlocks()) {
    if (auto tile = m_tileArray->modifyTile(backgroundBlock.position)) {
      if (tile->background == EmptyMaterialId) {
        tile->background = backgroundBlock.materialId;
        tile->backgroundColorVariant = backgroundBlock.materialColor;
        tile->backgroundHueShift = backgroundBlock.materialHue;
        tile->backgroundMod = backgroundBlock.materialMod;
        queueTileUpdates(backgroundBlock.position);
      }
    }
  }
  auto objectDatabase = Root::singleton().objectDatabase();
  for (auto structureObject : m_centralStructure.objects()) {
    if (auto object = objectDatabase->createForPlacement(this, structureObject.name, structureObject.position, structureObject.direction, structureObject.parameters))
      addEntity(object);
  }
  m_pendingCentralPlacement = false;
}

WorldStructure WorldServer::setCentralStructure(WorldStructure centralStructure) {
  // generateRegion releases this while it waits for the sector threads.
  LogicalWindowLiveGuard liveGuard(m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
  removeCentralStructure();

  m_centralStructure = std::move(centralStructure);
  m_centralStructure.setAnchorPosition(Vec2I(m_geometry.size()) / 2);

  m_playerStart = Vec2F(m_centralStructure.flaggedBlocks("playerSpawn").first()) + Vec2F(0, 1);
  m_adjustPlayerStart = false;

  queueCentralStructureRegions(this, m_centralStructure);
  m_pendingCentralPlacement = true;
  applyPendingCentralStructure();

  for (auto const& pair : m_clientInfo)
    pair.second->outgoingPackets.append(make_shared<CentralStructureUpdatePacket>(m_centralStructure.store()));

  return m_centralStructure;
}

WorldStructure const& WorldServer::centralStructure() const {
  return m_centralStructure;
}

void WorldServer::removeCentralStructure() {
  if (m_centralStructure.objects().empty() && m_centralStructure.foregroundBlocks().empty()
      && m_centralStructure.backgroundBlocks().empty() && !m_pendingCentralRemoval)
    return;

  WorldStructure const& structure = m_pendingCentralRemoval ? *m_pendingCentralRemoval : m_centralStructure;
  queueCentralStructureRegions(this, structure);
  if (!centralStructureRegionsReady(this, structure)) {
    if (!m_pendingCentralRemoval)
      m_pendingCentralRemoval = m_centralStructure;
    return;
  }

  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  for (auto const& structureObject : structure.objects()) {
    if (!structureObject.residual) {
      for (auto const& objectEntity : atTile<Object>(structureObject.position)) {
        if (objectEntity->tilePosition() == structureObject.position && objectEntity->name() == structureObject.name)
          removeEntity(objectEntity->entityId(), false);
      }
    }
  }

  for (auto const& backgroundBlock : structure.backgroundBlocks()) {
    if (!backgroundBlock.residual) {
      if (auto tile = m_tileArray->modifyTile(backgroundBlock.position)) {
        if (tile->background == backgroundBlock.materialId) {
          tile->background = EmptyMaterialId;
          tile->backgroundMod = NoModId;
          queueTileUpdates(backgroundBlock.position);
        }
      }
    }
  }

  for (auto const& foregroundBlock : structure.foregroundBlocks()) {
    if (!foregroundBlock.residual) {
      if (auto tile = m_tileArray->modifyTile(foregroundBlock.position)) {
        if (tile->foreground == foregroundBlock.materialId) {
          tile->foreground = EmptyMaterialId;
          tile->foregroundMod = NoModId;
          tile->updateCollision(CollisionKind::None);
          dirtyCollision(RectI::withSize(foregroundBlock.position, {1, 1}));
          queueTileUpdates(foregroundBlock.position);
        }
      }
    }
  }
  m_pendingCentralRemoval.reset();
}

bool WorldServer::spawnTargetValid(SpawnTarget const& spawnTarget) const {
  if (spawnTarget.is<SpawnTargetUniqueEntity>()) {
    // This starts the sector load. The caller asks again until the entity is
    // installed, or until the unique id is known to be missing.
    LogicalWindowLiveGuard liveGuard(m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
    return (bool)m_entityMap->get<WarpTargetEntity>(m_worldStorage->loadUniqueEntity(spawnTarget.get<SpawnTargetUniqueEntity>()));
  }
  return true;
}

bool WorldServer::spawnTargetPending(SpawnTarget const& spawnTarget) const {
  if (!spawnTarget.is<SpawnTargetUniqueEntity>())
    return false;
  LogicalWindowLiveGuard liveGuard(m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
  return m_worldStorage->uniqueEntityLoadPending(spawnTarget.get<SpawnTargetUniqueEntity>());
}

bool WorldServer::addClient(ConnectionId clientId, SpawnTarget const& spawnTarget, bool isLocal, bool isAdmin, NetCompatibilityRules netRules, ClientSubWorldId subWorldId) {
  // if on a subworld, assumes connection id is the subworld's connectionid
  if (m_clientInfo.contains(clientId))
    return false;

  auto liveStorage = m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr;
  Vec2F playerStart;
  if (spawnTarget.is<SpawnTargetPosition>()) {
    playerStart = spawnTarget.get<SpawnTargetPosition>();
  } else if (spawnTarget.is<SpawnTargetX>()) {
    auto targetX = spawnTarget.get<SpawnTargetX>();
    playerStart = findPlayerSpaceStart(targetX);
  } else if (spawnTarget.is<SpawnTargetUniqueEntity>()) {
    // Same as spawnTargetValid. Release it before generateRegion.
    LogicalWindowLiveGuard liveGuard(liveStorage);
    if (auto target = m_entityMap->get<WarpTargetEntity>(m_worldStorage->loadUniqueEntity(spawnTarget.get<SpawnTargetUniqueEntity>())))
      playerStart = target->position() + target->footPosition();
    else
      return false;
  } else {
    playerStart = m_playerStart;
    if (m_adjustPlayerStart) {
      m_playerStart = findPlayerStart(m_playerStart);
      playerStart = m_playerStart;
    }
  }
  RectF spawnRegion = RectF(playerStart, playerStart).padded(m_serverConfig.getInt("playerStartInitialGenRadius"));
  generateRegion(RectI::integral(spawnRegion));
  m_spawner.activateEmptyRegion(spawnRegion);

  // Region threads take the live lock before the LuaEngine, and they read
  // m_clientInfo. The addClient scripts must use the same order.
  LogicalWindowLiveGuard liveGuard(liveStorage);

  InterpolationTracker tracker;
  if (isLocal)
    tracker = InterpolationTracker(m_serverConfig.query("interpolationSettings.local"));
  else
    tracker = InterpolationTracker(m_serverConfig.query("interpolationSettings.normal"));

  tracker.update(m_currentTime);

  auto& clientInfo = m_clientInfo.add(clientId, make_shared<ClientWorldInfo>(clientId, tracker));
  clientInfo->subWorldId = subWorldId;
  auto otherClientId = invertMainSubWorldConnectionId(clientId);
  if (m_clientInfo.contains(otherClientId))
    clientInfo->info = m_clientInfo.get(otherClientId)->info;
  else {
    clientInfo->info = make_shared<ClientInfo>();
  }
  clientInfo->info->local = isLocal;
  clientInfo->info->admin = isAdmin;
  clientInfo->clientState.setNetCompatibilityRules(netRules);

  if (auto layer = m_worldTemplate->weatherLayerAt(Vec2I::floor(playerStart)))
    clientInfo->weatherDomain = layer->domain;

  for (auto& p : m_scriptContexts)
    p.second->invoke("addClient", clientId, isLocal);
  
  auto worldStartPacket = make_shared<WorldStartPacket>();
  auto& templateData = worldStartPacket->templateData = m_worldTemplate->store();
  
  // this makes it possible to use custom InstanceWorlds without clients having the mod that adds their dungeon:
  if (templateData.optQueryString("worldParameters.primaryDungeon")
    && Root::singletonPtr()->configuration()->getPath("compatibility.customDungeonWorld").optBool().value(false))
    worldStartPacket->templateData = worldStartPacket->templateData.setPath("worldParameters.primaryDungeon", "testarena");

  tie(worldStartPacket->skyData, clientInfo->skyNetVersion) = m_sky->writeUpdate(0, netRules);
  tie(worldStartPacket->weatherData, clientInfo->weatherNetVersion) = weatherForDomain(clientInfo->weatherDomain)->writeUpdate(0, netRules);
  worldStartPacket->playerStart = playerStart;
  worldStartPacket->playerRespawn = m_playerStart;
  worldStartPacket->respawnInWorld = m_respawnInWorld;
  worldStartPacket->worldProperties = m_worldProperties;
  worldStartPacket->dungeonIdGravity = m_dungeonIdGravity;
  worldStartPacket->dungeonIdBreathable = m_dungeonIdBreathable;
  if (netRules.version() >= 20 || connectionHasPermission(clientId, WorldPermissionType::Build)) {
    worldStartPacket->protectedDungeonIds = m_protectedDungeonIds;
  } else {
    worldStartPacket->protectedDungeonIds = m_protectedDungeonIds.combination(NoPermissionProtectedDungeonIds);
    clientInfo->couldModify = false;
  }
  worldStartPacket->clientId = clientId;
  worldStartPacket->localInterpolationMode = isLocal;
  worldStartPacket->permissions = clientInfo->info->permissions;
  clientInfo->outgoingPackets.append(worldStartPacket);
  
  clientInfo->startSent = true;

  clientInfo->outgoingPackets.append(make_shared<CentralStructureUpdatePacket>(m_centralStructure.store()));

  return true;
}

List<PacketPtr> WorldServer::removeClient(ConnectionId clientId) {
  auto const canModify = connectionHasPermission(clientId, WorldPermissionType::Build);
  auto const& info = m_clientInfo.get(clientId);

  for (auto& p : m_scriptContexts)
    p.second->invoke("removeClient", clientId);
  
  m_entityMap->releaseConnectionEntities(clientId, canModify, [this](EntityId entityId) {
    removeEntity(entityId, false);
  });

  for (auto const& uuid : m_entityMessageResponses.keys()) {
    auto& entry = m_entityMessageResponses[uuid];
    if (entry.first == clientId) {
      auto response = entry.second;
      if (response.is<ConnectionId>()) {
        if (auto clientInfo = m_clientInfo.value(response.get<ConnectionId>()))
          clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(makeLeft("Client disconnected"), uuid));
      } else {
        response.get<RpcPromiseKeeper<Json>>().fail("Client disconnected");
      }
      m_entityMessageResponses.remove(uuid);
    } else if (entry.second.is<ConnectionId>() && entry.second.get<ConnectionId>() == clientId) {
      m_entityMessageResponses.remove(uuid);
    }
  }

  auto packets = std::move(info->outgoingPackets);
  auto subWorldId = info->subWorldId;
  m_clientInfo.remove(clientId);

  packets.append(make_shared<WorldStopPacket>("Removed"));
  if (subWorldId == MainClientWorldId) {
    return packets;
  } else {
    return {make_shared<ClientSubWorldPackets>(subWorldId,std::move(packets))};
  }
}

List<ConnectionId> WorldServer::clientIds() const {
  return m_clientInfo.keys();
}

bool WorldServer::hasClient(ConnectionId clientId) const {
  return m_clientInfo.contains(clientId);
}

RectF WorldServer::clientWindow(ConnectionId clientId) const {
  auto i = m_clientInfo.find(clientId);
  if (i != m_clientInfo.end())
    return RectF(i->second->clientState.window());
  else
    return RectF::null();
}

PlayerPtr WorldServer::clientPlayer(ConnectionId clientId) const {
  auto i = m_clientInfo.find(clientId);
  if (i != m_clientInfo.end())
    return get<Player>(i->second->clientState.playerId());
  else
    return {};
}

ClientSubWorldId WorldServer::clientSubWorld(ConnectionId clientId) const {
  auto i = m_clientInfo.find(clientId);
  if (i != m_clientInfo.end())
    return i->second->subWorldId;
  else
    return 0;
}

List<EntityId> WorldServer::players() const {
  List<EntityId> playerIds;
  for (auto pair : m_clientInfo)
    playerIds.append(pair.second->clientState.playerId());
  return playerIds;
}


void WorldServer::handleIncomingPackets(ConnectionId clientId, List<PacketPtr> const& packets) {
  shared_ptr<ClientWorldInfo> clientInfo = m_clientInfo.get(clientId);
  bool canModify = connectionHasPermission(clientInfo->clientId, WorldPermissionType::Build);
  bool canInteract = connectionHasPermission(clientInfo->clientId, WorldPermissionType::Interact);
  auto& root = Root::singleton();
  auto entityFactory = root.entityFactory();
  auto itemDatabase = root.itemDatabase();

  for (auto const& packet : packets) {
    if (auto worldStartAcknowledge = as<WorldStartAcknowledgePacket>(packet)) {
      clientInfo->started = true;

    } else if (!clientInfo->started) {
      // clients which have not sent a world start acknowledge are not sending packets intended for this world
      continue;

    } else if (auto heartbeat = as<StepUpdatePacket>(packet)) {
      clientInfo->interpolationTracker.receiveTimeUpdate(heartbeat->remoteTime);

    } else if (auto wcsPacket = as<WorldClientStateUpdatePacket>(packet)) {
      clientInfo->clientState.readDelta(wcsPacket->worldClientStateDelta);

      // Need to send all sectors that are now in the client window but were not
      // in the old
      HashSet<ServerTileSectorArray::Sector> oldSectors = take(clientInfo->activeSectors);

      for (auto const& monitoredRegion : clientInfo->monitoringRegions(m_entityMap))
        clientInfo->activeSectors.addAll(m_tileArray->validSectorsFor(monitoredRegion));

      clientInfo->pendingSectors.addAll(clientInfo->activeSectors.difference(oldSectors));

    } else if (auto mtpacket = as<ModifyTileListPacket>(packet)) {
      if (!canModify) {
        clientInfo->outgoingPackets.append(make_shared<TileModificationFailurePacket>(mtpacket->modifications));
      } else {
        auto liquidsDb = Root::singleton().liquidsDatabase();
        auto materialDb = Root::singleton().materialDatabase();
        TileModificationList sanitized;
        TileModificationList rejected;
        sanitized.reserve(mtpacket->modifications.size());
        for (auto const& pair : mtpacket->modifications) {
          bool ok = true;
          if (auto pl = pair.second.ptr<PlaceLiquid>())
            ok = liquidsDb->isValidLiquidId(pl->liquid);
          else if (auto pm = pair.second.ptr<PlaceMaterial>())
            ok = materialDb->isValidMaterialId(pm->material);
          else if (auto pmod = pair.second.ptr<PlaceMod>())
            ok = materialDb->isValidModId(pmod->mod);
          if (ok)
            sanitized.append(pair);
          else {
            rejected.append(pair);
            Logger::warn("WorldServer: dropped tile mod with invalid id from client {}", clientId);
          }
        }
        auto unappliedModifications = applyTileModifications(sanitized, mtpacket->allowEntityOverlap);
        unappliedModifications.appendAll(rejected);
        if (!unappliedModifications.empty())
          clientInfo->outgoingPackets.append(make_shared<TileModificationFailurePacket>(unappliedModifications));
      }
    } else if (auto rtpacket = as<ReplaceTileListPacket>(packet)) {
      if (!canModify) {
        clientInfo->outgoingPackets.append(make_shared<TileModificationFailurePacket>(rtpacket->modifications));
      } else {
        auto materialDb = Root::singleton().materialDatabase();
        TileModificationList sanitized;
        TileModificationList rejected;
        for (auto const& pair : rtpacket->modifications) {
          bool ok = true;
          if (auto pm = pair.second.ptr<PlaceMaterial>())
            ok = materialDb->isValidMaterialId(pm->material);
          if (ok)
            sanitized.append(pair);
          else
            rejected.append(pair);
        }
        auto unappliedModifications = replaceTiles(sanitized, rtpacket->tileDamage, rtpacket->applyDamage);
        unappliedModifications.appendAll(rejected);
        if (!unappliedModifications.empty())
          clientInfo->outgoingPackets.append(make_shared<TileModificationFailurePacket>(unappliedModifications));
      }
    } else if (auto dtgpacket = as<DamageTileGroupPacket>(packet)) {
      if (canModify) {
        damageTiles(dtgpacket->tilePositions, dtgpacket->layer, dtgpacket->sourcePosition, dtgpacket->tileDamage, dtgpacket->sourceEntity);
      }
    } else if (auto clpacket = as<CollectLiquidPacket>(packet)) {
      if (canModify) {
        if (!Root::singleton().liquidsDatabase()->isValidLiquidId(clpacket->liquidId)) {
          Logger::warn("WorldServer: dropped CollectLiquid with invalid liquid id {} from client {}", clpacket->liquidId, clientId);
          continue;
        }
        if (auto item = collectLiquid(clpacket->tilePositions, clpacket->liquidId))
          clientInfo->outgoingPackets.append(make_shared<GiveItemPacket>(item));
      }
    } else if (auto sepacket = as<SpawnEntityPacket>(packet)) {
      // disallow placing of tile entities
      if (canModify || !(sepacket->entityType == EntityType::Object || sepacket->entityType == EntityType::Plant)) {
        try {
          auto netRules = clientInfo->clientState.netCompatibilityRules();
          auto entity = entityFactory->netLoadEntity(sepacket->entityType, std::move(sepacket->storeData), netRules);
          entity->readNetState(std::move(sepacket->firstNetState), 0.0f, netRules);
          addEntity(std::move(entity),clientId);
        } catch (std::exception const& e) {
          Logger::warn("WorldServer: rejected SpawnEntity from client {}: {}", clientId, e.what());
        }
      }
    } else if (auto rdpacket = as<RequestDropPacket>(packet)) {
      auto drop = m_entityMap->get<ItemDrop>(rdpacket->dropEntityId);
      if (drop && drop->isMaster() && drop->canTake()) {
        if (auto taken = drop->takeBy(clientInfo->clientState.playerId()))
          clientInfo->outgoingPackets.append(make_shared<GiveItemPacket>(taken->descriptor()));
      }

    } else if (auto hit = as<HitRequestPacket>(packet)) {
      if (hit->remoteHitRequest.destinationConnection() == ServerConnectionId) {
        bool allowed = canModify;
        if (!canModify) {
          if (auto entity = m_entityMap->entity(hit->remoteHitRequest.targetEntityId)) {
            if (auto tileEntity = as<TileEntity>(entity)) {
              // can't hit tile entities
            } else if (!canInteract && entity->persistent()) {
              // can't harm persistent entities if interaction is disallowed
            } else {
              // everything else is fine
              allowed = true;
            }
          }
        }
        if (allowed) {
          m_damageManager->pushRemoteHitRequest(hit->remoteHitRequest);
        }
      } else {
        m_clientInfo.get(hit->remoteHitRequest.destinationConnection())->outgoingPackets.append(make_shared<HitRequestPacket>(hit->remoteHitRequest));
      }
    } else if (auto damage = as<DamageRequestPacket>(packet)) {
      if (damage->remoteDamageRequest.destinationConnection() == ServerConnectionId) {
        bool allowed = canModify;
        if (!canModify) {
          if (auto entity = m_entityMap->entity(damage->remoteDamageRequest.targetEntityId)) {
            if (auto tileEntity = as<TileEntity>(entity)) {
              // can't hit tile entities
            } else if (!canInteract && entity->persistent()) {
              // can't harm persistent entities if interaction is disallowed
            } else {
              // everything else is fine
              allowed = true;
            }
          }
        }
        if (allowed) {
          m_damageManager->pushRemoteDamageRequest(damage->remoteDamageRequest);
        }
      } else {
        m_clientInfo.get(damage->remoteDamageRequest.destinationConnection())->outgoingPackets.append(make_shared<DamageRequestPacket>(damage->remoteDamageRequest));
      }
    } else if (auto damage = as<DamageNotificationPacket>(packet)) {
      m_damageManager->pushRemoteDamageNotification(damage->remoteDamageNotification);
      for (auto const& pair : m_clientInfo) {
        if (pair.first != clientId && pair.second->needsDamageNotification(damage->remoteDamageNotification))
          pair.second->outgoingPackets.append(make_shared<DamageNotificationPacket>(damage->remoteDamageNotification));
      }

    } else if (auto entityInteract = as<EntityInteractPacket>(packet)) {
      auto targetEntityConnection = connectionForEntity(entityInteract->interactRequest.targetId);
      if (targetEntityConnection == ServerConnectionId) {
        InteractAction result = InteractAction();
        if (canInteract) {
          auto interactResult = interact(entityInteract->interactRequest).result();
          result = interactResult.take();
        } else {
          if (auto entity = as<InteractiveEntity>(m_entityMap->entity(entityInteract->interactRequest.targetId))) {
            if (!connectionHasPermission(entity->originConnection(),WorldPermissionType::Interact) || !entity->persistent()) {
              auto interactResult = interact(entityInteract->interactRequest).result();
              result = interactResult.take();
            }
          }
        }
        clientInfo->outgoingPackets.append(make_shared<EntityInteractResultPacket>(result, entityInteract->requestId, entityInteract->interactRequest.sourceId));
      } else {
        auto const& forwardClientWorldInfo = m_clientInfo.get(targetEntityConnection);
        forwardClientWorldInfo->outgoingPackets.append(entityInteract);
      }

    } else if (auto interactResult = as<EntityInteractResultPacket>(packet)) {
      auto const& forwardClientWorldInfo = m_clientInfo.get(connectionForEntity(interactResult->sourceEntityId));
      forwardClientWorldInfo->outgoingPackets.append(interactResult);

    } else if (auto entityCreate = as<EntityCreatePacket>(packet)) {
      if (!entityIdInSpace(entityCreate->entityId, clientInfo->clientId)) {
        throw WorldServerException::format("WorldServer received entity create packet with illegal entity id {}.", entityCreate->entityId);
      } else {
        try {
          if (m_entityMap->entity(entityCreate->entityId)) {
            Logger::error("WorldServer received duplicate entity create packet from client, deleting old entity {}", entityCreate->entityId);
            removeEntity(entityCreate->entityId, false);
          }
          auto netRules = clientInfo->clientState.netCompatibilityRules();
          auto entity = entityFactory->netLoadEntity(entityCreate->entityType, entityCreate->storeData, netRules);
          entity->readNetState(entityCreate->firstNetState, 0.0f, netRules);
          entity->init(this, entityCreate->entityId, EntityMode::Slave, clientId);
          m_entityMap->addEntity(entity);
          if (clientInfo->interpolationTracker.interpolationEnabled())
            entity->enableInterpolation(clientInfo->interpolationTracker.extrapolationHint());
        } catch (std::exception const& e) {
          Logger::warn("WorldServer: rejected EntityCreate from client {}: {}", clientId, e.what());
        }
      }
    } else if (auto entityUpdateSet = as<EntityUpdateSetPacket>(packet)) {
      float interpolationLeadTime = clientInfo->interpolationTracker.interpolationLeadTime();
      m_entityMap->forAllEntities([&](EntityPtr const& entity) {
          EntityId entityId = entity->entityId();
          if (connectionForEntity(entityId) == clientId) {
            starAssert(entity->isSlave());
            entity->readNetState(entityUpdateSet->deltas.value(entityId), interpolationLeadTime, clientInfo->clientState.netCompatibilityRules());
          }
        });
      clientInfo->pendingForward = true;

    } else if (auto entityDestroy = as<EntityDestroyPacket>(packet)) {
      // EntityDestroy on entities you do not own is weird. It is allowed here with permission checks.
      auto entityConnection = connectionForEntity(entityDestroy->entityId);
      if (clientInfo->info->admin || entityConnection == clientInfo->clientId || entityConnection == ServerConnectionId) {
        if (auto entity = m_entityMap->entity(entityDestroy->entityId)) {
          if (entityConnection != ServerConnectionId || (canModify || entity->originConnection() == clientInfo->clientId)) {
            entity->readNetState(entityDestroy->finalNetState, clientInfo->interpolationTracker.interpolationLeadTime(), clientInfo->clientState.netCompatibilityRules());
            // Before destroying the entity, we should make sure that the entity is
            // using the absolute latest data, so we disable interpolation.
            entity->disableInterpolation();
            removeEntity(entityDestroy->entityId, entityDestroy->death);
          }
        }
      } else {
        Logger::warn("WorldServer: rejecting EntityDestroy from client {} of other client entity {}", clientId, entityDestroy->entityId);
      }

    } else if (auto disconnectWires = as<DisconnectAllWiresPacket>(packet)) {
      if (canModify) {
        for (auto wireEntity : atTile<WireEntity>(disconnectWires->entityPosition)) {
          for (auto connection : wireEntity->connectionsForNode(disconnectWires->wireNode)) {
            wireEntity->removeNodeConnection(disconnectWires->wireNode, connection);
            for (auto connectedEntity : atTile<WireEntity>(connection.entityLocation))
              connectedEntity->removeNodeConnection({otherWireDirection(disconnectWires->wireNode.direction), connection.nodeIndex}, WireConnection{disconnectWires->entityPosition, disconnectWires->wireNode.nodeIndex});
          }
        }
      }
    } else if (auto connectWire = as<ConnectWirePacket>(packet)) {
      if (canModify) {
        for (auto source : atTile<WireEntity>(connectWire->inputConnection.entityLocation)) {
          for (auto target : atTile<WireEntity>(connectWire->outputConnection.entityLocation)) {
            source->addNodeConnection(WireNode{WireDirection::Input, connectWire->inputConnection.nodeIndex}, connectWire->outputConnection);
            target->addNodeConnection(WireNode{WireDirection::Output, connectWire->outputConnection.nodeIndex}, connectWire->inputConnection);
          }
        }
      }
    } else if (auto findUniqueEntity = as<FindUniqueEntityPacket>(packet)) {
      Maybe<Vec2F> position;
      if (!m_worldStorage->tryFindUniqueEntity(findUniqueEntity->uniqueEntityId, position))
        m_pendingUniqueFinds.append({clientId, findUniqueEntity->uniqueEntityId});
      else
        clientInfo->outgoingPackets.append(make_shared<FindUniqueEntityResponsePacket>(findUniqueEntity->uniqueEntityId, position));

    } else if (auto entityMessagePacket = as<EntityMessagePacket>(packet)) {
      auto rejectMessage = [&](String const& reason) {
        Logger::warn("WorldServer: rejecting EntityMessage '{}' from client {}: {}",
                     entityMessagePacket->message, clientId, reason);
        clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(
          makeLeft(reason), entityMessagePacket->uuid));
      };

      auto assetPathExists = [](String const& path) -> bool {
        if (path.empty())
          return false;
        try {
          auto assets = Root::singleton().assets();
          String checkPath = AssetPath::split(path).basePath;
          return !checkPath.empty() && assets->assetExists(checkPath);
        } catch (std::exception const&) {
          return false;
        }
      };

      bool messageRejected = false;

      if (entityMessagePacket->message == "playCinematic" && !entityMessagePacket->args.empty()) {
        Json const& cinematicArg = entityMessagePacket->args.get(0);
        bool valid = false;
        if (cinematicArg.isType(Json::Type::Object)) {
          // Inline cinematic definition - accept as-is.
          valid = true;
        } else if (cinematicArg.isType(Json::Type::String)) {
          valid = assetPathExists(cinematicArg.toString());
          if (!valid)
            rejectMessage(strf("invalid cinematic asset path '{}'", cinematicArg.toString()));
        } else if (!cinematicArg.isNull()) {
          rejectMessage(strf("non-string/non-object cinematic argument of type {}", (int)cinematicArg.type()));
        }
        if (!valid)
          messageRejected = true;

      } else if (entityMessagePacket->message == "playAltMusic" && !entityMessagePacket->args.empty()) {
        Json const& tracksArg = entityMessagePacket->args.get(0);
        bool valid = true;
        if (tracksArg.canConvert(Json::Type::Array)) {
          for (auto const& trackJson : tracksArg.toArray()) {
            if (!trackJson.isType(Json::Type::String) || !assetPathExists(trackJson.toString())) {
              valid = false;
              rejectMessage(strf("invalid music asset path '{}'", trackJson.toString()));
              break;
            }
          }
        } else if (tracksArg.isType(Json::Type::String)) {
          if (!assetPathExists(tracksArg.toString())) {
            valid = false;
            rejectMessage(strf("invalid music asset path '{}'", tracksArg.toString()));
          }
        } else {
          valid = false;
          rejectMessage(strf("invalid playAltMusic argument of type {}", (int)tracksArg.type()));
        }
        if (!valid)
          messageRejected = true;

      } else if (entityMessagePacket->message == "warp" && !entityMessagePacket->args.empty()) {
        Json const& warpArg = entityMessagePacket->args.get(0);
        bool valid = false;
        if (warpArg.isType(Json::Type::String)) {
          try {
            // parseWarpAction throws on malformed input; we just check it parses.
            (void)parseWarpAction(warpArg.toString());
            valid = true;
          } catch (std::exception const& e) {
            rejectMessage(strf("invalid warp action '{}': {}", warpArg.toString(), e.what()));
          }
        } else {
          rejectMessage(strf("non-string warp argument of type {}", (int)warpArg.type()));
        }
        if (!valid)
          messageRejected = true;

      } else if (entityMessagePacket->message == "queueRadioMessage" && !entityMessagePacket->args.empty()) {
        Json const& configArg = entityMessagePacket->args.get(0);
        bool valid = false;
        try {
          // createRadioMessage throws RadioMessageDatabaseException on invalid input
          // (unknown messageId, missing required fields, etc.).
          (void)Root::singleton().radioMessageDatabase()->createRadioMessage(configArg);
          valid = true;
        } catch (std::exception const& e) {
          rejectMessage(strf("invalid radio message: {}", e.what()));
        }
        if (!valid)
          messageRejected = true;
      }

      if (messageRejected)
        continue;

      if (entityMessagePacket->entityId.is<String>()
          && m_worldStorage->uniqueEntityLoadPending(entityMessagePacket->entityId.get<String>())) {
        m_pendingUniqueClientMessages.append({clientId, entityMessagePacket});
        continue;
      }
      deliverUniqueEntityMessage(clientId, entityMessagePacket, canInteract);

    } else if (auto entityMessageResponsePacket = as<EntityMessageResponsePacket>(packet)) {
      if (!m_entityMessageResponses.contains(entityMessageResponsePacket->uuid))
        Logger::warn("EntityMessageResponse received for unknown context [{}]!", entityMessageResponsePacket->uuid.hex());
      else {
        auto response = m_entityMessageResponses.take(entityMessageResponsePacket->uuid).second;
        if (response.is<ConnectionId>()) {
          if (auto clientInfo = m_clientInfo.value(response.get<ConnectionId>()))
            clientInfo->outgoingPackets.append(std::move(entityMessageResponsePacket));
        } else {
          if (entityMessageResponsePacket->response.isRight())
            response.get<RpcPromiseKeeper<Json>>().fulfill(entityMessageResponsePacket->response.right());
          else
            response.get<RpcPromiseKeeper<Json>>().fail(entityMessageResponsePacket->response.left());
        }
      }
    } else if (auto pingPacket = as<PingPacket>(packet)) {
      clientInfo->outgoingPackets.append(make_shared<PongPacket>(pingPacket->time));

    } else if (auto updateWorldProperties = as<UpdateWorldPropertiesPacket>(packet)) {
      if (canModify) {
        // Kae: Properties set to null (nil from Lua) should be erased instead of lingering around
        for (auto& pair : updateWorldProperties->updatedProperties) {
          if (pair.second.isNull())
            m_worldProperties.erase(pair.first);
          else
            m_worldProperties[pair.first] = pair.second;
        }
        for (auto const& pair : m_clientInfo)
          pair.second->outgoingPackets.append(make_shared<UpdateWorldPropertiesPacket>(updateWorldProperties->updatedProperties));
      }
    } else if (auto updateWorldTemplate = as<UpdateWorldTemplatePacket>(packet)) {
      if (!clientInfo->info->admin)
        continue; // nuh-uh!

      auto newWorldTemplate = make_shared<WorldTemplate>(updateWorldTemplate->templateData);
      setTemplate(newWorldTemplate);
      // setTemplate re-adds all clients currently, update clientInfo
      clientInfo = m_clientInfo.get(clientId);
    } else {
      Logger::warn("UniverseServer: Dropping unexpected {} packet from client",
          PacketTypeNames.getRight(packet->type()));
    }
  }
  flushPendingTemplateRebind();
}

List<PacketPtr> WorldServer::getOutgoingPackets(ConnectionId clientId) {
  auto const& clientInfo = m_clientInfo.get(clientId);
  if (clientInfo->subWorldId == MainClientWorldId) {
    return std::move(clientInfo->outgoingPackets);
  } else {
    return {make_shared<ClientSubWorldPackets>(clientInfo->subWorldId,std::move(clientInfo->outgoingPackets))};
  }
}

bool WorldServer::sendPacket(ConnectionId clientId, PacketPtr const& packet) {
  if (auto clientInfo = m_clientInfo.ptr(clientId)) {
    clientInfo->get()->outgoingPackets.append(packet);
    return true;
  }
  return false;
}

Maybe<ChainableJsonMessageResponse> WorldServer::receiveMessage(ConnectionId fromConnection, String const& message, JsonArray const& args) {
  STAR_TRACE_ZONE("WorldServer script message");
  ExplorationProfile::Scope timing(m_explorationProfile.get(), "story.world.message");
  Maybe<ChainableJsonMessageResponse> result;
  for (auto& p : m_scriptContexts) {
    result = p.second->handleMessage(message, fromConnection == ServerConnectionId, args);
    if (result)
      break;
  }
  return result;
}

WorldServerFidelity WorldServer::fidelity() const {
  return m_fidelity;
}

void WorldServer::setFidelity(WorldServerFidelity fidelity) {
  m_fidelity = fidelity;
  m_fidelityConfig = m_serverConfig.get("fidelitySettings").get(WorldServerFidelityNames.getRight(m_fidelity));
}

bool WorldServer::shouldExpire() {
  if (!m_clientInfo.empty()) {
    m_expiryTimer.reset();
    return false;
  }

  return m_expiryTimer.ready();
}

void WorldServer::setExpiryTime(float expiryTime) {
  m_expiryTimer = GameTimer(expiryTime);
}

float WorldServer::expiryTime() {
  return m_expiryTimer.timer;
}

List<EntityId> WorldServer::entityIds() const {
  return m_entityMap->entityIds();
}

void WorldServer::setUpdateProfilingEnabled(bool enabled) {
  m_updateProfilingEnabled = enabled;
  m_updateProfile = {};
  m_worldStorage->setGenerationProfilingEnabled(enabled);
}

void WorldServer::setLogicalPlayerFocus(List<SectorPlayerFocus> focus) {
  if (m_worldStorage)
    m_worldStorage->setLogicalPlayerFocus(std::move(focus));
}

Json WorldServer::updateProfilingData() const {
  static_assert(sizeof(UpdateProfileStageNames) / sizeof(*UpdateProfileStageNames) == UpdateProfileStageCount);
  JsonObject profile;
  for (size_t i = 0; i < UpdateProfileStageCount; ++i) {
    auto const& timing = m_updateProfile[i];
    JsonObject stage;
    stage.set("samples", timing.samples);
    stage.set("totalMilliseconds", timing.totalSeconds * 1000.0);
    stage.set("meanMilliseconds", timing.samples ? timing.totalSeconds * 1000.0 / timing.samples : 0.0);
    stage.set("maximumMilliseconds", timing.maximumSeconds * 1000.0);
    profile.set(UpdateProfileStageNames[i], std::move(stage));
  }
  profile.set("worldGenerationStages", m_worldStorage->generationProfilingData());
  return profile;
}

void WorldServer::recordPerformanceTick(double busySeconds, double idleSeconds) {
  if (!m_performanceOverlayActive || !WorldPerformanceOverlay::enabled()
      || m_performanceOverlayGeneration != WorldPerformanceOverlay::generation())
    return;

  auto& snapshot = m_performanceWindow;
  snapshot.tickBusyMilliseconds[snapshot.ticks % WorldPerformanceTickHistory] = busySeconds * 1000.0;
  ++snapshot.ticks;
  snapshot.busySeconds += busySeconds;
  snapshot.idleSeconds += idleSeconds;
  snapshot.maximumTickMilliseconds = max(snapshot.maximumTickMilliseconds, busySeconds * 1000.0);
  if (busySeconds > ServerGlobalTimestep) {
    ++snapshot.overBudgetTicks;
    snapshot.excessTickMilliseconds += (busySeconds - ServerGlobalTimestep) * 1000.0;
  }
}

void WorldServer::recordSectorHeatMapTick(double busySeconds) {
  // Extra 1 S1 — gated entirely by SectorHeatMapExtra::enabled (OFF = zero Extra sampling).
  if (!SectorHeatMapExtra::enabled())
    return;

  float busyFraction = ServerGlobalTimestep > 0
      ? clamp((float)(busySeconds / ServerGlobalTimestep), 0.0f, 1.0f) : 0.0f;
  SectorHeatMapExtra::noteWorldThreadLoad(busyFraction);

  Maybe<Vec2S> anchor;
  size_t activeCount = 0;
  for (auto const& pair : m_clientInfo) {
    if (!pair.second->info || !pair.second->info->local)
      continue;
    for (auto const& sector : pair.second->activeSectors) {
      SectorHeatMapExtra::noteSectorLoaded(sector[0], sector[1]);
      ++activeCount;
    }
    if (!anchor) {
      // Sector threads add entities under the live lock. Nothing else here is
      // shared with them, so do not hold it for the rest of the sample.
      LogicalWindowLiveGuard liveGuard(m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
      if (auto player = get<Player>(pair.second->clientState.playerId())) {
        if (auto sector = m_worldStorage->sectorForPosition(Vec2I(player->position())))
          anchor = *sector;
      }
    }
  }

  // Light proxy: distribute this tick's busy time across active sectors so the
  // CPU view lights loaded cells even before generation hooks fire.
  if (activeCount > 0 && busySeconds > 0) {
    float share = (float)(busySeconds / activeCount);
    for (auto const& pair : m_clientInfo) {
      if (!pair.second->info || !pair.second->info->local)
        continue;
      for (auto const& sector : pair.second->activeSectors)
        SectorHeatMapExtra::noteSectorCpuTick(sector[0], sector[1], share);
    }
  }

  // S2: generation/prefetch queue weights per sector (gated inside).
  m_worldStorage->sampleSectorHeatMapQueues();

  if (anchor)
    SectorHeatMapExtra::publishViewport((*anchor)[0], (*anchor)[1]);
  else
    SectorHeatMapExtra::publishViewport(0, 0);
}

bool WorldServer::performanceOverlayActive() const {
  return m_performanceOverlayActive && WorldPerformanceOverlay::enabled()
      && m_performanceOverlayGeneration == WorldPerformanceOverlay::generation();
}

bool WorldServer::performanceSnapshotDue() const {
  return m_performanceOverlayActive && WorldPerformanceOverlay::enabled()
      && m_performanceOverlayGeneration == WorldPerformanceOverlay::generation()
      && Time::monotonicTime() - m_performanceWindowStart >= 1.0;
}

void WorldServer::publishPerformanceSnapshot() {
  if (!performanceSnapshotDue())
    return;

  double now = Time::monotonicTime();
  auto& snapshot = m_performanceWindow;
  auto queue = m_worldStorage->generationQueueSnapshot(0.1);
  snapshot.queuedSectors = queue.queuedSectors;
  snapshot.prefetchedSectors = queue.prefetchedSectors;
  snapshot.overdueSectors = queue.overdueSectors;
  snapshot.oldestQueuedMilliseconds = queue.oldestQueuedSeconds * 1000.0;
  snapshot.maximumQueuedMilliseconds = queue.maximumQueuedSeconds * 1000.0;
  snapshot.peakQueuedSectors = queue.peakQueuedSectors;
  snapshot.lateCompletedSectors = queue.lateCompletedSectors;
  LogicalGenerationMetrics::setLogicalWindow(m_worldStorage->logicalWindowPreviewEnabled());
  snapshot.generationMetrics = LogicalGenerationMetrics::takeSnapshot(now - m_performanceWindowStart);
  if (!snapshot.generationMetrics.logicalWindow) {
    snapshot.generationMetrics.maxQueueDepth = queue.queuedSectors;
    snapshot.generationMetrics.oldestQueueAgeMilliseconds = queue.oldestQueuedSeconds * 1000.0;
  }
  if (snapshot.generationMetrics.enabled) {
    try {
      String directory = Root::singleton().toStoragePath("logs/logical-generation");
      File::makeDirectoryRecursive(directory);
      String fileName = m_worldId.replace("/", "_").replace("\\", "_").replace(":", "_");
      String path = File::relativeTo(directory, fileName + ".jsonl");
      JsonObject line;
      line["worldId"] = m_worldId;
      line["logicalWindow"] = snapshot.generationMetrics.logicalWindow;
      line["windowSeconds"] = snapshot.generationMetrics.windowSeconds;
      line["sectorsAdvanced"] = (int64_t)snapshot.generationMetrics.sectorsAdvanced;
      line["sectorsCompleted"] = (int64_t)snapshot.generationMetrics.sectorsCompleted;
      line["completedPerSecond"] = snapshot.generationMetrics.completedPerSecond;
      line["logicalThreads"] = (int64_t)snapshot.generationMetrics.logicalThreads;
      line["peakGeneratingThreads"] = (int64_t)snapshot.generationMetrics.peakGeneratingThreads;
      line["maxQueueDepth"] = (int64_t)snapshot.generationMetrics.maxQueueDepth;
      line["oldestQueueAgeMilliseconds"] = snapshot.generationMetrics.oldestQueueAgeMilliseconds;
      line["neighborWaitMilliseconds"] = snapshot.generationMetrics.neighborWaitMilliseconds;
      line["neighborWaitSamples"] = (int64_t)snapshot.generationMetrics.neighborWaitSamples;
      line["commitMilliseconds"] = snapshot.generationMetrics.commitMilliseconds;
      line["commitSamples"] = (int64_t)snapshot.generationMetrics.commitSamples;
      line["sectorMilliseconds"] = snapshot.generationMetrics.sectorMilliseconds;
      line["sectorSamples"] = (int64_t)snapshot.generationMetrics.sectorSamples;
      line["baseTilesMilliseconds"] = snapshot.generationMetrics.stageMilliseconds[0];
      line["microDungeonsMilliseconds"] = snapshot.generationMetrics.stageMilliseconds[1];
      line["caveLiquidMilliseconds"] = snapshot.generationMetrics.stageMilliseconds[2];
      line["finalizeMilliseconds"] = snapshot.generationMetrics.stageMilliseconds[3];
      line["baseTilesSamples"] = (int64_t)snapshot.generationMetrics.stageSamples[0];
      line["microDungeonsSamples"] = (int64_t)snapshot.generationMetrics.stageSamples[1];
      line["caveLiquidSamples"] = (int64_t)snapshot.generationMetrics.stageSamples[2];
      line["finalizeSamples"] = (int64_t)snapshot.generationMetrics.stageSamples[3];
      JsonArray threads;
      for (auto const& row : snapshot.generationMetrics.threadQueues) {
        threads.append(JsonObject{{"regionX", (int64_t)row.regionX}, {"regionY", (int64_t)row.regionY},
            {"depth", (int64_t)row.depth}, {"oldestAgeMilliseconds", row.oldestAgeMilliseconds}});
      }
      line["threadQueues"] = std::move(threads);
      String previous;
      if (File::isFile(path))
        previous = File::readFileString(path);
      File::writeFile(previous + Json(std::move(line)).printJson(0, true) + "\n", path);
    } catch (std::exception const& e) {
      Logger::warn("Logical generation metrics JSONL failed: {}", e.what());
    }
  }
  snapshot.detailed = m_performanceDetailed;
  double accounted = 0;
  for (size_t i = 0; i < static_cast<size_t>(WorldPerformanceCategory::Idle); ++i)
    accounted += snapshot.seconds[i];
  if (accounted > snapshot.busySeconds && accounted > 0) {
    double correction = snapshot.busySeconds / accounted;
    for (size_t i = 0; i < static_cast<size_t>(WorldPerformanceCategory::Idle); ++i)
      snapshot.seconds[i] *= correction;
  } else {
    snapshot.seconds[static_cast<size_t>(WorldPerformanceCategory::Other)] += snapshot.busySeconds - accounted;
  }
  snapshot.seconds[static_cast<size_t>(WorldPerformanceCategory::Idle)] = snapshot.idleSeconds;
  snapshot.windowSeconds = now - m_performanceWindowStart;
  snapshot.capturedAt = now;
  snapshot.worldId = m_worldId;
  WorldPerformanceOverlay::publish(std::move(snapshot));
  m_performanceWindow = {};
  m_performanceWindowStart = now;
}

void WorldServer::retryPendingUniqueLoads() {
  m_worldStorage->pumpUniqueIndex(false);

  auto finds = take(m_pendingUniqueFinds);
  for (auto const& pending : finds) {
    auto clientInfo = m_clientInfo.value(pending.clientId);
    if (!clientInfo)
      continue;
    Maybe<Vec2F> position;
    if (!m_worldStorage->tryFindUniqueEntity(pending.uniqueId, position))
      m_pendingUniqueFinds.append(pending);
    else
      clientInfo->outgoingPackets.append(make_shared<FindUniqueEntityResponsePacket>(pending.uniqueId, position));
  }

  auto messages = take(m_pendingUniqueClientMessages);
  for (auto const& pending : messages) {
    if (!m_clientInfo.contains(pending.clientId))
      continue;
    if (pending.packet->entityId.is<String>()
        && m_worldStorage->uniqueEntityLoadPending(pending.packet->entityId.get<String>())) {
      m_pendingUniqueClientMessages.append(pending);
      continue;
    }
    bool canInteract = connectionHasPermission(pending.clientId, WorldPermissionType::Interact);
    deliverUniqueEntityMessage(pending.clientId, pending.packet, canInteract);
  }

  auto findPromises = take(m_pendingUniqueFindPromises);
  for (auto& pending : findPromises) {
    Maybe<Vec2F> position;
    if (!m_worldStorage->tryFindUniqueEntity(pending.uniqueId, position))
      m_pendingUniqueFindPromises.append(std::move(pending));
    else if (position)
      pending.promise.fulfill(*position);
    else
      pending.promise.fail("Unknown entity");
  }

  auto serverMessages = take(m_pendingUniqueServerMessages);
  for (auto& pending : serverMessages) {
    if (m_worldStorage->uniqueEntityLoadPending(pending.uniqueId)) {
      m_pendingUniqueServerMessages.append(std::move(pending));
      continue;
    }
    auto entity = m_entityMap->entity(loadUniqueEntity(pending.uniqueId));
    if (!entity) {
      pending.promise.fail("Unknown entity");
    } else if (entity->isMaster()) {
      if (auto resp = entity->receiveMessage(ServerConnectionId, pending.message, pending.args)) {
        if (resp->is<Json>())
          pending.promise.fulfill(resp->get<Json>());
        else
          pending.promise.chain(resp->get<RpcPromise<Json>>());
      } else {
        pending.promise.fail("Message not handled by entity");
      }
    } else {
      auto clientInfo = m_clientInfo.get(connectionForEntity(entity->entityId()));
      Uuid uuid;
      m_entityMessageResponses[uuid] = {clientInfo->clientId, pending.promise};
      clientInfo->outgoingPackets.append(make_shared<EntityMessagePacket>(entity->entityId(), pending.message, pending.args, uuid));
    }
  }
}

void WorldServer::deliverUniqueEntityMessage(ConnectionId clientId, shared_ptr<EntityMessagePacket> const& entityMessagePacket,
    bool canInteract) {
  auto clientInfo = m_clientInfo.value(clientId);
  if (!clientInfo)
    return;

  EntityPtr entity;
  if (entityMessagePacket->entityId.is<EntityId>())
    entity = m_entityMap->entity(entityMessagePacket->entityId.get<EntityId>());
  else
    entity = m_entityMap->entity(loadUniqueEntity(entityMessagePacket->entityId.get<String>()));

  if (!entity) {
    clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(makeLeft("Unknown entity"), entityMessagePacket->uuid));
  } else {
    if (entity->isMaster()) {
      if (canInteract || !connectionHasPermission(entity->originConnection(), WorldPermissionType::Interact)) {
        if (auto response = entity->receiveMessage(clientId, entityMessagePacket->message, entityMessagePacket->args)) {
          if (response->is<Json>())
            clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(makeRight(response->get<Json>()), entityMessagePacket->uuid));
          else {
            // delay the response until this promise is done
            m_entityMessagePromises[entityMessagePacket->uuid] = make_pair(clientId, response->get<RpcPromise<Json>>());
          }
        } else
          clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(makeLeft("Message not handled by entity"), entityMessagePacket->uuid));
      } else
        clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(makeLeft("No interact permissions."), entityMessagePacket->uuid));
    } else if (auto const& ownerInfo = m_clientInfo.value(connectionForEntity(entity->entityId()))) {
      m_entityMessageResponses[entityMessagePacket->uuid] = {ownerInfo->clientId, clientId};
      entityMessagePacket->fromConnection = clientId;
      ownerInfo->outgoingPackets.append(entityMessagePacket);
    }
  }
}

void WorldServer::update(float dt) {
  STAR_TRACE_ZONE("WorldServer update");
  retryPendingUniqueLoads();
  auto logicalThreadingAtStart = Root::singleton().configuration()->get("worldThreading", JsonObject());
  bool logicalPreviewAtStart = logicalThreadingAtStart.getBool("logicalWindowPreview", false);
  m_worldStorage->setLogicalWindowPreview(logicalPreviewAtStart);
  // The live lock covers this update and the short commit. Sector threads
  // keep preparing terrain outside that lock.
  LogicalWindowLiveGuard logicalWindowLiveGuard(logicalPreviewAtStart ? m_worldStorage.get() : nullptr);
  // Preview off with workers: the generation thread writes storage between
  // ticks. This update holds the same lock for the tick.
  PreviewOffGenerationGuard previewOffGenerationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  if (logicalPreviewAtStart)
    m_worldStorage->setLogicalWindowDelta(dt);
  double updateStartedAt = Time::monotonicTime();
  bool wasPerformanceOverlayActive = performanceOverlayActive();
  bool performanceEnabled = WorldPerformanceOverlay::enabled();
  if (performanceEnabled) {
    performanceEnabled = false;
    for (auto const& pair : m_clientInfo) {
      if (pair.second->info->local) {
        performanceEnabled = true;
        break;
      }
    }
  }
  uint64_t performanceGeneration = WorldPerformanceOverlay::generation();
  if (performanceEnabled != m_performanceOverlayActive
      || performanceGeneration != m_performanceOverlayGeneration) {
    m_performanceOverlayActive = performanceEnabled;
    m_performanceOverlayGeneration = performanceGeneration;
    m_performanceDetailed = WorldPerformanceOverlay::detailed();
    m_worldStorage->setPerformanceSamplingEnabled(performanceEnabled);
    LogicalGenerationMetrics::setEnabled(performanceEnabled);
    LogicalGenerationMetrics::setLogicalWindow(logicalPreviewAtStart);
    m_performanceWindow = {};
    m_performanceWindowStart = Time::monotonicTime();
  }
  // The thread only starts its tick clock when this world was already active
  // at the start of the tick. Exclude the activation update from the pie too.
  bool performanceSamplingThisTick = performanceEnabled && wasPerformanceOverlayActive;
  if (m_explorationProfile)
    m_explorationProfile->report();
  ExplorationProfile::Scope updateScope(m_explorationProfile.get(), "serverUpdate");
  bool profileEnabled = m_updateProfilingEnabled || m_explorationProfile || performanceSamplingThisTick;
  double profileStageStart = profileEnabled ? Time::monotonicTime() : 0.0;
  auto recordProfileStage = [&](UpdateProfileStage stage) {
    if (!profileEnabled)
      return;

    double now = Time::monotonicTime();
    double elapsed = now - profileStageStart;
    if (m_updateProfilingEnabled) {
      auto& timing = m_updateProfile[static_cast<size_t>(stage)];
      ++timing.samples;
      timing.totalSeconds += elapsed;
      timing.maximumSeconds = max(timing.maximumSeconds, elapsed);
    }
    if (m_explorationProfile)
      m_explorationProfile->record(UpdateProfileStageNames[static_cast<size_t>(stage)], elapsed);
    if (performanceSamplingThisTick) {
      WorldPerformanceCategory category = WorldPerformanceCategory::Other;
      if (stage == UpdateProfileStage::Entities) {
        elapsed = max(0.0, elapsed - m_performanceEntitySecondsThisTick);
      } else if (stage == UpdateProfileStage::ScriptContexts) {
        category = WorldPerformanceCategory::WorldScripts;
      } else if (stage == UpdateProfileStage::WorldStorageGeneration) {
        category = WorldPerformanceCategory::Generation;
      } else if (stage == UpdateProfileStage::WorldStorageTick) {
        category = WorldPerformanceCategory::Storage;
      }
      m_performanceWindow.seconds[static_cast<size_t>(category)] += elapsed;
    }
    profileStageStart = now;
  };

  m_currentTime += dt;
  ++m_currentStep;
  applyPendingBiomeChanges();
  applyPendingCentralStructure();
  for (auto const& pair : m_clientInfo) {
    pair.second->interpolationTracker.update(m_currentTime);
    if (pair.second->clientState.netCompatibilityRules().version() < 20) {
      auto canModify = connectionHasPermission(pair.first, WorldPermissionType::Build);
      if (pair.second->couldModify != canModify) {
        // permissions changed; update the client's tile protection so they know
        if (canModify) {
          for (auto const& dungeonId : NoPermissionProtectedDungeonIds) {
            if (!m_protectedDungeonIds.contains(dungeonId))
              pair.second->outgoingPackets.append(make_shared<UpdateTileProtectionPacket>(dungeonId, false));
          }
        } else {
          for (auto const& dungeonId : NoPermissionProtectedDungeonIds) {
            pair.second->outgoingPackets.append(make_shared<UpdateTileProtectionPacket>(dungeonId, true));
          }
        }
      }
      pair.second->couldModify = canModify;
    }
  }

  List<WorldAction> triggeredActions;
  eraseWhere(m_timers, [&triggeredActions, dt](pair<float, WorldAction>& timer) {
      if ((timer.first -= dt) <= 0) {
        triggeredActions.append(timer.second);
        return true;
      }
      return false;
    });
  for (auto const& action : triggeredActions)
    action(this);

  m_spawner.update(dt);

  bool doBreakChecks = m_tileEntityBreakCheckTimer.wrapTick(m_currentTime) && m_needsGlobalBreakCheck;
  if (doBreakChecks)
    m_needsGlobalBreakCheck = false;

  recordProfileStage(UpdateProfileStage::SetupAndActions);

  // Shared by W-ws-3 (sector object tick) and W-ws-spawn (intent barrier).
  auto threadingJson = Root::singleton().configuration()->get("worldThreading", JsonObject());
  auto regionalSim = RegionalSimConfig::fromWorldThreadingJson(threadingJson);
  // OT-493 Cap flip: packaged omitted keys default ON. Explicit false opts out.
  // tipFIRE plate may still set gates explicitly; LocalShadow handoff below.
  syncWiringGatesFromConfig(threadingJson);

  // W-ws-4 / W-ws-3 skip set — lives past the entities zone for spawn + process.
  HashSet<EntityId> sectorOwnedSkip;
  // OT-502 A: sector-owned outputs written after owner Fase A/B (entities/messages).
  LateOutputDirtySet lateOutputDirty;
  // Closes this world's window if update unwinds while the locals are alive.
  LateOutputMarkingScope lateOutputMarkingScope(m_lateOutputMarking);
  // W-ws-4 residual: this-step captures flushed into m_wiringBindingUsePrior after entities.
  HashMap<EntityId, ScriptBindingUse> wiringBindingUseCurrent;
  // F2/F3: owner async ticks + residual may write captures concurrently.
  Mutex wiringBindingUseMutex;
  bool wiringAdmissionPath = false;
  bool spawnAppliedInDriver = false;
  // F4: merge Fase A/B results from owner regions; commit after sector-step barrier.
  bool wiringOwnerPhaseABPath = false;
  // Fase B lists only changed inputs. Start from the last committed levels so
  // an unchanged true input stays in the next prior. Peer publish is unchanged.
  SectorNodeRead phaseNodeReadAccum;
  seedNodeReadFromPrior(phaseNodeReadAccum, m_wiringNodeReadPrior);
  SectorWirePublish phasePublishAccum;
  Mutex phaseMergeMutex;
  // F5 Cap KEEP: when async fences pending, liquids/falling may run before join
  // (overlap with owners). Skip the later identical passes if already done.
  bool orchestratorOverlapLiquidsDone = false;
  bool orchestratorOverlapFallingDone = false;

  List<EntityId> toRemove;
  m_performanceEntitySecondsThisTick = 0;
  {
    // OT-489 Cap KEEP: open/close entities around Object Lua fence waits so the
    // barrier zone is a sibling of "WorldServer entities" (F5 r_entities gate).
    // Softcite @d0c53528: nested barrier was ~55% of T_entities with ¬AV.
#ifdef STAR_ENABLE_TRACY
    TracyCZoneCtx wsEntitiesCtx{};
    bool wsEntitiesZoneOn = false;
    auto openWsEntitiesZone = [&]() {
      if (wsEntitiesZoneOn)
        return;
      STAR_TRACE_ZONE_BEGIN(ctx, "WorldServer entities");
      wsEntitiesCtx = ctx;
      wsEntitiesZoneOn = true;
    };
    auto closeWsEntitiesZone = [&]() {
      if (!wsEntitiesZoneOn)
        return;
      STAR_TRACE_ZONE_END(wsEntitiesCtx);
      wsEntitiesZoneOn = false;
    };
#else
    auto openWsEntitiesZone = []() {};
    auto closeWsEntitiesZone = []() {};
#endif
    openWsEntitiesZone();
    // The zone is closed by hand around the fence waits. If an exception leaves
    // this block, close it here so a Tracy build does not keep it open.
    struct WsEntitiesZoneGuard {
      decltype(closeWsEntitiesZone)& close;
      ~WsEntitiesZoneGuard() { close(); }
    } wsEntitiesZoneGuard{closeWsEntitiesZone};
    TileRevisionScope revisionScope(TileRevisionCause::Entity, m_tileArray->revisionTrackingEnabled());
    bool npcDetails = m_explorationProfile && m_explorationProfile->npcDetailsEnabled();
    uint64_t updatedNpcs = 0;
    WorldPerformanceCategory entityGroup = WorldPerformanceCategory::OtherEntities;
    bool groupStarted = false;
    double groupStart = 0;
    auto flushEntityGroup = [&](double now) {
      if (groupStarted) {
        double elapsed = max(0.0, now - groupStart);
        m_performanceEntitySecondsThisTick += elapsed;
        m_performanceWindow.seconds[static_cast<size_t>(entityGroup)] += elapsed;
      }
    };

    // OT-493 Cap flip: packaged regionalSim default on → admit/planTicks path.
    // Explicit off never admit/planTicks / empty skip (oráculo).
    // W-ws-4 (wiringAdmissionEnabled): admitOpen BindingId + runStep caller.
    // Else W-ws-3: allowlist name path (unchanged when admission flag off).
    auto tickSectorObject = [&](ObjectPtr const& object) {
      if (!object)
        return;
      auto run = [&] {
        object->update(dt, m_currentStep);
        if (doBreakChecks
            && regionActive(RectI::integral(object->metaBoundBox().translated(object->position())).padded(WorldSectorSize)))
          object->checkBroken();
        updateTileEntityTiles(object);
        if (object->shouldDestroy() && object->entityMode() == EntityMode::Master)
          toRemove.append(object->entityId());
      };
      // EntityScope binds Entity& (virtual base). That cast is the fault at
      // 1428:88 when the owner runs this lambda. Profiling is off by default,
      // and then the reference is unused — do not form it.
      if (auto* profile = m_explorationProfile.get()) {
        ExplorationProfile::EntityScope entityProfile(profile, *object);
        run();
      } else {
        run();
      }
    };

    if (regionalSim.mode != RegionalSimMode::Off && wiringAdmissionEnabled()) {
      wiringAdmissionPath = true;
      List<AdmissionClassifyInput> admitInputs;
      m_entityMap->forAllEntities([&](EntityPtr const& entity) {
          if (entity->entityType() != EntityType::Object || !entity->isMaster())
            return;
          AdmissionClassifyInput in;
          in.master = true;
          in.type = EntityType::Object;
          EntityId id = entity->entityId();
          if (auto prior = m_wiringBindingUsePrior.ptr(id))
            in.use = *prior;
          else {
            in.use.entityId = id;
            // Empty used → first step counts as supported (admitOpen).
          }
          in.use.entityId = id;
          admitInputs.append(std::move(in));
        }, [](EntityPtr const& a, EntityPtr const& b) {
          return a->entityType() < b->entityType();
        });

      auto part = classifyOpenAdmissions(true, admitInputs);
      addWiringResidualDenied(part.residualDenied);
      for (auto id : part.sectorOwnedIds)
        sectorOwnedSkip.add((EntityId)id);

      WireMutateQueue wireMutateQueue;
      IntentQueue spawnIntentQueue;

      auto storeWiringBindingUse = [&](EntityId id, ScriptBindingUse use) {
        MutexLocker lock(wiringBindingUseMutex);
        wiringBindingUseCurrent[id] = std::move(use);
      };

      // OT-492 / W-object-spawn: arm IntentHop queues around sectorOwned Object ticks.
      // Cap KEEP: queues are step-local; mode off never reaches this path.
      auto armSectorIntentContexts = [&](ObjectPtr const& object) {
        auto sector = sectorIndexForTile(object->tilePosition());
        object->setSectorSpawnIntentContext(&spawnIntentQueue, (uint64_t)m_currentStep, sector, true);
        object->setSectorWireMutateContext(&wireMutateQueue, (uint64_t)m_currentStep, sector, true);
      };
      auto clearSectorIntentContexts = [](ObjectPtr const& object) {
        object->clearSectorSpawnIntentContext();
        object->clearSectorWireMutateContext();
      };

      SectorStepHooks hooks;
      hooks.scripts = [&]() {
        for (auto id : part.sectorOwnedIds) {
          auto entity = m_entityMap->entity((EntityId)id);
          if (!entity)
            continue;
          auto object = as<Object>(entity);
          if (!object)
            continue;
          // Capture BindingId notes during sectorOwned scripts → next-step prior.
          beginWiringBindingCapture(id);
          armSectorIntentContexts(object);
          {
            // Same-region callScriptedEntity stays inline. Cross-region queues
            // on this guard and is not applied.
            ObjectScriptCallGuard callGuard((int64_t)object->entityId(), object->tilePosition(), (uint64_t)m_currentStep);
            tickSectorObject(object);
          }
          clearSectorIntentContexts(object);
          storeWiringBindingUse((EntityId)id, endWiringBindingCapture());
        }
      };
      hooks.applyWireMutate = [&]() {
        auto wireIntents = drainWire(wireMutateQueue);
        for (auto const& intent : wireIntents) {
          WireNode localNode{intent.direction, intent.localNode};
          WireConnection remoteConnection{intent.remoteTile, intent.remoteNode};
          WireDirection remoteDirection = otherWireDirection(intent.direction);
          WireNode remoteNode{remoteDirection, intent.remoteNode};
          WireConnection localConnection{intent.localTile, intent.localNode};
          for (auto source : atTile<WireEntity>(intent.localTile)) {
            for (auto target : atTile<WireEntity>(intent.remoteTile)) {
              if (intent.op == WireMutateOp::Connect) {
                source->addNodeConnection(localNode, remoteConnection);
                target->addNodeConnection(remoteNode, localConnection);
              } else {
                source->removeNodeConnection(localNode, remoteConnection);
                target->removeNodeConnection(remoteNode, localConnection);
              }
            }
          }
        }
      };
      hooks.applySpawn = [&]() {
        auto spawnIntents = drainSpawnIntent(spawnIntentQueue);
        auto objectDatabase = Root::singleton().objectDatabase();
        for (auto const& intent : spawnIntents) {
          try {
            if (intent.kind == SpawnIntentKind::SpawnItem) {
              // OT-492: options may carry worldPosition / velocity / itemDescriptor meta.
              Vec2F pos = Vec2F(intent.tile);
              Maybe<Vec2F> velocity;
              Maybe<float> intangible;
              ItemDescriptor descriptor;
              if (intent.options) {
                if (intent.options.contains("worldPosition"))
                  pos = jsonToVec2F(intent.options.get("worldPosition"));
                if (intent.options.contains("initialVelocity"))
                  velocity = jsonToVec2F(intent.options.get("initialVelocity"));
                if (intent.options.contains("intangibleTime"))
                  intangible = intent.options.getFloat("intangibleTime");
                if (intent.options.contains("itemDescriptor")) {
                  descriptor = ItemDescriptor(intent.options.get("itemDescriptor"));
                } else {
                  JsonObject params;
                  for (auto const& p : intent.options.toObject()) {
                    if (p.first == "worldPosition" || p.first == "initialVelocity"
                        || p.first == "intangibleTime" || p.first == "itemDescriptor")
                      continue;
                    params[p.first] = p.second;
                  }
                  descriptor = ItemDescriptor(intent.itemName, intent.count, params);
                }
              } else {
                descriptor = ItemDescriptor(intent.itemName, intent.count, JsonObject());
              }
              if (auto itemDrop = ItemDrop::createRandomizedDrop(descriptor, pos)) {
                if (velocity)
                  itemDrop->setVelocity(*velocity);
                if (intangible)
                  itemDrop->setIntangibleTime(*intangible);
                addEntity(itemDrop);
              }
            } else if (intent.kind == SpawnIntentKind::PlaceObject) {
              Direction direction = Direction::Right;
              if (intent.options && intent.options.getInt("direction", 1) < 0)
                direction = Direction::Left;
              Json parameters = intent.options ? intent.options : JsonObject();
              if (auto placed = objectDatabase->createForPlacement(this, intent.itemName, intent.tile, direction, parameters))
                addEntity(placed);
            } else if (intent.kind == SpawnIntentKind::BreakObject) {
              bool smash = intent.options ? intent.options.getBool("smash", false) : false;
              Maybe<EntityId> targetId;
              if (intent.options && intent.options.contains("targetEntityId"))
                targetId = (EntityId)intent.options.getInt("targetEntityId");
              if (targetId) {
                if (auto entity = m_entityMap->entity(*targetId)) {
                  if (auto object = as<Object>(entity))
                    object->breakObject(smash);
                }
              } else {
                for (auto object : atTile<Object>(intent.tile)) {
                  object->breakObject(smash);
                  break;
                }
              }
            }
          } catch (StarException const& e) {
            Logger::warn("W-ws-4: failed applying spawn intent kind {} from entity {}: {}",
                (int)intent.kind, intent.sourceEntityId, outputException(e, false));
          }
        }
      };
      hooks.applyBatch = []() {};
      hooks.batchEnqueuedWireMutate = []() { return false; };
      hooks.inboxLocal = []() {};
      hooks.schedule = []() {};
      hooks.phaseA = []() {};
      hooks.phaseB = []() {};
      hooks.censusVisible = []() {};
      hooks.censusPublish = []() {};
      hooks.heat = []() {};

      SectorStepInput stepIn;
      // MSVC: Maybe<unsigned> has explicit operator bool — do not assign to bool raw.
      stepIn.wiringUpdateThisStep = (bool)shouldRunThisStep("wiringUpdate");

      // OT-484 F3/F4 Cap KEEP: with handoff on, Object ticks (+ optional Fase A/B)
      // run on the owner of their logical region (2×2). Scripts hook only covers
      // orphans. F2 async joins at end-entities barrier. Handoff off → legado WT.
      auto runWiringStep = [&]() { runStepIfOn(/*regionalSimOff=*/false, stepIn, hooks); };

      // F4 only arms processExcluding when handoff+ownerPhaseAB actually run
      // Fase A/B on owners (OT-474: excluding without apply starves evaluate).
      bool const ownerPhaseAB =
          wiringOwnerPhaseABEnabled() && wiringRegionStepHandoffEnabled();

      // Claimed for owner (or WT fallback) — scripts hook must skip even if F2
      // async has not finished the owner tick yet (¬double update).
      HashSet<EntityId> claimedOwnerIds;
      if (wiringRegionStepHandoffEnabled()) {
        if (m_regionStepHandoff) {
          auto const& handoff = m_regionStepHandoff;
          if (ownerPhaseAB)
            wiringOwnerPhaseABPath = true;
          WorldRegionPartition partition(m_geometry);
          HashMap<Vec2U, List<EntityId>> ownedByRegion;
          List<EntityId> orphanIds;
          for (auto id : part.sectorOwnedIds) {
            auto entity = m_entityMap->entity((EntityId)id);
            if (!entity) {
              orphanIds.append((EntityId)id);
              continue;
            }
            auto tile = Vec2I(entity->position().floor());
            if (auto r = partition.regionForPosition(tile))
              ownedByRegion[*r].append((EntityId)id);
            else
              orphanIds.append((EntityId)id);
          }

          for (auto const& regionPair : ownedByRegion.pairs()) {
            Vec2U const region = regionPair.first;
            List<EntityId> const regionIds = regionPair.second;
            bool const wiringThisStep = stepIn.wiringUpdateThisStep;
            auto tickRegionStep =
                [this, regionIds, wiringThisStep, ownerPhaseAB, tickSectorObject, storeWiringBindingUse,
                    &phaseNodeReadAccum, &phasePublishAccum, &phaseMergeMutex,
                    armSectorIntentContexts, clearSectorIntentContexts]() {
                  // Copy the tick/arm lambdas. A by-ref capture points at the
                  // world thread's stack; applyCommand runs this step on the
                  // owner, and that stack slot is not part of the entity-map
                  // lock. The 3356edff retest faulted in the copied call at
                  // StarWorldServer.cpp:1428:88 (EntityScope / profile load).
                  // EntityMap is not concurrent. Owners used to copy EntityPtr
                  // outside the Lua lock while another owner's Object::update
                  // mutated the map. Lookup, intent arm and Fase A/B map reads
                  // share that lock for the whole step.
                  RecursiveMutexLocker entityMapAffinity(m_wiringLuaScriptAffinity);
                  for (auto id : regionIds) {
                    auto entity = m_entityMap->entity(id);
                    if (!entity)
                      continue;
                    auto object = as<Object>(entity);
                    if (!object)
                      continue;
                    if (ownerPhaseAB) {
                      object->setSectorNodeReadContext(&m_wiringNodeReadPrior, true);
                      object->setSectorWirePeerContext(&m_wiringWirePublishPrior, true);
                    }
                    beginWiringBindingCapture(id);
                    armSectorIntentContexts(object);
                    {
                      ObjectScriptCallGuard callGuard((int64_t)object->entityId(), object->tilePosition(), (uint64_t)m_currentStep);
                      RecursiveMutexLocker luaAffinity(m_wiringLuaScriptAffinity);
                      tickSectorObject(object);
                    }
                    clearSectorIntentContexts(object);
                    storeWiringBindingUse(id, endWiringBindingCapture());
                    if (ownerPhaseAB) {
                      object->clearSectorNodeReadContext();
                      object->clearSectorWirePeerContext();
                    }
                  }

                  // F4: Fase A/B for this region's admitted WireEntities on owner.
                  if (!(ownerPhaseAB && wiringThisStep))
                    return;

                  STAR_TRACE_ZONE("RegionOwner phaseAB");
                  List<PhaseInput> phaseNodes;
                  HashSet<SectorIndex> batchSectors;
                  HashMap<Vec2I, List<List<WireConnection>>> outputsByTile;
                  double phaseStart = Time::monotonicTime();
                  for (auto id : regionIds) {
                    auto entity = m_entityMap->entity(id);
                    if (!entity)
                      continue;
                    auto* we = as<WireEntity>(entity.get());
                    if (!we)
                      continue;
                    PhaseInput pin;
                    pin.entityId = (int64_t)id;
                    pin.tile = we->tilePosition();
                    pin.sector = sectorIndexForTile(pin.tile);
                    batchSectors.add(pin.sector);
                    size_t inputCount = we->nodeCount(WireDirection::Input);
                    for (size_t i = 0; i < inputCount; ++i) {
                      pin.previousInputs.append(we->nodeState({WireDirection::Input, i}));
                      pin.inputsByNode.append(we->connectionsForNode({WireDirection::Input, i}));
                    }
                    size_t outputCount = we->nodeCount(WireDirection::Output);
                    List<List<WireConnection>> outByNode;
                    for (size_t i = 0; i < outputCount; ++i) {
                      pin.currentOutputs.append(we->nodeState({WireDirection::Output, i}));
                      outByNode.append(we->connectionsForNode({WireDirection::Output, i}));
                    }
                    outputsByTile[pin.tile] = std::move(outByNode);
                    phaseNodes.append(std::move(pin));
                  }
                  if (phaseNodes.empty())
                    return;

                  SectorWirePublish previous;
                  PhaseBorderFn border = [&](SectorIndex s) { return batchSectors.contains(s); };
                  OwnerRegionWirePeerFill peerFill(batchSectors, std::move(outputsByTile), m_entityMap.get());
                  auto phase = runPhase(std::move(phaseNodes), previous, border, &peerFill);
                  for (auto const& ch : phase.changes) {
                    if (auto entity = m_entityMap->entity((EntityId)ch.entityId)) {
                      if (auto object = as<Object>(entity)) {
                        RecursiveMutexLocker luaAffinity(m_wiringLuaScriptAffinity);
                        object->applyInputNodeChange(ch.nodeIndex, ch.level);
                      }
                    }
                  }
                  {
                    MutexLocker lock(phaseMergeMutex);
                    mergePhasePublishInto(phasePublishAccum, phase.publish);
                    mergeNodeReadFromChanges(phaseNodeReadAccum, phase.changes);
                  }
                  for (auto const& s : batchSectors.values()) {
                    SectorHeatMapExtra::noteSectorPhase(
                        s.sx, s.sy, SectorPhaseKind::PhaseB, Time::monotonicTime() - phaseStart);
                  }
                };
            if (handoff(region, tickRegionStep)) {
              for (auto id : regionIds)
                claimedOwnerIds.add(id);
            } else {
              // Handoff refused → WT ticks these Objects once (still skipped in
              // updateAllEntities via sectorOwnedSkip).
              tickRegionStep();
              for (auto id : regionIds)
                claimedOwnerIds.add(id);
            }
          }

          // OT-486 / OT-485: join ALL owner fences once after fan-out, before
          // orphan scripts / residual WT Lua (#321 ¬Object∥Monster). OT-486b:
          // fence wait is CV-backed (¬sleep(1) poll). OT-489: un-nest from
          // WorldServer entities so WT idle wait ¬counts in r_entities.
          if (!m_pendingSectorStepFences.empty() && m_wiringLocalShadowRuntime) {
            closeWsEntitiesZone();
            {
              STAR_TRACE_ZONE("WorldServer sector Object Lua barrier");
              auto* runtime = m_wiringLocalShadowRuntime.get();
              for (auto const& fence : m_pendingSectorStepFences)
                runtime->waitAuthoritativeSectorStepFence(fence);
              m_pendingSectorStepFences.clear();
            }
            openWsEntitiesZone();
          }

          // Scripts phase: only orphans never claimed (no valid region).
          // Same-thread illusion: when owner Fase A/B priors exist, arm the same
          // node-read / WirePeer context used on region owners (cold-start path).
          hooks.scripts = [&]() {
            for (auto id : orphanIds) {
              if (claimedOwnerIds.contains(id))
                continue;
              auto entity = m_entityMap->entity(id);
              if (!entity)
                continue;
              auto object = as<Object>(entity);
              if (!object)
                continue;
              if (ownerPhaseAB) {
                object->setSectorNodeReadContext(&m_wiringNodeReadPrior, true);
                object->setSectorWirePeerContext(&m_wiringWirePublishPrior, true);
              }
              beginWiringBindingCapture(id);
              armSectorIntentContexts(object);
              {
                ObjectScriptCallGuard callGuard((int64_t)object->entityId(), object->tilePosition(), (uint64_t)m_currentStep);
                tickSectorObject(object);
              }
              clearSectorIntentContexts(object);
              if (ownerPhaseAB) {
                object->clearSectorNodeReadContext();
                object->clearSectorWirePeerContext();
              }
              storeWiringBindingUse(id, endWiringBindingCapture());
            }
          };
          // schedule/phaseA/B stay empty here — F4 runs them inside owner step.
          runWiringStep();
        } else {
          runWiringStep();
        }
      } else {
        runWiringStep();
      }
      spawnAppliedInDriver = true;
    } else if (regionalSim.mode != RegionalSimMode::Off) {
      // W-ws-3 — sector-owned Object masters (allowlist) update before updateAllEntities.
      ObjectSimAllowlist allowlist(regionalSim.allowlistNames);
      AllowlistView allow;
      allow.listed = [&allowlist](String const& n) { return allowlist.isAllowed(n); };
      allow.denied = [](String const& n) { return ObjectSimAllowlist::isHardDenied(n); };

      List<SectorObjectTickInput> objectInputs;
      m_entityMap->forAllEntities([&](EntityPtr const& entity) {
          if (entity->entityType() != EntityType::Object || !entity->isMaster())
            return;
          auto object = as<Object>(entity);
          if (!object)
            return;
          SectorObjectTickInput in;
          in.entityId = entity->entityId();
          in.type = EntityType::Object;
          in.master = true;
          in.tile = object->tilePosition();
          auto pos = entity->position();
          in.tileFinite = std::isfinite(pos[0]) && std::isfinite(pos[1])
              && std::abs(pos[0]) < 100000000 && std::abs(pos[1]) < 100000000;
          in.name = object->name();
          in.worldStep = m_currentStep;
          objectInputs.append(std::move(in));
        }, [](EntityPtr const& a, EntityPtr const& b) {
          return a->entityType() < b->entityType();
        });

      auto plan = planTicks(objectInputs, allow);
      for (auto id : plan.skip.admittedThisStep)
        sectorOwnedSkip.add((EntityId)id);

      for (auto const& batch : plan.batches) {
        for (auto id : batch.ids) {
          auto entity = m_entityMap->entity(id);
          if (!entity)
            continue;
          tickSectorObject(as<Object>(entity));
        }
      }
    }

    // OT-485 / OT-486 Cap KEEP: drain any remaining owner fences before residual
    // WT entity Lua (#321). Handoff path usually joined after fan-out above.
    // F5 liquids∥owners deferred — EntityMap/objectQuery ¬safe during owner scripts.
    // OT-489: same un-nest as Object Lua barrier (sibling of entities).
    if (!m_pendingSectorStepFences.empty() && m_wiringLocalShadowRuntime) {
      closeWsEntitiesZone();
      {
        STAR_TRACE_ZONE("WorldServer sector step barrier");
        auto* runtime = m_wiringLocalShadowRuntime.get();
        for (auto const& fence : m_pendingSectorStepFences)
          runtime->waitAuthoritativeSectorStepFence(fence);
        m_pendingSectorStepFences.clear();
      }
      openWsEntitiesZone();
    }

    // F4: after owners finish Fase A/B, publish snapshots for next-step scripts.
    // Non-wiring steps skip Fase A/B and leave the accumulators untouched. Keep
    // the previous publish so sector-owned discovery still sees loaded peers.
    // The node-read accumulator was seeded from the last prior, so a wiring
    // step that emits no change for a node still commits that node's last level.
    if (shouldCommitOwnerPhasePriors(wiringOwnerPhaseABPath, (bool)shouldRunThisStep("wiringUpdate"))) {
      MutexLocker lock(phaseMergeMutex);
      m_wiringNodeReadPrior = std::move(phaseNodeReadAccum);
      m_wiringWirePublishPrior = std::move(phasePublishAccum);
    }

    // OT-502 A: after owner Fase A/B commit, mark sector-owned setOutput that
    // happens during entities / messages (railsensor tram, etc.).
    if (wiringOwnerPhaseABPath && shouldRunThisStep("wiringUpdate"))
      m_lateOutputMarking.begin(&sectorOwnedSkip, &lateOutputDirty);

    m_entityMap->updateAllEntities([&](EntityPtr const& entity) {
      // Already ticked as sector-owned Object master this step (W-ws-3 or W-ws-4).
      if (sectorOwnedSkip.contains(entity->entityId()))
        return;

      Maybe<WorldStorage::Sector> previousSector;
      if (m_explorationProfile) {
        auto previousPosition = entity->position();
        if (std::isfinite(previousPosition[0]) && std::isfinite(previousPosition[1])
            && std::abs(previousPosition[0]) < 100000000 && std::abs(previousPosition[1]) < 100000000)
          previousSector = m_worldStorage->sectorForPosition(Vec2I(previousPosition));
      }
      if (npcDetails && entity->entityType() == EntityType::Npc)
        ++updatedNpcs;
      WorldPerformanceCategory category = WorldPerformanceCategory::OtherEntities;
      if (performanceSamplingThisTick) {
        if (entity->entityType() == EntityType::Npc)
          category = WorldPerformanceCategory::Npc;
        else if (entity->entityType() == EntityType::Object)
          category = WorldPerformanceCategory::Object;
        if (!groupStarted || category != entityGroup) {
          double now = Time::monotonicTime();
          flushEntityGroup(now);
          entityGroup = category;
          groupStart = now;
          groupStarted = true;
        }
      }
      double entityStart = performanceSamplingThisTick && m_performanceDetailed ? Time::monotonicTime() : 0;
      ExplorationProfile::EntityScope entityProfile(m_explorationProfile.get(), *entity);
      // W-ws-4 residual: Object masters on the global loop (incl. residual) capture BindingId use.
      if (wiringAdmissionPath && entity->entityType() == EntityType::Object && entity->isMaster()) {
        EntityId id = entity->entityId();
        beginWiringBindingCapture(id);
        {
          Vec2I tile = Vec2I(entity->position().floor());
          if (auto object = as<Object>(entity))
            tile = object->tilePosition();
          ObjectScriptCallGuard callGuard((int64_t)id, tile, (uint64_t)m_currentStep);
          entity->update(dt, m_currentStep);
        }
        {
          MutexLocker lock(wiringBindingUseMutex);
          wiringBindingUseCurrent[id] = endWiringBindingCapture();
        }
      } else {
        entity->update(dt, m_currentStep);
      }

      if (m_explorationProfile) {
        auto position = entity->position();
        if (std::isfinite(position[0]) && std::isfinite(position[1])
            && std::abs(position[0]) < 100000000 && std::abs(position[1]) < 100000000) {
          auto currentSector = m_worldStorage->sectorForPosition(Vec2I(position));
          if (previousSector && currentSector && *previousSector != *currentSector) {
            m_explorationProfile->count("entity.sectorTransfers");
            if (entity->entityType() == EntityType::Monster)
              m_explorationProfile->count("entity.monster.sectorTransfers");
            else if (entity->entityType() == EntityType::Vehicle)
              m_explorationProfile->count("entity.vehicle.sectorTransfers");
            else if (entity->entityType() == EntityType::Stagehand)
              m_explorationProfile->count("entity.stagehand.sectorTransfers");
          }
          if (m_currentStep % 60 == 0) {
            auto bounds = entity->metaBoundBox().translated(position);
            if (bounds.width() > 0 && bounds.height() > 0
                && std::isfinite(bounds.xMin()) && std::isfinite(bounds.xMax())
                && std::isfinite(bounds.yMin()) && std::isfinite(bounds.yMax())) {
              m_explorationProfile->count("entity.footprintSamples");
              auto previousX = std::nextafter(bounds.xMax(), -std::numeric_limits<float>::infinity());
              auto previousY = std::nextafter(bounds.yMax(), -std::numeric_limits<float>::infinity());
              if (std::floor(bounds.xMin() / WorldSectorSize) != std::floor(previousX / WorldSectorSize)
                  || std::floor(bounds.yMin() / WorldSectorSize) != std::floor(previousY / WorldSectorSize)) {
                m_explorationProfile->count("entity.multiSectorFootprints");
                if (entity->entityType() == EntityType::Monster)
                  m_explorationProfile->count("entity.monster.multiSectorFootprints");
                else if (entity->entityType() == EntityType::Vehicle)
                  m_explorationProfile->count("entity.vehicle.multiSectorFootprints");
                else if (entity->entityType() == EntityType::Stagehand)
                  m_explorationProfile->count("entity.stagehand.multiSectorFootprints");
              }
            }
          }
        }
      }

      if (auto tileEntity = as<TileEntity>(entity)) {
        // Only do break checks on objects if all sectors the object touches
        // *and surrounding sectors* are active.  Objects that this object
        // rests on can be up to an entire sector large in any direction.
        if (doBreakChecks && regionActive(RectI::integral(tileEntity->metaBoundBox().translated(tileEntity->position())).padded(WorldSectorSize)))
          tileEntity->checkBroken();
        updateTileEntityTiles(tileEntity);
      }

      if (entity->shouldDestroy() && entity->entityMode() == EntityMode::Master)
        toRemove.append(entity->entityId());
      if (performanceSamplingThisTick && m_performanceDetailed) {
        double elapsed = Time::monotonicTime() - entityStart;
        if (category == WorldPerformanceCategory::Npc) {
          if (elapsed > ServerGlobalTimestep)
            ++m_performanceWindow.slowNpcUpdates;
        } else if (category == WorldPerformanceCategory::Object) {
          if (elapsed > ServerGlobalTimestep) {
            ++m_performanceWindow.slowObjectUpdates;
            worldPerformanceNoteSlowObject(m_performanceWindow, entity->entityId(), entity->name(), elapsed);
          }
        }
      }
    }, [](EntityPtr const& a, EntityPtr const& b) {
      return a->entityType() < b->entityType();
    });
    flushPendingTemplateRebind();
    if (performanceSamplingThisTick)
      flushEntityGroup(Time::monotonicTime());
    if (npcDetails)
      m_explorationProfile->recordNpcPopulation(updatedNpcs);

    // W-ws-4: next admitOpen reads this step's captured BindingId sets (empty ⇒ supported).
    // Cap KEEP: only written on harness admission path; packaged defaults leave prior untouched.
    if (wiringAdmissionPath)
      m_wiringBindingUsePrior = std::move(wiringBindingUseCurrent);
    closeWsEntitiesZone();
  }

  recordProfileStage(UpdateProfileStage::Entities);

  {
    STAR_TRACE_ZONE("WorldServer script contexts");
    for (auto& pair : m_scriptContexts) {
      ExplorationProfile::Scope timing(m_explorationProfile.get(), "story.world.contextUpdate");
      pair.second->update(pair.second->updateDt(dt));
    }
  }

  recordProfileStage(UpdateProfileStage::ScriptContexts);

  updateDamage(dt);
  recordProfileStage(UpdateProfileStage::Damage);

  // W-ws-spawn — coordinator barrier after entity updates / before wiringUpdate.
  // OT-493: packaged regionalSim on → allocate/drain/apply; explicit off skips.
  // W-ws-4 admission path already applied mutate/spawn inside runStep hooks
  // (OT-492 arms Object spawn/wire IntentHop context on sectorOwned ticks).
  // Locked order: WireMutate first, then SpawnIntent.
  if (regionalSim.mode != RegionalSimMode::Off && !spawnAppliedInDriver) {
    WireMutateQueue wireMutateQueue;
    IntentQueue spawnIntentQueue;

    auto wireIntents = drainWire(wireMutateQueue);
    for (auto const& intent : wireIntents) {
      WireNode localNode{intent.direction, intent.localNode};
      WireConnection remoteConnection{intent.remoteTile, intent.remoteNode};
      WireDirection remoteDirection = otherWireDirection(intent.direction);
      WireNode remoteNode{remoteDirection, intent.remoteNode};
      WireConnection localConnection{intent.localTile, intent.localNode};
      for (auto source : atTile<WireEntity>(intent.localTile)) {
        for (auto target : atTile<WireEntity>(intent.remoteTile)) {
          if (intent.op == WireMutateOp::Connect) {
            source->addNodeConnection(localNode, remoteConnection);
            target->addNodeConnection(remoteNode, localConnection);
          } else {
            source->removeNodeConnection(localNode, remoteConnection);
            target->removeNodeConnection(remoteNode, localConnection);
          }
        }
      }
    }

    auto spawnIntents = drainSpawnIntent(spawnIntentQueue);
    auto objectDatabase = Root::singleton().objectDatabase();
    for (auto const& intent : spawnIntents) {
      try {
        if (intent.kind == SpawnIntentKind::SpawnItem) {
          ItemDescriptor descriptor(intent.itemName, intent.count, intent.options ? intent.options : JsonObject());
          if (auto itemDrop = ItemDrop::createRandomizedDrop(descriptor, Vec2F(intent.tile)))
            addEntity(itemDrop);
        } else if (intent.kind == SpawnIntentKind::PlaceObject) {
          Direction direction = Direction::Right;
          if (intent.options && intent.options.getInt("direction", 1) < 0)
            direction = Direction::Left;
          Json parameters = intent.options ? intent.options : JsonObject();
          if (auto placed = objectDatabase->createForPlacement(this, intent.itemName, intent.tile, direction, parameters))
            addEntity(placed);
        } else if (intent.kind == SpawnIntentKind::BreakObject) {
          bool smash = intent.options ? intent.options.getBool("smash", false) : false;
          Maybe<EntityId> targetId;
          if (intent.options && intent.options.contains("targetEntityId"))
            targetId = (EntityId)intent.options.getInt("targetEntityId");
          if (targetId) {
            if (auto entity = m_entityMap->entity(*targetId)) {
              if (auto object = as<Object>(entity))
                object->breakObject(smash);
            }
          } else {
            for (auto object : atTile<Object>(intent.tile)) {
              object->breakObject(smash);
              break;
            }
          }
        }
      } catch (StarException const& e) {
        Logger::warn("W-ws-spawn: failed applying spawn intent kind {} from entity {}: {}",
            (int)intent.kind, intent.sourceEntityId, outputException(e, false));
      }
    }
  }

  if (shouldRunThisStep("wiringUpdate")) {
    // OT-502 A: post-entity re-pass — same wiringUpdate, after entities.
    // previousInputs = current input state (post early Fase B) → no double-fire
    // for unchanged edges. Overlay writeNodeLevel keeps #331 seed intact.
    // ORDER-C: also every sector-owned region, so a WT residual (Container/ITD)
    // output set during updateAllEntities is visible to owners in that region
    // or another. The residual stays on WT; only its output pins join Phase A.
    if (wiringOwnerPhaseABPath && !sectorOwnedSkip.empty()) {
      STAR_TRACE_ZONE("WorldServer postEntityWireRepass");
      WorldRegionPartition partition(m_geometry);
      HashSet<Vec2U> dirtyRegions;
      for (auto id : sectorOwnedSkip) {
        auto entity = m_entityMap->entity(id);
        if (!entity)
          continue;
        auto tile = Vec2I(entity->position().floor());
        if (auto r = partition.regionForPosition(tile))
          dirtyRegions.add(*r);
      }
      for (auto const& region : dirtyRegions.values()) {
        List<EntityId> regionIds;
        for (auto id : sectorOwnedSkip) {
          auto entity = m_entityMap->entity(id);
          if (!entity)
            continue;
          auto tile = Vec2I(entity->position().floor());
          auto r = partition.regionForPosition(tile);
          if (r && *r == region)
            regionIds.append(id);
        }
        if (regionIds.empty())
          continue;

        List<PhaseInput> phaseNodes;
        HashSet<SectorIndex> batchSectors;
        HashMap<Vec2I, List<List<WireConnection>>> outputsByTile;
        for (auto id : regionIds) {
          auto entity = m_entityMap->entity(id);
          if (!entity)
            continue;
          auto* we = as<WireEntity>(entity.get());
          if (!we)
            continue;
          PhaseInput pin;
          pin.entityId = (int64_t)id;
          pin.tile = we->tilePosition();
          pin.sector = sectorIndexForTile(pin.tile);
          batchSectors.add(pin.sector);
          size_t inputCount = we->nodeCount(WireDirection::Input);
          for (size_t i = 0; i < inputCount; ++i) {
            pin.previousInputs.append(we->nodeState({WireDirection::Input, i}));
            pin.inputsByNode.append(we->connectionsForNode({WireDirection::Input, i}));
          }
          size_t outputCount = we->nodeCount(WireDirection::Output);
          List<List<WireConnection>> outByNode;
          for (size_t i = 0; i < outputCount; ++i) {
            pin.currentOutputs.append(we->nodeState({WireDirection::Output, i}));
            outByNode.append(we->connectionsForNode({WireDirection::Output, i}));
          }
          outputsByTile[pin.tile] = std::move(outByNode);
          phaseNodes.append(std::move(pin));
        }
        if (phaseNodes.empty())
          continue;

        // WT producers (Container/ITD), same region or another. Output pins only —
        // Phase B must not callback the residual; processExcluding still owns its inputs.
        HashSet<Vec2I> nodeTiles;
        for (auto const& n : phaseNodes)
          nodeTiles.add(n.tile);
        List<PhaseInput> residualOutputs;
        for (auto const& n : phaseNodes) {
          for (auto const& row : n.inputsByNode) {
            for (auto const& conn : row) {
              if (nodeTiles.contains(conn.entityLocation))
                continue;
              for (auto const& ent : atTile<WireEntity>(conn.entityLocation)) {
                auto remoteTile = ent->tilePosition();
                auto remoteRegion = partition.regionForPosition(remoteTile);
                // Region equality is not a gate. Another 2×2 still snapshots.
                if (!includeResidualOutputSnapshot(
                        sectorOwnedSkip.contains(ent->entityId()), remoteRegion.isValid()))
                  break;
                PhaseInput snap;
                snap.entityId = (int64_t)ent->entityId();
                snap.tile = remoteTile;
                snap.sector = sectorIndexForTile(remoteTile);
                size_t remoteOut = ent->nodeCount(WireDirection::Output);
                for (size_t oi = 0; oi < remoteOut; ++oi)
                  snap.currentOutputs.append(ent->nodeState({WireDirection::Output, oi}));
                residualOutputs.append(std::move(snap));
                nodeTiles.add(remoteTile);
                break;
              }
            }
          }
        }
        mergeResidualOutputSnapshots(phaseNodes, residualOutputs);
        for (auto const& n : phaseNodes)
          batchSectors.add(n.sector);

        SectorWirePublish previous;
        PhaseBorderFn border = [&](SectorIndex s) { return batchSectors.contains(s); };
        OwnerRegionWirePeerFill peerFill(batchSectors, std::move(outputsByTile), m_entityMap.get());
        auto phase = runPhase(std::move(phaseNodes), previous, border, &peerFill);
        for (auto const& ch : phase.changes) {
          // Residual snapshots are output-only. Never run their Lua from this pass.
          if (!sectorOwnedSkip.contains((EntityId)ch.entityId))
            continue;
          if (auto entity = m_entityMap->entity((EntityId)ch.entityId)) {
            if (auto object = as<Object>(entity)) {
              RecursiveMutexLocker luaAffinity(m_wiringLuaScriptAffinity);
              object->applyInputNodeChange(ch.nodeIndex, ch.level);
            }
          }
        }
        mergePhasePublishInto(m_wiringWirePublishPrior, phase.publish);
        mergeNodeReadFromChanges(m_wiringNodeReadPrior, phase.changes);
      }
    }
    m_lateOutputMarking.end();

    // OT-484 F4 Cap KEEP: with wiringOwnerPhaseAB, admitted network was evaluated
    // on region owners (Fase A/B); WT only residual via processExcluding.
    // Flag off → OT-474 H1 process() full (legado / tipFIRE without F4).
    if (wiringOwnerPhaseABPath && !sectorOwnedSkip.empty())
      m_wireProcessor->processExcluding(sectorOwnedSkip);
    else
      m_wireProcessor->process();
  } else {
    m_lateOutputMarking.end();
  }

  recordProfileStage(UpdateProfileStage::Wiring);

  m_sky->update(dt);

  recordProfileStage(UpdateProfileStage::Sky);

  StringMap<List<RectI>> weatherClientWindows;
  List<RectI> clientMonitoringRegions;
  for (auto const& pair : m_clientInfo) {
    auto window = pair.second->clientState.window();
    if (!window.isEmpty()) {
      if (auto layer = m_worldTemplate->weatherLayerAt(Vec2I::floor(pair.second->clientState.windowCenter()))) {
        if (layer->domain) {
          auto clippedWindow = RectI(window.xMin(), std::max(window.yMin(), layer->minHeight),
              window.xMax(), std::min(window.yMax(), layer->maxHeight));
          if (!clippedWindow.isEmpty())
            weatherClientWindows[*layer->domain].append(clippedWindow);
        }
      }
    }
    for (auto const& region : pair.second->monitoringRegions(m_entityMap))
      clientMonitoringRegions.appendAll(m_geometry.splitRect(region));
  }

  for (auto const& pair : m_weatherDomains) {
    pair.second->setClientVisibleRegions(weatherClientWindows.value(pair.first, {}));
    pair.second->update(dt);
    for (auto projectile : pair.second->pullNewProjectiles())
      addEntity(std::move(projectile));
  }

  recordProfileStage(UpdateProfileStage::Weather);

  if (!orchestratorOverlapLiquidsDone && shouldRunThisStep("liquidUpdate")) {
    TileRevisionScope revisionScope(TileRevisionCause::Liquid, m_tileArray->revisionTrackingEnabled());
    if (m_explorationProfile) {
      auto active = m_liquidEngine->activeCells();
      m_explorationProfile->count("liquid.activeCellsBeforeTotal", active);
      m_explorationProfile->maximum("liquid.activeCellsBeforeMax", active);
      m_explorationProfile->count("liquid.updateSamples");
    }
    m_liquidEngine->setProcessingLimit(m_fidelityConfig.optUInt("liquidEngineBackgroundProcessingLimit"));
    m_liquidEngine->setNoProcessingLimitRegions(clientMonitoringRegions);
    m_liquidEngine->update();
    if (m_explorationProfile)
      m_explorationProfile->count("liquid.activeCellsAfterTotal", m_liquidEngine->activeCells());
  }

  recordProfileStage(UpdateProfileStage::Liquids);

  if (!orchestratorOverlapFallingDone && shouldRunThisStep("fallingBlocksUpdate"))
    m_fallingBlocksAgent->update();

  recordProfileStage(UpdateProfileStage::FallingBlocks);

  if (auto delta = shouldRunThisStep("blockDamageUpdate"))
    updateDamagedBlocks(*delta * dt);

  recordProfileStage(UpdateProfileStage::BlockDamage);

  if (auto delta = shouldRunThisStep("worldStorageTick"))
    m_worldStorage->tick(*delta * GlobalTimestep, &m_worldId);

  recordProfileStage(UpdateProfileStage::WorldStorageTick);

  if (auto delta = shouldRunThisStep("worldStorageGenerate")) {
    unsigned baseGenerationMilliseconds = m_fidelityConfig.optUInt("worldStorageGenerationTimeLimit").value(12);
    auto threadingConfig = Root::singleton().configuration()->get("worldThreading", JsonObject());
    auto performanceMode = threadingConfig.getString("performanceMode", "legacy");
    size_t queuedSectors = m_worldStorage->generationQueueSize();
    unsigned generationMilliseconds = baseGenerationMilliseconds;
    bool updatePressureLimited = false;
    unsigned dynamicDesiredMilliseconds = 0;
    unsigned dynamicTargetMilliseconds = 0;
    unsigned elapsedBeforeGenerationMilliseconds = static_cast<unsigned>(min<double>(
        (Time::monotonicTime() - updateStartedAt) * 1000.0, highest<unsigned>()));
    if (queuedSectors != 0 && (performanceMode == "adaptive" || performanceMode == "aggressive" || performanceMode == "dynamic")) {
      unsigned maximumMilliseconds = threadingConfig.getUInt("generationBudgetMaximumMilliseconds",
          performanceMode == "aggressive" ? 36 : 24);
      maximumMilliseconds = clamp<unsigned>(maximumMilliseconds, baseGenerationMilliseconds, 50);
      if (performanceMode == "aggressive") {
        generationMilliseconds = maximumMilliseconds;
      } else if (performanceMode == "dynamic") {
        // Dynamic keeps the automatic worker pool, then chooses a burst from
        // live queue pressure. Unlike adaptive it is allowed to consume the
        // full user cap while the owner update remains below an explicit hard
        // ceiling; this makes available CPU useful without binding behavior to
        // a particular processor model.
        unsigned backlogStep = clamp<unsigned>(threadingConfig.getUInt("generationBudgetBacklogStep", 8), 1, 256);
        dynamicTargetMilliseconds = clamp<unsigned>(
            threadingConfig.getUInt("generationBudgetDynamicUpdateCeilingMilliseconds", 32), 1, 100);
        unsigned extraMilliseconds = static_cast<unsigned>((queuedSectors + backlogStep - 1) / backlogStep) * 4;
        dynamicDesiredMilliseconds = min(maximumMilliseconds, baseGenerationMilliseconds + extraMilliseconds);
        if (elapsedBeforeGenerationMilliseconds >= dynamicTargetMilliseconds) {
          generationMilliseconds = baseGenerationMilliseconds;
          updatePressureLimited = true;
        } else {
          // Do not grant a burst larger than the measured update headroom.
          // The base opportunity remains intact even when it alone would
          // exceed the ceiling; the dynamic increment is what must yield.
          unsigned headroomMilliseconds = dynamicTargetMilliseconds - elapsedBeforeGenerationMilliseconds;
          generationMilliseconds = min(dynamicDesiredMilliseconds, max(baseGenerationMilliseconds, headroomMilliseconds));
          if (generationMilliseconds < dynamicDesiredMilliseconds)
            updatePressureLimited = true;
        }
      } else {
        unsigned backlogStep = clamp<unsigned>(threadingConfig.getUInt("generationBudgetBacklogStep", 8), 1, 256);
        unsigned extraMilliseconds = static_cast<unsigned>((queuedSectors + backlogStep - 1) / backlogStep) * 2;
        generationMilliseconds = min(maximumMilliseconds, baseGenerationMilliseconds + extraMilliseconds);
        // Keep the base generation opportunity, but suppress the optional
        // burst once the owner update is already under pressure. Aggressive
        // mode deliberately retains its burst as an explicit user choice.
        unsigned updateTargetMilliseconds = clamp<unsigned>(
            threadingConfig.getUInt("generationBudgetUpdateTargetMilliseconds", 16), 1, 100);
        if (elapsedBeforeGenerationMilliseconds >= updateTargetMilliseconds) {
          generationMilliseconds = baseGenerationMilliseconds;
          updatePressureLimited = true;
        }
      }
      if (m_explorationProfile) {
        m_explorationProfile->count("generation.performancePolicy.activePasses");
        m_explorationProfile->count("generation.performancePolicy.queueDepth", queuedSectors);
        m_explorationProfile->count("generation.performancePolicy.budgetMilliseconds", generationMilliseconds);
        if (performanceMode == "aggressive")
          m_explorationProfile->count("generation.performancePolicy.aggressivePasses");
        else if (performanceMode == "dynamic")
          m_explorationProfile->count("generation.performancePolicy.dynamicPasses");
        else
          m_explorationProfile->count("generation.performancePolicy.adaptivePasses");
        m_explorationProfile->count("generation.performancePolicy.updateElapsedMilliseconds",
            elapsedBeforeGenerationMilliseconds);
        if (performanceMode == "dynamic") {
          m_explorationProfile->count("generation.performancePolicy.dynamicDesiredMilliseconds", dynamicDesiredMilliseconds);
          m_explorationProfile->count("generation.performancePolicy.dynamicHeadroomMilliseconds",
              elapsedBeforeGenerationMilliseconds < dynamicTargetMilliseconds
                  ? dynamicTargetMilliseconds - elapsedBeforeGenerationMilliseconds : 0);
        }
        if (updatePressureLimited)
          m_explorationProfile->count("generation.performancePolicy.updatePressureLimitedPasses");
      }
    }
    double generationTimeLimit = generationMilliseconds / 1000.0;
    // Preview off: generateQueue serves the sector nearest the closest player
    // first. At the same distance, the sector ahead of that player's movement
    // passes before the sector behind. The region edge stays after both.
    List<SectorPlayerFocus> playerFocus;
    for (auto const& pair : m_clientInfo) {
      if (auto player = get<Player>(pair.second->clientState.playerId())) {
        SectorPlayerFocus sample;
        sample.x = player->position()[0];
        sample.y = player->position()[1];
        sample.vx = player->velocity()[0];
        sample.vy = player->velocity()[1];
        playerFocus.append(sample);
      }
    }
    setLogicalPlayerFocus(playerFocus);
    if (!logicalPreviewAtStart) {
      auto sectorOrdering = [this, playerFocus](WorldStorage::Sector a, WorldStorage::Sector b) {
        Vec2F const centerA = RectF(*m_worldStorage->regionForSector(a)).center();
        Vec2F const centerB = RectF(*m_worldStorage->regionForSector(b)).center();
        float const worldWidth = m_worldStorage->logicalWorldWidthTiles();
        SectorPlayerFocus const* samples = playerFocus.empty() ? nullptr : &playerFocus[0];
        auto const scoreA = sectorQueueScore(centerA[0], centerA[1], samples, playerFocus.size(), worldWidth);
        auto const scoreB = sectorQueueScore(centerB[0], centerB[1], samples, playerFocus.size(), worldWidth);
        if (scoreA.distance != scoreB.distance || scoreA.ahead != scoreB.ahead)
          return sectorServesPlayerFirst(scoreA, scoreB);
        if (a[1] != b[1])
          return a[1] < b[1];
        return a[0] < b[0];
      };
      // The generation thread runs the queue, including when the worker pool
      // is empty. The tick only publishes the budget and the player order.
      m_worldStorage->setPreviewOffGenerationBudget(m_fidelityConfig.optUInt("worldStorageGenerationLevelLimit"), generationTimeLimit);
      m_worldStorage->setPreviewOffGenerationOrdering(sectorOrdering);
    }
  }

  recordProfileStage(UpdateProfileStage::WorldStorageGeneration);

  for (EntityId entityId : toRemove)
    removeEntity(entityId, true);

  for (auto const& uuid : m_entityMessagePromises.keys()) {
    if (auto clientInfo = m_clientInfo.value(m_entityMessagePromises[uuid].first)) {
      if (m_entityMessagePromises[uuid].second.finished()) {
        if (m_entityMessagePromises[uuid].second.succeeded()) {
          clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(makeRight(*m_entityMessagePromises[uuid].second.result()), uuid));
        } else {
          clientInfo->outgoingPackets.append(make_shared<EntityMessageResponsePacket>(makeLeft(*m_entityMessagePromises[uuid].second.error()), uuid));
        }
        m_entityMessagePromises.remove(uuid);
      }
    } else {
      m_entityMessagePromises.remove(uuid);
    }
  }

  bool sendRemoteUpdates = m_entityUpdateTimer.wrapTick(dt);
  unsigned prefetchPad = min<unsigned>(m_fidelityConfig.optUInt("worldStoragePrefetchPad").value(0), 32);
  Vec2I activeRegionPad = jsonToVec2I(m_serverConfig.get("playerActiveRegionPad"));
  Vec2I prefetchRegionPad = activeRegionPad + Vec2I(prefetchPad, prefetchPad);
  auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
  auto performanceMode = threading.getString("performanceMode", "legacy");
  // `sectorWorkers: 0` means automatic workers in adaptive/aggressive mode,
  // not a disabled pool. Keep prefetch aligned with the same policy used by
  // worldSectorWorkerPool so it can prepare sectors before visible interest.
  bool workersEnabled = threading.getUInt("sectorWorkers", 0) > 0
      || performanceMode == "adaptive" || performanceMode == "aggressive" || performanceMode == "dynamic";
  bool prefetchEnabled = prefetchPad > 0 && workersEnabled;
  List<WorldStorage::Sector> requestedSectors;
  for (auto const& pair : m_clientInfo) {
    for (auto const& monitoredRegion : pair.second->monitoringRegions(m_entityMap)) {
      requestedSectors.appendAll(m_worldStorage->sectorsForRegion(monitoredRegion));
      // With the preview off, the active pad is what the server keeps
      // simulated around the client. The prefetch ring is not a request.
      if (!logicalPreviewAtStart)
        requestedSectors.appendAll(m_worldStorage->sectorsForRegion(monitoredRegion.padded(activeRegionPad)));
    }
  }
  m_worldStorage->noteSectorRequests(requestedSectors);
  m_sectorTilePackets.clear();
  if (logicalPreviewAtStart) {
    // The world thread publishes logical regions only. Sector threads process
    // the physical terrain of those regions.
    unsigned windowSize = clampLogicalWindowSize(static_cast<unsigned>(logicalThreadingAtStart.getUInt("logicalWindowSize", 2)));
    WorldRegionPartition partition(WorldGeometry(m_tileArray->size()));
    List<Vec2U> published;
    auto appendRegion = [&](Vec2U const& region) {
      for (auto const& existing : published) {
        if (existing == region)
          return;
      }
      published.append(region);
    };
    for (auto const& pair : m_clientInfo) {
      if (auto player = get<Player>(pair.second->clientState.playerId())) {
        for (auto const& region : logicalWindowRegionsWithHalo(partition, Vec2I(player->position()), windowSize))
          appendRegion(region);
      }
    }
    for (auto const& region : m_worldStorage->takeLogicalWindowExtras()) {
      for (auto const& haloRegion : logicalRegionWithHalo(partition, region))
        appendRegion(haloRegion);
    }
    m_worldStorage->publishLogicalWindow(published, m_currentStep);
  } else {
    for (auto const& pair : m_clientInfo) {
      for (auto const& monitoredRegion : pair.second->monitoringRegions(m_entityMap)) {
        signalRegion(monitoredRegion.padded(activeRegionPad));
        if (prefetchEnabled) {
          for (auto const& sector : m_worldStorage->sectorsForRegion(monitoredRegion.padded(prefetchRegionPad))) {
            if (!m_worldStorage->regionForSector(sector)->intersects(monitoredRegion.padded(activeRegionPad)))
              m_worldStorage->queueSectorPrefetch(sector);
          }
        }
      }
    }
  }
  for (auto const& pair : m_clientInfo)
    queueUpdatePackets(pair.first, sendRemoteUpdates);
  m_netStateCache.clear();

  for (auto& pair : m_clientInfo)
    pair.second->pendingForward = false;

  m_expiryTimer.tick(dt);

  LogMap::set(strf("server_{}_entities", m_worldId), strf("{} in {} sectors", m_entityMap->size(), m_tileArray->loadedSectorCount()));
  if (m_worldStorage->sectorThreadPreviewEnabled() && m_currentStep % 60 == 0) {
    m_worldStorage->sampleSectorThreadMailbox();
    auto threadMetrics = m_worldStorage->sectorThreadMetrics();
    LogMap::set(strf("server_{}_logical_region_threads", m_worldId),
        strf("{} logical regions / {} loaded sectors ({} tiles, {} entities); peak {}; process {}/{} peak", threadMetrics.current,
            threadMetrics.loadedSectors, threadMetrics.tilesOnly,
            threadMetrics.withEntities, threadMetrics.peak,
            threadMetrics.processCurrent, threadMetrics.processPeak));
    LogMap::set(strf("server_{}_logical_region_thread_lifecycle", m_worldId),
        strf("created {}; stopped {}; spawn failed {}; runtime failed {}; dispatch rejected {}; disabled {}", threadMetrics.created,
            threadMetrics.destroyed, threadMetrics.failedCreations,
            threadMetrics.runtimeFailures, threadMetrics.rejectedDispatches,
            threadMetrics.disabledAfterFailure));
    LogMap::set(strf("server_{}_logical_region_thread_start_us", m_worldId),
        strf("p95 {}; p99 {}; max {}; total {}", threadMetrics.startP95Microseconds,
            threadMetrics.startP99Microseconds, threadMetrics.startMaximumMicroseconds,
            threadMetrics.startTotalMicroseconds));
    LogMap::set(strf("server_{}_logical_region_thread_stop_us", m_worldId),
        strf("p95 {}; p99 {}; max {}; total {}", threadMetrics.stopP95Microseconds,
            threadMetrics.stopP99Microseconds, threadMetrics.stopMaximumMicroseconds,
            threadMetrics.stopTotalMicroseconds));
    LogMap::set(strf("server_{}_logical_region_thread_owner_us", m_worldId),
        strf("p95 {}; p99 {}; max {}; total {}; samples {}", threadMetrics.ownerSampleP95Microseconds,
            threadMetrics.ownerSampleP99Microseconds, threadMetrics.ownerSampleMaximumMicroseconds,
            threadMetrics.ownerSampleTotalMicroseconds, threadMetrics.ownerSampleCount));
    LogMap::set(strf("server_{}_logical_region_mailbox", m_worldId),
        strf("active {}; sent {}; done {}; valid {}; stale {}; cancelled {}; busy {}",
            threadMetrics.mailboxEnabled, threadMetrics.submitted, threadMetrics.completed,
            threadMetrics.accepted, threadMetrics.stale, threadMetrics.cancelled, threadMetrics.skippedBusy));
    LogMap::set(strf("server_{}_logical_region_mailbox_us", m_worldId),
        strf("wait p95/p99 {}/{}; work p95/p99 {}/{}",
            threadMetrics.queueWaitP95Microseconds, threadMetrics.queueWaitP99Microseconds,
            threadMetrics.computeP95Microseconds, threadMetrics.computeP99Microseconds));
    if (m_currentStep == 60 || m_currentStep % 300 == 0)
      Logger::info("Logical region thread preview {}: currentRegions={}/loadedSectors={} tilesOnly={} withEntities={} peak={} processCurrent={} processPeak={} created={} stopped={} spawnFailed={} runtimeFailed={} dispatchRejected={} disabled={} startP95Us={} startP99Us={} startMaxUs={} startTotalUs={} stopP95Us={} stopP99Us={} stopMaxUs={} stopTotalUs={} ownerP95Us={} ownerP99Us={} ownerMaxUs={} ownerTotalUs={} mailbox={} sent={} done={} valid={} stale={} cancelled={} busy={} waitP95Us={} waitP99Us={} workP95Us={} workP99Us={}",
          m_worldId, threadMetrics.current, threadMetrics.loadedSectors,
          threadMetrics.tilesOnly, threadMetrics.withEntities, threadMetrics.peak,
          threadMetrics.processCurrent, threadMetrics.processPeak,
          threadMetrics.created, threadMetrics.destroyed, threadMetrics.failedCreations,
          threadMetrics.runtimeFailures, threadMetrics.rejectedDispatches,
          threadMetrics.disabledAfterFailure, threadMetrics.startP95Microseconds,
          threadMetrics.startP99Microseconds, threadMetrics.startMaximumMicroseconds,
          threadMetrics.startTotalMicroseconds, threadMetrics.stopP95Microseconds,
          threadMetrics.stopP99Microseconds, threadMetrics.stopMaximumMicroseconds,
          threadMetrics.stopTotalMicroseconds, threadMetrics.ownerSampleP95Microseconds,
          threadMetrics.ownerSampleP99Microseconds, threadMetrics.ownerSampleMaximumMicroseconds,
          threadMetrics.ownerSampleTotalMicroseconds, threadMetrics.mailboxEnabled,
          threadMetrics.submitted, threadMetrics.completed, threadMetrics.accepted,
          threadMetrics.stale, threadMetrics.cancelled, threadMetrics.skippedBusy,
          threadMetrics.queueWaitP95Microseconds, threadMetrics.queueWaitP99Microseconds,
          threadMetrics.computeP95Microseconds, threadMetrics.computeP99Microseconds);
  }
  LogMap::set(strf("server_{}_time", m_worldId), strf("age = {:4.2f}, day = {:4.2f}/{:4.2f}s", epochTime(), timeOfDay(), dayLength()));
  LogMap::set(strf("server_{}_active_liquid", m_worldId), m_liquidEngine->activeCells());
  LogMap::set(strf("server_{}_lua_mem", m_worldId), m_luaRoot->luaMemoryUsage());

  // sector-perf-parity / OT-479: opt-in LocalShadow owner metrics → overlay + LogMap.
  // Cap KEEP: worldThreading.regionOwnerThreadMetrics defaults false.
  if (threading.getBool("regionOwnerThreadMetrics", false) && m_wiringLocalShadowRuntime
      && m_currentStep % 30 == 0) {
    double now = Time::monotonicTime();
    double windowSeconds = m_regionOwnerMetricsLastPublish > 0
        ? max(0.001, now - m_regionOwnerMetricsLastPublish)
        : 0.5;
    auto samples = m_wiringLocalShadowRuntime->ownerThreadSamples();
    std::vector<RegionOwnerThreadSnapshot> rows;
    rows.reserve(samples.size());
    HashMap<Vec2U, pair<uint64_t, uint64_t>> nextBaseline;
    for (auto const& sample : samples) {
      RegionOwnerThreadSnapshot row;
      row.name = strf("RegionLocalShadow-{}-{}", sample.region[0], sample.region[1]);
      row.worldId = m_worldId;
      row.phase = worldRegionLocalShadowPhaseName(sample.phase);
      row.regionX = sample.region[0];
      row.regionY = sample.region[1];
      row.stubThreadId = sample.stubThreadId;
      row.appliedCommands = sample.appliedCommands;
      row.busyMicroseconds = sample.busyMicroseconds;
      row.waitMicroseconds = sample.waitMicroseconds;
      row.tickCount = sample.tickCount;
      row.capturedAt = now;
      uint64_t busyDelta = sample.busyMicroseconds;
      uint64_t waitDelta = sample.waitMicroseconds;
      if (auto prior = m_regionOwnerMetricsBaseline.ptr(sample.region)) {
        if (sample.busyMicroseconds >= prior->first)
          busyDelta = sample.busyMicroseconds - prior->first;
        if (sample.waitMicroseconds >= prior->second)
          waitDelta = sample.waitMicroseconds - prior->second;
      }
      row.busySeconds = busyDelta / 1000000.0;
      row.idleSeconds = waitDelta / 1000000.0;
      // Cap window so HUD busyFraction stays in [0,1] even if wait spans long sleeps.
      if (row.busySeconds + row.idleSeconds > windowSeconds && (row.busySeconds + row.idleSeconds) > 0) {
        double scale = windowSeconds / (row.busySeconds + row.idleSeconds);
        row.busySeconds *= scale;
        row.idleSeconds *= scale;
      }
      nextBaseline[sample.region] = {sample.busyMicroseconds, sample.waitMicroseconds};
      LogMap::set(strf("server_{}_region_{}_{}_busy_us", m_worldId, sample.region[0], sample.region[1]),
          sample.busyMicroseconds);
      LogMap::set(strf("server_{}_region_{}_{}_ticks", m_worldId, sample.region[0], sample.region[1]),
          sample.tickCount);
      LogMap::set(strf("server_{}_region_{}_{}_phase", m_worldId, sample.region[0], sample.region[1]),
          row.phase);
      rows.push_back(std::move(row));
    }
    LogMap::set(strf("server_{}_region_owner_threads", m_worldId), (unsigned)rows.size());
    RegionOwnerThreadOverlay::publish(m_worldId, std::move(rows));
    m_regionOwnerMetricsBaseline = std::move(nextBaseline);
    m_regionOwnerMetricsLastPublish = now;
    if (!samples.empty() && (m_currentStep == 30 || m_currentStep % 300 == 0)) {
      auto const& first = samples[0];
      Logger::info(
          "Region owner thread metrics {}: count={} first=RegionLocalShadow-{}-{} phase={} busyUs={} ticks={} cmds={}",
          m_worldId, samples.size(), first.region[0], first.region[1],
          worldRegionLocalShadowPhaseName(first.phase), first.busyMicroseconds, first.tickCount,
          first.appliedCommands);
    }
  }

  updateRegionalShadow();
  recordProfileStage(UpdateProfileStage::CleanupAndNetworking);
  // A region thread may have swapped the template while this tick waited for
  // sectors. Re-add clients now that this thread can wait.
  flushPendingTemplateRebind();
}

void WorldServer::syncWiringGatesFromConfig(Json const& threading) {
  syncWiringGatesFromWorldThreadingJson(threading);

  if (!wiringRegionStepHandoffEnabled()) {
    // Cap KEEP / plate OFF: clear this world's callback and drop its runtime.
    m_regionStepHandoff = {};
    m_wiringLocalShadowRuntime.reset();
    m_pendingSectorStepFences.clear();
    return;
  }

  if (!m_wiringLocalShadowRuntime) {
    m_wiringLocalShadowRuntime = make_unique<WorldRegionRuntimeCoordinator>(
        m_instanceEpoch, WorldRegionPartition(m_geometry),
        /*creationAllowed=*/true, /*regionalMode=*/true, /*requireInstalledSectors=*/false);
  }

  // Per-world callback. Do not publish this on the process-global setter:
  // every world's update() would replace it, and ~WorldServer would destroy it
  // under another world's thread. F2 appends fences only on this instance.
  m_regionStepHandoff = [this](Vec2U const& region, std::function<void()> step) {
    auto* runtime = m_wiringLocalShadowRuntime.get();
    if (!runtime)
      return false;

    // noteInterest takes a physical sector inside the logical region.
    unsigned const spr = WorldRegionPartition::SectorsPerRegion;
    Vec2U sector{region[0] * spr, region[1] * spr};
    auto note = runtime->noteInterest(sector, WorldRegionMemberLevel::Entities);
    if (note != WorldRegionRuntimeInterestResult::Noted
        && !runtime->activeOwner(region)
        && !runtime->isAuthoritative(region))
      return false;

    if (!runtime->isAuthoritative(region)) {
      auto promote = runtime->promoteAuthoritative(region);
      if (promote != WorldRegionAuthorityPromoteResult::Promoted
          && promote != WorldRegionAuthorityPromoteResult::AlreadyAuthoritative
          && !runtime->isAuthoritative(region))
        return false;
    }

    // ensureLocalShadow is private; public start + enqueue/run on the owner mailbox.
    auto started = runtime->startAuthoritativeLocalShadow(region);
    if (started != WorldRegionLocalShadowStartResult::Started
        && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
      return false;

    // F2 OT-493: packaged asyncBarrier default on → enqueue without waiting;
    // OT-486 joins once after fan-out. Explicit false → sync enqueueAndWait.
    // (Lua affinity mutex serializes Object scripts.)
    if (wiringRegionStepAsyncBarrierEnabled()) {
      auto fence = runtime->enqueueAuthoritativeSectorStep(region, std::move(step));
      if (!fence)
        return false;
      m_pendingSectorStepFences.append(*fence);
      return true;
    }

    return runtime->runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  };
}

void WorldServer::updateRegionalShadow() {
  if (!m_regionCoordinator)
    return;
  auto profile = m_explorationProfile.get();
  ExplorationProfile::Scope timing(profile, "regional.shadow.observe");
  ExplorationProfile::Scope phase(profile, "regional.shadow.validate");
  // Leases survive a real legacy update. Validate only the captured metadata,
  // including changes made by WorldServerThread actions between updates.
  for (auto const& turn : m_regionTurns) {
    auto current = m_worldStorage->captureRegionalSnapshot(turn->snapshot.region, m_currentStep);
    WorldRegionSnapshot unavailable;
    unavailable.region = turn->snapshot.region;
    unavailable.captureStep = m_currentStep;
    auto outcome = m_regionCoordinator->finish(turn, current ? *current : unavailable);
    char const* event = "foreign";
    if (outcome == WorldRegionTurnOutcome::Accepted) {
      profile->count("regional.shadow.unchanged");
      event = "unchanged";
    } else if (outcome == WorldRegionTurnOutcome::Stale) {
      profile->count("regional.shadow.stale");
      event = "stale";
    } else {
      profile->count("regional.shadow.foreign");
    }
    profile->recordRegionalTurn(*turn, event, m_currentStep);
  }
  m_regionTurns.clear();
  if (m_regionCoordinator->activeCount()) {
    profile->count("regional.shadow.resetAfterForeign");
    m_regionCoordinator->cancelAll();
  }
  m_worldStorage->clearRegionalObservations();
  phase.stop();

  double now = Time::monotonicTime();
  if (now < m_nextRegionShadowCapture)
    return;
  m_nextRegionShadowCapture = now + 0.25;
  phase.next("regional.shadow.capture");
  auto snapshots = m_worldStorage->captureRegionalSnapshots(m_currentStep);
  if (!snapshots) {
    profile->count("regional.shadow.captureRejected");
    return;
  }
  profile->count("regional.shadow.frames");
  profile->count("regional.shadow.candidateRegions", snapshots->size());
  size_t candidates = snapshots->size();
  phase.next("regional.shadow.schedule");
  m_regionTurns = m_regionCoordinator->schedule(m_currentStep, std::move(*snapshots));
  if (candidates && m_regionTurns.empty())
    profile->count("regional.shadow.scheduleRejected");
  profile->count("regional.shadow.scheduled", m_regionTurns.size());
  profile->count("regional.shadow.notSelected", candidates - m_regionTurns.size());
  for (auto const& turn : m_regionTurns) {
    for (auto const& sector : turn->snapshot.sectors) {
      if (!sector.loaded)
        profile->count("regional.shadow.missingSectorObservations");
    }
    profile->recordRegionalTurn(*turn, "scheduled", m_currentStep);
  }
}

WorldGeometry WorldServer::geometry() const {
  return m_geometry;
}

uint64_t WorldServer::currentStep() const {
  return m_currentStep;
}

MaterialId WorldServer::material(Vec2I const& pos, TileLayer layer) const {
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  return m_tileArray->tile(pos).material(layer);
}

MaterialHue WorldServer::materialHueShift(Vec2I const& position, TileLayer layer) const {
  auto const& tile = m_tileArray->tile(position);
  return layer == TileLayer::Foreground ? tile.foregroundHueShift : tile.backgroundHueShift;
}

ModId WorldServer::mod(Vec2I const& pos, TileLayer layer) const {
  return m_tileArray->tile(pos).mod(layer);
}

MaterialHue WorldServer::modHueShift(Vec2I const& position, TileLayer layer) const {
  auto const& tile = m_tileArray->tile(position);
  return layer == TileLayer::Foreground ? tile.foregroundModHueShift : tile.backgroundModHueShift;
}

MaterialColorVariant WorldServer::colorVariant(Vec2I const& position, TileLayer layer) const {
  auto const& tile = m_tileArray->tile(position);
  return layer == TileLayer::Foreground ? tile.foregroundColorVariant : tile.backgroundColorVariant;
}

EntityPtr WorldServer::entity(EntityId entityId) const {
  return m_entityMap->entity(entityId);
}

void WorldServer::addEntity(EntityPtr const& entity, EntityId entityId) {
  addEntity(entity,ServerConnectionId,entityId);
}
void WorldServer::addEntity(EntityPtr const& entity, ConnectionId connection, EntityId entityId) {
  if (!entity)
    return;

  entity->init(this, m_entityMap->reserveEntityId(entityId), EntityMode::Master, connection);
  m_entityMap->addEntity(entity);

  if (auto tileEntity = as<TileEntity>(entity))
    updateTileEntityTiles(tileEntity);
}

EntityPtr WorldServer::closestEntity(Vec2F const& center, float radius, EntityFilter selector) const {
  return m_entityMap->closestEntity(center, radius, selector);
}

void WorldServer::forAllEntities(EntityCallback callback) const {
  m_entityMap->forAllEntities(callback);
}

void WorldServer::forEachEntity(RectF const& boundBox, EntityCallback callback) const {
  m_entityMap->forEachEntity(boundBox, callback);
}

void WorldServer::forEachEntityLine(Vec2F const& begin, Vec2F const& end, EntityCallback callback) const {
  m_entityMap->forEachEntityLine(begin, end, callback);
}

void WorldServer::forEachEntityAtTile(Vec2I const& pos, EntityCallbackOf<TileEntity> callback) const {
  m_entityMap->forEachEntityAtTile(pos, callback);
}

EntityPtr WorldServer::findEntity(RectF const& boundBox, EntityFilter entityFilter) const {
  return m_entityMap->findEntity(boundBox, entityFilter);
}

EntityPtr WorldServer::findEntityLine(Vec2F const& begin, Vec2F const& end, EntityFilter entityFilter) const {
  return m_entityMap->findEntityLine(begin, end, entityFilter);
}

EntityPtr WorldServer::findEntityAtTile(Vec2I const& pos, EntityFilterOf<TileEntity> entityFilter) const {
  return m_entityMap->findEntityAtTile(pos, entityFilter);
}

bool WorldServer::tileIsOccupied(Vec2I const& pos, TileLayer layer, bool includeEphemeral, bool checkCollision) const {
  return WorldImpl::tileIsOccupied(m_tileArray, m_entityMap, pos, layer, includeEphemeral, checkCollision);
}

CollisionKind WorldServer::tileCollisionKind(Vec2I const& pos) const {
  return WorldImpl::tileCollisionKind(m_tileArray, m_entityMap, pos);
}


void WorldServer::forEachCollisionBlock(RectI const& region, function<void(CollisionBlock const&)> const& iterator) const {
  const_cast<WorldServer*>(this)->freshenCollision(region);
  m_tileArray->tileEach(region, [iterator](Vec2I const& pos, ServerTile const& tile) {
      if (tile.getCollision() == CollisionKind::Null) {
        iterator(CollisionBlock::nullBlock(pos));
      } else {
        starAssert(!tile.collisionCacheDirty);
        for (auto const& block : tile.collisionCache)
          iterator(block);
      }
    });
}

bool WorldServer::isTileConnectable(Vec2I const& pos, TileLayer layer, bool tilesOnly) const {
  return m_tileArray->tile(pos).isConnectable(layer, tilesOnly);
}

bool WorldServer::pointTileCollision(Vec2F const& point, CollisionSet const& collisionSet) const {
  return m_tileArray->tile(Vec2I(point.floor())).isColliding(collisionSet);
}

bool WorldServer::lineTileCollision(Vec2F const& begin, Vec2F const& end, CollisionSet const& collisionSet) const {
  return WorldImpl::lineTileCollision(m_geometry, m_tileArray, begin, end, collisionSet);
}

Maybe<pair<Vec2F, Vec2I>> WorldServer::lineTileCollisionPoint(Vec2F const& begin, Vec2F const& end, CollisionSet const& collisionSet) const {
  return WorldImpl::lineTileCollisionPoint(m_geometry, m_tileArray, begin, end, collisionSet);
}

List<Vec2I> WorldServer::collidingTilesAlongLine(Vec2F const& begin, Vec2F const& end, CollisionSet const& collisionSet, int maxSize, bool includeEdges) const {
  return WorldImpl::collidingTilesAlongLine(m_geometry, m_tileArray, begin, end, collisionSet, maxSize, includeEdges);
}

bool WorldServer::rectTileCollision(RectI const& region, CollisionSet const& collisionSet) const {
  return WorldImpl::rectTileCollision(m_tileArray, region, collisionSet);
}

LiquidLevel WorldServer::liquidLevel(Vec2I const& pos) const {
  return m_tileArray->tile(pos).liquid;
}

LiquidLevel WorldServer::liquidLevel(RectF const& region) const {
  return WorldImpl::liquidLevel(m_tileArray, region);
}

void WorldServer::activateLiquidRegion(RectI const& region) {
  m_liquidEngine->visitRegion(region);
}

void WorldServer::activateLiquidLocation(Vec2I const& location) {
  m_liquidEngine->visitLocation(location);
}

void WorldServer::requestGlobalBreakCheck() {
  m_needsGlobalBreakCheck = true;
}

void WorldServer::setSpawningEnabled(bool spawningEnabled) {
  m_spawner.setActive(spawningEnabled);
}

void WorldServer::setPropertyListener(String const& propertyName, WorldPropertyListener listener) {
  m_worldPropertyListeners[propertyName] = listener;
}

TileModificationList WorldServer::validTileModifications(TileModificationList const& modificationList, bool allowEntityOverlap) const {
  return WorldImpl::splitTileModifications(m_entityMap, modificationList, allowEntityOverlap, m_tileGetterFunction, [this](Vec2I pos, TileModification) {
      return !isTileProtected(pos);
    }).first;
}

TileModificationList WorldServer::applyTileModifications(TileModificationList const& modificationList, bool allowEntityOverlap) {
  return doApplyTileModifications(modificationList, allowEntityOverlap);
}

bool WorldServer::forceModifyTile(Vec2I const& pos, TileModification const& modification, bool allowEntityOverlap) {
  return forceApplyTileModifications({{pos, modification}}, allowEntityOverlap).empty();
}

TileModificationList WorldServer::forceApplyTileModifications(TileModificationList const& modificationList, bool allowEntityOverlap) {
  return doApplyTileModifications(modificationList, allowEntityOverlap, true);
}

bool WorldServer::replaceTile(Vec2I const& pos, TileModification const& modification, TileDamage const& tileDamage) {
  if (isTileProtected(pos))
    return false;

  if (!WorldImpl::validateTileReplacement(modification))
    return false;
  
  if (auto placeMaterial = modification.ptr<PlaceMaterial>()) {
    if (!isTileConnectable(pos, placeMaterial->layer, true))
      return false;

    if (auto tile = m_tileArray->modifyTile(pos)) {
      auto damageParameters = WorldImpl::tileDamageParameters(tile, placeMaterial->layer, tileDamage);
      bool harvested = tileDamage.amount >= 0 && tileDamage.harvestLevel >= damageParameters.requiredHarvestLevel();
      auto damage = placeMaterial->layer == TileLayer::Foreground ? tile->foregroundDamage : tile->backgroundDamage;
      Vec2F dropPosition = centerOfTile(pos);

      for (auto drop : destroyBlock(placeMaterial->layer, pos, harvested, !tileDamageIsPenetrating(damage.damageType()), false))
        addEntity(ItemDrop::createRandomizedDrop(drop, dropPosition));
      
      return true;
    }
  }

  return false;
}

TileModificationList WorldServer::replaceTiles(TileModificationList const& modificationList, TileDamage const& tileDamage, bool applyDamage) {
  TileModificationList success, failures;

  if (applyDamage) {
    List<Vec2I> toDamage;
    TileLayer layer;

    for (auto pair : modificationList) {
      if (auto placeMaterial = pair.second.ptr<PlaceMaterial>()) {
        layer = placeMaterial->layer;

        if (placeMaterial->material == material(pair.first, layer)) {
          failures.append(pair);
          continue;
        }

        if (damageWouldDestroy(pair.first, layer, tileDamage)) {
          if (replaceTile(pair.first, pair.second, tileDamage))
            success.append(pair);
          else
            failures.append(pair);
          continue;
        }

        toDamage.append(pair.first);
        success.append(pair);
        continue;
      }
      
      failures.append(pair);
    }

    if (!toDamage.empty())
      damageTiles(toDamage, layer, Vec2F(), tileDamage, Maybe<EntityId>());
    
  } else {
    for (auto pair : modificationList) {
      if (replaceTile(pair.first, pair.second, tileDamage))
        success.append(pair);
      else
        failures.append(pair);
    }
  }

  failures.appendAll(doApplyTileModifications(success, true, false, false));

  for (auto pair : success) {
    checkEntityBreaks(RectF::withSize(Vec2F(pair.first), Vec2F(1, 1)));
    m_liquidEngine->visitLocation(pair.first);
    m_fallingBlocksAgent->visitLocation(pair.first);
  }

  return failures;
}

bool WorldServer::damageWouldDestroy(Vec2I const& pos, TileLayer layer, TileDamage const& tileDamage) const {
  return WorldImpl::damageWouldDestroy(m_tileArray, pos, layer, tileDamage);
}

TileDamageResult WorldServer::damageTiles(List<Vec2I> const& positions, TileLayer layer, Vec2F const& sourcePosition, TileDamage const& damage, Maybe<EntityId> sourceEntity) {
  Set<Vec2I> positionSet;
  for (auto const& pos : positions)
    positionSet.add(m_geometry.xwrap(pos));

  Set<EntityPtr> damagedEntities;
  auto res = TileDamageResult::None;

  for (auto const& pos : positionSet) {
    if (auto tile = m_tileArray->modifyTile(pos)) {
      auto tileDamage = damage;
      if (isTileProtected(pos))
        tileDamage.type = TileDamageType::Protected;

      auto tileRes = TileDamageResult::None;
      if (layer == TileLayer::Foreground) {
        Vec2I entityDamagePos = pos;
        Set<Vec2I> damagePositionSet = Set<Vec2I>(positionSet);
        if (tile->rootSource) {
          entityDamagePos = tile->rootSource.value();
          damagePositionSet.add(entityDamagePos);
        }

        for (auto entity : m_entityMap->entitiesAtTile(entityDamagePos)) {
          if (!damagedEntities.contains(entity)) {
            Set<Vec2I> entitySpacesSet;
            for (auto const& space : entity->spaces())
              entitySpacesSet.add(m_geometry.xwrap(entity->tilePosition() + space));

            bool broken = entity->damageTiles(entitySpacesSet.intersection(damagePositionSet).values(), sourcePosition, tileDamage);
            if (sourceEntity.isValid() && broken) {
              Maybe<String> name;
              if (auto object = as<Object>(entity))
                name = object->name();
              sendEntityMessage(*sourceEntity, "tileEntityBroken", {
                  jsonFromVec2I(pos),
                  EntityTypeNames.getRight(entity->entityType()),
                  jsonFromMaybe(name),
                });
            }

            if (tileDamage.type == TileDamageType::Protected)
              tileRes = TileDamageResult::Protected;
            else if (broken || entity->canBeDamaged()) {
              tileRes = TileDamageResult::Normal;
              damagedEntities.add(entity);
            }
          }
        }
      }

      // Penetrating damage should carry through to the blocks behind this
      // entity.
      if (tileRes == TileDamageResult::None || tileDamageIsPenetrating(tileDamage.type)) {
        auto damageParameters = WorldImpl::tileDamageParameters(tile, layer, tileDamage);

        if (layer == TileLayer::Foreground && isRealMaterial(tile->foreground)) {
          if (!tile->rootSource || damagedEntities.empty()) {
            tile->foregroundDamage.damage(damageParameters, sourcePosition, tileDamage);

            // if the tile is broken, send a message back to the source entity with position, layer, dungeonId, and whether the tile was harvested
            if (sourceEntity.isValid() && tile->foregroundDamage.dead()) {
              sendEntityMessage(*sourceEntity, "tileBroken", {
                  jsonFromVec2I(pos),
                  TileLayerNames.getRight(TileLayer::Foreground),
                  tile->foreground,
                  tile->dungeonId,
                  tile->foregroundDamage.harvested(),
                });
            }

            queueTileDamageUpdates(pos, TileLayer::Foreground);
            m_damagedBlocks.add(pos);

            if (tileDamage.type == TileDamageType::Protected)
              tileRes = TileDamageResult::Protected;
            else
              tileRes = TileDamageResult::Normal;
          }
        } else if (layer == TileLayer::Background && isRealMaterial(tile->background)) {
          tile->backgroundDamage.damage(damageParameters, sourcePosition, tileDamage);
          
          // if the tile is broken, send a message back to the source entity with position and whether the tile was harvested
            if (sourceEntity.isValid() && tile->backgroundDamage.dead()) {
              sendEntityMessage(*sourceEntity, "tileBroken", {
                  jsonFromVec2I(pos),
                  TileLayerNames.getRight(TileLayer::Background),
                  tile->background,
                  tile->dungeonId,
                  tile->backgroundDamage.harvested(),
                });
            }

          queueTileDamageUpdates(pos, TileLayer::Background);
          m_damagedBlocks.add(pos);

          if (tileDamage.type == TileDamageType::Protected)
            tileRes = TileDamageResult::Protected;
          else
            tileRes = TileDamageResult::Normal;
        }
      }

      res = max<TileDamageResult>(res, tileRes);
    }
  }

  return res;
}

DungeonId WorldServer::dungeonId(Vec2I const& pos) const {
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  return m_tileArray->tile(pos).dungeonId;
}

bool WorldServer::isPlayerModified(RectI const& region) const {
  return m_tileArray->tileSatisfies(region, [](Vec2I const&, ServerTile const& tile) {
      return tile.dungeonId == ConstructionDungeonId || tile.dungeonId == DestroyedBlockDungeonId;
    });
}

ItemDescriptor WorldServer::collectLiquid(List<Vec2I> const& tilePositions, LiquidId liquidId) {
  float bucketSize = Root::singleton().assets()->json("/items/defaultParameters.config:liquidItems.bucketSize").toFloat();
  unsigned drainedUnits = 0;
  float nextUnit = bucketSize;
  List<ServerTile*> maybeDrainTiles;

  for (auto pos : tilePositions) {
    ServerTile* tile = m_tileArray->modifyTile(pos);
    if (tile->liquid.liquid == liquidId && !isTileProtected(pos)) {
      if (tile->liquid.level >= nextUnit) {
        tile->liquid.take(nextUnit);
        nextUnit = bucketSize;
        drainedUnits++;

        for (auto previousTile : maybeDrainTiles)
          previousTile->liquid.take(previousTile->liquid.level);

        maybeDrainTiles.clear();
      }

      if (tile->liquid.level > 0) {
        nextUnit -= tile->liquid.level;
        maybeDrainTiles.append(tile);
      }

      for (auto const& pair : m_clientInfo) {
        if (pair.second->activeSectors.contains(m_tileArray->sectorFor(pos)))
          pair.second->pendingLiquidUpdates.add(pos);
      }
      m_liquidEngine->visitLocation(pos);
    }
  }

  if (drainedUnits > 0) {
    auto liquidConfig = Root::singleton().liquidsDatabase()->liquidSettings(liquidId);
    if (liquidConfig && liquidConfig->itemDrop)
      return liquidConfig->itemDrop.multiply(drainedUnits);
  }

  return ItemDescriptor();
}

bool WorldServer::placeDungeon(String const& dungeonName, Vec2I const& position, Maybe<DungeonId> dungeonId, bool forcePlacement) {
  m_generatingDungeon = true;
  m_tileProtectionEnabled = false;

  auto seed = worldTemplate()->seedFor(position[0], position[1]);
  auto facade = make_shared<DungeonGeneratorWorld>(this, true);
  bool placed = false;
  DungeonGenerator dungeonGenerator(dungeonName, seed, m_worldTemplate->threatLevel(), dungeonId, m_explorationProfile.get());
  if (auto generateResult = dungeonGenerator.generate(facade, position, false, forcePlacement)) {
    auto worldGenerator = make_shared<WorldGenerator>(this);
    for (auto position : generateResult->second) {
      if (ServerTile* tile = modifyServerTile(position))
        worldGenerator->replaceBiomeBlocks(tile, m_worldTemplate);
    }
    placed = true;
  }

  m_tileProtectionEnabled = true;
  m_generatingDungeon = false;

  return placed;
}

void WorldServer::addBiomeRegion(Vec2I const& position, String const& biomeName, String const& subBlockSelector, int width) {
  // Sectors reach the Terraform level before the template changes. Hold the lock
  // until both are done, or a region thread reapplies the old biome.
  // With the preview off, the generation thread may be inside the same template.
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  LogicalWindowLiveGuard logicalWindowLiveGuard(
      m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);

  width = std::min(width, (int)m_worldTemplate->size()[0]);

  auto regions = m_worldTemplate->previewAddBiomeRegion(position, width);

  if (regions.empty()) {
    Logger::info("Aborting addBiomeRegion as it would have no result!");
    return;
  }

  PendingBiomeChange change;
  change.position = position;
  change.biomeName = biomeName;
  change.subBlockSelector = subBlockSelector;
  change.width = width;
  for (auto region : regions) {
    for (auto sector : m_worldStorage->sectorsForRegion(region)) {
      m_worldStorage->triggerTerraformSector(sector);
      change.sectors.append(sector);
    }
  }
  m_pendingBiomeChanges.append(std::move(change));
}

void WorldServer::expandBiomeRegion(Vec2I const& position, int newWidth) {
  // Same as addBiomeRegion.
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  LogicalWindowLiveGuard logicalWindowLiveGuard(
      m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);

  newWidth = std::min(newWidth, (int)m_worldTemplate->size()[0]);

  auto regions = m_worldTemplate->previewExpandBiomeRegion(position, newWidth);

  // The add that creates this biome may still be queued. Keep the expand and
  // choose its sectors after that add has changed the template.
  if (regions.empty() && m_pendingBiomeChanges.empty()) {
    Logger::info("Aborting expandBiomeRegion as it would have no result!");
    return;
  }

  PendingBiomeChange change;
  change.expand = true;
  change.position = position;
  change.width = newWidth;
  for (auto region : regions) {
    for (auto sector : m_worldStorage->sectorsForRegion(region)) {
      m_worldStorage->triggerTerraformSector(sector);
      change.sectors.append(sector);
    }
  }
  m_pendingBiomeChanges.append(std::move(change));
}

bool WorldServer::biomeChangePending() const {
  return !m_pendingBiomeChanges.empty();
}

void WorldServer::finishPendingTerrainChanges() {
  // The generation thread and, with the preview on, the region threads do the
  // work. This thread only waits, and it does not hold the generation lock.
  double deadline = Time::monotonicTime() + 30.0;
  while (Time::monotonicTime() < deadline) {
    applyPendingBiomeChanges();
    applyPendingCentralStructure();
    if (!biomeChangePending() && !m_pendingCentralPlacement && !m_pendingCentralRemoval
        && !m_worldStorage->terraformWorkPending())
      return;
    m_worldStorage->waitForWorldGenerationProgress();
  }
}

void WorldServer::applyPendingBiomeChanges() {
  while (!m_pendingBiomeChanges.empty()) {
    auto& change = m_pendingBiomeChanges.first();
    if (change.expand && change.sectors.empty()) {
      auto regions = m_worldTemplate->previewExpandBiomeRegion(change.position, change.width);
      if (regions.empty())
        return;
      for (auto region : regions) {
        for (auto sector : m_worldStorage->sectorsForRegion(region)) {
          m_worldStorage->triggerTerraformSector(sector);
          change.sectors.append(sector);
        }
      }
      return;
    }
    for (auto const& sector : change.sectors) {
      auto level = m_worldStorage->sectorGenerationLevel(sector);
      if (!level || *level != SectorGenerationLevel::Terraform)
        return;
    }
    if (change.expand)
      m_worldTemplate->expandBiomeRegion(change.position, change.width);
    else
      m_worldTemplate->addBiomeRegion(change.position, change.biomeName, change.subBlockSelector, change.width);
    m_pendingBiomeChanges.eraseAt(0);
  }
}

bool WorldServer::pregenerateAddBiome(Vec2I const& position, int width) {
  auto regions = m_worldTemplate->previewAddBiomeRegion(position, width);

  bool generationComplete = true;
  for (auto region : regions)
    generationComplete = generationComplete && signalRegion(region);

  return generationComplete;
}

bool WorldServer::pregenerateExpandBiome(Vec2I const& position, int newWidth) {
  auto regions = m_worldTemplate->previewExpandBiomeRegion(position, newWidth);

  bool generationComplete = true;
  for (auto region : regions)
    generationComplete = generationComplete && signalRegion(region);

  return generationComplete;
}

void WorldServer::setLayerEnvironmentBiome(Vec2I const& position) {
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  LogicalWindowLiveGuard logicalWindowLiveGuard(
      m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);

  auto biomeName = m_worldTemplate->setLayerEnvironmentBiome(position);

  auto layoutJson = m_worldTemplate->worldLayout()->toJson();
  for (auto const& pair : m_clientInfo)
    pair.second->outgoingPackets.append(make_shared<WorldLayoutUpdatePacket>(layoutJson));
}

void WorldServer::setPlanetType(String const& planetType, String const& primaryBiomeName) {
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  LogicalWindowLiveGuard logicalWindowLiveGuard(
      m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);

  if (auto terrestrialParameters = as<TerrestrialWorldParameters>(m_worldTemplate->worldParameters())) {
    if (terrestrialParameters->typeName != planetType) {
      auto newTerrestrialParameters = make_shared<TerrestrialWorldParameters>(*terrestrialParameters);

      newTerrestrialParameters->typeName = planetType;
      newTerrestrialParameters->primaryBiome = primaryBiomeName;

      auto biomeDatabase = Root::singleton().biomeDatabase();
      auto newWeatherPool = biomeDatabase->biomeWeathers(primaryBiomeName, m_worldTemplate->worldSeed(), m_worldTemplate->threatLevel());
      newTerrestrialParameters->weatherPool = newWeatherPool;

      auto newSkyColors = biomeDatabase->biomeSkyColoring(primaryBiomeName, m_worldTemplate->worldSeed());
      newTerrestrialParameters->skyColoring = newSkyColors;

      newTerrestrialParameters->airless = biomeDatabase->biomeIsAirless(primaryBiomeName);
      newTerrestrialParameters->environmentStatusEffects = {};

      newTerrestrialParameters->terraformed = true;

      m_worldTemplate->setWorldParameters(newTerrestrialParameters);

      for (auto const& pair : m_clientInfo)
        pair.second->outgoingPackets.append(make_shared<WorldParametersUpdatePacket>(netStoreVisitableWorldParameters(newTerrestrialParameters)));

      auto newSkyParameters = SkyParameters(m_worldTemplate->skyParameters(), newTerrestrialParameters);
      m_worldTemplate->setSkyParameters(newSkyParameters);

      auto referenceClock = m_sky->referenceClock();
      m_sky = make_shared<Sky>(m_worldTemplate->skyParameters(), false);
      m_sky->setReferenceClock(referenceClock);

      setupWeatherDomains(true);

      m_newPlanetType = pair<String, String>{planetType, primaryBiomeName};
    }
  }
}


void WorldServer::setWeatherIndex(size_t weatherIndex, bool force) {
  surfaceWeather()->setWeatherIndex(weatherIndex, force);
}

void WorldServer::setWeather(String const& weatherName, bool force) {
  surfaceWeather()->setWeather(weatherName, force);
}

void WorldServer::setWeather(Vec2F const& position, String const& weatherName, bool force) {
  weatherAt(position)->setWeather(weatherName, force);
}

StringList WorldServer::weatherList() const {
  return surfaceWeather()->weatherList();
}

StringList WorldServer::weatherList(Vec2F const& position) const {
  return weatherAt(position)->weatherList();
}

Maybe<pair<String, String>> WorldServer::pullNewPlanetType() {
  if (m_newPlanetType)
    return m_newPlanetType.take();
  return {};
}

Maybe<float> WorldServer::sectorTimeToLive(Vec2I const& position) const {
  if (auto s = m_worldStorage->sectorForPosition(position))
    return m_worldStorage->sectorTimeToLive(*s);
  return {};
}

bool WorldServer::isTileProtected(Vec2I const& pos) const {
  if (!m_tileProtectionEnabled)
    return false;

  auto const& tile = m_tileArray->tile(pos);
  return m_protectedDungeonIds.contains(tile.dungeonId);
}

bool WorldServer::getTileProtection(DungeonId dungeonId) const {
  return m_protectedDungeonIds.contains(dungeonId);
}

void WorldServer::setTileProtection(DungeonId dungeonId, bool isProtected) {
  bool updated = false;
  if (isProtected) {
    updated = m_protectedDungeonIds.add(dungeonId);
  } else {
    updated = m_protectedDungeonIds.remove(dungeonId);
  }

  if (updated) {
    for (auto const& pair : m_clientInfo) {
      if (pair.second->clientState.netCompatibilityRules().version() >= 20 || connectionHasPermission(pair.first, WorldPermissionType::Build) || !NoPermissionProtectedDungeonIds.contains(dungeonId))
        pair.second->outgoingPackets.append(make_shared<UpdateTileProtectionPacket>(dungeonId, isProtected));
    }
  
    Logger::info("Protected dungeonIds for world set to {}", m_protectedDungeonIds);
  }
}

size_t WorldServer::setTileProtection(List<DungeonId> const& dungeonIds, bool isProtected) {
  List<PacketPtr> updates;
  List<PacketPtr> permissionUpdates;
  updates.reserve(dungeonIds.size());
  for (auto const& dungeonId : dungeonIds)
    if (isProtected ? m_protectedDungeonIds.add(dungeonId) : m_protectedDungeonIds.remove(dungeonId)) {
      if (!NoPermissionProtectedDungeonIds.contains(dungeonId)) {
        updates.append(make_shared<UpdateTileProtectionPacket>(dungeonId, isProtected));
      } else {
        permissionUpdates.append(make_shared<UpdateTileProtectionPacket>(dungeonId, isProtected));
      }
    }

  if (updates.empty())
    return 0;

  for (auto const& pair : m_clientInfo) {
    pair.second->outgoingPackets.appendAll(updates);
    if (pair.second->clientState.netCompatibilityRules().version() >= 20 || connectionHasPermission(pair.first, WorldPermissionType::Build))
      pair.second->outgoingPackets.appendAll(permissionUpdates);
  }

  auto newDungeonIds = m_protectedDungeonIds.values();
  sort(newDungeonIds);
  Logger::info("Protected dungeonIds for world set to {}", newDungeonIds);
  return updates.size();
}

void WorldServer::setTileProtectionEnabled(bool enabled) {
  m_tileProtectionEnabled = enabled;
}

bool WorldServer::tileProtectionEnabled() const {
  return m_tileProtectionEnabled;
}

void WorldServer::setDungeonId(RectI const& tileArea, DungeonId dungeonId) {
  for (int x = tileArea.xMin(); x < tileArea.xMax(); ++x) {
    for (int y = tileArea.yMin(); y < tileArea.yMax(); ++y) {
      auto pos = Vec2I{x, y};
      if (auto tile = m_tileArray->modifyTile(pos)) {
        tile->dungeonId = dungeonId;
        queueTileUpdates(pos);
      }
    }
  }
}

void WorldServer::setDungeonGravity(DungeonId dungeonId, Maybe<float> gravity) {
  Maybe<float> current = m_dungeonIdGravity.maybe(dungeonId);
  if (gravity != current) {
    if (gravity)
      m_dungeonIdGravity[dungeonId] = *gravity;
    else
      m_dungeonIdGravity.remove(dungeonId);

    for (auto const& p : m_clientInfo)
      p.second->outgoingPackets.append(make_shared<SetDungeonGravityPacket>(dungeonId, gravity));
  }
}

float WorldServer::gravity(Vec2F const& pos) const {
  return gravityFromTile(m_tileArray->tile(Vec2I::round(pos)));
}

float WorldServer::gravityFromTile(ServerTile const& tile) const {
  return m_dungeonIdGravity.maybe(tile.dungeonId).value(m_worldTemplate->gravity());
}

bool WorldServer::isFloatingDungeonWorld() const {
  return m_worldTemplate && m_worldTemplate->worldParameters()
      && m_worldTemplate->worldParameters()->type() == WorldParametersType::FloatingDungeonWorldParameters;
}

void WorldServer::init(bool firstTime) {
  m_instanceEpoch = NextWorldServerEpoch.fetch_add(1, std::memory_order_relaxed);
  m_explorationProfile = ExplorationProfile::create("server", m_worldId);
  m_worldStorage->setExplorationProfile(m_explorationProfile);
  auto logicalThreading = Root::singleton().configuration()->get("worldThreading", JsonObject());
  m_worldStorage->setLogicalWindowPreview(logicalThreading.getBool("logicalWindowPreview", false));
  auto& root = Root::singleton();
  auto assets = root.assets();
  auto liquidsDatabase = root.liquidsDatabase();

  m_serverConfig = assets->json("/worldserver.config");
  setFidelity(WorldServerFidelity::Medium);

  m_worldStorage->setFloatingDungeonWorld(isFloatingDungeonWorld());

  m_currentTime = 0;
  m_currentStep = 0;
  m_generatingDungeon = false;
  m_geometry = WorldGeometry(m_worldTemplate->size());
  m_entityMap = m_worldStorage->entityMap();
  m_tileArray = m_worldStorage->tileArray();
  auto threading = root.configuration()->get("worldThreading", JsonObject());
  if (threading.getBool("regionShadow", false)) {
    if (m_explorationProfile && m_explorationProfile->regionalDetailsEnabled()) {
      unsigned lanes = static_cast<unsigned>(clamp<uint64_t>(
          threading.getUInt("regionShadowLanes", 4), 1, WorldRegionCoordinator::MaxTurns));
      m_regionCoordinator = make_unique<WorldRegionCoordinator>(m_instanceEpoch,
          WorldRegionPartition(m_geometry), lanes);
      Logger::info("[RegionShadow] enabled epoch={} simulatedLanes={}", m_instanceEpoch, lanes);
    } else {
      Logger::warn("[RegionShadow] requires explorationProfiling.enabled and regionalDetails");
    }
  }
  m_tileGetterFunction = [&](Vec2I pos) -> ServerTile const& { return m_tileArray->tile(pos); };
  m_damageManager = make_shared<DamageManager>(this, ServerConnectionId);
  m_wireProcessor = make_shared<WireProcessor>(m_worldStorage);
  m_luaRoot = make_shared<LuaRoot>();
  m_luaRoot->luaEngine().setNullTerminated(false);
  m_luaRoot->tuneAutoGarbageCollection(m_serverConfig.getFloat("luaGcPause"), m_serverConfig.getFloat("luaGcStepMultiplier"));

  m_sky = make_shared<Sky>(m_worldTemplate->skyParameters(), false);

  m_lightIntensityCalculator.setParameters(assets->json("/lighting.config:intensity"));

  m_entityMessageResponses = {};
  m_entityMessagePromises = {};

  m_collisionGenerator.init([=](int x, int y) {
      return m_tileArray->tile({x, y}).getCollision();
    });

  m_entityUpdateTimer = GameTimer(m_serverConfig.query("interpolationSettings.normal").getFloat("entityUpdateDelta") / 60.f);
  m_tileEntityBreakCheckTimer = GameTimer(m_serverConfig.getFloat("tileEntityBreakCheckInterval"));

  m_liquidEngine = make_shared<LiquidCellEngine<LiquidId>>(liquidsDatabase->liquidEngineParameters(), make_shared<LiquidWorld>(this));
  if (m_explorationProfile) {
    m_liquidEngine->setTransferObserver([this](Vec2I const& source, Vec2I const& destination, bool pressure) {
      auto from = m_geometry.xwrap(source);
      auto to = m_geometry.xwrap(destination);
      if (from[1] < 0 || to[1] < 0 || static_cast<unsigned>(from[1]) >= m_geometry.height()
          || static_cast<unsigned>(to[1]) >= m_geometry.height())
        return;
      if (from[0] / WorldSectorSize != to[0] / WorldSectorSize
          || from[1] / WorldSectorSize != to[1] / WorldSectorSize)
        m_explorationProfile->count(pressure ? "liquid.crossSectorPressureTransfers" : "liquid.crossSectorLevelTransfers");
    });
  }
  for (auto liquidSettings : liquidsDatabase->allLiquidSettings())
    m_liquidEngine->setLiquidTickDelta(liquidSettings->id, liquidSettings->tickDelta);

  m_fallingBlocksAgent = make_shared<FallingBlocksAgent>(make_shared<FallingBlocksWorld>(this));

  // Dungeon and spawned entity scripts may query wind or weather while the
  // initial world regions are being generated, so domains must exist first.
  setupWeatherDomains();

  setupForceRegions();

  setTileProtection(ProtectedZeroGDungeonId, true);

  try {
    // The first generateRegion starts sector threads. It releases this while it
    // waits for them.
    LogicalWindowLiveGuard liveGuard(m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
    m_spawner.init(make_shared<SpawnerWorld>(this));

    RandomSource rnd = RandomSource(m_worldTemplate->worldSeed());

    if (firstTime) {
      m_generatingDungeon = true;
      DungeonId currentDungeonId = 0;

      for (auto const& dungeon : m_worldTemplate->dungeons()) {
        Logger::info("Placing dungeon {}", dungeon.dungeon);
        int retryCounter = m_serverConfig.getInt("spawnDungeonRetries");
        while (retryCounter > 0) {
          --retryCounter;
          auto dungeonFacade = make_shared<DungeonGeneratorWorld>(this, true);
          Vec2I position = Vec2I((dungeon.baseX + rnd.randInt(0, dungeon.xVariance)) % m_geometry.width(), dungeon.baseHeight);
          DungeonGenerator dungeonGenerator(dungeon.dungeon, m_worldTemplate->worldSeed(), m_worldTemplate->threatLevel(), currentDungeonId,
              m_explorationProfile.get());
          if (auto generateResult = dungeonGenerator.generate(dungeonFacade, position, dungeon.blendWithTerrain, dungeon.force)) {
            if (dungeonGenerator.definition()->isProtected())
              setTileProtection(currentDungeonId, true);

            if (auto gravity = dungeonGenerator.definition()->gravity())
              m_dungeonIdGravity[currentDungeonId] = *gravity;

            if (auto breathable = dungeonGenerator.definition()->breathable())
              m_dungeonIdBreathable[currentDungeonId] = *breathable;

            currentDungeonId++;

            // floating dungeon worlds should force immediate generation (since there won't be terrain) to avoid
            // bottlenecking "generation" of empty generation levels during loading
            if (isFloatingDungeonWorld()) {
              for (auto region : generateResult->first)
                generateRegion(region);
            }

            break;
          }
        }
      }

      m_dungeonIdGravity[ZeroGDungeonId] = 0.0;
      m_dungeonIdGravity[ProtectedZeroGDungeonId] = 0.0;

      m_generatingDungeon = false;
    }

    if (m_adjustPlayerStart)
      m_playerStart = findPlayerStart(firstTime ? Maybe<Vec2F>() : m_playerStart);

    generateRegion(RectI::integral(RectF(m_playerStart, m_playerStart)).padded(m_serverConfig.getInt("playerStartInitialGenRadius")));
  } catch (std::exception const& e) {
    m_worldStorage->unloadAll(true);
    throw WorldServerException("Exception encountered initializing world", e);
  }
  stopSectorThreads();
}

Maybe<unsigned> WorldServer::shouldRunThisStep(String const& timingConfiguration) {
  Vec2U timing = jsonToVec2U(m_fidelityConfig.get(timingConfiguration));
  if ((m_currentStep + timing[1]) % timing[0] == 0)
    return timing[0];
  return {};
}

TileModificationList WorldServer::doApplyTileModifications(TileModificationList const& modificationList, bool allowEntityOverlap, bool ignoreTileProtection, bool updateNeighbors) {
  auto materialDatabase = Root::singleton().materialDatabase();

  TileModificationList unapplied = modificationList;
  size_t unappliedSize = unapplied.size();
  auto it = makeSMutableIterator(unapplied);
  while (it.hasNext()) {
    Vec2I pos;
    TileModification modification;
    std::tie(pos, modification) = it.next();

    if (!ignoreTileProtection && isTileProtected(pos))
      continue;

    if (auto placeMaterial = modification.ptr<PlaceMaterial>()) {
      bool allowTileOverlap = placeMaterial->collisionOverride != TileCollisionOverride::None && collisionKindFromOverride(placeMaterial->collisionOverride) < CollisionKind::Dynamic;
      if (!WorldImpl::canPlaceMaterial(m_entityMap, pos, placeMaterial->layer, placeMaterial->material, allowEntityOverlap, allowTileOverlap, m_tileGetterFunction))
        continue;

      ServerTile* tile = m_tileArray->modifyTile(pos);
      if (!tile)
        continue;

      if (placeMaterial->layer == TileLayer::Background) {
        tile->background = placeMaterial->material;
        if (placeMaterial->materialHueShift)
          tile->backgroundHueShift = *placeMaterial->materialHueShift;
        else
          tile->backgroundHueShift = m_worldTemplate->biomeMaterialHueShift(tile->blockBiomeIndex, placeMaterial->material);

        tile->backgroundColorVariant = DefaultMaterialColorVariant;
        if (tile->background == EmptyMaterialId) {
          // Remove the background mod if removing the background.
          tile->backgroundMod = NoModId;
        } else if (tile->liquid.source) {
          tile->liquid.pressure = 1.0f;
          tile->liquid.source = false;
        }
      } else {
        tile->foreground = placeMaterial->material;
        if (placeMaterial->materialHueShift)
          tile->foregroundHueShift = *placeMaterial->materialHueShift;
        else
          tile->foregroundHueShift = m_worldTemplate->biomeMaterialHueShift(tile->blockBiomeIndex, placeMaterial->material);

        tile->foregroundColorVariant = DefaultMaterialColorVariant;
        if (placeMaterial->collisionOverride != TileCollisionOverride::None)
          tile->updateCollision(collisionKindFromOverride(placeMaterial->collisionOverride));
        else
          tile->updateCollision(materialDatabase->materialCollisionKind(tile->foreground));
        if (tile->foreground == EmptyMaterialId) {
          // Remove the foreground mod if removing the foreground.
          tile->foregroundMod = NoModId;
        }
        if (materialDatabase->blocksLiquidFlow(tile->foreground))
          tile->liquid = LiquidStore();
      }

      tile->dungeonId = ConstructionDungeonId;

      if (updateNeighbors) {
        checkEntityBreaks(RectF::withSize(Vec2F(pos), Vec2F(1, 1)));
        m_liquidEngine->visitLocation(pos);
        m_fallingBlocksAgent->visitLocation(pos);
      }

      if (placeMaterial->layer == TileLayer::Foreground)
        dirtyCollision(RectI::withSize(pos, {1, 1}));
      queueTileUpdates(pos);

    } else if (auto placeMod = modification.ptr<PlaceMod>()) {
      if (!WorldImpl::canPlaceMod(pos, placeMod->layer, placeMod->mod, m_tileGetterFunction))
        continue;

      ServerTile* tile = m_tileArray->modifyTile(pos);
      if (!tile)
        continue;

      if (placeMod->layer == TileLayer::Background) {
        tile->backgroundMod = placeMod->mod;
        if (placeMod->modHueShift)
          tile->backgroundModHueShift = *placeMod->modHueShift;
        else
          tile->backgroundModHueShift = m_worldTemplate->biomeModHueShift(tile->blockBiomeIndex, placeMod->mod);
      } else {
        tile->foregroundMod = placeMod->mod;
        if (placeMod->modHueShift)
          tile->foregroundModHueShift = *placeMod->modHueShift;
        else
          tile->foregroundModHueShift = m_worldTemplate->biomeModHueShift(tile->blockBiomeIndex, placeMod->mod);
      }

      m_liquidEngine->visitLocation(pos);
      queueTileUpdates(pos);

    } else if (auto placeMaterialColor = modification.ptr<PlaceMaterialColor>()) {
      if (!WorldImpl::canPlaceMaterialColorVariant(pos, placeMaterialColor->layer, placeMaterialColor->color, m_tileGetterFunction))
        continue;

      WorldTile* tile = m_tileArray->modifyTile(pos);
      if (!tile)
        continue;

      if (placeMaterialColor->layer == TileLayer::Background) {
        tile->backgroundHueShift = 0;
        if (!materialDatabase->isMultiColor(tile->background))
          continue;
        tile->backgroundColorVariant = placeMaterialColor->color;
      } else {
        tile->foregroundHueShift = 0;
        if (!materialDatabase->isMultiColor(tile->foreground))
          continue;
        tile->foregroundColorVariant = placeMaterialColor->color;
      }

      queueTileUpdates(pos);

    } else if (auto plpacket = modification.ptr<PlaceLiquid>()) {
      if (!Root::singleton().liquidsDatabase()->isValidLiquidId(plpacket->liquid)) {
        Logger::warn("WorldServer: rejected PlaceLiquid with invalid liquid id {} at ({}, {})",
                     (int)plpacket->liquid, pos[0], pos[1]);
        continue;// leave in `unapplied` so caller sees a failure
      }
      modifyLiquid(pos, plpacket->liquid, plpacket->liquidLevel, true);
      m_liquidEngine->visitLocation(pos);
      m_fallingBlocksAgent->visitLocation(pos);
    }

    it.remove();

    if (!it.hasNext()) {
      // If we are at the end, but have made progress by applying at least one
      // modification, then start over at the beginning and keep trying more
      // modifications until we can't make any more progress.
      if (unapplied.size() != unappliedSize) {
        unappliedSize = unapplied.size();
        it.toFront();
      }
    }
  }

  return unapplied;
}

void WorldServer::updateTileEntityTiles(TileEntityPtr const& entity, bool removing, bool checkBreaks) {
  // This method of updating tile entity collision only works if each tile
  // entity's collision spaces are a subset of their normal spaces, and thus no
  // two tile entities can have collision spaces that overlap.
  // NOTE: Some entities may violate this; it's an odd thing to rely on policy
  // for and maybe we shouldn't allow tile entity configurations to specify
  // material spaces outside of their spaces

  auto& spaces = m_tileEntitySpaces[entity->entityId()];

  static List<MaterialSpace> const emptyMaterialSpaces;
  List<MaterialSpace> const& newMaterialSpaces = removing ? emptyMaterialSpaces : entity->materialSpacesRef();
  List<Vec2I> newRoots = removing || entity->ephemeral() ? List<Vec2I>() : entity->roots();

  if (!removing && spaces.materials == newMaterialSpaces && spaces.roots == newRoots)
    return;

  auto materialDatabase = Root::singleton().materialDatabase();

  // remove all old roots
  for (auto const& rootPos : spaces.roots) {
    if (auto tile = m_tileArray->modifyTile(rootPos + entity->tilePosition()))
      tile->rootSource = {};
  }

  // remove all old material spaces
  for (auto const& materialSpace : spaces.materials) {
    Vec2I pos = materialSpace.space + entity->tilePosition();

    ServerTile* tile = m_tileArray->modifyTile(pos);
    if (tile) {
      tile->rootSource = {};
      bool updatedTile = false;
      bool updatedCollision = false;
      if (isBiomeMaterial(materialSpace.material) || tile->foreground == materialSpace.material) {
        // if the world is old, the materialSpace's collision may still be in the tile
        tile->foreground = EmptyMaterialId;
        tile->foregroundMod = NoModId;
        updatedTile = true;
        updatedCollision = tile->updateCollision(CollisionKind::None);
      }
      if (tile->updateObjectCollision(CollisionKind::None))
        updatedTile = updatedCollision = true;
      if (updatedCollision) {
        m_liquidEngine->visitLocation(pos);
        m_fallingBlocksAgent->visitLocation(pos);
        dirtyCollision(RectI::withSize(pos, { 1, 1 }));
      }
      if (updatedTile)
        queueTileUpdates(pos);
    }
  }

  if (removing) {
    m_tileEntitySpaces.remove(entity->entityId());
  } else {
    // add new material spaces and update the known material spaces entry
    List<MaterialSpace> passedSpaces;
    for (auto const& materialSpace : newMaterialSpaces) {
      Vec2I pos = materialSpace.space + entity->tilePosition();

      bool updatedTile = false;
      bool updatedCollision = false;
      ServerTile* tile = m_tileArray->modifyTile(pos);
      if (tile) {
        if (tile->foreground == EmptyMaterialId) {
          tile->foreground = materialSpace.material;
          tile->foregroundMod = NoModId;
          updatedTile = true;
        }
        if (isRealMaterial(materialSpace.material))
          tile->rootSource = entity->tilePosition();
        passedSpaces.emplaceAppend(materialSpace);
        updatedTile |= updatedCollision = tile->updateObjectCollision(materialDatabase->materialCollisionKind(materialSpace.material));
      }
      if (updatedCollision) {
        m_liquidEngine->visitLocation(pos);
        m_fallingBlocksAgent->visitLocation(pos);
        dirtyCollision(RectI::withSize(pos, { 1, 1 }));
      }
      if (updatedTile)
        queueTileUpdates(pos);
    }
    spaces.materials = std::move(passedSpaces);

    // add new roots and update known roots entry
    for (auto const& rootPos : newRoots) {
      if (auto tile = m_tileArray->modifyTile(rootPos + entity->tilePosition()))
        tile->rootSource = entity->tilePosition();
    }
    spaces.roots = std::move(newRoots);
  }

  // check whether we've broken any other nearby entities
  if (checkBreaks)
    checkEntityBreaks(entity->metaBoundBox().translated(entity->position()));
}

ConnectionId WorldServer::connection() const {
  return ServerConnectionId;
}

bool WorldServer::signalRegion(RectI const& region) {
  auto sectors = m_worldStorage->sectorsForRegion(region);
  if (m_generatingDungeon) {
    // When generating a dungeon, all sector activations should immediately
    // load whatever is available and make the sector active for writing, but
    // should trigger no generation (for world generation speed).
    for (auto const& sector : sectors) {
      // loadSector starts the disk read and can return before the tiles exist.
      // The dungeon write that follows needs those tiles in the array.
      while (m_worldStorage->sectorLoadLevelOrNone(sector) < SectorLoadLevel::Tiles) {
        m_worldStorage->loadSector(sector);
        if (m_worldStorage->sectorLoadLevelOrNone(sector) < SectorLoadLevel::Tiles)
          Thread::yield();
      }
    }
  } else if (m_worldStorage->logicalWindowPreviewEnabled()) {
    m_worldStorage->noteLogicalWindowInterest(sectors);
    for (auto const& sector : sectors)
      m_worldStorage->noteSectorRequest(sector);
  } else {
    for (auto const& sector : sectors)
      m_worldStorage->queueSectorActivation(sector);
  }
  for (auto const& sector : sectors) {
    if (!m_worldStorage->sectorActive(sector))
      return false;
  }
  return true;
}

void WorldServer::generateRegion(RectI const& region) {
  // With the preview gate on, activateSector publishes the logical region and
  // waits for that region's sector thread. With the preview off, activateSector
  // only queues the sector. The generation thread finishes it.
  for (auto sector : m_worldStorage->sectorsForRegion(region))
    m_worldStorage->activateSector(sector);
}

bool WorldServer::regionActive(RectI const& region) {
  for (auto const& sector : m_worldStorage->sectorsForRegion(region)) {
    if (!m_worldStorage->sectorActive(sector))
      return false;
  }
  return true;
}

WorldServer::ScriptComponentPtr WorldServer::scriptContext(String const& contextName) {
  if (auto context = m_scriptContexts.ptr(contextName))
    return *context;
  else
    return nullptr;
}

RpcPromise<Vec2I> WorldServer::enqueuePlacement(List<BiomeItemDistribution> distributions, Maybe<DungeonId> id) {
  return m_worldStorage->enqueuePlacement(std::move(distributions), id);
}

ServerTile const& WorldServer::getServerTile(Vec2I const& position, bool withSignal) {
  if (withSignal)
    signalRegion(RectI::withSize(position, {1, 1}));

  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  return m_tileArray->tile(position);
}

ServerTile* WorldServer::modifyServerTile(Vec2I const& position, bool withSignal) {
  if (withSignal)
    signalRegion(RectI::withSize(position, {1, 1}));

  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  auto tile = m_tileArray->modifyTile(position);
  if (tile) {
    dirtyCollision(RectI::withSize(position, {1, 1}));
    m_liquidEngine->visitLocation(position);
    queueTileUpdates(position);
  }
  return tile;
}

EntityId WorldServer::loadUniqueEntity(String const& uniqueId) {
  return m_worldStorage->loadUniqueEntity(uniqueId);
}

EntityId WorldServer::loadUniqueEntityForScript(String const& uniqueId) {
  LogicalWindowLiveGuard liveGuard(m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
  return m_worldStorage->loadUniqueEntityAndWait(uniqueId);
}

WorldTemplatePtr WorldServer::worldTemplate() const {
  return m_worldTemplate;
}

SkyPtr WorldServer::sky() const {
  return m_sky;
}

void WorldServer::modifyLiquid(Vec2I const& pos, LiquidId liquid, float quantity, bool additive) {
  if (liquid == EmptyLiquidId)
    quantity = 0;

  if (ServerTile* tile = m_tileArray->modifyTile(pos)) {
    auto materialDatabase = Root::singleton().materialDatabase();
    if (tile->foreground == EmptyMaterialId || !isSolidColliding(materialDatabase->materialCollisionKind(tile->foreground))) {
      if (additive && liquid == tile->liquid.liquid)
        quantity += tile->liquid.level;

      setLiquid(pos, liquid, quantity, tile->liquid.pressure);
      m_liquidEngine->visitLocation(pos);
    }
  }
}

void WorldServer::setLiquid(Vec2I const& pos, LiquidId liquid, float level, float pressure) {
  if (ServerTile* tile = m_tileArray->modifyTile(pos)) {
    if (liquid == EmptyLiquidId)
      level = 0;

    if (auto netUpdate = tile->liquid.update(liquid, level, pressure)) {
      for (auto const& pair : m_clientInfo) {
        if (pair.second->activeSectors.contains(m_tileArray->sectorFor(pos)))
          pair.second->pendingLiquidUpdates.add(pos);
      }
    }
  }
}

List<ItemDescriptor> WorldServer::destroyBlock(TileLayer layer, Vec2I const& pos, bool genItems, bool destroyModFirst, bool updateNeighbors) {
  auto materialDatabase = Root::singleton().materialDatabase();

  auto* tile = m_tileArray->modifyTile(pos);
  if (!tile)
    return {};

  List<ItemDescriptor> drops;

  if (layer == TileLayer::Background) {
    if (isRealMod(tile->backgroundMod) && destroyModFirst
        && !materialDatabase->modBreaksWithTile(tile->backgroundMod)) {
      if (genItems) {
        if (auto drop = materialDatabase->modItemDrop(tile->backgroundMod))
          drops.append(drop);
      }
      tile->backgroundMod = NoModId;
    } else {
      if (genItems) {
        if (auto drop = materialDatabase->materialItemDrop(tile->background))
          drops.append(drop);
        if (auto drop = materialDatabase->modItemDrop(tile->backgroundMod))
          drops.append(drop);
      }
      tile->background = EmptyMaterialId;
      tile->backgroundColorVariant = DefaultMaterialColorVariant;
      tile->backgroundHueShift = 0;
      tile->backgroundMod = NoModId;
    }

    tile->backgroundDamage.reset();

  } else {
    if (isRealMod(tile->foregroundMod) && destroyModFirst
        && !materialDatabase->modBreaksWithTile(tile->foregroundMod)) {
      if (genItems) {
        if (auto drop = materialDatabase->modItemDrop(tile->foregroundMod))
          drops.append(drop);
      }
      tile->foregroundMod = NoModId;
    } else {
      if (genItems) {
        if (auto drop = materialDatabase->materialItemDrop(tile->foreground))
          drops.append(drop);
        if (auto drop = materialDatabase->modItemDrop(tile->foregroundMod))
          drops.append(drop);
      }
      tile->foreground = EmptyMaterialId;
      tile->foregroundColorVariant = DefaultMaterialColorVariant;
      tile->foregroundHueShift = 0;
      tile->foregroundMod = NoModId;
      tile->updateCollision(CollisionKind::None);
      dirtyCollision(RectI::withSize(pos, {1, 1}));
    }

    tile->foregroundDamage.reset();
  }

  if (tile->background == EmptyMaterialId && tile->foreground == EmptyMaterialId) {
    auto blockInfo = m_worldTemplate->blockInfo(pos[0], pos[1]);
    if (blockInfo.oceanLiquid != EmptyLiquidId && !blockInfo.encloseLiquids && pos[1] < blockInfo.oceanLiquidLevel)
      tile->liquid = LiquidStore::endless(blockInfo.oceanLiquid, blockInfo.oceanLiquidLevel - pos[1]);
  }

  tile->dungeonId = DestroyedBlockDungeonId;

  if (updateNeighbors) {
    checkEntityBreaks(RectF::withSize(Vec2F(pos), Vec2F(1, 1)));
    m_liquidEngine->visitLocation(pos);
    m_fallingBlocksAgent->visitLocation(pos);
  }
  queueTileUpdates(pos);
  queueTileDamageUpdates(pos, layer);

  return drops;
}

void WorldServer::queueUpdatePackets(ConnectionId clientId, bool sendRemoteUpdates) {
  auto const& clientInfo = m_clientInfo.get(clientId);
  clientInfo->outgoingPackets.append(make_shared<StepUpdatePacket>(m_currentTime));

  Maybe<String> weatherDomain;
  auto clientWindow = clientInfo->clientState.window();
  if (clientWindow.isEmpty()) {
    weatherDomain = clientInfo->weatherDomain;
  } else if (auto layer = m_worldTemplate->weatherLayerAt(Vec2I::floor(clientInfo->clientState.windowCenter()))) {
    weatherDomain = layer->domain;
  }
  bool weatherDomainChanged = weatherDomain != clientInfo->weatherDomain;
  if (weatherDomainChanged) {
    clientInfo->weatherDomain = weatherDomain;
    clientInfo->weatherNetVersion = 0;
  }

  if (shouldRunThisStep("environmentUpdate") || weatherDomainChanged) {
    ByteArray skyDelta;
    tie(skyDelta, clientInfo->skyNetVersion) = m_sky->writeUpdate(clientInfo->skyNetVersion, clientInfo->clientState.netCompatibilityRules());

    ByteArray weatherDelta;
    tie(weatherDelta, clientInfo->weatherNetVersion) = weatherForDomain(clientInfo->weatherDomain)->writeUpdate(clientInfo->weatherNetVersion, clientInfo->clientState.netCompatibilityRules());

    if (!skyDelta.empty() || !weatherDelta.empty())
      clientInfo->outgoingPackets.append(make_shared<EnvironmentUpdatePacket>(std::move(skyDelta), std::move(weatherDelta)));
  }

  unsigned sendBudget = sectorSendBudgetPerClient(m_serverConfig.optUInt("sectorSendBudgetPerClient"));
  size_t byteBudget = sectorSendByteBudgetPerClient(m_serverConfig.optUInt("sectorSendByteBudgetPerClient"));
  auto readySectors = selectReadySectorsToSend(clientInfo->pendingSectors.values(),
      [this](ServerTileSectorArray::Sector const& sector) {
        return m_worldStorage->sectorActive(sector);
      },
      sendBudget);
  size_t bytesSent = 0;
  unsigned sectorsSent = 0;
  for (auto sector : readySectors) {
    shared_ptr<TileArrayUpdatePacket> tileArrayUpdate;
    if (auto cached = m_sectorTilePackets.ptr(sector)) {
      tileArrayUpdate = *cached;
    } else {
      tileArrayUpdate = make_shared<TileArrayUpdatePacket>();
      auto sectorTiles = m_tileArray->sectorRegion(sector);
      tileArrayUpdate->min = sectorTiles.min();
      tileArrayUpdate->array.resize(Vec2S(sectorTiles.width(), sectorTiles.height()));
      for (int x = sectorTiles.xMin(); x < sectorTiles.xMax(); ++x) {
        for (int y = sectorTiles.yMin(); y < sectorTiles.yMax(); ++y)
          writeNetTile({x, y}, tileArrayUpdate->array(x - sectorTiles.xMin(), y - sectorTiles.yMin()));
      }
      m_sectorTilePackets.add(sector, tileArrayUpdate);
    }

    DataStreamBuffer packetBytes;
    tileArrayUpdate->write(packetBytes);
    size_t packetSize = packetBytes.data().size();
    // The first sector of the update still goes out when it alone exceeds the
    // byte budget, so a client is not stuck behind a packet that never fits.
    if (sectorsSent > 0 && bytesSent + packetSize > byteBudget)
      break;

    clientInfo->outgoingPackets.append(tileArrayUpdate);
    if (m_explorationProfile)
      m_explorationProfile->recordTilePacket(tileArrayUpdate->min);
    clientInfo->pendingSectors.remove(sector);
    bytesSent += packetSize;
    ++sectorsSent;
  }

  for (auto pos : clientInfo->pendingTileUpdates) {
    auto tileUpdate = make_shared<TileUpdatePacket>();
    tileUpdate->position = pos;
    writeNetTile(pos, tileUpdate->tile);

    clientInfo->outgoingPackets.append(tileUpdate);
  }
  clientInfo->pendingTileUpdates.clear();

  for (auto pair : clientInfo->pendingTileDamageUpdates) {
    auto tile = m_tileArray->tile(pair.first);
    if (pair.second == TileLayer::Foreground)
      clientInfo->outgoingPackets.append(
          make_shared<TileDamageUpdatePacket>(pair.first, TileLayer::Foreground, tile.foregroundDamage));
    else
      clientInfo->outgoingPackets.append(
          make_shared<TileDamageUpdatePacket>(pair.first, TileLayer::Background, tile.backgroundDamage));
  }
  clientInfo->pendingTileDamageUpdates.clear();

  for (auto pos : clientInfo->pendingLiquidUpdates) {
    auto tile = m_tileArray->tile(pos);
    clientInfo->outgoingPackets.append(make_shared<TileLiquidUpdatePacket>(pos, tile.liquid.netUpdate()));
  }
  clientInfo->pendingLiquidUpdates.clear();

  HashSet<EntityPtr> monitoredEntities;
  for (auto const& monitoredRegion : clientInfo->monitoringRegions(m_entityMap))
    monitoredEntities.addAll(m_entityMap->entityQuery(RectF(monitoredRegion)));

  auto entityFactory = Root::singleton().entityFactory();
  auto outOfMonitoredRegionsEntities = HashSet<EntityId>::from(clientInfo->clientSlavesNetVersion.keys());
  for (auto const& monitoredEntity : monitoredEntities)
    outOfMonitoredRegionsEntities.remove(monitoredEntity->entityId());
  for (auto entityId : outOfMonitoredRegionsEntities) {
    clientInfo->outgoingPackets.append(make_shared<EntityDestroyPacket>(entityId, ByteArray(), false));
    clientInfo->clientSlavesNetVersion.remove(entityId);
  }

  HashMap<ConnectionId, shared_ptr<EntityUpdateSetPacket>> updateSetPackets;
  if (sendRemoteUpdates || clientInfo->info->local)
    updateSetPackets.add(ServerConnectionId, make_shared<EntityUpdateSetPacket>(ServerConnectionId));
  for (auto const& p : m_clientInfo) {
    if (p.first != clientId && p.second->pendingForward)
      updateSetPackets.add(p.first, make_shared<EntityUpdateSetPacket>(p.first));
  }

  for (auto const& monitoredEntity : monitoredEntities) {
    EntityId entityId = monitoredEntity->entityId();
    ConnectionId connectionId = connectionForEntity(entityId);
    if (connectionId != clientId) {
      auto netRules = clientInfo->clientState.netCompatibilityRules();
      if (auto version = clientInfo->clientSlavesNetVersion.ptr(entityId)) {
        if (auto updateSetPacket = updateSetPackets.value(connectionId)) {
          auto pair = make_pair(entityId, *version);
          auto& cache = m_netStateCache[netRules];
          auto i = cache.find(pair);
          if (i == cache.end())
            i = cache.insert(pair, monitoredEntity->writeNetState(*version, netRules)).first;
          const auto& netState = i->second;
          if (!netState.first.empty())
            updateSetPacket->deltas[entityId] = netState.first;
          *version = netState.second;
        }
      } else if (!monitoredEntity->masterOnly()) {
        // Client was unaware of this entity until now
        auto firstUpdate = monitoredEntity->writeNetState(0, netRules);
        clientInfo->clientSlavesNetVersion.add(entityId, firstUpdate.second);
        clientInfo->outgoingPackets.append(make_shared<EntityCreatePacket>(monitoredEntity->entityType(),
              entityFactory->netStoreEntity(monitoredEntity, netRules), std::move(firstUpdate.first), entityId));
      }
    }
  }

  for (auto& p : updateSetPackets)
    clientInfo->outgoingPackets.append(std::move(p.second));
}

void WorldServer::updateDamage(float dt) {
  m_damageManager->update(dt);

  // Do nothing with damage notifications at the moment.
  m_damageManager->pullPendingNotifications();

  for (auto const& remoteHitRequest : m_damageManager->pullRemoteHitRequests())
    m_clientInfo.get(remoteHitRequest.destinationConnection())
        ->outgoingPackets.append(make_shared<HitRequestPacket>(remoteHitRequest));

  for (auto const& remoteDamageRequest : m_damageManager->pullRemoteDamageRequests())
    m_clientInfo.get(remoteDamageRequest.destinationConnection())
        ->outgoingPackets.append(make_shared<DamageRequestPacket>(remoteDamageRequest));

  for (auto const& remoteDamageNotification : m_damageManager->pullRemoteDamageNotifications()) {
    for (auto const& pair : m_clientInfo) {
      if (pair.second->needsDamageNotification(remoteDamageNotification))
        pair.second->outgoingPackets.append(make_shared<DamageNotificationPacket>(remoteDamageNotification));
    }
  }
}

void WorldServer::sync() {
  finishPendingTerrainChanges();
  // The generation thread writes the same sectors. Hold it still while they
  // are copied out, or a neighbor can be unloaded between the wait and the save.
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  writeMetadata();
  m_worldStorage->sync();
}

void WorldServer::unloadAll(bool force) {
  m_worldStorage->unloadAll(force);
}

WorldChunks WorldServer::readChunks() {
  // A save must see the biome and the structure after the queued work finished.
  finishPendingTerrainChanges();
  PreviewOffGenerationGuard generationGuard(previewOffGenerationStorage(m_worldStorage.get()));
  writeMetadata();
  return m_worldStorage->readChunks();
}

void WorldServer::updateDamagedBlocks(float dt) {
  auto materialDatabase = Root::singleton().materialDatabase();

  for (auto pos : m_damagedBlocks.values()) {
    auto tile = m_tileArray->modifyTile(pos);
    if (!tile) {
      m_damagedBlocks.remove(pos);
      continue;
    }

    Vec2F dropPosition = centerOfTile(pos);
    if (tile->foregroundDamage.dead()) {
      bool harvested = tile->foregroundDamage.harvested();
      for (auto drop : destroyBlock(TileLayer::Foreground, pos, harvested, !tileDamageIsPenetrating(tile->foregroundDamage.damageType())))
        addEntity(ItemDrop::createRandomizedDrop(drop, dropPosition));

    } else if (tile->foregroundDamage.damaged()) {
      if (isRealMaterial(tile->foreground)) {
        if (isRealMod(tile->foregroundMod)) {
          if (tileDamageIsPenetrating(tile->foregroundDamage.damageType()))
            tile->foregroundDamage.recover(materialDatabase->materialDamageParameters(tile->foreground), dt);
          else if (materialDatabase->modBreaksWithTile(tile->foregroundMod))
            tile->foregroundDamage.recover(materialDatabase->modDamageParameters(tile->foregroundMod).sum(materialDatabase->materialDamageParameters(tile->foreground)), dt);
          else
            tile->foregroundDamage.recover(materialDatabase->modDamageParameters(tile->foregroundMod), dt);
        } else
          tile->foregroundDamage.recover(materialDatabase->materialDamageParameters(tile->foreground), dt);
      } else
        tile->foregroundDamage.reset();

      queueTileDamageUpdates(pos, TileLayer::Foreground);
    }

    if (tile->backgroundDamage.dead()) {
      bool harvested = tile->backgroundDamage.harvested();
      for (auto drop : destroyBlock(TileLayer::Background, pos, harvested, !tileDamageIsPenetrating(tile->backgroundDamage.damageType())))
        addEntity(ItemDrop::createRandomizedDrop(drop, dropPosition));

    } else if (tile->backgroundDamage.damaged()) {
      if (isRealMaterial(tile->background)) {
        if (isRealMod(tile->backgroundMod)) {
          if (tileDamageIsPenetrating(tile->backgroundDamage.damageType()))
            tile->backgroundDamage.recover(materialDatabase->materialDamageParameters(tile->background), dt);
          else if (materialDatabase->modBreaksWithTile(tile->backgroundMod))
            tile->backgroundDamage.recover(materialDatabase->modDamageParameters(tile->backgroundMod).sum(materialDatabase->materialDamageParameters(tile->background)), dt);
          else
            tile->backgroundDamage.recover(materialDatabase->modDamageParameters(tile->backgroundMod), dt);
        } else {
          tile->backgroundDamage.recover(materialDatabase->materialDamageParameters(tile->background), dt);
        }
      } else {
        tile->backgroundDamage.reset();
      }

      queueTileDamageUpdates(pos, TileLayer::Background);
    }

    if (tile->backgroundDamage.healthy() && tile->foregroundDamage.healthy())
      m_damagedBlocks.remove(pos);
  }
}

void WorldServer::checkEntityBreaks(RectF const& rect) {
  for (auto tileEntity : m_entityMap->query<TileEntity>(rect))
    tileEntity->checkBroken();
}

void WorldServer::queueTileUpdates(Vec2I const& pos) {
  for (auto const& pair : m_clientInfo) {
    if (pair.second->activeSectors.contains(m_tileArray->sectorFor(pos)))
      pair.second->pendingTileUpdates.add(pos);
  }
}

void WorldServer::queueTileDamageUpdates(Vec2I const& pos, TileLayer layer) {
  for (auto const& pair : m_clientInfo) {
    if (pair.second->activeSectors.contains(m_tileArray->sectorFor(pos)))
      pair.second->pendingTileDamageUpdates.add({pos, layer});
  }
}

void WorldServer::writeNetTile(Vec2I const& pos, NetTile& netTile) const {
  auto const& tile = m_tileArray->tile(pos);
  netTile.foreground = tile.foreground;
  netTile.foregroundHueShift = tile.foregroundHueShift;
  netTile.foregroundColorVariant = tile.foregroundColorVariant;
  netTile.foregroundMod = tile.foregroundMod;
  netTile.foregroundModHueShift = tile.foregroundModHueShift;
  netTile.background = tile.background;
  netTile.backgroundHueShift = tile.backgroundHueShift;
  netTile.backgroundColorVariant = tile.backgroundColorVariant;
  netTile.backgroundMod = tile.backgroundMod;
  netTile.backgroundModHueShift = tile.backgroundModHueShift;
  netTile.liquid = tile.liquid.netUpdate();
  netTile.collision = tile.getCollision();
  netTile.blockBiomeIndex = tile.blockBiomeIndex;
  netTile.environmentBiomeIndex = tile.environmentBiomeIndex;
  netTile.dungeonId = tile.dungeonId;
}

void WorldServer::dirtyCollision(RectI const& region) {
  TileRevisionScope revisionScope(TileRevisionCause::CollisionCache, m_tileArray->revisionTrackingEnabled());
  auto dirtyRegion = region.padded(CollisionGenerator::BlockInfluenceRadius);
  for (int x = dirtyRegion.xMin(); x < dirtyRegion.xMax(); ++x) {
    for (int y = dirtyRegion.yMin(); y < dirtyRegion.yMax(); ++y) {
      m_tileArray->modifyCollisionCache({x, y}, [](bool& dirty, auto&) { dirty = true; });
    }
  }
}

void WorldServer::freshenCollision(RectI const& region) {
  RectI freshenRegion = RectI::null();
  {
    TileRevisionScope revisionScope(TileRevisionCause::CollisionQuery, m_tileArray->revisionTrackingEnabled());
    for (int x = region.xMin(); x < region.xMax(); ++x) {
      for (int y = region.yMin(); y < region.yMax(); ++y) {
        if (m_tileArray->tileLoaded({x, y}) && m_tileArray->tile({x, y}).collisionCacheDirty)
          freshenRegion.combine(RectI(x, y, x + 1, y + 1));
      }
    }
  }

  if (!freshenRegion.isNull()) {
    TileRevisionScope revisionScope(TileRevisionCause::CollisionCache, m_tileArray->revisionTrackingEnabled());
    for (int x = freshenRegion.xMin(); x < freshenRegion.xMax(); ++x) {
      for (int y = freshenRegion.yMin(); y < freshenRegion.yMax(); ++y) {
        m_tileArray->modifyCollisionCache({x, y}, [](bool& dirty, auto& cache) {
          dirty = false;
          cache.clear();
        });
      }
    }

    for (auto collisionBlock : m_collisionGenerator.getBlocks(freshenRegion)) {
      m_tileArray->modifyCollisionCache(collisionBlock.space, [&](bool&, auto& cache) {
        cache.append(std::move(collisionBlock));
      });
    }
  }
}

void WorldServer::removeEntity(EntityId entityId, bool andDie) {
  auto entity = m_entityMap->entity(entityId);
  if (!entity)
    return;

  if (auto tileEntity = as<TileEntity>(entity))
    updateTileEntityTiles(tileEntity, true);

  if (andDie)
    entity->destroy(nullptr);

  // OT-527: after die(), clear reciprocal wire links on peers. Sector-owned
  // Objects skip WireProcessor::loadNetwork orphan cleanup (processExcluding).
  // Only andDie — unload must not tear down wiring that should return with the entity.
  if (andDie) {
    if (auto wireEntity = as<WireEntity>(entity)) {
      disconnectWirePeersOnDestroy(wireEntity.get(), [this](Vec2I const& tile) {
          return atTile<WireEntity>(tile);
        });
    }
  }

  for (auto const& pair : m_clientInfo) {
    auto& clientInfo = pair.second;
    if (auto version = clientInfo->clientSlavesNetVersion.maybeTake(entity->entityId())) {
      auto netRules = clientInfo->clientState.netCompatibilityRules();
      ByteArray finalDelta = entity->writeNetState(*version, netRules).first;
      clientInfo->outgoingPackets.append(make_shared<EntityDestroyPacket>(entity->entityId(), std::move(finalDelta), andDie));
    }
  }

  m_entityMap->removeEntity(entityId);
  entity->uninit();
}

float WorldServer::windLevel(Vec2F const& pos) const {
  return WorldImpl::windLevel(m_tileArray, pos, weatherAt(pos)->wind());
}

float WorldServer::lightLevel(Vec2F const& pos) const {
  return WorldImpl::lightLevel(m_tileArray, m_entityMap, m_geometry, m_worldTemplate, m_sky, m_lightIntensityCalculator, pos);
}

void WorldServer::setDungeonBreathable(DungeonId dungeonId, Maybe<bool> breathable) {
  Maybe<bool> current = m_dungeonIdBreathable.maybe(dungeonId);
  if (breathable != current) {
    if (breathable)
      m_dungeonIdBreathable[dungeonId] = *breathable;
    else
      m_dungeonIdBreathable.remove(dungeonId);

    for (auto const& p : m_clientInfo)
      p.second->outgoingPackets.append(make_shared<SetDungeonBreathablePacket>(dungeonId, breathable));
  }
}



bool WorldServer::breathable(Vec2F const& pos) const {
  return WorldImpl::breathable(this, m_tileArray, m_dungeonIdBreathable, m_worldTemplate, pos);
}

float WorldServer::threatLevel() const {
  return m_worldTemplate->threatLevel();
}

StringList WorldServer::environmentStatusEffects(Vec2F const& pos) const {
  return m_worldTemplate->environmentStatusEffects(floor(pos[0]), floor(pos[1]));
}

StringList WorldServer::weatherStatusEffects(Vec2F const& pos) const {
  auto weather = weatherAt(pos);
  if (!weather->statusEffects().empty()) {
     if (exposedToWeather(pos))
      return weather->statusEffects();
  }

  return {};
}

bool WorldServer::exposedToWeather(Vec2F const& pos) const {
  auto layer = m_worldTemplate->weatherLayerAt(Vec2I::floor(pos));
  auto domain = layer && layer->domain ? m_worldTemplate->weatherDomain(*layer->domain) : nullptr;
  if (domain && pos[1] > domain->effectsMinHeight && liquidLevel(Vec2I::floor(pos)).liquid == EmptyLiquidId) {
    auto assets = Root::singleton().assets();
    float weatherRayCheckDistance = assets->json("/weather.config:weatherRayCheckDistance").toFloat();
    float weatherRayCheckWindInfluence = assets->json("/weather.config:weatherRayCheckWindInfluence").toFloat();

    auto offset = Vec2F(-weatherAt(pos)->wind() * weatherRayCheckWindInfluence, weatherRayCheckDistance).normalized() * weatherRayCheckDistance;

    return !lineCollision({pos, pos + offset});
  }

  return false;
}

Maybe<String> WorldServer::activeWeather(Vec2F const& pos) const {
  auto weather = weatherAt(pos);
  return weather->activeWeather();
}

bool WorldServer::isUnderground(Vec2F const& pos) const {
  return m_worldTemplate->undergroundLevel() >= pos[1];
}

bool WorldServer::disableDeathDrops() const {
  if (m_worldTemplate->worldParameters())
    return m_worldTemplate->worldParameters()->disableDeathDrops;
  return false;
}

List<PhysicsForceRegion> WorldServer::forceRegions() const {
  return m_forceRegions;
}

Json WorldServer::getProperty(String const& propertyName, Json const& def) const {
  return m_worldProperties.value(propertyName, def);
}

void WorldServer::setProperty(String const& propertyName, Json const& property) {
  // Kae: Properties set to null (nil from Lua) should be erased instead of lingering around
  auto entry = m_worldProperties.find(propertyName);
  bool missing = entry == m_worldProperties.end();
  if (missing ? !property.isNull() : property != entry->second) {
    if (missing) // property can't be null if we're doing this when missing is true
      m_worldProperties.emplace(propertyName, property);
    else if (property.isNull())
      m_worldProperties.erase(entry);
    else
      entry->second = property;
    for (auto const& pair : m_clientInfo)
      pair.second->outgoingPackets.append(make_shared<UpdateWorldPropertiesPacket>(JsonObject{ {propertyName, property} }));
  }
  auto listener = m_worldPropertyListeners.find(propertyName);
  if (listener != m_worldPropertyListeners.end())
    listener->second(property);
}

void WorldServer::timer(float delay, WorldAction worldAction) {
  m_timers.append({delay, worldAction});
}

void WorldServer::startFlyingSky(bool enterHyperspace, bool startInWarp, Json settings) {
  m_sky->startFlying(enterHyperspace, startInWarp, settings);
}

void WorldServer::stopFlyingSkyAt(SkyParameters const& destination) {
  m_sky->stopFlyingAt(destination);
  m_sky->setType(SkyType::Orbital);
}

void WorldServer::setOrbitalSky(SkyParameters const& destination) {
  m_sky->jumpTo(destination);
  m_sky->setType(SkyType::Orbital);
}

double WorldServer::epochTime() const {
  return m_sky->epochTime();
}

uint32_t WorldServer::day() const {
  return m_sky->day();
}

float WorldServer::dayLength() const {
  return m_sky->dayLength();
}

float WorldServer::timeOfDay() const {
  return m_sky->timeOfDay();
}

LuaRootPtr WorldServer::luaRoot() {
  return m_luaRoot;
}

void WorldServer::noteLateOutputChange(EntityId entityId) {
  m_lateOutputMarking.note(entityId);
}

void WorldServer::lockLogicalWindowLive() {
  if (m_worldStorage)
    m_worldStorage->lockLogicalWindowLive();
}

void WorldServer::unlockLogicalWindowLive() {
  if (m_worldStorage)
    m_worldStorage->unlockLogicalWindowLive();
}

bool WorldServer::logicalWindowPreviewEnabled() const {
  return m_worldStorage && m_worldStorage->logicalWindowPreviewEnabled();
}

unsigned WorldServer::lastLogicalRegionPassDeadlineMilliseconds() const {
  if (!m_worldStorage)
    return 0;
  return m_worldStorage->lastLogicalRegionPassDeadlineMilliseconds();
}

size_t WorldServer::logicalComputeLeaseLimit() const {
  if (!m_worldStorage)
    return 0;
  return m_worldStorage->logicalComputeLeaseLimit();
}

uint64_t WorldServer::ownerStagesComputedOnWorkers() const {
  if (!m_worldStorage)
    return 0;
  return m_worldStorage->ownerStagesComputedOnWorkers();
}

uint64_t WorldServer::baseTilesComputedOnWorkers() const {
  if (!m_worldStorage)
    return 0;
  return m_worldStorage->baseTilesComputedOnWorkers();
}

uint64_t WorldServer::microDungeonFactoriesComputedOnWorkers() const {
  if (!m_worldStorage)
    return 0;
  return m_worldStorage->microDungeonFactoriesComputedOnWorkers();
}

StringMap<LuaCallbacks> WorldServer::luaThreadCallbacks() const {
  return m_luaThreadCallbacks;
}

bool WorldServer::connectionHasPermission(ConnectionId connection, WorldPermissionType permission) const {
  if (connection == ServerConnectionId)
    return true;
  if (m_clientInfo.contains(connection)) {
    auto client = m_clientInfo.get(connection);
    if (client->info->admin)
      return true;
    if (client->info->permissions.build)
      return true;
    if (!client->info->permissions.interact)
      return false;
    if (permission == WorldPermissionType::Containers) {
      return client->info->permissions.containers;
    } else {
      return permission == WorldPermissionType::Interact;
    }
  }
  return true;
}

void WorldServer::setConnectionHasPermission(ConnectionId const& connectionId, WorldPermissionType const& permission, bool const& hasPermission) {
  // can either provide main connection id or subworld connection id
  shared_ptr<ClientInfo> info;
  auto otherConnId = invertMainSubWorldConnectionId(connectionId);
  auto main = m_clientInfo.maybe(connectionId);
  auto other = m_clientInfo.maybe(otherConnId);
  unsigned version;
  if (main) {
    info = (*main)->info;
    version = (*main)->clientState.netCompatibilityRules().version();
  } else if (other) {
    info = (*other)->info;
    version = (*other)->clientState.netCompatibilityRules().version();
  } else {
    // connection doesn't exist
    return;
  }
  switch (permission) {
    case WorldPermissionType::Build:
      info->permissions.build = hasPermission;
      break;
    case WorldPermissionType::Containers:
      info->permissions.containers = hasPermission;
      break;
    case WorldPermissionType::Interact:
      info->permissions.interact = hasPermission;
      break;
    default:
      return;
      break;
  }
  if (version >= 20) {
    if (main && (*main)->startSent) {
      (*main)->outgoingPackets.append(make_shared<WorldPermissionsUpdate>(permission, hasPermission));
    }
    if (other && (*other)->startSent) {
      (*other)->outgoingPackets.append(make_shared<WorldPermissionsUpdate>(permission, hasPermission));
    }
  }
}

RpcPromise<Vec2F> WorldServer::findUniqueEntity(String const& uniqueId) {
  Maybe<Vec2F> pos;
  if (!m_worldStorage->tryFindUniqueEntity(uniqueId, pos)) {
    auto pair = RpcPromise<Vec2F>::createPair();
    m_pendingUniqueFindPromises.append({uniqueId, pair.second});
    return pair.first;
  }
  if (pos)
    return RpcPromise<Vec2F>::createFulfilled(*pos);
  return RpcPromise<Vec2F>::createFailed("Unknown entity");
}

RpcPromise<Json> WorldServer::sendEntityMessage(Variant<EntityId, String> const& entityId, String const& message, JsonArray const& args) {
  if (m_explorationProfile && StoryTrace::current())
    m_explorationProfile->recordStoryHop(StoryTrace::current(), "world.entityMessage", 0);
  EntityPtr entity;
  if (entityId.is<EntityId>())
    entity = m_entityMap->entity(entityId.get<EntityId>());
  else if (m_worldStorage->uniqueEntityLoadPending(entityId.get<String>())) {
    auto pair = RpcPromise<Json>::createPair();
    m_pendingUniqueServerMessages.append({entityId.get<String>(), message, args, pair.second});
    return pair.first;
  } else
    entity = m_entityMap->entity(loadUniqueEntity(entityId.get<String>()));

  if (!entity) {
    return RpcPromise<Json>::createFailed("Unknown entity");
  } else if (entity->isMaster()) {
    if (auto resp = entity->receiveMessage(ServerConnectionId, message, args)) {
      if (resp->is<Json>())
        return RpcPromise<Json>::createFulfilled(resp->get<Json>());
      else
        return resp->get<RpcPromise<Json>>();
    } else
      return RpcPromise<Json>::createFailed("Message not handled by entity");
  } else {
    auto pair = RpcPromise<Json>::createPair();
    auto clientInfo = m_clientInfo.get(connectionForEntity(entity->entityId()));
    Uuid uuid;
    m_entityMessageResponses[uuid] = {clientInfo->clientId, pair.second};
    clientInfo->outgoingPackets.append(make_shared<EntityMessagePacket>(entity->entityId(), message, args, uuid));
    return pair.first;
  }
}

void WorldServer::setPlayerStart(Vec2F const& startPosition, bool respawnInWorld) {
  m_playerStart = startPosition;
  m_respawnInWorld = respawnInWorld;
  m_adjustPlayerStart = false;
  for (auto pair : m_clientInfo)
    pair.second->outgoingPackets.append(make_shared<SetPlayerStartPacket>(m_playerStart, m_respawnInWorld));
}

Vec2F WorldServer::findPlayerStart(Maybe<Vec2F> firstTry) {
  Vec2F spawnRectSize = jsonToVec2F(m_serverConfig.get("playerStartRegionSize"));
  auto maximumVerticalSearch = m_serverConfig.getInt("playerStartRegionMaximumVerticalSearch");
  auto maximumTries = m_serverConfig.getInt("playerStartRegionMaximumTries");

  static const Set<DungeonId> allowedSpawnDungeonIds = {NoDungeonId, SpawnDungeonId, ConstructionDungeonId, DestroyedBlockDungeonId};

  // Sector threads change tiles and use the world template under the live lock.
  // Take it for each read, and leave it free while generateRegion waits.
  auto liveStorage = m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr;
  auto sensibleStart = [&] {
    LogicalWindowLiveGuard liveGuard(liveStorage);
    return Vec2F(m_worldTemplate->findSensiblePlayerStart().value(Vec2I(0, m_worldTemplate->surfaceLevel())));
  };

  Vec2F pos;
  if (firstTry)
    pos = *firstTry;
  else
    pos = sensibleStart();

  // With the preview off, activateSector returns before the tiles exist.
  // init and addClient must not wait for that search.
  if (!m_worldStorage->logicalWindowPreviewEnabled()) {
    generateRegion(RectI::integral(RectF(pos, pos)).padded(m_serverConfig.getInt("playerStartInitialGenRadius")));
    return pos;
  }

  CollisionSet collideWithAnything{CollisionKind::Null, CollisionKind::Block, CollisionKind::Dynamic, CollisionKind::Platform, CollisionKind::Slippery};
  for (int t = 0; t < maximumTries; ++t) {
    bool foundGround = false;
    // First go downward until we collide with terrain
    for (int i = 0; i < maximumVerticalSearch; ++i) {
      RectF spawnRect = RectF(pos[0] - spawnRectSize[0] / 2, pos[1], pos[0] + spawnRectSize[0] / 2, pos[1] + spawnRectSize[1]);
      generateRegion(RectI::integral(spawnRect));
      LogicalWindowLiveGuard liveGuard(liveStorage);
      if (rectTileCollision(RectI::integral(spawnRect), collideWithAnything)) {
        foundGround = true;
        break;
      }
      --pos[1];
    }

    if (foundGround) {
      // Then go up until our spawn region is no longer in the terrain, but bail
      // out and try again if we can't signal the region or we are stuck in a
      // dungeon.
      for (int i = 0; i < maximumVerticalSearch; ++i) {
        {
          LogicalWindowLiveGuard liveGuard(liveStorage);
          if (m_tileArray->tile(Vec2I::floor(pos)).liquid.liquid != EmptyLiquidId)
            break;
        }

        RectF spawnRect = RectF(pos[0] - spawnRectSize[0] / 2, pos[1], pos[0] + spawnRectSize[0] / 2, pos[1] + spawnRectSize[1]);

        generateRegion(RectI::integral(spawnRect));

        LogicalWindowLiveGuard liveGuard(liveStorage);
        auto tileDungeonId = getServerTile(Vec2I::floor(pos)).dungeonId;

        if (!allowedSpawnDungeonIds.contains(tileDungeonId))
          break;

        if (!rectTileCollision(RectI::integral(spawnRect), collideWithAnything) && spawnRect.yMax() < m_geometry.height())
          return pos;

        ++pos[1];
      }
    }

    pos = sensibleStart();
  }

  return pos;
}

Vec2F WorldServer::findPlayerSpaceStart(float targetX) {
  Vec2F testRectSize = jsonToVec2F(m_serverConfig.get("playerSpaceStartRegionSize"));
  auto distanceIncrement = m_serverConfig.getFloat("playerSpaceStartDistanceIncrement");
  auto maximumTries = m_serverConfig.getInt("playerSpaceStartMaximumTries");

  Vec2F basePos = Vec2F(targetX, m_geometry.height() * 0.5);

  if (!m_worldStorage->logicalWindowPreviewEnabled()) {
    generateRegion(RectI::integral(RectF::withCenter(basePos, testRectSize)));
    return basePos;
  }

  CollisionSet collideWithAnything{CollisionKind::Null, CollisionKind::Block, CollisionKind::Dynamic, CollisionKind::Platform, CollisionKind::Slippery};
  auto liveStorage = m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr;
  for (int t = 0; t < maximumTries; ++t) {
    Vec2F testPos = m_geometry.limit(basePos + Vec2F::withAngle(Random::randf() * 2 * Constants::pi, t * distanceIncrement));
    RectF testRect = RectF::withCenter(testPos, testRectSize);
    generateRegion(RectI::integral(testRect));
    LogicalWindowLiveGuard liveGuard(liveStorage);
    if (!rectTileCollision(RectI::integral(testRect), collideWithAnything))
      return testPos;
  }

  return basePos;
}

void WorldServer::readMetadata() {
  auto dungeonDefinitions = Root::singleton().dungeonDefinitions();
  auto versioningDatabase = Root::singleton().versioningDatabase();

  auto metadata = versioningDatabase->loadVersionedJson(m_worldStorage->worldMetadata(), "WorldMetadata");

  m_playerStart = jsonToVec2F(metadata.get("playerStart"));
  // Null-safe defaults: explicit null must not throw Improper conversion to bool.
  m_respawnInWorld = metadata.getBool("respawnInWorld", false);
  m_adjustPlayerStart = metadata.getBool("adjustPlayerStart", true);
  m_worldTemplate = make_shared<WorldTemplate>(metadata.get("worldTemplate"));
  m_centralStructure = WorldStructure(metadata.get("centralStructure"));
  m_protectedDungeonIds = jsonToSet<StableHashSet<DungeonId>>(metadata.get("protectedDungeonIds"), mem_fn(&Json::toUInt));
  m_worldProperties = metadata.getObject("worldProperties");
  m_spawner.setActive(metadata.getBool("spawningEnabled", true));

  m_dungeonIdGravity = transform<HashMap<DungeonId, float>>(metadata.getArray("dungeonIdGravity"), [](Json const& p) {
      return make_pair(p.getInt(0), p.getFloat(1));
    });

  m_dungeonIdBreathable = transform<HashMap<DungeonId, bool>>(metadata.getArray("dungeonIdBreathable"), [](Json const& p) {
      return make_pair(p.getInt(0), p.getBool(1, false));
    });
  
  m_scriptStorage = metadata.getObject("scriptStorage",{});
}

void WorldServer::writeMetadata() {
  auto versioningDatabase = Root::singleton().versioningDatabase();

  JsonObject worldScriptStorage;
  for (auto& p : m_scriptContexts) {
    auto scriptStorage = p.second->getScriptStorage();
    if (!scriptStorage.empty())
      worldScriptStorage[p.first] = std::move(scriptStorage);
  }
  
  Json metadata = JsonObject{
    {"playerStart", jsonFromVec2F(m_playerStart)},
    {"respawnInWorld", m_respawnInWorld},
    {"adjustPlayerStart", m_adjustPlayerStart},
    {"worldTemplate", m_worldTemplate->store()},
    {"centralStructure", m_centralStructure.store()},
    {"protectedDungeonIds", jsonFromSet(m_protectedDungeonIds)},
    {"worldProperties", m_worldProperties},
    {"scriptStorage",worldScriptStorage},
    {"spawningEnabled", m_spawner.active()},
    {"dungeonIdGravity", m_dungeonIdGravity.pairs().transformed([](auto const& p) -> Json {
        return JsonArray{p.first, p.second};
      })},
    {"dungeonIdBreathable", m_dungeonIdBreathable.pairs().transformed([](auto const& p) -> Json {
        return JsonArray{p.first, p.second};
      })}
  };

  m_worldStorage->setWorldMetadata(versioningDatabase->makeCurrentVersionedJson("WorldMetadata", metadata));
}

bool WorldServer::isVisibleToPlayer(RectF const& region) const {
  for (auto const& p : m_clientInfo) {
    for (auto playerRegion : p.second->monitoringRegions(m_entityMap)) {
      if (m_geometry.rectIntersectsRect(RectF(playerRegion), region))
        return true;
    }
  }
  return false;
}

WorldServer::ClientWorldInfo::ClientWorldInfo(ConnectionId clientId, InterpolationTracker const trackerInit)
  : clientId(clientId), subWorldId(MainClientWorldId), skyNetVersion(0), weatherNetVersion(0), pendingForward(false), started(false), info(nullptr), interpolationTracker(trackerInit) {}

List<RectI> WorldServer::ClientWorldInfo::monitoringRegions(EntityMapPtr const& entityMap) const {
  return clientState.monitoringRegions([entityMap](EntityId entityId) -> Maybe<RectI> {
    if (auto entity = entityMap->entity(entityId))
      return RectI::integral(entity->metaBoundBox().translated(entity->position()));
    return {};
  });
}

bool WorldServer::ClientWorldInfo::needsDamageNotification(RemoteDamageNotification const& rdn) const {
  if (clientId == connectionForEntity(rdn.sourceEntityId) || clientId == connectionForEntity(rdn.damageNotification.targetEntityId))
    return true;

  if (clientSlavesNetVersion.contains(rdn.damageNotification.targetEntityId))
    return true;

  if (clientState.window().contains(Vec2I::floor(rdn.damageNotification.position)))
    return true;

  return false;
}

InteractiveEntityPtr WorldServer::getInteractiveInRange(Vec2F const& targetPosition, Vec2F const& sourcePosition, float maxRange) const {
  return WorldImpl::getInteractiveInRange(m_geometry, m_entityMap, targetPosition, sourcePosition, maxRange);
}

bool WorldServer::canReachEntity(Vec2F const& position, float radius, EntityId targetEntity, bool preferInteractive) const {
  return WorldImpl::canReachEntity(m_geometry, m_tileArray, m_entityMap, position, radius, targetEntity, preferInteractive);
}

RpcPromise<InteractAction> WorldServer::interact(InteractRequest const& request) {
  ExplorationProfile::NpcScope profile(ExplorationProfile::NpcStage::WorldInteract);
  if (auto entity = as<InteractiveEntity>(m_entityMap->entity(request.targetId)))
    return RpcPromise<InteractAction>::createFulfilled(entity->interact(request));
  else
    return RpcPromise<InteractAction>::createFulfilled(InteractAction());
}

void WorldServer::setupForceRegions() {
  m_forceRegions.clear();

  if (!worldTemplate() || !worldTemplate()->worldParameters())
    return;

  auto forceRegionType = worldTemplate()->worldParameters()->worldEdgeForceRegions;

  if (forceRegionType == WorldEdgeForceRegionType::None)
    return;

  bool addTopRegion = forceRegionType == WorldEdgeForceRegionType::Top || forceRegionType == WorldEdgeForceRegionType::TopAndBottom;
  bool addBottomRegion = forceRegionType == WorldEdgeForceRegionType::Bottom || forceRegionType == WorldEdgeForceRegionType::TopAndBottom;

  auto regionHeight = m_serverConfig.getFloat("worldEdgeForceRegionHeight");
  auto regionForce = m_serverConfig.getFloat("worldEdgeForceRegionForce");
  auto regionVelocity = m_serverConfig.getFloat("worldEdgeForceRegionVelocity");
  auto regionCategoryFilter = PhysicsCategoryFilter::whitelist({"player", "monster", "npc", "vehicle", "itemdrop"});
  auto worldSize = Vec2F(worldTemplate()->size());

  if (addTopRegion) {
    auto topForceRegion = GradientForceRegion();
    topForceRegion.region = PolyF({
        {0, worldSize[1] - regionHeight},
        {worldSize[0], worldSize[1] - regionHeight},
        (worldSize),
        {0, worldSize[1]}});
    topForceRegion.gradient = Line2F({0, worldSize[1]}, {0, worldSize[1] - regionHeight});
    topForceRegion.baseTargetVelocity = regionVelocity;
    topForceRegion.baseControlForce = regionForce;
    topForceRegion.categoryFilter = regionCategoryFilter;
    m_forceRegions.append(topForceRegion);
  }

  if (addBottomRegion) {
    auto bottomForceRegion = GradientForceRegion();
    bottomForceRegion.region = PolyF({
        {0, 0},
        {worldSize[0], 0},
        {worldSize[0], regionHeight},
        {0, regionHeight}});
    bottomForceRegion.gradient = Line2F({0, 0}, {0, regionHeight});
    bottomForceRegion.baseTargetVelocity = regionVelocity;
    bottomForceRegion.baseControlForce = regionForce;
    bottomForceRegion.categoryFilter = regionCategoryFilter;
    m_forceRegions.append(bottomForceRegion);
  }
}

void WorldServer::setTemplate(WorldTemplatePtr newTemplate) {
  bool preview = m_worldStorage->logicalWindowPreviewEnabled();
  {
    LogicalWindowLiveGuard logicalWindowLiveGuard(preview ? m_worldStorage.get() : nullptr);
    m_worldTemplate = std::move(newTemplate);
    // Preview on: a Lua callback still owns the shared lua_State, and a region
    // thread must not wait for the sector it is committing. Swap the template
    // under the live lock and re-add clients after that callback returns.
    // Preview off keeps the original immediate rebind.
    if (preview && (m_templateChangeFromLua || LogicalSectorRuntime::currentThreadIsRegionThread())) {
      m_pendingTemplateRebind = true;
      return;
    }
  }
  rebindClientsAfterTemplateChange();
}

void WorldServer::setTemplateFromLua(WorldTemplatePtr newTemplate) {
  m_templateChangeFromLua = true;
  try {
    setTemplate(std::move(newTemplate));
  } catch (...) {
    m_templateChangeFromLua = false;
    throw;
  }
  m_templateChangeFromLua = false;
}

void WorldServer::rebindClientsAfterTemplateChange() {
  for (auto& client : clientIds()) {
    if (!m_clientInfo.contains(client))
      continue;
    auto& info = m_clientInfo.get(client);
    bool local = info->info->local;
    bool isAdmin = info->info->admin;
    auto netRules = info->clientState.netCompatibilityRules();
    auto subWorldId = info->subWorldId;
    SpawnTarget spawnTarget;
    if (auto player = clientPlayer(client))
      spawnTarget = SpawnTargetPosition(player->position() + player->feetOffset());
    removeClient(client);
    addClient(client, spawnTarget, local, isAdmin, netRules, subWorldId);
  }
}

void WorldServer::flushPendingTemplateRebind() {
  if (LogicalSectorRuntime::currentThreadIsRegionThread())
    return;
  // The pending flag is written under the live lock, so this read sees a
  // region thread that swapped the template while this thread was waiting.
  while (true) {
    bool pending = false;
    {
      LogicalWindowLiveGuard logicalWindowLiveGuard(
          m_worldStorage->logicalWindowPreviewEnabled() ? m_worldStorage.get() : nullptr);
      pending = m_pendingTemplateRebind;
      m_pendingTemplateRebind = false;
    }
    if (!pending)
      return;
    rebindClientsAfterTemplateChange();
  }
}

void WorldServer::wire(Vec2I const& outputPosition, size_t outputIndex, Vec2I const& inputPosition, size_t inputIndex) {
  WireConnection output = {outputPosition, outputIndex};
  WireConnection input = {inputPosition, inputIndex};
  for (auto source : atTile<WireEntity>(input.entityLocation)) {
    for (auto target : atTile<WireEntity>(output.entityLocation)) {
      source->addNodeConnection(WireNode{WireDirection::Input, input.nodeIndex}, output);
      target->addNodeConnection(WireNode{WireDirection::Output, output.nodeIndex}, input);
    }
  }
}

}
