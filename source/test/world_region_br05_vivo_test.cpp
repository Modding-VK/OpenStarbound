#include "StarWorldRegionBr05VivoHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

List<WorldRegionInterestRequest> tilesBatch(Vec2U origin, Vec2U size) {
  List<WorldRegionInterestRequest> out;
  for (unsigned y = 0; y < size[1]; ++y) {
    for (unsigned x = 0; x < size[0]; ++x)
      out.append(WorldRegionInterestRequest{{origin[0] + x, origin[1] + y}, WorldRegionMemberLevel::Tiles});
  }
  return out;
}

}

TEST(WorldRegionBr05VivoTest, Flags_V3Harness_NoGui_NoDense_NoSockets) {
  EXPECT_FALSE(WorldRegionBr05VivoFlags::V3MultiplayerOut);
  EXPECT_TRUE(WorldRegionBr05VivoFlags::V3FakePeerHarness);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::RequiresGui);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::OpensMultiplayer);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldRegionFakePeerTransport::exposesOsSockets());
  EXPECT_FALSE(WorldRegionFakePeerMpHost::ExposesOsSockets);
  EXPECT_FALSE(WorldRegionFakeScratchWorldHost::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionFakeScratchWorldHost::OpensSqlite);
  EXPECT_FALSE(WorldRegionFakeHeadlessWstHost::ConstructsWorldServerThread);
}

TEST(WorldRegionBr05VivoTest, V1_FakeScratchCaptureStoreConsume) {
  WorldRegionFakeScratchWorldHost host(91, partition(), true);

  WorldRegionBr05VivoV1Request req;
  req.scratchPath = "scratch-br05-vivo-fake.world";
  req.sectors = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
  req.captureStep = 3;
  req.wipeAfter = true;
  req.consumeByActiveOwner = true;

  auto result = WorldRegionBr05VivoV1Driver::runFake(host, req);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_TRUE(result.opened);
  EXPECT_EQ(4u, result.sectorsReady);
  EXPECT_GE(result.snapshotsCaptured, 1u);
  EXPECT_GE(result.versionsStored, 1u);
  EXPECT_GE(result.consumed, 1u);
  EXPECT_EQ(0u, result.consumeRejected);
  EXPECT_EQ(1u, result.ownersAfter);
  EXPECT_TRUE(result.closed);
  EXPECT_TRUE(result.wiped);
  EXPECT_FALSE(host.scratchOpen());
  EXPECT_TRUE(host.scratchPath().empty());
}

TEST(WorldRegionBr05VivoTest, V1_EmptyPathRefused) {
  WorldRegionFakeScratchWorldHost host(91, partition(), true);
  WorldRegionBr05VivoV1Request req;
  req.scratchPath = "";
  req.sectors = {{0, 0}};
  auto result = WorldRegionBr05VivoV1Driver::runFake(host, req);
  EXPECT_FALSE(result.opened);
  EXPECT_EQ(0u, result.snapshotsCaptured);
}

// A4-D3: close without wipe → AdoptKeepFile reopen (no mid wipeScratch).
TEST(WorldRegionBr05VivoTest, V1_D3_AdoptKeepFileReopen_NoWipeMid) {
  WorldRegionFakeScratchWorldHost host(91, partition(), true);
  String const path = "scratch-br05-d3-reopen.world";

  ASSERT_TRUE(host.openScratch(path, WorldRegionBr05ScratchOpenMode::CreateWipe));
  EXPECT_TRUE(host.ensureSectorLoaded({0, 0}));
  auto frame1 = host.captureRegionalSnapshots(1);
  ASSERT_TRUE((bool)frame1);
  EXPECT_GE(frame1->size(), 1u);
  ASSERT_TRUE(host.closeScratch());
  EXPECT_TRUE(host.filePresent());
  EXPECT_FALSE(host.scratchOpen());

  // Mid wipe would clear filePresent → AdoptKeepFile must fail; we do not wipe mid.
  ASSERT_TRUE(host.openScratch(path, WorldRegionBr05ScratchOpenMode::AdoptKeepFile));
  EXPECT_TRUE(host.scratchOpen());
  EXPECT_EQ(path, host.scratchPath());
  EXPECT_TRUE(host.ensureSectorLoaded({0, 0}));
  auto frame2 = host.captureRegionalSnapshots(2);
  ASSERT_TRUE((bool)frame2);
  EXPECT_GE(frame2->size(), 1u);
  ASSERT_TRUE(host.closeScratch());

  // Wipe only after reopen check (cleanup).
  ASSERT_TRUE(host.wipeScratch());
  EXPECT_FALSE(host.filePresent());
  EXPECT_FALSE(host.openScratch(path, WorldRegionBr05ScratchOpenMode::AdoptKeepFile));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, V2_FakeHeadlessTicksInterestLoadShadow) {
  WorldRegionFakeHeadlessWstHost host(91, partition(), true);

  WorldRegionBr05VivoV2Request req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
  req.ticks = 2;
  req.captureSnapshots = true;
  req.consumeByActiveOwner = true;

  auto result = WorldRegionBr05VivoV2Driver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_EQ(2u, result.ticksRan);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_GE(result.noted, 4u);
  EXPECT_GE(result.promoted, 4u);
  EXPECT_GE(result.snapshotsCaptured, 1u);
  EXPECT_GE(result.versionsStored, 1u);
  EXPECT_GE(result.consumed, 1u);
  EXPECT_EQ(1u, result.ownersAfter);
  EXPECT_EQ(host.loadShadow().loadLevel({0, 0}), WorldRegionSectorLoadLevel::Tiles);
}

TEST(WorldRegionBr05VivoTest, V2_LiveUpdateHookDefaultsZeroOnFake) {
  WorldRegionFakeHeadlessWstHost host(91, partition(), true);
  EXPECT_EQ(0u, host.liveUpdateOnce(1.f / 60.f));
}

TEST(WorldRegionBr05VivoTest, V3_C1_C2_FakePeerConfigAndCrossOp) {
  WorldRegionFakePeerMpHost host(701, 702, WorldGeometry(256, 128));
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakePeer, host.surface());
  EXPECT_EQ(2u, host.transport().peerCount());

  WorldRegionBr05VivoV3Request req;
  req.seedSectors = {{0, 0}, {2, 0}};
  req.logicalStep = 1;
  req.mode = WorldRegionBr05VivoV3Mode::Both;
  req.exercisePartition = false;

  auto result = WorldRegionBr05VivoV3Driver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakePeer, result.surface);
  EXPECT_EQ(2u, result.peerCount);
  EXPECT_FALSE(result.socketsExposed);
  EXPECT_FALSE(result.opensMultiplayer);
  EXPECT_TRUE(result.configSyncOk);
  EXPECT_TRUE(result.heldEquivalent);
  EXPECT_TRUE(result.crossOpOk);
  EXPECT_GE(result.installedCountA, 2u);
}

TEST(WorldRegionBr05VivoTest, V3_C3_PartitionDropsConfigHealDoesNotInvent) {
  WorldRegionFakePeerMpHost host(711, 712, WorldGeometry(256, 128));

  WorldRegionBr05VivoV3Request req;
  req.seedSectors = {{0, 0}, {2, 0}};
  req.mode = WorldRegionBr05VivoV3Mode::ConfigSync;
  req.exercisePartition = true;

  auto result = WorldRegionBr05VivoV3Driver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_TRUE(result.partitionDropped);
  EXPECT_TRUE(result.configSyncOk);
  EXPECT_TRUE(result.heldEquivalent);
}

TEST(WorldRegionBr05VivoTest, V3_C4_CloudSafeFlags) {
  EXPECT_FALSE(WorldRegionFakePeerTransport::exposesOsSockets());
  EXPECT_FALSE(WorldRegionOpsM100::exposesLiveNetworkApi());
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::OpensSqlite);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::OpensMultiplayer);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::V3MultiplayerOut);
  EXPECT_TRUE(WorldRegionBr05VivoFlags::V3FakePeerHarness);
}

TEST(WorldRegionBr05VivoTest, V3_ProbeContract_NoHardcodedOut) {
  WorldRegionFakePeerMpHost host(721, 722, WorldGeometry(256, 128));
  auto result = WorldRegionBr05VivoV3Driver::run(host, WorldRegionBr05VivoV3Driver::defaultProbeRequest());
  EXPECT_TRUE(WorldRegionBr05VivoV3Driver::probePass(result));
  EXPECT_FALSE(result.socketsExposed);
  // Probe must report PASS/FAIL — never rely on hardcoded V3=OUT.
  EXPECT_FALSE(WorldRegionBr05VivoFlags::V3MultiplayerOut);
}

// R1-GQ-ENTITIES: FakeHost has no WorldServer — honest HARNESS_MISS (never fake entities>0).
TEST(WorldRegionBr05VivoTest, GqEntities_FakeHost_HarnessMiss) {
  WorldRegionFakeHeadlessWstHost host(91, partition(), true);
  EXPECT_EQ(0u, host.entityCount());
  EXPECT_FALSE(host.forceGenerateRegion());

  WorldRegionBr05GqEntitiesRequest req;
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05GqEntitiesDriver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_EQ(0u, result.entitiesSeen);
  EXPECT_FALSE(result.generated);
  EXPECT_STREQ(WorldRegionBr05GqEntitiesTokens::Miss, result.token);
  EXPECT_TRUE(WorldRegionBr05GqEntitiesDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, GqEntities_FakeHost_SkipWhenNotRequired) {
  WorldRegionFakeHeadlessWstHost host(91, partition(), true);
  WorldRegionBr05GqEntitiesRequest req;
  req.requireLiveWorldServer = false;
  auto result = WorldRegionBr05GqEntitiesDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05GqEntitiesTokens::Skip, result.token);
  EXPECT_TRUE(WorldRegionBr05GqEntitiesDriver::probePass(result));
}

// A4-OWN-LIVE: FakeHost cannot claim live WS/WST authority.
TEST(WorldRegionBr05VivoTest, OwnLive_FakeHost_HarnessMiss) {
  WorldRegionFakeHeadlessWstHost host(198, partition(), true);
  WorldRegionBr05OwnLiveRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05OwnLiveDriver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_STREQ(WorldRegionBr05OwnLiveTokens::Miss, result.token);
  EXPECT_EQ(0u, result.authoritativeAfter);
  EXPECT_TRUE(WorldRegionBr05OwnLiveDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// Cloud-safe wire: install → promoteAuthoritative → ops gate → consume (Skip, not live Ok).
TEST(WorldRegionBr05VivoTest, OwnLive_FakeHost_PromoteAuthorityOps_Skip) {
  WorldRegionFakeHeadlessWstHost host(198, partition(), true);
  WorldRegionBr05OwnLiveRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  req.gateAuthoritativeOps = true;
  req.consumeByAuthoritativeOwner = true;
  auto result = WorldRegionBr05OwnLiveDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnLiveTokens::Skip, result.token);
  EXPECT_GE(result.noted, 4u);
  EXPECT_GE(result.ownersAfter, 1u);
  EXPECT_GE(result.authoritativeAfter, 1u);
  EXPECT_GE(result.authorityPromoted, 1u);
  EXPECT_GE(result.opsAllowed, 1u);
  EXPECT_EQ(0u, result.opsRejected);
  EXPECT_GE(result.consumed, 1u);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_TRUE(WorldRegionBr05OwnLiveDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

namespace {

WorldRegionPersistedConfigSnapshot pcLiveSeedKnobs() {
  WorldRegionPersistedConfigSnapshot seed;
  seed.worldEpoch = 42;
  seed.partitionWidth = 64;
  seed.partitionHeight = 64;
  seed.sectorsPerRegion = WorldRegionPartition::SectorsPerRegion;
  seed.regionalMode = true;
  seed.requireInstalledSectors = true;
  seed.adoptionDecided = true;
  seed.adoptionRegionalEnabled = true;
  seed.adoptionDecisionCount = 1;
  seed.adoptionLastDecisionClock = 1;
  seed.committedCheckpoint = 0;
  return seed;
}

}

// A4-PC-LIVE: FakeHost cannot claim Product→WorldStorage bridge.
TEST(WorldRegionBr05VivoTest, PcLive_FakeHost_HarnessMiss) {
  WorldRegionFakeScratchWorldHost host(42, partition(), true);
  ASSERT_TRUE(host.openScratch("scratch-br05-pc-live-miss"));
  WorldRegionBr05PcLiveRequest req;
  req.requireLiveWorldStorage = true;
  auto result = WorldRegionBr05PcLiveDriver::run(host, req, pcLiveSeedKnobs());
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_STREQ(WorldRegionBr05PcLiveTokens::Miss, result.token);
  EXPECT_EQ(0u, result.wrote);
  EXPECT_TRUE(WorldRegionBr05PcLiveDriver::probePass(result));
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::OpensSqlite);
  EXPECT_TRUE(WorldRegionPersistedConfigProduct::WritesWorldStorage);
  EXPECT_TRUE(WorldRegionPersistedConfigProduct::OpensSqlite);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, PcLive_FakeHost_Skip) {
  WorldRegionFakeScratchWorldHost host(42, partition(), true);
  ASSERT_TRUE(host.openScratch("scratch-br05-pc-live-skip"));
  WorldRegionBr05PcLiveRequest req;
  req.requireLiveWorldStorage = false;
  req.allowFakeHostExercise = false;
  auto result = WorldRegionBr05PcLiveDriver::run(host, req, pcLiveSeedKnobs());
  EXPECT_STREQ(WorldRegionBr05PcLiveTokens::Skip, result.token);
  EXPECT_TRUE(WorldRegionBr05PcLiveDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, PcLive_FakeHost_Exercise_Skip) {
  WorldRegionFakeScratchWorldHost host(42, partition(), true);
  ASSERT_TRUE(host.openScratch("scratch-br05-pc-live-exercise"));
  WorldRegionBr05PcLiveRequest req;
  req.requireLiveWorldStorage = false;
  req.allowFakeHostExercise = true;
  auto result = WorldRegionBr05PcLiveDriver::run(host, req, pcLiveSeedKnobs());
  EXPECT_STREQ(WorldRegionBr05PcLiveTokens::Skip, result.token);
  EXPECT_NE(WorldRegionBr05PcLiveTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05PcLiveDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// A4-BR05-CONT: FakeHost cannot claim continuous live WST N-tick Ok.
TEST(WorldRegionBr05VivoTest, Cont_FakeHost_HarnessMiss) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 8;
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Miss, result.token);
  EXPECT_EQ(0u, result.ticksRan);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Skip) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 4;
  req.requireLiveWorldServer = false;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Skip, result.token);
  EXPECT_GE(result.ticksRan, 1u);
  EXPECT_NE(WorldRegionBr05ContTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// Deepen: N-tick loop metrics on FakeHost (Skip · never Ok · Dense OFF).
TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Skip_NTicks8) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 8;
  req.requireLiveWorldServer = false;
  req.captureSnapshots = true;
  req.consumeByActiveOwner = true;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Skip, result.token);
  EXPECT_EQ(8u, result.ticksRan);
  EXPECT_GE(result.noted, 1u);
  EXPECT_GE(result.ownersAfter, 1u);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_NE(WorldRegionBr05ContTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::OpensMultiplayer);
}

TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Skip_OwnersStableTrack) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 6;
  req.requireLiveWorldServer = false;
  req.requireStableOwners = true;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Skip, result.token);
  EXPECT_EQ(6u, result.ticksRan);
  EXPECT_EQ(result.ownersMin, result.ownersMax);
  EXPECT_EQ(result.ownersAfter, result.ownersMax);
  EXPECT_GE(result.ownersAfter, 1u);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Skip_ZeroTicksDefaultsToOne) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {1, 1});
  req.ticks = 0; // Driver treats 0 as 1
  req.requireLiveWorldServer = false;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Skip, result.token);
  EXPECT_EQ(1u, result.ticksRan);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, Cont_FakeHost_probePass_MissAndSkip) {
  WorldRegionBr05ContResult miss;
  miss.ran = true;
  miss.token = WorldRegionBr05ContTokens::Miss;
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(miss));

  WorldRegionBr05ContResult skip;
  skip.ran = true;
  skip.token = WorldRegionBr05ContTokens::Skip;
  skip.ticksRan = 2;
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(skip));

  WorldRegionBr05ContResult okIncomplete;
  okIncomplete.ran = true;
  okIncomplete.token = WorldRegionBr05ContTokens::Ok;
  okIncomplete.ticksRan = 0;
  okIncomplete.liveUpdates = 0;
  EXPECT_FALSE(WorldRegionBr05ContDriver::probePass(okIncomplete));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// Deepen² (ahead of OWNERS seq): consume/snapshot/flags/token contracts · ¬push.
TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Skip_ConsumeAndSnapshots) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 5;
  req.requireLiveWorldServer = false;
  req.captureSnapshots = true;
  req.consumeByActiveOwner = true;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Skip, result.token);
  EXPECT_EQ(5u, result.ticksRan);
  EXPECT_GE(result.snapshotsCaptured, 1u);
  EXPECT_GE(result.consumed, 1u);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_NE(WorldRegionBr05ContTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Skip_StableOwnersOptionalOff) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 3;
  req.requireLiveWorldServer = false;
  req.requireStableOwners = false;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Skip, result.token);
  EXPECT_EQ(3u, result.ticksRan);
  EXPECT_GE(result.ownersAfter, 1u);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Skip_EmptyInterestStillRuns) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = {};
  req.ticks = 2;
  req.requireLiveWorldServer = false;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Skip, result.token);
  EXPECT_EQ(2u, result.ticksRan);
  EXPECT_NE(WorldRegionBr05ContTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, Cont_Tokens_StringContracts) {
  EXPECT_STREQ("HARNESS_OK", WorldRegionBr05ContTokens::Ok);
  EXPECT_STREQ("HARNESS_MISS_BR05_CONT", WorldRegionBr05ContTokens::Miss);
  EXPECT_STREQ("BR05_CONT_SKIP", WorldRegionBr05ContTokens::Skip);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::OpensMultiplayer);
}

TEST(WorldRegionBr05VivoTest, Cont_FakeHost_Miss_NoTickSideEffects) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05ContRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 8;
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05ContDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05ContTokens::Miss, result.token);
  EXPECT_EQ(0u, result.ticksRan);
  EXPECT_EQ(0u, result.noted);
  EXPECT_EQ(0u, result.promoted);
  EXPECT_EQ(0u, result.snapshotsCaptured);
  EXPECT_EQ(0u, result.consumed);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_EQ(0u, result.ownersAfter);
  EXPECT_TRUE(WorldRegionBr05ContDriver::probePass(result));
}

// A4-OWNERS-VIVO: FakeHost cannot claim multi-tick donas live Ok.
TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_HarnessMiss) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 4;
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Miss, result.token);
  EXPECT_EQ(0u, result.ticksRan);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 4;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  req.gateAuthoritativeOps = true;
  req.consumeByAuthoritativeOwner = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_NE(WorldRegionBr05OwnersVivoTokens::Ok, result.token);
  EXPECT_GE(result.ticksRan, 1u);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// Deepen: multi-tick/multi-region metrics on FakeHost (Skip · never Ok · Dense OFF).
TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip_NTicks4_Metrics) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 4;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  req.gateAuthoritativeOps = true;
  req.consumeByAuthoritativeOwner = true;
  req.requireAuthStable = true;
  req.requireMultiRegion = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_EQ(4u, result.ticksRan);
  EXPECT_GE(result.noted, 1u);
  EXPECT_GE(result.ownersAfter, 1u);
  EXPECT_GE(result.authorityPromoted, 1u);
  EXPECT_GE(result.authoritativeAfter, 1u);
  EXPECT_GE(result.activeRegions, 1u);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_NE(WorldRegionBr05OwnersVivoTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::OpensMultiplayer);
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip_AuthStableTrack) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 5;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  req.requireAuthStable = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_EQ(5u, result.ticksRan);
  EXPECT_EQ(result.authMin, result.authMax);
  EXPECT_EQ(result.authoritativeAfter, result.authMax);
  EXPECT_GE(result.authMax, 1u);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip_MultiRegion2x2) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  // SectorsPerRegion=2: {0..1}×{0..1} → one region; span x into next region.
  req.interest = tilesBatch({0, 0}, {4, 2});
  req.ticks = 3;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  req.requireMultiRegion = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_GE(result.activeRegions, 2u);
  EXPECT_NE(WorldRegionBr05OwnersVivoTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip_ZeroTicksDefaultsToOne) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {1, 1});
  req.ticks = 0;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_EQ(1u, result.ticksRan);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_probePass_MissAndSkip) {
  WorldRegionBr05OwnersVivoResult miss;
  miss.ran = true;
  miss.token = WorldRegionBr05OwnersVivoTokens::Miss;
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(miss));

  WorldRegionBr05OwnersVivoResult skip;
  skip.ran = true;
  skip.token = WorldRegionBr05OwnersVivoTokens::Skip;
  skip.ticksRan = 2;
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(skip));

  WorldRegionBr05OwnersVivoResult okIncomplete;
  okIncomplete.ran = true;
  okIncomplete.token = WorldRegionBr05OwnersVivoTokens::Ok;
  okIncomplete.authoritativeAfter = 0;
  okIncomplete.consumed = 0;
  okIncomplete.liveUpdates = 0;
  okIncomplete.ticksRan = 0;
  EXPECT_FALSE(WorldRegionBr05OwnersVivoDriver::probePass(okIncomplete));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// Tip-ready deepen (local ¬push): consume/ops/flags/token · ≠ OwnLive sole.
TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip_ConsumeAndOps) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 4;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  req.gateAuthoritativeOps = true;
  req.consumeByAuthoritativeOwner = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_EQ(4u, result.ticksRan);
  EXPECT_GE(result.opsAllowed, 1u);
  EXPECT_EQ(0u, result.opsRejected);
  EXPECT_GE(result.consumed, 1u);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_NE(WorldRegionBr05OwnersVivoTokens::Ok, result.token);
  EXPECT_NE(WorldRegionBr05OwnLiveTokens::Skip, result.token);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip_AuthStableOptionalOff) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 3;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = true;
  req.requireAuthStable = false;
  req.requireMultiRegion = false;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_EQ(3u, result.ticksRan);
  EXPECT_GE(result.authoritativeAfter, 1u);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Miss_NoTickSideEffects) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 4;
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Miss, result.token);
  EXPECT_EQ(0u, result.ticksRan);
  EXPECT_EQ(0u, result.noted);
  EXPECT_EQ(0u, result.authorityPromoted);
  EXPECT_EQ(0u, result.consumed);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_EQ(0u, result.activeRegions);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_Tokens_StringContracts) {
  EXPECT_STREQ("HARNESS_OK", WorldRegionBr05OwnersVivoTokens::Ok);
  EXPECT_STREQ("HARNESS_MISS_OWNERS_VIVO", WorldRegionBr05OwnersVivoTokens::Miss);
  EXPECT_STREQ("OWNERS_VIVO_SKIP", WorldRegionBr05OwnersVivoTokens::Skip);
  EXPECT_STRNE(WorldRegionBr05OwnLiveTokens::Miss, WorldRegionBr05OwnersVivoTokens::Miss);
  EXPECT_STRNE(WorldRegionBr05OwnLiveTokens::Skip, WorldRegionBr05OwnersVivoTokens::Skip);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::OpensMultiplayer);
}

TEST(WorldRegionBr05VivoTest, OwnersVivo_FakeHost_Skip_NoPromoteStillSkip) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersVivoRequest req;
  req.interest = tilesBatch({0, 0}, {2, 2});
  req.ticks = 2;
  req.requireLiveWorldServer = false;
  req.promoteAuthority = false;
  req.gateAuthoritativeOps = false;
  req.consumeByAuthoritativeOwner = false;
  auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersVivoTokens::Skip, result.token);
  EXPECT_EQ(2u, result.ticksRan);
  EXPECT_EQ(0u, result.authorityPromoted);
  EXPECT_NE(WorldRegionBr05OwnersVivoTokens::Ok, result.token);
  EXPECT_TRUE(WorldRegionBr05OwnersVivoDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// A4-OWNERS-HANDOFF: FakeHost cannot claim live Ok; Miss/Skip + prepare→commit.
TEST(WorldRegionBr05VivoTest, OwnersHandoff_FakeHost_HarnessMiss) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersHandoffRequest req;
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05OwnersHandoffDriver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_STREQ(WorldRegionBr05OwnersHandoffTokens::Miss, result.token);
  EXPECT_FALSE(result.seeded);
  EXPECT_FALSE(result.prepared);
  EXPECT_TRUE(WorldRegionBr05OwnersHandoffDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersHandoff_FakeHost_Skip_CommitTransfer) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersHandoffRequest req;
  req.requireLiveWorldServer = false;
  req.commitTransfer = true;
  req.sourceRegion = {0, 0};
  req.destinationRegion = {1, 0};
  auto result = WorldRegionBr05OwnersHandoffDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersHandoffTokens::Skip, result.token);
  EXPECT_NE(WorldRegionBr05OwnersHandoffTokens::Ok, result.token);
  EXPECT_TRUE(result.seeded);
  EXPECT_TRUE(result.prepared);
  EXPECT_TRUE(result.committed);
  EXPECT_FALSE(result.stale);
  EXPECT_EQ(Vec2U(1, 0), result.ownerRegionAfter);
  EXPECT_GE(result.ownerGenerationAfter, 2u);
  EXPECT_TRUE(WorldRegionBr05OwnersHandoffDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersHandoff_FakeHost_Skip_StaleOnBump) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersHandoffRequest req;
  req.requireLiveWorldServer = false;
  req.commitTransfer = true;
  req.bumpBeforeCommit = true;
  req.sourceRegion = {0, 0};
  req.destinationRegion = {1, 0};
  auto result = WorldRegionBr05OwnersHandoffDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersHandoffTokens::Skip, result.token);
  EXPECT_TRUE(result.seeded);
  EXPECT_TRUE(result.prepared);
  EXPECT_TRUE(result.stale);
  EXPECT_FALSE(result.committed);
  EXPECT_EQ(Vec2U(0, 0), result.ownerRegionAfter);
  EXPECT_TRUE(WorldRegionBr05OwnersHandoffDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersHandoff_FakeHost_Skip_RejectKeepsSource) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersHandoffRequest req;
  req.requireLiveWorldServer = false;
  req.commitTransfer = false;
  req.sourceRegion = {0, 0};
  req.destinationRegion = {1, 0};
  auto result = WorldRegionBr05OwnersHandoffDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersHandoffTokens::Skip, result.token);
  EXPECT_TRUE(result.seeded);
  EXPECT_TRUE(result.prepared);
  EXPECT_TRUE(result.rejected);
  EXPECT_FALSE(result.committed);
  EXPECT_EQ(Vec2U(0, 0), result.ownerRegionAfter);
  EXPECT_TRUE(WorldRegionBr05OwnersHandoffDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersHandoff_Tokens_StringContracts) {
  EXPECT_STREQ("HARNESS_OK", WorldRegionBr05OwnersHandoffTokens::Ok);
  EXPECT_STREQ("HARNESS_MISS_OWNERS_HANDOFF", WorldRegionBr05OwnersHandoffTokens::Miss);
  EXPECT_STREQ("OWNERS_HANDOFF_SKIP", WorldRegionBr05OwnersHandoffTokens::Skip);
  EXPECT_STRNE(WorldRegionBr05OwnersVivoTokens::Miss, WorldRegionBr05OwnersHandoffTokens::Miss);
  EXPECT_STRNE(WorldRegionBr05OwnersVivoTokens::Skip, WorldRegionBr05OwnersHandoffTokens::Skip);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

// A4-OWNERS-RELEASE: FakeHost Miss/Skip drain/retire/pending/reclaim · Dense OFF.
TEST(WorldRegionBr05VivoTest, OwnersRelease_FakeHost_HarnessMiss) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersReleaseRequest req;
  req.interest = tilesBatch({0, 0}, {2, 1});
  req.requireLiveWorldServer = true;
  auto result = WorldRegionBr05OwnersReleaseDriver::run(host, req);
  EXPECT_TRUE(result.ran);
  EXPECT_EQ(WorldRegionBr05VivoSurface::FakeHost, result.surface);
  EXPECT_STREQ(WorldRegionBr05OwnersReleaseTokens::Miss, result.token);
  EXPECT_EQ(0u, result.noted);
  EXPECT_FALSE(result.drainStarted);
  EXPECT_TRUE(WorldRegionBr05OwnersReleaseDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersRelease_FakeHost_Skip_DrainRetire) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersReleaseRequest req;
  req.interest = tilesBatch({0, 0}, {2, 1});
  req.requireLiveWorldServer = false;
  req.injectPendingWork = false;
  req.reclaimAfterRetire = false;
  req.ticks = 2;
  auto result = WorldRegionBr05OwnersReleaseDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersReleaseTokens::Skip, result.token);
  EXPECT_NE(WorldRegionBr05OwnersReleaseTokens::Ok, result.token);
  EXPECT_GE(result.noted, 1u);
  EXPECT_TRUE(result.drainStarted);
  EXPECT_TRUE(result.retired);
  EXPECT_FALSE(result.pendingBlocked);
  EXPECT_FALSE(result.reclaimed);
  EXPECT_EQ(0u, result.ownersAfter);
  EXPECT_EQ(WorldRegionOwnerPhase::Absent, result.phaseAfter);
  EXPECT_EQ(2u, result.ticksRan);
  EXPECT_EQ(0u, result.liveUpdates);
  EXPECT_TRUE(WorldRegionBr05OwnersReleaseDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersRelease_FakeHost_Skip_PendingBlocksThenRetire) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersReleaseRequest req;
  req.interest = tilesBatch({0, 0}, {2, 1});
  req.requireLiveWorldServer = false;
  req.injectPendingWork = true;
  req.reclaimAfterRetire = false;
  auto result = WorldRegionBr05OwnersReleaseDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersReleaseTokens::Skip, result.token);
  EXPECT_TRUE(result.drainStarted);
  EXPECT_TRUE(result.pendingBlocked);
  EXPECT_GE(result.pendingUnits, 1u);
  EXPECT_TRUE(result.retired);
  EXPECT_EQ(0u, result.ownersAfter);
  EXPECT_TRUE(WorldRegionBr05OwnersReleaseDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersRelease_FakeHost_Skip_ReclaimNewGeneration) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersReleaseRequest req;
  req.interest = tilesBatch({0, 0}, {2, 1});
  req.requireLiveWorldServer = false;
  req.injectPendingWork = true;
  req.reclaimAfterRetire = true;
  auto result = WorldRegionBr05OwnersReleaseDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersReleaseTokens::Skip, result.token);
  EXPECT_TRUE(result.retired);
  EXPECT_TRUE(result.reclaimed);
  EXPECT_GT(result.generationAfter, result.generationBefore);
  EXPECT_EQ(1u, result.ownersAfter);
  EXPECT_EQ(WorldRegionOwnerPhase::Active, result.phaseAfter);
  EXPECT_TRUE(WorldRegionBr05OwnersReleaseDriver::probePass(result));
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
}

TEST(WorldRegionBr05VivoTest, OwnersRelease_FakeHost_Miss_EmptyInterest) {
  WorldRegionFakeHeadlessWstHost host(42, partition(), true);
  WorldRegionBr05OwnersReleaseRequest req;
  req.requireLiveWorldServer = false;
  auto result = WorldRegionBr05OwnersReleaseDriver::run(host, req);
  EXPECT_STREQ(WorldRegionBr05OwnersReleaseTokens::Miss, result.token);
  EXPECT_EQ(0u, result.noted);
  EXPECT_TRUE(WorldRegionBr05OwnersReleaseDriver::probePass(result));
}

TEST(WorldRegionBr05VivoTest, OwnersRelease_Tokens_StringContracts) {
  EXPECT_STREQ("HARNESS_OK", WorldRegionBr05OwnersReleaseTokens::Ok);
  EXPECT_STREQ("HARNESS_MISS_OWNERS_RELEASE", WorldRegionBr05OwnersReleaseTokens::Miss);
  EXPECT_STREQ("OWNERS_RELEASE_SKIP", WorldRegionBr05OwnersReleaseTokens::Skip);
  EXPECT_STRNE(WorldRegionBr05OwnersHandoffTokens::Miss, WorldRegionBr05OwnersReleaseTokens::Miss);
  EXPECT_STRNE(WorldRegionBr05OwnersHandoffTokens::Skip, WorldRegionBr05OwnersReleaseTokens::Skip);
  EXPECT_STRNE(WorldRegionBr05OwnersVivoTokens::Miss, WorldRegionBr05OwnersReleaseTokens::Miss);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldRegionBr05VivoFlags::OpensMultiplayer);

  WorldRegionBr05OwnersReleaseResult okIncomplete;
  okIncomplete.ran = true;
  okIncomplete.token = WorldRegionBr05OwnersReleaseTokens::Ok;
  okIncomplete.retired = false;
  EXPECT_FALSE(WorldRegionBr05OwnersReleaseDriver::probePass(okIncomplete));
}
