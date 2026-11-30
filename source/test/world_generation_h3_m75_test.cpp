#include "StarWorldGenerationPublicationLiveShadow.hpp"
#include "StarWorldGenerationShadowUnload.hpp"

#include <cstring>

#include "gtest/gtest.h"

#include "StarMaybeCompatTest.hpp"

using namespace Star;

// Cloud-safe H3 m75 gaps under proposed bar (claim75=false).
// Filter: WorldGenerationH3M75Test.*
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
    char const* assetKey = "dungeons/h3-m75/map.json") {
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
  bindingId.bindingSeed = 77;
  auto binding = WorldGenerationTmxBindingPlan::tryPlan(bindingId, *staticProduct, {});
  EXPECT_TRUE(wgHasValue(binding));

  WorldGenerationStructureCommandPlanIdentity identity;
  identity.bindingIdentity = binding->identity();
  identity.structureEpoch = 13;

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
  return WorldGenerationPreparedProductIdentity{sector, 8, 9, 10};
}

std::optional<WorldGenerationPublicationPass> completePass(
    PlanBundle& bundle, WorldGenerationPublicationPassBudget budget = {4, 64}) {
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 2);
  if (!staging)
    return std::nullopt;
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), budget);
  if (!pass)
    return std::nullopt;
  if (pass->run(bundle.plan.identity(), bundle.revisions, bundle.plan)
      != WorldGenerationPublicationPassExit::Complete)
    return std::nullopt;
  return pass;
}
}

// T1 + C04-A + MD-A: all stage codes apply Shadow without WorldStorage writes.
TEST(WorldGenerationH3M75Test, T1_AllStagesNeverWriteWorldStorage) {
  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-t1");
  auto identity = sampleIdentity({1, 2});
  WorldGenerationPublicationLiveShadowStage stages[] = {
      WorldGenerationPublicationLiveShadowStage::CaveLiquidPlan,
      WorldGenerationPublicationLiveShadowStage::FinalizePlan,
      WorldGenerationPublicationLiveShadowStage::FloraSpawnPlan,
      WorldGenerationPublicationLiveShadowStage::ReplaceBiomePlan,
      WorldGenerationPublicationLiveShadowStage::TmxStaticProduct,
      WorldGenerationPublicationLiveShadowStage::TmxBindingPlan,
      WorldGenerationPublicationLiveShadowStage::StructureCommandPlan,
      WorldGenerationPublicationLiveShadowStage::StructureBatchStaging,
      WorldGenerationPublicationLiveShadowStage::PublicationPass,
      WorldGenerationPublicationLiveShadowStage::ShadowIoUnit};

  for (size_t i = 0; i < sizeof(stages) / sizeof(stages[0]); ++i) {
    auto result = harness.publishStepDelta(
        11, identity, stages[i], 100 + i, 200 + i, 300 + i, 48 + i);
    ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, result.status);
    EXPECT_FALSE(result.writesWorldStorage);
    EXPECT_FALSE(result.intent.writesWorldStorage);
    EXPECT_EQ(WorldGenerationLivePublishMode::Shadow, result.intent.mode);
  }
  EXPECT_EQ(sizeof(stages) / sizeof(stages[0]), harness.appliedCount());
}

// C04-B: identical StepDelta inputs → identical publishToken.
TEST(WorldGenerationH3M75Test, C04B_StepDeltaPublishTokenDeterministic) {
  auto identity = sampleIdentity({3, 4});
  WorldGenerationPublicationLiveShadowHarness a("h3-m75-tok-a");
  WorldGenerationPublicationLiveShadowHarness b("h3-m75-tok-b");
  auto ra = a.publishStepDelta(5, identity,
      WorldGenerationPublicationLiveShadowStage::CaveLiquidPlan, 1, 2, 3, 16);
  auto rb = b.publishStepDelta(5, identity,
      WorldGenerationPublicationLiveShadowStage::CaveLiquidPlan, 1, 2, 3, 16);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, ra.status);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, rb.status);
  EXPECT_EQ(ra.intent.publishToken, rb.intent.publishToken);
  EXPECT_NE(0u, ra.intent.publishToken);
  EXPECT_FALSE(ra.writesWorldStorage);
  EXPECT_FALSE(rb.writesWorldStorage);
}

// C04-C + T3: stale identity fails prepare; journal untouched.
TEST(WorldGenerationH3M75Test, C04C_StaleIdentityDoesNotApply) {
  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-stale");
  auto identity = sampleIdentity({0, 1});
  auto product = WorldGenerationPreparedSectorStore::makeStepDelta(identity,
      WorldGenerationPreparedStepDeltaPayload{
          (uint8_t)WorldGenerationPublicationLiveShadowStage::FinalizePlan, 1, 2, 3, 8});
  auto id = harness.store().put(std::move(product));
  auto staged = harness.store().stageHandoff(9, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  WorldGenerationPreparedProductIdentity stale = identity;
  stale.templateRevision = 999;
  auto intent = harness.bridge().prepareFromStaged(harness.store(), staged.path, stale);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::StaleIdentity, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);
  EXPECT_FALSE(harness.bridge().applyShadow(intent));
  EXPECT_EQ(0u, harness.appliedCount());
}

// W04-A/B: confirmed pass applies; LiveDeferred refused.
TEST(WorldGenerationH3M75Test, W04_ConfirmedPassAndLiveDeferredRefuse) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 1}, {}, {}, {}, 2, 0, "a"},
      {WorldGenerationStructureCommandKind::PlaceObject, {2, 1}, {}, {}, {{2, 1}}, 1, 0, "o"}};
  auto bundle = makePlan(drafts);
  auto pass = completePass(bundle);
  ASSERT_TRUE(wgHasValue(pass));
  ASSERT_TRUE(pass->frontierConfirmed());
  EXPECT_FALSE(pass->deferredDirty().empty());

  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-w04");
  auto published = harness.publishConfirmedPass(*pass, 4, sampleIdentity({0, 0}),
      bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, published.status);
  EXPECT_FALSE(published.writesWorldStorage);
  EXPECT_EQ(1u, harness.appliedCount());

  auto refused = harness.refuseLiveDeferred(4, sampleIdentity({5, 5}), 0x55, 64);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::LiveRefused, refused.status);
  EXPECT_FALSE(refused.writesWorldStorage);
  EXPECT_EQ(1u, harness.appliedCount());
}

// W04-C: discard journal by sector; re-apply ok.
TEST(WorldGenerationH3M75Test, W04C_DiscardJournalForSectorAllowsReapply) {
  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-discard");
  auto identity = sampleIdentity({6, 7});
  auto first = harness.publishStepDelta(2, identity,
      WorldGenerationPublicationLiveShadowStage::StructureCommandPlan, 1, 1, 1, 4);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, first.status);
  EXPECT_EQ(1u, harness.appliedCount());
  EXPECT_EQ(1u, harness.bridge().discardJournalForSector(identity.sector));
  EXPECT_EQ(0u, harness.appliedCount());

  auto second = harness.publishStepDelta(2, identity,
      WorldGenerationPublicationLiveShadowStage::StructureCommandPlan, 1, 1, 1, 4);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, second.status);
  EXPECT_EQ(first.intent.publishToken, second.intent.publishToken);
  EXPECT_EQ(1u, harness.appliedCount());
  EXPECT_FALSE(second.writesWorldStorage);
}

// W04-D: forged writesWorldStorage=true never journals.
TEST(WorldGenerationH3M75Test, W04D_ForgedWriteFlagRejectedByApplyShadow) {
  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-forge");
  auto identity = sampleIdentity({8, 8});
  auto ok = harness.publishStepDelta(1, identity,
      WorldGenerationPublicationLiveShadowStage::TmxStaticProduct, 9, 9, 9, 9);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, ok.status);
  auto forged = ok.intent;
  forged.outcome = WorldGenerationLivePublishOutcome::Prepared;
  forged.writesWorldStorage = true;
  forged.mode = WorldGenerationLivePublishMode::Shadow;
  EXPECT_FALSE(harness.bridge().applyShadow(forged));
  // Original journal entry remains; forged must not replace it with a write.
  auto entry = harness.bridge().journalEntry(ok.intent.path);
  ASSERT_TRUE(entry);
  EXPECT_TRUE(entry->appliedShadow);
  EXPECT_FALSE(entry->intent.writesWorldStorage);
}

// MD-B: same completed plan → same PublicationPass writeSetToken (via publishToken).
TEST(WorldGenerationH3M75Test, MDB_ConfirmedPassTokenStableAcrossHarnesses) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetBackgroundMaterial, {3, 3}, {}, {}, {}, 4, 0, "bg"},
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {4, 3}, {}, {}, {}, 5, 0, "fg"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m75/stable.json");
  auto passA = completePass(bundle);
  auto passB = completePass(bundle);
  ASSERT_TRUE(wgHasValue(passA));
  ASSERT_TRUE(wgHasValue(passB));

  WorldGenerationPublicationLiveShadowHarness ha("h3-m75-stable-a");
  WorldGenerationPublicationLiveShadowHarness hb("h3-m75-stable-b");
  auto identity = sampleIdentity({0, 0});
  auto ra = ha.publishConfirmedPass(*passA, 6, identity,
      bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  auto rb = hb.publishConfirmedPass(*passB, 6, identity,
      bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, ra.status);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok, rb.status);
  EXPECT_EQ(ra.intent.publishToken, rb.intent.publishToken);
  EXPECT_FALSE(ra.writesWorldStorage);
}

// IO-A/B: deliver after shadow; refuse without journal.
TEST(WorldGenerationH3M75Test, IO_DeliverRequiresJournalThenSucceeds) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {1, 2}, {}, {}, {}, 1, 0, "x"},
      {WorldGenerationStructureCommandKind::PlaceObject, {2, 2}, {}, {}, {{2, 2}}, 1, 0, "y"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m75/io.json");
  auto pass = completePass(bundle);
  ASSERT_TRUE(wgHasValue(pass));

  WorldGenerationPublicationLiveShadowHarness empty("h3-m75-io-empty");
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::ApplyFailed,
      empty.deliverIoAfterShadow(*pass, {0, 0}, 1, bytes("no-journal")));
  EXPECT_FALSE(empty.integration().unitCommitted());

  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-io-ok");
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      harness.publishConfirmedPass(*pass, 7, sampleIdentity({0, 0}),
          bundle.plan.identity().structureEpoch,
          bundle.plan.identity().bindingIdentity.bindingSeed)
          .status);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      harness.deliverIoAfterShadow(*pass, {0, 0}, 2, bytes("tiles-m75")));
  EXPECT_TRUE(harness.integration().unitCommitted());
  EXPECT_TRUE(harness.integration().packets().sectorActive({0, 0}));
  // Journal still present and cloud-safe after IO unit.
  EXPECT_GE(harness.appliedCount(), 1u);
  EXPECT_GE(harness.bridge().journalCount(), 1u);
}

// T4 + IO-C: two worldIds isolated.
TEST(WorldGenerationH3M75Test, T4_TwoWorldIdsIsolatedPackets) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {5, 5}, {}, {}, {}, 8, 0, "iso"},
      {WorldGenerationStructureCommandKind::PlaceObject, {6, 5}, {}, {}, {{6, 5}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m75/iso.json");
  auto pass = completePass(bundle);
  ASSERT_TRUE(wgHasValue(pass));

  WorldGenerationPublicationLiveShadowHarness worldA("world-a");
  WorldGenerationPublicationLiveShadowHarness worldB("world-b");
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      worldA.publishConfirmedPass(*pass, 1, sampleIdentity({0, 0}),
          bundle.plan.identity().structureEpoch,
          bundle.plan.identity().bindingIdentity.bindingSeed)
          .status);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      worldA.deliverIoAfterShadow(*pass, {0, 0}, 1, bytes("a-tiles")));
  EXPECT_TRUE(worldA.integration().packets().sectorActive({0, 0}));
  EXPECT_FALSE(worldB.integration().packets().sectorActive({0, 0}));
  EXPECT_EQ(0u, worldB.appliedCount());
  EXPECT_FALSE(worldB.integration().unitCommitted());
}

// MD-D: stale identity on pass.run discards before dirty; no journal.
TEST(WorldGenerationH3M75Test, MDD_StalePassDiscardsBeforeJournal) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::MarkTerrain, {6, 6}, {}, {{6, 6}}, {}, 0, 0, "mark"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m75/stale-pass.json");
  auto staging = WorldGenerationStructureBatchStaging::tryOpen(bundle.plan, 1);
  ASSERT_TRUE(wgHasValue(staging));
  auto pass = WorldGenerationPublicationPass::tryOpen(std::move(*staging), {2, 8});
  ASSERT_TRUE(wgHasValue(pass));

  auto live = bundle.plan.identity();
  live.structureEpoch = 99;
  EXPECT_EQ(WorldGenerationPublicationPassExit::StaleDiscarded,
      pass->run(live, bundle.revisions, bundle.plan));
  EXPECT_FALSE(pass->frontierConfirmed());
  EXPECT_TRUE(pass->deferredDirty().empty());

  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-md-d");
  auto result = harness.publishConfirmedPass(*pass, 3, sampleIdentity({0, 0}),
      bundle.plan.identity().structureEpoch,
      bundle.plan.identity().bindingIdentity.bindingSeed);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed, result.status);
  EXPECT_FALSE(result.writesWorldStorage);
  EXPECT_EQ(0u, harness.appliedCount());
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed,
      harness.deliverIoAfterShadow(*pass, {0, 0}, 1, bytes("stale")));
}

// IO-D: partial checkpoint unit rejected → no packet delivery.
TEST(WorldGenerationH3M75Test, IOD_PartialCheckpointRejectsPacket) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {2, 2}, {}, {}, {}, 1, 0, "p"},
      {WorldGenerationStructureCommandKind::PlaceObject, {3, 2}, {}, {}, {{3, 2}}, 1, 0, "o"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m75/partial-cp.json");
  auto pass = completePass(bundle);
  ASSERT_TRUE(wgHasValue(pass));

  WorldGenerationPublicationLiveShadowHarness harness("h3-m75-io-d");
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      harness.publishConfirmedPass(*pass, 8, sampleIdentity({0, 0}),
          bundle.plan.identity().structureEpoch,
          bundle.plan.identity().bindingIdentity.bindingSeed)
          .status);
  ASSERT_EQ(WorldGenerationShadowIntegrationStatus::Ok,
      harness.integration().ingestPublicationFrontier(*pass, {0, 0}, 1, bytes("partial-tiles")));

  auto& cp = harness.integration().packets().checkpoint();
  WorldGenerationShadowDbKey tilesKey{{0, 0}, String("Tiles")};
  WorldGenerationShadowDbKey frontierKey{{0, 0}, String("Frontier")};
  List<WorldGenerationShadowDbKey> required = {tilesKey, frontierKey};
  ASSERT_EQ(WorldGenerationShadowCheckpointStatus::Ok, cp.beginIntention(1, required));
  ASSERT_EQ(WorldGenerationShadowCheckpointStatus::Ok,
      cp.put(tilesKey, 1, bytes("only-tiles")));
  EXPECT_EQ(WorldGenerationShadowCheckpointStatus::Rejected, cp.recover());
  EXPECT_FALSE(cp.hasIntention());
  EXPECT_EQ(0u, cp.confirmedStepEpoch());

  EXPECT_EQ(WorldGenerationShadowIntegrationStatus::NotCommitted,
      harness.integration().deliverInitialPacket());
  EXPECT_FALSE(harness.integration().unitCommitted());
  EXPECT_FALSE(harness.integration().packets().sectorActive({0, 0}));
  EXPECT_FALSE(
      harness.publishStepDelta(8, sampleIdentity({9, 9}),
          WorldGenerationPublicationLiveShadowStage::ShadowIoUnit, 0, 0, 0, 1)
          .writesWorldStorage);
}

// IO-E: after shadow packet, unload keepAlive/handoff blocked (IO-04 revalidated).
TEST(WorldGenerationH3M75Test, IOE_UnloadKeepAliveAndPartialHandoffBlocked) {
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetBackgroundMaterial, {4, 4}, {}, {}, {}, 7, 0, "bg"},
      {WorldGenerationStructureCommandKind::PlaceObject, {5, 4}, {}, {}, {{5, 4}}, 1, 0, "obj"}};
  auto bundle = makePlan(drafts, "dungeons/h3-m75/unload.json");
  auto pass = completePass(bundle);
  ASSERT_TRUE(wgHasValue(pass));

  WorldGenerationPublicationLiveShadowHarness live("h3-m75-io-e-live");
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      live.publishConfirmedPass(*pass, 9, sampleIdentity({0, 0}),
          bundle.plan.identity().structureEpoch,
          bundle.plan.identity().bindingIdentity.bindingSeed)
          .status);
  ASSERT_EQ(WorldGenerationPublicationLiveShadowStatus::Ok,
      live.deliverIoAfterShadow(*pass, {0, 0}, 3, bytes("post-packet")));
  EXPECT_TRUE(live.integration().packets().sectorActive({0, 0}));

  WorldGenerationShadowUnloadHarness unload("h3-m75-io-e-ul");
  WorldGenerationShadowDbKey tiles{{0, 0}, String("Tiles")};
  WorldGenerationShadowDbKey ents{{0, 0}, String("Entities")};
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.beginProduce(tiles));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.beginProduce(ents));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok,
      unload.completePrivate(tiles, 1, bytes("tiles")));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok,
      unload.completePrivate(ents, 1, bytes("ents")));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.tryPublish(tiles));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.markKeepAlive(ents));
  ASSERT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.requestUnload({0, 0}));
  EXPECT_EQ(WorldGenerationShadowUnloadStatus::Ok, unload.drainDiscard(tiles));
  EXPECT_EQ(WorldGenerationShadowUnloadStatus::KeepAliveProtected, unload.drainDiscard(ents));
  // KeepAlive remains partial — handoff to central stays blocked (IO-E).
  EXPECT_EQ(WorldGenerationShadowUnloadStatus::PartialBlocked,
      unload.tryHandoffPartialToCentral({0, 0}));
  EXPECT_EQ(WorldGenerationShadowLeaseState::KeepAlive, unload.lease(ents)->state);
  EXPECT_FALSE(unload.lease(ents)->publishAuthorized);
  // Live shadow path never wrote WorldStorage either.
  EXPECT_GE(live.appliedCount(), 1u);
  EXPECT_FALSE(live.refuseLiveDeferred(9, sampleIdentity({1, 1}), 1, 8).writesWorldStorage);
}
