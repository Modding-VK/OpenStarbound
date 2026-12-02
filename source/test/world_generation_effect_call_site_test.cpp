#include "StarWorldGenerationBaseTiles.hpp"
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

TEST(WorldGenerationEffectCallSiteTest, BaseTilesApplyCallSiteClassifiesProducerPath) {
  EXPECT_EQ(worldGenerationEffectCallSiteDecide("base-tiles-apply", WorldGenerationEffectExecutionRole::Worker),
      WorldGenerationEffectBoundaryDecision::Allow);
  int ran = 0;
  auto applied = worldGenerationEffectCallSite("base-tiles-apply", WorldGenerationEffectExecutionRole::Worker, [&] {
    ++ran;
    return true;
  });
  ASSERT_TRUE(applied);
  EXPECT_TRUE(*applied);
  EXPECT_EQ(1, ran);
}

TEST(WorldGenerationEffectCallSiteTest, BaseTilesIdentityTicketOwnerAllowsWorkerRefuses) {
  WorldGenerationBaseTilesIdentity ticket;
  ticket.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  ticket.tileRevision = 5;
  ticket.templateRevision = 1;
  ticket.worldSize = {128, 128};
  ticket.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));
  ASSERT_TRUE(ticket.valid());
  auto owner = worldGenerationValidateBaseTilesIdentityTicket(ticket, WorldGenerationEffectExecutionRole::Owner);
  ASSERT_TRUE(owner);
  EXPECT_TRUE(*owner);
  auto worker = worldGenerationValidateBaseTilesIdentityTicket(ticket, WorldGenerationEffectExecutionRole::Worker);
  EXPECT_TRUE(worker.isNothing());
  EXPECT_EQ(worldGenerationEffectCallSiteDecide("base-tiles-identity-ticket",
                WorldGenerationEffectExecutionRole::Worker),
      WorldGenerationEffectBoundaryDecision::RefuseWorkerOwnerThread);
}
