#pragma once

#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationSectorShadow.hpp"
#include "StarWorldGenerationStreamingPrefetch.hpp"
#include "StarWorldRegionPartition.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace Star {

// VAL-01 fixed route/save/config inputs for a reproducible streaming scenario.
// Cloud-safe: no Steam assets, live WorldStorage, wall-clock throughput, or
// publication. Does not claim a real A/B streaming benchmark by itself.
enum class WorldGenerationStreamingSectorOrigin : uint8_t {
  StartupWarmup = 0,
  NewTerrain = 1,
  SavedCompletion = 2,
  HotRevisit = 3
};

struct WorldGenerationStreamingWaypoint {
  static constexpr unsigned ModelVersion = 1;
  unsigned sectorKey = 0;
  uint64_t arriveTickMs = 0;
  // 0 = unknown terrain; 1..4 = already partially complete at enqueue.
  unsigned initialLevel = 0;
  // Sector bytes already present in the fixed save fingerprint set.
  bool presentInSave = false;
};

struct WorldGenerationStreamingScenario {
  static constexpr unsigned ModelVersion = 1;
  uint64_t seed = 0;
  uint64_t configFingerprint = 0;
  uint64_t modsFingerprint = 0;
  uint64_t saveFingerprint = 0;
  char const* label = nullptr;
  std::vector<WorldGenerationStreamingWaypoint> route;

  bool valid() const;
};

// Stable mix of fixed route/save/config inputs. Not a wall-clock measurement.
uint64_t worldGenerationStreamingScenarioFingerprint(WorldGenerationStreamingScenario const& scenario);

char const* worldGenerationStreamingSectorOriginName(WorldGenerationStreamingSectorOrigin origin);

// Classify one completion against the fixed scenario + in-run history.
WorldGenerationStreamingSectorOrigin worldGenerationStreamingClassify(
    WorldGenerationStreamingScenario const& scenario, unsigned sectorKey, bool previouslyCompletedInRun);

struct WorldGenerationStreamingEvent {
  static constexpr unsigned ModelVersion = 1;
  unsigned sectorKey = 0;
  uint64_t tickMs = 0;
  WorldGenerationStreamingSectorOrigin origin = WorldGenerationStreamingSectorOrigin::NewTerrain;
};

struct WorldGenerationStreamingTranscript {
  static constexpr unsigned ModelVersion = 1;
  uint64_t scenarioFingerprint = 0;
  std::vector<WorldGenerationStreamingEvent> events;
  unsigned newTerrain = 0;
  unsigned savedCompletions = 0;
  unsigned hotRevisits = 0;
  unsigned startupWarmups = 0;
};

// Deterministic expected transcript from the fixed route alone (no worldgen).
WorldGenerationStreamingTranscript worldGenerationStreamingPlanTranscript(
    WorldGenerationStreamingScenario const& scenario);

bool worldGenerationStreamingTranscriptsEqual(
    WorldGenerationStreamingTranscript const& a, WorldGenerationStreamingTranscript const& b);

// Build a transcript from ordered observed completions (virtual ticks), using
// the fixed scenario for origin classification. Does not run worldgen.
WorldGenerationStreamingTranscript worldGenerationStreamingObserveTranscript(
    WorldGenerationStreamingScenario const& scenario,
    std::vector<WorldGenerationStreamingEvent> const& observedCompletions);

struct WorldGenerationStreamingPassWindow {
  static constexpr unsigned ModelVersion = 1;
  unsigned passIndex = 0;
  uint64_t windowStartMs = 0;
  uint64_t windowBudgetMs = 0;
  // Indexes into scenario.route that arrive during this window (inclusive start,
  // exclusive end of the next window). Empty windows are omitted.
  std::vector<size_t> arrivingWaypointIndexes;
};

// Split a fixed route into multi-pass interest windows of budgetMilliseconds.
// Pure planning: not a wall-clock schedule and not WorldStorage streaming.
std::vector<WorldGenerationStreamingPassWindow> worldGenerationStreamingPassWindows(
    WorldGenerationStreamingScenario const& scenario, uint64_t budgetMilliseconds);

struct WorldGenerationRouteShadowAdmission {
  static constexpr unsigned ModelVersion = 1;
  unsigned sectorKey = 0;
  bool admitted = false;
  bool reusedHot = false;
  bool refused = false;
};

struct WorldGenerationRouteShadowPlan {
  static constexpr unsigned ModelVersion = 1;
  uint64_t scenarioFingerprint = 0;
  size_t maxConcurrentShadows = 0;
  std::vector<WorldGenerationRouteShadowAdmission> admissions;
  unsigned admittedCount = 0;
  unsigned reusedHotCount = 0;
  unsigned refusedCount = 0;
};

// Foundations beyond the first four-sector shadow matrix: plan private shadow
// admissions along a VAL-01 route. NewTerrain/StartupWarmup admit until
// maxConcurrentShadows; SavedCompletion skips allocate; HotRevisit reuses.
WorldGenerationRouteShadowPlan worldGenerationRouteShadowPlan(
    WorldGenerationStreamingScenario const& scenario, size_t maxConcurrentShadows);

bool worldGenerationRouteShadowPlansEqual(
    WorldGenerationRouteShadowPlan const& a, WorldGenerationRouteShadowPlan const& b);

// VAL-02 cloud-safe streaming A/B: compare fixed scenario/transcript/shadow
// (and optional planet-overlay fingerprint) without Root, Steam assets,
// terrestrial builder, live WorldStorage, or wall-clock setores/s.
enum class WorldGenerationStreamingABField : uint32_t {
  ScenarioFingerprint = 1u << 0,
  Transcript = 1u << 1,
  ShadowPlan = 1u << 2,
  PlanetOverlay = 1u << 3,
  MaxConcurrentShadows = 1u << 4
};

struct WorldGenerationStreamingABSide {
  static constexpr unsigned ModelVersion = 1;
  uint64_t scenarioFingerprint = 0;
  WorldGenerationStreamingTranscript transcript{};
  WorldGenerationRouteShadowPlan shadowPlan{};
  // Optional planet-overlay digest from VAL-02 NoAssets matrix; ignored when false.
  bool includePlanetOverlay = false;
  uint64_t planetOverlayFingerprint = 0;
};

struct WorldGenerationStreamingABComparison {
  static constexpr unsigned ModelVersion = 1;
  bool valid = false;
  uint32_t differentFields = 0;
  size_t comparedAdmissions = 0;
  size_t differentAdmissions = 0;
  bool hasFirstAdmissionDifference = false;
  size_t firstAdmissionDifference = 0;
  bool equal() const {
    return valid && differentFields == 0 && differentAdmissions == 0;
  }
};

// Plan transcript + route-shadow plan for one fixed scenario. Planet overlay
// left unset; callers may attach a NoAssets planet fingerprint separately.
WorldGenerationStreamingABSide worldGenerationStreamingABSide(
    WorldGenerationStreamingScenario const& scenario, size_t maxConcurrentShadows);

WorldGenerationStreamingABComparison compareWorldGenerationStreamingAB(
    WorldGenerationStreamingABSide const& a, WorldGenerationStreamingABSide const& b);

// VAL-01 m75 wall-clock A/B sample along a fixed scenario route.
// Live generation requires a non-empty liveWork callback (Desktop/Root/assets).
// Empty liveWork → valid=false (fingerprints alone never claim setores/s).
// Not WorldStorage publish, mouse, or DenseUint32.
struct WorldGenerationStreamingWallClockSample {
  static constexpr unsigned ModelVersion = 1;
  bool valid = false;
  bool usedLiveGeneration = false;
  uint64_t scenarioFingerprint = 0;
  uint64_t elapsedNanoseconds = 0;
  unsigned sectorsCompleted = 0;
  unsigned liveSectorsGenerated = 0;

  double sectorsPerSecond() const {
    if (!usedLiveGeneration || elapsedNanoseconds == 0 || liveSectorsGenerated == 0)
      return 0.0;
    return static_cast<double>(liveSectorsGenerated) * 1e9
        / static_cast<double>(elapsedNanoseconds);
  }
};

using WorldGenerationStreamingLiveSectorWork =
    std::function<bool(unsigned sectorKey, WorldGenerationStreamingSectorOrigin origin)>;

// Times multipass route admissions; invokes liveWork for NewTerrain/StartupWarmup
// admissions that succeed. HotRevisit/SavedCompletion do not call liveWork.
WorldGenerationStreamingWallClockSample worldGenerationStreamingWallClockSample(
    WorldGenerationStreamingScenario const& scenario, uint64_t budgetMilliseconds,
    size_t maxConcurrentShadows, WorldGenerationMemoryLedger* shadowLedger,
    WorldGenerationStreamingLiveSectorWork liveWork);

struct WorldGenerationStreamingWallClockAB {
  static constexpr unsigned ModelVersion = 1;
  WorldGenerationStreamingWallClockSample a{};
  WorldGenerationStreamingWallClockSample b{};
  bool bothLive() const {
    return a.valid && b.valid && a.usedLiveGeneration && b.usedLiveGeneration;
  }
  double sectorsPerSecondRatio() const {
    if (!bothLive() || b.sectorsPerSecond() <= 0.0)
      return 0.0;
    return a.sectorsPerSecond() / b.sectorsPerSecond();
  }
};

WorldGenerationStreamingWallClockAB compareWorldGenerationStreamingWallClockAB(
    WorldGenerationStreamingWallClockSample const& a,
    WorldGenerationStreamingWallClockSample const& b);

// Streaming-real m25 STR-A: liveWork → private BaseTiles SectorShadow NoAssets
// (32×32 digest). Not Root/Steam, not WorldStorage publish. STR-D prefetch is H2.
struct WorldGenerationStreamingNoAssetsBaseTilesRecord {
  static constexpr unsigned ModelVersion = 1;
  unsigned sectorKey = 0;
  WorldGenerationStreamingSectorOrigin origin = WorldGenerationStreamingSectorOrigin::NewTerrain;
  uint64_t digest = 0;
};

// Canonical BaseTiles identity for a route sectorKey on a NoAssets world strip.
// Default world fits sector keys 0..7 on row y=0 (256×32 tiles).
WorldGenerationBaseTilesIdentity worldGenerationStreamingNoAssetsBaseTilesIdentity(
    unsigned sectorKey, uint64_t templateRevision = 1, Vec2U worldSize = Vec2U{256, 32});

// Deterministic 32×32 content digest of an admitted private shadow array.
uint64_t worldGenerationStreamingNoAssetsBaseTilesDigest(
    ServerTileSectorArray::Array const& tiles, unsigned sectorKey, uint64_t seed);

// Adapter bound as wall-clock liveWork: admit SectorShadow, fill NoAssets
// pattern, record digest≠0. HotRevisit/SavedCompletion are never invoked by
// worldGenerationStreamingWallClockSample (STR-C).
class WorldGenerationStreamingNoAssetsBaseTilesAdapter {
public:
  static constexpr unsigned ModelVersion = 1;

  explicit WorldGenerationStreamingNoAssetsBaseTilesAdapter(WorldGenerationMemoryLedger& ledger,
      uint64_t seed = 0, uint64_t templateRevision = 1)
    : m_ledger(&ledger), m_seed(seed), m_templateRevision(templateRevision) {
    m_callsByOrigin.fill(0);
  }

  WorldGenerationStreamingLiveSectorWork bind() {
    return [this](unsigned sectorKey, WorldGenerationStreamingSectorOrigin origin) {
      return produce(sectorKey, origin);
    };
  }

  std::vector<WorldGenerationStreamingNoAssetsBaseTilesRecord> const& records() const { return m_records; }
  unsigned liveCalls() const { return m_liveCalls; }
  unsigned callsFor(WorldGenerationStreamingSectorOrigin origin) const {
    return m_callsByOrigin[static_cast<unsigned>(origin)];
  }
  uint64_t digestsFingerprint() const { return m_digestsFingerprint; }

private:
  bool produce(unsigned sectorKey, WorldGenerationStreamingSectorOrigin origin);

  WorldGenerationMemoryLedger* m_ledger = nullptr;
  uint64_t m_seed = 0;
  uint64_t m_templateRevision = 1;
  unsigned m_liveCalls = 0;
  std::array<unsigned, 4> m_callsByOrigin{};
  std::vector<WorldGenerationStreamingNoAssetsBaseTilesRecord> m_records;
  uint64_t m_digestsFingerprint = 0;
};

// STR-D2: StreamingScenario / RouteShadow → H2 StreamingPrefetch bridge (NoAssets).
// plan-only; zero WorldStorage install. Origins map 1:1 to StreamSectorKind.
inline WorldGenerationStreamSectorKind worldGenerationStreamingOriginToStreamKind(
    WorldGenerationStreamingSectorOrigin origin) {
  return static_cast<WorldGenerationStreamSectorKind>(static_cast<uint8_t>(origin));
}

inline Vec2U worldGenerationStreamingSectorKeyVec(unsigned sectorKey) {
  return Vec2U{sectorKey, 0u};
}

// Full route as H2 steps (Saved/Hot preserved for skip/consume semantics).
List<WorldGenerationStreamPrefetchStep> worldGenerationStreamingScenarioPrefetchSteps(
    WorldGenerationStreamingScenario const& scenario);

// PrefetchPlan sectors = RouteShadow NewTerrain/StartupWarmup admissions only.
WorldGenerationPrefetchPlan worldGenerationStreamingScenarioNewTerrainPrefetchPlan(
    WorldGenerationStreamingScenario const& scenario, size_t maxConcurrentShadows,
    size_t speculativeBudgetBytes, size_t estimatedBytesPerSector = 1);

struct WorldGenerationStreamingScenarioPrefetchBridge {
  static constexpr unsigned ModelVersion = 1;
  bool valid = false;
  List<WorldGenerationStreamPrefetchStep> steps;
  WorldGenerationPrefetchPlan newTerrainPlan{};
  WorldGenerationStreamPrefetchMetrics metrics{};
  unsigned seedableStepCount = 0;
  unsigned routeShadowNewTerrainAdmissions = 0;

  // STR-D acceptance: plan size == NewTerrain(+StartupWarmup) route-shadow admissions
  // and every seedable step seeded (no soft-pressure refusal).
  bool planSizeMatchesNewTerrainAdmissions() const {
    return newTerrainPlan.sectors.size() == routeShadowNewTerrainAdmissions
        && seedableStepCount == routeShadowNewTerrainAdmissions
        && metrics.seeded == seedableStepCount && metrics.refusedSeeds == 0;
  }
};

WorldGenerationStreamingScenarioPrefetchBridge worldGenerationStreamingApplyScenarioPrefetchBridge(
    WorldGenerationStreamingScenario const& scenario, WorldGenerationProductRevisionCache& cache,
    ByteArray const& seedPayload, size_t maxConcurrentShadows = 4, uint64_t templateRevision = 1,
    uint64_t tileRevision = 1, uint64_t worldId = 0, uint64_t assetGeneration = 1);

// Diagnostic identity token for a route sector key. Not a live BaseTiles
// product ticket — only enough to charge a private shadow reservation and
// match hot revisits. Keys outside 0..63 are invalid.
struct WorldGenerationRouteShadowIdentity {
  static constexpr unsigned ModelVersion = 1;
  // Diagnostic reservation only — not sizeof(ServerTileSectorArray::Array).
  // Full BaseTiles array admission stays in SectorShadow tests.
  static constexpr size_t RetainedBytes = 4096;
  unsigned sectorKey = 0;
  uint64_t templateRevision = 1;
  bool valid() const { return sectorKey < 64u && templateRevision != 0; }
  bool matches(WorldGenerationRouteShadowIdentity const& other) const {
    return valid() && other.valid() && sectorKey == other.sectorKey && templateRevision == other.templateRevision;
  }
};

WorldGenerationRouteShadowIdentity worldGenerationStreamingSectorIdentity(
    unsigned sectorKey, uint64_t templateRevision = 1);

// Owner-thread ledger that reserves private shadow bytes along a route plan.
// Never publishes into the live world; does not allocate ServerTile arrays.
class WorldGenerationRouteShadowLedger {
public:
  WorldGenerationRouteShadowLedger(WorldGenerationRouteShadowLedger const&) = delete;
  WorldGenerationRouteShadowLedger& operator=(WorldGenerationRouteShadowLedger const&) = delete;
  WorldGenerationRouteShadowLedger(WorldGenerationRouteShadowLedger&&) = default;
  WorldGenerationRouteShadowLedger& operator=(WorldGenerationRouteShadowLedger&&) = default;

  explicit WorldGenerationRouteShadowLedger(WorldGenerationMemoryLedger& ledger) : m_ledger(&ledger) {}

  WorldGenerationRouteShadowPlan execute(WorldGenerationRouteShadowPlan const& plan, uint64_t templateRevision = 1);

  // Single-step admission for multipass drivers: apply one classified origin
  // against the live FIFO set. Same rules as worldGenerationRouteShadowPlan.
  WorldGenerationRouteShadowAdmission applyOrigin(unsigned sectorKey,
      WorldGenerationStreamingSectorOrigin origin, size_t maxConcurrentShadows,
      uint64_t templateRevision = 1);

  size_t activeCount() const { return m_active.size(); }
  bool has(unsigned sectorKey) const { return m_active.count(sectorKey) != 0; }
  bool matches(unsigned sectorKey, WorldGenerationRouteShadowIdentity const& expectation) const;

  void discard(unsigned sectorKey);
  void discardAll();

private:
  struct Slot {
    WorldGenerationRouteShadowIdentity identity;
    std::shared_ptr<WorldGenerationTrackedResource<uint8_t>> reservation;
  };

  bool admitSector(unsigned sectorKey, uint64_t templateRevision, size_t maxConcurrentShadows);

  WorldGenerationMemoryLedger* m_ledger = nullptr;
  std::map<unsigned, Slot> m_active;
  std::vector<unsigned> m_order;
};

}
