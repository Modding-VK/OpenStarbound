#include "StarWorldRegionFakeWorldServerThread.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

List<WorldRegionInterestRequest> tilesBatch(Vec2U origin, Vec2U size) {
  List<WorldRegionInterestRequest> out;
  for (unsigned y = 0; y < size[1]; ++y) {
    for (unsigned x = 0; x < size[0]; ++x)
      out.append(WorldRegionInterestRequest{{origin[0] + x, origin[1] + y}, WorldRegionMemberLevel::Tiles});
  }
  return out;
}

}

TEST(WorldRegionFakeWorldServerThreadTest, BR05H_A_CloudSafeFlags) {
  WorldRegionFakeWorldServerThread fakeWst(77, partition(), true);
  EXPECT_FALSE(WorldRegionFakeWorldServerThread::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionFakeWorldServerThread::OpensSqlite);
  EXPECT_FALSE(WorldRegionFakeWorldServerThread::TouchesWorldServer);
  EXPECT_FALSE(WorldRegionFakeWorldServerThread::ConstructsWorldServerThread);
  EXPECT_FALSE(WorldRegionFakeWorldServerThread::OpensMultiplayer);
  EXPECT_FALSE(WorldRegionFakeWorldServerThread::RequiresGui);
}

TEST(WorldRegionFakeWorldServerThreadTest, BR05H_B_TickNotesInterestPromotesAndConsumes) {
  WorldRegionFakeWorldServerThread fakeWst(77, partition(), true);

  WorldRegionFakeWstTickRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
  req.promoteInstalled = true;
  req.captureSnapshots = true;
  req.consumeByActiveOwner = true;

  auto tick = fakeWst.tickOnce(req);
  EXPECT_TRUE(tick.ran);
  EXPECT_EQ(1u, tick.step);
  EXPECT_EQ(4u, tick.noted);
  EXPECT_GE(tick.promoted, 4u);
  EXPECT_GE(tick.snapshotsCaptured, 1u);
  EXPECT_GE(tick.versionsStored, 1u);
  EXPECT_GE(tick.consumed, 1u);
  EXPECT_EQ(0u, tick.consumeRejected);
  EXPECT_EQ(1u, tick.ownersAfter);
  EXPECT_EQ(1u, fakeWst.metrics().ticks);

  EXPECT_TRUE(fakeWst.runtime().fakeStorage().isInstalled({0, 0}));
  EXPECT_EQ(fakeWst.loadShadow().loadLevel({0, 0}), WorldRegionSectorLoadLevel::Tiles);
  EXPECT_TRUE(fakeWst.runtime().activeOwner({0, 0}).isValid());
  EXPECT_GE(fakeWst.interest().metrics().loadPromotes, 4u);
}

TEST(WorldRegionFakeWorldServerThreadTest, BR05H_C_SecondTickIdempotentPromote) {
  WorldRegionFakeWorldServerThread fakeWst(77, partition(), true);

  WorldRegionFakeWstTickRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  auto first = fakeWst.tickOnce(req);
  ASSERT_GE(first.noted, 4u);

  auto second = fakeWst.tickOnce(req);
  EXPECT_EQ(2u, second.step);
  // Sectors already noted; promote should report AlreadyAtLevel as promoted.
  EXPECT_GE(second.promoted, 4u);
  EXPECT_EQ(2u, fakeWst.metrics().ticks);
  EXPECT_EQ(1u, fakeWst.runtime().ownerCount());
}

TEST(WorldRegionFakeWorldServerThreadTest, BR05H_D_EmptyTickStillAdvancesStep) {
  WorldRegionFakeWorldServerThread fakeWst(77, partition(), true);
  WorldRegionFakeWstTickRequest req;
  auto tick = fakeWst.tickOnce(req);
  EXPECT_TRUE(tick.ran);
  EXPECT_EQ(1u, tick.step);
  EXPECT_EQ(0u, tick.noted);
  EXPECT_EQ(0u, tick.snapshotsCaptured);
  EXPECT_EQ(0u, tick.ownersAfter);
  EXPECT_EQ(1u, fakeWst.step());
}

TEST(WorldRegionFakeWorldServerThreadTest, BR05H_E_InterestWiredToLoadShadow) {
  WorldRegionFakeWorldServerThread fakeWst(77, partition(), true);
  EXPECT_EQ(fakeWst.interest().loadShadow(), &fakeWst.loadShadow());

  WorldRegionFakeWstTickRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.promoteInstalled = false;
  req.captureSnapshots = false;
  auto tick = fakeWst.tickOnce(req);
  EXPECT_EQ(4u, tick.noted);
  EXPECT_GE(fakeWst.interest().metrics().loadPromotes, 4u);
  EXPECT_EQ(fakeWst.loadShadow().loadLevel({0, 0}), WorldRegionSectorLoadLevel::Tiles);
}
