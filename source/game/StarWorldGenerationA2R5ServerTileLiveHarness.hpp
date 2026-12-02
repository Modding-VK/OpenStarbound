#pragma once

#include <cstdint>

// A2 residual R5 — observe/wrap Runtime::materializeServerTileThenInstallLive
// (C4 st_live_action) with Path A cloud Skip/Miss + Path B Desktop ACEITA stream.
// Product unchanged: dual gates · private requestInstallToLive=false ·
// WorldStorageComputeLiveInstallHost · Prefetch ST InstallToLive=false.
// Ban: Fake live Ok · A1 L5 alone-as-Ok · flip liveInstallLimited · DenseUint32 ·
// tip-só-docs · R6 authorize-as-install.
// Cite: internal/h0-a2-r5-tip-kickoff-pack-9897baaa-2026-12-01.md

namespace Star {

struct WorldGenerationA2R5ServerTileFlags {
  static constexpr bool DenseUint32 = false;
  static constexpr bool StbcInstallToLive = false;
  static constexpr bool AllowsPrefetchPrivateAsOk = false;
  static constexpr bool AllowsA1L5AloneAsOk = false;
  static constexpr bool AllowsFakeLiveOk = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool RequiresGui = false;
  static constexpr bool TouchesStorageInstalaveis = false;
};

struct WorldGenerationA2R5ServerTileTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* MissNoLive = "HARNESS_MISS_NO_LIVE";
  static constexpr char const* MissPrivateOnly = "HARNESS_MISS_PRIVATE_ONLY";
  static constexpr char const* MissNoSameWs = "HARNESS_MISS_NO_SAME_WS";
  static constexpr char const* MissSingleShot = "HARNESS_MISS_SINGLE_SHOT";
  static constexpr char const* MissShadowDiverge = "HARNESS_MISS_SHADOW_DIVERGE";
  static constexpr char const* SkipNoAssets = "HARNESS_SKIP_NO_ASSETS";
  static constexpr char const* Probe = "world_generation_a2_r5_servertile_live_probe";
  static constexpr char const* Bridge = "materializeServerTileThenInstallLive";
  static constexpr char const* Host = "WorldStorage";
};

struct WorldGenerationA2R5StLiveAction {
  unsigned streamPasses = 0;
  unsigned offeredSt = 0;
  unsigned stLiveAction = 0; // C4 — InstalledLiveLimited via bridge
  unsigned sameWs = 0;
  unsigned continuousStream = 0;
  unsigned privateOnlyProxy = 0; // must 0 for Ok
  unsigned a1AloneProxy = 0;     // must 0 for Ok
  unsigned refused = 0;          // must 0 for Ok
  char const* token = WorldGenerationA2R5ServerTileTokens::MissNoLive;

  // ACEITA_R5: Path B only · streamPasses≥2 · offeredSt≥1 · st_live_action≥1
  // · sameWs=1 · continuousStream=1 · refused=0 · dense=0 · !AllowsFakeLiveOk
  bool aceitaOk() const {
    return streamPasses >= 2 && offeredSt >= 1 && stLiveAction >= 1 && sameWs >= 1
        && continuousStream >= 1 && privateOnlyProxy == 0 && a1AloneProxy == 0
        && refused == 0 && token == WorldGenerationA2R5ServerTileTokens::Ok
        && !WorldGenerationA2R5ServerTileFlags::DenseUint32
        && !WorldGenerationA2R5ServerTileFlags::StbcInstallToLive
        && !WorldGenerationA2R5ServerTileFlags::AllowsPrefetchPrivateAsOk
        && !WorldGenerationA2R5ServerTileFlags::AllowsA1L5AloneAsOk
        && !WorldGenerationA2R5ServerTileFlags::AllowsFakeLiveOk;
  }
};

// Path A Fake helpers — never set stLiveAction / never Ok live (cloud-safe).
class WorldGenerationA2R5ServerTileLiveFakeHost {
public:
  WorldGenerationA2R5StLiveAction refuseInstallToLiveOffer() const {
    WorldGenerationA2R5StLiveAction line;
    line.streamPasses = 2;
    line.offeredSt = 1;
    line.stLiveAction = 0;
    line.sameWs = 1;
    line.continuousStream = 1;
    line.privateOnlyProxy = 1;
    line.token = WorldGenerationA2R5ServerTileTokens::MissPrivateOnly;
    return line;
  }

  WorldGenerationA2R5StLiveAction markSingleShot() const {
    WorldGenerationA2R5StLiveAction line;
    line.streamPasses = 1;
    line.offeredSt = 1;
    line.stLiveAction = 0;
    line.sameWs = 1;
    line.continuousStream = 0;
    line.token = WorldGenerationA2R5ServerTileTokens::MissSingleShot;
    return line;
  }

  WorldGenerationA2R5StLiveAction skipNoAssets() const {
    WorldGenerationA2R5StLiveAction line;
    line.token = WorldGenerationA2R5ServerTileTokens::SkipNoAssets;
    return line;
  }

  WorldGenerationA2R5StLiveAction markNoSameWs() const {
    WorldGenerationA2R5StLiveAction line;
    line.streamPasses = 2;
    line.offeredSt = 1;
    line.stLiveAction = 0;
    line.sameWs = 0;
    line.continuousStream = 1;
    line.token = WorldGenerationA2R5ServerTileTokens::MissNoSameWs;
    return line;
  }

  WorldGenerationA2R5StLiveAction markShadowDiverge() const {
    WorldGenerationA2R5StLiveAction line;
    line.streamPasses = 2;
    line.offeredSt = 1;
    line.stLiveAction = 0;
    line.sameWs = 1;
    line.continuousStream = 1;
    line.refused = 1;
    line.token = WorldGenerationA2R5ServerTileTokens::MissShadowDiverge;
    return line;
  }

  // Forbidden Fake claim — Must never aceitaOk even with stLiveAction=1.
  WorldGenerationA2R5StLiveAction forbiddenFakeLiveOkClaim() const {
    WorldGenerationA2R5StLiveAction line;
    line.streamPasses = 2;
    line.offeredSt = 1;
    line.stLiveAction = 1;
    line.sameWs = 1;
    line.continuousStream = 1;
    // Intentionally Ok-shaped token, but AllowsFakeLiveOk=false blocks ACEITA on Path A.
    line.token = WorldGenerationA2R5ServerTileTokens::Ok;
    return line;
  }

  WorldGenerationA2R5StLiveAction a1L5AloneProxy() const {
    WorldGenerationA2R5StLiveAction line;
    line.streamPasses = 2;
    line.offeredSt = 0;
    line.stLiveAction = 0;
    line.sameWs = 1;
    line.continuousStream = 1;
    line.a1AloneProxy = 1;
    line.token = WorldGenerationA2R5ServerTileTokens::MissNoLive;
    return line;
  }

  // Synthetic Desktop-shaped counters for unit-testing aceitaOk predicate only.
  // Not a Fake live install; Path A must not emit this as cloud ACEITA.
  static WorldGenerationA2R5StLiveAction syntheticDesktopAceitaShape() {
    WorldGenerationA2R5StLiveAction line;
    line.streamPasses = 2;
    line.offeredSt = 1;
    line.stLiveAction = 1;
    line.sameWs = 1;
    line.continuousStream = 1;
    line.privateOnlyProxy = 0;
    line.a1AloneProxy = 0;
    line.refused = 0;
    line.token = WorldGenerationA2R5ServerTileTokens::Ok;
    return line;
  }
};

}
