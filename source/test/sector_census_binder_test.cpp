#include "gtest/gtest.h"

#include "StarSectorCensusBinder.hpp"

using namespace Star;

namespace {

CensusEntry makeEntry(int64_t id, SectorIndex sector, Vec2I tile, String name = "obj") {
  CensusEntry e;
  e.entityId = id;
  e.sector = sector;
  e.tile = tile;
  e.objectName = std::move(name);
  return e;
}

} // namespace

TEST(SectorCensusBinderTest, B1VisibleEmptyThenSwap) {
  SectorCensusBinder b;
  EXPECT_EQ(censusVisibleSnap(b).entries.size(), 0u);
  EXPECT_EQ(censusVisibleSnap(b).step, 0u);

  List<CensusEntry> raw;
  raw.append(makeEntry(1, {0, 0}, {10, 10}));
  censusPublishSwap(b, 0, std::move(raw));

  auto const& vis = censusVisibleSnap(b);
  EXPECT_EQ(vis.step, 0u);
  ASSERT_EQ(vis.entries.size(), 1u);
  EXPECT_EQ(vis.entries[0].entityId, 1);
}

TEST(SectorCensusBinderTest, B2MidStepExportNotVisibleUntilPublish) {
  SectorCensusBinder b;
  List<CensusEntry> first;
  first.append(makeEntry(1, {0, 0}, {10, 10}));
  censusPublishSwap(b, 0, std::move(first));

  // Mid-step: build next raw with new publicFields; visible must stay N-1 until swap.
  JsonObject fields;
  fields["k"] = 7;
  auto mid = entryFromObjectExport(1, {0, 0}, {10, 10}, "obj", fields);
  EXPECT_TRUE(censusVisibleSnap(b).entries[0].publicFields.empty());

  List<CensusEntry> next;
  next.append(std::move(mid));
  censusPublishSwap(b, 1, std::move(next));

  ASSERT_EQ(censusVisibleSnap(b).entries.size(), 1u);
  EXPECT_EQ(censusVisibleSnap(b).entries[0].publicFields.get("k").toInt(), 7);
  EXPECT_EQ(censusVisibleSnap(b).step, 1u);
}

TEST(SectorCensusBinderTest, B3CollectActiveOmitsTilesBeforePublish) {
  SectorCensusBinder b;
  List<CensusTaggedEntry> tagged;
  CensusTaggedEntry tiles;
  tiles.entry = makeEntry(9, {0, 0}, {5, 5});
  tiles.presence = SectorPresence::Tiles;
  tagged.append(tiles);

  auto collected = collectActive(tagged);
  EXPECT_EQ(collected.size(), 0u);
  censusPublishSwap(b, 1, std::move(collected));
  EXPECT_EQ(censusVisibleSnap(b).entries.size(), 0u);
}

TEST(SectorCensusBinderTest, B4SequentialPublishKeepsOldCopy) {
  SectorCensusBinder b;
  List<CensusEntry> raw0;
  raw0.append(makeEntry(1, {0, 0}, {10, 10}));
  censusPublishSwap(b, 0, std::move(raw0));
  auto old = b.visible;
  ASSERT_TRUE(old);
  EXPECT_EQ(old->step, 0u);

  List<CensusEntry> raw1;
  raw1.append(makeEntry(2, {0, 0}, {20, 20}));
  censusPublishSwap(b, 1, std::move(raw1));

  EXPECT_EQ(censusVisibleSnap(b).step, 1u);
  ASSERT_EQ(censusVisibleSnap(b).entries.size(), 1u);
  EXPECT_EQ(censusVisibleSnap(b).entries[0].entityId, 2);

  EXPECT_EQ(old->step, 0u);
  ASSERT_EQ(old->entries.size(), 1u);
  EXPECT_EQ(old->entries[0].entityId, 1);
}

TEST(SectorCensusBinderTest, B6EntryFromObjectExportOpaque) {
  JsonObject fields;
  fields["k"] = true;
  auto e = entryFromObjectExport(3, {1, 1}, {4, 5}, "lamp", fields);
  EXPECT_EQ(e.entityId, 3);
  EXPECT_EQ(e.sector.sx, 1);
  EXPECT_EQ(e.tile[0], 4);
  EXPECT_EQ(e.objectName, "lamp");
  EXPECT_TRUE(e.publicFields.get("k").toBool());
}
