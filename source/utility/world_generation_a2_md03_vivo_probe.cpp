#include "StarWorldGenerationA2Md03VivoHarness.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s [--fake-only] [--help]\n"
      "A2-MD-03 PLENO: BindingPlan FromSeed vivo probe ≠ sombra selectedIndex.\n"
      "Cloud: --fake-only → SeedStable/DifferentSeed/Retry/InvertedPrep → HARNESS_OK.\n"
      "DenseUint32 OFF · tip-docs forbidden · ¬reopen tip-gate PASS_MIN.\n"
      "Cite: h0-md03-pleno-probe-glue · GO/MISS H0 A2 residual · tipPA a0d1ec5d\n",
      argv0);
}

void printLine(char const* pin, WorldGenerationA2Md03VivoAction const& line) {
  std::printf(
      "A2-MD03: pin=%s seed=%llu nChoices=%u seedStableOk=%u differentSeedDiverges=%u "
      "retrySameSeedOk=%u invertedPrepOk=%u dense=%u token=%s\n",
      pin, (unsigned long long)line.bindingSeed, line.nChoices, line.seedStableOk,
      line.differentSeedDiverges, line.retrySameSeedOk, line.invertedPrepOk, line.dense, line.token);
}

} // namespace

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2Md03VivoTokens::Probe);

  bool fakeOnly = false;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--fake-only")) {
      fakeOnly = true;
    } else if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
      usage(argv[0]);
      return 2;
    } else {
      usage(argv[0]);
      return 2;
    }
  }

  if (!fakeOnly) {
    usage(argv[0]);
    std::printf("%s\n", WorldGenerationA2Md03VivoTokens::SkipNoAssets);
    return 3;
  }

  WorldGenerationA2Md03VivoFakeHost fake;
  auto line = fake.runFromSeedFacadeEqFake();
  printLine("a0d1ec5d", line);
  return line.aceitaOk() ? 0 : 1;
}
