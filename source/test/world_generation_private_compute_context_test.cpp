#include "gtest/gtest.h"

#include <type_traits>

#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationPrivateComputeContext.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

using namespace Star;

namespace {

WorldGenerationSelectorContextIdentity selectorIdentity(uint64_t revision, uint64_t epoch = 1) {
  WorldGenerationSelectorContextIdentity identity;
  identity.worldEpoch = epoch;
  identity.sequence = 1;
  identity.templateRevision = revision;
  identity.worldWidth = 128;
  identity.baseHeight = 16.f;
  identity.regionSeed = 42;
  return identity;
}

WorldGenerationBaseTilesIdentity baseTilesIdentity(uint64_t revision, uint64_t epoch = 1) {
  WorldGenerationBaseTilesIdentity identity;
  identity.task = {epoch, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  identity.tileRevision = 5;
  identity.templateRevision = revision;
  identity.worldSize = {128, 128};
  identity.tileRegion = RectI(0, 0, 32, 32);
  return identity;
}

}

static_assert(!std::is_copy_constructible<WorldGenerationPrivateComputeContext>::value,
    "Private compute context must not be copyable across workers");
static_assert(std::is_move_constructible<WorldGenerationPrivateComputeContext>::value,
    "Private compute context must support handoff");

TEST(WorldGenerationPrivateComputeContextTest, OpensWhenH0GatesPassWithoutLiveTemplate) {
  WorldGenerationMemoryLedger ledger;
  auto context = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(9), baseTilesIdentity(9), 9, 3, 3);
  ASSERT_TRUE(context.has_value());
  EXPECT_TRUE(context->active());
  EXPECT_TRUE(context->gates().allPassed());
  EXPECT_FALSE(context->reachesLiveTemplate());
  EXPECT_FALSE(context->reachesLiveWorldStorage());
  EXPECT_TRUE(context->canReuse(1, 9, 3));
  EXPECT_FALSE(context->canReuse(1, 9, 4));
}

TEST(WorldGenerationPrivateComputeContextTest, RefusesMisalignedOrStaleGates) {
  WorldGenerationMemoryLedger ledger;
  EXPECT_FALSE(WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(9), baseTilesIdentity(8), 9, 1, 1)
                   .has_value());
  EXPECT_FALSE(WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(9), baseTilesIdentity(9), 10, 1, 1)
                   .has_value());
  EXPECT_FALSE(WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(9), baseTilesIdentity(9), 9, 2, 1)
                   .has_value());
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationPrivateComputeContextTest, RevalidateDetectsHotReloadAndLoadModsClocks) {
  WorldGenerationMemoryLedger ledger;
  auto context = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(4), baseTilesIdentity(4), 4, 7, 7);
  ASSERT_TRUE(context.has_value());
  EXPECT_EQ(WorldGenerationPrivateComputeOutcome::Ready, context->revalidate(4, 7));
  EXPECT_EQ(WorldGenerationPrivateComputeOutcome::StaleRevision, context->revalidate(5, 7));
  EXPECT_EQ(WorldGenerationPrivateComputeOutcome::StaleAssetGeneration, context->revalidate(4, 8));
}

TEST(WorldGenerationPrivateComputeContextTest, HandoffPreparedNeverInstalls) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationPreparedSectorStore store;
  auto context = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(11), baseTilesIdentity(11), 11, 1, 1);
  ASSERT_TRUE(context.has_value());

  WorldGenerationPreparedProductIdentity productIdentity{{0, 0}, 11, 0, 0};
  auto id = context->handoffPrepared(store, productIdentity);
  ASSERT_TRUE(id);
  auto product = store.get(*id);
  ASSERT_TRUE(product);
  EXPECT_EQ(WorldGenerationPreparedProductKind::BaseTilesPrivate, product->kind);
  EXPECT_FALSE(product->canInstall());
  EXPECT_FALSE(product->mutatesPersistedLevel());

  auto handoff = store.probeHandoff(1, *id, productIdentity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::NotAuthorized, handoff.outcome);
  EXPECT_FALSE(handoff.writesWorldStorage);

  context->discard();
  EXPECT_FALSE(context->active());
  EXPECT_EQ(0u, ledger.snapshot().resources);
}
