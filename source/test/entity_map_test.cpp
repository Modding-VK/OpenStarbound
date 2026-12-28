#include "StarEntityMap.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

ConnectionId const LeavingClient = 1;
ConnectionId const OtherClient = 2;

class FakeEntity : public Entity {
public:
  FakeEntity(EntityId entityId, ConnectionId origin) {
    // The map needs an initialized entity, which needs a non-null world.  None
    // of the calls made here dereference it.
    static int worldPlaceholder;
    init(reinterpret_cast<World*>(&worldPlaceholder), entityId, EntityMode::Master, origin);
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
