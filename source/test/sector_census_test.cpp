#include "gtest/gtest.h"

#include "StarSectorCensus.hpp"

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

TEST(SectorCensusTest, Q1TwoEntriesOrdered) {
  List<CensusEntry> raw;
  raw.append(makeEntry(2, {1, 0}, {40, 10}));
  raw.append(makeEntry(1, {0, 0}, {10, 10}));

  auto snap = publish(std::move(raw), 1, 4096);
  EXPECT_FALSE(snap.truncated);
  ASSERT_EQ(snap.entries.size(), 2u);
  EXPECT_EQ(snap.entries[0].entityId, 1);
  EXPECT_EQ(snap.entries[1].entityId, 2);

  CensusQuery q;
  q.rect = RectI(0, 0, 64, 32);
  q.ceiling = 4096;
  auto hit = query(snap, q, WorldGeometry());
  ASSERT_EQ(hit.entries.size(), 2u);
  EXPECT_EQ(hit.entries[0].entityId, 1);
  EXPECT_EQ(hit.entries[1].entityId, 2);
  EXPECT_FALSE(hit.truncated);
}

TEST(SectorCensusTest, Q2SnapshotStepIsolation) {
  List<CensusEntry> raw4;
  raw4.append(makeEntry(1, {0, 0}, {10, 10}));
  auto snap4 = publish(std::move(raw4), 4, 4096);

  List<CensusEntry> raw5;
  auto e = makeEntry(1, {0, 0}, {10, 10});
  e.publicFields["charge"] = 1;
  raw5.append(std::move(e));
  auto snap5 = publish(std::move(raw5), 5, 4096);

  CensusQuery q;
  q.rect = RectI(0, 0, 32, 32);
  q.ceiling = 4096;

  auto hitOld = query(snap4, q, WorldGeometry());
  ASSERT_EQ(hitOld.entries.size(), 1u);
  EXPECT_TRUE(hitOld.entries[0].publicFields.empty());

  auto hitNew = query(snap5, q, WorldGeometry());
  ASSERT_EQ(hitNew.entries.size(), 1u);
  EXPECT_EQ(hitNew.entries[0].publicFields.get("charge").toInt(), 1);
}

TEST(SectorCensusTest, Q3CollectActiveOmitsTiles) {
  List<CensusTaggedEntry> tagged;
  CensusTaggedEntry tiles;
  tiles.entry = makeEntry(9, {0, 0}, {5, 5});
  tiles.presence = SectorPresence::Tiles;
  tagged.append(tiles);

  auto collected = collectActive(tagged);
  EXPECT_EQ(collected.size(), 0u);

  auto snap = publish(std::move(collected), 1, 4096);
  EXPECT_EQ(snap.entries.size(), 0u);
}

TEST(SectorCensusTest, Q4EmptyRect) {
  List<CensusEntry> raw;
  raw.append(makeEntry(1, {0, 0}, {10, 10}));
  auto snap = publish(std::move(raw), 1, 4096);

  CensusQuery q;
  q.rect = RectI();
  q.ceiling = 4096;
  auto hit = query(snap, q, WorldGeometry(256, 128));
  EXPECT_EQ(hit.entries.size(), 0u);
  EXPECT_FALSE(hit.truncated);
}

TEST(SectorCensusTest, Q5WrapReturnsBothSides) {
  unsigned width = 64;
  unsigned height = 32;
  WorldGeometry geometry(width, height);

  List<CensusEntry> raw;
  raw.append(makeEntry(1, {0, 0}, {0, 10}));
  raw.append(makeEntry(2, {1, 0}, {(int)width - 1, 10}));
  auto snap = publish(std::move(raw), 1, 4096);

  // Rectangle crossing the wrap: last two tiles and first two tiles.
  CensusQuery q;
  q.rect = RectI((int)width - 2, 0, (int)width + 2, 32);
  q.ceiling = 4096;
  auto hit = query(snap, q, geometry);
  ASSERT_EQ(hit.entries.size(), 2u);
  EXPECT_EQ(hit.entries[0].entityId, 1);
  EXPECT_EQ(hit.entries[1].entityId, 2);
}

TEST(SectorCensusTest, Q6CeilingTruncates) {
  List<CensusEntry> raw;
  for (int i = 0; i < 4097; ++i)
    raw.append(makeEntry(i, {i / 32, 0}, {i % 32, 0}));

  auto snap = publish(std::move(raw), 1, 4096);
  EXPECT_EQ(snap.entries.size(), 4096u);
  EXPECT_TRUE(snap.truncated);
}

TEST(SectorCensusTest, Q7PublicFieldsOpaque) {
  List<CensusEntry> raw;
  auto e = makeEntry(1, {0, 0}, {3, 4}, "relay");
  e.publicFields["charge"] = 7;
  raw.append(std::move(e));
  auto snap = publish(std::move(raw), 1, 4096);

  CensusQuery q;
  q.rect = RectI(0, 0, 16, 16);
  q.ceiling = 4096;
  auto hit = query(snap, q, WorldGeometry());
  ASSERT_EQ(hit.entries.size(), 1u);
  EXPECT_EQ(hit.entries[0].publicFields.get("charge").toInt(), 7);
  EXPECT_EQ(hit.entries[0].objectName, String("relay"));
}
