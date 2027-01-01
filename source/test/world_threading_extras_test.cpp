#include <gtest/gtest.h>

#include "StarWorldThreadingExtras.hpp"

using namespace Star;

TEST(WorldThreadingExtrasTest, MultiValueWritesKeepSiblingKeys) {
  JsonObject threading{{"keepMe", true}, {"performanceMode", "legacy"}, {"sectorWorkers", 0}};

  threading = worldThreadingSetPerformanceMode(threading, "aggressive");
  threading = worldThreadingSetSectorWorkers(threading, 4);
  threading = worldThreadingSetRegionalSim(threading, "shadow");
  threading = worldThreadingSetNpcShadowWorkers(threading, 2);
  threading = worldThreadingSet(threading, "wiringAdmission", false);

  EXPECT_EQ(worldThreadingPerformanceMode(threading), "aggressive");
  EXPECT_EQ(worldThreadingSectorWorkers(threading), 4u);
  EXPECT_EQ(worldThreadingRegionalSim(threading), "shadow");
  EXPECT_EQ(worldThreadingNpcShadowWorkers(threading), 2u);
  EXPECT_FALSE(worldThreadingBool(threading, "wiringAdmission", true));
  EXPECT_TRUE(threading.value("keepMe").toBool());
}

TEST(WorldThreadingExtrasTest, ClampsAndCanonicalizesListedValues) {
  JsonObject threading;
  EXPECT_EQ(worldThreadingPerformanceMode(worldThreadingSetPerformanceMode(threading, "nope")), "legacy");
  EXPECT_EQ(worldThreadingSectorWorkers(worldThreadingSetSectorWorkers(threading, 99)), 32u);
  EXPECT_EQ(worldThreadingRegionalSim(worldThreadingSetRegionalSim(threading, "SHADOW")), "shadow");
  EXPECT_EQ(worldThreadingNpcShadowWorkers(worldThreadingSetNpcShadowWorkers(threading, 9)), 2u);
  EXPECT_EQ(worldThreadingPerformanceModeOptions().size(), 4u);
  EXPECT_EQ(worldThreadingSectorWorkerOptions().size(), 33u);
  EXPECT_EQ(worldThreadingRegionalSimOptions(), StringList({"off", "shadow", "on"}));
  EXPECT_EQ(worldThreadingNpcShadowWorkerOptions(), StringList({"0", "1", "2"}));
}

TEST(WorldThreadingExtrasTest, EnablingSectorThreadsUnmarksSectorWorkersAndStoresZero) {
  JsonObject threading{{"keepMe", true}, {"logicalWindowPreview", false}, {"sectorWorkers", 8}, {"performanceMode", "adaptive"}};

  threading = worldThreadingSetLogicalWindowPreview(threading, true);
  EXPECT_TRUE(worldThreadingLogicalWindowPreview(threading));
  EXPECT_EQ(worldThreadingSectorWorkers(threading), 0u);
  EXPECT_EQ(worldThreadingPerformanceMode(threading), "adaptive");
  EXPECT_TRUE(threading.value("keepMe").toBool());

  threading = worldThreadingSetSectorWorkers(threading, 6);
  EXPECT_EQ(worldThreadingSectorWorkers(threading), 0u);

  threading = worldThreadingSetLogicalWindowPreview(threading, false);
  EXPECT_FALSE(worldThreadingLogicalWindowPreview(threading));
  EXPECT_EQ(worldThreadingSectorWorkers(threading), 0u);

  threading = worldThreadingSetSectorWorkers(threading, 4);
  EXPECT_EQ(worldThreadingSectorWorkers(threading), 4u);
}

TEST(WorldThreadingExtrasTest, PreviewAlreadyOnWithWorkersStoredIsCorrectedToZero) {
  JsonObject threading{{"logicalWindowPreview", true}, {"sectorWorkers", 12}};
  threading = worldThreadingKeepSectorWorkersUnmarked(threading);
  EXPECT_TRUE(worldThreadingLogicalWindowPreview(threading));
  EXPECT_EQ(worldThreadingSectorWorkers(threading), 0u);
}

TEST(WorldThreadingExtrasTest, ResetRestoresPackagedDefaultsWithoutDenseUint32) {
  JsonObject threading{{"DenseUint32", true}, {"performanceMode", "dynamic"}, {"sectorWorkers", 8}};
  threading = worldThreadingResetExtrasDefaults(threading);
  EXPECT_EQ(worldThreadingPerformanceMode(threading), "legacy");
  EXPECT_EQ(worldThreadingSectorWorkers(threading), 0u);
  EXPECT_EQ(worldThreadingRegionalSim(threading), "on");
  EXPECT_TRUE(worldThreadingBool(threading, "wiringAdmission", false));
  EXPECT_FALSE(worldThreadingBool(threading, "regionShadow", true));
  EXPECT_EQ(worldThreadingNpcShadowWorkers(threading), 0u);
  EXPECT_TRUE(threading.value("DenseUint32").toBool());
}
