#include "StarWorldGenerationStreamingScenario.hpp"
#include "StarWorldGenerationPassHarness.hpp"
#include "StarWorldGenerationStreamingPassDriver.hpp"
#include "StarWorldGenerationPlanetSnapshot.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {
WorldGenerationStreamingScenario makeFixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b01ULL;
  scenario.configFingerprint = 0xc0ffee01ULL;
  scenario.modsFingerprint = 0x6d0d00ULL;
  scenario.saveFingerprint = 0x5a5e01ULL;
  scenario.label = "val01-route-save-cloud";
  // Beyond first 2×2 / four-sector shadow: eight unique sectors + one revisit.
  scenario.route = {
      {0, 0, 0, false},
      {1, 10, 0, false},
      {2, 20, 0, true}, // saved
      {3, 30, 2, false}, // startup warmup
      {4, 40, 0, false},
      {5, 50, 0, false},
      {6, 60, 0, false},
      {7, 70, 0, false},
      {1, 80, 0, false}, // hot revisit of sector 1
  };
  return scenario;
}
}

TEST(WorldGenerationStreamingScenarioTest, FixedRouteSaveConfigFingerprintIsStable) {
  auto scenario = makeFixedScenario();
  ASSERT_TRUE(scenario.valid());
  auto first = worldGenerationStreamingScenarioFingerprint(scenario);
  auto second = worldGenerationStreamingScenarioFingerprint(scenario);
  EXPECT_EQ(first, second);
  scenario.seed ^= 1;
  EXPECT_NE(first, worldGenerationStreamingScenarioFingerprint(scenario));
}

TEST(WorldGenerationStreamingScenarioTest, PlanTranscriptClassifiesOrigins) {
  auto scenario = makeFixedScenario();
  auto transcript = worldGenerationStreamingPlanTranscript(scenario);
  EXPECT_EQ(transcript.scenarioFingerprint, worldGenerationStreamingScenarioFingerprint(scenario));
  ASSERT_EQ(transcript.events.size(), 9u);
  EXPECT_EQ(transcript.events[0].origin, WorldGenerationStreamingSectorOrigin::NewTerrain);
  EXPECT_EQ(transcript.events[2].origin, WorldGenerationStreamingSectorOrigin::SavedCompletion);
  EXPECT_EQ(transcript.events[3].origin, WorldGenerationStreamingSectorOrigin::StartupWarmup);
  EXPECT_EQ(transcript.events[8].origin, WorldGenerationStreamingSectorOrigin::HotRevisit);
  EXPECT_EQ(transcript.events[8].sectorKey, 1u);
  EXPECT_EQ(transcript.newTerrain, 6u);
  EXPECT_EQ(transcript.savedCompletions, 1u);
  EXPECT_EQ(transcript.startupWarmups, 1u);
  EXPECT_EQ(transcript.hotRevisits, 1u);
  EXPECT_STREQ("HotRevisit", worldGenerationStreamingSectorOriginName(transcript.events[8].origin));
}

TEST(WorldGenerationStreamingScenarioTest, TranscriptsMatchAcrossRepeatedPlans) {
  auto scenario = makeFixedScenario();
  auto a = worldGenerationStreamingPlanTranscript(scenario);
  auto b = worldGenerationStreamingPlanTranscript(scenario);
  EXPECT_TRUE(worldGenerationStreamingTranscriptsEqual(a, b));
}

TEST(WorldGenerationStreamingScenarioTest, PassHarnessFollowsFixedInterestOrder) {
  auto scenario = makeFixedScenario();
  WorldGenerationPassHarness harness;
  for (auto const& waypoint : scenario.route) {
    if (waypoint.sectorKey == 1 && waypoint.arriveTickMs == 80)
      continue; // revisit is a second pulse; first enqueue already covers key 1
    harness.add(waypoint.sectorKey, {}, waypoint.initialLevel);
  }
  WorldGenerationPassHarness::Options options;
  options.budgetMilliseconds = 512;
  options.candidateLimit = 16;
  auto result = harness.run(options);
  ASSERT_FALSE(result.completed.empty());
  EXPECT_EQ(result.completed.front(), scenario.route.front().sectorKey);
  EXPECT_GE(result.newSectorsCompleted, 1u);
}

TEST(WorldGenerationStreamingScenarioTest, SectorIdentityValidForRouteKeys) {
  for (unsigned key = 0; key < 8; ++key) {
    auto identity = worldGenerationStreamingSectorIdentity(key);
    EXPECT_TRUE(identity.valid()) << key;
    EXPECT_EQ(identity.sectorKey, key);
  }
  EXPECT_FALSE(worldGenerationStreamingSectorIdentity(64).valid());
}

TEST(WorldGenerationStreamingScenarioTest, RouteShadowPlanBeyondFourSectorMatrix) {
  auto scenario = makeFixedScenario();
  auto plan = worldGenerationRouteShadowPlan(scenario, /*maxConcurrentShadows=*/4);
  EXPECT_EQ(plan.maxConcurrentShadows, 4u);
  EXPECT_GE(plan.admittedCount, 4u);
  EXPECT_EQ(plan.admissions.size(), 9u);
  EXPECT_FALSE(plan.admissions[2].admitted); // saved
  EXPECT_TRUE(plan.admissions[0].admitted);
  // With max=4 across many NewTerrain admits, sector 1 is typically evicted
  // before the final revisit — either reuse or refuse is a valid beyond-matrix outcome.
  EXPECT_TRUE(plan.admissions[8].refused || plan.admissions[8].reusedHot);
}

TEST(WorldGenerationStreamingScenarioTest, RouteShadowLedgerExecutesPlanWithoutPublish) {
  auto scenario = makeFixedScenario();
  auto plan = worldGenerationRouteShadowPlan(scenario, 4);
  WorldGenerationMemoryLedger ledger;
  WorldGenerationRouteShadowLedger shadows(ledger);
  auto observed = shadows.execute(plan);
  EXPECT_EQ(observed.scenarioFingerprint, plan.scenarioFingerprint);
  EXPECT_EQ(observed.admittedCount, plan.admittedCount);
  EXPECT_EQ(observed.admissions.size(), plan.admissions.size());
  for (size_t i = 0; i < plan.admissions.size(); ++i) {
    EXPECT_EQ(observed.admissions[i].admitted, plan.admissions[i].admitted) << i;
    EXPECT_EQ(observed.admissions[i].reusedHot, plan.admissions[i].reusedHot) << i;
    EXPECT_EQ(observed.admissions[i].refused, plan.admissions[i].refused) << i;
  }
  EXPECT_LE(shadows.activeCount(), 4u);
  shadows.discardAll();
  EXPECT_EQ(0u, shadows.activeCount());
  EXPECT_EQ(0u, ledger.snapshot().resources);
}

TEST(WorldGenerationStreamingScenarioTest, InvalidScenarioRejectsEmptyAndBackwardsTicks) {
  WorldGenerationStreamingScenario empty;
  EXPECT_FALSE(empty.valid());
  auto scenario = makeFixedScenario();
  scenario.route[3].arriveTickMs = 5;
  EXPECT_FALSE(scenario.valid());
  scenario = makeFixedScenario();
  scenario.route[0].initialLevel = 5;
  EXPECT_FALSE(scenario.valid());
}

TEST(WorldGenerationStreamingScenarioTest, PassWindowsSplitRouteByBudget) {
  auto scenario = makeFixedScenario();
  auto windows = worldGenerationStreamingPassWindows(scenario, 25);
  ASSERT_GE(windows.size(), 2u);
  EXPECT_EQ(windows.front().passIndex, 0u);
  EXPECT_EQ(windows.front().windowBudgetMs, 25u);
  size_t covered = 0;
  for (auto const& window : windows)
    covered += window.arrivingWaypointIndexes.size();
  EXPECT_EQ(covered, scenario.route.size());
  EXPECT_TRUE(worldGenerationStreamingPassWindows(scenario, 0).empty());
}

TEST(WorldGenerationStreamingScenarioTest, ObserveTranscriptClassifiesHarnessOrder) {
  auto scenario = makeFixedScenario();
  std::vector<WorldGenerationStreamingEvent> observed{
      {0, 4, WorldGenerationStreamingSectorOrigin::NewTerrain},
      {1, 8, WorldGenerationStreamingSectorOrigin::NewTerrain},
      {1, 80, WorldGenerationStreamingSectorOrigin::HotRevisit},
  };
  auto transcript = worldGenerationStreamingObserveTranscript(scenario, observed);
  ASSERT_EQ(transcript.events.size(), 3u);
  EXPECT_EQ(transcript.events[0].origin, WorldGenerationStreamingSectorOrigin::NewTerrain);
  EXPECT_EQ(transcript.events[1].origin, WorldGenerationStreamingSectorOrigin::NewTerrain);
  EXPECT_EQ(transcript.events[2].origin, WorldGenerationStreamingSectorOrigin::HotRevisit);
  EXPECT_EQ(transcript.hotRevisits, 1u);
  EXPECT_EQ(transcript.newTerrain, 2u);

  observed[2].tickMs = 1; // non-monotonic
  EXPECT_TRUE(worldGenerationStreamingObserveTranscript(scenario, observed).events.empty());
}

TEST(WorldGenerationStreamingScenarioTest, MultiPassDriverMatchesOriginTallies) {
  auto scenario = makeFixedScenario();
  auto planned = worldGenerationStreamingPlanTranscript(scenario);
  auto driven = worldGenerationStreamingRunMultiPass(scenario, /*budgetMilliseconds=*/12);
  EXPECT_GE(driven.passesRun, 2u);
  EXPECT_EQ(driven.hotRevisitsRecorded, planned.hotRevisits);
  EXPECT_EQ(driven.transcript.hotRevisits, planned.hotRevisits);
  EXPECT_EQ(driven.transcript.newTerrain, planned.newTerrain);
  EXPECT_EQ(driven.transcript.savedCompletions, planned.savedCompletions);
  EXPECT_EQ(driven.transcript.startupWarmups, planned.startupWarmups);
  EXPECT_EQ(driven.harnessCompletions,
      planned.newTerrain + planned.savedCompletions + planned.startupWarmups);
  EXPECT_EQ(driven.transcript.scenarioFingerprint, planned.scenarioFingerprint);
}

TEST(WorldGenerationStreamingScenarioTest, MultiPassDriverAdvancesRouteShadows) {
  auto scenario = makeFixedScenario();
  WorldGenerationMemoryLedger ledger;
  auto driven = worldGenerationStreamingRunMultiPass(scenario, 12, {}, 4, &ledger);
  EXPECT_GE(driven.passesRun, 2u);
  EXPECT_EQ(driven.shadowObserved.maxConcurrentShadows, 4u);
  EXPECT_EQ(driven.shadowObserved.admissions.size(),
      driven.harnessCompletions + driven.hotRevisitsRecorded);
  // Beyond first four-sector matrix: at least four private admissions along the route.
  EXPECT_GE(driven.shadowObserved.admittedCount, 4u);
  EXPECT_LE(ledger.snapshot().resources, 4u);
  bool sawHot = false;
  for (auto const& admission : driven.shadowObserved.admissions) {
    if (admission.reusedHot || (admission.refused && admission.sectorKey == 1u))
      sawHot = true;
  }
  EXPECT_TRUE(sawHot);
  EXPECT_EQ(driven.hotRevisitsRecorded, 1u);
}

TEST(WorldGenerationStreamingScenarioTest, RouteShadowPlanOverlaysPlanetNoAssetsMatrix) {
  auto scenario = makeFixedScenario();
  auto plan = worldGenerationRouteShadowPlan(scenario, /*maxConcurrentShadows=*/4);

  WorldGenerationPlanetSnapshot planet;
  planet.seed = scenario.seed;
  planet.worldSize = {128, 128};
  planet.templateRevision = 1;
  planet.configFingerprint = scenario.configFingerprint;
  planet.modsFingerprint = scenario.modsFingerprint;
  planet.label = "val02-route-shadow-planet";
  auto grid = worldGenerationPlanetSectorGrid(planet.worldSize, 4);
  for (size_t i = 0; i < grid.size(); ++i) {
    WorldGenerationPlanetIdentityFields fields;
    fields.worldEpoch = 1;
    fields.sequence = i + 1;
    fields.sector = grid[i];
    fields.region = Vec2U(grid[i][0] / 2, grid[i][1] / 2);
    fields.templateRevision = 1;
    fields.worldSize = planet.worldSize;
    fields.tileMinX = int(grid[i][0] * 32);
    fields.tileMinY = int(grid[i][1] * 32);
    fields.tileMaxX = fields.tileMinX + 32;
    fields.tileMaxY = fields.tileMinY + 32;
    planet.sectors.push_back(worldGenerationPlanetSectorSample(fields));
  }
  ASSERT_TRUE(planet.valid());

  std::vector<WorldGenerationPlanetShadowEvent> events;
  events.reserve(plan.admissions.size());
  for (auto const& admission : plan.admissions)
    events.push_back({admission.sectorKey, admission.admitted, admission.reusedHot, admission.refused});

  auto coverage = worldGenerationPlanetApplyShadowEvents(planet, 4, events);
  EXPECT_EQ(coverage.modsFingerprint, scenario.modsFingerprint);
  EXPECT_EQ(coverage.planetSectors, 16u);
  EXPECT_EQ(coverage.eventsOutsidePlanet, 0u); // route keys 0..7 fit in 4×4
  EXPECT_GE(coverage.shadowedSectors, 4u);
  EXPECT_FALSE(compareWorldGenerationPlanetSnapshots(planet, planet).differentFields);
  auto bare = planet;
  for (auto& sample : bare.sectors)
    sample.shadowState = WorldGenerationPlanetShadowState::None;
  EXPECT_NE(worldGenerationPlanetSnapshotFingerprint(planet), worldGenerationPlanetSnapshotFingerprint(bare));
}

namespace {
uint64_t planetOverlayFingerprint(WorldGenerationStreamingScenario const& scenario, size_t maxShadows) {
  auto plan = worldGenerationRouteShadowPlan(scenario, maxShadows);
  WorldGenerationPlanetSnapshot planet;
  planet.seed = scenario.seed;
  planet.worldSize = {128, 128};
  planet.templateRevision = 1;
  planet.configFingerprint = scenario.configFingerprint;
  planet.modsFingerprint = scenario.modsFingerprint;
  planet.label = "val02-streaming-ab-planet";
  for (auto const& sector : worldGenerationPlanetSectorGrid(planet.worldSize, 4)) {
    WorldGenerationPlanetIdentityFields fields;
    fields.worldEpoch = 1;
    fields.sequence = 1;
    fields.sector = sector;
    fields.region = Vec2U(sector[0] / 2, sector[1] / 2);
    fields.templateRevision = 1;
    fields.worldSize = planet.worldSize;
    fields.tileMinX = int(sector[0] * 32);
    fields.tileMinY = int(sector[1] * 32);
    fields.tileMaxX = fields.tileMinX + 32;
    fields.tileMaxY = fields.tileMinY + 32;
    planet.sectors.push_back(worldGenerationPlanetSectorSample(fields));
  }
  std::vector<WorldGenerationPlanetShadowEvent> events;
  for (auto const& admission : plan.admissions)
    events.push_back({admission.sectorKey, admission.admitted, admission.reusedHot, admission.refused});
  worldGenerationPlanetApplyShadowEvents(planet, 4, events);
  return worldGenerationPlanetSnapshotFingerprint(planet);
}
}

TEST(WorldGenerationStreamingScenarioTest, StreamingABSidesMatchForIdenticalScenarios) {
  auto scenario = makeFixedScenario();
  auto a = worldGenerationStreamingABSide(scenario, 4);
  auto b = worldGenerationStreamingABSide(scenario, 4);
  a.includePlanetOverlay = true;
  a.planetOverlayFingerprint = planetOverlayFingerprint(scenario, 4);
  b.includePlanetOverlay = true;
  b.planetOverlayFingerprint = a.planetOverlayFingerprint;

  auto result = compareWorldGenerationStreamingAB(a, b);
  EXPECT_TRUE(result.valid);
  EXPECT_TRUE(result.equal());
  EXPECT_EQ(result.differentFields, 0u);
  EXPECT_EQ(result.comparedAdmissions, a.shadowPlan.admissions.size());
  EXPECT_TRUE(worldGenerationRouteShadowPlansEqual(a.shadowPlan, b.shadowPlan));
}

TEST(WorldGenerationStreamingScenarioTest, StreamingABIsolatesModsAndShadowCapacity) {
  using ABField = WorldGenerationStreamingABField;
  auto base = makeFixedScenario();
  auto left = worldGenerationStreamingABSide(base, 4);

  auto modsVariant = base;
  modsVariant.modsFingerprint ^= 0xabcULL;
  auto rightMods = worldGenerationStreamingABSide(modsVariant, 4);
  auto modsDiff = compareWorldGenerationStreamingAB(left, rightMods);
  EXPECT_FALSE(modsDiff.equal());
  EXPECT_TRUE(modsDiff.differentFields & static_cast<uint32_t>(ABField::ScenarioFingerprint));
  EXPECT_TRUE(modsDiff.differentFields & static_cast<uint32_t>(ABField::Transcript));
  EXPECT_TRUE(modsDiff.differentFields & static_cast<uint32_t>(ABField::ShadowPlan));

  auto rightCap = worldGenerationStreamingABSide(base, 2);
  auto capDiff = compareWorldGenerationStreamingAB(left, rightCap);
  EXPECT_FALSE(capDiff.equal());
  // FIFO eviction keeps admission flags identical on this route; capacity is
  // isolated on MaxConcurrentShadows without claiming a ShadowPlan content diff.
  EXPECT_EQ(capDiff.differentFields, static_cast<uint32_t>(ABField::MaxConcurrentShadows));
  EXPECT_FALSE(capDiff.differentFields & static_cast<uint32_t>(ABField::ScenarioFingerprint));
  EXPECT_FALSE(worldGenerationRouteShadowPlansEqual(left.shadowPlan, rightCap.shadowPlan));

  left.includePlanetOverlay = true;
  left.planetOverlayFingerprint = planetOverlayFingerprint(base, 4);
  auto rightPlanet = left;
  rightPlanet.planetOverlayFingerprint ^= 1;
  auto planetDiff = compareWorldGenerationStreamingAB(left, rightPlanet);
  EXPECT_EQ(planetDiff.differentFields, static_cast<uint32_t>(ABField::PlanetOverlay));
}

TEST(WorldGenerationStreamingScenarioTest, StreamingABPlanMatchesObserveWithoutWallClock) {
  auto scenario = makeFixedScenario();
  auto planned = worldGenerationStreamingABSide(scenario, 4);
  std::vector<WorldGenerationStreamingEvent> observed;
  for (auto const& waypoint : scenario.route)
    observed.push_back({waypoint.sectorKey, waypoint.arriveTickMs, WorldGenerationStreamingSectorOrigin::NewTerrain});
  auto observe = worldGenerationStreamingObserveTranscript(scenario, observed);
  EXPECT_TRUE(worldGenerationStreamingTranscriptsEqual(planned.transcript, observe));
  // Not a live A/B throughput claim — fingerprints only.
  EXPECT_EQ(planned.scenarioFingerprint, worldGenerationStreamingScenarioFingerprint(scenario));
}

TEST(WorldGenerationStreamingScenarioTest, WallClockSampleRefusesWithoutLiveWork) {
  auto scenario = makeFixedScenario();
  WorldGenerationMemoryLedger ledger;
  auto sample = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledger, {});
  EXPECT_FALSE(sample.valid);
  EXPECT_FALSE(sample.usedLiveGeneration);
  EXPECT_EQ(sample.sectorsPerSecond(), 0.0);
}

TEST(WorldGenerationStreamingScenarioTest, WallClockSampleTimesMockLiveWork) {
  auto scenario = makeFixedScenario();
  WorldGenerationMemoryLedger ledger;
  unsigned liveCalls = 0;
  auto sample = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledger,
      [&](unsigned, WorldGenerationStreamingSectorOrigin) {
        ++liveCalls;
        return true;
      });
  ASSERT_TRUE(sample.valid);
  EXPECT_TRUE(sample.usedLiveGeneration);
  EXPECT_EQ(sample.liveSectorsGenerated, liveCalls);
  EXPECT_EQ(liveCalls, 7u); // 6 NewTerrain + 1 StartupWarmup; not Saved/HotRevisit
  EXPECT_GT(sample.elapsedNanoseconds, 0u);
  EXPECT_GT(sample.sectorsPerSecond(), 0.0);
  EXPECT_EQ(sample.scenarioFingerprint, worldGenerationStreamingScenarioFingerprint(scenario));
}

TEST(WorldGenerationStreamingScenarioTest, WallClockABComparesTwoLiveSamples) {
  auto scenario = makeFixedScenario();
  WorldGenerationMemoryLedger ledgerA;
  WorldGenerationMemoryLedger ledgerB;
  auto work = [](unsigned, WorldGenerationStreamingSectorOrigin) { return true; };
  auto a = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledgerA, work);
  auto b = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledgerB, work);
  auto ab = compareWorldGenerationStreamingWallClockAB(a, b);
  ASSERT_TRUE(ab.bothLive());
  EXPECT_EQ(ab.a.liveSectorsGenerated, ab.b.liveSectorsGenerated);
  EXPECT_GT(ab.sectorsPerSecondRatio(), 0.0);
}

TEST(WorldGenerationStreamingScenarioTest, StreamingRealStrANoAssetsBaseTilesDigest) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationStreamingNoAssetsBaseTilesAdapter adapter(ledger, 0x5f23a1ULL);
  ASSERT_TRUE(adapter.bind()(0, WorldGenerationStreamingSectorOrigin::NewTerrain));
  ASSERT_EQ(adapter.records().size(), 1u);
  EXPECT_NE(adapter.records().front().digest, 0u);
  EXPECT_EQ(adapter.liveCalls(), 1u);
  auto identity = worldGenerationStreamingNoAssetsBaseTilesIdentity(0);
  EXPECT_TRUE(identity.valid());
}

TEST(WorldGenerationStreamingScenarioTest, StreamingRealStrBWallClockWithNoAssetsAdapter) {
  auto scenario = makeFixedScenario();
  WorldGenerationMemoryLedger ledgerA;
  WorldGenerationMemoryLedger ledgerB;
  WorldGenerationStreamingNoAssetsBaseTilesAdapter adapterA(ledgerA, scenario.seed);
  WorldGenerationStreamingNoAssetsBaseTilesAdapter adapterB(ledgerB, scenario.seed);
  auto sampleA = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledgerA, adapterA.bind());
  auto sampleB = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledgerB, adapterB.bind());
  ASSERT_TRUE(sampleA.valid);
  ASSERT_TRUE(sampleB.valid);
  EXPECT_GT(sampleA.liveSectorsGenerated, 0u);
  EXPECT_EQ(sampleA.liveSectorsGenerated, adapterA.liveCalls());
  EXPECT_EQ(adapterA.records().size(), sampleA.liveSectorsGenerated);
  for (auto const& record : adapterA.records())
    EXPECT_NE(record.digest, 0u);
  auto ab = compareWorldGenerationStreamingWallClockAB(sampleA, sampleB);
  ASSERT_TRUE(ab.bothLive());
  EXPECT_EQ(adapterA.digestsFingerprint(), adapterB.digestsFingerprint());
}

TEST(WorldGenerationStreamingScenarioTest, StreamingRealStrCOriginsSkipLiveWork) {
  auto scenario = makeFixedScenario();
  WorldGenerationMemoryLedger ledger;
  WorldGenerationStreamingNoAssetsBaseTilesAdapter adapter(ledger, scenario.seed);
  auto sample = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledger, adapter.bind());
  ASSERT_TRUE(sample.valid);
  EXPECT_EQ(adapter.liveCalls(), 7u);
  EXPECT_EQ(adapter.callsFor(WorldGenerationStreamingSectorOrigin::NewTerrain), 6u);
  EXPECT_EQ(adapter.callsFor(WorldGenerationStreamingSectorOrigin::StartupWarmup), 1u);
  EXPECT_EQ(adapter.callsFor(WorldGenerationStreamingSectorOrigin::SavedCompletion), 0u);
  EXPECT_EQ(adapter.callsFor(WorldGenerationStreamingSectorOrigin::HotRevisit), 0u);

  auto planned = worldGenerationStreamingPlanTranscript(scenario);
  EXPECT_EQ(planned.savedCompletions, 1u);
  EXPECT_EQ(planned.hotRevisits, 1u);
  EXPECT_EQ(planned.newTerrain, 6u);
  EXPECT_EQ(planned.startupWarmups, 1u);
}

TEST(WorldGenerationStreamingScenarioTest, StreamingRealStrD2ScenarioPrefetchBridge) {
  auto scenario = makeFixedScenario();
  auto steps = worldGenerationStreamingScenarioPrefetchSteps(scenario);
  ASSERT_EQ(steps.size(), scenario.route.size());
  EXPECT_EQ(steps[0].kind, WorldGenerationStreamSectorKind::NewTerrain);
  EXPECT_EQ(steps[2].kind, WorldGenerationStreamSectorKind::SavedCompletion);
  EXPECT_EQ(steps[3].kind, WorldGenerationStreamSectorKind::StartupWarmup);
  EXPECT_EQ(steps[8].kind, WorldGenerationStreamSectorKind::HotRevisit);
  EXPECT_EQ(steps[0].sector, (Vec2U{0, 0}));

  auto shadowPlan = worldGenerationRouteShadowPlan(scenario, 4);
  EXPECT_GT(shadowPlan.admittedCount, 0u);

  WorldGenerationProductRevisionCache cache(64);
  ByteArray payload(16, 'D');
  auto bridge = worldGenerationStreamingApplyScenarioPrefetchBridge(scenario, cache, payload, 4, 1, 1, 7);
  ASSERT_TRUE(bridge.valid);
  EXPECT_TRUE(bridge.planSizeMatchesNewTerrainAdmissions());
  EXPECT_EQ(bridge.newTerrainPlan.sectors.size(), shadowPlan.admittedCount);
  EXPECT_EQ(bridge.metrics.seeded, bridge.routeShadowNewTerrainAdmissions);
  EXPECT_EQ(bridge.metrics.skippedSaved, 1u);
  EXPECT_EQ(0u, bridge.metrics.refusedSeeds);
}
