#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationLivePublishOsWorldStorageHost.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

#include <cstdio>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir>\n"
      "H3 OS WorldStorage vivo probe (T2): authorizeLiveInstall → LiveDeferred\n"
      "AuthorizedSandbox → loadHarnessSector on scratch-h3-os-ws.world.\n"
      "Zero mouse. Programs intocado. DenseUint32 off. Sandbox only.\n",
      argv0);
}

WorldGenerationPreparedProductIdentity sampleIdentity() {
  return WorldGenerationPreparedProductIdentity{{1, 1}, 7, 8, 9};
}

}

int main(int argc, char** argv) {
  std::printf("world_generation_h3_os_ws_vivo_probe\n");
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);

  try {
    if (!File::isDirectory(storageDir))
      File::makeDirectoryRecursive(storageDir);

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {assetDirectory};
    settings.storageDirectory = storageDir;
    // Empty worldThreading avoids Desktop null-bool merge (af659805).
    settings.defaultConfiguration = JsonObject{
        {"configurationVersion", 1},
        {"worldThreading", JsonObject{}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);

    String scratchPath = File::relativeTo(storageDir, "scratch-h3-os-ws.world");
    WorldGenerationLivePublishOsWorldStorageHost host;
    if (!host.openScratch(scratchPath)) {
      std::printf("FAIL: openScratch (%s)\n", host.lastError().utf8Ptr());
      return 1;
    }

    WorldGenerationPreparedSectorStore store;
    WorldGenerationLivePublishBridge bridge;
    auto identity = sampleIdentity();
    auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, 0x45u, 64));
    if (!store.authorizeLiveInstall(id)) {
      std::printf("FAIL: authorizeLiveInstall\n");
      return 1;
    }
    auto staged = store.stageHandoff(3, id, identity);
    if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
      std::printf("FAIL: stageHandoff\n");
      return 1;
    }
    auto intent = bridge.prepareFromStaged(
        store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
    if (intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
        || !intent.writesWorldStorage) {
      std::printf("FAIL: prepare AuthorizedSandbox (outcome=%u writes=%d)\n",
          (unsigned)intent.outcome, (int)intent.writesWorldStorage);
      return 1;
    }

    auto record = host.applyAuthorizedSandbox(bridge, intent);
    if (record.outcome != WorldGenerationLivePublishOsStorageOutcome::Committed
        || !record.writesWorldStorage) {
      std::printf("FAIL: OS apply (outcome=%u writes=%d err=%s)\n",
          (unsigned)record.outcome, (int)record.writesWorldStorage, host.lastError().utf8Ptr());
      return 1;
    }

    std::printf("PASS: sector=(%d,%d) contentToken=%llu publishToken=%llu writesWorldStorage=1\n",
        record.sector[0], record.sector[1],
        (unsigned long long)record.contentToken,
        (unsigned long long)record.publishToken);

    host.wipeScratch();
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    return 1;
  }
}
