#include "StarWorldGenerationPublicationLiveShadow.hpp"

#include "gtest/gtest.h"

#include "StarMaybeCompatTest.hpp"

using namespace Star;

// Cloud-safe H3 LiveDeferred AuthorizedSandbox consumer (FakeStorage only).
// Filter: WorldGenerationH3LiveDeferredSandboxTest.*
// A7-H3-K2: presence asserts → wgHasValue; unwrap -> unchanged.
// DenseUint32 off.

namespace {
WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(Vec2U{128, 128}));
}

struct PlanBundle {
  WorldGenerationStructureCommandPlan plan;
  HashMap<Vec2U, uint64_t> revisions;
};

PlanBundle makePlan(List<WorldGenerationStructureCommandDraft> drafts) {
  WorldGenerationTmxStaticBlueprint blueprint;
  blueprint.identity.assetKey = "dungeons/h3-livedeferred-sandbox/map.json";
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
  bindingId.bindingSeed = 41;
  auto binding = WorldGenerationTmxBindingPlan::tryPlan(bindingId, *staticProduct, {});
  EXPECT_TRUE(wgHasValue(binding));

  WorldGenerationStructureCommandPlanIdentity identity;
  identity.bindingIdentity = binding->identity();
  identity.structureEpoch = 17;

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

WorldGenerationPreparedProductIdentity sampleIdentity(Vec2I sector = {4, 5}) {
  return WorldGenerationPreparedProductIdentity{sector, 21, 22, 23};
}
}

TEST(WorldGenerationH3LiveDeferredSandboxTest, UnauthorizedStillRefused) {
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);
  WorldGenerationPublicationLiveShadowHarness live("h3-ld-unauth");
  auto refused = live.refuseLiveDeferred(3, sampleIdentity(), 0xabc, 48);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::LiveRefused, refused.status);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, refused.intent.outcome);
  EXPECT_FALSE(refused.intent.writesWorldStorage);
  EXPECT_FALSE(refused.writesWorldStorage);
  EXPECT_EQ(0u, live.fakeStorage().writes());
}

TEST(WorldGenerationH3LiveDeferredSandboxTest, AuthorizedSandboxToFakeStorage) {
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);
  WorldGenerationPublicationLiveShadowHarness live("h3-ld-auth");
  auto applied = live.publishAuthorizedLiveDeferred(9, sampleIdentity({1, 2}), 0xbeef, 64);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::AuthorizedSandboxApplied, applied.status);
  EXPECT_EQ(WorldGenerationLivePublishMode::LiveDeferred, applied.intent.mode);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox, applied.intent.outcome);
  EXPECT_TRUE(applied.intent.writesWorldStorage);
  EXPECT_TRUE(applied.intent.payload.installAuthorized);
  EXPECT_FALSE(applied.writesWorldStorage);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed, applied.fakeRecord.outcome);
  EXPECT_FALSE(applied.fakeRecord.writesWorldStorage);
  EXPECT_EQ(1u, live.fakeStorage().writes());
  EXPECT_EQ(1u, live.appliedCount());
}

TEST(WorldGenerationH3LiveDeferredSandboxTest, ShadowPathStillOkWithoutWrite) {
  WorldGenerationPublicationLiveShadowHarness live("h3-ld-shadow");
  auto identity = sampleIdentity({7, 8});
  auto shadow = live.publishStepDelta(2, identity,
      WorldGenerationPublicationLiveShadowStage::CaveLiquidPlan, 1, 2, 3, 16);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, shadow.status);
  EXPECT_FALSE(shadow.writesWorldStorage);
  EXPECT_FALSE(shadow.intent.writesWorldStorage);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedShadow, shadow.intent.outcome);
  EXPECT_EQ(0u, live.fakeStorage().writes());
}

TEST(WorldGenerationH3LiveDeferredSandboxTest, ConfirmedPassAuthorizedSandbox) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 2, 0, "a"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  ASSERT_TRUE(wgHasValue(staging));
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {4, 64});
  ASSERT_TRUE(wgHasValue(pass));
  ASSERT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  ASSERT_TRUE(pass->frontierConfirmed());

  WorldGenerationPublicationLiveShadowHarness live("h3-ld-pass");
  auto applied = live.publishConfirmedPassAuthorizedSandbox(
      *pass, 5, sampleIdentity({0, 1}), bundle.plan.identity().structureEpoch, 41);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::AuthorizedSandboxApplied, applied.status);
  EXPECT_TRUE(applied.intent.writesWorldStorage);
  EXPECT_FALSE(applied.writesWorldStorage);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed, applied.fakeRecord.outcome);
  EXPECT_FALSE(applied.fakeRecord.writesWorldStorage);
  EXPECT_EQ(1u, live.fakeStorage().writes());

  // Shadow confirmed pass still works independently on a fresh harness.
  WorldGenerationPublicationLiveShadowHarness shadow("h3-ld-pass-shadow");
  auto ok = shadow.publishConfirmedPass(
      *pass, 5, sampleIdentity({0, 1}), bundle.plan.identity().structureEpoch, 41);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, ok.status);
  EXPECT_FALSE(ok.writesWorldStorage);
}
