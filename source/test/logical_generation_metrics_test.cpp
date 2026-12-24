#include "StarLogicalGenerationMetrics.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(LogicalGenerationMetricsTest, StaysOffUntilEnabledAndClearsOnDisable) {
  LogicalGenerationMetrics::setEnabled(false);
  EXPECT_FALSE(LogicalGenerationMetrics::enabled());
  LogicalGenerationMetrics::noteAdvanced();
  LogicalGenerationMetrics::noteCompleted();
  auto off = LogicalGenerationMetrics::takeSnapshot(1.0);
  EXPECT_FALSE(off.enabled);
  EXPECT_EQ(off.sectorsAdvanced, 0u);
  EXPECT_EQ(off.sectorsCompleted, 0u);

  LogicalGenerationMetrics::setEnabled(true);
  LogicalGenerationMetrics::setLogicalWindow(true);
  LogicalGenerationMetrics::noteLogicalThreads(3);
  LogicalGenerationMetrics::noteThreadQueue(2, 4, 5, 0.25);
  LogicalGenerationMetrics::noteQueue(8, 9, true, 10.0);
  LogicalGenerationMetrics::noteQueue(8, 9, true, 10.4);
  LogicalGenerationMetrics::beginGenerate();
  LogicalGenerationMetrics::beginGenerate();
  LogicalGenerationMetrics::noteStage(LogicalGenerationStage::BaseTiles, 0.02);
  LogicalGenerationMetrics::noteSectorCompute(0.02);
  LogicalGenerationMetrics::noteCommit(0.001);
  LogicalGenerationMetrics::noteNeighborBlocked(8, 9, 11.0);
  LogicalGenerationMetrics::noteNeighborReady(8, 9, 11.05);
  LogicalGenerationMetrics::noteAdvanced();
  LogicalGenerationMetrics::noteCompleted();
  LogicalGenerationMetrics::endGenerate();
  LogicalGenerationMetrics::endGenerate();

  auto sample = LogicalGenerationMetrics::takeSnapshot(2.0);
  EXPECT_TRUE(sample.enabled);
  EXPECT_TRUE(sample.logicalWindow);
  EXPECT_EQ(sample.logicalThreads, 3u);
  EXPECT_EQ(sample.peakGeneratingThreads, 2u);
  EXPECT_EQ(sample.maxQueueDepth, 5u);
  EXPECT_NEAR(sample.oldestQueueAgeMilliseconds, 400.0, 0.01);
  ASSERT_EQ(sample.threadQueues.size(), 1u);
  EXPECT_EQ(sample.threadQueues[0].regionX, 2u);
  EXPECT_EQ(sample.threadQueues[0].depth, 5u);
  EXPECT_NEAR(sample.threadQueues[0].oldestAgeMilliseconds, 250.0, 0.01);
  EXPECT_EQ(sample.sectorsAdvanced, 1u);
  EXPECT_EQ(sample.sectorsCompleted, 1u);
  EXPECT_NEAR(sample.completedPerSecond, 0.5, 0.0001);
  EXPECT_NEAR(sample.stageMilliseconds[0], 20.0, 0.01);
  EXPECT_EQ(sample.stageSamples[0], 1u);
  EXPECT_NEAR(sample.neighborWaitMilliseconds, 50.0, 0.01);
  EXPECT_EQ(sample.neighborWaitSamples, 1u);
  EXPECT_NEAR(sample.commitMilliseconds, 1.0, 0.01);
  EXPECT_EQ(sample.commitSamples, 1u);

  auto next = LogicalGenerationMetrics::takeSnapshot(1.0);
  EXPECT_EQ(next.sectorsCompleted, 0u);
  EXPECT_EQ(next.peakGeneratingThreads, 0u);
  ASSERT_EQ(next.threadQueues.size(), 1u);
  EXPECT_NEAR(LogicalGenerationMetrics::queuedSectorAge(8, 9, 10.4), 0.4, 0.0001);

  LogicalGenerationMetrics::setEnabled(false);
  EXPECT_FALSE(LogicalGenerationMetrics::enabled());
  EXPECT_EQ(LogicalGenerationMetrics::queuedSectorAge(8, 9, 12.0), 0.0);
}

TEST(LogicalGenerationMetricsTest, MapsGenerationLevelsToTheFourLiveStages) {
  EXPECT_EQ(logicalGenerationStageForLevel(0), LogicalGenerationStage::BaseTiles);
  EXPECT_EQ(logicalGenerationStageForLevel(1), LogicalGenerationStage::BaseTiles);
  EXPECT_EQ(logicalGenerationStageForLevel(2), LogicalGenerationStage::MicroDungeons);
  EXPECT_EQ(logicalGenerationStageForLevel(3), LogicalGenerationStage::CaveLiquid);
  EXPECT_EQ(logicalGenerationStageForLevel(4), LogicalGenerationStage::Finalize);
  EXPECT_EQ(logicalGenerationStageForLevel(5), LogicalGenerationStage::Finalize);
}
