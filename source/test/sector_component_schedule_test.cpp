#include "StarSectorComponentSchedule.hpp"
#include "StarSet.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

SchedNode node(int64_t id, Vec2I tile, SectorIndex sector, int32_t rx, int32_t ry) {
  SchedNode n;
  n.entityId = id;
  n.tile = tile;
  n.sector = sector;
  n.regionX = rx;
  n.regionY = ry;
  return n;
}

} // namespace

TEST(SectorComponentSchedule, BudgetConstantIs64) {
  EXPECT_EQ(ComponentWaveBudgetDefault, 64u);
}

TEST(SectorComponentSchedule, A1LineNoCycleOrderByKey) {
  // Push in reverse key order; expect sorted localTick.
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = 64;
  in.nodes = {
      node(30, {2, 0}, {0, 0}, 0, 0),
      node(10, {0, 0}, {0, 0}, 0, 0),
      node(20, {1, 0}, {0, 0}, 0, 0)};
  in.directedEdges = {{10, 20}, {20, 30}};

  auto out = schedule(in);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0].localTick, (List<int64_t>{10, 20, 30}));
  for (auto const& e : out[0].edges)
    EXPECT_FALSE(e.backEdge);
}

TEST(SectorComponentSchedule, A2CycleOneBackEdge) {
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = 64;
  in.nodes = {
      node(1, {0, 0}, {0, 0}, 0, 0),
      node(2, {1, 0}, {0, 0}, 0, 0),
      node(3, {2, 0}, {0, 0}, 0, 0)};
  in.directedEdges = {{1, 2}, {2, 3}, {3, 1}};

  auto out = schedule(in);
  ASSERT_EQ(out.size(), 1u);
  size_t backs = 0;
  size_t replies = 0;
  for (auto const& e : out[0].edges) {
    if (e.backEdge) {
      ++backs;
      EXPECT_FALSE(e.needsReply);
    } else if (e.needsReply) {
      ++replies;
    }
  }
  EXPECT_EQ(backs, 1u);
  EXPECT_EQ(replies, 2u);
}

TEST(SectorComponentSchedule, A3Budget65) {
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = ComponentWaveBudgetDefault;
  for (int i = 0; i < 65; ++i)
    in.nodes.append(node(100 + i, {i, 0}, {0, 0}, 0, 0));
  for (int i = 0; i < 64; ++i)
    in.directedEdges.append({100 + i, 101 + i});

  auto out = schedule(in);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0].localTick.size(), 64u);
  EXPECT_EQ(out[0].deferred.size(), 1u);
  EXPECT_TRUE(out[0].nextWiringStep);
  auto tick = HashSet<int64_t>::from(out[0].localTick);
  for (auto id : out[0].deferred)
    EXPECT_FALSE(tick.contains(id));
}

TEST(SectorComponentSchedule, Budget2AlsoCuts) {
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = 2;
  in.nodes = {
      node(1, {0, 0}, {0, 0}, 0, 0),
      node(2, {1, 0}, {0, 0}, 0, 0),
      node(3, {2, 0}, {0, 0}, 0, 0)};
  in.directedEdges = {{1, 2}, {2, 3}};
  auto out = schedule(in);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0].localTick.size(), 2u);
  EXPECT_EQ(out[0].deferred.size(), 1u);
}

TEST(SectorComponentSchedule, A4TwoComponents) {
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = 64;
  in.nodes = {
      node(5, {0, 0}, {0, 0}, 0, 0),
      node(6, {1, 0}, {0, 0}, 0, 0),
      node(20, {10, 0}, {0, 0}, 0, 0),
      node(21, {11, 0}, {0, 0}, 0, 0)};
  in.directedEdges = {{5, 6}, {20, 21}};

  auto out = schedule(in);
  ASSERT_EQ(out.size(), 2u);
  EXPECT_EQ(out[0].componentId, 5u);
  EXPECT_EQ(out[1].componentId, 20u);
}

TEST(SectorComponentSchedule, A5NoInterleave) {
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = 64;
  in.nodes = {
      node(1, {0, 0}, {0, 0}, 0, 0),
      node(2, {1, 0}, {0, 0}, 0, 0),
      node(10, {5, 0}, {0, 0}, 0, 0),
      node(11, {6, 0}, {0, 0}, 0, 0)};
  in.directedEdges = {{1, 2}, {10, 11}};
  auto out = schedule(in);
  ASSERT_EQ(out.size(), 2u);
  auto a = HashSet<int64_t>::from(out[0].localTick);
  auto b = HashSet<int64_t>::from(out[1].localTick);
  for (auto id : a)
    EXPECT_FALSE(b.contains(id));
}

TEST(SectorComponentSchedule, A6CrossRegion) {
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = 64;
  in.nodes = {
      node(1, {0, 0}, {0, 0}, 0, 0),
      node(2, {32, 0}, {1, 0}, 1, 0)};
  in.directedEdges = {{1, 2}};

  auto out = schedule(in);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0].localTick, (List<int64_t>{1}));
  EXPECT_EQ(out[0].remoteIds, (List<int64_t>{2}));
  ASSERT_FALSE(out[0].edges.empty());
  EXPECT_TRUE(out[0].edges[0].crossRegion);
  EXPECT_FALSE(out[0].edges[0].needsReply);
}

TEST(SectorComponentSchedule, A7RemoteLastThenFirst) {
  // Case 1: remote is last (65th) → localTick 64, remoteDeferred 1
  {
    ScheduleInput in;
    in.localRegionX = 0;
    in.localRegionY = 0;
    in.waveBudget = 64;
    for (int i = 0; i < 64; ++i)
      in.nodes.append(node(100 + i, {i, 0}, {0, 0}, 0, 0));
    in.nodes.append(node(999, {64, 0}, {1, 0}, 1, 0));
    for (int i = 0; i < 63; ++i)
      in.directedEdges.append({100 + i, 101 + i});
    in.directedEdges.append({163, 999});

    auto out = schedule(in);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].localTick.size(), 64u);
    EXPECT_EQ(out[0].remoteDeferred.size(), 1u);
    EXPECT_EQ(out[0].remoteDeferred[0], 999);
    EXPECT_EQ(out[0].deferred.size(), 0u);
  }
  // Case 2: remote is first → remoteIds 1, localTick 63, deferred 1; remote not in deferred
  {
    ScheduleInput in;
    in.localRegionX = 0;
    in.localRegionY = 0;
    in.waveBudget = 64;
    in.nodes.append(node(1, {0, 0}, {0, 0}, 1, 0)); // remote region, smallest key
    for (int i = 0; i < 64; ++i)
      in.nodes.append(node(100 + i, {i + 1, 0}, {0, 0}, 0, 0));
    for (int i = 0; i < 63; ++i)
      in.directedEdges.append({100 + i, 101 + i});
    in.directedEdges.append({1, 100});

    auto out = schedule(in);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].remoteIds.size(), 1u);
    EXPECT_EQ(out[0].remoteIds[0], 1);
    EXPECT_EQ(out[0].localTick.size(), 63u);
    EXPECT_EQ(out[0].deferred.size(), 1u);
    for (auto id : out[0].deferred)
      EXPECT_NE(id, 1);
  }
}

TEST(SectorComponentSchedule, A8CostSectorsUnique) {
  ScheduleInput in;
  in.localRegionX = 0;
  in.localRegionY = 0;
  in.waveBudget = 64;
  in.nodes = {
      node(1, {0, 0}, {0, 0}, 0, 0),
      node(2, {1, 0}, {0, 0}, 0, 0),
      node(3, {16, 16}, {0, 0}, 0, 0)};
  in.directedEdges = {{1, 2}, {2, 3}};
  auto out = schedule(in);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0].costSectors.size(), 1u);
}
