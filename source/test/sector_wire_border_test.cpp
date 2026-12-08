#include "gtest/gtest.h"

#include "StarSectorWireBorder.hpp"

#include <map>
#include <utility>

using namespace Star;

namespace {

BorderDecision expectFields(SectorPresence presence, bool interest) {
  SectorPresenceView v;
  v.sector = {1, 2};
  v.presence = presence;
  v.timeToLive = 10;
  return decide(v, interest);
}

struct FakeSector {
  uint64_t ttl = 0;
  bool noneLoadLevel = false;
};

// Storage double for noteWireInterest policy (W-st owns the real method).
struct FakeWireInterestStorage {
  std::map<std::pair<int32_t, int32_t>, FakeSector> sectors;
  uint32_t loadSectorCalls = 0;
  uint64_t randomizedCap = 40;

  void noteWireInterest(WireInterest const& interest) {
    auto key = std::make_pair(interest.sector.sx, interest.sector.sy);
    auto it = sectors.find(key);
    if (it == sectors.end())
      return; // do not create
    if (it->second.noneLoadLevel)
      return; // do not raise load level / loadSector
    it->second.ttl = wireInterestTtl(it->second.ttl, interest.desiredTtl, randomizedCap);
  }
};

}

TEST(SectorWireBorderTest, B1_ActiveNoInterest) {
  auto d = expectFields(SectorPresence::Active, false);
  EXPECT_TRUE(d.evaluable);
  EXPECT_TRUE(d.readable);
  EXPECT_TRUE(d.keepConnection);
  EXPECT_FALSE(d.staleInput);
  EXPECT_FALSE(d.ticket);
  EXPECT_TRUE(d.queueSectorCall);
}

TEST(SectorWireBorderTest, B2_TilesNoInterest) {
  auto d = expectFields(SectorPresence::Tiles, false);
  EXPECT_FALSE(d.evaluable);
  EXPECT_TRUE(d.readable);
  EXPECT_TRUE(d.keepConnection);
  EXPECT_TRUE(d.staleInput);
  EXPECT_FALSE(d.ticket);
  EXPECT_FALSE(d.queueSectorCall);
}

TEST(SectorWireBorderTest, B3_NoneWithInterest) {
  auto d = expectFields(SectorPresence::None, true);
  EXPECT_FALSE(d.evaluable);
  EXPECT_FALSE(d.readable);
  EXPECT_TRUE(d.keepConnection);
  EXPECT_TRUE(d.staleInput);
  EXPECT_TRUE(d.ticket);
  EXPECT_FALSE(d.queueSectorCall);
}

TEST(SectorWireBorderTest, B4_EntitiesIncompleteWithInterest) {
  auto d = expectFields(SectorPresence::EntitiesIncomplete, true);
  EXPECT_FALSE(d.evaluable);
  EXPECT_TRUE(d.readable);
  EXPECT_TRUE(d.keepConnection);
  EXPECT_TRUE(d.staleInput);
  EXPECT_TRUE(d.ticket);
  EXPECT_FALSE(d.queueSectorCall);
}

TEST(SectorWireBorderTest, B5_ActiveWithInterestNoTicket) {
  auto d = expectFields(SectorPresence::Active, true);
  EXPECT_TRUE(d.evaluable);
  EXPECT_TRUE(d.readable);
  EXPECT_TRUE(d.keepConnection);
  EXPECT_FALSE(d.staleInput);
  EXPECT_FALSE(d.ticket);
  EXPECT_TRUE(d.queueSectorCall);
}

TEST(SectorWireBorderTest, DecideHasNoLoadPointer) {
  // Acceptance #2: decide cannot call loadSector — no world pointer in signature.
  SectorPresenceView v{{0, 0}, SectorPresence::None, 0};
  auto d = decide(v, false);
  EXPECT_TRUE(d.keepConnection);
  EXPECT_FALSE(d.evaluable);
}

TEST(SectorWireBorderTest, InterestFlagDefaultFalse) {
  EXPECT_FALSE(WiringBorderInterestDefault);
}

TEST(SectorWireBorderTest, WireInterestTtlNeverLowers) {
  EXPECT_EQ(wireInterestTtl(10, 40, 40), 40u);
  EXPECT_EQ(wireInterestTtl(80, 40, 40), 80u);
  EXPECT_EQ(wireInterestTtl(10, 100, 40), 40u);
}

TEST(SectorWireBorderTest, FakeStorageNoteWireInterest) {
  FakeWireInterestStorage store;
  store.sectors[{5, 5}] = FakeSector{10, false};

  SectorPresenceView remote{{5, 5}, SectorPresence::Tiles, 10};
  auto d = decide(remote, true);
  ASSERT_TRUE(d.ticket);
  auto interest = wireInterestFrom(d, remote, store.randomizedCap);
  ASSERT_TRUE(interest);
  store.noteWireInterest(*interest);
  EXPECT_EQ(store.loadSectorCalls, 0u);
  auto key55 = std::make_pair(5, 5);
  EXPECT_EQ(store.sectors[key55].ttl, 40u);

  // Larger TTL stays.
  store.sectors[key55].ttl = 80;
  store.noteWireInterest(*interest);
  EXPECT_EQ(store.sectors[key55].ttl, 80u);

  // Missing sector: no create.
  WireInterest missing{{9, 9}, 40};
  store.noteWireInterest(missing);
  auto key99 = std::make_pair(9, 9);
  EXPECT_EQ(store.sectors.count(key99), 0u);

  // None load level: do not call loadSectorToLevel; double skips TTL apply.
  auto key11 = std::make_pair(1, 1);
  store.sectors[key11] = FakeSector{5, true};
  WireInterest noneInterest{{1, 1}, 40};
  store.noteWireInterest(noneInterest);
  EXPECT_EQ(store.sectors[key11].ttl, 5u);
  EXPECT_EQ(store.loadSectorCalls, 0u);
}

TEST(SectorWireBorderTest, SectorIndexForTile) {
  auto s = sectorIndexForTile(Vec2I(0, 0));
  EXPECT_EQ(s.sx, 0);
  EXPECT_EQ(s.sy, 0);
  s = sectorIndexForTile(Vec2I(32, 64));
  EXPECT_EQ(s.sx, 1);
  EXPECT_EQ(s.sy, 2);
}
