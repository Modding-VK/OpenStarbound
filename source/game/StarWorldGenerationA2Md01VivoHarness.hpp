#pragma once

#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"

#include <cstdint>

// A2-MD-VIVO OT-203 · fatia MD-01 — path vivo além prepared IDs (≠ sombra H1M100).
// Cloud FakeHost: selectOrderedCandidates → visit MicroDungeons sector level
// (não skip BaseTiles→Complete). Desktop ACEITA later: same contract + assets.
// Product WorldServer MicroDungeon factory unchanged this tip.
// DenseUint32 OFF · Programs untouched · tip-docs forbidden.
// Ban: prepared-only-as-Ok · Prefetch-skip-MD-as-Ok · shadow-m100-as-Ok · R7 invent.
// Cites: a2-md-vivo-tip-gate-GO-3d8658e8 · h1/h3/h4-a2-md-vivo-*-3d8658e8

namespace Star {

struct WorldGenerationA2Md01VivoFlags {
  static constexpr bool DenseUint32 = false;
  static constexpr bool AllowsPreparedOnlyAsOk = false;
  static constexpr bool AllowsPrefetchSkipMdAsOk = false;
  static constexpr bool AllowsShadowM100AsOk = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool RequiresGui = false;
};

struct WorldGenerationA2Md01VivoTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* MissPreparedOnly = "HARNESS_MISS_MD01_PREPARED_ONLY";
  static constexpr char const* MissNoCandidates = "HARNESS_MISS_MD01_NO_CANDIDATES";
  static constexpr char const* MissNoMdLevel = "HARNESS_MISS_MD01_NO_MD_LEVEL";
  static constexpr char const* MissPrefetchSkip = "HARNESS_MISS_MD01_PREFETCH_SKIP";
  static constexpr char const* MissShadowProxy = "HARNESS_MISS_MD01_SHADOW_PROXY";
  static constexpr char const* SkipNoAssets = "HARNESS_SKIP_NO_ASSETS";
  static constexpr char const* Probe = "world_generation_a2_md01_vivo_probe";
};

struct WorldGenerationA2Md01VivoAction {
  unsigned preparedCandidates = 0;
  unsigned md01VivoPathAction = 0; // prepared → MicroDungeons level visit
  unsigned microDungeonsLevel = 0;
  unsigned sameWs = 0;
  unsigned preparedOnlyProxy = 0; // must 0 for Ok
  unsigned prefetchSkipProxy = 0; // must 0 for Ok
  unsigned shadowProxy = 0;       // must 0 for Ok
  unsigned candidateSeedEvidence = 0;
  char const* token = WorldGenerationA2Md01VivoTokens::MissNoCandidates;

  bool aceitaOk() const {
    return preparedCandidates >= 1 && md01VivoPathAction >= 1 && microDungeonsLevel >= 1
        && sameWs >= 1 && preparedOnlyProxy == 0 && prefetchSkipProxy == 0 && shadowProxy == 0
        && candidateSeedEvidence >= 1 && token == WorldGenerationA2Md01VivoTokens::Ok
        && !WorldGenerationA2Md01VivoFlags::DenseUint32
        && !WorldGenerationA2Md01VivoFlags::AllowsPreparedOnlyAsOk
        && !WorldGenerationA2Md01VivoFlags::AllowsPrefetchSkipMdAsOk
        && !WorldGenerationA2Md01VivoFlags::AllowsShadowM100AsOk;
  }
};

// Cloud-safe Fake: prepared MD-01 candidates + explicit MicroDungeons level (vivo path).
class WorldGenerationA2Md01VivoFakeHost {
public:
  WorldGenerationPreparedProductIdentity sampleIdentity() const {
    return WorldGenerationPreparedProductIdentity{{1, 0}, 3, 5, 7};
  }

  // Happy path: ordered candidates → BaseTiles → MicroDungeons (not Complete skip).
  WorldGenerationA2Md01VivoAction runPreparedToMicroDungeons() {
    WorldGenerationA2Md01VivoAction line;
    auto identity = sampleIdentity();
    List<String> catalog{String("apexapartments"), String("humanbunker"), String("floranhut")};
    auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
        identity, 0xc0ffeeull, catalog, 42, 2);
    if (candidates.empty()) {
      line.token = WorldGenerationA2Md01VivoTokens::MissNoCandidates;
      return line;
    }
    line.preparedCandidates = (unsigned)candidates.size();
    line.candidateSeedEvidence =
        (!candidates[0].dungeonName.empty() || candidates[0].seed != 0) ? 1u : 0u;

    WorldGenerationPreparedSectorStore store;
    store.put(WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates));
    // Shadow product alone must not Ok — require vivo level visit below.
    if (WorldGenerationA2Md01VivoFlags::AllowsPreparedOnlyAsOk) {
      line.preparedOnlyProxy = 1;
      line.token = WorldGenerationA2Md01VivoTokens::MissPreparedOnly;
      return line;
    }

    WorldGenerationPrefetchWsVivoFakeHost host;
    Vec2U sector{(unsigned)identity.sector[0], (unsigned)identity.sector[1]};
    if (!host.openScratch("M:/fake/a2-md01-vivo")) {
      line.token = WorldGenerationA2Md01VivoTokens::MissNoMdLevel;
      return line;
    }
    line.sameWs = 1;
    host.seedBaseTiles(sector);
    host.seedMicroDungeons(sector);
    auto level = host.generationLevel(sector);
    if (!level || *level != WorldGenerationPrefetchWsSectorLevel::MicroDungeons) {
      line.token = WorldGenerationA2Md01VivoTokens::MissNoMdLevel;
      host.wipeScratch();
      return line;
    }
    line.microDungeonsLevel = 1;
    line.md01VivoPathAction = 1;
    line.token = WorldGenerationA2Md01VivoTokens::Ok;
    host.wipeScratch();
    return line;
  }

  // Prepared candidates only — never ACEITA (sombra ≠ vivo).
  WorldGenerationA2Md01VivoAction runPreparedOnly() {
    WorldGenerationA2Md01VivoAction line;
    auto identity = sampleIdentity();
    List<String> catalog{String("apexapartments"), String("humanbunker")};
    auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
        identity, 0xbeefull, catalog, 7, 2);
    line.preparedCandidates = (unsigned)candidates.size();
    line.candidateSeedEvidence = line.preparedCandidates >= 1 ? 1u : 0u;
    line.preparedOnlyProxy = 1;
    line.sameWs = 0;
    line.token = WorldGenerationA2Md01VivoTokens::MissPreparedOnly;
    return line;
  }

  // Prefetch-style BaseTiles→Complete skip MicroDungeons — never ACEITA MD-01 vivo.
  WorldGenerationA2Md01VivoAction runPrefetchSkipMicroDungeons() {
    WorldGenerationA2Md01VivoAction line;
    line.preparedCandidates = 1;
    line.candidateSeedEvidence = 1;
    line.prefetchSkipProxy = 1;
    line.sameWs = 1;
    WorldGenerationPrefetchWsVivoFakeHost host;
    host.openScratch("M:/fake/a2-md01-skip");
    Vec2U sector{0, 0};
    host.seedBaseTiles(sector);
    host.seedComplete(sector);
    auto level = host.generationLevel(sector);
    if (level && *level == WorldGenerationPrefetchWsSectorLevel::Complete)
      line.microDungeonsLevel = 0;
    line.token = WorldGenerationA2Md01VivoTokens::MissPrefetchSkip;
    host.wipeScratch();
    return line;
  }

  WorldGenerationA2Md01VivoAction markShadowProxy() const {
    WorldGenerationA2Md01VivoAction line;
    line.preparedCandidates = 1;
    line.candidateSeedEvidence = 1;
    line.shadowProxy = 1;
    line.sameWs = 1;
    line.token = WorldGenerationA2Md01VivoTokens::MissShadowProxy;
    return line;
  }

  WorldGenerationA2Md01VivoAction skipNoAssets() const {
    WorldGenerationA2Md01VivoAction line;
    line.token = WorldGenerationA2Md01VivoTokens::SkipNoAssets;
    return line;
  }
};

} // namespace Star
