#pragma once

#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationStreamingPrefetch.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <cstdint>
#include <map>
#include <set>

namespace Star {

// H0 Prefetch → WorldStorage install vivo (PW-B/C). Cloud FakeHost exercises
// PrefetchPlan/Scenario steps → queue → BaseTiles protocol without Root /
// WorldStorage. Desktop Live host (sibling) calls queueSectorPrefetch +
// generateQueue. Zero mouse · DenseUint32 off · no Programs.

enum class WorldGenerationPrefetchWsVivoSurface : uint8_t {
  FakeHost = 0,
  LiveWorldStorage = 1
};

// Mirrors WorldStorage::SectorGenerationLevel::BaseTiles for cloud FakeHost
// without pulling StarWorldStorage.hpp into gtests.
enum class WorldGenerationPrefetchWsSectorLevel : uint8_t {
  None = 0,
  BaseTiles = 1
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
};

struct WorldGenerationPrefetchWsVivoResult {
  bool opened = false;
  bool closed = false;
  bool wiped = false;
  bool drained = false;
  uint64_t queuedPrefetch = 0;
  uint64_t basetilesReached = 0;
  uint64_t skippedSaved = 0;
  uint64_t skippedHotComplete = 0;
  uint64_t refusedQueue = 0;
  uint64_t seedableExpected = 0;
  WorldGenerationPrefetchWsVivoSurface surface = WorldGenerationPrefetchWsVivoSurface::FakeHost;

  bool planInstallMatchesSeedable() const {
    return opened && drained && seedableExpected > 0 && basetilesReached == seedableExpected
        && refusedQueue == 0;
  }
};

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
  virtual bool drainGenerateQueue(double timeLimitSeconds) = 0;
  virtual Maybe<WorldGenerationPrefetchWsSectorLevel> generationLevel(Vec2U sector) const = 0;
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

  bool drainGenerateQueue(double) override {
    if (!m_open)
      return false;
    for (auto const& sector : m_prefetch)
      m_levels[sector] = WorldGenerationPrefetchWsSectorLevel::BaseTiles;
    m_prefetch.clear();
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

private:
  struct Vec2ULess {
    bool operator()(Vec2U const& a, Vec2U const& b) const {
      return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]);
    }
  };

  void reset() {
    m_levels.clear();
    m_prefetch.clear();
  }

  String m_path;
  bool m_open = false;
  std::map<Vec2U, WorldGenerationPrefetchWsSectorLevel, Vec2ULess> m_levels;
  std::set<Vec2U, Vec2ULess> m_prefetch;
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
    WorldGenerationPrefetchWsVivoResult result;
    result.surface = host.surface();
    if (!host.openScratch(request.scratchPath))
      return result;
    result.opened = true;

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
      }
      if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
          || step.kind == WorldGenerationStreamSectorKind::StartupWarmup)
        ++result.seedableExpected;

      if (!host.queuePrefetch(step.sector)) {
        ++result.refusedQueue;
        continue;
      }
      ++result.queuedPrefetch;
    }

    result.drained = host.drainGenerateQueue(request.generateTimeLimitSeconds);
    for (auto const& step : request.steps) {
      if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
          && step.kind != WorldGenerationStreamSectorKind::StartupWarmup)
        continue;
      auto level = host.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++result.basetilesReached;
    }

    result.closed = host.closeScratch();
    if (request.wipeAfter)
      result.wiped = host.wipeScratch();
    return result;
  }
};

}
