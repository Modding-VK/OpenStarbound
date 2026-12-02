#include "StarWorldGenerationA2Md01VivoHarness.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s [--fake-only] [--md01-vivo] [--help]\n"
      "A2-MD-VIVO OT-203 MD-01: prepared candidates → MicroDungeons level (vivo path).\n"
      "Cloud: --fake-only → FakeHost Ok/Miss shape (ACEITA = Desktop later).\n"
      "Ban: prepared-only / Prefetch-skip-MD / shadow-m100 as Ok. DenseUint32 OFF.\n"
      "Cite: a2-md-vivo-tip-gate-GO-3d8658e8 · h1/h3/h4 MD vivo cites\n",
      argv0);
}

void printLine(char const* pin, WorldGenerationA2Md01VivoAction const& line) {
  std::printf(
      "A2-MD01: pin=%s preparedCandidates=%u md01_vivo_path_action=%u microDungeonsLevel=%u "
      "sameWs=%u preparedOnlyProxy=%u prefetchSkipProxy=%u shadowProxy=%u "
      "candidateSeedEvidence=%u dense=0 token=%s\n",
      pin, line.preparedCandidates, line.md01VivoPathAction, line.microDungeonsLevel, line.sameWs,
      line.preparedOnlyProxy, line.prefetchSkipProxy, line.shadowProxy, line.candidateSeedEvidence,
      line.token);
}

} // namespace

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2Md01VivoTokens::Probe);

  bool fakeOnly = false;
  bool md01Vivo = false;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--fake-only")) {
      fakeOnly = true;
    } else if (!std::strcmp(argv[i], "--md01-vivo")) {
      md01Vivo = true;
    } else if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
      usage(argv[0]);
      return 2;
    } else {
      usage(argv[0]);
      return 2;
    }
  }

  // First tip: FakeHost contract is the cloud-safe material delta.
  // Desktop ACEITA ORDER later may require assets; without them Skip.
  if (!fakeOnly && !md01Vivo) {
    // Default = fake shape (CI / NoAssets).
    fakeOnly = true;
  }

  WorldGenerationA2Md01VivoFakeHost fake;
  if (fakeOnly || md01Vivo) {
    auto ok = fake.runPreparedToMicroDungeons();
    printLine("3d8658e8", ok);
    auto preparedOnly = fake.runPreparedOnly();
    printLine("3d8658e8", preparedOnly);
    auto skip = fake.runPrefetchSkipMicroDungeons();
    printLine("3d8658e8", skip);
    return ok.aceitaOk() ? 0 : 1;
  }

  auto skip = fake.skipNoAssets();
  printLine("3d8658e8", skip);
  return 0;
}
