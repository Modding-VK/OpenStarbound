#include "StarMicroDungeonSnapshot.hpp"
#include "StarWorldStorage.hpp"

#include "StarBiome.hpp"
#include "StarContainerObject.hpp"
#include "StarItemDrop.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarMaterialTypes.hpp"
#include "StarMicroDungeon.hpp"
#include "StarMonster.hpp"
#include "StarMonsterDatabase.hpp"
#include "StarNpc.hpp"
#include "StarNpcDatabase.hpp"
#include "StarObject.hpp"
#include "StarObjectDatabase.hpp"
#include "StarPlant.hpp"
#include "StarPlantDatabase.hpp"
#include "StarRoot.hpp"
#include "StarStagehand.hpp"
#include "StarStagehandDatabase.hpp"
#include "StarTreasure.hpp"
#include "StarVehicle.hpp"
#include "StarVehicleDatabase.hpp"
#include "StarWireEntity.hpp"
#include "StarWorldTemplate.hpp"

namespace Star {

namespace {

int const PlantAdjustmentLimit = 2;

class SnapshotWorld;

struct SnapshotEntity {
  EntityPtr entity;
  Vec2I tilePosition;
  List<Vec2I> spaces;
  List<Vec2I> roots;
  List<Vec2I> anchors;
  bool object = false;
  bool plant = false;
  bool alive = true;
};

class SnapshotWorld : public World {
public:
  SnapshotWorld(MicroDungeonFactoryCapture const& capture)
    : m_geometry(capture.geometry),
      m_defaultTile(capture.defaultTile),
      m_threatLevel(capture.threatLevel),
      m_tileProtectionEnabled(capture.tileProtectionEnabled),
      m_protectedDungeonIds(capture.protectedDungeonIds),
      m_sectors(capture.sectors),
      m_entityOccupied(capture.entityOccupied) {
    for (auto const& captured : capture.tileEntities) {
      SnapshotEntity entity;
      entity.tilePosition = captured.tilePosition;
      entity.spaces = captured.spaces;
      entity.roots = captured.roots;
      entity.anchors = captured.anchors;
      entity.object = captured.object;
      entity.plant = captured.plant;
      m_entities.append(std::move(entity));
    }
  }

  ServerTile tileAt(Vec2I position) const {
    position = m_geometry.xwrap(position);
    if (position[1] < 0 || (unsigned)position[1] >= m_geometry.height())
      return m_defaultTile;
    ServerTileSectorArray::Sector sector(
        (unsigned)position[0] / WorldSectorSize, (unsigned)position[1] / WorldSectorSize);
    auto tiles = m_sectors.ptr(sector);
    if (!tiles || !*tiles)
      return m_defaultTile;
    RectI region = RectI::withSize(Vec2I(sector[0] * WorldSectorSize, sector[1] * WorldSectorSize),
        Vec2I(WorldSectorSize, WorldSectorSize));
    return (**tiles)((size_t)(position[0] - region.xMin()), (size_t)(position[1] - region.yMin()));
  }

  ServerTile* modifyTile(Vec2I position) {
    position = m_geometry.xwrap(position);
    if (position[1] < 0 || (unsigned)position[1] >= m_geometry.height())
      return nullptr;
    ServerTileSectorArray::Sector sector(
        (unsigned)position[0] / WorldSectorSize, (unsigned)position[1] / WorldSectorSize);
    auto tiles = m_sectors.ptr(sector);
    if (!tiles || !*tiles)
      return nullptr;
    RectI region = RectI::withSize(Vec2I(sector[0] * WorldSectorSize, sector[1] * WorldSectorSize),
        Vec2I(WorldSectorSize, WorldSectorSize));
    return &(**tiles)((size_t)(position[0] - region.xMin()), (size_t)(position[1] - region.yMin()));
  }

  void occupy(SnapshotEntity const& entity) {
    for (auto space : entity.spaces)
      m_entityOccupied.add(m_geometry.xwrap(space + entity.tilePosition));
  }

  void release(SnapshotEntity const& entity) {
    for (auto space : entity.spaces)
      m_entityOccupied.remove(m_geometry.xwrap(space + entity.tilePosition));
  }

  HashMap<ServerTileSectorArray::Sector, shared_ptr<ServerTileSectorArray::Array>> const& sectors() const {
    return m_sectors;
  }

  void addLocal(EntityPtr entity, Vec2I tilePosition, bool object, bool plant) {
    SnapshotEntity record;
    record.entity = std::move(entity);
    record.tilePosition = tilePosition;
    if (auto tileEntity = as<TileEntity>(record.entity)) {
      record.spaces = tileEntity->spaces();
      record.roots = tileEntity->roots();
      if (auto placed = as<Object>(record.entity))
        record.anchors = placed->anchorPositions();
    } else {
      record.spaces = {Vec2I(0, 0)};
    }
    record.object = object;
    record.plant = plant;
    occupy(record);
    if (plant) {
      for (auto root : record.roots) {
        if (auto tile = modifyTile(root + tilePosition))
          tile->rootSource = tilePosition;
      }
    }
    m_entities.append(std::move(record));
  }

  bool plantAt(Vec2I position) const {
    position = m_geometry.xwrap(position);
    for (auto const& entity : m_entities) {
      if (!entity.alive || !entity.plant)
        continue;
      for (auto space : entity.spaces) {
        if (m_geometry.xwrap(space + entity.tilePosition) == position)
          return true;
      }
    }
    return false;
  }

  void clearEntities(RectI const& bounds, Set<Vec2I> const& positions, bool clearAnchoredObjects) {
    auto geometry = m_geometry;
    for (auto& entity : m_entities) {
      if (!entity.alive)
        continue;
      bool hit = false;
      for (auto space : entity.spaces) {
        if (positions.contains(geometry.xwrap(space + entity.tilePosition)))
          hit = true;
      }
      if (!hit && clearAnchoredObjects) {
        for (auto root : entity.roots) {
          if (positions.contains(geometry.xwrap(root + entity.tilePosition)))
            hit = true;
        }
        if (entity.object) {
          for (auto anchor : entity.anchors) {
            if (positions.contains(geometry.xwrap(anchor)))
              hit = true;
          }
        }
      }
      if (!hit)
        continue;
      if (!RectI::withSize(entity.tilePosition, {1, 1}).intersects(bounds.padded(1))
          && !bounds.padded(1).contains(entity.tilePosition)) {
        // The live query is limited to the bounds. Keep an entity whose tile
        // is outside that padded box.
        bool near = false;
        for (auto space : entity.spaces) {
          if (bounds.padded(1).contains(geometry.xwrap(space + entity.tilePosition)))
            near = true;
        }
        if (!near)
          continue;
      }
      entity.alive = false;
      release(entity);
    }
  }

  HashSet<DungeonId>& protectedIds() { return m_protectedDungeonIds; }

  ConnectionId connection() const override { return ServerConnectionId; }
  WorldGeometry geometry() const override { return m_geometry; }
  uint64_t currentStep() const override { return 0; }

  MaterialId material(Vec2I const& position, TileLayer layer) const override {
    return tileAt(position).material(layer);
  }
  MaterialHue materialHueShift(Vec2I const& position, TileLayer layer) const override {
    auto tile = tileAt(position);
    return layer == TileLayer::Foreground ? tile.foregroundHueShift : tile.backgroundHueShift;
  }
  ModId mod(Vec2I const& position, TileLayer layer) const override {
    return tileAt(position).mod(layer);
  }
  MaterialHue modHueShift(Vec2I const& position, TileLayer layer) const override {
    auto tile = tileAt(position);
    return layer == TileLayer::Foreground ? tile.foregroundModHueShift : tile.backgroundModHueShift;
  }
  MaterialColorVariant colorVariant(Vec2I const& position, TileLayer layer) const override {
    return tileAt(position).materialColor(layer);
  }
  LiquidLevel liquidLevel(Vec2I const& pos) const override {
    auto liquid = tileAt(pos).liquid;
    return LiquidLevel(liquid.liquid, liquid.level);
  }
  LiquidLevel liquidLevel(RectF const&) const override { return {}; }

  TileModificationList validTileModifications(TileModificationList const&, bool) const override { return {}; }
  TileModificationList applyTileModifications(TileModificationList const&, bool) override { return {}; }
  TileModificationList replaceTiles(TileModificationList const&, TileDamage const&, bool) override { return {}; }
  bool damageWouldDestroy(Vec2I const&, TileLayer, TileDamage const&) const override { return false; }

  bool isTileProtected(Vec2I const& pos) const override {
    if (!m_tileProtectionEnabled)
      return false;
    return m_protectedDungeonIds.contains(tileAt(pos).dungeonId);
  }

  EntityPtr entity(EntityId) const override { return {}; }
  void addEntity(EntityPtr const&, EntityId) override {}
  void addEntity(EntityPtr const&, ConnectionId, EntityId) override {}
  EntityPtr closestEntity(Vec2F const&, float, EntityFilter) const override { return {}; }
  void forAllEntities(EntityCallback entityCallback) const override {
    for (auto const& record : m_entities) {
      if (record.alive && record.entity)
        entityCallback(record.entity);
    }
  }
  void forEachEntity(RectF const& boundBox, EntityCallback entityCallback) const override {
    for (auto const& record : m_entities) {
      if (!record.alive || !record.entity)
        continue;
      if (record.entity->metaBoundBox().intersects(boundBox))
        entityCallback(record.entity);
    }
  }
  void forEachEntityLine(Vec2F const&, Vec2F const&, EntityCallback) const override {}
  void forEachEntityAtTile(Vec2I const& pos, EntityCallbackOf<TileEntity> entityCallback) const override {
    auto wrapped = m_geometry.xwrap(pos);
    for (auto const& record : m_entities) {
      if (!record.alive || !record.entity)
        continue;
      auto tileEntity = as<TileEntity>(record.entity);
      if (!tileEntity)
        continue;
      for (auto space : record.spaces) {
        if (m_geometry.xwrap(space + record.tilePosition) == wrapped) {
          entityCallback(tileEntity);
          break;
        }
      }
    }
  }
  EntityPtr findEntity(RectF const&, EntityFilter) const override { return {}; }
  EntityPtr findEntityLine(Vec2F const&, Vec2F const&, EntityFilter) const override { return {}; }
  EntityPtr findEntityAtTile(Vec2I const&, EntityFilterOf<TileEntity>) const override { return {}; }

  bool tileIsOccupied(Vec2I const& pos, TileLayer, bool, bool checkCollision) const override {
    auto tile = tileAt(pos);
    bool blocked = checkCollision ? tile.getCollision() >= CollisionKind::Dynamic
                                  : tile.foreground != EmptyMaterialId;
    return blocked || m_entityOccupied.contains(m_geometry.xwrap(pos));
  }
  CollisionKind tileCollisionKind(Vec2I const& pos) const override { return tileAt(pos).getCollision(); }
  void forEachCollisionBlock(RectI const&, function<void(CollisionBlock const&)> const&) const override {}
  bool isTileConnectable(Vec2I const& pos, TileLayer layer, bool tilesOnly) const override {
    return tileAt(pos).isConnectable(layer, tilesOnly);
  }
  bool pointTileCollision(Vec2F const&, CollisionSet const&) const override { return false; }
  bool lineTileCollision(Vec2F const&, Vec2F const&, CollisionSet const&) const override { return false; }
  Maybe<pair<Vec2F, Vec2I>> lineTileCollisionPoint(Vec2F const&, Vec2F const&, CollisionSet const&) const override {
    return {};
  }
  List<Vec2I> collidingTilesAlongLine(Vec2F const&, Vec2F const&, CollisionSet const&, int, bool) const override {
    return {};
  }
  bool rectTileCollision(RectI const&, CollisionSet const&) const override { return false; }
  TileDamageResult damageTiles(List<Vec2I> const&, TileLayer, Vec2F const&, TileDamage const&, Maybe<EntityId>) override {
    return TileDamageResult::None;
  }
  InteractiveEntityPtr getInteractiveInRange(Vec2F const&, Vec2F const&, float) const override { return {}; }
  bool canReachEntity(Vec2F const&, float, EntityId, bool) const override { return false; }
  RpcPromise<InteractAction> interact(InteractRequest const&) override {
    return RpcPromise<InteractAction>::createFailed("snapshot");
  }
  float gravity(Vec2F const&) const override { return 0; }
  float windLevel(Vec2F const&) const override { return 0; }
  float lightLevel(Vec2F const&) const override { return 0; }
  bool breathable(Vec2F const&) const override { return true; }
  float threatLevel() const override { return m_threatLevel; }
  StringList environmentStatusEffects(Vec2F const&) const override { return {}; }
  StringList weatherStatusEffects(Vec2F const&) const override { return {}; }
  bool exposedToWeather(Vec2F const&) const override { return false; }
  Maybe<String> activeWeather(Vec2F const&) const override { return {}; }
  bool isUnderground(Vec2F const&) const override { return false; }
  bool disableDeathDrops() const override { return true; }
  List<PhysicsForceRegion> forceRegions() const override { return {}; }
  Json getProperty(String const&, Json const& def) const override { return def; }
  void setProperty(String const&, Json const&) override {}
  void timer(float, WorldAction) override {}
  double epochTime() const override { return 0; }
  uint32_t day() const override { return 0; }
  float dayLength() const override { return 1; }
  float timeOfDay() const override { return 0; }
  LuaRootPtr luaRoot() override { return {}; }
  StringMap<LuaCallbacks> luaThreadCallbacks() const override { return {}; }
  bool connectionHasPermission(ConnectionId, WorldPermissionType) const override { return false; }
  RpcPromise<Vec2F> findUniqueEntity(String const&) override {
    return RpcPromise<Vec2F>::createFailed("snapshot");
  }
  RpcPromise<Json> sendEntityMessage(Variant<EntityId, String> const&, String const&, JsonArray const&) override {
    return RpcPromise<Json>::createFailed("snapshot");
  }

private:
  WorldGeometry m_geometry;
  ServerTile m_defaultTile;
  float m_threatLevel;
  bool m_tileProtectionEnabled;
  HashSet<DungeonId> m_protectedDungeonIds;
  HashMap<ServerTileSectorArray::Sector, shared_ptr<ServerTileSectorArray::Array>> m_sectors;
  HashSet<Vec2I> m_entityOccupied;
  List<SnapshotEntity> m_entities;
};

class SnapshotDungeonWorld : public DungeonGeneratorWorldFacade {
public:
  SnapshotDungeonWorld(shared_ptr<SnapshotWorld> world, WorldTemplatePtr samplingTemplate)
    : m_world(std::move(world)), m_samplingTemplate(std::move(samplingTemplate)) {}

  List<MicroDungeonJournalEntry> takeJournal() { return std::move(m_journal); }

  void markRegion(RectI const& region) override {
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::MarkRegion;
    entry.region = region;
    m_journal.append(std::move(entry));
  }
  void markTerrain(PolyF const& region) override {
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::MarkTerrain;
    entry.poly = region;
    m_journal.append(std::move(entry));
  }
  void markSpace(PolyF const& region) override {
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::MarkSpace;
    entry.poly = region;
    m_journal.append(std::move(entry));
  }

  void setForegroundMaterial(Vec2I const& position, MaterialId material, MaterialHue hueshift,
      MaterialColorVariant colorVariant) override {
    if (auto tile = m_world->modifyTile(position)) {
      tile->liquid = LiquidStore();
      tile->foreground = material;
      tile->foregroundHueShift = hueshift;
      tile->foregroundColorVariant = colorVariant;
      tile->foregroundMod = NoModId;
      tile->foregroundModHueShift = MaterialHue();
      tile->collision = Root::singleton().materialDatabase()->materialCollisionKind(tile->foreground);
      tile->collisionCacheDirty = true;
    }
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::ForegroundMaterial;
    entry.position = position;
    entry.material = material;
    entry.hue = hueshift;
    entry.colorVariant = colorVariant;
    m_journal.append(std::move(entry));
  }

  void setBackgroundMaterial(Vec2I const& position, MaterialId material, MaterialHue hueshift,
      MaterialColorVariant colorVariant) override {
    if (auto tile = m_world->modifyTile(position)) {
      tile->liquid = LiquidStore();
      tile->background = material;
      tile->backgroundHueShift = hueshift;
      tile->backgroundColorVariant = colorVariant;
      tile->backgroundMod = NoModId;
      tile->backgroundModHueShift = MaterialHue();
    }
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::BackgroundMaterial;
    entry.position = position;
    entry.material = material;
    entry.hue = hueshift;
    entry.colorVariant = colorVariant;
    m_journal.append(std::move(entry));
  }

  void setForegroundMod(Vec2I const& position, ModId mod, MaterialHue hueshift) override {
    if (auto tile = m_world->modifyTile(position)) {
      tile->foregroundMod = mod;
      tile->foregroundModHueShift = hueshift;
    }
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::ForegroundMod;
    entry.position = position;
    entry.mod = mod;
    entry.hue = hueshift;
    m_journal.append(std::move(entry));
  }

  void setBackgroundMod(Vec2I const& position, ModId mod, MaterialHue hueshift) override {
    if (auto tile = m_world->modifyTile(position)) {
      tile->backgroundMod = mod;
      tile->backgroundModHueShift = hueshift;
    }
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::BackgroundMod;
    entry.position = position;
    entry.mod = mod;
    entry.hue = hueshift;
    m_journal.append(std::move(entry));
  }

  void placeObject(Vec2I const& pos, String const& objectName, Direction direction, Json const& parameters) override {
    if (auto object = Root::singleton().objectDatabase()->createForPlacement(
            m_world.get(), objectName, pos, direction, parameters)) {
      m_world->addLocal(object, m_world->geometry().xwrap(pos), true, false);
      MicroDungeonJournalEntry entry;
      entry.kind = MicroDungeonJournalEntry::Kind::PlaceObject;
      entry.position = pos;
      entry.name = objectName;
      entry.direction = direction;
      entry.parameters = parameters;
      m_journal.append(std::move(entry));
    }
  }

  void placeVehicle(Vec2F const& pos, String const& vehicleName, Json const& parameters) override {
    auto vehicle = Root::singleton().vehicleDatabase()->create(
        vehicleName, parameters.opt().value(JsonObject{}).set("persistent", true));
    vehicle->setPosition(pos);
    m_world->addLocal(vehicle, Vec2I::floor(pos), false, false);
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::PlaceVehicle;
    entry.positionF = pos;
    entry.name = vehicleName;
    entry.parameters = parameters;
    m_journal.append(std::move(entry));
  }

  void placeSurfaceBiomeItems(Vec2I const& pos) override {
    List<BiomeItemPlacement> surfaceItems = m_samplingTemplate->potentialBiomeItemsAt(pos[0], pos[1]).surfaceBiomeItems;
    placeBiomeItems(surfaceItems);
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::SurfaceBiomeItems;
    entry.position = pos;
    m_journal.append(std::move(entry));
  }

  void placeBiomeTree(Vec2I const& pos) override {
    if (auto biome = m_samplingTemplate->blockBiome(pos[0], pos[1])) {
      auto seed = m_samplingTemplate->seedFor(pos[0], pos[1]);
      if (auto treeVariant = biome->surfacePlaceables.firstTreeType())
        placePlant(Root::singleton().plantDatabase()->createPlant(*treeVariant, seed), pos);
    }
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::BiomeTree;
    entry.position = pos;
    m_journal.append(std::move(entry));
  }

  void addDrop(Vec2F const& position, ItemDescriptor const& item) override {
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::AddDrop;
    entry.positionF = position;
    entry.item = item;
    m_journal.append(std::move(entry));
  }

  void spawnNpc(Vec2F const& position, Json const& parameters) override {
    Json resolved = parameters;
    if (!parameters.contains("seed"))
      resolved = parameters.set("seed", Random::randu64());
    auto kind = resolved.getString("kind");
    if (kind.equals("npc", String::CaseInsensitive)) {
      uint64_t seed = resolved.getUInt("seed");
      String species = resolved.getString("species");
      String typeName = resolved.getString("typeName", "default");
      JsonObject uniqueParameters = resolved.getObject("parameters", {});
      if (!uniqueParameters.contains("persistent"))
        uniqueParameters["persistent"] = true;
      auto npc = Root::singleton().npcDatabase()->createNpc(
          Root::singleton().npcDatabase()->generateNpcVariant(species, typeName, m_world->threatLevel(), seed, uniqueParameters));
      npc->setPosition(position - npc->feetOffset());
      m_world->addLocal(npc, Vec2I::floor(npc->position()), false, false);
    } else if (kind.equals("monster", String::CaseInsensitive)) {
      uint64_t seed = resolved.getUInt("seed");
      String typeName = resolved.getString("typeName");
      JsonObject uniqueParameters = resolved.getObject("parameters", {});
      if (!uniqueParameters.contains("persistent"))
        uniqueParameters["persistent"] = true;
      auto monster = Root::singleton().monsterDatabase()->createMonster(
          Root::singleton().monsterDatabase()->monsterVariant(typeName, seed, uniqueParameters));
      monster->setPosition(position);
      m_world->addLocal(monster, Vec2I::floor(position), false, false);
    }
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::SpawnNpc;
    entry.positionF = position;
    entry.parameters = resolved;
    m_journal.append(std::move(entry));
  }

  void spawnStagehand(Vec2F const& position, Json const& definition) override {
    auto stagehand = Root::singleton().stagehandDatabase()->createStagehand(
        definition.getString("type"), definition.get("parameters", Json()));
    stagehand->setPosition(position);
    m_world->addLocal(stagehand, Vec2I::floor(position), false, false);
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::SpawnStagehand;
    entry.positionF = position;
    entry.parameters = definition;
    m_journal.append(std::move(entry));
  }

  void setLiquid(Vec2I const& pos, LiquidStore const& liquid) override {
    if (auto tile = m_world->modifyTile(pos))
      tile->liquid = liquid;
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::Liquid;
    entry.position = pos;
    entry.liquid = liquid;
    m_journal.append(std::move(entry));
  }

  void setPlayerStart(Vec2F const& startPosition) override {
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::PlayerStart;
    entry.positionF = startPosition;
    m_journal.append(std::move(entry));
  }

  void connectWireGroup(List<Vec2I> const& wireGroup) override {
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::WireGroup;
    entry.wireGroup = wireGroup;
    m_journal.append(std::move(entry));
  }

  void setTileProtection(DungeonId dungeonId, bool isProtected) override {
    if (isProtected)
      m_world->protectedIds().add(dungeonId);
    else
      m_world->protectedIds().remove(dungeonId);
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::TileProtection;
    entry.dungeonId = dungeonId;
    entry.flag = isProtected;
    m_journal.append(std::move(entry));
  }

  bool checkSolid(Vec2I const& position, TileLayer layer) override {
    auto tile = m_world->tileAt(position);
    return tile.material(layer) != EmptyMaterialId && tile.material(layer) != NullMaterialId;
  }
  bool checkOpen(Vec2I const& position, TileLayer layer) override {
    auto tile = m_world->tileAt(position);
    return tile.material(layer) == EmptyMaterialId || tile.material(layer) == NullMaterialId;
  }
  bool checkOceanLiquid(Vec2I const& position) override {
    auto block = m_samplingTemplate->blockInfo(position[0], position[1]);
    return block.oceanLiquid != EmptyLiquidId && position[1] < block.oceanLiquidLevel;
  }
  DungeonId getDungeonIdAt(Vec2I const& position) override {
    return m_world->tileAt(position).dungeonId;
  }
  void setDungeonIdAt(Vec2I const& position, DungeonId dungeonId) override {
    if (auto tile = m_world->modifyTile(position))
      tile->dungeonId = dungeonId;
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::DungeonId;
    entry.position = position;
    entry.dungeonId = dungeonId;
    m_journal.append(std::move(entry));
  }
  void clearTileEntities(RectI const& bounds, Set<Vec2I> const& positions, bool clearAnchoredObjects) override {
    m_world->clearEntities(bounds, positions, clearAnchoredObjects);
    MicroDungeonJournalEntry entry;
    entry.kind = MicroDungeonJournalEntry::Kind::ClearTileEntities;
    entry.region = bounds;
    entry.positions = positions;
    entry.flag = clearAnchoredObjects;
    m_journal.append(std::move(entry));
  }

  WorldGeometry getWorldGeometry() const override { return m_world->geometry(); }

private:
  void placePlant(PlantPtr const& plant, Vec2I const& position) {
    if (!plant)
      return;
    auto spaces = plant->spaces();
    auto roots = plant->roots();
    auto const& primaryRoot = plant->primaryRoot();
    auto primaryTile = m_world->tileAt(position);
    auto background = primaryTile.background;
    bool adjustBackground = background == EmptyMaterialId || background == NullMaterialId;
    auto withinAdjustment = [](Vec2I const& pos) {
      return PlantAdjustmentLimit - std::abs(pos[0]) > 0 && PlantAdjustmentLimit - std::abs(pos[1]) > 0;
    };
    auto rootTile = m_world->tileAt(position + primaryRoot);
    if (isConnectableMaterial(primaryTile.foreground) || !isConnectableMaterial(rootTile.foreground))
      return;
    for (auto space : spaces) {
      Vec2I pspace = space + position;
      if (withinAdjustment(space) && m_world->plantAt(pspace))
        return;
      auto tile = m_world->tileAt(pspace);
      if (tile.rootSource || (!withinAdjustment(space) && !(tile.foreground == EmptyMaterialId || tile.foreground == NullMaterialId)))
        return;
    }
    for (auto root : roots) {
      root += position;
      if (!withinAdjustment(root) && !isConnectableMaterial(m_world->tileAt(root).foreground))
        return;
    }
    for (auto space : spaces) {
      if (!withinAdjustment(space))
        continue;
      space += position;
      if (auto tile = m_world->modifyTile(space)) {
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
    for (auto root : roots) {
      root += position;
      if (auto tile = m_world->modifyTile(root)) {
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
    m_world->addLocal(plant, position, false, true);
  }

  void placeBiomeItems(List<BiomeItemPlacement>& potentialItems) {
    sort(potentialItems);
    for (auto const& placement : potentialItems) {
      auto seed = m_samplingTemplate->seedFor(placement.position[0], placement.position[1]);
      if (placement.item.is<GrassVariant>()) {
        placePlant(Root::singleton().plantDatabase()->createPlant(placement.item.get<GrassVariant>(), seed), placement.position);
      } else if (placement.item.is<BushVariant>()) {
        placePlant(Root::singleton().plantDatabase()->createPlant(placement.item.get<BushVariant>(), seed), placement.position);
      } else if (placement.item.is<TreePair>()) {
        auto const& treePair = placement.item.get<TreePair>();
        TreeVariant treeVariant = seed % 2 == 0 ? treePair.first : treePair.second;
        placePlant(Root::singleton().plantDatabase()->createPlant(treeVariant, seed), placement.position);
      } else if (placement.item.is<ObjectPool>()) {
        auto const& objectPool = placement.item.get<ObjectPool>();
        auto direction = seed % 2 ? Direction::Left : Direction::Right;
        auto objectPair = objectPool.select(seed);
        if (auto object = Root::singleton().objectDatabase()->createForPlacement(
                m_world.get(), objectPair.first, placement.position, direction, objectPair.second))
          m_world->addLocal(object, m_world->geometry().xwrap(placement.position), true, false);
      } else if (placement.item.is<TreasureBoxSet>()) {
        auto direction = seed % 2 ? Direction::Left : Direction::Right;
        if (auto treasure = Root::singleton().treasureDatabase()->createTreasureChest(
                m_world.get(), placement.item.get<TreasureBoxSet>(), placement.position, direction, seed))
          m_world->addLocal(treasure, m_world->geometry().xwrap(placement.position), true, false);
      }
    }
  }

  shared_ptr<SnapshotWorld> m_world;
  WorldTemplatePtr m_samplingTemplate;
  List<MicroDungeonJournalEntry> m_journal;
};

}

MicroDungeonFactoryCapture captureMicroDungeonFactory(WorldServer* world, WorldStorage* worldStorage,
    WorldGenerationJsonSnapshotPtr templateStore, List<MicroDungeonFactoryPlan> plans,
    HashSet<WorldGenerationPlacementId> queuedPlacementIds) {
  MicroDungeonFactoryCapture capture;
  capture.geometry = world->geometry();
  capture.threatLevel = world->threatLevel();
  capture.tileProtectionEnabled = world->tileProtectionEnabled();
  capture.templateStore = std::move(templateStore);
  capture.plans = std::move(plans);
  capture.queuedPlacementIds = std::move(queuedPlacementIds);
  auto tileArray = worldStorage->tileArray();
  capture.defaultTile = tileArray->defaultTile();
  RectI region;
  bool haveRegion = false;
  for (auto const& plan : capture.plans) {
    if (!haveRegion) {
      region = plan.bounds;
      haveRegion = true;
    } else {
      region.combine(plan.bounds);
    }
  }
  if (!haveRegion)
    return capture;
  region = region.padded(WorldSectorSize);
  for (auto const& sector : tileArray->validSectorsFor(region)) {
    if (!tileArray->sectorLoaded(sector))
      continue;
    auto copied = tileArray->copySector(sector);
    if (!copied)
      continue;
    capture.sectors[sector] = shared_ptr<ServerTileSectorArray::Array>(std::move(copied));
    capture.revisions[sector] = tileArray->sectorRevision(sector);
    RectI sectorRegion = tileArray->sectorRegion(sector);
    for (int y = sectorRegion.yMin(); y < sectorRegion.yMax(); ++y) {
      for (int x = sectorRegion.xMin(); x < sectorRegion.xMax(); ++x) {
        DungeonId dungeonId = tileArray->tile(Vec2I(x, y)).dungeonId;
        if (dungeonId != NoDungeonId && world->getTileProtection(dungeonId))
          capture.protectedDungeonIds.add(dungeonId);
      }
    }
  }

  for (int y = max(region.yMin(), 0); y < min(region.yMax(), (int)tileArray->size()[1]); ++y) {
    for (int x = region.xMin(); x < region.xMax(); ++x) {
      Vec2I position = capture.geometry.xwrap(Vec2I(x, y));
      auto const& tile = tileArray->tile(position);
      if (tile.foreground == EmptyMaterialId && world->tileIsOccupied(position, TileLayer::Foreground, false, false))
        capture.entityOccupied.add(position);
    }
  }

  for (auto const& entity : world->entityQuery(RectF(region))) {
    auto tileEntity = as<TileEntity>(entity);
    if (!tileEntity)
      continue;
    MicroDungeonFactoryCapture::CapturedTileEntity captured;
    captured.tilePosition = tileEntity->tilePosition();
    captured.spaces = tileEntity->spaces();
    captured.roots = tileEntity->roots();
    if (auto object = as<Object>(entity)) {
      captured.object = true;
      captured.anchors = object->anchorPositions();
    }
    captured.plant = (bool)as<Plant>(entity);
    capture.tileEntities.append(std::move(captured));
    for (auto space : captured.spaces)
      capture.entityOccupied.add(capture.geometry.xwrap(space + captured.tilePosition));
  }
  return capture;
}

shared_ptr<MicroDungeonFactoryProduct> computeMicroDungeonFactories(MicroDungeonFactoryCapture capture) {
  auto product = make_shared<MicroDungeonFactoryProduct>();
  product->revisions = capture.revisions;
  auto world = make_shared<SnapshotWorld>(capture);
  WorldTemplatePtr samplingTemplate;
  if (capture.templateStore)
    samplingTemplate = make_shared<WorldTemplate>(capture.templateStore->value);
  auto facade = make_shared<SnapshotDungeonWorld>(world, samplingTemplate);
  MicroDungeonFactory factory;
  float threatLevel = capture.threatLevel;
  for (auto const& plan : capture.plans) {
    MicroDungeonFactoryPlanResult result;
    if (plan.queuedPlacementId && !capture.queuedPlacementIds.contains(*plan.queuedPlacementId)) {
      product->results.append(result);
      continue;
    }
    if (plan.dungeonName.empty()) {
      product->results.append(result);
      continue;
    }
    auto generated = factory.generate(plan.bounds, plan.dungeonName, plan.position,
        plan.seed, threatLevel, facade, false, nullptr);
    if (generated) {
      result.generated = true;
      result.areas = std::move(generated->first);
      result.footprint = std::move(generated->second);
    }
    product->results.append(std::move(result));
  }
  product->journal = facade->takeJournal();
  product->sectors = world->sectors();
  return product;
}

void installMicroDungeonProduct(WorldStorage* worldStorage, DungeonGeneratorWorldFacade& facade,
    MicroDungeonFactoryProduct const& product) {
  if (!worldStorage)
    return;
  auto tileArray = worldStorage->tileArray();
  for (auto const& entry : product.sectors) {
    if (!entry.second || !tileArray->sectorLoaded(entry.first))
      continue;
    tileArray->loadSector(entry.first, make_unique<ServerTileSectorArray::Array>(*entry.second));
  }
  List<MicroDungeonJournalEntry> liveEntries;
  for (auto const& entry : product.journal) {
    switch (entry.kind) {
      case MicroDungeonJournalEntry::Kind::ForegroundMaterial:
      case MicroDungeonJournalEntry::Kind::BackgroundMaterial:
      case MicroDungeonJournalEntry::Kind::ForegroundMod:
      case MicroDungeonJournalEntry::Kind::BackgroundMod:
      case MicroDungeonJournalEntry::Kind::Liquid:
      case MicroDungeonJournalEntry::Kind::DungeonId:
        break;
      default:
        liveEntries.append(entry);
        break;
    }
  }
  replayMicroDungeonJournal(facade, liveEntries);
}

void replayMicroDungeonJournal(DungeonGeneratorWorldFacade& facade, List<MicroDungeonJournalEntry> const& journal) {
  for (auto const& entry : journal) {
    switch (entry.kind) {
      case MicroDungeonJournalEntry::Kind::MarkRegion:
        facade.markRegion(entry.region);
        break;
      case MicroDungeonJournalEntry::Kind::MarkTerrain:
        facade.markTerrain(entry.poly);
        break;
      case MicroDungeonJournalEntry::Kind::MarkSpace:
        facade.markSpace(entry.poly);
        break;
      case MicroDungeonJournalEntry::Kind::ForegroundMaterial:
        facade.setForegroundMaterial(entry.position, entry.material, entry.hue, entry.colorVariant);
        break;
      case MicroDungeonJournalEntry::Kind::BackgroundMaterial:
        facade.setBackgroundMaterial(entry.position, entry.material, entry.hue, entry.colorVariant);
        break;
      case MicroDungeonJournalEntry::Kind::ForegroundMod:
        facade.setForegroundMod(entry.position, entry.mod, entry.hue);
        break;
      case MicroDungeonJournalEntry::Kind::BackgroundMod:
        facade.setBackgroundMod(entry.position, entry.mod, entry.hue);
        break;
      case MicroDungeonJournalEntry::Kind::PlaceObject:
        facade.placeObject(entry.position, entry.name, entry.direction, entry.parameters);
        break;
      case MicroDungeonJournalEntry::Kind::PlaceVehicle:
        facade.placeVehicle(entry.positionF, entry.name, entry.parameters);
        break;
      case MicroDungeonJournalEntry::Kind::SurfaceBiomeItems:
        facade.placeSurfaceBiomeItems(entry.position);
        break;
      case MicroDungeonJournalEntry::Kind::BiomeTree:
        facade.placeBiomeTree(entry.position);
        break;
      case MicroDungeonJournalEntry::Kind::AddDrop:
        facade.addDrop(entry.positionF, entry.item);
        break;
      case MicroDungeonJournalEntry::Kind::SpawnNpc:
        facade.spawnNpc(entry.positionF, entry.parameters);
        break;
      case MicroDungeonJournalEntry::Kind::SpawnStagehand:
        facade.spawnStagehand(entry.positionF, entry.parameters);
        break;
      case MicroDungeonJournalEntry::Kind::Liquid:
        facade.setLiquid(entry.position, entry.liquid);
        break;
      case MicroDungeonJournalEntry::Kind::PlayerStart:
        facade.setPlayerStart(entry.positionF);
        break;
      case MicroDungeonJournalEntry::Kind::WireGroup:
        facade.connectWireGroup(entry.wireGroup);
        break;
      case MicroDungeonJournalEntry::Kind::TileProtection:
        facade.setTileProtection(entry.dungeonId, entry.flag);
        break;
      case MicroDungeonJournalEntry::Kind::DungeonId:
        facade.setDungeonIdAt(entry.position, entry.dungeonId);
        break;
      case MicroDungeonJournalEntry::Kind::ClearTileEntities:
        facade.clearTileEntities(entry.region, entry.positions, entry.flag);
        break;
    }
  }
}

}
