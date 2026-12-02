#include "gtest/gtest.h"

#include "StarWorldGenerationResourceGovernor.hpp"
#include "StarWorldGenerationHardwareSelection.hpp"
#include "StarWorldGenerationExecutionProfile.hpp"

using namespace Star;

TEST(WorldGenerationResourceGovernorTest, BalancedCapsStartsToOneWhenFrontierExists) {
  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::Balanced);
  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 8;
  obs.mailboxDepth = 0;
  auto budget = governor.suggest(obs);
  EXPECT_EQ(1u, budget.maxStarts);
  EXPECT_EQ(16u, budget.maxDrainMessages);
}

TEST(WorldGenerationResourceGovernorTest, HighThroughputRaisesStartsAndPrefersDrain) {
  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::HighThroughput);
  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 10;
  obs.mailboxDepth = 3;
  auto budget = governor.suggest(obs);
  EXPECT_EQ(4u, budget.maxStarts);
  EXPECT_EQ(3u, budget.maxDrainMessages);
}

TEST(WorldGenerationResourceGovernorTest, OverrunAndRetentionShrinkStarts) {
  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::HighThroughput);
  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 10;
  obs.lastPassTicksSpent = 50;
  obs.targetPassTicks = 10;
  auto overrun = governor.suggest(obs);
  EXPECT_EQ(1u, overrun.maxStarts);

  obs.lastPassTicksSpent = 0;
  obs.targetPassTicks = 0;
  obs.retainedProducts = 40;
  auto retained = governor.suggest(obs);
  EXPECT_EQ(1u, retained.maxStarts);
}

TEST(WorldGenerationResourceGovernorTest, EmptyFrontierYieldsZeroStarts) {
  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::HighThroughput);
  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 0;
  auto budget = governor.suggest(obs);
  EXPECT_EQ(0u, budget.maxStarts);
}

// --- H5 scale governor advice (merged) ---

namespace {
WorldGenerationHardwareSelection cpuDeadline() {
  return {WorldGenerationHardwareRoutingBackend::Cpu,
      WorldGenerationHardwareSelectionReason::DeadlinePrefersCpu, 8};
}
WorldGenerationHardwareSelection gpuChoice() {
  return {WorldGenerationHardwareRoutingBackend::Gpu,
      WorldGenerationHardwareSelectionReason::LowerDeliveryCost, 4};
}
}

TEST(WorldGenerationResourceGovernorTest, DrainsUnderMemoryOrRenderPressure) {
  auto binding = bindWorldGenerationExecutionProfile("aggressive");
  WorldGenerationGovernorObservation observation;
  observation.demand = WorldGenerationGovernorDemand::Visible;
  observation.memoryPressure = true;
  auto advice = adviseWorldGenerationResources(binding, observation, cpuDeadline());
  EXPECT_EQ(advice.action, WorldGenerationGovernorAction::DrainWorkers);
  EXPECT_FALSE(advice.allowsGrowth);
}

TEST(WorldGenerationResourceGovernorTest, GrowsOnlyForThroughputProfilesWithVisibleLag) {
  auto aggressive = bindWorldGenerationExecutionProfile("aggressive");
  WorldGenerationGovernorObservation observation;
  observation.demand = WorldGenerationGovernorDemand::Visible;
  observation.observedDeliveryMs = 20;
  observation.targetDeliveryMs = 10;
  auto grow = adviseWorldGenerationResources(aggressive, observation, cpuDeadline());
  EXPECT_EQ(grow.action, WorldGenerationGovernorAction::PreferCpuBackend);

  // Deadline preference wins over growth when hardware already forced CPU.
  observation.renderPressure = false;
  observation.memoryPressure = false;
  WorldGenerationHardwareSelection plainCpu{WorldGenerationHardwareRoutingBackend::Cpu,
      WorldGenerationHardwareSelectionReason::LowerDeliveryCost, 12};
  auto lagGrow = adviseWorldGenerationResources(aggressive, observation, plainCpu);
  EXPECT_EQ(lagGrow.action, WorldGenerationGovernorAction::GrowConcurrency);

  auto legacy = bindWorldGenerationExecutionProfile("legacy");
  auto hold = adviseWorldGenerationResources(legacy, observation, plainCpu);
  EXPECT_EQ(hold.action, WorldGenerationGovernorAction::Hold);
}

TEST(WorldGenerationResourceGovernorTest, PrefersGpuWhenHardwareSelectionDoes) {
  auto binding = bindWorldGenerationExecutionProfile("dynamic");
  WorldGenerationGovernorObservation observation;
  observation.demand = WorldGenerationGovernorDemand::Speculative;
  auto advice = adviseWorldGenerationResources(binding, observation, gpuChoice());
  EXPECT_EQ(advice.action, WorldGenerationGovernorAction::PreferGpuBackend);
  EXPECT_EQ(advice.preferredBackend, WorldGenerationHardwareRoutingBackend::Gpu);
}

TEST(WorldGenerationResourceGovernorTest, DynamicAndContentionSuggestPark) {
  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::Dynamic);
  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 10;
  obs.dynamicBias = 100;
  obs.renderBusyUnits = 5;
  obs.gpuBusyUnits = 0;
  obs.activeWorkers = 8;
  auto detailed = governor.suggestDetailed(obs);
  EXPECT_LE(detailed.budget.maxStarts, 2u);
  EXPECT_GT(detailed.parkWorkers, 0u);
}

TEST(WorldGenerationResourceGovernorTest, ManualHonorsHardCaps) {
  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::Manual);
  WorldGenerationResourceObservation obs;
  obs.manualMaxStarts = 3;
  obs.manualMaxDrain = 9;
  obs.mailboxDepth = 2;
  obs.activeWorkers = 5;
  auto detailed = governor.suggestDetailed(obs);
  EXPECT_EQ(3u, detailed.budget.maxStarts);
  EXPECT_EQ(9u, detailed.budget.maxDrainMessages);
  EXPECT_EQ(2u, detailed.parkWorkers);
  EXPECT_TRUE(detailed.preferDrain);
}

