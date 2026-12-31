#include "gtest/gtest.h"

#include "StarSectorCallBinder.hpp"
#include "StarString.hpp"

#include <stdexcept>

using namespace Star;

namespace {

SectorStepHooks loggingHooks(List<String>& log, SectorCallBinder& binder) {
  SectorStepHooks h;
  h.censusVisible = [&] { log.append("censusVisible"); };
  callBindStepHooks(h, binder);
  auto scriptsInner = h.scripts;
  h.scripts = [&, scriptsInner] {
    log.append("scripts");
    if (scriptsInner)
      scriptsInner();
  };
  auto inboxInner = h.inboxLocal;
  h.inboxLocal = [&, inboxInner] {
    log.append("inbox");
    if (inboxInner)
      inboxInner();
  };
  h.applyWireMutate = [&] { log.append("wireMutate"); };
  h.applySpawn = [&] { log.append("spawn"); };
  h.applyBatch = [&] { log.append("batch"); };
  h.batchEnqueuedWireMutate = [] { return false; };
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

void fillBase(SectorCallBinder& b) {
  b.base.step = 3;
  b.base.sourceId = 1;
  b.base.sourceSector = {0, 0};
  b.base.sourceRegionX = 0;
  b.base.sourceRegionY = 0;
  b.base.depth = 1;
  b.base.cap = 8;
}

} // namespace

TEST(SectorCallBinderTest, KeepInactiveNeverActivatesTls) {
  clearSectorMsgBinding();
  SectorCallBinder b;
  fillBase(b);
  b.keepInactive = true;
  bool routed = false;
  b.scriptsBody = [&] {
    auto r = routeSectorMsg(CallKind::SendMessage, 2, {0, 0}, 0, 0, SectorPresence::Active, "ping", Json());
    EXPECT_TRUE(r.isNothing());
    routed = true;
  };

  List<String> log;
  SectorStepInput in;
  runStep(in, loggingHooks(log, b));
  EXPECT_TRUE(routed);
  EXPECT_EQ(b.scriptsBoundActivations, 0u);
  EXPECT_FALSE(sectorMsgBindingActive());
  EXPECT_EQ(b.inbox.pending.size(), 0u);
}

TEST(SectorCallBinderTest, ScriptsActivateTlsDepth1Ran) {
  clearSectorMsgBinding();
  SectorCallBinder b;
  fillBase(b);
  bool sawRan = false;
  b.scriptsBody = [&] {
    EXPECT_TRUE(sectorMsgBindingActive());
    auto r = routeSectorMsg(CallKind::SendMessage, 2, {1, 0}, 0, 0, SectorPresence::Active, "ping", Json(1));
    ASSERT_TRUE(r.isValid());
    EXPECT_TRUE(r->ran);
    sawRan = true;
  };

  List<String> log;
  SectorStepInput in;
  runStep(in, loggingHooks(log, b));
  EXPECT_TRUE(sawRan);
  EXPECT_EQ(b.scriptsBoundActivations, 1u);
  EXPECT_FALSE(sectorMsgBindingActive());
  EXPECT_LT(indexOf(log, "scripts"), indexOf(log, "inbox"));
}

TEST(SectorCallBinderTest, Depth2QueuedThenInboxDrain) {
  clearSectorMsgBinding();
  SectorCallBinder b;
  fillBase(b);
  List<String> handled;
  b.handler = [&](SectorCall const& c) { handled.append(c.messageName); };
  b.scriptsBody = [&] {
    sectorMsgBindingContext().depth = 2;
    auto r = routeSectorMsg(CallKind::CallScript, 9, {0, 1}, 0, 0, SectorPresence::Active, "nested", Json());
    ASSERT_TRUE(r.isValid());
    EXPECT_FALSE(r->ran);
    EXPECT_EQ(b.inbox.pending.size(), 1u);
  };

  List<String> log;
  SectorStepInput in;
  runStep(in, loggingHooks(log, b));
  EXPECT_EQ(b.inboxDrained, 1u);
  EXPECT_EQ(b.inboxHandled, 1u);
  EXPECT_EQ(handled, (List<String>{"nested"}));
  EXPECT_EQ(b.inbox.pending.size(), 0u);
  EXPECT_LT(indexOf(log, "scripts"), indexOf(log, "inbox"));
}

TEST(SectorCallBinderTest, CrossRegionQueuesOutbox) {
  clearSectorMsgBinding();
  SectorCallBinder b;
  fillBase(b);
  b.scriptsBody = [&] {
    auto r = routeSectorMsg(CallKind::Query, 5, {4, 0}, 2, 0, SectorPresence::Active, "q", Json());
    ASSERT_TRUE(r.isValid());
    EXPECT_TRUE(r->queuedRemote);
    EXPECT_FALSE(r->ran);
  };

  List<String> log;
  SectorStepInput in;
  runStep(in, loggingHooks(log, b));
  EXPECT_EQ(b.outbox.items.size(), 1u);
  EXPECT_EQ(b.inbox.pending.size(), 0u);
  EXPECT_EQ(b.inboxDrained, 0u);
}

TEST(SectorCallBinderTest, SameSectorCallScriptRunsInline) {
  clearSectorMsgBinding();
  ObjectScriptCallGuard guard(11, Vec2I(1, 1), 4);
  EXPECT_TRUE(sectorMsgBindingActive());
  auto target = sectorIndexForTile(Vec2I(2, 2));
  int32_t rx = 0, ry = 0;
  regionCoordsForSector(target, rx, ry);
  auto r = routeSectorMsg(CallKind::CallScript, 22, target, rx, ry, SectorPresence::Active,
      "transferUtil.sendContainerInputs", Json());
  ASSERT_TRUE(r.isValid());
  EXPECT_TRUE(r->ran);
  EXPECT_FALSE(r->queuedRemote);
  EXPECT_EQ(guard.binder().outbox.items.size(), 0u);
  EXPECT_EQ(sectorMsgBindingContext().depth, 1u);
}

TEST(SectorCallBinderTest, SameRegionOtherSectorStillInline) {
  clearSectorMsgBinding();
  ObjectScriptCallGuard guard(11, Vec2I(1, 1), 4);
  auto target = sectorIndexForTile(Vec2I(32, 0));
  int32_t rx = 0, ry = 0;
  regionCoordsForSector(target, rx, ry);
  auto r = routeSectorMsg(CallKind::CallScript, 22, target, rx, ry, SectorPresence::Active, "fn", Json());
  ASSERT_TRUE(r.isValid());
  EXPECT_TRUE(r->ran);
  EXPECT_FALSE(r->queuedRemote);
}

TEST(SectorCallBinderTest, CrossRegionCallScriptDoesNotRun) {
  clearSectorMsgBinding();
  ObjectScriptCallGuard guard(11, Vec2I(1, 1), 4);
  auto target = sectorIndexForTile(Vec2I(64, 0));
  int32_t rx = 0, ry = 0;
  regionCoordsForSector(target, rx, ry);
  auto r = routeSectorMsg(CallKind::CallScript, 22, target, rx, ry, SectorPresence::Active, "fn", Json());
  ASSERT_TRUE(r.isValid());
  EXPECT_FALSE(r->ran);
  EXPECT_TRUE(r->queuedRemote);
  EXPECT_EQ(guard.binder().outbox.items.size(), 1u);
  EXPECT_EQ(guard.binder().outbox.items[0].messageName, String("fn"));
}

TEST(SectorCallBinderTest, GuardClearsTls) {
  clearSectorMsgBinding();
  {
    ObjectScriptCallGuard guard(11, Vec2I(0, 0), 1);
    EXPECT_TRUE(sectorMsgBindingActive());
  }
  EXPECT_FALSE(sectorMsgBindingActive());
}

TEST(SectorCallBinderTest, InnerGuardRestoresOuterTls) {
  clearSectorMsgBinding();
  ObjectScriptCallGuard outer(11, Vec2I(0, 0), 1);
  ASSERT_TRUE(sectorMsgBindingActive());
  EXPECT_EQ(sectorMsgBindingContext().sourceId, 11);
  auto* outerInbox = sectorMsgBindingContext().inbox;
  auto* outerOutbox = sectorMsgBindingContext().outbox;
  ASSERT_EQ(outerInbox, &outer.binder().inbox);
  ASSERT_EQ(outerOutbox, &outer.binder().outbox);

  {
    ObjectScriptCallGuard inner(22, Vec2I(2, 2), 2);
    EXPECT_TRUE(sectorMsgBindingActive());
    EXPECT_EQ(sectorMsgBindingContext().sourceId, 22);
    EXPECT_EQ(sectorMsgBindingContext().inbox, &inner.binder().inbox);
    EXPECT_NE(sectorMsgBindingContext().inbox, outerInbox);
  }

  EXPECT_TRUE(sectorMsgBindingActive());
  EXPECT_EQ(sectorMsgBindingContext().sourceId, 11);
  EXPECT_EQ(sectorMsgBindingContext().step, 1u);
  EXPECT_EQ(sectorMsgBindingContext().inbox, outerInbox);
  EXPECT_EQ(sectorMsgBindingContext().outbox, outerOutbox);
}

TEST(SectorCallBinderTest, InnerGuardRestoresOuterTlsAfterException) {
  clearSectorMsgBinding();
  ObjectScriptCallGuard outer(11, Vec2I(0, 0), 1);
  auto* outerInbox = sectorMsgBindingContext().inbox;

  try {
    ObjectScriptCallGuard inner(22, Vec2I(2, 2), 2);
    EXPECT_EQ(sectorMsgBindingContext().sourceId, 22);
    throw std::runtime_error("script failed");
  } catch (std::runtime_error const&) {
  }

  EXPECT_TRUE(sectorMsgBindingActive());
  EXPECT_EQ(sectorMsgBindingContext().sourceId, 11);
  EXPECT_EQ(sectorMsgBindingContext().inbox, outerInbox);
  EXPECT_EQ(sectorMsgBindingContext().inbox, &outer.binder().inbox);
}

TEST(SectorCallBinderTest, OffPathRunStepIfOnSkipsBinder) {
  clearSectorMsgBinding();
  SectorCallBinder b;
  fillBase(b);
  uint32_t bodyRuns = 0;
  b.scriptsBody = [&] { ++bodyRuns; };
  b.handler = [&](SectorCall const&) {};

  List<String> log;
  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStepIfOn(/*regionalSimOff=*/true, in, loggingHooks(log, b));
  EXPECT_TRUE(r.phases.empty());
  EXPECT_EQ(b.scriptsBoundActivations, 0u);
  EXPECT_EQ(b.inboxDrained, 0u);
  EXPECT_EQ(bodyRuns, 0u);
  EXPECT_TRUE(log.empty());
}
