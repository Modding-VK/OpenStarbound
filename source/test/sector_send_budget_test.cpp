#include "StarSectorSendBudget.hpp"
#include "StarVector.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(SectorSendBudget, DefaultIsOneLogicalRegionAndDoesNotCopyTwoHundred) {
  EXPECT_EQ(sectorSendBudgetPerClient({}), 4u);
  EXPECT_EQ(sectorSendBudgetPerClient(Maybe<uint64_t>(0)), 4u);
  EXPECT_EQ(sectorSendBudgetPerClient(Maybe<uint64_t>(6)), 6u);
  EXPECT_EQ(sectorSendBudgetPerClient(Maybe<uint64_t>(200)), 64u);
  EXPECT_EQ(sectorSendByteBudgetPerClient({}), 1024u * 1024u);
  EXPECT_EQ(sectorSendByteBudgetPerClient(Maybe<uint64_t>(0)), 1024u * 1024u);
  EXPECT_EQ(sectorSendByteBudgetPerClient(Maybe<uint64_t>(4096)), 4096u);
}

TEST(SectorSendBudget, InactiveSectorDoesNotBlockReadySectorsOrTheBudget) {
  List<Vec2I> pending;
  pending.append({0, 0});
  pending.append({1, 0});
  pending.append({2, 0});
  pending.append({3, 0});
  pending.append({4, 0});
  auto active = [](Vec2I const& sector) { return sector[0] != 1; };

  auto selected = selectReadySectorsToSend(pending, active, 2);
  ASSERT_EQ(selected.size(), 2u);
  EXPECT_EQ(selected[0], Vec2I(0, 0));
  EXPECT_EQ(selected[1], Vec2I(2, 0));
}

TEST(SectorSendBudget, EachCallHonorsItsOwnClientBudget) {
  List<Vec2I> pending;
  for (int x = 0; x < 5; ++x)
    pending.append({x, 0});
  auto active = [](Vec2I const&) { return true; };

  EXPECT_EQ(selectReadySectorsToSend(pending, active, 1).size(), 1u);
  EXPECT_EQ(selectReadySectorsToSend(pending, active, 4).size(), 4u);
}
