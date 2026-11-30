#pragma once

#include "StarList.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldGenerationComputeServerTileMaterialize.hpp"
#include "StarWorldGenerationPrefetchL5WsGlueHarness.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"

#include <cstdint>
#include <cstring>
#include <map>

namespace Star {

// H0-PATH-B-CONTINUOUS (Project GO A1): Prefetch generateQueue → L5 LiveInstall
// on the SAME host/world without an intervening wipe (Path B residual wiped=1).
// Path A cloud: ContinuousFakeHost (levels + biomes).
// Path B Desktop: LiveHost.storage() + WorldStorageComputeLiveInstallHost (cite).
// DenseUint32 off · ZERO mouse · no H4 probe edit · no H2 PrefetchPlan edit.

class WorldGenerationPrefetchL5ContinuousFlags {
public:
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
  static constexpr bool StbcInstallToLive = false;
};

class WorldGenerationPrefetchL5ContinuousTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
};

class WorldGenerationPrefetchL5ContinuousCite {
public:
  static constexpr char const* L5WsProbeTarget = "world_generation_l5_ws_live_install_probe";
  static constexpr char const* WsHostType = "WorldStorageComputeLiveInstallHost";
  static constexpr char const* BridgeApi = "materializeServerTileThenInstallLive";
  static constexpr char const* ContinuousProbe = "world_generation_prefetch_l5_continuous_probe";
};

// Cloud-safe fake: Prefetch BaseTiles levels + LiveInstall biomes on one object.
struct WorldGenerationPrefetchL5ContinuousFakeHost : WorldGenerationComputeLiveInstallHost {
  List<BiomeIndex> liveBlock;
  List<BiomeIndex> liveEnv;

  struct Vec2ULess {
    bool operator()(Vec2U const& a, Vec2U const& b) const {
      return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]);
    }
  };
  std::map<Vec2U, WorldGenerationPrefetchWsSectorLevel, Vec2ULess> m_levels;
  bool m_open = false;
  bool wipedMid = false;

  bool openScratch(String const&) {
    m_levels.clear();
    wipedMid = false;
    m_open = true;
    liveBlock.clear();
    liveEnv.clear();
    return true;
  }

  bool queueAndDrainPrefetch(Vec2U sector) {
    if (!m_open || wipedMid)
      return false;
    auto it = m_levels.find(sector);
    if (it != m_levels.end() && it->second >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
      return false;
    m_levels[sector] = WorldGenerationPrefetchWsSectorLevel::BaseTiles;
    return true;
  }

  Maybe<WorldGenerationPrefetchWsSectorLevel> generationLevel(Vec2U sector) const {
    if (!m_open || wipedMid)
      return {};
    auto it = m_levels.find(sector);
    if (it == m_levels.end())
      return WorldGenerationPrefetchWsSectorLevel::None;
    return it->second;
  }

  // Simulates Path B wiped=1 mid-pipeline — destroys Prefetch levels.
  bool wipeMid() {
    m_levels.clear();
    wipedMid = true;
    liveBlock.clear();
    liveEnv.clear();
    return true;
  }

  bool wipeAfter() {
    m_levels.clear();
    liveBlock.clear();
    liveEnv.clear();
    m_open = false;
    wipedMid = false;
    return true;
  }

  bool sectorReady(Vec2I const& sector) override {
    if (!m_open || wipedMid)
      return false;
    Vec2U u{(uint32_t)sector[0], (uint32_t)sector[1]};
    auto level = generationLevel(u);
    if (!level || *level < WorldGenerationPrefetchWsSectorLevel::BaseTiles)
      return false;
    if (liveBlock.empty()) {
      size_t n = WorldGenerationComputeLiveInstall::sectorTileWordCount();
      for (size_t i = 0; i < n; ++i) {
        liveBlock.append((BiomeIndex)0);
        liveEnv.append((BiomeIndex)9);
      }
    }
    return true;
  }

  bool snapshotBlockBiomes(Vec2I const&, List<BiomeIndex>& out) override {
    out = liveBlock;
    return out.size() == WorldGenerationComputeLiveInstall::sectorTileWordCount();
  }
  bool applyBlockBiomes(Vec2I const&, List<BiomeIndex> const& channel) override {
    liveBlock = channel;
    return true;
  }
  bool restoreBlockBiomes(Vec2I const&, List<BiomeIndex> const& snapshot) override {
    liveBlock = snapshot;
    return true;
  }
  bool snapshotEnvironmentBiomes(Vec2I const&, List<BiomeIndex>& out) override {
    out = liveEnv;
    return out.size() == WorldGenerationComputeLiveInstall::sectorTileWordCount();
  }
  bool applyEnvironmentBiomes(Vec2I const&, List<BiomeIndex> const& channel) override {
    liveEnv = channel;
    return true;
  }
  bool restoreEnvironmentBiomes(Vec2I const&, List<BiomeIndex> const& snapshot) override {
    liveEnv = snapshot;
    return true;
  }
};

struct WorldGenerationPrefetchL5ContinuousResult {
  uint64_t prefetched = 0;
  uint64_t offeredL5 = 0;
  uint64_t basetilesBeforeL5 = 0;
  uint64_t basetilesAfterL5 = 0;
  uint64_t installedLive = 0;
  uint64_t rolledBack = 0;
  uint64_t refused = 0;
  bool wipedMid = false;
  bool continuous = false;
  bool denseUint32 = false;
  char const* harnessToken = WorldGenerationPrefetchL5ContinuousTokens::Miss;

  bool harnessOk() const {
    return harnessToken
        && std::strcmp(harnessToken, WorldGenerationPrefetchL5ContinuousTokens::Ok) == 0;
  }
};

class WorldGenerationPrefetchL5ContinuousDriver {
public:
  // Prefetch BaseTiles seed kinds (queue/drain). HotRevisit reuses prior BaseTiles.
  static bool isPrefetchSeedKind(WorldGenerationStreamSectorKind kind) {
    return kind == WorldGenerationStreamSectorKind::NewTerrain
        || kind == WorldGenerationStreamSectorKind::StartupWarmup;
  }

  // L5 runWsShaped offer set — includes HotRevisit (cite glue harness).
  static bool isL5OfferKind(WorldGenerationStreamSectorKind kind) {
    return kind == WorldGenerationStreamSectorKind::NewTerrain
        || kind == WorldGenerationStreamSectorKind::StartupWarmup
        || kind == WorldGenerationStreamSectorKind::HotRevisit;
  }

  static WorldGenerationComputeLivePublication makeFakeBiomePublication(
      uint64_t sequence, uint32_t biomeWord = 5u) {
    return WorldGenerationPrefetchL5WsGlueDriver::makeFakeBiomePublication(sequence, biomeWord);
  }

  // Path A cloud: Prefetch levels then L5 on same ContinuousFakeHost · no mid-wipe.
  static WorldGenerationPrefetchL5ContinuousResult runFakeContinuous(
      WorldGenerationComputeRuntime& runtime,
      WorldGenerationPrefetchL5ContinuousFakeHost& host,
      List<WorldGenerationPrefetchWsVivoStep> const& steps,
      WorldGenerationComputeLivePublication const& publication,
      bool wipeMidBeforeL5 = false) {
    WorldGenerationPrefetchL5ContinuousResult result;
    result.denseUint32 = WorldGenerationPrefetchL5ContinuousFlags::DenseUint32;
    result.harnessToken = WorldGenerationPrefetchL5ContinuousTokens::Miss;

    if (!host.openScratch(String("scratch-prefetch-l5-continuous-fake")))
      return result;

    for (auto const& step : steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion)
        continue;
      if (!isPrefetchSeedKind(step.kind))
        continue;
      if (host.queueAndDrainPrefetch(step.sector))
        ++result.prefetched;
    }

    for (auto const& step : steps) {
      if (!isPrefetchSeedKind(step.kind))
        continue;
      auto level = host.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++result.basetilesBeforeL5;
    }

    if (wipeMidBeforeL5) {
      host.wipeMid();
      result.wipedMid = true;
    }

    if (publication.identity.kernel == WorldGenerationComputeKernel::DenseUint32Xor) {
      result.denseUint32 = true;
      ++result.refused;
      host.wipeAfter();
      return result;
    }

    auto glue = WorldGenerationPrefetchL5WsGlueDriver::runWsShaped(
        runtime, &host, steps, publication);
    result.offeredL5 = glue.offered;
    result.installedLive = glue.installedLive;
    result.rolledBack = glue.rolledBack;
    result.refused += glue.refused;

    for (auto const& step : steps) {
      if (!isPrefetchSeedKind(step.kind))
        continue;
      auto level = host.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++result.basetilesAfterL5;
    }

    // Continuous Prefetch levels persist; L5 equality uses offered (HotRevisit inclusive).
    result.continuous = !result.wipedMid && result.basetilesBeforeL5 > 0
        && result.basetilesAfterL5 == result.basetilesBeforeL5
        && result.basetilesAfterL5 == result.prefetched;

    if (result.continuous && result.offeredL5 > 0
        && result.installedLive == result.offeredL5
        && result.rolledBack == result.offeredL5 && result.refused == 0 && !result.denseUint32
        && !WorldGenerationPrefetchL5ContinuousFlags::DenseUint32
        && WorldGenerationPrefetchL5ContinuousFlags::StbcInstallToLive == false) {
      result.harnessToken = WorldGenerationPrefetchL5ContinuousTokens::Ok;
    }

    host.wipeAfter();
    return result;
  }

  // Path B Desktop helper: after LiveHost Prefetch drain (no wipe), run L5 on storage().
  // Caller owns Root/LiveHost open+close+wipe. Returns glue result + continuous flag.
  static WorldGenerationPrefetchL5ContinuousResult evaluateContinuousLevels(
      WorldGenerationPrefetchWsVivoHost const& prefetchHost,
      WorldGenerationPrefetchL5WsGlueResult const& glue,
      List<WorldGenerationPrefetchWsVivoStep> const& steps,
      uint64_t prefetched) {
    WorldGenerationPrefetchL5ContinuousResult result;
    result.prefetched = prefetched;
    result.offeredL5 = glue.offered;
    result.installedLive = glue.installedLive;
    result.rolledBack = glue.rolledBack;
    result.refused = glue.refused;
    result.denseUint32 = glue.denseUint32;
    result.harnessToken = WorldGenerationPrefetchL5ContinuousTokens::Miss;

    for (auto const& step : steps) {
      if (!isPrefetchSeedKind(step.kind))
        continue;
      auto level = prefetchHost.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++result.basetilesAfterL5;
    }
    result.basetilesBeforeL5 = prefetched; // caller verified before L5
    // Prefetch BaseTiles continuity vs prefetched; L5 vs offered (includes HotRevisit).
    result.continuous = result.basetilesAfterL5 == prefetched && prefetched > 0
        && glue.offered > 0 && glue.installedLive == glue.offered
        && glue.rolledBack == glue.offered && glue.refused == 0 && !glue.denseUint32;

    if (result.continuous)
      result.harnessToken = WorldGenerationPrefetchL5ContinuousTokens::Ok;
    return result;
  }
};

}
