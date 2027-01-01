#include "StarEntityMap.hpp"
#include "StarWorld.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

ConnectionId const LeavingClient = 1;
ConnectionId const OtherClient = 2;

// Entity::init stores a World*. The pointer has to designate a World. These
// tests never call through it; every method returns an empty value.
class StubWorld : public World {
public:
  ConnectionId connection() const override { return 0; }
  WorldGeometry geometry() const override { return {}; }
  uint64_t currentStep() const override { return 0; }
  MaterialId material(Vec2I const&, TileLayer) const override { return 0; }
  MaterialHue materialHueShift(Vec2I const&, TileLayer) const override { return 0; }
  ModId mod(Vec2I const&, TileLayer) const override { return 0; }
  MaterialHue modHueShift(Vec2I const&, TileLayer) const override { return 0; }
  MaterialColorVariant colorVariant(Vec2I const&, TileLayer) const override { return 0; }
  LiquidLevel liquidLevel(Vec2I const&) const override { return {}; }
  LiquidLevel liquidLevel(RectF const&) const override { return {}; }
  TileModificationList validTileModifications(TileModificationList const&, bool) const override { return {}; }
  TileModificationList applyTileModifications(TileModificationList const&, bool) override { return {}; }
  TileModificationList replaceTiles(TileModificationList const&, TileDamage const&, bool) override { return {}; }
  bool damageWouldDestroy(Vec2I const&, TileLayer, TileDamage const&) const override { return false; }
  bool isTileProtected(Vec2I const&) const override { return false; }
  EntityPtr entity(EntityId) const override { return {}; }
  void addEntity(EntityPtr const&, EntityId) override {}
  void addEntity(EntityPtr const&, ConnectionId, EntityId) override {}
  EntityPtr closestEntity(Vec2F const&, float, EntityFilter) const override { return {}; }
  void forAllEntities(EntityCallback) const override {}
  void forEachEntity(RectF const&, EntityCallback) const override {}
  void forEachEntityLine(Vec2F const&, Vec2F const&, EntityCallback) const override {}
  void forEachEntityAtTile(Vec2I const&, EntityCallbackOf<TileEntity>) const override {}
  EntityPtr findEntity(RectF const&, EntityFilter) const override { return {}; }
  EntityPtr findEntityLine(Vec2F const&, Vec2F const&, EntityFilter) const override { return {}; }
  EntityPtr findEntityAtTile(Vec2I const&, EntityFilterOf<TileEntity>) const override { return {}; }
  bool tileIsOccupied(Vec2I const&, TileLayer, bool, bool) const override { return false; }
  CollisionKind tileCollisionKind(Vec2I const&) const override { return CollisionKind::None; }
  void forEachCollisionBlock(RectI const&, function<void(CollisionBlock const&)> const&) const override {}
  bool isTileConnectable(Vec2I const&, TileLayer, bool) const override { return false; }
  bool pointTileCollision(Vec2F const&, CollisionSet const&) const override { return false; }
  bool lineTileCollision(Vec2F const&, Vec2F const&, CollisionSet const&) const override { return false; }
  Maybe<pair<Vec2F, Vec2I>> lineTileCollisionPoint(Vec2F const&, Vec2F const&, CollisionSet const&) const override { return {}; }
  List<Vec2I> collidingTilesAlongLine(Vec2F const&, Vec2F const&, CollisionSet const&, int, bool) const override { return {}; }
  bool rectTileCollision(RectI const&, CollisionSet const&) const override { return false; }
  TileDamageResult damageTiles(List<Vec2I> const&, TileLayer, Vec2F const&, TileDamage const&, Maybe<EntityId>) override { return TileDamageResult::None; }
  InteractiveEntityPtr getInteractiveInRange(Vec2F const&, Vec2F const&, float) const override { return {}; }
  bool canReachEntity(Vec2F const&, float, EntityId, bool) const override { return false; }
  RpcPromise<InteractAction> interact(InteractRequest const&) override { return RpcPromise<InteractAction>::createFailed("stub world"); }
  float gravity(Vec2F const&) const override { return 0; }
  float windLevel(Vec2F const&) const override { return 0; }
  float lightLevel(Vec2F const&) const override { return 0; }
  bool breathable(Vec2F const&) const override { return false; }
  float threatLevel() const override { return 0; }
  StringList environmentStatusEffects(Vec2F const&) const override { return {}; }
  StringList weatherStatusEffects(Vec2F const&) const override { return {}; }
  bool exposedToWeather(Vec2F const&) const override { return false; }
  Maybe<String> activeWeather(Vec2F const&) const override { return {}; }
  bool isUnderground(Vec2F const&) const override { return false; }
  bool disableDeathDrops() const override { return false; }
  List<PhysicsForceRegion> forceRegions() const override { return {}; }
  Json getProperty(String const&, Json const& def) const override { return def; }
  void setProperty(String const&, Json const&) override {}
  void timer(float, WorldAction) override {}
  double epochTime() const override { return 0; }
  uint32_t day() const override { return 0; }
  float dayLength() const override { return 0; }
  float timeOfDay() const override { return 0; }
  LuaRootPtr luaRoot() override { return {}; }
  StringMap<LuaCallbacks> luaThreadCallbacks() const override { return {}; }
  bool connectionHasPermission(ConnectionId, WorldPermissionType) const override { return false; }
  RpcPromise<Vec2F> findUniqueEntity(String const&) override { return RpcPromise<Vec2F>::createFailed("stub world"); }
  RpcPromise<Json> sendEntityMessage(Variant<EntityId, String> const&, String const&, JsonArray const&) override {
    return RpcPromise<Json>::createFailed("stub world");
  }
};

StubWorld& stubWorld() {
  static StubWorld world;
  return world;
}

class FakeEntity : public Entity {
public:
  FakeEntity(EntityId entityId, ConnectionId origin) {
    init(&stubWorld(), entityId, EntityMode::Master, origin);
  }

  EntityType entityType() const override { return EntityType::Object; }
  Vec2F position() const override { return {8, 8}; }
  RectF metaBoundBox() const override { return {-1, -1, 1, 1}; }
};

class EntityMapReleaseConnectionTest : public testing::Test {
protected:
  EntityMap map{Vec2U(256, 256), MinServerEntityId, MaxServerEntityId};

  EntityId add(EntityId entityId, ConnectionId origin) {
    map.addEntity(make_shared<FakeEntity>(entityId, origin));
    return entityId;
  }

  static EntityId clientEntityId(ConnectionId client, int offset) {
    return connectionEntitySpace(client).first + offset;
  }
};

}

TEST_F(EntityMapReleaseConnectionTest, SurvivesOtherEntitiesRemovedDuringTheLoop) {
  // The first removal takes every remaining entity with it, whichever entity
  // the map visits first, so all later ids in the copied list are stale.
  List<EntityId> ids;
  for (EntityId id = 1; id <= 8; ++id)
    ids.append(add(id, LeavingClient));

  unsigned removals = 0;
  map.releaseConnectionEntities(LeavingClient, false, [&](EntityId) {
      ++removals;
      for (auto id : ids)
        map.removeEntity(id);
    });

  EXPECT_EQ(removals, 1u);
  EXPECT_EQ(map.size(), 0u);
}

TEST_F(EntityMapReleaseConnectionTest, SurvivesServerEntitiesRemovedWithAClientEntity) {
  // Covers the disown path: only client-space entities are removed directly,
  // and that removal takes a server entity along.
  for (int i = 0; i < 8; ++i)
    add(clientEntityId(LeavingClient, i), LeavingClient);
  for (EntityId id = 1; id <= 8; ++id)
    add(id, LeavingClient);

  map.releaseConnectionEntities(LeavingClient, true, [&](EntityId removed) {
      map.removeEntity(removed);
      for (EntityId id = 1; id <= 8; ++id)
        map.removeEntity(id);
    });

  EXPECT_EQ(map.size(), 0u);
}

TEST_F(EntityMapReleaseConnectionTest, DisownsServerEntitiesAndKeepsOtherConnections) {
  auto clientOwned = add(clientEntityId(LeavingClient, 0), LeavingClient);
  auto spawnedByLeaving = add(1, LeavingClient);
  auto spawnedByOther = add(2, OtherClient);
  auto otherOwned = add(clientEntityId(OtherClient, 0), OtherClient);

  map.releaseConnectionEntities(LeavingClient, true, [&](EntityId id) { map.removeEntity(id); });

  EXPECT_FALSE(map.entity(clientOwned));
  ASSERT_TRUE(map.entity(spawnedByLeaving));
  EXPECT_EQ(map.entity(spawnedByLeaving)->originConnection(), ServerConnectionId);
  ASSERT_TRUE(map.entity(spawnedByOther));
  EXPECT_EQ(map.entity(spawnedByOther)->originConnection(), OtherClient);
  EXPECT_TRUE(map.entity(otherOwned));
}

TEST_F(EntityMapReleaseConnectionTest, RemovesSpawnedEntitiesWithoutBuildPermission) {
  auto spawnedByLeaving = add(1, LeavingClient);
  auto spawnedByOther = add(2, OtherClient);

  map.releaseConnectionEntities(LeavingClient, false, [&](EntityId id) { map.removeEntity(id); });

  EXPECT_FALSE(map.entity(spawnedByLeaving));
  EXPECT_TRUE(map.entity(spawnedByOther));
}
