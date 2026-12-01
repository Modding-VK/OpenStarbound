#pragma once

#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationStreamingPrefetch.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <cstdint>
#include <cstring>
#include <map>
#include <set>

namespace Star {

// H0 Prefetch → WorldStorage install vivo (PW-B/C + H0-GQ-COMPLETE).
// Cloud FakeHost: PrefetchPlan/Scenario → queue → BaseTiles|Complete protocol
// without Root / WorldStorage. Desktop Live host: queueSectorPrefetch /
// queueSectorActivation + generateQueue. ProgressiveFacade advances metadata
// to Complete; entities stay 0 (no WorldServer). Zero mouse · DenseUint32 off.

enum class WorldGenerationPrefetchWsVivoSurface : uint8_t {
  FakeHost = 0,
  LiveWorldStorage = 1
};

// Mirrors WorldStorage::SectorGenerationLevel without pulling StarWorldStorage.hpp
// into cloud gtests. Complete == Finalize (4) on product.
enum class WorldGenerationPrefetchWsSectorLevel : uint8_t {
  None = 0,
  BaseTiles = 1,
  MicroDungeons = 2,
  CaveLiquid = 3,
  Complete = 4
};

struct WorldGenerationPrefetchWsVivoStep {
  Vec2U sector{};
  WorldGenerationStreamSectorKind kind = WorldGenerationStreamSectorKind::NewTerrain;
};

struct WorldGenerationPrefetchWsVivoRequest {
  String scratchPath;
  List<WorldGenerationPrefetchWsVivoStep> steps;
  double generateTimeLimitSeconds = 2.0;
  bool wipeAfter = true;
  WorldGenerationPrefetchWsSectorLevel targetLevel = WorldGenerationPrefetchWsSectorLevel::BaseTiles;
  // Test-only Miss gate (never on in production probe defaults).
  bool forceDenseUint32Miss = false;
};

class WorldGenerationPrefetchWsVivoHarnessTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
  // A2 S2 same-pass tokens (H1 LOCKED) — probe/adapter path; Complete-only unchanged.
  static constexpr char const* MissComplete = "HARNESS_MISS_COMPLETE";
  static constexpr char const* MissEntities = "HARNESS_MISS_ENTITIES";
  static constexpr char const* MissSplitPass = "HARNESS_MISS_SPLIT_PASS";
  static constexpr char const* MissFacadeFraud = "HARNESS_MISS_FACADE_FRAUD";
  static constexpr char const* EntitiesSkip = "ENTITIES_SKIP";
};

struct WorldGenerationPrefetchWsVivoResult {
  bool opened = false;
  bool closed = false;
  bool wiped = false;
  bool drained = false;
  uint64_t queuedPrefetch = 0;
  uint64_t queuedActivation = 0;
  uint64_t basetilesReached = 0;
  uint64_t completeReached = 0;
  uint64_t skippedSaved = 0;
  uint64_t skippedHotComplete = 0;
  uint64_t refusedQueue = 0;
  uint64_t seedableExpected = 0;
  uint64_t entitiesSeen = 0; // ProgressiveFacade / FakeHost: always 0 (documented)
  bool denseUint32 = false;
  bool wipedMid = false; // A2 S2: mid-pass wipe between Complete and entities
  bool samePass = false; // complete≥1 ∧ entities>0 ∧ !wipedMid (Live path)
  WorldGenerationPrefetchWsSectorLevel targetLevel = WorldGenerationPrefetchWsSectorLevel::BaseTiles;
  WorldGenerationPrefetchWsVivoSurface surface = WorldGenerationPrefetchWsVivoSurface::FakeHost;
  char const* harnessToken = WorldGenerationPrefetchWsVivoHarnessTokens::Miss;

  bool planInstallMatchesSeedable() const {
    return opened && drained && seedableExpected > 0 && basetilesReached == seedableExpected
        && refusedQueue == 0;
  }

  // Complete-only ACEITA (H0-GQ / --target-complete): entities MUST stay 0.
  bool completeMatchesSeedable() const {
    return opened && drained && seedableExpected > 0 && completeReached == seedableExpected
        && refusedQueue == 0 && entitiesSeen == 0 && !denseUint32;
  }

  // A2 S2 same-pass predicate (does NOT reuse completeMatchesSeedable).
  bool samePassOk() const {
    return completeReached >= 1 && entitiesSeen > 0 && samePass && !wipedMid && !denseUint32
        && surface == WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage;
  }

  bool harnessOk() const {
    return harnessToken
        && std::strcmp(harnessToken, WorldGenerationPrefetchWsVivoHarnessTokens::Ok) == 0;
  }
};

// Evaluate A2 S2 token from Prefetch Complete + GqEntities adapter result.
// FakeHost → ENTITIES_SKIP. Facade entities without Live adapter → FACADE_FRAUD.
// Never emits Ok for FakeHost or ProgressiveFacade-only entities.
inline char const* worldGenerationPrefetchSamePassToken(uint64_t completeReached,
    uint64_t entitiesSeen, bool wipedMid, bool splitPass, bool facadeOnlyEntities,
    WorldGenerationPrefetchWsVivoSurface surface, bool denseUint32) {
  if (denseUint32)
    return WorldGenerationPrefetchWsVivoHarnessTokens::Miss;
  if (surface == WorldGenerationPrefetchWsVivoSurface::FakeHost)
    return WorldGenerationPrefetchWsVivoHarnessTokens::EntitiesSkip;
  if (facadeOnlyEntities && entitiesSeen > 0)
    return WorldGenerationPrefetchWsVivoHarnessTokens::MissFacadeFraud;
  if (wipedMid || splitPass)
    return WorldGenerationPrefetchWsVivoHarnessTokens::MissSplitPass;
  if (completeReached == 0)
    return WorldGenerationPrefetchWsVivoHarnessTokens::MissComplete;
  if (entitiesSeen == 0)
    return WorldGenerationPrefetchWsVivoHarnessTokens::MissEntities;
  return WorldGenerationPrefetchWsVivoHarnessTokens::Ok;
}

// OT-173: after Adopt pad generateRegion, 0 entities ⇒ adapter must seed
// (placeDungeon / ItemDrop) — ProgressiveFacade Complete is a generate no-op.
inline bool worldGenerationPrefetchAdoptNeedsEntitySeed(uint64_t entityCountAfterGenerate) {
  return entityCountAfterGenerate == 0;
}

class WorldGenerationPrefetchWsVivoFlags {
public:
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
};

class WorldGenerationPrefetchWsVivoHost {
public:
  virtual ~WorldGenerationPrefetchWsVivoHost() = default;
  virtual WorldGenerationPrefetchWsVivoSurface surface() const = 0;
  virtual bool openScratch(String const& path) = 0;
  virtual bool queuePrefetch(Vec2U sector) = 0;
  // H0-GQ-COMPLETE: admission onto generation queue (activation path → Complete).
  virtual bool queueActivation(Vec2U sector) = 0;
  virtual bool drainGenerateQueue(double timeLimitSeconds) = 0;
  virtual Maybe<WorldGenerationPrefetchWsSectorLevel> generationLevel(Vec2U sector) const = 0;
  virtual uint64_t entityCount() const { return 0; }
  virtual bool closeScratch() = 0;
  virtual bool wipeScratch() = 0;
  virtual bool scratchOpen() const = 0;
  virtual String scratchPath() const = 0;
};

class WorldGenerationPrefetchWsVivoFakeHost : public WorldGenerationPrefetchWsVivoHost {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;

  WorldGenerationPrefetchWsVivoSurface surface() const override {
    return WorldGenerationPrefetchWsVivoSurface::FakeHost;
  }

  bool openScratch(String const& path) override {
    if (path.empty())
      return false;
    reset();
    m_path = path;
    m_open = true;
    return true;
  }

  bool queuePrefetch(Vec2U sector) override {
    if (!m_open)
      return false;
    auto it = m_levels.find(sector);
    if (it != m_levels.end() && it->second >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
      return false;
    m_prefetch.insert(sector);
    return true;
  }

  bool queueActivation(Vec2U sector) override {
    if (!m_open)
      return false;
    auto it = m_levels.find(sector);
    if (it != m_levels.end() && it->second >= WorldGenerationPrefetchWsSectorLevel::Complete)
      return false;
    m_prefetch.erase(sector);
    m_activation.insert(sector);
    return true;
  }

  bool drainGenerateQueue(double) override {
    if (!m_open)
      return false;
    for (auto const& sector : m_prefetch)
      m_levels[sector] = WorldGenerationPrefetchWsSectorLevel::BaseTiles;
    m_prefetch.clear();
    for (auto const& sector : m_activation)
      m_levels[sector] = WorldGenerationPrefetchWsSectorLevel::Complete;
    m_activation.clear();
    return true;
  }

  Maybe<WorldGenerationPrefetchWsSectorLevel> generationLevel(Vec2U sector) const override {
    if (!m_open)
      return {};
    auto it = m_levels.find(sector);
    if (it == m_levels.end())
      return WorldGenerationPrefetchWsSectorLevel::None;
    return it->second;
  }

  uint64_t entityCount() const override { return 0; }

  bool closeScratch() override {
    if (!m_open)
      return false;
    m_open = false;
    return true;
  }

  bool wipeScratch() override {
    closeScratch();
    reset();
    m_path = "";
    return true;
  }

  bool scratchOpen() const override { return m_open; }
  String scratchPath() const override { return m_path; }

  void seedBaseTiles(Vec2U sector) {
    m_levels[sector] = WorldGenerationPrefetchWsSectorLevel::BaseTiles;
  }

  // MD-01 vivo tip: explicit MicroDungeons visit (do not skip to Complete).
  void seedMicroDungeons(Vec2U sector) {
    m_levels[sector] = WorldGenerationPrefetchWsSectorLevel::MicroDungeons;
  }

  void seedComplete(Vec2U sector) {
    m_levels[sector] = WorldGenerationPrefetchWsSectorLevel::Complete;
  }

private:
  struct Vec2ULess {
    bool operator()(Vec2U const& a, Vec2U const& b) const {
      return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]);
    }
  };

  void reset() {
    m_levels.clear();
    m_prefetch.clear();
    m_activation.clear();
  }

  String m_path;
  bool m_open = false;
  std::map<Vec2U, WorldGenerationPrefetchWsSectorLevel, Vec2ULess> m_levels;
  std::set<Vec2U, Vec2ULess> m_prefetch;
  std::set<Vec2U, Vec2ULess> m_activation;
};

class WorldGenerationPrefetchWsVivoDriver {
public:
  static List<WorldGenerationPrefetchWsVivoStep> stepsFromPrefetchPlan(
      WorldGenerationPrefetchPlan const& plan) {
    List<WorldGenerationPrefetchWsVivoStep> steps;
    for (auto const& sector : plan.sectors)
      steps.append({sector, WorldGenerationStreamSectorKind::NewTerrain});
    return steps;
  }

  static List<WorldGenerationPrefetchWsVivoStep> stepsFromScenario(
      WorldGenerationStreamingScenario const& scenario) {
    List<WorldGenerationPrefetchWsVivoStep> steps;
    for (auto const& step : worldGenerationStreamingScenarioPrefetchSteps(scenario))
      steps.append({step.sector, step.kind});
    return steps;
  }

  static WorldGenerationPrefetchWsVivoResult run(WorldGenerationPrefetchWsVivoHost& host,
      WorldGenerationPrefetchWsVivoRequest const& request) {
    return runToLevel(host, request, request.targetLevel);
  }

  static WorldGenerationPrefetchWsVivoResult runToLevel(WorldGenerationPrefetchWsVivoHost& host,
      WorldGenerationPrefetchWsVivoRequest const& request,
      WorldGenerationPrefetchWsSectorLevel targetLevel) {
    WorldGenerationPrefetchWsVivoResult result;
    result.surface = host.surface();
    result.targetLevel = targetLevel;
    result.denseUint32 = WorldGenerationPrefetchWsVivoFlags::DenseUint32;
    result.harnessToken = WorldGenerationPrefetchWsVivoHarnessTokens::Miss;
    result.entitiesSeen = 0;

    if (request.forceDenseUint32Miss || WorldGenerationPrefetchWsVivoFlags::DenseUint32) {
      result.denseUint32 = true;
      return result;
    }

    if (!host.openScratch(request.scratchPath))
      return result;
    result.opened = true;

    bool wantComplete = targetLevel >= WorldGenerationPrefetchWsSectorLevel::Complete;

    for (auto const& step : request.steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion) {
        ++result.skippedSaved;
        continue;
      }
      if (step.kind == WorldGenerationStreamSectorKind::HotRevisit) {
        auto level = host.generationLevel(step.sector);
        if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles) {
          ++result.skippedHotComplete;
          continue;
        }
        // Complete path: Hot is not seedable; skip until BaseTiles/Complete exist.
        if (wantComplete) {
          ++result.skippedHotComplete;
          continue;
        }
      }
      if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
          || step.kind == WorldGenerationStreamSectorKind::StartupWarmup)
        ++result.seedableExpected;
      else if (step.kind != WorldGenerationStreamSectorKind::HotRevisit)
        continue;

      if (wantComplete) {
        if (!host.queueActivation(step.sector)) {
          ++result.refusedQueue;
          continue;
        }
        ++result.queuedActivation;
      } else {
        if (!host.queuePrefetch(step.sector)) {
          ++result.refusedQueue;
          continue;
        }
        ++result.queuedPrefetch;
      }
    }

    result.drained = host.drainGenerateQueue(request.generateTimeLimitSeconds);
    result.entitiesSeen = host.entityCount();

    for (auto const& step : request.steps) {
      if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
          && step.kind != WorldGenerationStreamSectorKind::StartupWarmup)
        continue;
      auto level = host.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++result.basetilesReached;
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::Complete)
        ++result.completeReached;
    }

    result.closed = host.closeScratch();
    if (request.wipeAfter)
      result.wiped = host.wipeScratch();

    if (wantComplete) {
      if (result.completeMatchesSeedable() && !WorldGenerationPrefetchWsVivoFlags::RequiresGui
          && !WorldGenerationPrefetchWsVivoFlags::OpensPrograms
          && !WorldGenerationPrefetchWsVivoFlags::TouchesStorageInstalaveis)
        result.harnessToken = WorldGenerationPrefetchWsVivoHarnessTokens::Ok;
    } else if (result.planInstallMatchesSeedable() && !result.denseUint32) {
      result.harnessToken = WorldGenerationPrefetchWsVivoHarnessTokens::Ok;
    }
    return result;
  }
};

}
