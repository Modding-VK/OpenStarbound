#include "StarWorldGenerationPublicationLiveShadow.hpp"

#include <cstring>

#include "gtest/gtest.h"

#include "StarMaybeCompatTest.hpp"

using namespace Star;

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

PlanBundle makePlan(List<WorldGenerationStructureCommandDraft> drafts) {
  WorldGenerationTmxStaticBlueprint blueprint;
  blueprint.identity.assetKey = "dungeons/h3-live-shadow/map.json";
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
  bindingId.bindingSeed = 99;
  auto binding = WorldGenerationTmxBindingPlan::tryPlan(bindingId, *staticProduct, {});
  EXPECT_TRUE(wgHasValue(binding));

  WorldGenerationStructureCommandPlanIdentity identity;
  identity.bindingIdentity = binding->identity();
  identity.structureEpoch = 11;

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
  return WorldGenerationPreparedProductIdentity{sector, 3, 4, 5};
}

// Mirror LiveShadow publishConfirmedPass mix (MD07-PASS-SHADOW-PHASE-TOKEN).
uint64_t expectedConfirmedPassWriteSetToken(
    WorldGenerationPublicationPass const& pass,
    uint64_t structureEpoch,
    uint64_t bindingSeed,
    bool includePhaseIndex) {
  uint64_t writeSetToken = 14695981039346656037ull;
  auto mix = [&](uint64_t v) {
    writeSetToken ^= v;
    writeSetToken *= 1099511628211ull;
  };
  mix(structureEpoch);
  mix(bindingSeed);
  mix(pass.stats().batchesApplied);
  mix(pass.stats().commandsApplied);
  mix(pass.stats().deferredDirtyCells);
  mix((uint64_t)pass.deferredDirty().collisionDirty.size());
  mix((uint64_t)pass.deferredDirty().notificationCells.size());
  if (includePhaseIndex)
    mix(pass.stats().phaseIndex);
  return writeSetToken ? writeSetToken : 1;
}

uint64_t expectedAuthorizedPassWriteSetToken(
    WorldGenerationPublicationPass const& pass,
    uint64_t structureEpoch,
    uint64_t bindingSeed,
    bool includePhaseIndex) {
  uint64_t writeSetToken = 14695981039346656037ull;
  auto mix = [&](uint64_t v) {
    writeSetToken ^= v;
    writeSetToken *= 1099511628211ull;
  };
  mix(structureEpoch);
  mix(bindingSeed);
  mix(pass.stats().batchesApplied);
  mix(pass.stats().commandsApplied);
  mix(pass.stats().deferredDirtyCells);
  if (includePhaseIndex)
    mix(pass.stats().phaseIndex);
  return writeSetToken ? writeSetToken : 1;
}
}

TEST(WorldGenerationPublicationLiveShadowTest, KernelStepDeltasApplyWithoutWorldStorage) {
  WorldGenerationPublicationLiveShadowHarness harness("h3-kernels");
  auto identity = sampleIdentity({2, 3});

  WorldGenerationPublicationLiveShadowStage stages[] = {
      WorldGenerationPublicationLiveShadowStage::CaveLiquidPlan,
      WorldGenerationPublicationLiveShadowStage::FinalizePlan,
      WorldGenerationPublicationLiveShadowStage::FloraSpawnPlan,
      WorldGenerationPublicationLiveShadowStage::ReplaceBiomePlan,
      WorldGenerationPublicationLiveShadowStage::TmxStaticProduct,
      WorldGenerationPublicationLiveShadowStage::TmxBindingPlan,
      WorldGenerationPublicationLiveShadowStage::StructureCommandPlan,
      WorldGenerationPublicationLiveShadowStage::StructureBatchStaging,
      WorldGenerationPublicationLiveShadowStage::ShadowIoUnit};

  for (size_t i = 0; i < sizeof(stages) / sizeof(stages[0]); ++i) {
    auto result = harness.publishStepDelta(
        7, identity, stages[i], 10 + i, 20 + i, 30 + i, 64 + i);
    EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, result.status);
    EXPECT_FALSE(result.writesWorldStorage);
    EXPECT_FALSE(result.intent.writesWorldStorage);
    EXPECT_EQ(WorldGenerationLivePublishMode::Shadow, result.intent.mode);
    EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedShadow, result.intent.outcome);
  }
  EXPECT_EQ(sizeof(stages) / sizeof(stages[0]), harness.appliedCount());
}

TEST(WorldGenerationPublicationLiveShadowTest, ConfirmedPassThenIoShadowUnit) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 3, 0, "a"},
      {WorldGenerationStructureCommandKind::PlaceObject, {2, 1}, {}, {}, {{2, 1}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  ASSERT_TRUE(wgHasValue(staging));
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {4, 64});
  ASSERT_TRUE(wgHasValue(pass));
  ASSERT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  ASSERT_TRUE(pass->frontierConfirmed());

  WorldGenerationPublicationLiveShadowHarness harness("h3-pass-io");
  auto identity = sampleIdentity({0, 0});
  auto published = harness.publishConfirmedPass(
      *pass, 5, identity, bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, published.status);
  EXPECT_FALSE(published.writesWorldStorage);
  EXPECT_EQ(1u, harness.appliedCount());

  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      harness.deliverIoAfterShadow(*pass, {0, 0}, 1, bytes("tiles-live-shadow")));
  EXPECT_TRUE(harness.integration().unitCommitted());
  EXPECT_NE(0u, harness.integration().lastInitialPacketId());
  EXPECT_TRUE(harness.integration().packets().sectorActive({0, 0}));
}

TEST(WorldGenerationPublicationLiveShadowTest, UnconfirmedPassRejected) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 1, 0, "a"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {2, 1}, {}, {}, {}, 2, 0, "b"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(wgHasValue(staging));
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 8});
  ASSERT_TRUE(wgHasValue(pass));
  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->frontierConfirmed());

  WorldGenerationPublicationLiveShadowHarness harness("h3-unconfirmed");
  auto result = harness.publishConfirmedPass(*pass, 1, sampleIdentity(), 1, 1);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed, result.status);
  EXPECT_FALSE(result.writesWorldStorage);
  EXPECT_EQ(0u, harness.appliedCount());
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed,
      harness.deliverIoAfterShadow(*pass, {0, 0}, 1, bytes("x")));
}

TEST(WorldGenerationPublicationLiveShadowTest, LiveDeferredRefusedWithoutWrite) {
  WorldGenerationPublicationLiveShadowHarness harness("h3-live-refused");
  auto result = harness.refuseLiveDeferred(3, sampleIdentity({4, 5}), 0xabc, 128);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::LiveRefused, result.status);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, result.intent.outcome);
  EXPECT_FALSE(result.writesWorldStorage);
  EXPECT_FALSE(result.intent.writesWorldStorage);
  EXPECT_EQ(0u, harness.appliedCount());
}

TEST(WorldGenerationPublicationLiveShadowTest, ConfirmedPassShadowTokenMixesPhaseIndex) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 3, 0, "a"},
      {WorldGenerationStructureCommandKind::PlaceObject, {2, 1}, {}, {}, {{2, 1}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  ASSERT_TRUE(wgHasValue(staging));
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {4, 64});
  ASSERT_TRUE(wgHasValue(pass));
  ASSERT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  ASSERT_TRUE(pass->frontierConfirmed());
  ASSERT_GE(pass->stats().phaseIndex, 1u);

  uint64_t structureEpoch = bundle.plan.identity().structureEpoch;
  uint64_t bindingSeed = bundle.plan.identity().bindingIdentity.bindingSeed;
  auto withPhase = expectedConfirmedPassWriteSetToken(*pass, structureEpoch, bindingSeed, true);
  auto withoutPhase = expectedConfirmedPassWriteSetToken(*pass, structureEpoch, bindingSeed, false);
  ASSERT_NE(withPhase, withoutPhase);

  WorldGenerationPublicationLiveShadowHarness harness("h3-md07-phase-token");
  auto published = harness.publishConfirmedPass(
      *pass, 5, sampleIdentity({0, 0}), structureEpoch, bindingSeed);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, published.status);
  EXPECT_FALSE(published.writesWorldStorage);
  auto product = harness.store().get(published.productId);
  ASSERT_TRUE(wgHasValue(product));
  ASSERT_TRUE(wgHasValue(product->stepDelta));
  EXPECT_EQ(withPhase, product->stepDelta->writeSetToken);
  EXPECT_NE(withoutPhase, product->stepDelta->writeSetToken);
}

TEST(WorldGenerationPublicationLiveShadowTest, ConfirmedPassAuthorizedSandboxMixesPhaseIndex) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 3, 0, "a"},
      {WorldGenerationStructureCommandKind::PlaceObject, {2, 1}, {}, {}, {{2, 1}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  ASSERT_TRUE(wgHasValue(staging));
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {4, 64});
  ASSERT_TRUE(wgHasValue(pass));
  ASSERT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  ASSERT_TRUE(pass->frontierConfirmed());
  ASSERT_GE(pass->stats().phaseIndex, 1u);

  uint64_t structureEpoch = bundle.plan.identity().structureEpoch;
  uint64_t bindingSeed = bundle.plan.identity().bindingIdentity.bindingSeed;
  auto withPhase = expectedAuthorizedPassWriteSetToken(*pass, structureEpoch, bindingSeed, true);
  auto withoutPhase = expectedAuthorizedPassWriteSetToken(*pass, structureEpoch, bindingSeed, false);
  ASSERT_NE(withPhase, withoutPhase);

  WorldGenerationPublicationLiveShadowHarness harness("h3-md07-phase-auth");
  auto published = harness.publishConfirmedPassAuthorizedSandbox(
      *pass, 5, sampleIdentity({1, 1}), structureEpoch, bindingSeed);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::AuthorizedSandboxApplied, published.status);
  EXPECT_FALSE(published.writesWorldStorage);
  auto product = harness.store().get(published.productId);
  ASSERT_TRUE(wgHasValue(product));
  ASSERT_TRUE(wgHasValue(product->stepDelta));
  EXPECT_EQ(withPhase, product->stepDelta->writeSetToken);
  EXPECT_NE(withoutPhase, product->stepDelta->writeSetToken);
}

TEST(WorldGenerationPublicationLiveShadowTest, UnconfirmedPassStillRejectsAfterPhaseIndexSurface) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 1, 0, "a"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {2, 1}, {}, {}, {}, 2, 0, "b"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(wgHasValue(staging));
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 8});
  ASSERT_TRUE(wgHasValue(pass));
  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_GE(pass->stats().phaseIndex, 1u);

  WorldGenerationPublicationLiveShadowHarness harness("h3-md07-unconfirmed-phase");
  auto result = harness.publishConfirmedPass(*pass, 1, sampleIdentity(), 1, 1);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed, result.status);
  EXPECT_FALSE(result.writesWorldStorage);
  EXPECT_EQ(0u, harness.appliedCount());

  auto auth = harness.publishConfirmedPassAuthorizedSandbox(
      *pass, 1, sampleIdentity({2, 2}), 1, 1);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed, auth.status);
  EXPECT_FALSE(auth.writesWorldStorage);
}
