#include "StarFile.hpp"
#include "StarWorldGenerationA2R4FairnessGqHarness.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s [<assetDirectory> <storageDir>] [--fake-only]\n"
      "A2 residual R4: observe generateQueue fairness promote (C4 fairness_action).\n"
      "Fake (cloud-safe): multi-cohort starve → interval → fairnessPromoted.\n"
      "Live: optional Desktop seed only (promote observe = ORDER/EP); no assets → skip.\n"
      "Ban: S1 fairness_ok alone · expiryRisk · R3 expire · Prefetch Cache · DenseUint32.\n"
      "Cite tip-gate: internal/a2-r4-tip-gate-GO-9897baaa-2026-12-01.md\n",
      argv0);
}

void printLine(char const* pin, WorldGenerationA2R4FairnessAction const& line, char const* surface) {
  std::printf(
      "A2-R4: pin=%s surface=%s queued=%u fairness_action=%u preview_only=%u "
      "multi_cohort=%u banned_proxy=%u dense=0 token=%s\n",
      pin, surface, line.queuedCompeting, line.fairnessAction, line.previewOnly, line.multiCohort,
      line.bannedProxy, line.token);
}

}

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2R4FairnessTokens::Probe);

  bool fakeOnly = false;
  char const* assetDirectory = nullptr;
  char const* storageDir = nullptr;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--fake-only") || !std::strcmp(argv[i], "--help")
        || !std::strcmp(argv[i], "-h")) {
      if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
        usage(argv[0]);
        return 2;
      }
      fakeOnly = true;
    } else if (!assetDirectory) {
      assetDirectory = argv[i];
    } else if (!storageDir) {
      storageDir = argv[i];
    } else {
      std::printf("FAIL: unknown arg %s\n", argv[i]);
      usage(argv[0]);
      return 2;
    }
  }

  WorldGenerationA2R4FairnessGqFakeHost fake;
  auto fakeLine = fake.runMultiCohortFairnessScenario();
  printLine("local", fakeLine, "FakeFairnessMultiCohort");

  if (fakeOnly || !assetDirectory || !File::isDirectory(assetDirectory)) {
    if (assetDirectory && !File::isDirectory(assetDirectory) && !fakeOnly) {
      WorldGenerationA2R4FairnessAction liveSkip;
      liveSkip.token = WorldGenerationA2R4FairnessTokens::MissNoAssets;
      printLine("local", liveSkip, "LiveWorldStorageSkipped");
    }
    // Cloud-safe: Fake Ok is enough; exit 0 even if caller omitted paths.
    return 0;
  }

  // Live path: assets present but fairnessPromoted ledger needs Desktop EP/ORDER.
  // Do not claim Live Ok from seed alone (ban preview-only / incomplete observe).
  (void)storageDir;
  WorldGenerationA2R4FairnessAction live;
  live.token = WorldGenerationA2R4FairnessTokens::MissNoLiveWork;
  printLine("local", live, "LiveWorldStorage");
  return 0;
}
