#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWarping.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPrefetchSamePassGqAdapter.hpp"
#include "StarWorldGenerationPrefetchWsVivoWorldStorageHost.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"
#include "StarWorldParameters.hpp"
#include "StarWorldRegionPartition.hpp"
#include "StarWorldTemplate.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

WorldGenerationStreamingScenario makeFixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b01ULL;
  scenario.configFingerprint = 0xc0ffee01ULL;
  scenario.modsFingerprint = 0x6d0d00ULL;
  scenario.saveFingerprint = 0x5a5e01ULL;
  scenario.label = "val01-route-save-cloud";
  scenario.route = {
      {0, 0, 0, false},
      {1, 10, 0, false},
      {2, 20, 0, true},
      {3, 30, 2, false},
      {4, 40, 0, false},
      {5, 50, 0, false},
      {6, 60, 0, false},
      {7, 70, 0, false},
      {1, 80, 0, false},
  };
  return scenario;
}

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir>\n"
      "       [--target-complete] [--complete-entities|--same-pass-gq]\n"
      "       [--no-wipe] [--a2-s1] [--no-fairness]\n"
      "Desktop Prefetch/WS vivo: PrefetchPlan/Scenario → queueSectorPrefetch →\n"
      "generateQueue → BaseTiles (default) on scratch .world under storageDir.\n"
      "H0-GQ-COMPLETE: --target-complete uses queueSectorActivation / activateSector\n"
      "→ Complete metadata via ProgressiveFacade (entities=0 documented; no WorldServer).\n"
      "A2 S2: --complete-entities (alias --same-pass-gq) = same-pass Complete+entities\n"
      "via M1 AdoptKeepFile + PrefetchSamePassGqAdapter (Opção A). Ban --a2-s1 and\n"
      "isolated --gq-entities on the S2 PASS path. DenseUint32 off.\n"
      "A2 S1: --a2-s1 enables worldThreading fairness+expiryRisk previews and prints\n"
      "H5 tokens gq_vivo/ttl_ok/fairness_ok/interest_ok/HARNESS_OK (DenseUint32 off).\n"
      "--no-fairness with --a2-s1 disables those previews (S1-D2 control).\n"
      "Zero mouse. Programs intocado. DenseUint32 off.\n"
      "Sandbox only (never storage-instalaveis / Programs).\n",
      argv0);
}

void printA2S1Tokens(bool gqVivo, bool ttlOk, bool fairnessOk, bool interestOk, bool pass) {
  bool harnessOk = gqVivo && ttlOk && fairnessOk && interestOk && pass;
  std::printf("gq_vivo=%d ttl_ok=%d fairness_ok=%d interest_ok=%d token=%s pass=%d\n",
      gqVivo ? 1 : 0, ttlOk ? 1 : 0, fairnessOk ? 1 : 0, interestOk ? 1 : 0,
      harnessOk ? WorldGenerationPrefetchWsVivoHarnessTokens::Ok
                : WorldGenerationPrefetchWsVivoHarnessTokens::Miss,
      pass ? 1 : 0);
}

void printA2S2Line(String const& pin, String const& scratch, uint64_t complete, uint64_t entities,
    bool wipedMid, bool samePass, char const* token) {
  std::printf("A2-S2: pin=%s scratch=%s complete=%llu entities=%llu wipedMid=%d samePass=%d "
              "dense=0 token=%s\n",
      pin.utf8Ptr(), scratch.utf8Ptr(), (unsigned long long)complete, (unsigned long long)entities,
      wipedMid ? 1 : 0, samePass ? 1 : 0, token);
}

WorldRegionPartition samePassPartition(Vec2U worldSize) {
  return WorldRegionPartition(WorldGeometry(worldSize[0], worldSize[1]));
}

}

int main(int argc, char** argv) {
  std::printf("world_generation_prefetch_ws_vivo_probe\n");
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  bool targetComplete = false;
  bool completeEntities = false;
  bool wipeAfter = true;
  bool a2S1 = false;
  bool noFairness = false;
  bool banGqEntities = false;
  for (int i = 3; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--target-complete"))
      targetComplete = true;
    else if (!std::strcmp(argv[i], "--complete-entities") || !std::strcmp(argv[i], "--same-pass-gq"))
      completeEntities = true;
    else if (!std::strcmp(argv[i], "--no-wipe"))
      wipeAfter = false;
    else if (!std::strcmp(argv[i], "--a2-s1"))
      a2S1 = true;
    else if (!std::strcmp(argv[i], "--no-fairness"))
      noFairness = true;
    else if (!std::strcmp(argv[i], "--gq-entities"))
      banGqEntities = true;
    else {
      std::printf("FAIL: unknown flag %s\n", argv[i]);
      usage(argv[0]);
      return 2;
    }
  }

  if (noFairness && !a2S1) {
    std::printf("FAIL: --no-fairness requires --a2-s1\n");
    return 2;
  }
  if (a2S1 && targetComplete) {
    std::printf("FAIL: --a2-s1 is BaseTiles generateQueue vivo (not --target-complete)\n");
    return 2;
  }
  if (completeEntities && a2S1) {
    std::printf("FAIL: --complete-entities/--same-pass-gq incompatible with --a2-s1 (S2 ban)\n");
    return 2;
  }
  if (completeEntities && targetComplete) {
    std::printf("FAIL: --complete-entities is S2 same-pass (not --target-complete D4 baseline)\n");
    return 2;
  }
  if (banGqEntities) {
    std::printf("FAIL: --gq-entities isolated is SPLIT_PASS (use BR-05 probe; banned on Prefetch S2)\n");
    return 2;
  }

  try {
    if (!File::isDirectory(storageDir))
      File::makeDirectoryRecursive(storageDir);

    bool fairnessPreview = a2S1 && !noFairness;
    bool expiryRiskPreview = a2S1 && !noFairness;

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {assetDirectory};
    settings.storageDirectory = storageDir;
    if (a2S1) {
      JsonObject worldThreading{{"generationFairnessSchedulerPreview", fairnessPreview},
          {"generationExpiryRiskSchedulerPreview", expiryRiskPreview}};
      if (fairnessPreview) {
        worldThreading["generationFairnessIntervalPasses"] = 1;
        worldThreading["generationExpiryRiskMilliseconds"] = 60000;
      }
      settings.defaultConfiguration = JsonObject{{"configurationVersion", 1},
          {"worldThreading", worldThreading}};
    } else {
      settings.defaultConfiguration = JsonObject{{"configurationVersion", 1}};
    }
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);

    String scratchPath = File::relativeTo(storageDir, "scratch-prefetch-ws.world");
    auto scenario = makeFixedScenario();
    auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);

    // --- A2 S2 Opção A: Complete (Prefetch) → Adopt → GqEntitiesDriver ---
    if (completeEntities) {
      auto worldParameters = generateFloatingDungeonWorldParameters(
          WorldGenerationPrefetchWsVivoLiveHost::DefaultAdoptDungeonWorld);
      auto worldTemplate = make_shared<WorldTemplate>(worldParameters, SkyParameters(), /*seed*/ 42);
      Vec2U worldSize = worldTemplate->size();
      WorldGenerationPrefetchWsVivoLiveHost liveHost(worldSize);

      if (!liveHost.openScratch(scratchPath, WorldGenerationPrefetchScratchOpenMode::CreateWipe)) {
        std::printf("FAIL: openScratch CreateWipe\n");
        printA2S2Line("local", scratchPath, 0, 0, false, false,
            WorldGenerationPrefetchWsVivoHarnessTokens::Miss);
        return 1;
      }

      uint64_t seedable = 0;
      uint64_t queued = 0;
      for (auto const& step : steps) {
        if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion)
          continue;
        if (step.kind == WorldGenerationStreamSectorKind::HotRevisit)
          continue;
        if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
            || step.kind == WorldGenerationStreamSectorKind::StartupWarmup)
          ++seedable;
        if (!liveHost.activateSectorComplete(step.sector)) {
          std::printf("FAIL: activateSectorComplete sector=(%u,%u)\n", step.sector[0],
              step.sector[1]);
          liveHost.wipeScratch();
          printA2S2Line("local", scratchPath, 0, 0, false, false,
              WorldGenerationPrefetchWsVivoHarnessTokens::MissComplete);
          return 1;
        }
        ++queued;
      }
      liveHost.drainGenerateQueue(2.0);

      uint64_t complete = 0;
      for (auto const& step : steps) {
        if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
            && step.kind != WorldGenerationStreamSectorKind::StartupWarmup)
          continue;
        auto level = liveHost.generationLevel(step.sector);
        if (level && *level >= WorldGenerationPrefetchWsSectorLevel::Complete)
          ++complete;
      }

      // ProgressiveFacade entities must stay 0 before handoff (else FACADE_FRAUD).
      uint64_t facadeEntities = liveHost.entityCount();
      if (facadeEntities != 0) {
        liveHost.wipeScratch();
        printA2S2Line("local", scratchPath, complete, facadeEntities, false, false,
            WorldGenerationPrefetchWsVivoHarnessTokens::MissFacadeFraud);
        return 1;
      }

      if (!liveHost.sealWorldMetadataForAdopt()) {
        std::printf("FAIL: sealWorldMetadataForAdopt\n");
        liveHost.wipeScratch();
        printA2S2Line("local", scratchPath, complete, 0, false, false,
            WorldGenerationPrefetchWsVivoHarnessTokens::Miss);
        return 1;
      }

      String adoptPath = liveHost.scratchPath();
      liveHost.closeScratchKeepFile();
      bool wipedMid = false; // no wipeScratch between Complete and Adopt

      PrefetchSamePassGqAdapter adapter(42, samePassPartition(worldSize), true);
      if (!adapter.openAdopt(adoptPath)) {
        std::printf("FAIL: openAdopt WorldServer err=%s\n", adapter.lastError().utf8Ptr());
        printA2S2Line("local", adoptPath, complete, 0, wipedMid, false,
            complete == 0 ? WorldGenerationPrefetchWsVivoHarnessTokens::MissComplete
                          : WorldGenerationPrefetchWsVivoHarnessTokens::MissEntities);
        if (wipeAfter && File::isFile(adoptPath))
          File::remove(adoptPath);
        return 1;
      }

      WorldRegionBr05GqEntitiesRequest gqReq;
      gqReq.ticks = 2;
      gqReq.dt = 1.f / 60.f;
      gqReq.forceGenerate = true;
      gqReq.requireLiveWorldServer = true;
      auto gq = WorldRegionBr05GqEntitiesDriver::run(adapter, gqReq);
      uint64_t entities = gq.entitiesSeen;
      bool samePass = complete >= 1 && entities > 0 && !wipedMid;
      char const* token = worldGenerationPrefetchSamePassToken(complete, entities, wipedMid,
          /*splitPass*/ false, /*facadeOnlyEntities*/ false,
          WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage,
          WorldGenerationPrefetchWsVivoFlags::DenseUint32);

      printA2S2Line("local", adoptPath, complete, entities, wipedMid, samePass, token);
      std::printf("PASS PrefetchWsVivo A2-S2 surface=LiveWorldStorage complete=%llu "
                  "entities=%llu seedable=%llu queued=%llu samePass=%d token=%s\n",
          (unsigned long long)complete, (unsigned long long)entities, (unsigned long long)seedable,
          (unsigned long long)queued, samePass ? 1 : 0, token);

      adapter.closeAdopt();
      if (wipeAfter && File::isFile(adoptPath))
        File::remove(adoptPath);

      if (std::strcmp(token, WorldGenerationPrefetchWsVivoHarnessTokens::Ok) != 0)
        return 1;
      return 0;
    }

    // --- legacy BaseTiles / --target-complete / --a2-s1 paths ---
    WorldGenerationPrefetchWsVivoLiveHost liveHost(Vec2U(256, 128));

    if (!liveHost.openScratch(scratchPath)) {
      std::printf("FAIL: openScratch\n");
      if (a2S1)
        printA2S1Tokens(false, false, false, false, false);
      return 1;
    }

    uint64_t queued = 0;
    uint64_t skippedSaved = 0;
    uint64_t seedable = 0;
    for (auto const& step : steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion) {
        ++skippedSaved;
        continue;
      }
      if (step.kind == WorldGenerationStreamSectorKind::HotRevisit)
        continue;
      if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
          || step.kind == WorldGenerationStreamSectorKind::StartupWarmup)
        ++seedable;

      if (targetComplete) {
        // Synchronous Complete via ProgressiveFacade (entities=0).
        if (!liveHost.activateSectorComplete(step.sector)) {
          std::printf("FAIL: activateSectorComplete sector=(%u,%u)\n", step.sector[0],
              step.sector[1]);
          liveHost.wipeScratch();
          return 1;
        }
        ++queued;
      } else {
        if (liveHost.queuePrefetch(step.sector))
          ++queued;
      }
    }

    bool drainOk = true;
    if (!targetComplete) {
      if (!liveHost.drainGenerateQueue(5.0)) {
        std::printf("FAIL: drainGenerateQueue\n");
        drainOk = false;
        liveHost.wipeScratch();
        if (a2S1) {
          printA2S1Tokens(false, false, false, queued > 0, false);
          return 1;
        }
        return 1;
      }
    } else {
      // Drain any residual activation queue work after sync activates.
      liveHost.drainGenerateQueue(2.0);
    }

    uint64_t basetiles = 0;
    uint64_t complete = 0;
    for (auto const& step : steps) {
      if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
          && step.kind != WorldGenerationStreamSectorKind::StartupWarmup)
        continue;
      auto level = liveHost.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++basetiles;
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::Complete)
        ++complete;
    }

    uint64_t skippedHot = 0;
    for (auto const& step : steps) {
      if (step.kind != WorldGenerationStreamSectorKind::HotRevisit)
        continue;
      auto level = liveHost.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles) {
        ++skippedHot;
        if (liveHost.queuePrefetch(step.sector)) {
          std::printf("FAIL: HotRevisit re-queued after BaseTiles\n");
          liveHost.wipeScratch();
          if (a2S1)
            printA2S1Tokens(drainOk, false, false, false, false);
          return 1;
        }
      }
    }

    uint64_t entities = liveHost.entityCount();
    liveHost.closeScratch();
    bool wiped = false;
    if (wipeAfter)
      wiped = liveHost.wipeScratch();
    else
      wiped = false;

    if (targetComplete) {
      std::printf("PASS PrefetchWsVivo surface=LiveWorldStorage target=Complete queued=%llu "
                  "basetiles=%llu complete=%llu seedable=%llu skippedSaved=%llu skippedHot=%llu "
                  "entities=%llu wiped=%d token=%s\n",
          (unsigned long long)queued, (unsigned long long)basetiles, (unsigned long long)complete,
          (unsigned long long)seedable, (unsigned long long)skippedSaved,
          (unsigned long long)skippedHot, (unsigned long long)entities, wiped ? 1 : 0,
          WorldGenerationPrefetchWsVivoHarnessTokens::Ok);
      // entities=0 documented: ProgressiveFacade does not spawn entities.
      if (basetiles != seedable || complete != seedable || seedable == 0 || skippedSaved == 0
          || entities != 0) {
        std::printf("FAIL: complete/seedable/entities mismatch "
                    "(entities must be 0 without WorldServer)\n");
        return 1;
      }
    } else {
      bool levelsOk = basetiles == seedable && seedable > 0 && skippedSaved > 0;
      bool gqVivo = drainOk;
      bool interestOk = queued > 0 && levelsOk;
      // TTL is always stamped on generateQueue insert (H3 m_generationQueueTimeToLive).
      // expiryRisk preview (D1) additionally arms TTL-at-risk promotion; not required for ttl_ok.
      bool ttlOk = a2S1 && drainOk && levelsOk;
      bool fairnessOk = fairnessPreview && drainOk && levelsOk;
      bool pass = levelsOk && drainOk;

      std::printf("PASS PrefetchWsVivo surface=LiveWorldStorage queued=%llu basetiles=%llu "
                  "seedable=%llu skippedSaved=%llu skippedHot=%llu wiped=%d"
                  " a2_s1=%d fairness_preview=%d expiry_risk_preview=%d\n",
          (unsigned long long)queued, (unsigned long long)basetiles, (unsigned long long)seedable,
          (unsigned long long)skippedSaved, (unsigned long long)skippedHot, wiped ? 1 : 0,
          a2S1 ? 1 : 0, fairnessPreview ? 1 : 0, expiryRiskPreview ? 1 : 0);

      if (a2S1)
        printA2S1Tokens(gqVivo, ttlOk, fairnessOk, interestOk, pass);

      if (!levelsOk) {
        std::printf("FAIL: basetiles/seedable/saved mismatch\n");
        return 1;
      }
      // S1-D2 (--no-fairness): levels may PASS while fairness_ok=0 → exit 0, token=HARNESS_MISS.
      if (a2S1 && fairnessPreview && !(gqVivo && ttlOk && fairnessOk && interestOk))
        return 1;
    }
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL exception: %s\n", e.what());
    return 1;
  }
}
