#include "gtest/gtest.h"

#include "StarSectorSpawnIntent.hpp"

using namespace Star;

namespace {
SectorSpawnIntent mk(int64_t source, uint64_t step, String item = "dirt") {
  SectorSpawnIntent i;
  i.sourceEntityId = source;
  i.step = step;
  i.itemName = std::move(item);
  i.kind = SpawnIntentKind::SpawnItem;
  i.count = 1;
  return i;
}
}

TEST(SectorSpawnIntentTest, S1CapReject) {
  IntentQueue q;
  q.capPerSource = 2;
  EXPECT_TRUE(enqueueSpawnIntent(q, mk(1, 1)));
  EXPECT_TRUE(enqueueSpawnIntent(q, mk(1, 1)));
  EXPECT_FALSE(enqueueSpawnIntent(q, mk(1, 1)));
  EXPECT_EQ(q.items.size(), 2u);
  EXPECT_EQ(q.rejected, 1u);
}

TEST(SectorSpawnIntentTest, S2DrainOrder) {
  IntentQueue q;
  q.capPerSource = 2;
  enqueueSpawnIntent(q, mk(1, 1, "a"));
  enqueueSpawnIntent(q, mk(1, 1, "b"));
  auto out = drainSpawnIntent(q);
  ASSERT_EQ(out.size(), 2u);
  EXPECT_EQ(out[0].itemName, String("a"));
  EXPECT_EQ(out[1].itemName, String("b"));
  EXPECT_TRUE(q.items.empty());
  EXPECT_EQ(q.rejected, 0u);
}

TEST(SectorSpawnIntentTest, S3TwoSources) {
  IntentQueue q;
  q.capPerSource = 2;
  EXPECT_TRUE(enqueueSpawnIntent(q, mk(1, 1)));
  EXPECT_TRUE(enqueueSpawnIntent(q, mk(1, 1)));
  EXPECT_TRUE(enqueueSpawnIntent(q, mk(2, 1)));
  EXPECT_TRUE(enqueueSpawnIntent(q, mk(2, 1)));
  EXPECT_EQ(q.items.size(), 4u);
}

TEST(SectorSpawnIntentTest, S4UndrainedOldStepCounts) {
  IntentQueue q;
  q.capPerSource = 2;
  enqueueSpawnIntent(q, mk(1, 1));
  enqueueSpawnIntent(q, mk(1, 1));
  EXPECT_FALSE(enqueueSpawnIntent(q, mk(1, 2))); // undrained old still counts
  EXPECT_EQ(q.rejected, 1u);
}

TEST(SectorSpawnIntentTest, S5DispatchBranches) {
  IntentQueue q;
  q.capPerSource = 2;
  int worldCalls = 0;
  auto worldFn = [&](SectorSpawnIntent const&) { ++worldCalls; };

  dispatchSpawn(true, true, mk(1, 1), worldFn, q);
  EXPECT_EQ(worldCalls, 1);
  EXPECT_TRUE(q.items.empty());

  worldCalls = 0;
  dispatchSpawn(false, false, mk(1, 1), worldFn, q);
  EXPECT_EQ(worldCalls, 1);
  EXPECT_TRUE(q.items.empty());

  worldCalls = 0;
  dispatchSpawn(false, true, mk(1, 1), worldFn, q);
  EXPECT_EQ(worldCalls, 0);
  EXPECT_EQ(q.items.size(), 1u);
}
