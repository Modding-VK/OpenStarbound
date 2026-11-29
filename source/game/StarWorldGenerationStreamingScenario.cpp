#include "StarWorldGenerationStreamingScenario.hpp"

#include <algorithm>
#include <chrono>

namespace Star {

namespace {
WorldGenerationStreamingWaypoint const* findWaypoint(
    WorldGenerationStreamingScenario const& scenario, unsigned sectorKey) {
  for (auto const& waypoint : scenario.route) {
    if (waypoint.sectorKey == sectorKey)
      return &waypoint;
  }
  return nullptr;
}

uint64_t mix(uint64_t hash, uint64_t value) {
  hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
  return hash;
}

void tally(WorldGenerationStreamingTranscript& transcript, WorldGenerationStreamingSectorOrigin origin) {
  switch (origin) {
    case WorldGenerationStreamingSectorOrigin::StartupWarmup:
      ++transcript.startupWarmups;
      break;
    case WorldGenerationStreamingSectorOrigin::NewTerrain:
      ++transcript.newTerrain;
      break;
    case WorldGenerationStreamingSectorOrigin::SavedCompletion:
      ++transcript.savedCompletions;
      break;
    case WorldGenerationStreamingSectorOrigin::HotRevisit:
      ++transcript.hotRevisits;
      break;
  }
}
}

bool WorldGenerationStreamingScenario::valid() const {
  if (route.empty())
    return false;
  for (size_t i = 0; i < route.size(); ++i) {
    auto const& waypoint = route[i];
    if (waypoint.initialLevel > 4)
      return false;
    if (i > 0 && waypoint.arriveTickMs < route[i - 1].arriveTickMs)
      return false;
  }
  return true;
}

uint64_t worldGenerationStreamingScenarioFingerprint(WorldGenerationStreamingScenario const& scenario) {
  uint64_t hash = mix(0, WorldGenerationStreamingScenario::ModelVersion);
  hash = mix(hash, scenario.seed);
  hash = mix(hash, scenario.configFingerprint);
  hash = mix(hash, scenario.modsFingerprint);
  hash = mix(hash, scenario.saveFingerprint);
  hash = mix(hash, scenario.route.size());
  for (auto const& waypoint : scenario.route) {
    hash = mix(hash, waypoint.sectorKey);
    hash = mix(hash, waypoint.arriveTickMs);
    hash = mix(hash, waypoint.initialLevel);
    hash = mix(hash, waypoint.presentInSave ? 1u : 0u);
  }
  return hash;
}

char const* worldGenerationStreamingSectorOriginName(WorldGenerationStreamingSectorOrigin origin) {
  switch (origin) {
    case WorldGenerationStreamingSectorOrigin::StartupWarmup:
      return "StartupWarmup";
    case WorldGenerationStreamingSectorOrigin::NewTerrain:
      return "NewTerrain";
    case WorldGenerationStreamingSectorOrigin::SavedCompletion:
      return "SavedCompletion";
    case WorldGenerationStreamingSectorOrigin::HotRevisit:
      return "HotRevisit";
  }
  return "Unknown";
}

WorldGenerationStreamingSectorOrigin worldGenerationStreamingClassify(
    WorldGenerationStreamingScenario const& scenario, unsigned sectorKey, bool previouslyCompletedInRun) {
  if (previouslyCompletedInRun)
    return WorldGenerationStreamingSectorOrigin::HotRevisit;
  if (auto waypoint = findWaypoint(scenario, sectorKey)) {
    if (waypoint->presentInSave)
      return WorldGenerationStreamingSectorOrigin::SavedCompletion;
    if (waypoint->initialLevel > 0)
      return WorldGenerationStreamingSectorOrigin::StartupWarmup;
  }
  return WorldGenerationStreamingSectorOrigin::NewTerrain;
}

WorldGenerationStreamingTranscript worldGenerationStreamingPlanTranscript(
    WorldGenerationStreamingScenario const& scenario) {
  WorldGenerationStreamingTranscript transcript;
  transcript.scenarioFingerprint = worldGenerationStreamingScenarioFingerprint(scenario);
  if (!scenario.valid())
    return transcript;

  std::vector<unsigned> completed;
  completed.reserve(scenario.route.size());
  for (auto const& waypoint : scenario.route) {
    bool previous = std::find(completed.begin(), completed.end(), waypoint.sectorKey) != completed.end();
    auto origin = worldGenerationStreamingClassify(scenario, waypoint.sectorKey, previous);
    transcript.events.push_back({waypoint.sectorKey, waypoint.arriveTickMs, origin});
    tally(transcript, origin);
    if (!previous)
      completed.push_back(waypoint.sectorKey);
  }
  return transcript;
}

bool worldGenerationStreamingTranscriptsEqual(
    WorldGenerationStreamingTranscript const& a, WorldGenerationStreamingTranscript const& b) {
  if (a.scenarioFingerprint != b.scenarioFingerprint || a.events.size() != b.events.size()
      || a.newTerrain != b.newTerrain || a.savedCompletions != b.savedCompletions
      || a.hotRevisits != b.hotRevisits || a.startupWarmups != b.startupWarmups)
    return false;
  for (size_t i = 0; i < a.events.size(); ++i) {
    if (a.events[i].sectorKey != b.events[i].sectorKey || a.events[i].tickMs != b.events[i].tickMs
        || a.events[i].origin != b.events[i].origin)
      return false;
  }
  return true;
}

WorldGenerationStreamingTranscript worldGenerationStreamingObserveTranscript(
    WorldGenerationStreamingScenario const& scenario,
    std::vector<WorldGenerationStreamingEvent> const& observedCompletions) {
  WorldGenerationStreamingTranscript transcript;
  transcript.scenarioFingerprint = worldGenerationStreamingScenarioFingerprint(scenario);
  if (!scenario.valid())
    return transcript;

  std::vector<unsigned> completed;
  completed.reserve(observedCompletions.size());
  uint64_t lastTick = 0;
  bool haveTick = false;
  for (auto const& event : observedCompletions) {
    if (haveTick && event.tickMs < lastTick)
      return {}; // Non-monotonic observations invalidate the transcript.
    haveTick = true;
    lastTick = event.tickMs;
    bool previous = std::find(completed.begin(), completed.end(), event.sectorKey) != completed.end();
    auto origin = worldGenerationStreamingClassify(scenario, event.sectorKey, previous);
    transcript.events.push_back({event.sectorKey, event.tickMs, origin});
    tally(transcript, origin);
    if (!previous)
      completed.push_back(event.sectorKey);
  }
  return transcript;
}

std::vector<WorldGenerationStreamingPassWindow> worldGenerationStreamingPassWindows(
    WorldGenerationStreamingScenario const& scenario, uint64_t budgetMilliseconds) {
  std::vector<WorldGenerationStreamingPassWindow> windows;
  if (!scenario.valid() || budgetMilliseconds == 0)
    return windows;

  // Assign each arrival to pass floor(tick / budget). Empty passes omitted.
  for (size_t i = 0; i < scenario.route.size(); ++i) {
    auto const& waypoint = scenario.route[i];
    unsigned passIndex = static_cast<unsigned>(waypoint.arriveTickMs / budgetMilliseconds);
    uint64_t start = uint64_t(passIndex) * budgetMilliseconds;
    if (windows.empty() || windows.back().passIndex != passIndex) {
      WorldGenerationStreamingPassWindow window;
      window.passIndex = passIndex;
      window.windowStartMs = start;
      window.windowBudgetMs = budgetMilliseconds;
      windows.push_back(std::move(window));
    }
    windows.back().arrivingWaypointIndexes.push_back(i);
  }
  return windows;
}

WorldGenerationRouteShadowPlan worldGenerationRouteShadowPlan(
    WorldGenerationStreamingScenario const& scenario, size_t maxConcurrentShadows) {
  WorldGenerationRouteShadowPlan plan;
  plan.scenarioFingerprint = worldGenerationStreamingScenarioFingerprint(scenario);
  plan.maxConcurrentShadows = maxConcurrentShadows;
  if (!scenario.valid() || maxConcurrentShadows == 0)
    return plan;

  std::vector<unsigned> active;
  std::vector<unsigned> completed;
  active.reserve(scenario.route.size());
  completed.reserve(scenario.route.size());

  for (auto const& waypoint : scenario.route) {
    WorldGenerationRouteShadowAdmission admission;
    admission.sectorKey = waypoint.sectorKey;
    bool previous = std::find(completed.begin(), completed.end(), waypoint.sectorKey) != completed.end();
    auto origin = worldGenerationStreamingClassify(scenario, waypoint.sectorKey, previous);

    if (origin == WorldGenerationStreamingSectorOrigin::HotRevisit) {
      admission.reusedHot = std::find(active.begin(), active.end(), waypoint.sectorKey) != active.end();
      if (admission.reusedHot)
        ++plan.reusedHotCount;
      else {
        admission.refused = true;
        ++plan.refusedCount;
      }
    } else if (origin == WorldGenerationStreamingSectorOrigin::SavedCompletion) {
      admission.admitted = false;
    } else {
      if (active.size() >= maxConcurrentShadows)
        active.erase(active.begin());
      if (active.size() < maxConcurrentShadows) {
        active.push_back(waypoint.sectorKey);
        admission.admitted = true;
        ++plan.admittedCount;
      } else {
        admission.refused = true;
        ++plan.refusedCount;
      }
    }

    plan.admissions.push_back(admission);
    if (!previous)
      completed.push_back(waypoint.sectorKey);
  }
  return plan;
}

bool worldGenerationRouteShadowPlansEqual(
    WorldGenerationRouteShadowPlan const& a, WorldGenerationRouteShadowPlan const& b) {
  if (a.scenarioFingerprint != b.scenarioFingerprint || a.maxConcurrentShadows != b.maxConcurrentShadows
      || a.admittedCount != b.admittedCount || a.reusedHotCount != b.reusedHotCount
      || a.refusedCount != b.refusedCount || a.admissions.size() != b.admissions.size())
    return false;
  for (size_t i = 0; i < a.admissions.size(); ++i) {
    if (a.admissions[i].sectorKey != b.admissions[i].sectorKey
        || a.admissions[i].admitted != b.admissions[i].admitted
        || a.admissions[i].reusedHot != b.admissions[i].reusedHot
        || a.admissions[i].refused != b.admissions[i].refused)
      return false;
  }
  return true;
}

WorldGenerationStreamingABSide worldGenerationStreamingABSide(
    WorldGenerationStreamingScenario const& scenario, size_t maxConcurrentShadows) {
  WorldGenerationStreamingABSide side;
  side.scenarioFingerprint = worldGenerationStreamingScenarioFingerprint(scenario);
  side.transcript = worldGenerationStreamingPlanTranscript(scenario);
  side.shadowPlan = worldGenerationRouteShadowPlan(scenario, maxConcurrentShadows);
  return side;
}

WorldGenerationStreamingABComparison compareWorldGenerationStreamingAB(
    WorldGenerationStreamingABSide const& a, WorldGenerationStreamingABSide const& b) {
  WorldGenerationStreamingABComparison result;
  result.valid = true;
  auto check = [&](WorldGenerationStreamingABField field, bool same) {
    if (!same)
      result.differentFields |= static_cast<uint32_t>(field);
  };
  check(WorldGenerationStreamingABField::ScenarioFingerprint,
      a.scenarioFingerprint == b.scenarioFingerprint);
  check(WorldGenerationStreamingABField::Transcript,
      worldGenerationStreamingTranscriptsEqual(a.transcript, b.transcript));
  check(WorldGenerationStreamingABField::MaxConcurrentShadows,
      a.shadowPlan.maxConcurrentShadows == b.shadowPlan.maxConcurrentShadows);

  size_t const shared = std::min(a.shadowPlan.admissions.size(), b.shadowPlan.admissions.size());
  for (size_t i = 0; i != shared; ++i) {
    ++result.comparedAdmissions;
    auto const& left = a.shadowPlan.admissions[i];
    auto const& right = b.shadowPlan.admissions[i];
    if (left.sectorKey != right.sectorKey || left.admitted != right.admitted
        || left.reusedHot != right.reusedHot || left.refused != right.refused) {
      ++result.differentAdmissions;
      if (!result.hasFirstAdmissionDifference) {
        result.hasFirstAdmissionDifference = true;
        result.firstAdmissionDifference = i;
      }
    }
  }
  if (a.shadowPlan.admissions.size() != b.shadowPlan.admissions.size()
      || a.shadowPlan.admittedCount != b.shadowPlan.admittedCount
      || a.shadowPlan.reusedHotCount != b.shadowPlan.reusedHotCount
      || a.shadowPlan.refusedCount != b.shadowPlan.refusedCount
      || a.shadowPlan.scenarioFingerprint != b.shadowPlan.scenarioFingerprint
      || result.differentAdmissions != 0) {
    result.differentFields |= static_cast<uint32_t>(WorldGenerationStreamingABField::ShadowPlan);
    if (a.shadowPlan.admissions.size() != b.shadowPlan.admissions.size()
        && !result.hasFirstAdmissionDifference) {
      result.hasFirstAdmissionDifference = true;
      result.firstAdmissionDifference = shared;
    }
  }

  if (a.includePlanetOverlay || b.includePlanetOverlay) {
    check(WorldGenerationStreamingABField::PlanetOverlay,
        a.includePlanetOverlay == b.includePlanetOverlay
            && a.planetOverlayFingerprint == b.planetOverlayFingerprint);
  }
  return result;
}

WorldGenerationStreamingWallClockSample worldGenerationStreamingWallClockSample(
    WorldGenerationStreamingScenario const& scenario, uint64_t budgetMilliseconds,
    size_t maxConcurrentShadows, WorldGenerationMemoryLedger* shadowLedger,
    WorldGenerationStreamingLiveSectorWork liveWork) {
  WorldGenerationStreamingWallClockSample sample;
  if (!scenario.valid() || budgetMilliseconds == 0 || !shadowLedger || maxConcurrentShadows == 0
      || !liveWork)
    return sample;

  sample.scenarioFingerprint = worldGenerationStreamingScenarioFingerprint(scenario);
  WorldGenerationRouteShadowLedger shadows(*shadowLedger);
  auto const windows = worldGenerationStreamingPassWindows(scenario, budgetMilliseconds);
  std::vector<unsigned> completedOnce;

  auto const started = std::chrono::steady_clock::now();
  for (auto const& window : windows) {
    for (size_t index : window.arrivingWaypointIndexes) {
      auto const& waypoint = scenario.route[index];
      bool const alreadyDone =
          std::find(completedOnce.begin(), completedOnce.end(), waypoint.sectorKey)
          != completedOnce.end();
      auto const origin = alreadyDone
          ? WorldGenerationStreamingSectorOrigin::HotRevisit
          : worldGenerationStreamingClassify(scenario, waypoint.sectorKey, false);
      auto const admission =
          shadows.applyOrigin(waypoint.sectorKey, origin, maxConcurrentShadows);
      ++sample.sectorsCompleted;
      if (admission.admitted
          && (origin == WorldGenerationStreamingSectorOrigin::NewTerrain
              || origin == WorldGenerationStreamingSectorOrigin::StartupWarmup)) {
        if (!liveWork(waypoint.sectorKey, origin))
          return WorldGenerationStreamingWallClockSample{};
        ++sample.liveSectorsGenerated;
      }
      if (!alreadyDone)
        completedOnce.push_back(waypoint.sectorKey);
    }
  }
  auto const ended = std::chrono::steady_clock::now();
  sample.elapsedNanoseconds = static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(ended - started).count());
  sample.usedLiveGeneration = sample.liveSectorsGenerated > 0;
  sample.valid = sample.usedLiveGeneration && sample.elapsedNanoseconds > 0;
  return sample;
}

WorldGenerationStreamingWallClockAB compareWorldGenerationStreamingWallClockAB(
    WorldGenerationStreamingWallClockSample const& a,
    WorldGenerationStreamingWallClockSample const& b) {
  WorldGenerationStreamingWallClockAB result;
  result.a = a;
  result.b = b;
  return result;
}

WorldGenerationBaseTilesIdentity worldGenerationStreamingNoAssetsBaseTilesIdentity(
    unsigned sectorKey, uint64_t templateRevision, Vec2U worldSize) {
  WorldGenerationBaseTilesIdentity identity;
  Vec2U sector{sectorKey, 0};
  identity.task.worldEpoch = 1;
  identity.task.sequence = sectorKey + 1;
  identity.task.sector = sector;
  identity.task.region = {sector[0] / WorldRegionPartition::SectorsPerRegion,
      sector[1] / WorldRegionPartition::SectorsPerRegion};
  identity.task.stage = WorldGenerationTaskStage::BaseTiles;
  identity.tileRevision = 1;
  identity.templateRevision = templateRevision;
  identity.worldSize = worldSize;
  uint64_t const x = uint64_t(sector[0]) * WorldSectorSize;
  uint64_t const y = uint64_t(sector[1]) * WorldSectorSize;
  identity.tileRegion = RectI(int(x), int(y),
      int(std::min<uint64_t>(x + WorldSectorSize, worldSize[0])),
      int(std::min<uint64_t>(y + WorldSectorSize, worldSize[1])));
  return identity;
}

uint64_t worldGenerationStreamingNoAssetsBaseTilesDigest(
    ServerTileSectorArray::Array const& tiles, unsigned sectorKey, uint64_t seed) {
  uint64_t hash = mix(0, WorldGenerationStreamingNoAssetsBaseTilesRecord::ModelVersion);
  hash = mix(hash, seed);
  hash = mix(hash, sectorKey);
  for (unsigned y = 0; y < WorldSectorSize; ++y) {
    for (unsigned x = 0; x < WorldSectorSize; ++x) {
      auto const& tile = tiles(x, y);
      hash = mix(hash, static_cast<uint64_t>(tile.foreground));
      hash = mix(hash, static_cast<uint64_t>(tile.background));
      hash = mix(hash, static_cast<uint64_t>(x) | (static_cast<uint64_t>(y) << 32));
    }
  }
  return hash == 0 ? 1u : hash;
}

bool WorldGenerationStreamingNoAssetsBaseTilesAdapter::produce(
    unsigned sectorKey, WorldGenerationStreamingSectorOrigin origin) {
  if (!m_ledger)
    return false;
  ++m_liveCalls;
  ++m_callsByOrigin[static_cast<unsigned>(origin)];

  auto identity = worldGenerationStreamingNoAssetsBaseTilesIdentity(sectorKey, m_templateRevision);
  if (!identity.valid())
    return false;
  auto shadow = WorldGenerationSectorShadow::tryAdmit(*m_ledger, identity);
  if (!shadow)
    return false;

  for (unsigned y = 0; y < WorldSectorSize; ++y) {
    for (unsigned x = 0; x < WorldSectorSize; ++x) {
      auto& tile = shadow->tiles()(x, y);
      uint64_t pattern = m_seed ^ (uint64_t(sectorKey) * 0x9e3779b97f4a7c15ULL) ^ (uint64_t(x) << 8) ^ y;
      tile.foreground = MaterialId(1 + static_cast<MaterialId>(pattern % 200));
      tile.background = MaterialId(1 + static_cast<MaterialId>((pattern >> 8) % 200));
    }
  }

  WorldGenerationStreamingNoAssetsBaseTilesRecord record;
  record.sectorKey = sectorKey;
  record.origin = origin;
  record.digest = worldGenerationStreamingNoAssetsBaseTilesDigest(shadow->tiles(), sectorKey, m_seed);
  if (record.digest == 0)
    return false;

  m_digestsFingerprint = mix(m_digestsFingerprint == 0
          ? mix(0, WorldGenerationStreamingNoAssetsBaseTilesRecord::ModelVersion)
          : m_digestsFingerprint,
      record.sectorKey);
  m_digestsFingerprint = mix(m_digestsFingerprint, static_cast<uint64_t>(record.origin));
  m_digestsFingerprint = mix(m_digestsFingerprint, record.digest);
  m_records.push_back(record);

  // Private shadow discarded at end of produce — never published.
  shadow->discard();
  return true;
}

List<WorldGenerationStreamPrefetchStep> worldGenerationStreamingScenarioPrefetchSteps(
    WorldGenerationStreamingScenario const& scenario) {
  List<WorldGenerationStreamPrefetchStep> steps;
  if (!scenario.valid())
    return steps;
  std::vector<unsigned> completedOnce;
  completedOnce.reserve(scenario.route.size());
  for (auto const& waypoint : scenario.route) {
    bool const alreadyDone =
        std::find(completedOnce.begin(), completedOnce.end(), waypoint.sectorKey) != completedOnce.end();
    auto const origin = alreadyDone
        ? WorldGenerationStreamingSectorOrigin::HotRevisit
        : worldGenerationStreamingClassify(scenario, waypoint.sectorKey, false);
    steps.append({worldGenerationStreamingSectorKeyVec(waypoint.sectorKey),
        worldGenerationStreamingOriginToStreamKind(origin)});
    if (!alreadyDone)
      completedOnce.push_back(waypoint.sectorKey);
  }
  return steps;
}

WorldGenerationPrefetchPlan worldGenerationStreamingScenarioNewTerrainPrefetchPlan(
    WorldGenerationStreamingScenario const& scenario, size_t maxConcurrentShadows,
    size_t speculativeBudgetBytes, size_t estimatedBytesPerSector) {
  WorldGenerationPrefetchPlan plan;
  plan.speculativeBudgetBytes = speculativeBudgetBytes;
  plan.estimatedBytesPerSector = estimatedBytesPerSector ? estimatedBytesPerSector : 1;
  if (!scenario.valid() || maxConcurrentShadows == 0 || speculativeBudgetBytes == 0)
    return plan;

  auto const shadowPlan = worldGenerationRouteShadowPlan(scenario, maxConcurrentShadows);
  size_t const maxSectors = speculativeBudgetBytes / plan.estimatedBytesPerSector;
  for (auto const& admission : shadowPlan.admissions) {
    if (!admission.admitted)
      continue;
    if (plan.sectors.size() >= maxSectors)
      break;
    plan.sectors.append(worldGenerationStreamingSectorKeyVec(admission.sectorKey));
  }
  return plan;
}

WorldGenerationStreamingScenarioPrefetchBridge worldGenerationStreamingApplyScenarioPrefetchBridge(
    WorldGenerationStreamingScenario const& scenario, WorldGenerationProductRevisionCache& cache,
    ByteArray const& seedPayload, size_t maxConcurrentShadows, uint64_t templateRevision,
    uint64_t tileRevision, uint64_t worldId, uint64_t assetGeneration) {
  WorldGenerationStreamingScenarioPrefetchBridge bridge;
  if (!scenario.valid() || maxConcurrentShadows == 0 || seedPayload.empty())
    return bridge;

  bridge.steps = worldGenerationStreamingScenarioPrefetchSteps(scenario);
  for (auto const& step : bridge.steps) {
    if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
        || step.kind == WorldGenerationStreamSectorKind::StartupWarmup)
      ++bridge.seedableStepCount;
  }

  auto const shadowPlan = worldGenerationRouteShadowPlan(scenario, maxConcurrentShadows);
  bridge.routeShadowNewTerrainAdmissions = shadowPlan.admittedCount;
  size_t const budget = std::max<size_t>(1, bridge.routeShadowNewTerrainAdmissions)
      * std::max<size_t>(1, seedPayload.size());
  bridge.newTerrainPlan = worldGenerationStreamingScenarioNewTerrainPrefetchPlan(
      scenario, maxConcurrentShadows, budget, seedPayload.size());

  // Apply only admitted NewTerrain/StartupWarmup steps (+ Saved/Hot from full route
  // for skip/consume), truncating seedable steps to route-shadow admissions order.
  List<WorldGenerationStreamPrefetchStep> applySteps;
  unsigned seedableKept = 0;
  for (auto const& step : bridge.steps) {
    if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
        || step.kind == WorldGenerationStreamSectorKind::StartupWarmup) {
      if (seedableKept >= bridge.routeShadowNewTerrainAdmissions)
        continue;
      ++seedableKept;
    }
    applySteps.append(step);
  }
  bridge.seedableStepCount = seedableKept;
  bridge.metrics = applyStreamPrefetchRoute(
      cache, applySteps, seedPayload, templateRevision, tileRevision, worldId, assetGeneration);
  bridge.valid = bridge.planSizeMatchesNewTerrainAdmissions();
  return bridge;
}

WorldGenerationRouteShadowIdentity worldGenerationStreamingSectorIdentity(
    unsigned sectorKey, uint64_t templateRevision) {
  WorldGenerationRouteShadowIdentity identity;
  identity.sectorKey = sectorKey;
  identity.templateRevision = templateRevision;
  return identity;
}

bool WorldGenerationRouteShadowLedger::admitSector(
    unsigned sectorKey, uint64_t templateRevision, size_t maxConcurrentShadows) {
  if (!m_ledger || maxConcurrentShadows == 0)
    return false;
  auto identity = worldGenerationStreamingSectorIdentity(sectorKey, templateRevision);
  if (!identity.valid())
    return false;
  while (m_active.size() >= maxConcurrentShadows && !m_order.empty()) {
    unsigned oldest = m_order.front();
    m_order.erase(m_order.begin());
    m_active.erase(oldest);
  }
  auto reservation = makeWorldGenerationTrackedResource<uint8_t>(
      *m_ledger, WorldGenerationMemoryClass::BaseTilesArray, WorldGenerationRouteShadowIdentity::RetainedBytes);
  if (!reservation)
    return false;
  Slot slot;
  slot.identity = identity;
  slot.reservation = std::move(reservation);
  m_active.emplace(sectorKey, std::move(slot));
  m_order.push_back(sectorKey);
  return true;
}

WorldGenerationRouteShadowAdmission WorldGenerationRouteShadowLedger::applyOrigin(unsigned sectorKey,
    WorldGenerationStreamingSectorOrigin origin, size_t maxConcurrentShadows, uint64_t templateRevision) {
  WorldGenerationRouteShadowAdmission admission;
  admission.sectorKey = sectorKey;
  if (origin == WorldGenerationStreamingSectorOrigin::HotRevisit) {
    admission.reusedHot = matches(sectorKey, worldGenerationStreamingSectorIdentity(sectorKey, templateRevision));
    admission.refused = !admission.reusedHot;
    return admission;
  }
  if (origin == WorldGenerationStreamingSectorOrigin::SavedCompletion)
    return admission;
  if (admitSector(sectorKey, templateRevision, maxConcurrentShadows))
    admission.admitted = true;
  else
    admission.refused = true;
  return admission;
}

WorldGenerationRouteShadowPlan WorldGenerationRouteShadowLedger::execute(
    WorldGenerationRouteShadowPlan const& plan, uint64_t templateRevision) {
  WorldGenerationRouteShadowPlan observed;
  observed.scenarioFingerprint = plan.scenarioFingerprint;
  observed.maxConcurrentShadows = plan.maxConcurrentShadows;
  if (!m_ledger || plan.maxConcurrentShadows == 0)
    return observed;

  for (auto const& expected : plan.admissions) {
    WorldGenerationRouteShadowAdmission admission;
    admission.sectorKey = expected.sectorKey;

    if (expected.reusedHot) {
      admission = applyOrigin(expected.sectorKey, WorldGenerationStreamingSectorOrigin::HotRevisit,
          plan.maxConcurrentShadows, templateRevision);
    } else if (expected.admitted) {
      if (admitSector(expected.sectorKey, templateRevision, plan.maxConcurrentShadows))
        admission.admitted = true;
      else {
        admission.refused = true;
      }
    } else if (expected.refused) {
      admission.refused = true;
    }

    if (admission.admitted)
      ++observed.admittedCount;
    if (admission.reusedHot)
      ++observed.reusedHotCount;
    if (admission.refused)
      ++observed.refusedCount;
    observed.admissions.push_back(admission);
  }
  return observed;
}

bool WorldGenerationRouteShadowLedger::matches(
    unsigned sectorKey, WorldGenerationRouteShadowIdentity const& expectation) const {
  auto it = m_active.find(sectorKey);
  return it != m_active.end() && it->second.identity.matches(expectation);
}

void WorldGenerationRouteShadowLedger::discard(unsigned sectorKey) {
  m_active.erase(sectorKey);
  m_order.erase(std::remove(m_order.begin(), m_order.end(), sectorKey), m_order.end());
}

void WorldGenerationRouteShadowLedger::discardAll() {
  m_active.clear();
  m_order.clear();
}

}
