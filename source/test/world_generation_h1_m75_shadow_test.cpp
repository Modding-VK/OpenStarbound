#include "gtest/gtest.h"

#include "StarMaybeCompatTest.hpp"

#include "StarWorldGenerationDependency.hpp"
#include "StarWorldGenerationExecutiveMailbox.hpp"
#include "StarWorldGenerationExecutivePriority.hpp"
#include "StarWorldGenerationExecutiveScheduler.hpp"
#include "StarWorldGenerationExecutiveShadow.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldGenerationPrivateComputeContext.hpp"
#include "StarWorldGenerationResourceGovernor.hpp"

using namespace Star;

namespace {

List<Vec2U> crossNeighbors(Vec2U const& sector) {
  List<Vec2U> result;
  if (sector[0] > 0)
    result.append(Vec2U(sector[0] - 1, sector[1]));
  result.append(Vec2U(sector[0] + 1, sector[1]));
  if (sector[1] > 0)
    result.append(Vec2U(sector[0], sector[1] - 1));
  result.append(Vec2U(sector[0], sector[1] + 1));
  return result;
}

WorldGenerationPreparedTerrainFieldsPayload sampleTerrain(uint64_t tokenSeed = 1) {
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 4;
  payload.width = 32;
  payload.height = 32;
  payload.biomeToken = 0x10 + tokenSeed;
  payload.terrainToken = 0x20 + tokenSeed;
  payload.sampleBytes = 96;
  return payload;
}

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

WorldGenerationBaseTilesIdentity baseTilesIdentity(uint64_t revision, uint64_t epoch = 1,
    Vec2U sector = {0, 0}) {
  WorldGenerationBaseTilesIdentity identity;
  identity.task = {epoch, 1, sector, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  identity.tileRevision = 5;
  identity.templateRevision = revision;
  identity.worldSize = {128, 128};
  identity.tileRegion = RectI(0, 0, 32, 32);
  return identity;
}

}

// H1 m75 shadow gaps (proposal §13 step 1). Does NOT claim milestone 75%.

TEST(WorldGenerationH1M75ShadowTest, T1PipelineNeverWritesWorldStorage) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;

  auto context = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(11), baseTilesIdentity(11), 11, 1, 1);
  ASSERT_TRUE(wgHasValue(context));
  EXPECT_FALSE(context->reachesLiveWorldStorage());

  WorldGenerationPreparedProductIdentity productIdentity{{0, 0}, 11, 0, 0};
  auto id = context->handoffPrepared(store, productIdentity);
  ASSERT_TRUE(id);
  ASSERT_TRUE(store.authorizeBaseTilesInstall(*id));

  auto intent = bridge.stageAndPrepare(store, 1, *id, productIdentity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);
  ASSERT_TRUE(bridge.applyShadow(intent));
  auto entry = bridge.journalEntry(intent.path);
  ASSERT_TRUE(entry);
  EXPECT_FALSE(entry->intent.writesWorldStorage);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedShadow, entry->intent.outcome);
}

TEST(WorldGenerationH1M75ShadowTest, T3StaleAndLiveDeferredNeverJournal) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationPreparedProductIdentity identity{{2, 3}, 11, 12, 13};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto staged = store.stageHandoff(7, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  WorldGenerationPreparedProductIdentity stale = identity;
  stale.templateRevision = 99;
  auto staleIntent = bridge.prepareFromStaged(store, staged.path, stale);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::StaleIdentity, staleIntent.outcome);
  EXPECT_FALSE(staleIntent.writesWorldStorage);
  EXPECT_FALSE(bridge.applyShadow(staleIntent));
  EXPECT_EQ(0u, bridge.journalCount());

  auto live = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, live.outcome);
  EXPECT_FALSE(live.writesWorldStorage);
  EXPECT_FALSE(bridge.applyShadow(live));
  EXPECT_EQ(0u, bridge.journalCount());
}

TEST(WorldGenerationH1M75ShadowTest, T4MultiWorldEpochJournalsAreIsolated) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;

  WorldGenerationPreparedProductIdentity a{{1, 1}, 5, 0, 0};
  WorldGenerationPreparedProductIdentity b{{9, 9}, 5, 0, 0};
  auto idA = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(a, sampleTerrain(1)));
  auto idB = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(b, sampleTerrain(2)));

  auto intentA = bridge.stageAndPrepare(store, 10, idA, a);
  auto intentB = bridge.stageAndPrepare(store, 20, idB, b);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentA.outcome);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentB.outcome);
  ASSERT_TRUE(bridge.applyShadow(intentA));
  ASSERT_TRUE(bridge.applyShadow(intentB));
  EXPECT_EQ(2u, bridge.journalCount());

  EXPECT_EQ(1u, bridge.discardJournalForSector(a.sector));
  EXPECT_TRUE(bridge.journalEntry(intentB.path));
  EXPECT_FALSE(bridge.journalEntry(intentA.path));
  EXPECT_EQ(1u, bridge.journalCount());
}

TEST(WorldGenerationH1M75ShadowTest, D02PathInterestAttachStageShadowPipeline) {
  auto plan = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  WorldGenerationExecutiveConsumerId consumer{9, 1};
  Vec2I sector{4, 7};
  EXPECT_EQ(plan.nodes.size(), shadow.applyWorldStoragePathInterest(consumer, 9, sector, plan));

  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationPreparedProductIdentity identity{{4, 7}, 3, 0, 0};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));

  WorldGenerationDependencyNode root{{4, 7}, 1};
  ASSERT_TRUE(shadow.markPrepared(root));
  WorldGenerationExecutivePreparedAttachment attachment;
  attachment.productId = id;
  attachment.path.worldEpoch = 9;
  attachment.path.sector = sector;
  attachment.path.productId = id;
  attachment.path.kind = WorldGenerationPreparedProductKind::TerrainFields;
  ASSERT_TRUE(shadow.attachPrepared(root, attachment));

  auto intent = bridge.stageAndPrepare(store, 9, id, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);
  ASSERT_TRUE(bridge.applyShadow(intent));
  EXPECT_FALSE(bridge.journalEntry(intent.path)->intent.writesWorldStorage);

  ASSERT_TRUE(shadow.invalidate(root));
  EXPECT_FALSE(shadow.preparedAttachment(root));
  EXPECT_EQ(1u, shadow.pathInterestCount(9, sector));
}

TEST(WorldGenerationH1M75ShadowTest, C02PublishTokenDeterministicAcrossRuns) {
  WorldGenerationPreparedSectorStore storeA;
  WorldGenerationPreparedSectorStore storeB;
  WorldGenerationLivePublishBridge bridgeA;
  WorldGenerationLivePublishBridge bridgeB;
  WorldGenerationPreparedProductIdentity identity{{2, 3}, 11, 12, 13};

  auto idA = storeA.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto idB = storeB.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto intentA = bridgeA.stageAndPrepare(storeA, 7, idA, identity);
  auto intentB = bridgeB.stageAndPrepare(storeB, 7, idB, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentA.outcome);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentB.outcome);
  EXPECT_EQ(intentA.publishToken, intentB.publishToken);
  EXPECT_FALSE(intentA.writesWorldStorage);
  EXPECT_FALSE(intentB.writesWorldStorage);
}

TEST(WorldGenerationH1M75ShadowTest, C01TwoEpochsDoNotShareShadowAdmission) {
  WorldGenerationMemoryLedger ledger;
  auto a = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(4, 1), baseTilesIdentity(4, 1), 4, 1, 1);
  auto b = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(4, 2), baseTilesIdentity(4, 2), 4, 1, 1);
  ASSERT_TRUE(wgHasValue(a));
  ASSERT_TRUE(wgHasValue(b));
  EXPECT_TRUE(a->active());
  EXPECT_TRUE(b->active());
  EXPECT_FALSE(a->canReuse(2, 4, 1));
  EXPECT_TRUE(b->canReuse(2, 4, 1));
  a->discard();
  EXPECT_FALSE(a->active());
  EXPECT_TRUE(b->active());
}

TEST(WorldGenerationH1M75ShadowTest, D02APathInterestRetainAndClear) {
  auto plan = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  WorldGenerationExecutiveConsumerId consumer{9, 1};
  Vec2I sector{4, 7};
  EXPECT_EQ(plan.nodes.size(), shadow.applyWorldStoragePathInterest(consumer, 9, sector, plan));
  EXPECT_EQ(1u, shadow.pathInterestCount(9, sector));
  shadow.clearInterest(consumer);
  EXPECT_EQ(0u, shadow.unloadSector({4, 7}));
  shadow.clearWorldStoragePathInterest(consumer, 9, sector);
  EXPECT_EQ(0u, shadow.pathInterestCount(9, sector));
  EXPECT_GT(shadow.unloadSector({4, 7}), 0u);
}

TEST(WorldGenerationH1M75ShadowTest, D02CPathInterestIsolatedByWorldEpoch) {
  auto planA = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  auto planB = WorldGenerationDependencyGraph::build({6, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  WorldGenerationExecutiveConsumerId a{10, 1};
  WorldGenerationExecutiveConsumerId b{20, 1};
  shadow.applyWorldStoragePathInterest(a, 10, {4, 7}, planA);
  shadow.applyWorldStoragePathInterest(b, 20, {6, 7}, planB);
  EXPECT_EQ(1u, shadow.pathInterestCount(10, {4, 7}));
  EXPECT_EQ(0u, shadow.pathInterestCount(20, {4, 7}));
  EXPECT_EQ(1u, shadow.pathInterestCount(20, {6, 7}));
  shadow.clearWorldStoragePathInterest(a, 10, {4, 7});
  EXPECT_EQ(0u, shadow.pathInterestCount(10, {4, 7}));
  EXPECT_EQ(1u, shadow.pathInterestCount(20, {6, 7}));
}

TEST(WorldGenerationH1M75ShadowTest, C01AAndCGatesAndStaleBlockHandoff) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationPreparedSectorStore store;
  auto context = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(8), baseTilesIdentity(8), 8, 2, 2);
  ASSERT_TRUE(wgHasValue(context));
  EXPECT_FALSE(context->reachesLiveTemplate());
  EXPECT_EQ(WorldGenerationPrivateComputeOutcome::Ready, context->revalidate(8, 2));
  EXPECT_EQ(WorldGenerationPrivateComputeOutcome::StaleRevision, context->revalidate(9, 2));
  EXPECT_EQ(WorldGenerationPrivateComputeOutcome::StaleAssetGeneration, context->revalidate(8, 3));

  WorldGenerationPreparedProductIdentity productIdentity{{0, 0}, 8, 0, 0};
  // Stale gates leave context not Ready for reuse; reopen for handoff check.
  auto fresh = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(8), baseTilesIdentity(8), 8, 2, 2);
  ASSERT_TRUE(wgHasValue(fresh));
  ASSERT_TRUE(fresh->handoffPrepared(store, productIdentity));
  auto staleRevision = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(8), baseTilesIdentity(8), 9, 2, 2);
  EXPECT_FALSE(wgHasValue(staleRevision));
}

TEST(WorldGenerationH1M75ShadowTest, C02AAndCTypedAndNotAuthorizedNeverJournal) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationPreparedProductIdentity identity{{0, 0}, 7, 0, 0};
  WorldGenerationPreparedTerrainFieldsPayload terrain = sampleTerrain();
  WorldGenerationPreparedStepDeltaPayload delta;
  delta.stageCode = 3;
  delta.readSetToken = 1;
  delta.writeSetToken = 2;
  delta.semanticVersion = 1;
  delta.deltaBytes = 40;
  auto terrainId = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, terrain));
  auto deltaId = store.put(WorldGenerationPreparedSectorStore::makeStepDelta(identity, delta));
  auto terrainView = store.payloadView(terrainId);
  auto deltaView = store.payloadView(deltaId);
  ASSERT_TRUE(terrainView);
  ASSERT_TRUE(deltaView);
  EXPECT_EQ(WorldGenerationPreparedProductKind::TerrainFields, terrainView->kind);
  EXPECT_EQ(WorldGenerationPreparedProductKind::StepDelta, deltaView->kind);

  WorldGenerationBaseTilesIdentity ticket = baseTilesIdentity(7);
  auto baseId = store.put(WorldGenerationPreparedSectorStore::makeBaseTilesPrivate(identity, ticket, 128));
  auto denied = bridge.stageAndPrepare(store, 1, baseId, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::NotAuthorized, denied.outcome);
  EXPECT_FALSE(denied.writesWorldStorage);
  EXPECT_FALSE(bridge.applyShadow(denied));
  EXPECT_EQ(0u, bridge.journalCount());
}

TEST(WorldGenerationH1M75ShadowTest, D03SelectFairAndIntegratedPass) {
  List<WorldGenerationDependencyNode> frontier{{{4, 7}, 1}, {{5, 7}, 1}};
  List<WorldGenerationExecutiveDemand> demands{
      {{1, 10}, WorldGenerationInterestClass::Visible, {4, 7}, 50, 64},
      {{1, 11}, WorldGenerationInterestClass::Background, {5, 7}, 1, 64}};
  auto selected = WorldGenerationExecutivePriority::selectFair(frontier, demands);
  ASSERT_TRUE(selected);
  EXPECT_EQ(WorldGenerationInterestClass::Visible, selected->interest);

  auto plan = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  shadow.applyInterest({1, 10}, plan);
  WorldGenerationExecutiveMailbox mailbox;
  WorldGenerationExecutiveScheduler scheduler(shadow, mailbox);
  WorldGenerationExecutivePassBudget budget;
  budget.maxStarts = 1;
  budget.maxBatchSectors = 1;
  auto pass = scheduler.runPass([](Vec2U const&) { return uint8_t(0); }, demands, budget, 1, 100);
  EXPECT_GE(pass.starts, 1u);
  EXPECT_FALSE(pass.reason == WorldGenerationExecutivePassExitReason::Error);
}

TEST(WorldGenerationH1M75ShadowTest, D05TaskKeyRetainAndFailureMailbox) {
  auto plan = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  shadow.applyInterest({1, 9}, plan);
  WorldGenerationDependencyNode root{{4, 7}, 1};
  ASSERT_TRUE(shadow.markExecuting(root, true));
  ASSERT_TRUE(shadow.markExecuting(root, false));
  ASSERT_TRUE(shadow.invalidate(root));
  EXPECT_EQ(0u, shadow.drainDiscarded());
  ASSERT_TRUE(shadow.confirmProducerStopped(root, 1));
  EXPECT_EQ(1u, shadow.drainDiscarded());

  shadow.applyInterest({2, 1}, plan);
  WorldGenerationExecutiveMailbox mailbox;
  WorldGenerationExecutiveScheduler scheduler(shadow, mailbox);
  List<WorldGenerationExecutiveDemand> demands{
      {{2, 1}, WorldGenerationInterestClass::Immediate, {4, 7}, 1, 64}};
  auto step = scheduler.startNext([](Vec2U const&) { return uint8_t(0); }, demands, 7);
  ASSERT_TRUE(step);
  EXPECT_TRUE(scheduler.complete(*step, false, 5, 6));
  EXPECT_EQ(1u, scheduler.drainMailbox());
  auto record = shadow.record(step->node);
  ASSERT_TRUE(record);
  EXPECT_FALSE(record->publishAuthorized);
  EXPECT_NE(WorldGenerationExecutiveNodePhase::Published, record->publicationPhase);
}

TEST(WorldGenerationH1M75ShadowTest, C03BatchAffinityAndGovernorCaps) {
  auto left = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  auto right = WorldGenerationDependencyGraph::build({6, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  shadow.applyInterest({1, 1}, left);
  shadow.applyInterest({1, 2}, right);
  WorldGenerationExecutiveMailbox mailbox;
  WorldGenerationExecutiveScheduler scheduler(shadow, mailbox);
  List<WorldGenerationExecutiveDemand> demands{
      {{1, 1}, WorldGenerationInterestClass::Nearby, {4, 7}, 10, 64},
      {{1, 2}, WorldGenerationInterestClass::Nearby, {6, 7}, 11, 64}};
  WorldGenerationExecutiveAffinity affinity;
  affinity.templateKey = 42;
  affinity.workClass = WorldGenerationExecutiveWorkClass::CpuIntensive;
  auto batch = scheduler.startBatch([](Vec2U const&) { return uint8_t(0); }, demands, 1, 2, affinity);
  EXPECT_EQ(2u, batch.size());
  EXPECT_NE(batch[0].node.sector, batch[1].node.sector);

  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::Dynamic);
  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 10;
  obs.dynamicBias = 100;
  obs.renderBusyUnits = 5;
  obs.activeWorkers = 8;
  auto detailed = governor.suggestDetailed(obs);
  EXPECT_LE(detailed.budget.maxStarts, 2u);
  EXPECT_GT(detailed.parkWorkers, 0u);

  WorldGenerationResourceGovernor manual(WorldGenerationResourceProfile::Manual);
  WorldGenerationResourceObservation manualObs;
  manualObs.manualMaxStarts = 1;
  manualObs.manualMaxDrain = 4;
  manualObs.activeWorkers = 3;
  auto manualSuggest = manual.suggestDetailed(manualObs);
  EXPECT_EQ(1u, manualSuggest.budget.maxStarts);
}

TEST(WorldGenerationH1M75ShadowTest, C05OverrunFeedsGovernorShrink) {
  auto plan = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  shadow.applyInterest({4, 1}, plan, 5);
  WorldGenerationExecutiveMailbox mailbox;
  WorldGenerationExecutiveScheduler scheduler(shadow, mailbox);
  List<WorldGenerationExecutiveDemand> demands{
      {{4, 1}, WorldGenerationInterestClass::Visible, {4, 7}, 1, 64}};
  WorldGenerationExecutivePassBudget budget;
  budget.maxStarts = 1;
  budget.phases.prepTicks = 2;
  auto pass = scheduler.runPass([](Vec2U const&) { return uint8_t(0); }, demands, budget, 1, 1);
  EXPECT_EQ(WorldGenerationExecutivePassExitReason::IndivisibleOverrun, pass.reason);
  ASSERT_TRUE(pass.overrunTicks);

  WorldGenerationResourceGovernor governor(WorldGenerationResourceProfile::Balanced);
  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 4;
  obs.lastPassTicksSpent = *pass.overrunTicks + 10;
  obs.targetPassTicks = 2;
  auto next = governor.suggest(obs);
  EXPECT_LE(next.maxStarts, 1u);
}

TEST(WorldGenerationH1M75ShadowTest, M01OrderedCandidatesStageShadowAndStaleEpoch) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationPreparedProductIdentity identity{{3, 3}, 5, 1, 7};
  List<String> catalog{"alpha", "beta", "gamma"};
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xdeadbeef, catalog, 99, 2);
  ASSERT_EQ(2u, candidates.size());
  auto product = WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates);
  EXPECT_FALSE(WorldGenerationPreparedSectorStore::placementEpochStale(product, 7));
  EXPECT_TRUE(WorldGenerationPreparedSectorStore::placementEpochStale(product, 8));
  auto id = store.put(std::move(product));
  auto intent = bridge.stageAndPrepare(store, 1, id, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);
  ASSERT_TRUE(bridge.applyShadow(intent));

  WorldGenerationPreparedProductIdentity staleIdentity = identity;
  staleIdentity.placementEpoch = 8;
  auto reval = store.revalidateStaged(intent.path, staleIdentity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::StaleIdentity, reval.outcome);
  EXPECT_FALSE(reval.writesWorldStorage);
}

TEST(WorldGenerationH1M75ShadowTest, W01W02DrainPointsAndPhaseOverrun) {
  auto plan = WorldGenerationDependencyGraph::build({4, 7}, 2, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  shadow.applyInterest({1, 5}, plan);
  WorldGenerationExecutiveMailbox mailbox(8);
  WorldGenerationExecutiveScheduler scheduler(shadow, mailbox);
  auto frontier = shadow.preparationFrontier([](Vec2U const&) { return uint8_t(0); });
  ASSERT_GE(frontier.size(), 2u);
  ASSERT_TRUE(shadow.markExecuting(frontier[0], true));
  ASSERT_TRUE(shadow.markExecuting(frontier[1], true));

  WorldGenerationExecutiveMailboxMessage late;
  late.node = frontier[1];
  late.consumer = {1, 5};
  late.resultToken = 20;
  late.workerFinishedTick = 2;
  late.success = true;
  WorldGenerationExecutiveMailboxMessage early = late;
  early.node = frontier[0];
  early.resultToken = 10;
  early.workerFinishedTick = 1;
  ASSERT_TRUE(mailbox.post(std::move(late)));
  ASSERT_TRUE(mailbox.post(std::move(early)));
  EXPECT_EQ(2u, scheduler.drainMailboxAt(WorldGenerationExecutiveDrainPoint::BeforePackets));

  WorldGenerationExecutiveShadowGraph shadow2;
  shadow2.applyInterest({4, 1}, WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors), 5);
  WorldGenerationExecutiveMailbox mailbox2;
  WorldGenerationExecutiveScheduler scheduler2(shadow2, mailbox2);
  List<WorldGenerationExecutiveDemand> demands{
      {{4, 1}, WorldGenerationInterestClass::Visible, {4, 7}, 1, 64}};
  WorldGenerationExecutivePassBudget budget;
  budget.maxStarts = 1;
  budget.phases.prepTicks = 2;
  auto pass = scheduler2.runPass([](Vec2U const&) { return uint8_t(0); }, demands, budget, 1, 1);
  EXPECT_EQ(WorldGenerationExecutivePassExitReason::IndivisibleOverrun, pass.reason);
  EXPECT_EQ(WorldGenerationExecutiveDrainPoint::BeforeSelect, pass.lastDrainPoint);
}
