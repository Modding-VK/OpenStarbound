#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalTemplatePool.hpp"
#include "StarSectorQueuePriority.hpp"

#include "gtest/gtest.h"

#include <cstddef>
#include <string>
#include <string_view>

using namespace Star;

static_assert(LogicalSectorMaximumComputeLeases == LogicalTemplatePool<char>::MaximumComputeLeases,
    "SectorThreadTerrain budget keeps the current compute-lease hard cap");

namespace {

struct ModeCase {
  std::string_view mode;
  unsigned deadlineMilliseconds;
};

constexpr ModeCase kModes[] = {
    {"legacy", LogicalSectorLegacyRegionPassDeadlineMilliseconds},
    {"adaptive", LogicalSectorAdaptiveRegionPassDeadlineMilliseconds},
    {"aggressive", LogicalSectorAggressiveRegionPassDeadlineMilliseconds},
    {"dynamic", LogicalSectorDynamicRegionPassDeadlineMilliseconds},
};

constexpr std::size_t kCoreCounts[] = {1, 4, 8, 64};

std::size_t expectedLeases(std::string_view mode, std::size_t cores) {
  if (mode == "legacy")
    return 1;
  std::size_t const ceiling = logicalSectorInFlightCeiling(cores);
  return std::min(ceiling, LogicalTemplatePool<char>::MaximumComputeLeases);
}

}

TEST(LogicalSectorPerformanceBudgetTest, CoversModesAndCoreCounts) {
  for (auto const& modeCase : kModes) {
    for (std::size_t cores : kCoreCounts) {
      auto const budget = logicalSectorPerformanceBudget(modeCase.mode, cores);
      EXPECT_EQ(budget.regionPassDeadlineMilliseconds, modeCase.deadlineMilliseconds)
          << std::string(modeCase.mode) << " cores=" << cores;
      EXPECT_EQ(budget.computeLeases, expectedLeases(modeCase.mode, cores))
          << std::string(modeCase.mode) << " cores=" << cores;
      EXPECT_GE(budget.computeLeases, 1u);
      EXPECT_LE(budget.computeLeases, cores);
      EXPECT_LE(budget.computeLeases, LogicalTemplatePool<char>::MaximumComputeLeases);
      EXPECT_LE(budget.computeLeases, budget.inFlightCeiling);
      EXPECT_EQ(budget.inFlightCeiling, logicalSectorInFlightCeiling(cores));
      if (cores > 1)
        EXPECT_EQ(budget.reservedCores, 1u);
      else
        EXPECT_EQ(budget.reservedCores, 0u);
      if (modeCase.mode == "legacy")
        EXPECT_EQ(budget.regionAdvanceCeiling, 1u);
      else
        EXPECT_EQ(budget.regionAdvanceCeiling, budget.inFlightCeiling);
    }
  }
}

TEST(LogicalSectorPerformanceBudgetTest, LegacyIsTheMostContainedProfile) {
  for (std::size_t cores : kCoreCounts) {
    auto const legacy = logicalSectorPerformanceBudget("legacy", cores);
    EXPECT_EQ(legacy.regionPassDeadlineMilliseconds, 4u);
    EXPECT_EQ(legacy.computeLeases, 1u);
    for (auto const* mode : {"adaptive", "aggressive", "dynamic"}) {
      auto const other = logicalSectorPerformanceBudget(mode, cores);
      EXPECT_GE(other.regionPassDeadlineMilliseconds, legacy.regionPassDeadlineMilliseconds);
      EXPECT_GE(other.computeLeases, legacy.computeLeases);
    }
  }
}

TEST(LogicalSectorPerformanceBudgetTest, AdaptiveAggressiveAndDynamicLengthenTheDeadline) {
  EXPECT_EQ(logicalSectorPerformanceBudget("legacy", 8).regionPassDeadlineMilliseconds, 4u);
  EXPECT_EQ(logicalSectorPerformanceBudget("adaptive", 8).regionPassDeadlineMilliseconds, 8u);
  EXPECT_EQ(logicalSectorPerformanceBudget("aggressive", 8).regionPassDeadlineMilliseconds, 12u);
  EXPECT_EQ(logicalSectorPerformanceBudget("dynamic", 8).regionPassDeadlineMilliseconds, 8u);
  EXPECT_GT(logicalSectorPerformanceBudget("aggressive", 8).regionPassDeadlineMilliseconds,
      logicalSectorPerformanceBudget("adaptive", 8).regionPassDeadlineMilliseconds);
}

TEST(LogicalSectorPerformanceBudgetTest, UnknownModeAndZeroCoresUseLegacyFloor) {
  auto const unknown = logicalSectorPerformanceBudget("nope", 4);
  auto const legacy = logicalSectorPerformanceBudget("legacy", 4);
  EXPECT_EQ(unknown.regionPassDeadlineMilliseconds, legacy.regionPassDeadlineMilliseconds);
  EXPECT_EQ(unknown.computeLeases, legacy.computeLeases);

  auto const zeroCores = logicalSectorPerformanceBudget("aggressive", 0);
  auto const oneCore = logicalSectorPerformanceBudget("aggressive", 1);
  EXPECT_EQ(zeroCores.regionPassDeadlineMilliseconds, oneCore.regionPassDeadlineMilliseconds);
  EXPECT_EQ(zeroCores.computeLeases, 1u);
  EXPECT_EQ(oneCore.computeLeases, 1u);
}

TEST(LogicalSectorPerformanceBudgetTest, DoesNotReadSectorWorkers) {
  // The budget API takes only mode and core count. A compile of this test
  // would fail if a later change added a sectorWorkers parameter without
  // updating the call sites below.
  auto const budget = logicalSectorPerformanceBudget(std::string_view{"dynamic"}, std::size_t{64});
  EXPECT_EQ(budget.regionPassDeadlineMilliseconds, 8u);
  EXPECT_EQ(budget.computeLeases, 8u);
}

TEST(LogicalSectorPerformanceBudgetTest, ReservationLeavesACoreAndDoesNotCopyAForeignCeiling) {
  EXPECT_EQ(logicalSectorInFlightCeiling(1), 1u);
  EXPECT_EQ(logicalSectorInFlightCeiling(4), 3u);
  EXPECT_EQ(logicalSectorInFlightCeiling(8), 7u);
  EXPECT_EQ(logicalSectorPerformanceBudget("adaptive", 4).computeLeases, 3u);
  EXPECT_EQ(logicalSectorPerformanceBudget("adaptive", 8).computeLeases, 7u);
  EXPECT_EQ(logicalSectorPerformanceBudget("adaptive", 64).computeLeases, 8u);
  EXPECT_EQ(logicalSectorGenerationWorkerCount(0, "legacy", 4), 0u);
  EXPECT_EQ(logicalSectorGenerationWorkerCount(0, "adaptive", 4), 3u);
  EXPECT_EQ(logicalSectorGenerationWorkerCount(32, "adaptive", 4), 3u);
  EXPECT_EQ(logicalSectorGenerationWorkerCount(0, "aggressive", 64), 32u);
  EXPECT_EQ(logicalSectorGenerationWorkerCount(8, "legacy", 64), 8u);
}

TEST(LogicalSectorPerformanceBudgetTest, PlayerSectorAndMovementPassAheadOfTheEdge) {
  SectorPlayerFocus player;
  player.x = 16.0f;
  player.y = 16.0f;
  player.vx = 4.0f;
  player.vy = 0.0f;
  // Sector (0,0) is under the player. (1,0) is ahead. (-1,0) is behind at the
  // same distance. (3,0) is the edge. Centers use the 32-tile sector.
  auto under = sectorQueueScore(16.0f, 16.0f, &player, 1);
  auto ahead = sectorQueueScore(48.0f, 16.0f, &player, 1);
  auto behind = sectorQueueScore(-16.0f, 16.0f, &player, 1);
  auto edge = sectorQueueScore(112.0f, 16.0f, &player, 1);
  EXPECT_TRUE(sectorServesPlayerFirst(under, ahead));
  EXPECT_TRUE(sectorServesPlayerFirst(ahead, behind));
  EXPECT_TRUE(sectorServesPlayerFirst(ahead, edge));
  EXPECT_TRUE(sectorServesPlayerFirst(behind, edge));
  EXPECT_FALSE(sectorServesPlayerFirst(edge, under));
}
