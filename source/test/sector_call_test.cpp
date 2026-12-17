#include "gtest/gtest.h"

#include "StarSectorCall.hpp"

#include <map>

using namespace Star;

namespace {

SectorCall makeCall(SectorIndex sourceSector, int32_t sourceRegionX, int32_t sourceRegionY,
    SectorIndex targetSector, int32_t targetRegionX, int32_t targetRegionY, uint8_t depth = 1) {
  SectorCall call;
  call.step = 1;
  call.sourceId = 10;
  call.sourceSector = sourceSector;
  call.sourceRegionX = sourceRegionX;
  call.sourceRegionY = sourceRegionY;
  call.targetId = 20;
  call.targetSector = targetSector;
  call.targetRegionX = targetRegionX;
  call.targetRegionY = targetRegionY;
  call.kind = CallKind::SendMessage;
  call.messageName = "ping";
  call.args = Json();
  call.depth = depth;
  return call;
}

} // namespace

TEST(SectorCallTest, C1SameSectorDepth1Runs) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  std::map<std::pair<int32_t, int32_t>, int> writes;

  auto call = makeCall({0, 0}, 0, 0, {0, 0}, 0, 0, 1);
  auto result = submit(call, SectorPresence::Active, inbox, outbox, 0, 2);
  EXPECT_TRUE(result.ran);
  EXPECT_FALSE(result.queuedRemote);
  EXPECT_FALSE(result.dropped);
  EXPECT_FALSE(result.rejected);
  EXPECT_EQ(inbox.pending.size(), 0u);
  EXPECT_EQ(outbox.items.size(), 0u);

  if (result.ran)
    writes[{call.targetSector.sx, call.targetSector.sy}] += 1;
  int writesSame = writes[std::make_pair(0, 0)];
  EXPECT_EQ(writesSame, 1);
}

TEST(SectorCallTest, C2SameRegionNeighborWritesTarget) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  std::map<std::pair<int32_t, int32_t>, int> writes;

  auto call = makeCall({0, 0}, 0, 0, {1, 0}, 0, 0, 1);
  auto result = submit(call, SectorPresence::Active, inbox, outbox, 0, 2);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(inbox.pending.size(), 0u);
  EXPECT_EQ(outbox.items.size(), 0u);

  if (result.ran)
    writes[{call.targetSector.sx, call.targetSector.sy}] += 1;
  int writesNeighbor = writes[std::make_pair(1, 0)];
  int writesSource = writes[std::make_pair(0, 0)];
  EXPECT_EQ(writesNeighbor, 1);
  EXPECT_EQ(writesSource, 0);
}

TEST(SectorCallTest, C3Depth2QueuesLocalInbox) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  int handlerRuns = 0;

  auto call = makeCall({0, 0}, 0, 0, {0, 0}, 0, 0, 2);
  auto result = submit(call, SectorPresence::Active, inbox, outbox, 0, 2);
  EXPECT_FALSE(result.ran);
  EXPECT_EQ(inbox.pending.size(), 1u);
  EXPECT_EQ(outbox.items.size(), 0u);
  if (result.ran)
    ++handlerRuns;
  EXPECT_EQ(handlerRuns, 0);
}

TEST(SectorCallTest, C4OtherRegionQueuesOutbox) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  int handlerRuns = 0;

  auto call = makeCall({0, 0}, 0, 0, {2, 0}, 1, 0, 1);
  auto result = submit(call, SectorPresence::Active, inbox, outbox, 0, 2);
  EXPECT_FALSE(result.ran);
  EXPECT_TRUE(result.queuedRemote);
  EXPECT_TRUE(result.value.isNull());
  EXPECT_EQ(outbox.items.size(), 1u);
  EXPECT_EQ(inbox.pending.size(), 0u);
  if (result.ran)
    ++handlerRuns;
  EXPECT_EQ(handlerRuns, 0);
}

TEST(SectorCallTest, C5TilesDropsWithoutQueueGrowth) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;

  auto call = makeCall({0, 0}, 0, 0, {1, 0}, 0, 0, 1);
  auto result = submit(call, SectorPresence::Tiles, inbox, outbox, 0, 2);
  EXPECT_TRUE(result.dropped);
  EXPECT_FALSE(result.ran);
  EXPECT_EQ(outbox.items.size(), 0u);
  EXPECT_EQ(inbox.pending.size(), 0u);
}

TEST(SectorCallTest, C6CapRejectsWithoutGrowingQueues) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;

  auto prior = makeCall({0, 0}, 0, 0, {0, 0}, 0, 0, 2);
  submit(prior, SectorPresence::Active, inbox, outbox, 0, 2);
  size_t inboxBefore = inbox.pending.size();
  size_t outboxBefore = outbox.items.size();

  auto call = makeCall({0, 0}, 0, 0, {0, 0}, 0, 0, 1);
  auto result = submit(call, SectorPresence::Active, inbox, outbox, 2, 2);
  EXPECT_TRUE(result.rejected);
  EXPECT_FALSE(result.ran);
  EXPECT_EQ(inbox.pending.size(), inboxBefore);
  EXPECT_EQ(outbox.items.size(), outboxBefore);
}

TEST(SectorCallTest, C7DrainDoesNotReenterSameDrain) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;

  auto first = makeCall({0, 0}, 0, 0, {0, 0}, 0, 0, 2);
  first.messageName = "first";
  inbox.pending.append(first);

  int firstHandlerRuns = 0;
  auto drained = drainLocalInbox(inbox);
  EXPECT_EQ(drained.size(), 1u);
  EXPECT_EQ(inbox.pending.size(), 0u);

  for (auto const& item : drained) {
    ++firstHandlerRuns;
    auto nested = makeCall({0, 0}, 0, 0, {0, 0}, 0, 0, 2);
    nested.messageName = "nested";
    auto nestedResult = submit(nested, SectorPresence::Active, inbox, outbox, 0, 2);
    EXPECT_FALSE(nestedResult.ran);
  }

  EXPECT_EQ(firstHandlerRuns, 1);
  EXPECT_EQ(inbox.pending.size(), 1u);
  EXPECT_EQ(inbox.pending[0].messageName, String("nested"));
}

TEST(SectorCallTest, C8TwoOutboxesNoWait) {
  LocalInbox inboxA;
  CrossRegionOutbox outboxA;
  LocalInbox inboxB;
  CrossRegionOutbox outboxB;

  auto aToB = makeCall({0, 0}, 0, 0, {2, 0}, 1, 0, 1);
  auto bToA = makeCall({2, 0}, 1, 0, {0, 0}, 0, 0, 1);

  auto ra = submit(aToB, SectorPresence::Active, inboxA, outboxA, 0, 2);
  auto rb = submit(bToA, SectorPresence::Active, inboxB, outboxB, 0, 2);

  EXPECT_TRUE(ra.queuedRemote);
  EXPECT_TRUE(rb.queuedRemote);
  EXPECT_EQ(outboxA.items.size(), 1u);
  EXPECT_EQ(outboxB.items.size(), 1u);
  EXPECT_FALSE(ra.ran);
  EXPECT_FALSE(rb.ran);
}

TEST(SectorCallTest, NoneAndIncompleteAlsoDrop) {
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  auto call = makeCall({0, 0}, 0, 0, {0, 0}, 0, 0, 1);

  auto dropNone = submit(call, SectorPresence::None, inbox, outbox, 0, 2);
  auto dropIncomplete = submit(call, SectorPresence::EntitiesIncomplete, inbox, outbox, 0, 2);
  EXPECT_TRUE(dropNone.dropped);
  EXPECT_TRUE(dropIncomplete.dropped);
  EXPECT_EQ(inbox.pending.size(), 0u);
  EXPECT_EQ(outbox.items.size(), 0u);
}
