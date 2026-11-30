#include "StarWorldGenerationPublicationLiveShadow.hpp"
#include "StarWorldGenerationShadowUnload.hpp"

#include <cstring>

#include "gtest/gtest.h"

#include "StarMaybeCompatTest.hpp"

using namespace Star;

// Cloud-safe H3 m100 kernel gaps (claim100=false until CI PASS).
// Filter: WorldGenerationH3M100Test.*
// A7-H3-K1 draft (local): presence asserts → wgHasValue; unwrap -> unchanged.
// Hold push tip until tip-final + S2 absorb. DenseUint32 off.

namespace {
ByteArray bytes(char const* text) {
  return ByteArray(text, strlen(text));
}

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(Vec2U{128, 128}));
}

struct PlanBundle {
  WorldGenerationStructureCommandPlan plan;
  HashMap<Vec2U, uint64_t> revisions;
};

PlanBundle makePlan(List<WorldGenerationStructureCommandDraft> drafts,
    char const* assetKey = "dungeons/h3-m100/map.json") {
  WorldGenerationTmxStaticBlueprint blueprint;
  blueprint.identity.assetKey = assetKey;
  blueprint.identity.assetGeneration = 1;
  WorldGenerationTmxStaticLayer layer;
  layer.name = "front";
  layer.width = 1;
  layer.height = 1;
  layer.gids = {1u};
  blueprint.layers = {layer};
  auto staticProduct = WorldGenerationTmxStaticProduct::tryBuild(std::move(blueprint));
  EXPECT_TRUE(wgHasValue(staticProduct));

  WorldGenerationTmxBindingPlanIdentity bindingId;
  bindingId.staticIdentity = staticProduct->identity();
  bindingId.bindingSeed = 101;
  auto binding = WorldGenerationTmxBindingPlan::tryPlan(bindingId, *staticProduct, {});
  EXPECT_TRUE(wgHasValue(binding));

  WorldGenerationStructureCommandPlanIdentity identity;
  identity.bindingIdentity = binding->identity();
  identity.structureEpoch = 21;

  HashMap<Vec2U, uint64_t> revisions;
  for (auto const& draft : drafts) {
    if (auto region = partition().regionForPosition(draft.position))
      revisions[*region] = 1;
  }
  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, *binding, drafts, {128, 128}, partition(), revisions);
  EXPECT_TRUE(wgHasValue(plan));
  return {std::move(*plan), std::move(revisions)};
}

WorldGenerationPreparedProductIdentity sampleIdentity(Vec2I sector = {0, 0}) {
  return WorldGenerationPreparedProductIdentity{sector, 11, 12, 13};
}

std::optional<WorldGenerationPublicationPass> runPass(
    PlanBundle& bundle, WorldGenerationPublicationPassBudget budget) {
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  if (!staging)
    return std::nullopt;
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), budget);
  if (!pass)
    return std::nullopt;
  pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan);
  return pass;
}
}

// K04-A/B + T1/T3: four CPU-04 kernels dual-run → same publishToken, no write.
TEST(WorldGenerationH3M100Test, K04_CpuKernelsDualRunTokenStable) {
  WorldGenerationPublicationLiveShadowStage stages[] = {
      WorldGenerationPublicationLiveShadowStage::CaveLiquidPlan,
      WorldGenerationPublicationLiveShadowStage::FinalizePlan,
      WorldGenerationPublicationLiveShadowStage::FloraSpawnPlan,
      WorldGenerationPublicationLiveShadowStage::ReplaceBiomePlan};

  for (size_t i = 0; i < sizeof(stages) / sizeof(stages[0]); ++i) {
    WorldGenerationPublicationLiveShadowHarness a("h3-m100-k04-a");
    WorldGenerationPublicationLiveShadowHarness b("h3-m100-k04-b");
    auto identity = sampleIdentity({(int)i, 1});
    auto ra = a.publishStepDelta(3, identity, stages[i], 10 + i, 20 + i, 30 + i, 24 + i);
    auto rb = b.publishStepDelta(3, identity, stages[i], 10 + i, 20 + i, 30 + i, 24 + i);
    ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, ra.status);
    ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, rb.status);
    EXPECT_EQ(ra.intent.publishToken, rb.intent.publishToken);
    EXPECT_NE(0u, ra.intent.publishToken);
    EXPECT_EQ(ra.intent.payload.contentToken, rb.intent.payload.contentToken);
    EXPECT_EQ(ra.intent.payload.payloadBytes, rb.intent.payload.payloadBytes);
    EXPECT_FALSE(ra.writesWorldStorage);
    EXPECT_FALSE(rb.writesWorldStorage);
  }
}

// KMD-A/B + KWT-B: Complete yields collisionDirty + stable publishToken.
TEST(WorldGenerationH3M100Test, KMD_CompleteCollisionDirtyAndStableToken) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {4, 4}, {}, {}, {}, 7, 0, "fg"},
      {WorldGenerationStructureCommandKind::PlaceObject, {5, 4}, {}, {}, {{5, 4}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m100/complete.json");
  auto passA = runPass(bundle, {4, 64});
  auto passB = runPass(bundle, {4, 64});
  ASSERT_TRUE(wgHasValue(passA));
  ASSERT_TRUE(wgHasValue(passB));
  ASSERT_EQ(WorldGenerationPublicationPassExit::Complete, passA->stats().lastExit);
  ASSERT_EQ(WorldGenerationPublicationPassExit::Complete, passB->stats().lastExit);
  EXPECT_FALSE(passA->deferredDirty().collisionDirty.empty());
  EXPECT_GT(passA->stats().deferredDirtyCells, 0u);
  EXPECT_GT(passA->stats().batchesApplied, 0u);
  EXPECT_GT(passA->stats().commandsApplied, 0u);

  WorldGenerationPublicationLiveShadowHarness ha("h3-m100-kmd-a");
  WorldGenerationPublicationLiveShadowHarness hb("h3-m100-kmd-b");
  auto identity = sampleIdentity({0, 0});
  auto ra = ha.publishConfirmedPass(*passA, 4, identity,
      bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  auto rb = hb.publishConfirmedPass(*passB, 4, identity,
      bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, ra.status);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, rb.status);
  EXPECT_EQ(ra.intent.publishToken, rb.intent.publishToken);
  EXPECT_FALSE(ra.writesWorldStorage);
}

// KWT-A: BudgetExhausted → FrontierNotConfirmed; no journal.
TEST(WorldGenerationH3M100Test, KWT_BudgetExhaustedBlocksLiveShadow) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 1, 0, "a"},
      {WorldGenerationStructureCommandKind::SetBackgroundMaterial, {2, 1}, {}, {}, {}, 2, 0, "b"},
      {WorldGenerationStructureCommandKind::MarkTerrain, {3, 1}, {}, {{3, 1}}, {}, 0, 0, "c"},
      {WorldGenerationStructureCommandKind::PlaceObject, {4, 1}, {}, {}, {{4, 1}}, 1, 0, "d"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m100/budget.json");
  // Tiny budget forces BudgetExhausted before staging complete.
  auto pass = runPass(bundle, {1, 1});
  ASSERT_TRUE(wgHasValue(pass));
  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted, pass->stats().lastExit);
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_TRUE(pass->deferredDirty().empty());

  WorldGenerationPublicationLiveShadowHarness harness("h3-m100-kwt");
  auto result = harness.publishConfirmedPass(*pass, 5, sampleIdentity({2, 2}),
      bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed, result.status);
  EXPECT_EQ(0u, harness.appliedCount());
  EXPECT_FALSE(result.writesWorldStorage);
}

// KIO-A/C: full shadow adopt pipeline + LiveDeferred still refused.
TEST(WorldGenerationH3M100Test, KIO_AdoptPipelineThenLegacyAndLiveDeferredRefused) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {8, 8}, {}, {}, {}, 3, 0, "pipe"},
      {WorldGenerationStructureCommandKind::PlaceObject, {9, 8}, {}, {}, {{9, 8}}, 1, 0, "pobj"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m100/pipeline.json");
  auto pass = runPass(bundle, {4, 64});
  ASSERT_TRUE(wgHasValue(pass));
  ASSERT_EQ(WorldGenerationPublicationPassExit::Complete, pass->stats().lastExit);

  WorldGenerationPublicationLiveShadowHarness live("h3-m100-kio-live");
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      live.publishConfirmedPass(*pass, 9, sampleIdentity({0, 0}),
          bundle.plan.identity().structureEpoch,
          bundle.plan.identity().bindingIdentity.bindingSeed)
          .status);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      live.deliverIoAfterShadow(*pass, {0, 0}, 4, bytes("m100-tiles")));
  EXPECT_TRUE(live.integration().unitCommitted());
  EXPECT_TRUE(live.integration().packets().sectorActive({0, 0}));

  WorldGenerationShadowUnloadHarness unload("h3-m100-kio-ul");
  WorldGenerationShadowDbKey tiles{{0, 0}, String("Tiles")};
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.beginProduce(tiles));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok,
      unload.completePrivate(tiles, 1, bytes("tiles")));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.tryPublish(tiles));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.requestUnload({0, 0}));
  EXPECT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.drainDiscard(tiles));
  EXPECT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.switchToLegacyMode());
  auto deferred = live.refuseLiveDeferred(9, sampleIdentity({3, 3}), 0xbeef, 64);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::LiveRefused, deferred.status);
  EXPECT_FALSE(deferred.writesWorldStorage);
  EXPECT_GE(live.appliedCount(), 1u);
}

// KIO-B: discard journal for sector A leaves sector B intact.
TEST(WorldGenerationH3M100Test, KIO_DiscardSectorIsolatesSiblingJournal) {
  WorldGenerationPublicationLiveShadowHarness harness("h3-m100-kio-iso");
  auto idA = sampleIdentity({1, 0});
  auto idB = sampleIdentity({2, 0});
  auto a = harness.publishStepDelta(2, idA,
      WorldGenerationPublicationLiveShadowStage::CaveLiquidPlan, 1, 2, 3, 8);
  auto b = harness.publishStepDelta(2, idB,
      WorldGenerationPublicationLiveShadowStage::FloraSpawnPlan, 4, 5, 6, 8);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, a.status);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, b.status);
  EXPECT_EQ(2u, harness.appliedCount());
  EXPECT_EQ(1u, harness.bridge().discardJournalForSector(idA.sector));
  EXPECT_EQ(1u, harness.appliedCount());
  auto entryB = harness.bridge().journalEntry(b.intent.path);
  ASSERT_TRUE(entryB);
  EXPECT_TRUE(entryB->appliedShadow);
  EXPECT_FALSE(entryB->intent.writesWorldStorage);
  EXPECT_FALSE(harness.bridge().journalEntry(a.intent.path));
}
