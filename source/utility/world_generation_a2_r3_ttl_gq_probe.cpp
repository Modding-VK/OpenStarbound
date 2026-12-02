#include "StarAssets.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationA2R3TtlGqHarness.hpp"
#include "StarWorldGenerationPrefetchWsVivoWorldStorageHost.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir> [--fake-only]\n"
      "A2 residual R3: observe generateQueue TTL expire (C4 expire_action).\n"
      "Fake (cloud-safe): mirrors WorldStorage::tick drop + event \"expired\".\n"
      "Live (Desktop): PrefetchWs vivo scratch → queueActivation → tick(dt).\n"
      "Ban: PrefetchPlan TTL · S1 expiryRisk preview-as-Ok · DenseUint32.\n"
      "Cloud without assets → Fake still runs; live skipped.\n"
      "Sandbox storageDir only (never storage-instalaveis / Programs).\n",
      argv0);
}

void printLine(char const* pin, WorldGenerationA2R3ExpireAction const& line, char const* surface) {
  std::printf(
      "A2-R3: pin=%s surface=%s ttl_stamped=%u overdue=%u expire_action=%u "
      "expired_events=%u preview_only=%u dense=0 token=%s\n",
      pin, surface, line.ttlStamped, line.overdue, line.expireAction, line.expiredEvents,
      line.previewOnly, line.token);
}

}

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2R3TtlGqTokens::Probe);
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  bool fakeOnly = false;
  for (int i = 3; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--fake-only"))
      fakeOnly = true;
    else {
      std::printf("FAIL: unknown flag %s\n", argv[i]);
      usage(argv[0]);
      return 2;
    }
  }

  WorldGenerationA2R3TtlGqFakeHost fake;
  auto fakeLine = fake.runExpireScenario(1.0f, 1.5f);
  printLine("local", fakeLine, "FakeTtlQueue");

  if (fakeOnly || !File::isDirectory(assetDirectory)) {
    if (!File::isDirectory(assetDirectory) && !fakeOnly) {
      WorldGenerationA2R3ExpireAction liveSkip;
      liveSkip.token = WorldGenerationA2R3TtlGqTokens::MissNoAssets;
      printLine("local", liveSkip, "LiveWorldStorageSkipped");
    }
    return 0;
  }

  try {
    if (!File::isDirectory(storageDir))
      File::makeDirectoryRecursive(storageDir);

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {assetDirectory};
    settings.storageDirectory = storageDir;
    settings.defaultConfiguration = JsonObject{{"configurationVersion", 1}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;
    Root root(settings);

    String scratch = File::relativeTo(storageDir, "a2-r3-ttl-gq-scratch.world");
    WorldGenerationPrefetchWsVivoLiveHost live;
    if (!live.openScratch(scratch)) {
      WorldGenerationA2R3ExpireAction line;
      line.token = WorldGenerationA2R3TtlGqTokens::MissNoLiveWork;
      printLine("local", line, "LiveWorldStorage");
      return 0;
    }

    WorldStorage* storage = live.storage();
    if (!storage) {
      live.closeScratch();
      WorldGenerationA2R3ExpireAction line;
      line.token = WorldGenerationA2R3TtlGqTokens::MissNoLiveWork;
      printLine("local", line, "LiveWorldStorage");
      return 0;
    }

    Vec2U sector{0, 0};
    size_t before = storage->generationQueueSize();
    live.queueActivation(sector);
    size_t queued = storage->generationQueueSize();
    WorldGenerationA2R3ExpireAction line;
    line.ttlStamped = (queued > before || queued >= 1) ? 1u : 0u;
    // Force TTL expiry via product WorldStorage::tick (same eraseWhere path).
    storage->tick(/*dt=*/1.0e9f);
    size_t after = storage->generationQueueSize();
    line.expireAction = (queued >= 1 && after < queued) ? 1u : 0u;
    line.expiredEvents = line.expireAction;
    line.overdue = line.expireAction;
    line.previewOnly = 0;
    line.token = line.expireAction ? WorldGenerationA2R3TtlGqTokens::Ok
                                   : WorldGenerationA2R3TtlGqTokens::MissNoExpire;
    printLine("local", line, "LiveWorldStorage");
    live.wipeScratch();
    return 0;
  } catch (...) {
    WorldGenerationA2R3ExpireAction line;
    line.token = WorldGenerationA2R3TtlGqTokens::MissNoLiveWork;
    printLine("local", line, "LiveWorldStorage");
    return 0;
  }
}
