#include "StarWorldGenerationSectorShadow.hpp"
#include "StarWorldGenerationCompositeContext.hpp"
#include "StarWorldGenerationTasks.hpp"
#include "StarWorkerPool.hpp"
#include "StarRandom.hpp"
#include "StarWorldTemplateTypes.hpp"
#include "gtest/gtest.h"
#include "StarMaybeCompatTest.hpp"

#include <type_traits>

namespace Star {
struct WorldGenerationSectorShadowTestAccess {
  static WorldTemplatePtr planet(Json config = JsonObject{}, Vec2U size = {128, 128}) {
    auto result = WorldTemplatePtr(new WorldTemplate(WorldTemplate::LookupFixtureTag{}));
    result->m_geometry = WorldGeometry(size);
    result->m_templateConfig = std::move(config);
    result->m_customTerrainBlendSize = 10;
    result->m_customTerrainBlendWeight = 8;
    return result;
  }
};
}

using namespace Star;

namespace {
using Access = WorldGenerationSectorShadowTestAccess;

WorldGenerationBaseTilesIdentity baseTilesIdentity(uint64_t revision = 1, Vec2U worldSize = {128, 128}) {
  WorldGenerationBaseTilesIdentity identity;
  identity.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  identity.tileRevision = 5;
  identity.templateRevision = revision;
  identity.worldSize = worldSize;
  identity.tileRegion = RectI(0, 0, int(std::min<unsigned>(WorldSectorSize, worldSize[0])),
      int(std::min<unsigned>(WorldSectorSize, worldSize[1])));
  return identity;
}

WorldGenerationSelectorContextIdentity selectorIdentity(uint64_t revision, unsigned width = 128) {
  WorldGenerationSelectorContextIdentity identity;
  identity.worldEpoch = 1;
  identity.sequence = 1;
  identity.templateRevision = revision;
  identity.worldWidth = width;
  identity.baseHeight = 16;
  identity.regionSeed = 42;
  return identity;
}
}

static_assert(!std::is_copy_constructible<WorldGenerationSectorShadow>::value,
    "Sector shadow must not deep-copy the private array");
static_assert(std::is_move_constructible<WorldGenerationSectorShadow>::value,
    "Sector shadow must support owner handoff");

TEST(WorldGenerationSectorShadowTest, TryAdmitHoldsPrivateArrayAgainstValidatedIdentity) {
  WorldGenerationMemoryLedger ledger;
  auto before = ledger.snapshot();
  auto identity = baseTilesIdentity();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
  ASSERT_TRUE(wgHasValue(shadow));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(shadow->matches(identity));
  EXPECT_EQ(identity, shadow->identity());
  EXPECT_EQ(before.reservedBytes + WorldGenerationSectorShadow::retainedBytes(),
      ledger.snapshot().reservedBytes);
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 1,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  shadow->tiles()(0, 0).foreground = MaterialId(21);
  EXPECT_EQ(MaterialId(21), shadow->tiles()(0, 0).foreground);
}

TEST(WorldGenerationSectorShadowTest, InvalidIdentityAndRefusedAdmissionAllocateNothing) {
  WorldGenerationMemoryLedger ledger;
  auto invalid = baseTilesIdentity();
  invalid.task.worldEpoch = 0;
  EXPECT_FALSE(wgHasValue(WorldGenerationSectorShadow::tryAdmit(ledger, invalid)));
  EXPECT_EQ(0u, ledger.snapshot().resources);

  WorldGenerationMemoryLedger tight(WorldGenerationSectorShadow::retainedBytes() - 1);
  EXPECT_FALSE(wgHasValue(WorldGenerationSectorShadow::tryAdmit(tight, baseTilesIdentity())));
  EXPECT_EQ(0u, tight.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, DiscardReleasesAdmissionWithoutPublicationPath) {
  WorldGenerationMemoryLedger ledger;
  auto identity = baseTilesIdentity();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
  ASSERT_TRUE(wgHasValue(shadow));
  EXPECT_EQ(1u, ledger.snapshot().resources);
  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_FALSE(shadow->matches(identity));
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, StaleExpectationFailsMatchesAndPrivatePayloadDrainsOnDiscard) {
  WorldGenerationMemoryLedger ledger;
  auto identity = baseTilesIdentity();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
  ASSERT_TRUE(wgHasValue(shadow));
  shadow->tiles()(1, 1).foreground = MaterialId(33);
  auto stale = identity;
  ++stale.tileRevision;
  EXPECT_FALSE(shadow->matches(stale));
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(MaterialId(33), shadow->tiles()(1, 1).foreground);
  EXPECT_EQ(1u, ledger.snapshot().resources);
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, TryAdmitFromCompositeReusesBaseTilesIdentity) {
  auto world = Access::planet(JsonObject{{"biomeTransitionThreshold", 0.5}});
  auto revision = world->generationRevision();
  WorldGenerationMemoryLedger ledger;
  Random::init(918);
  auto composite = WorldGenerationCompositeContext::tryCapture(
      ledger, selectorIdentity(revision), baseTilesIdentity(revision), *world);
  ASSERT_TRUE(wgHasValue(composite));
  auto before = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *composite);
  ASSERT_TRUE(wgHasValue(shadow));
  EXPECT_TRUE(shadow->matches(composite->baseTilesIdentity()));
  EXPECT_EQ(before.reservedBytes + WorldGenerationSectorShadow::retainedBytes(),
      ledger.snapshot().reservedBytes);
  shadow->discard();
  EXPECT_EQ(before.resources, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, ProducerFailureRetiresFailedAndDiscardsShadow) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationBaseTilesIdentity identity;
  identity.task = task->identity;
  identity.tileRevision = 1;
  identity.templateRevision = 9;
  identity.worldSize = {64, 64};
  identity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
  ASSERT_TRUE(wgHasValue(admitted));
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));
  shadow->tiles()(0, 0).foreground = MaterialId(91);

  WorkerPool pool("Sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled sector shadow producer failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(MaterialId(91), shadow->tiles()(0, 0).foreground);
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, AbandonedPreparationDiscardsShadowWithoutHandoff) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  {
    WorldGenerationTaskPreparation preparation(tasks, {0, 0}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());
    WorldGenerationBaseTilesIdentity identity;
    identity.task = preparation.task()->identity;
    identity.tileRevision = 1;
    identity.templateRevision = 9;
    identity.worldSize = {64, 64};
    identity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
    ASSERT_TRUE(wgHasValue(shadow));
    shadow->tiles()(0, 0).foreground = MaterialId(81);
    EXPECT_TRUE(shadow->matches(identity));
    EXPECT_EQ(1u, tasks.size());
    // Leave without handoff: preparation dtor abandons the Queued task.
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, TaskInvalidateDuringHandoffDiscardsWithoutPublishing) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationBaseTilesIdentity identity;
  identity.task = task->identity;
  identity.tileRevision = 1;
  identity.templateRevision = 9;
  identity.worldSize = {64, 64};
  identity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
  ASSERT_TRUE(wgHasValue(admitted));
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));
  shadow->tiles()(0, 0).foreground = MaterialId(71);

  WorkerPool pool("Sector shadow invalidate handoff", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_EQ(MaterialId(71), result->tiles()(0, 0).foreground);
  EXPECT_TRUE(result->matches(identity));
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, ConcurrentTaskHandoffsRetireIndependentlyWithoutPublishing) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 2,
      WorldGenerationSectorShadow::retainedBytes() * 2);
  auto originTask = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  auto adjacentTask = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(originTask);
  ASSERT_TRUE(adjacentTask);

  auto makeIdentity = [](WorldGenerationTaskIdentity const& task, RectI region) {
    WorldGenerationBaseTilesIdentity identity;
    identity.task = task;
    identity.tileRevision = 1;
    identity.templateRevision = 9;
    identity.worldSize = {64, 64};
    identity.tileRegion = region;
    return identity;
  };
  auto originIdentity = makeIdentity(originTask->identity,
      RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize)));
  auto adjacentIdentity = makeIdentity(adjacentTask->identity,
      RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize)));

  auto originAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, originIdentity);
  auto adjacentAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, adjacentIdentity);
  ASSERT_TRUE(wgHasValue(originAdmitted));
  ASSERT_TRUE(wgHasValue(adjacentAdmitted));
  auto originShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*originAdmitted));
  auto adjacentShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*adjacentAdmitted));
  originShadow->tiles()(0, 0).foreground = MaterialId(61);
  adjacentShadow->tiles()(0, 0).foreground = MaterialId(62);

  WorkerPool pool("Concurrent sector shadow handoffs", 2);
  auto originPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [originTask, originShadow] {
        EXPECT_TRUE(originTask->start());
        EXPECT_TRUE(originTask->ready());
        return originShadow;
      });
  auto adjacentPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [adjacentTask, adjacentShadow] {
        EXPECT_TRUE(adjacentTask->start());
        EXPECT_TRUE(adjacentTask->ready());
        return adjacentShadow;
      });
  auto const& originResult = originPromise.get();
  auto const& adjacentResult = adjacentPromise.get();
  EXPECT_TRUE(originResult->matches(originIdentity));
  EXPECT_TRUE(adjacentResult->matches(adjacentIdentity));
  EXPECT_EQ(MaterialId(61), originResult->tiles()(0, 0).foreground);
  EXPECT_EQ(MaterialId(62), adjacentResult->tiles()(0, 0).foreground);
  EXPECT_TRUE(tasks.retire(originTask, WorldGenerationTaskOutcome::Cancelled));
  EXPECT_TRUE(originResult->active());
  EXPECT_TRUE(adjacentResult->active());
  originResult->discard();
  EXPECT_TRUE(adjacentResult->active());
  EXPECT_TRUE(tasks.retire(adjacentTask, WorldGenerationTaskOutcome::Stale));
  adjacentResult->discard();
  pool.finish();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, TaskHandoffRetiresStaleWithoutPublishingShadowPayload) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationBaseTilesIdentity identity;
  identity.task = task->identity;
  identity.tileRevision = 1;
  identity.templateRevision = 9;
  identity.worldSize = {64, 64};
  identity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorkerPool pool("Sector shadow task handoff", 1);
  {
    auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
    ASSERT_TRUE(wgHasValue(admitted));
    auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));
    shadow->tiles()(0, 0).foreground = MaterialId(55);
    auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
      EXPECT_TRUE(task->start());
      EXPECT_TRUE(task->ready());
      return shadow;
    });
    auto owner = identity;
    ++owner.tileRevision;
    auto const& result = promise.get();
    EXPECT_FALSE(result->matches(owner));
    EXPECT_TRUE(result->active());
    EXPECT_EQ(MaterialId(55), result->tiles()(0, 0).foreground);
    EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
    pool.finish();
    EXPECT_EQ(1u, ledger.snapshot().resources);
    result->discard();
  }
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, TaskHandoffMatchesAndRetiresWithoutPublishing) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationBaseTilesIdentity identity;
  identity.task = task->identity;
  identity.tileRevision = 1;
  identity.templateRevision = 9;
  identity.worldSize = {64, 64};
  identity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorkerPool pool("Sector shadow task commit path refused", 1);
  {
    auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
    ASSERT_TRUE(wgHasValue(admitted));
    auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));
    auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
      EXPECT_TRUE(task->start());
      EXPECT_TRUE(task->ready());
      return shadow;
    });
    auto const& result = promise.get();
    EXPECT_TRUE(result->matches(identity));
    // Owner may retire Stale/Cancelled even when identity matches: sector
    // shadow has no publish API into the live world.
    EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
    pool.finish();
    result->discard();
  }
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, TemplateRevisionBumpFailsOwnerMatchesWithoutDroppingPayload) {
  WorldGenerationMemoryLedger ledger;
  auto identity = baseTilesIdentity(3, {64, 64});
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, identity);
  ASSERT_TRUE(wgHasValue(shadow));
  shadow->tiles()(2, 2).foreground = MaterialId(44);
  auto live = identity;
  ++live.templateRevision;
  EXPECT_FALSE(shadow->matches(live));
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(MaterialId(44), shadow->tiles()(2, 2).foreground);
  EXPECT_EQ(1u, ledger.snapshot().resources);
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, TightLedgerAdmitsOneShadowAndRefusesTheSecond) {
  WorldGenerationMemoryLedger ledger(WorldGenerationSectorShadow::retainedBytes());
  auto origin = baseTilesIdentity(1, {64, 64});
  auto adjacent = origin;
  adjacent.task.sequence = 2;
  adjacent.task.sector = {1, 0};
  adjacent.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  auto first = WorldGenerationSectorShadow::tryAdmit(ledger, origin);
  ASSERT_TRUE(wgHasValue(first));
  EXPECT_FALSE(wgHasValue(WorldGenerationSectorShadow::tryAdmit(ledger, adjacent)));
  EXPECT_EQ(1u, ledger.snapshot().resources);
  first->discard();
  auto resumed = WorldGenerationSectorShadow::tryAdmit(ledger, adjacent);
  ASSERT_TRUE(wgHasValue(resumed));
  EXPECT_TRUE(resumed->matches(adjacent));
  resumed->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationSectorShadowTest, ConcurrentSectorShadowsReleaseIndependently) {
  WorldGenerationMemoryLedger ledger;
  auto origin = baseTilesIdentity(1, {64, 64});
  auto adjacent = origin;
  adjacent.task.sequence = 2;
  adjacent.task.sector = {1, 0};
  adjacent.task.region = {0, 0};
  adjacent.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  auto first = WorldGenerationSectorShadow::tryAdmit(ledger, origin);
  auto second = WorldGenerationSectorShadow::tryAdmit(ledger, adjacent);
  ASSERT_TRUE(wgHasValue(first));
  ASSERT_TRUE(wgHasValue(second));
  EXPECT_EQ(2u, ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  first->tiles()(0, 0).foreground = MaterialId(21);
  second->tiles()(0, 0).foreground = MaterialId(22);
  EXPECT_EQ(MaterialId(21), first->tiles()(0, 0).foreground);
  EXPECT_EQ(MaterialId(22), second->tiles()(0, 0).foreground);
  EXPECT_TRUE(first->matches(origin));
  EXPECT_TRUE(second->matches(adjacent));
  EXPECT_FALSE(first->matches(adjacent));

  first->discard();
  EXPECT_FALSE(first->active());
  EXPECT_TRUE(second->active());
  EXPECT_EQ(1u, ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  second->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
}
