#include "gtest/gtest.h"

#include "StarSectorMsgBinding.hpp"

using namespace Star;

TEST(SectorMsgBindingTest, OffInactiveNeverSubmits) {
  clearSectorMsgBinding();
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  // Context left inactive — route must be none even if queues exist.
  auto r = routeSectorMsg(CallKind::SendMessage, 2, {0, 0}, 0, 0, SectorPresence::Active, "ping", Json());
  EXPECT_TRUE(r.isNothing());
  EXPECT_EQ(inbox.pending.size(), 0u);
  EXPECT_EQ(outbox.items.size(), 0u);
}

TEST(SectorMsgBindingTest, OnSameRegionDepth1Ran) {
  clearSectorMsgBinding();
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  SectorMsgBindingContext ctx;
  ctx.active = true;
  ctx.step = 7;
  ctx.sourceId = 1;
  ctx.sourceSector = {0, 0};
  ctx.sourceRegionX = 0;
  ctx.sourceRegionY = 0;
  ctx.inbox = &inbox;
  ctx.outbox = &outbox;
  ctx.cap = 8;
  setSectorMsgBinding(ctx);

  auto r = routeSectorMsg(CallKind::SendMessage, 2, {1, 0}, 0, 0, SectorPresence::Active, "ping", Json(1));
  ASSERT_TRUE(r.isValid());
  EXPECT_TRUE(r->ran);
  EXPECT_FALSE(r->queuedRemote);
  EXPECT_EQ(inbox.pending.size(), 0u);
  EXPECT_EQ(outbox.items.size(), 0u);
  clearSectorMsgBinding();
}

TEST(SectorMsgBindingTest, OnCrossRegionQueuesOutbox) {
  clearSectorMsgBinding();
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  SectorMsgBindingContext ctx;
  ctx.active = true;
  ctx.step = 7;
  ctx.sourceId = 1;
  ctx.sourceSector = {0, 0};
  ctx.sourceRegionX = 0;
  ctx.sourceRegionY = 0;
  ctx.inbox = &inbox;
  ctx.outbox = &outbox;
  setSectorMsgBinding(ctx);

  auto r = routeSectorMsg(CallKind::CallScript, 9, {4, 0}, 2, 0, SectorPresence::Active, "fn", Json());
  ASSERT_TRUE(r.isValid());
  EXPECT_FALSE(r->ran);
  EXPECT_TRUE(r->queuedRemote);
  EXPECT_EQ(outbox.items.size(), 1u);
  EXPECT_EQ(outbox.items[0].kind, CallKind::CallScript);
  clearSectorMsgBinding();
}

TEST(SectorMsgBindingTest, RegionCoordsFloor) {
  int32_t rx = 0, ry = 0;
  regionCoordsForSector({0, 0}, rx, ry);
  EXPECT_EQ(rx, 0);
  EXPECT_EQ(ry, 0);
  regionCoordsForSector({2, 3}, rx, ry);
  EXPECT_EQ(rx, 1);
  EXPECT_EQ(ry, 1);
  regionCoordsForSector({-1, -2}, rx, ry);
  EXPECT_EQ(rx, -1);
  EXPECT_EQ(ry, -1);
}
