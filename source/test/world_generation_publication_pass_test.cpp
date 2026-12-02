#include "StarWorldGenerationPublicationPass.hpp"

#include "gtest/gtest.h"

using namespace Star;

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
  blueprint.identity.assetKey = "dungeons/wt04/map.json";
  blueprint.identity.assetGeneration = 2;
  WorldGenerationTmxStaticLayer layer;
  layer.name = "front";
  layer.width = 1;
  layer.height = 1;
  layer.gids = {1u};
  blueprint.layers = {layer};
  auto staticProduct = WorldGenerationTmxStaticProduct::tryBuild(std::move(blueprint));
  EXPECT_TRUE(staticProduct.has_value());

  WorldGenerationTmxBindingPlanIdentity bindingId;
  bindingId.staticIdentity = staticProduct->identity();
  bindingId.bindingSeed = 11;
  auto binding = WorldGenerationTmxBindingPlan::tryPlan(bindingId, *staticProduct, {});
  EXPECT_TRUE(binding.has_value());

  WorldGenerationStructureCommandPlanIdentity identity;
  identity.bindingIdentity = binding->identity();
  identity.structureEpoch = 4;

  HashMap<Vec2U, uint64_t> revisions;
  for (auto const& draft : drafts) {
    if (auto region = partition().regionForPosition(draft.position))
      revisions[*region] = 1;
  }
  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, *binding, drafts, {128, 128}, partition(), revisions);
  EXPECT_TRUE(plan.has_value());
  return {std::move(*plan), std::move(revisions)};
}

// MD-05 install sink mirror (vivo) · DenseUint32 OFF · ¬live WorldServer publish.
struct FakeInstallObserver : BatchStagingInstallObserver {
  uint32_t batchAppliedOps = 0;
  uint32_t commitOps = 0;
  uint32_t discardOps = 0;
  uint32_t livePublishOps = 0;

  void onBatchApplied(uint64_t, size_t) override { ++batchAppliedOps; }
  void onCommitAccepted() override { ++commitOps; }
  void onDiscard() override { ++discardOps; }
};
}

TEST(WorldGenerationPublicationPassTest, BudgetExhaustsBeforeCompletion) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 1, 0, "a"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {2, 1}, {}, {}, {}, 2, 0, "b"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {3, 1}, {}, {}, {}, 3, 0, "c"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 32});
  ASSERT_TRUE(pass.has_value());
  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_EQ(1u, pass->stats().batchesApplied);
}

TEST(WorldGenerationPublicationPassTest, CompletesAndConfirmsDeferredDirtyWithoutPublish) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetBackgroundMaterial, {4, 4}, {}, {}, {}, 7, 0, "bg"},
      {WorldGenerationStructureCommandKind::PlaceObject, {5, 4}, {}, {}, {{5, 4}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  ASSERT_TRUE(staging.has_value());
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {4, 64});
  ASSERT_TRUE(pass.has_value());
  EXPECT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_TRUE(pass->frontierConfirmed());
  EXPECT_TRUE(pass->deferredDirty().collisionDirty.contains(Vec2I(4, 4)));
  EXPECT_TRUE(pass->deferredDirty().notificationCells.contains(Vec2I(5, 4)));
  EXPECT_TRUE(pass->staging().committed());
}

TEST(WorldGenerationPublicationPassTest, StaleIdentityDiscardsBeforeEffects) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::MarkTerrain, {6, 6}, {}, {{6, 6}}, {}, 0, 0, "mark"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {2, 8});
  ASSERT_TRUE(pass.has_value());
  auto live = bundle.plan.identity();
  live.structureEpoch = 99;
  EXPECT_EQ(WorldGenerationPublicationPassExit::StaleDiscarded,
      pass->run(live, bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->active());
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->frontierConfirmed());
}

TEST(WorldGenerationPublicationPassTest, StaleRevisionAfterStagingDiscardsFrontier) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SpawnNpc, {8, 8}, {}, {}, {{8, 8}}, 0, 0, "npc"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {2, 8});
  ASSERT_TRUE(pass.has_value());
  auto region = partition().regionForPosition({8, 8});
  ASSERT_TRUE(region.isValid());
  bundle.revisions[*region] = 50;
  EXPECT_EQ(WorldGenerationPublicationPassExit::StaleDiscarded,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_TRUE(pass->deferredDirty().empty());
}

TEST(WorldGenerationPublicationPassTest, MultiPassBudgetEventuallyCompletes) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetLiquid, {1, 2}, {}, {}, {}, 3, 0, "a"},
      {WorldGenerationStructureCommandKind::SetLiquid, {2, 2}, {}, {}, {}, 4, 0, "b"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 8});
  ASSERT_TRUE(pass.has_value());
  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_TRUE(pass->frontierConfirmed());
  EXPECT_EQ(2u, pass->stats().batchesApplied);
}

// =============================================================================
// A2-MD-06 MD06-PASS-BUDGET · +4 vivo · DenseUint32 OFF · ¬regional/WorldServer
// FILE_SET: PublicationPass.hpp ∧ this cpp ∧ CMake FOREACH PassTest (OT-209)
// =============================================================================

// V1 MDV6-3 — multi-batch > budget · Fake livePublishOps==0 · BudgetExhausted
TEST(WorldGenerationPublicationPassTest, PassBudgetStopsBeforeLiveLeak) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 1, 0, "a"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {2, 1}, {}, {}, {}, 2, 0, "b"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {3, 1}, {}, {}, {}, 3, 0, "c"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());
  ASSERT_GT(staging->batches().size(), 1u);

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 32});
  ASSERT_TRUE(pass.has_value());

  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->staging().committed());
  EXPECT_FALSE(pass->staging().complete());
  EXPECT_EQ(1u, pass->stats().batchesApplied);
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(0u, observer.commitOps);
  EXPECT_GE(observer.batchAppliedOps, 1u);
}

// V2 MDV6-4 — Complete · deferredDirty only after confirmFrontier · ¬live publish
TEST(WorldGenerationPublicationPassTest, ConfirmedFrontierFlushesDeferredDirty) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetBackgroundMaterial, {4, 4}, {}, {}, {}, 7, 0, "bg"},
      {WorldGenerationStructureCommandKind::PlaceObject, {5, 4}, {}, {}, {{5, 4}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  // Pre-confirm: dirty must stay empty (Pass inactive until run confirms frontier).
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {4, 64});
  ASSERT_TRUE(pass.has_value());
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->frontierConfirmed());

  EXPECT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_TRUE(pass->frontierConfirmed());
  EXPECT_FALSE(pass->deferredDirty().empty());
  EXPECT_TRUE(pass->deferredDirty().collisionDirty.contains(Vec2I(4, 4)));
  EXPECT_TRUE(pass->deferredDirty().notificationCells.contains(Vec2I(5, 4)));
  EXPECT_TRUE(pass->staging().committed());
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(1u, observer.commitOps);
}

// V3 MDV6-5 — stale epoch · discard before effects · ¬live leak
TEST(WorldGenerationPublicationPassTest, DiscardStaleBeforeEffects) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::MarkTerrain, {6, 6}, {}, {{6, 6}}, {}, 0, 0, "mark"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {2, 8});
  ASSERT_TRUE(pass.has_value());

  auto live = bundle.plan.identity();
  live.structureEpoch = 99;
  EXPECT_EQ(WorldGenerationPublicationPassExit::StaleDiscarded,
      pass->run(live, bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->active());
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_FALSE(pass->staging().committed());
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(0u, observer.commitOps);
  EXPECT_GE(observer.discardOps, 1u);
}

// V4 MDV6-2 — inactive Pass · Idle no-op · ¬commit · ¬live leak
TEST(WorldGenerationPublicationPassTest, IdleWhenNoPendingBatches) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetLiquid, {9, 9}, {}, {}, {}, 1, 0, "idle"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {2, 8});
  ASSERT_TRUE(pass.has_value());
  pass->discard();
  EXPECT_FALSE(pass->active());

  EXPECT_EQ(WorldGenerationPublicationPassExit::Idle,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_FALSE(pass->staging().committed());
  EXPECT_EQ(0u, pass->stats().batchesApplied);
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(0u, observer.commitOps);
}

// =============================================================================
// A2-MD-06 MD06-COMPACT-PHASE-INDEX · +3 vivo · DenseUint32 OFF · ¬regional
// Parallel tip stacked on PASS-BUDGET · independent of lote absorb
// =============================================================================

TEST(WorldGenerationPublicationPassTest, CompactPhaseIndexMonotonicAcrossBudgetPasses) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetLiquid, {1, 2}, {}, {}, {}, 3, 0, "a"},
      {WorldGenerationStructureCommandKind::SetLiquid, {2, 2}, {}, {}, {}, 4, 0, "b"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 8});
  ASSERT_TRUE(pass.has_value());
  EXPECT_EQ(0u, pass->stats().phaseIndex);

  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  auto const afterExhaust = pass->stats().phaseIndex;
  EXPECT_GE(afterExhaust, 1u);
  EXPECT_EQ(0u, observer.livePublishOps);

  EXPECT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_GE(pass->stats().phaseIndex, afterExhaust);
  EXPECT_EQ(pass->stats().phaseIndex, pass->stats().batchesApplied);
  EXPECT_EQ(0u, observer.livePublishOps);
}

TEST(WorldGenerationPublicationPassTest, CompactPhaseIndexStableAfterConfirmFrontier) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetBackgroundMaterial, {4, 4}, {}, {}, {}, 7, 0, "bg"},
      {WorldGenerationStructureCommandKind::PlaceObject, {5, 4}, {}, {}, {{5, 4}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {4, 64});
  ASSERT_TRUE(pass.has_value());

  EXPECT_EQ(WorldGenerationPublicationPassExit::Complete,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_TRUE(pass->frontierConfirmed());
  auto const confirmedIndex = pass->stats().phaseIndex;
  EXPECT_GE(confirmedIndex, 1u);
  EXPECT_EQ(confirmedIndex, pass->stats().batchesApplied);
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(confirmedIndex, pass->stats().phaseIndex);
}

TEST(WorldGenerationPublicationPassTest, CompactPhaseIndexClearsOnStaleDiscard) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 1, 0, "a"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {2, 1}, {}, {}, {}, 2, 0, "b"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 32});
  ASSERT_TRUE(pass.has_value());

  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_GE(pass->stats().phaseIndex, 1u);

  auto live = bundle.plan.identity();
  live.structureEpoch = 77;
  EXPECT_EQ(WorldGenerationPublicationPassExit::StaleDiscarded,
      pass->run(live, bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->active());
  EXPECT_EQ(0u, pass->stats().phaseIndex);
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_EQ(0u, observer.livePublishOps);
}

// =============================================================================
// A2-MD-06 MD06-SYNC-CMD-CONTRACT · +3 vivo · DenseUint32 OFF · ¬regional
// Parallel tip stacked on COMPACT (#126) · independent of lote absorb
// =============================================================================

// Y1 sync-id — identity drift on run → StaleDiscarded · ¬live leak
TEST(WorldGenerationPublicationPassTest, SyncCmdContractRejectsIdentityDriftOnRun) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::MarkTerrain, {6, 6}, {}, {{6, 6}}, {}, 0, 0, "mark"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {2, 8});
  ASSERT_TRUE(pass.has_value());
  EXPECT_TRUE(pass->syncCmdContractHolds(bundle.plan.identity(), bundle.plan));

  auto live = bundle.plan.identity();
  live.structureEpoch = 99;
  EXPECT_FALSE(pass->syncCmdContractHolds(live, bundle.plan));
  EXPECT_EQ(WorldGenerationPublicationPassExit::StaleDiscarded,
      pass->run(live, bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->active());
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(0u, observer.commitOps);
  EXPECT_GE(observer.discardOps, 1u);
}

// Y2 sync-rev — revision drift after partial budget → stale at tryCommit · ¬Complete leak
// Two batches @ maxBatches=1: first run BudgetExhausted; second run finishes remaining
// batch and hits tryCommit, which rejects the bumped live revision.
TEST(WorldGenerationPublicationPassTest, SyncCmdContractRejectsRevisionDriftAfterPartialBudget) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 1, 0, "a"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {2, 1}, {}, {}, {}, 2, 0, "b"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());
  ASSERT_EQ(2u, staging->batches().size());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {1, 32});
  ASSERT_TRUE(pass.has_value());

  EXPECT_EQ(WorldGenerationPublicationPassExit::BudgetExhausted,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_EQ(0u, observer.livePublishOps);

  auto region = partition().regionForPosition({1, 1});
  ASSERT_TRUE(region.isValid());
  bundle.revisions[*region] = 50;

  EXPECT_EQ(WorldGenerationPublicationPassExit::StaleDiscarded,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->active());
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->staging().committed());
  EXPECT_NE(WorldGenerationPublicationPassExit::Complete, pass->stats().lastExit);
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(0u, observer.commitOps);
}

// Y3 sync-idle — discarded Pass · Idle · ¬commit · ¬live leak
TEST(WorldGenerationPublicationPassTest, SyncCmdContractIdleWhenPlanInactive) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetLiquid, {9, 9}, {}, {}, {}, 1, 0, "idle"}};
  auto bundle = makePlan(drafts);
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(staging.has_value());

  FakeInstallObserver observer;
  staging->setInstallObserver(&observer);

  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {2, 8});
  ASSERT_TRUE(pass.has_value());
  pass->discard();
  EXPECT_FALSE(pass->active());
  EXPECT_FALSE(pass->syncCmdContractHolds(bundle.plan.identity(), bundle.plan));

  EXPECT_EQ(WorldGenerationPublicationPassExit::Idle,
      pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan));
  EXPECT_TRUE(pass->deferredDirty().empty());
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_FALSE(pass->staging().committed());
  EXPECT_EQ(0u, pass->stats().batchesApplied);
  EXPECT_EQ(0u, observer.livePublishOps);
  EXPECT_EQ(0u, observer.commitOps);
}
