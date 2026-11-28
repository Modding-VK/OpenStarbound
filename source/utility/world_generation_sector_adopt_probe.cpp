#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeSectorAdopt.hpp"
#include "StarWorldGenerationComputeSectorAdoptWorldStorage.hpp"
#include "StarWorldStorage.hpp"
#include "StarRoot.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

struct NullFacade : WorldGeneratorFacade {
  SectorGenerationResult generateSectorLevel(WorldStorage*, Sector const&, SectorGenerationLevel,
      bool) override {
    return SectorGenerationResult{true, {}};
  }
  void sectorLoadLevelChanged(WorldStorage*, Sector const&, SectorLoadLevel) override {}
  void terraformSector(WorldStorage*, Sector const&) override {}
  void initEntity(WorldStorage*, EntityId, EntityPtr const&) override {}
  void destructEntity(WorldStorage*, EntityPtr const&) override {}
  bool entityKeepAlive(WorldStorage*, EntityPtr const&) const override { return false; }
  bool entityPersistent(WorldStorage*, EntityPtr const&) const override { return false; }
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution>, Maybe<DungeonId>) override {
    return RpcPromise<Vec2I>::createFailed("sector adopt probe: placements disabled");
  }
};

WorldGenerationComputeInputIdentity makeId() {
  WorldGenerationComputeInputIdentity id;
  id.worldEpoch = 1;
  id.sequence = 1;
  id.kernelVersion = 1;
  id.kernel = WorldGenerationComputeKernel::TerrainFieldMax2;
  return id;
}

}

// Desktop RTX / Instalaveis: Root scans assetDirectories for packed.pak + opensb.pak
// (raw assetSources without preload.config → AssetException). Then WorldStorage +
// limited sector adopt (tilesMutated must stay 0).
int main(int argc, char** argv) {
  std::printf("world_generation_sector_adopt_probe\n");
  if (argc < 3) {
    std::printf("usage: %s <assetDirectory> <storageDir>\n", argv[0]);
    std::printf(
        "Desktop: CWD Instalaveis; assetDirectory = OSB assets dir containing "
        "packed.pak (+ opensb.pak); scanned via Root assetDirectories.\n");
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  Root::Settings settings{};
  settings.assetsSettings.assetTimeToLive = 60.0f;
  settings.assetsSettings.audioDecompressLimit = 0.0f;
  settings.assetsSettings.workerPoolSize = 0;
  // Scan directory for pak sources — do not pass a raw tree as assetSources.
  settings.assetDirectories = {assetDirectory};
  settings.storageDirectory = storageDir;
  settings.defaultConfiguration = JsonObject{{"configurationVersion", 1}};
  settings.logLevel = LogLevel::Error;
  settings.quiet = true;
  settings.includeUGC = false;

  try {
    Root root(settings);
    auto device = File::ephemeralFile();
    auto facade = make_shared<NullFacade>();
    // Small world: enough for sector (0,0) to be valid.
    WorldStorage storage(Vec2U(64, 64), device, facade);
    WorldStorageComputeSectorAdoptHost host(&storage);

    WorldGenerationComputeService service;
    List<uint32_t> input{0x00200010u};
    auto identity = makeId();
    uint64_t fp = WorldGenerationComputeService::fingerprintInput(input);
    auto ticket = service.submit(identity, input, 0u, WorldGenerationComputeBackend::CpuReference);
    if (!ticket) {
      std::printf("FAIL: submit refused\n");
      return 1;
    }

    WorldGenerationComputePublishGate gate;
    gate.setLivePublishLimited(true);
    auto staged = gate.stageReady(service, *ticket, identity, fp);
    if (staged.verdict != WorldGenerationComputePublishVerdict::Staged) {
      std::printf("FAIL: stage verdict=%s\n",
          WorldGenerationComputePublishGate::publishVerdictName(staged.verdict));
      return 1;
    }
    if (gate.applyToLiveWorld(staged) != WorldGenerationComputePublishVerdict::PublishedLiveLimited
        || !gate.livePublication()) {
      std::printf("FAIL: live publish limited\n");
      return 1;
    }

    WorldGenerationComputeSectorAdopt adopt;
    adopt.setEnabled(true);
    auto rec = adopt.adopt(&host, Vec2I(0, 0), *gate.livePublication());
    std::printf("sector_adopt: verdict=%s tilesMutated=%d sector=(%d,%d) values=%zu\n",
        WorldGenerationComputeSectorAdopt::adoptVerdictName(rec.verdict),
        rec.tilesMutated ? 1 : 0, rec.sector[0], rec.sector[1], rec.valueCount);

    if (rec.verdict != WorldGenerationComputeSectorAdoptVerdict::AdoptedSectorLimited
        || rec.tilesMutated) {
      std::printf("FAIL: adopt\n");
      return 1;
    }

    // Confirm tile array still empty/unloaded for sector — no generation applied.
    auto level = storage.sectorGenerationLevel(WorldStorage::Sector{(size_t)0, (size_t)0});
    std::printf("sector_adopt: storage_generationLevel_present=%d\n", level ? 1 : 0);
    std::printf("PASS: sector adopt limited (receipt only; tiles not mutated)\n");
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    return 1;
  }
}
