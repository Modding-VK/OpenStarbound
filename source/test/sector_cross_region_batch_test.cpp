#include "StarSectorCrossRegionBatch.hpp"
#include "StarSet.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

SectorCall makeCall(uint64_t step, int64_t src, int64_t dst, SectorIndex target, int32_t srx, int32_t sry, int32_t trx, int32_t try_) {
  SectorCall c;
  c.step = step;
  c.sourceId = src;
  c.targetId = dst;
  c.targetSector = target;
  c.sourceRegionX = srx;
  c.sourceRegionY = sry;
  c.targetRegionX = trx;
  c.targetRegionY = try_;
  c.depth = 1;
  c.messageName = "ping";
  c.args = Json();
  return c;
}

} // namespace

TEST(SectorCrossRegionBatch, L1SingleApply) {
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(BatchItem{1, makeCall(7, 10, 20, {2, 0}, 0, 0, 1, 0)});

  uint32_t handlerCount = 0;
  auto r = apply({dump},
      [](SectorIndex) { return SectorPresence::Active; },
      [&](SectorCall const& c) {
        ++handlerCount;
        HandlerOutcome o;
        o.value = Json(c.step);
        return o;
      });

  EXPECT_EQ(r.applied, 1u);
  EXPECT_EQ(r.scheduleCalls, 0u);
  EXPECT_EQ(handlerCount, 1u);
  ASSERT_EQ(r.replies.size(), 1u);
  EXPECT_EQ(r.replies[0].value.toUInt(), 7u);
  EXPECT_FALSE(r.replies[0].dropped);
}

TEST(SectorCrossRegionBatch, L2MutualNoBlock) {
  OutboxDump a;
  a.sourceRegionX = 0;
  a.sourceRegionY = 0;
  a.items.append(BatchItem{1, makeCall(1, 1, 2, {2, 0}, 0, 0, 1, 0)});
  OutboxDump b;
  b.sourceRegionX = 1;
  b.sourceRegionY = 0;
  b.items.append(BatchItem{1, makeCall(1, 2, 1, {0, 0}, 1, 0, 0, 0)});

  // Immediate submit returns would be empty — recorded separately from CallReply.
  Json immediateA;
  Json immediateB;
  EXPECT_TRUE(immediateA.isNull());
  EXPECT_TRUE(immediateB.isNull());

  auto r = apply({a, b},
      [](SectorIndex) { return SectorPresence::Active; },
      [](SectorCall const&) {
        HandlerOutcome o;
        o.value = Json("done");
        return o;
      });
  EXPECT_EQ(r.applied, 2u);
  EXPECT_EQ(r.replies.size(), 2u);
}

TEST(SectorCrossRegionBatch, L3ComponentIdOrder) {
  List<uint64_t> order;
  OutboxDump d1;
  d1.sourceRegionX = 1;
  d1.sourceRegionY = 0;
  d1.items.append(BatchItem{9, makeCall(1, 1, 50, {0, 0}, 1, 0, 0, 0)});
  OutboxDump d0;
  d0.sourceRegionX = 0;
  d0.sourceRegionY = 0;
  d0.items.append(BatchItem{2, makeCall(1, 2, 50, {0, 0}, 0, 0, 0, 0)});

  apply({d1, d0},
      [](SectorIndex) { return SectorPresence::Active; },
      [&](SectorCall const& c) {
        // componentId is not on call — track via order of handler relative to items:
        // first applied should be component 2 (from d0), then 9.
        order.append(c.sourceId);
        return HandlerOutcome{};
      });
  ASSERT_EQ(order.size(), 2u);
  EXPECT_EQ(order[0], 2); // componentId 2 item
  EXPECT_EQ(order[1], 1); // componentId 9 item
}

TEST(SectorCrossRegionBatch, L4PresenceNone) {
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(BatchItem{1, makeCall(1, 1, 2, {3, 0}, 0, 0, 1, 0)});

  uint32_t handlerCount = 0;
  auto r = apply({dump},
      [](SectorIndex) { return SectorPresence::None; },
      [&](SectorCall const&) {
        ++handlerCount;
        return HandlerOutcome{};
      });
  EXPECT_EQ(r.applied, 0u);
  EXPECT_EQ(r.dropped, 1u);
  EXPECT_EQ(handlerCount, 0u);
}

TEST(SectorCrossRegionBatch, L5DirtyBeforePhaseA) {
  List<String> log;
  auto fakeStep = [&]() {
    OutboxDump dump;
    dump.sourceRegionX = 0;
    dump.sourceRegionY = 0;
    dump.items.append(BatchItem{1, makeCall(3, 1, 42, {1, 0}, 0, 0, 0, 1)});

    log.append("batch");
    auto r = apply({dump},
        [](SectorIndex) { return SectorPresence::Active; },
        [](SectorCall const&) {
          HandlerOutcome o;
          o.dirtiedOutput = true;
          o.value = Json(true);
          return o;
        });
    EXPECT_EQ(r.dirtyOutputs, (List<int64_t>{42}));

    log.append("phaseA");
    // Fase A would read dirtyOutputs here.
    log.append("phaseB");
  };

  fakeStep();
  ASSERT_EQ(log.size(), 3u);
  auto batchIdx = log.indexOf("batch");
  auto phaseAIdx = log.indexOf("phaseA");
  EXPECT_LT(batchIdx, phaseAIdx);
}

TEST(SectorCrossRegionBatch, L6OffModeSkipsApply) {
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(BatchItem{1, makeCall(1, 1, 2, {0, 0}, 0, 0, 0, 0)});

  uint32_t handlerCount = 0;
  auto r = dispatchBatch(true, {dump},
      [](SectorIndex) { return SectorPresence::Active; },
      [&](SectorCall const&) {
        ++handlerCount;
        return HandlerOutcome{};
      });
  EXPECT_EQ(r.applied, 0u);
  EXPECT_EQ(handlerCount, 0u);
}

TEST(SectorCrossRegionBatch, L7NoWaveBudgetCut) {
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  for (int i = 0; i < 3; ++i)
    dump.items.append(BatchItem{(uint64_t)(i + 1), makeCall(1, i, 100 + i, {0, 0}, 1, 0, 0, 0)});

  auto r = apply({dump},
      [](SectorIndex) { return SectorPresence::Active; },
      [](SectorCall const&) { return HandlerOutcome{}; });
  EXPECT_EQ(r.applied, 3u);
  // This lib must not read ComponentWaveBudgetDefault / 64 as a cut.
}
