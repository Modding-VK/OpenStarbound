#include "gtest/gtest.h"

#include "StarString.hpp"
#include "StarWorldPerformance.hpp"

using namespace Star;

TEST(WorldPerformanceSlowObjectTest, tracksTopOffendersByTotal) {
  WorldPerformanceSnapshot snapshot;
  worldPerformanceNoteSlowObject(snapshot, 10, "alpha", 0.020);
  worldPerformanceNoteSlowObject(snapshot, 10, "alpha", 0.025);
  worldPerformanceNoteSlowObject(snapshot, 11, "beta", 0.018);
  worldPerformanceNoteSlowObject(snapshot, 12, "gamma", 0.040);

  EXPECT_EQ(snapshot.slowObjects[0].entityId, 10);
  EXPECT_EQ(snapshot.slowObjects[0].hits, 2u);
  EXPECT_DOUBLE_EQ(snapshot.slowObjects[0].maxMilliseconds, 25.0);
  EXPECT_DOUBLE_EQ(snapshot.slowObjects[0].totalMilliseconds, 45.0);
  EXPECT_EQ(snapshot.slowObjects[0].name, "alpha");

  EXPECT_EQ(snapshot.slowObjects[1].entityId, 11);
  EXPECT_EQ(snapshot.slowObjects[2].entityId, 12);
  EXPECT_DOUBLE_EQ(snapshot.slowObjects[2].maxMilliseconds, 40.0);
}

TEST(WorldPerformanceSlowObjectTest, replacesWeakestWhenFull) {
  WorldPerformanceSnapshot snapshot;
  for (EntityId id = 1; id <= (EntityId)WorldPerformanceSlowObjectTopN; ++id)
    worldPerformanceNoteSlowObject(snapshot, id, strf("o{}", id), 0.010);

  worldPerformanceNoteSlowObject(snapshot, 99, "spike", 0.050);

  bool foundSpike = false;
  for (auto const& entry : snapshot.slowObjects) {
    if (entry.entityId == 99) {
      foundSpike = true;
      EXPECT_EQ(entry.name, "spike");
      EXPECT_DOUBLE_EQ(entry.totalMilliseconds, 50.0);
    }
  }
  EXPECT_TRUE(foundSpike);
}
