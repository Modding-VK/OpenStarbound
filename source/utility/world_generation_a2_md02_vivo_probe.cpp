#include "StarWorldGenerationA2Md02VivoHarness.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s [--fake-only] [--help]\n"
      "A2-MD-02 OT-204: tileset Root Assets / tilesetDatabase path beyond shadow fixture.\n"
      "Cloud: --fake-only → Shadow↔RootParityFake contentHash/refs Ok.\n"
      "Desktop Root live: ORDER aparte (WorldGenerationTmxRootTilesetSource).\n"
      "DenseUint32 OFF · tip-docs forbidden.\n"
      "Cite: a2-md02-tip-gate-GO-bfc6f842 · h3-md02-tip-design-HOLD-bfc6f842\n",
      argv0);
}

void printLine(char const* pin, WorldGenerationA2Md02VivoAction const& line) {
  std::printf(
      "A2-MD02: pin=%s pathNormalizeOk=%u shadowDecodeOk=%u rootParityDecodeOk=%u "
      "contentHashMatch=%u tilesetRefMatch=%u dense=%u token=%s\n",
      pin, line.pathNormalizeOk, line.shadowDecodeOk, line.rootParityDecodeOk, line.contentHashMatch,
      line.tilesetRefMatch, line.dense, line.token);
}

} // namespace

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2Md02VivoTokens::Probe);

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
    std::printf("%s\n", WorldGenerationA2Md02VivoTokens::SkipNoAssets);
    return 3;
  }

  WorldGenerationA2Md02VivoFakeHost fake;
  auto line = fake.runShadowVsRootParityFake();
  printLine("bfc6f842", line);
  return line.aceitaOk() ? 0 : 1;
}
