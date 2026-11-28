#include "StarWorldGenerationEffectCallSite.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(WorldGenerationEffectCallSiteTest, AllowsRunsFunctorAndRefusalSkipsIt) {
  int ran = 0;
  auto allowed = worldGenerationEffectCallSite("composite-config-float-read",
      WorldGenerationEffectExecutionRole::Worker, [&] {
        ++ran;
        return 42;
      });
  ASSERT_TRUE(allowed);
  EXPECT_EQ(42, *allowed);
  EXPECT_EQ(1, ran);

  auto refused = worldGenerationEffectCallSite("composite-context-capture",
      WorldGenerationEffectExecutionRole::Worker, [&] {
        ++ran;
        return 7;
      });
  EXPECT_TRUE(refused.isNothing());
  EXPECT_EQ(1, ran);

  EXPECT_EQ(worldGenerationEffectCallSiteDecide("composite-context-capture",
                WorldGenerationEffectExecutionRole::Worker),
      WorldGenerationEffectBoundaryDecision::RefuseWorkerOwnerThread);
  EXPECT_EQ(worldGenerationEffectCallSiteDecide("composite-prepared-static-reconstruct",
                WorldGenerationEffectExecutionRole::Owner),
      WorldGenerationEffectBoundaryDecision::Allow);
}
