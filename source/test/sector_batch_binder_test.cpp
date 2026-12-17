#include "gtest/gtest.h"

#include "StarSectorBatchBinder.hpp"
#include "StarString.hpp"

using namespace Star;

namespace {

SectorStepHooks loggingHooks(List<String>& log, SectorBatchBinder& binder) {
  SectorStepHooks h;
  h.censusVisible = [&] { log.append("censusVisible"); };
  h.scripts = [&] { log.append("scripts"); };
  h.inboxLocal = [&] { log.append("inbox"); };
  h.applyWireMutate = [&] { log.append("wireMutate"); };
  h.applySpawn = [&] { log.append("spawn"); };
  batchBindStepHooks(h, binder);
  auto batchInner = h.applyBatch;
  h.applyBatch = [&, batchInner] {
    log.append("batch");
    if (batchInner)
      batchInner();
  };
  h.schedule = [&] { log.append("schedule"); };
  h.phaseA = [&] { log.append("phaseA"); };
  h.phaseB = [&] { log.append("phaseB"); };
  h.censusPublish = [&] { log.append("censusPublish"); };
  h.heat = [&] { log.append("heat"); };
  return h;
}

size_t indexOf(List<String> const& log, String const& name) {
  auto i = log.indexOf(name);
  EXPECT_NE(i, NPos) << name;
  return i;
}

} // namespace

TEST(SectorBatchBinderTest, G1EmptyKeepNoApply) {
  SectorBatchBinder b;
  EXPECT_FALSE(b.ran);
  EXPECT_EQ(batchDirtyOutputs(b).size(), 0u);
  batchRunApply(b);
  EXPECT_TRUE(b.ran);
  EXPECT_EQ(b.last.applied, 0u);
  EXPECT_EQ(b.last.dropped, 0u);
  EXPECT_EQ(batchDirtyOutputs(b).size(), 0u);
  EXPECT_EQ(batchReplies(b).size(), 0u);
}

TEST(SectorBatchBinderTest, G2SingleApplyDirtyOutputs) {
  SectorBatchBinder b;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(7, 10, 42, SectorIndex{1, 0}, 0, 0, 0, 1)));
  b.dumps.append(dump);
  b.handler = [](SectorCall const& c) {
    HandlerOutcome o;
    o.value = Json(c.step);
    o.dirtiedOutput = true;
    return o;
  };

  batchRunApply(b);
  EXPECT_EQ(b.last.applied, 1u);
  EXPECT_EQ(b.last.scheduleCalls, 0u);
  EXPECT_EQ(batchDirtyOutputs(b), (List<int64_t>{42}));
  ASSERT_EQ(batchReplies(b).size(), 1u);
  EXPECT_EQ(batchReplies(b)[0].value.toUInt(), 7u);
  EXPECT_FALSE(batchReplies(b)[0].dropped);
}

TEST(SectorBatchBinderTest, G3PresenceNoneDrops) {
  SectorBatchBinder b;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(1, 1, 2, SectorIndex{0, 0}, 0, 0, 0, 0)));
  b.dumps.append(dump);
  b.presence = [](SectorIndex) { return SectorPresence::None; };
  uint32_t handlers = 0;
  b.handler = [&](SectorCall const&) {
    ++handlers;
    return HandlerOutcome{};
  };

  batchRunApply(b);
  EXPECT_EQ(b.last.applied, 0u);
  EXPECT_EQ(b.last.dropped, 1u);
  EXPECT_EQ(handlers, 0u);
}

TEST(SectorBatchBinderTest, G4DrainOutboxComponentOrder) {
  CrossRegionOutbox outbox;
  // Enqueue reverse component order; apply sorts by componentId.
  outbox.items.append(batchFixtureCall(1, 1, 9, SectorIndex{2, 0}, 0, 0, 1, 0));
  outbox.items.append(batchFixtureCall(1, 1, 2, SectorIndex{2, 0}, 0, 0, 1, 0));

  auto dump = batchDrainOutbox(outbox, 0, 0, [](SectorCall const& c) {
    return (uint64_t)c.targetId; // 9 then 2 in enqueue; apply orders 2 then 9
  });
  EXPECT_EQ(outbox.items.size(), 0u);
  ASSERT_EQ(dump.items.size(), 2u);

  SectorBatchBinder b;
  b.dumps.append(dump);
  List<int64_t> order;
  b.handler = [&](SectorCall const& c) {
    order.append(c.targetId);
    return HandlerOutcome{};
  };
  batchRunApply(b);
  ASSERT_EQ(order.size(), 2u);
  EXPECT_EQ(order[0], 2);
  EXPECT_EQ(order[1], 9);
}

TEST(SectorBatchBinderTest, G5DriverBatchBeforeSchedulePhaseA) {
  List<String> log;
  SectorBatchBinder binder;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(3, 1, 42, SectorIndex{1, 0}, 0, 0, 0, 1)));
  binder.dumps.append(dump);
  binder.handler = [](SectorCall const&) {
    HandlerOutcome o;
    o.dirtiedOutput = true;
    return o;
  };

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStep(in, loggingHooks(log, binder));

  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "schedule"));
  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "phaseA"));
  EXPECT_LT(indexOf(log, "schedule"), indexOf(log, "phaseA"));
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::Batch));
  EXPECT_TRUE(binder.ran);
  EXPECT_EQ(batchDirtyOutputs(binder), (List<int64_t>{42}));
}

TEST(SectorBatchBinderTest, G6RedrainAfterBatchWhenFlagged) {
  List<String> log;
  SectorBatchBinder binder;
  binder.enqueuedWireMutate = true;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(1, 1, 2, SectorIndex{0, 0}, 0, 0, 0, 0)));
  binder.dumps.append(dump);

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStep(in, loggingHooks(log, binder));

  EXPECT_TRUE(r.phases.contains(SectorStepPhase::WireMutateAfterBatch));
  size_t wireCount = 0;
  for (auto const& s : log) {
    if (s == "wireMutate")
      ++wireCount;
  }
  EXPECT_EQ(wireCount, 2u);
  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "schedule"));
}

TEST(SectorBatchBinderTest, G7OffPathNeverApplies) {
  List<String> log;
  SectorBatchBinder binder;
  binder.regionalSimOff = true;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(1, 1, 2, SectorIndex{0, 0}, 0, 0, 0, 0)));
  binder.dumps.append(dump);
  uint32_t handlers = 0;
  binder.handler = [&](SectorCall const&) {
    ++handlers;
    return HandlerOutcome{};
  };

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  // Path-free Cap KEEP: dispatchBatch off via binder.regionalSimOff inside hook,
  // and runStepIfOn skips the whole step when regionalSimOff at driver gate.
  auto r = runStepIfOn(/*regionalSimOff=*/true, in, loggingHooks(log, binder));
  EXPECT_TRUE(r.phases.empty());
  EXPECT_TRUE(log.empty());
  EXPECT_FALSE(binder.ran);
  EXPECT_EQ(handlers, 0u);

  // Even if hooks were invoked, binder.regionalSimOff alone skips apply.
  batchRunApply(binder);
  EXPECT_TRUE(binder.ran);
  EXPECT_EQ(binder.last.applied, 0u);
  EXPECT_EQ(handlers, 0u);
}

TEST(SectorBatchBinderTest, G8StableComponentIdGeneric) {
  auto c = batchFixtureCall(1, 1, 5, SectorIndex{0, 0}, 0, 0, 0, 0);
  EXPECT_EQ(batchStableComponentId(c), 5u);
  c.targetId = -3;
  EXPECT_EQ(batchStableComponentId(c), 3u);
}
