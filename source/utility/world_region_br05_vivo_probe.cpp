#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldRegionBr05VivoHarness.hpp"
#include "StarWorldRegionBr05VivoWorldServerHost.hpp"
#include "StarWorldRegionBr05VivoWorldStorageHost.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(64, 64));
}

List<WorldRegionInterestRequest> tilesBatch(Vec2U origin, Vec2U size) {
  List<WorldRegionInterestRequest> out;
  for (unsigned y = 0; y < size[1]; ++y) {
    for (unsigned x = 0; x < size[0]; ++x)
      out.append(WorldRegionInterestRequest{{origin[0] + x, origin[1] + y}, WorldRegionMemberLevel::Tiles});
  }
  return out;
}

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir> "
      "[--v1-only|--v2-only|--v3-only|--gq-entities|--own-live|--pc-live|--br05-cont|--owners-vivo|--owners-handoff|--owners-release|--d3-reopen]\n"
      "Desktop BR-05 vivo: V1 scratch .world; V2 WST headless; V3 FakePeer in-process.\n"
      "R1-GQ-ENTITIES: --gq-entities → WorldServer generateRegion + entityIds (post H0 Complete).\n"
      "A4-OWN-LIVE: --own-live → install owners + promoteAuthoritative + ops gate on live WST.\n"
      "A4-PC-LIVE: --pc-live → Product persist knobs → WS/.world AdoptKeepFile reopen → match.\n"
      "A4-BR05-CONT: --br05-cont → N-tick continuous shadowTick+liveUpdate on live WST.\n"
      "A4-OWNERS-VIVO: --owners-vivo → multi-tick multi-region donas observability on live WST.\n"
      "A4-OWNERS-HANDOFF: --owners-handoff → entity prepare→commit cross-region under owners ledger.\n"
      "A4-OWNERS-RELEASE: --owners-release → admit/release/drain/retire(+pending/reclaim) on live WST.\n"
      "A4-D3: --d3-reopen (or with --v1-only) close→AdoptKeepFile reopen before wipeScratch.\n"
      "V3 = FakePeer FakeHost (no OS sockets / Steam). Zero mouse. DenseUint32 off.\n"
      "Sandbox only under storageDir (never storage-instalaveis / Programs).\n",
      argv0);
}

}

// Desktop: Root scans assetDirectories for packed.pak + opensb.pak.
// V3 FakePeer runs in-process (no sockets) and does not need live .world.
int main(int argc, char** argv) {
  std::printf("world_region_br05_vivo_probe\n");
  std::fflush(stdout);
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  bool v1Only = false;
  bool v2Only = false;
  bool v3Only = false;
  bool gqEntities = false;
  bool ownLive = false;
  bool pcLive = false;
  bool br05Cont = false;
  bool ownersVivo = false;
  bool ownersHandoff = false;
  bool ownersRelease = false;
  bool d3Reopen = false;
  for (int i = 3; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--v1-only"))
      v1Only = true;
    else if (!std::strcmp(argv[i], "--v2-only"))
      v2Only = true;
    else if (!std::strcmp(argv[i], "--v3-only"))
      v3Only = true;
    else if (!std::strcmp(argv[i], "--gq-entities"))
      gqEntities = true;
    else if (!std::strcmp(argv[i], "--own-live"))
      ownLive = true;
    else if (!std::strcmp(argv[i], "--pc-live"))
      pcLive = true;
    else if (!std::strcmp(argv[i], "--br05-cont"))
      br05Cont = true;
    else if (!std::strcmp(argv[i], "--owners-vivo"))
      ownersVivo = true;
    else if (!std::strcmp(argv[i], "--owners-handoff"))
      ownersHandoff = true;
    else if (!std::strcmp(argv[i], "--owners-release"))
      ownersRelease = true;
    else if (!std::strcmp(argv[i], "--d3-reopen"))
      d3Reopen = true;
  }
  // A4-D3 Desktop: --v1-only implies reopen-before-wipe (MISS_REOPEN fix).
  if (v1Only)
    d3Reopen = true;

  try {
    if (!File::isDirectory(storageDir))
      File::makeDirectoryRecursive(storageDir);

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {assetDirectory};
    settings.storageDirectory = storageDir;
    // Explicit empty worldThreading avoids Desktop assets merging null bool
    // flags into loadSector/WorldServer init (JsonException bool-from-null).
    settings.defaultConfiguration = JsonObject{
        {"configurationVersion", 1},
        {"worldThreading", JsonObject{}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);

    // --gq-entities: R1-GQ-ENTITIES only (bit-compat: default path unchanged).
    if (gqEntities) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-gq-entities.world");
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL GQ-ENTITIES: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }
      WorldRegionBr05GqEntitiesRequest req;
      req.ticks = 2;
      req.dt = 1.f / 60.f;
      req.forceGenerate = true;
      req.requireLiveWorldServer = true;
      auto result = WorldRegionBr05GqEntitiesDriver::run(host, req);
      host.closeScratch();
      host.wipeScratch();
      bool pass = WorldRegionBr05GqEntitiesDriver::probePass(result);
      std::printf(
          "GQ-ENTITIES: surface=LiveWorldServerThread generated=%d liveUpdates=%llu entities=%llu "
          "token=%s pass=%d\n",
          result.generated ? 1 : 0, (unsigned long long)result.liveUpdates,
          (unsigned long long)result.entitiesSeen, result.token, pass ? 1 : 0);
      if (!host.lastError().empty())
        std::printf("GQ-ENTITIES err=%s\n", host.lastError().utf8Ptr());
      std::printf("br05_vivo: gq_entities=%s verdict=%s DenseUint32=0 V3sockets=OUT\n",
          pass ? "PASS" : "FAIL", pass ? "PASS" : "FAIL");
      std::fflush(stdout);
      return pass ? 0 : 1;
    }

    // --pc-live: A4-PC-LIVE — Product knobs → worldMetadata → AdoptKeepFile match.
    if (pcLive) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-pc-live.world");
      WorldRegionLiveScratchWorldStorageHost host;
      if (!host.openScratch(scratchPath, WorldRegionBr05ScratchOpenMode::CreateWipe)) {
        std::printf("FAIL A4-PC-LIVE: openScratch WorldStorage err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }
      // Optional sector load for WS health (metadata write does not require tiles).
      (void)host.ensureSectorLoaded({0, 0});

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

      WorldRegionBr05PcLiveRequest req;
      req.requireLiveWorldStorage = true;
      req.writeProductBridge = true;
      req.reopenAfterWrite = true;
      req.wipeMidForbidden = true;
      req.matchKnobsAfterReload = true;
      auto result = WorldRegionBr05PcLiveDriver::run(host, req, seed);
      host.closeScratch();
      host.wipeScratch();
      bool pass = WorldRegionBr05PcLiveDriver::probePass(result)
          && result.token == WorldRegionBr05PcLiveTokens::Ok;
      std::printf(
          "A4-PC-LIVE: surface=LiveWorldStorage wrote=%llu reopened=%llu reloaded=%llu matched=%llu "
          "wipedMid=%llu fpPre=%llu fpPost=%llu dense=0 V3sockets=OUT token=%s pass=%d\n",
          (unsigned long long)result.wrote, (unsigned long long)result.reopened,
          (unsigned long long)result.reloaded, (unsigned long long)result.matched,
          (unsigned long long)result.wipedMid, (unsigned long long)result.fingerprintPre,
          (unsigned long long)result.fingerprintPost, result.token, pass ? 1 : 0);
      if (!host.lastError().empty())
        std::printf("A4-PC-LIVE err=%s\n", host.lastError().utf8Ptr());
      std::printf("br05_vivo: pc_live=%s verdict=%s DenseUint32=0 V3sockets=OUT\n",
          pass ? "PASS" : "FAIL", pass ? "PASS" : "FAIL");
      std::fflush(stdout);
      return pass ? 0 : 1;
    }

    if (br05Cont) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-cont.world");
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL A4-BR05-CONT: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }
      WorldRegionBr05ContRequest req;
      req.interest = tilesBatch({0, 0}, {2, 2});
      req.ticks = 8;
      req.dt = 1.f / 60.f;
      req.requireLiveWorldServer = true;
      req.captureSnapshots = true;
      req.consumeByActiveOwner = true;
      req.requireStableOwners = true;
      req.requireLiveUpdates = true;
      auto result = WorldRegionBr05ContDriver::run(host, req);
      host.closeScratch();
      host.wipeScratch();
      bool stable = result.ownersMin == result.ownersMax && result.ownersAfter > 0;
      bool pass = WorldRegionBr05ContDriver::probePass(result)
          && result.token == WorldRegionBr05ContTokens::Ok;
      std::printf(
          "A4-BR05-CONT: surface=LiveWorldServerThread ticks=%u liveUpdates=%llu owners=%llu "
          "ownersMin=%llu ownersMax=%llu stable=%d dense=0 V3sockets=OUT token=%s pass=%d\n",
          result.ticksRan, (unsigned long long)result.liveUpdates,
          (unsigned long long)result.ownersAfter, (unsigned long long)result.ownersMin,
          (unsigned long long)result.ownersMax, stable ? 1 : 0, result.token, pass ? 1 : 0);
      if (!host.lastError().empty())
        std::printf("A4-BR05-CONT err=%s\n", host.lastError().utf8Ptr());
      std::printf("br05_vivo: br05_cont=%s verdict=%s DenseUint32=0 V3sockets=OUT\n",
          pass ? "PASS" : "FAIL", pass ? "PASS" : "FAIL");
      std::fflush(stdout);
      return pass ? 0 : 1;
    }

    if (ownersVivo) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-owners-vivo.world");
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL A4-OWNERS-VIVO: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }
      WorldRegionBr05OwnersVivoRequest req;
      // SectorsPerRegion=2: {0..1}×{0..1} → one region; Path_B needs {4,2} to span next region (match FakeHost MultiRegion).
      req.interest = tilesBatch({0, 0}, {4, 2});
      req.ticks = 4;
      req.dt = 1.f / 60.f;
      req.requireLiveWorldServer = true;
      req.promoteAuthority = true;
      req.gateAuthoritativeOps = true;
      req.consumeByAuthoritativeOwner = true;
      req.requireAuthStable = true;
      req.requireMultiRegion = true;
      auto result = WorldRegionBr05OwnersVivoDriver::run(host, req);
      host.closeScratch();
      host.wipeScratch();
      bool stable = result.authMin == result.authMax && result.authMax > 0;
      bool pass = WorldRegionBr05OwnersVivoDriver::probePass(result)
          && result.token == WorldRegionBr05OwnersVivoTokens::Ok;
      std::printf(
          "A4-OWNERS-VIVO: surface=LiveWorldServerThread ticks=%u regions=%llu owners=%llu auth=%llu "
          "authMin=%llu authMax=%llu stable=%d promoted=%llu ops=%llu consumed=%llu liveUpdates=%llu "
          "dense=0 V3sockets=OUT token=%s pass=%d\n",
          result.ticksRan, (unsigned long long)result.activeRegions,
          (unsigned long long)result.ownersAfter, (unsigned long long)result.authoritativeAfter,
          (unsigned long long)result.authMin, (unsigned long long)result.authMax, stable ? 1 : 0,
          (unsigned long long)result.authorityPromoted, (unsigned long long)result.opsAllowed,
          (unsigned long long)result.consumed, (unsigned long long)result.liveUpdates, result.token,
          pass ? 1 : 0);
      if (!host.lastError().empty())
        std::printf("A4-OWNERS-VIVO err=%s\n", host.lastError().utf8Ptr());
      std::printf("br05_vivo: owners_vivo=%s verdict=%s DenseUint32=0 V3sockets=OUT\n",
          pass ? "PASS" : "FAIL", pass ? "PASS" : "FAIL");
      std::fflush(stdout);
      return pass ? 0 : 1;
    }

    if (ownersHandoff) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-owners-handoff.world");
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL A4-OWNERS-HANDOFF: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }
      WorldRegionBr05OwnersHandoffRequest req;
      req.requireLiveWorldServer = true;
      req.commitTransfer = true;
      req.sourceRegion = {0, 0};
      req.destinationRegion = {1, 0};
      auto result = WorldRegionBr05OwnersHandoffDriver::run(host, req);
      host.closeScratch();
      host.wipeScratch();
      bool pass = WorldRegionBr05OwnersHandoffDriver::probePass(result)
          && result.token == WorldRegionBr05OwnersHandoffTokens::Ok;
      std::printf(
          "A4-OWNERS-HANDOFF: surface=LiveWorldServerThread seeded=%d prepared=%d committed=%d "
          "stale=%d gen=%llu region=(%u,%u) dense=0 V3sockets=OUT token=%s pass=%d\n",
          result.seeded ? 1 : 0, result.prepared ? 1 : 0, result.committed ? 1 : 0, result.stale ? 1 : 0,
          (unsigned long long)result.ownerGenerationAfter, result.ownerRegionAfter[0],
          result.ownerRegionAfter[1], result.token, pass ? 1 : 0);
      if (!host.lastError().empty())
        std::printf("A4-OWNERS-HANDOFF err=%s\n", host.lastError().utf8Ptr());
      std::printf("br05_vivo: owners_handoff=%s verdict=%s DenseUint32=0 V3sockets=OUT\n",
          pass ? "PASS" : "FAIL", pass ? "PASS" : "FAIL");
      std::fflush(stdout);
      return pass ? 0 : 1;
    }

    if (ownersRelease) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-owners-release.world");
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL A4-OWNERS-RELEASE: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }
      WorldRegionBr05OwnersReleaseRequest req;
      // Two sectors in one region (SectorsPerRegion=2): MemberRemoved then DrainStarted.
      req.interest = tilesBatch({0, 0}, {2, 1});
      req.ticks = 2;
      req.dt = 1.f / 60.f;
      req.requireLiveWorldServer = true;
      req.injectPendingWork = true;
      req.reclaimAfterRetire = true;
      auto result = WorldRegionBr05OwnersReleaseDriver::run(host, req);
      host.closeScratch();
      host.wipeScratch();
      bool pass = WorldRegionBr05OwnersReleaseDriver::probePass(result)
          && result.token == WorldRegionBr05OwnersReleaseTokens::Ok;
      std::printf(
          "A4-OWNERS-RELEASE: surface=LiveWorldServerThread noted=%llu drain=%d pendingBlocked=%d "
          "retired=%d reclaimed=%d gen=%llu→%llu owners=%llu→%llu liveUpdates=%llu dense=0 "
          "V3sockets=OUT token=%s pass=%d\n",
          (unsigned long long)result.noted, result.drainStarted ? 1 : 0, result.pendingBlocked ? 1 : 0,
          result.retired ? 1 : 0, result.reclaimed ? 1 : 0, (unsigned long long)result.generationBefore,
          (unsigned long long)result.generationAfter, (unsigned long long)result.ownersBefore,
          (unsigned long long)result.ownersAfter, (unsigned long long)result.liveUpdates, result.token,
          pass ? 1 : 0);
      if (!host.lastError().empty())
        std::printf("A4-OWNERS-RELEASE err=%s\n", host.lastError().utf8Ptr());
      std::printf("br05_vivo: owners_release=%s verdict=%s DenseUint32=0 V3sockets=OUT\n",
          pass ? "PASS" : "FAIL", pass ? "PASS" : "FAIL");
      std::fflush(stdout);
      return pass ? 0 : 1;
    }

    // --own-live: A4-OWN-LIVE — owners install + Authoritative + ops on live WST.
    if (ownLive) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-own-live.world");
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL A4-OWN-LIVE: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }
      WorldRegionBr05OwnLiveRequest req;
      req.interest = tilesBatch({0, 0}, {2, 2});
      req.ticks = 2;
      req.dt = 1.f / 60.f;
      req.requireLiveWorldServer = true;
      req.promoteAuthority = true;
      req.gateAuthoritativeOps = true;
      req.consumeByAuthoritativeOwner = true;
      req.forceGenerate = false;
      auto result = WorldRegionBr05OwnLiveDriver::run(host, req);
      host.closeScratch();
      host.wipeScratch();
      bool pass = WorldRegionBr05OwnLiveDriver::probePass(result)
          && result.token == WorldRegionBr05OwnLiveTokens::Ok;
      std::printf(
          "A4-OWN-LIVE: surface=LiveWorldServerThread noted=%llu owners=%llu auth=%llu promoted=%llu "
          "ops=%llu consumed=%llu liveUpdates=%llu dense=0 V3sockets=OUT token=%s pass=%d\n",
          (unsigned long long)result.noted, (unsigned long long)result.ownersAfter,
          (unsigned long long)result.authoritativeAfter, (unsigned long long)result.authorityPromoted,
          (unsigned long long)result.opsAllowed, (unsigned long long)result.consumed,
          (unsigned long long)result.liveUpdates, result.token, pass ? 1 : 0);
      if (!host.lastError().empty())
        std::printf("A4-OWN-LIVE err=%s\n", host.lastError().utf8Ptr());
      std::printf("br05_vivo: own_live=%s verdict=%s DenseUint32=0 V3sockets=OUT\n",
          pass ? "PASS" : "FAIL", pass ? "PASS" : "FAIL");
      std::fflush(stdout);
      return pass ? 0 : 1;
    }

    bool runV1 = !v2Only && !v3Only;
    bool runV2 = !v1Only && !v3Only;
    bool runV3 = !v1Only && !v2Only; // default + --v3-only
    if (v3Only) {
      runV1 = false;
      runV2 = false;
      runV3 = true;
    }

    bool v1Pass = !runV1;
    bool v2Pass = !runV2;
    bool v3Pass = !runV3;

    if (runV1) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-v1.world");
      WorldRegionLiveScratchWorldStorageHost liveHost;
      WorldRegionFakeScratchWorldHost consumeHost(42, partition(), true);

      // Live capture via WorldStorage; consume/dona via R1 shadow+runtime.
      if (!liveHost.openScratch(scratchPath, WorldRegionBr05ScratchOpenMode::CreateWipe)) {
        std::printf("FAIL V1: openScratch\n");
        std::fflush(stdout);
        return 1;
      }
      List<Vec2U> sectors{{0, 0}, {1, 0}, {0, 1}, {1, 1}};
      uint64_t ready = 0;
      for (auto const& sector : sectors) {
        if (!liveHost.ensureSectorLoaded(sector))
          continue;
        ++ready;
        consumeHost.runtime().fakeStorage().installSector(sector);
        consumeHost.loadShadow().promoteTo(sector, WorldRegionSectorLoadLevel::Tiles);
        consumeHost.runtime().noteInterest(sector, WorldRegionMemberLevel::Tiles);
      }
      auto frame = liveHost.captureRegionalSnapshots(/*step*/ 1);
      uint64_t stored = 0;
      uint64_t consumed = 0;
      if (frame) {
        for (auto const& snap : *frame) {
          auto version = consumeHost.snapshots().storeVersioned(42, snap);
          if (!version)
            continue;
          ++stored;
          if (auto owner = consumeHost.runtime().activeOwner(snap.region)) {
            if (consumeHost.snapshots().consumeReadOnly(*owner, *version))
              ++consumed;
          }
        }
      }

      // A4-D3: close without wipe → AdoptKeepFile reopen → re-verify → wipe only after.
      int wipedMid = 0;
      int reopen = 0;
      uint64_t ready2 = 0;
      size_t captured2 = 0;
      if (d3Reopen) {
        liveHost.closeScratch();
        if (!File::isFile(scratchPath))
          wipedMid = 1;
        if (!liveHost.openScratch(scratchPath, WorldRegionBr05ScratchOpenMode::AdoptKeepFile)) {
          std::printf("FAIL V1: AdoptKeepFile reopen err=%s\n", liveHost.lastError().utf8Ptr());
          std::fflush(stdout);
          return 1;
        }
        reopen = 1;
        for (auto const& sector : sectors) {
          if (liveHost.ensureSectorLoaded(sector))
            ++ready2;
        }
        auto frame2 = liveHost.captureRegionalSnapshots(/*step*/ 2);
        captured2 = frame2 ? frame2->size() : 0;
        liveHost.closeScratch();
      } else {
        liveHost.closeScratch();
      }
      liveHost.wipeScratch();

      v1Pass = ready >= 4 && frame && frame->size() >= 1 && stored >= 1 && consumed >= 1;
      if (d3Reopen)
        v1Pass = v1Pass && wipedMid == 0 && reopen == 1 && ready2 >= 4 && captured2 >= 1;
      std::printf("V1: ready=%llu captured=%zu stored=%llu consumed=%llu pass=%d",
          (unsigned long long)ready, frame ? frame->size() : 0, (unsigned long long)stored,
          (unsigned long long)consumed, v1Pass ? 1 : 0);
      if (!liveHost.lastError().empty())
        std::printf(" err=%s", liveHost.lastError().utf8Ptr());
      std::printf("\n");
      if (d3Reopen) {
        char const* token = (v1Pass && wipedMid == 0 && reopen == 1) ? "HARNESS_OK" : "HARNESS_MISS_REOPEN";
        std::printf(
            "A4-D3: path=%s wipedMid=%d reopen=%d ready2=%llu captured2=%zu dense=0 V3sockets=OUT "
            "assets=ClientPakInTree token=%s\n",
            scratchPath.utf8Ptr(), wipedMid, reopen, (unsigned long long)ready2, captured2, token);
      }
      std::fflush(stdout);
    }

    if (runV2) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-v2.world");
      // Floating-dungeon ctor (outpost) — blank WorldTemplate(size) throws on Desktop.
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL V2: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        std::fflush(stdout);
        return 1;
      }

      WorldRegionBr05VivoV2Request req;
      req.interest = tilesBatch({0, 0}, {2, 2});
      req.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
      req.ticks = 2;
      req.dt = 1.f / 60.f;
      req.captureSnapshots = true;
      req.consumeByActiveOwner = true;

      auto result = WorldRegionBr05VivoV2Driver::run(host, req);
      host.closeScratch();
      host.wipeScratch();

      v2Pass = result.ran && result.ticksRan == 2 && result.liveUpdates >= 1 && result.noted >= 4
          && result.promoted >= 4 && result.consumed >= 1;
      std::printf(
          "V2: ticks=%u liveUpdates=%llu noted=%llu promoted=%llu consumed=%llu pass=%d\n",
          result.ticksRan, (unsigned long long)result.liveUpdates, (unsigned long long)result.noted,
          (unsigned long long)result.promoted, (unsigned long long)result.consumed, v2Pass ? 1 : 0);
      std::fflush(stdout);
    }

    if (runV3) {
      // Cloud-safe FakePeer FakeHost — no OS sockets / Desktop vivo / Steam.
      WorldRegionFakePeerMpHost host(801, 802, WorldGeometry(256, 128));
      auto result = WorldRegionBr05VivoV3Driver::run(host, WorldRegionBr05VivoV3Driver::defaultProbeRequest());
      v3Pass = WorldRegionBr05VivoV3Driver::probePass(result);
      std::printf(
          "V3: peers=%zu config=%d cross=%d partition=%d sockets=%d pass=%d\n", result.peerCount,
          result.configSyncOk ? 1 : 0, result.crossOpOk ? 1 : 0, result.partitionDropped ? 1 : 0,
          result.socketsExposed ? 1 : 0, v3Pass ? 1 : 0);
    }

    std::printf("br05_vivo: V3=%s v1=%s v2=%s verdict=%s\n", v3Pass ? "PASS" : "FAIL",
        v1Pass ? "PASS" : "FAIL", v2Pass ? "PASS" : "FAIL",
        (v1Pass && v2Pass && v3Pass) ? "PASS" : "FAIL");
    std::fflush(stdout);
    return (v1Pass && v2Pass && v3Pass) ? 0 : 1;
  } catch (std::exception const& e) {
    std::printf("FAIL exception: %s\n", e.what());
    std::fflush(stdout);
    return 1;
  }
}
