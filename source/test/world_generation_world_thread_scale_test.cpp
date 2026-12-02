#include "StarWorldGenerationWorldThreadScale.hpp"
#include "StarWorldGenerationComputeGl.hpp"
#include "StarWorldGenerationAdoptionGates.hpp"
#include "StarWorldGenerationScaleEvidence.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationComputeInputIdentity makeScaleIdentity(uint64_t sequence,
    WorldGenerationComputeKernel kernel) {
  WorldGenerationComputeInputIdentity id;
  id.worldEpoch = 7;
  id.sequence = sequence;
  id.kernelVersion = 1;
  id.kernel = kernel;
  return id;
}

}

TEST(WorldGenerationWorldThreadScaleTest, RehearsalPumpNeverYieldsMeasuredGain) {
  WorldGenerationWorldThreadScaleRecorder recorder;
  WorldGenerationWorldThreadPumpObservation o;
  o.runtimeActive = true;
  o.rehearsal = true;
  o.lastPumpCompletions = 2;
  o.deliveryCostsCalibrated = true;
  o.cpuCost = {10, 0, 0, 0};
  o.gpuCost = {1, 0, 0, 0};
  EXPECT_TRUE(recorder.recordPump(o));
  EXPECT_TRUE(recorder.snapshot().worldThreadSignalsReady);
  EXPECT_EQ(recorder.snapshot().rehearsalTicks, 1u);
  EXPECT_EQ(recorder.snapshot().livePumpTicks, 0u);
  EXPECT_FALSE(recorder.snapshot().measuredGainFromLivePump);
  EXPECT_FALSE(recorder.tryRoutingSample().ready);

  WorldGenerationHardwareSelector selector;
  auto choice = selectFromWorldThreadScale(
      selector, recorder, WorldGenerationPerformanceMode::Dynamic);
  EXPECT_EQ(choice.backend, WorldGenerationHardwareRoutingBackend::Cpu);
  EXPECT_EQ(choice.reason, WorldGenerationHardwareSelectionReason::CpuOnlyCapability);
}

TEST(WorldGenerationWorldThreadScaleTest, LivePumpWithGainSelectsGpu) {
  WorldGenerationWorldThreadScaleRecorder recorder;
  WorldGenerationWorldThreadPumpObservation o;
  o.runtimeActive = true;
  o.rehearsal = false;
  o.lastPumpCompletions = 1;
  o.deliveryCostsCalibrated = true;
  // Desktop-shaped gain_pipeline sample (ratio ~20x, not invented from rehearsal).
  o.cpuCost = {20, 0.5, 0.2, 0.1};
  o.gpuCost = {1, 0.5, 0.2, 0.1};
  EXPECT_TRUE(recorder.recordPump(o));
  EXPECT_EQ(recorder.snapshot().livePumpTicks, 1u);
  EXPECT_TRUE(recorder.snapshot().measuredGainFromLivePump);

  auto sample = recorder.tryRoutingSample();
  ASSERT_TRUE(sample.ready);
  EXPECT_TRUE(sample.measuredDeliveryGain);

  WorldGenerationHardwareSelector selector;
  auto choice = selectFromWorldThreadScale(
      selector, recorder, WorldGenerationPerformanceMode::Dynamic);
  EXPECT_EQ(choice.backend, WorldGenerationHardwareRoutingBackend::Gpu);
  EXPECT_EQ(choice.reason, WorldGenerationHardwareSelectionReason::LowerDeliveryCost);
}

TEST(WorldGenerationWorldThreadScaleTest, InactivePumpDoesNotClaimSignals) {
  WorldGenerationWorldThreadScaleRecorder recorder;
  WorldGenerationWorldThreadPumpObservation o;
  o.runtimeActive = false;
  o.lastPumpCompletions = 0;
  EXPECT_TRUE(recorder.recordPump(o));
  EXPECT_FALSE(recorder.snapshot().worldThreadSignalsReady);
  EXPECT_FALSE(recorder.snapshot().sawActiveRuntime);
}

TEST(WorldGenerationWorldThreadScaleTest, RejectsCalibratedInvalidCosts) {
  WorldGenerationWorldThreadScaleRecorder recorder;
  WorldGenerationWorldThreadPumpObservation o;
  o.runtimeActive = true;
  o.rehearsal = false;
  o.deliveryCostsCalibrated = true;
  o.cpuCost = {-1, 0, 0, 0};
  o.gpuCost = {1, 0, 0, 0};
  EXPECT_FALSE(recorder.recordPump(o));
  EXPECT_EQ(recorder.snapshot().pumpTicks, 0u);
}

TEST(WorldGenerationWorldThreadScaleTest, ObserveRealComputeRuntimeRehearsal) {
  // INT tip 191cb6e4: observe the real WorldGenerationComputeRuntime pump.
  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.gpuFenceRehearsal = true;
  options.deferredCompletion = true;
  runtime.startOnWorldThread(options);
  ASSERT_TRUE(runtime.active());
  ASSERT_TRUE(runtime.rehearsal());
  ASSERT_TRUE(runtime.service());

  auto ticket = runtime.service()->submit(
      makeScaleIdentity(4201, WorldGenerationComputeKernel::TerrainFieldMax2),
      List<uint32_t>{0x00200010u}, 0u, WorldGenerationComputeBackend::GpuOpenGlCompute);
  ASSERT_TRUE(ticket);
  EXPECT_EQ(1u, runtime.pumpUpdate());

  auto observation = observeWorldGenerationComputeRuntime(runtime);
  EXPECT_TRUE(observation.runtimeActive);
  EXPECT_TRUE(observation.rehearsal);
  EXPECT_EQ(observation.lastPumpCompletions, 1u);
  EXPECT_FALSE(observation.deliveryCostsCalibrated);

  WorldGenerationWorldThreadScaleRecorder recorder;
  EXPECT_TRUE(recorder.recordPump(observation));
  EXPECT_TRUE(recorder.snapshot().worldThreadSignalsReady);
  EXPECT_EQ(recorder.snapshot().rehearsalTicks, 1u);
  EXPECT_EQ(recorder.snapshot().livePumpTicks, 0u);
  EXPECT_FALSE(recorder.snapshot().measuredGainFromLivePump);
  EXPECT_FALSE(recorder.tryRoutingSample().ready);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationWorldThreadScaleTest, DesktopGainSampleAttestedNotInvented) {
  auto sample = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  EXPECT_EQ(sample.sourceTipPrefix, 0x509aaed0u);
  EXPECT_EQ(sample.passes, 32u);
  EXPECT_EQ(sample.inputElements, 851968u);
  EXPECT_TRUE(sample.measuredGain());
  EXPECT_GT(sample.cpuCost.totalMs(), sample.gpuCost.totalMs());

  WorldGenerationWorldThreadPumpObservation rehearsal;
  rehearsal.runtimeActive = true;
  rehearsal.rehearsal = true;
  rehearsal.lastPumpCompletions = 1;
  EXPECT_FALSE(attachCalibratedGainSample(rehearsal, sample));
  EXPECT_FALSE(rehearsal.deliveryCostsCalibrated);
}

TEST(WorldGenerationWorldThreadScaleTest, LiveRuntimeWithDesktopSampleYieldsGain) {
  // Cloud-safe live path: runtime with rehearsal off + CPU deferred completions,
  // costs from attested Desktop gain_pipeline (tip 509aaed0), not invented.
  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.gpuFenceRehearsal = false;
  options.deferredCompletion = true;
  runtime.startOnWorldThread(options);
  ASSERT_TRUE(runtime.active());
  ASSERT_FALSE(runtime.rehearsal());
  ASSERT_TRUE(runtime.service());

  auto ticket = runtime.service()->submit(
      makeScaleIdentity(4202, WorldGenerationComputeKernel::TerrainFieldMax2),
      List<uint32_t>{0x00200010u}, 0u, WorldGenerationComputeBackend::CpuReference);
  ASSERT_TRUE(ticket);
  EXPECT_EQ(1u, runtime.pumpUpdate());

  auto sample = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  auto observation = observeWorldGenerationComputeRuntime(runtime);
  ASSERT_TRUE(attachCalibratedGainSample(observation, sample));
  EXPECT_TRUE(observation.deliveryCostsCalibrated);
  EXPECT_FALSE(observation.rehearsal);

  WorldGenerationWorldThreadScaleRecorder recorder;
  EXPECT_TRUE(recorder.recordPump(observation));
  EXPECT_EQ(recorder.snapshot().livePumpTicks, 1u);
  EXPECT_EQ(recorder.snapshot().calibratedSamples, 1u);
  EXPECT_TRUE(recorder.snapshot().measuredGainFromLivePump);

  WorldGenerationScaleMetricsRecorder scale;
  EXPECT_TRUE(recorder.claimLiveGainCapabilities(scale));
  EXPECT_TRUE(scale.snapshot().capabilities.gpuComputeAvailable);

  WorldGenerationHardwareSelector selector;
  auto choice = selectFromWorldThreadScale(
      selector, recorder, WorldGenerationPerformanceMode::Dynamic);
  EXPECT_EQ(choice.backend, WorldGenerationHardwareRoutingBackend::Gpu);
  EXPECT_EQ(choice.reason, WorldGenerationHardwareSelectionReason::LowerDeliveryCost);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationWorldThreadScaleTest, SelectionQueryConsumesDesktopGainForGpu05) {
  // INT 1ecb6c6b / H4 2c7cbea8: GPU-05 consumes SelectionQuery + queryBackendSelection.
  EXPECT_STREQ("gpu05_h4_selection_query_surface",
      WorldGenerationComputeSelectionQuery::contractMarker());

  auto gain = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  auto transport = transportSampleFromCalibratedGain(gain);
  EXPECT_TRUE(transport.measured);
  EXPECT_EQ(transport.wordCount, gain.inputElements);
  EXPECT_GT(transport.cpuUs, transport.dispatchUs);

  auto offline = queryGpu05BackendSelection(gain, nullptr, false);
  EXPECT_FALSE(offline.refusedInvalidOffer);
  EXPECT_TRUE(offline.usedMeasuredSample);
  EXPECT_EQ(offline.decision.backend, WorldGenerationComputeBackend::GpuOpenGlCompute);

  auto hardware = selectFromCalibratedGainViaSelectionQuery(gain, nullptr, false);
  EXPECT_EQ(hardware.backend, WorldGenerationHardwareRoutingBackend::Gpu);
  EXPECT_EQ(hardware.reason, WorldGenerationHardwareSelectionReason::LowerDeliveryCost);

  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.gpuFenceRehearsal = true;
  options.deferredCompletion = true;
  runtime.startOnWorldThread(options);
  ASSERT_TRUE(runtime.active());
  auto viaRuntime = queryGpu05BackendSelection(gain, &runtime, false);
  EXPECT_FALSE(viaRuntime.refusedInvalidOffer);
  EXPECT_EQ(viaRuntime.decision.backend, WorldGenerationComputeBackend::GpuOpenGlCompute);
  EXPECT_EQ(selectFromCalibratedGainViaSelectionQuery(gain, &runtime, false).backend,
      WorldGenerationHardwareRoutingBackend::Gpu);
  runtime.stopOnWorldThread();
}

TEST(WorldGenerationWorldThreadScaleTest, M75CloudLowLatencyForcesCpu) {
  // G05-C: preferLowLatency maps to DeadlinePrefersCpu even with measured GPU gain.
  auto gain = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  auto gpu = selectFromCalibratedGainViaSelectionQuery(gain, nullptr, false);
  EXPECT_EQ(gpu.backend, WorldGenerationHardwareRoutingBackend::Gpu);

  auto cpu = selectFromCalibratedGainViaSelectionQuery(gain, nullptr, true);
  EXPECT_EQ(cpu.backend, WorldGenerationHardwareRoutingBackend::Cpu);
  EXPECT_EQ(cpu.reason, WorldGenerationHardwareSelectionReason::DeadlinePrefersCpu);
}

TEST(WorldGenerationWorldThreadScaleTest, M75CloudSelectionCorpusAndHysteresis) {
  // G05-E: wordCount 0 refuse; small estimated → CPU; large estimated → GPU.
  WorldGenerationComputeCapabilities caps;
  caps.cpuReference = true;
  caps.gpuOpenGlCompute = true;

  WorldGenerationComputeSelectionOffer empty;
  empty.capabilities = caps;
  empty.wordCount = 0;
  auto refused = WorldGenerationComputeSelectionQuery::evaluate(empty);
  EXPECT_TRUE(refused.refusedInvalidOffer);
  EXPECT_STREQ("refused_empty_word_count", refused.decision.reason);
  EXPECT_EQ(hardwareSelectionFromComputeSelection(refused).backend,
      WorldGenerationHardwareRoutingBackend::Cpu);

  WorldGenerationComputeSelectionOffer small;
  small.capabilities = caps;
  small.wordCount = 8;
  auto smallRec = WorldGenerationComputeSelectionQuery::evaluate(small);
  EXPECT_FALSE(smallRec.refusedInvalidOffer);
  EXPECT_EQ(smallRec.decision.backend, WorldGenerationComputeBackend::CpuReference);

  WorldGenerationComputeSelectionOffer large;
  large.capabilities = caps;
  large.wordCount = 200;
  auto largeRec = WorldGenerationComputeSelectionQuery::evaluate(large);
  EXPECT_EQ(largeRec.decision.backend, WorldGenerationComputeBackend::GpuOpenGlCompute);

  // G05-D: identical measured offers do not oscillate across repeated queries.
  auto gain = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  auto first = queryGpu05BackendSelection(gain, nullptr, false);
  auto second = queryGpu05BackendSelection(gain, nullptr, false);
  EXPECT_EQ(first.decision.backend, second.decision.backend);
  EXPECT_STREQ(first.decision.reason, second.decision.reason);
}

TEST(WorldGenerationWorldThreadScaleTest, M75CloudInvalidSampleAndInactiveRuntime) {
  // G05-L + G05-I: invalid calibrated sample / inactive runtime → CPU refuse.
  WorldGenerationCalibratedGainSample bad;
  EXPECT_FALSE(bad.measuredGain());
  WorldGenerationWorldThreadPumpObservation live;
  live.runtimeActive = true;
  live.rehearsal = false;
  EXPECT_FALSE(attachCalibratedGainSample(live, bad));

  auto refused = queryGpu05BackendSelection(bad, nullptr, false);
  EXPECT_TRUE(refused.refusedInvalidOffer);
  EXPECT_STREQ("refused_calibrated_gain_invalid", refused.decision.reason);
  EXPECT_EQ(hardwareSelectionFromComputeSelection(refused).backend,
      WorldGenerationHardwareRoutingBackend::Cpu);

  WorldGenerationComputeRuntime inactive;
  auto gain = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  auto viaInactive = inactive.queryBackendSelection({});
  EXPECT_TRUE(viaInactive.refusedInvalidOffer);
  EXPECT_STREQ("refused_runtime_inactive", viaInactive.decision.reason);
}

TEST(WorldGenerationWorldThreadScaleTest, M75CloudShareDefaultOffAndNoAdopt) {
  // T3 + G05-H: SelectionQuery never activates share; calibrated gain does not adopt.
  EXPECT_STREQ("gpu05_selection_never_activates_share",
      worldGenerationGpu05SharePolicyMarker());
  EXPECT_STREQ("gpu05_selection_not_remote_authoritative",
      worldGenerationGpu05MultiplayerPolicyMarker());
  EXPECT_STREQ("gpu05_selection_does_not_write_worldstorage",
      worldGenerationGpu05SavesPolicyMarker());

  EXPECT_FALSE(WorldGenerationComputeGlDevice::rendererShareSupported());
  EXPECT_FALSE(WorldGenerationComputeGlDevice::rendererShareProductOptIn());

  auto gain = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  auto hardware = selectFromCalibratedGainViaSelectionQuery(gain, nullptr, false);
  EXPECT_EQ(hardware.backend, WorldGenerationHardwareRoutingBackend::Gpu);
  EXPECT_FALSE(WorldGenerationComputeGlDevice::rendererShareSupported());
  EXPECT_FALSE(WorldGenerationComputeGlDevice::rendererShareProductOptIn());

  WorldGenerationWorldThreadScaleRecorder worldThread;
  WorldGenerationWorldThreadPumpObservation observation;
  observation.runtimeActive = true;
  observation.rehearsal = false;
  observation.lastPumpCompletions = 1;
  ASSERT_TRUE(attachCalibratedGainSample(observation, gain));
  EXPECT_TRUE(worldThread.recordPump(observation));

  WorldGenerationDeliveryMetricsRecorder delivery;
  WorldGenerationResourceMetric resources;
  resources.usefulCpuMs = gain.cpuCost.executionMs;
  resources.transferTimingCalibrated = true;
  resources.coverageComplete = true;
  delivery.recordResources(resources);

  auto evidence = worldGenerationAdoptionFromWorldThreadScale(
      worldThread.snapshot(), gain, delivery.snapshot(), true);
  EXPECT_TRUE(evidence.measuredDeliveryGain);
  EXPECT_FALSE(evidence.gpuBackendAuthoritative);
  EXPECT_FALSE(evaluateWorldGenerationAdoption(evidence).adopt);

  WorldGenerationScenarioCampaignRecorder campaign;
  for (uint32_t i = 0; i < worldGenerationScenarioCount(); ++i) {
    auto scenario = static_cast<WorldGenerationValidationScenario>(i);
    auto entry = worldGenerationScenarioEntry(scenario);
    WorldGenerationHardwareCapabilities caps{false};
    if (entry.requiresGpu)
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingGpu, caps);
    else if (entry.requiresAssets)
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingAssets, caps);
    else if (entry.requiresMultiplayer)
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingMultiplayer, caps);
    else
      campaign.record(scenario, WorldGenerationScenarioOutcome::Passed, caps);
  }
  auto equivalence = worldGenerationScaleEvidenceEquivalence(3, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromWorldThread(
      worldThread, gain, campaign, delivery.snapshot(), true, equivalence);
  EXPECT_TRUE(bundle.worldThreadCalibratedGain);
  EXPECT_EQ(bundle.calibratedGainTipPrefix, 0x509aaed0u);
  EXPECT_FALSE(bundle.gatesAdopt);
  EXPECT_TRUE(bundle.gatesAuthoritativeGpuBlocked);
}

TEST(WorldGenerationWorldThreadScaleTest, M100SelectionAdoptionClaimWithoutDenseUint32) {
  EXPECT_STREQ("gpu05_m100_selection_adopt_without_live_worldstorage_publish",
      worldGenerationGpu05M100AdoptionPolicyMarker());
  EXPECT_STREQ("gpu05_selection_refuses_denseuint32_invent",
      worldGenerationGpu05DenseUint32PolicyMarker());

  auto gain = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  WorldGenerationWorldThreadScaleRecorder worldThread;
  WorldGenerationWorldThreadPumpObservation observation;
  observation.runtimeActive = true;
  observation.rehearsal = false;
  observation.lastPumpCompletions = 1;
  ASSERT_TRUE(attachCalibratedGainSample(observation, gain));
  EXPECT_TRUE(worldThread.recordPump(observation));

  WorldGenerationDeliveryMetricsRecorder delivery;
  WorldGenerationResourceMetric resources;
  resources.usefulCpuMs = gain.cpuCost.executionMs;
  resources.transferTimingCalibrated = true;
  resources.coverageComplete = true;
  delivery.recordResources(resources);

  WorldGenerationScenarioCampaignRecorder campaign;
  for (uint32_t i = 0; i < worldGenerationScenarioCount(); ++i) {
    auto scenario = static_cast<WorldGenerationValidationScenario>(i);
    auto entry = worldGenerationScenarioEntry(scenario);
    WorldGenerationHardwareCapabilities caps{false};
    if (entry.requiresGpu)
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingGpu, caps);
    else if (entry.requiresAssets)
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingAssets, caps);
    else if (entry.requiresMultiplayer)
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingMultiplayer, caps);
    else
      campaign.record(scenario, WorldGenerationScenarioOutcome::Passed, caps);
  }

  WorldGenerationGpu05M100AdoptionInputs m100;
  m100.selectionInvariantsCovered = true;
  m100.equivalentBenchmarkDocumented = true;
  m100.failureRecoveryCovered = true;
  m100.independentReviewRecorded = true;

  auto equivalence = worldGenerationScaleEvidenceEquivalence(3, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromGpu05M100(
      worldThread, gain, campaign, delivery.snapshot(), true, m100, equivalence);
  EXPECT_TRUE(bundle.worldThreadCalibratedGain);
  EXPECT_TRUE(bundle.gatesAdopt);
  EXPECT_TRUE(bundle.gatesAuthoritativeGpuBlocked);
  EXPECT_FALSE(bundle.readyForIntegratorReview);
  EXPECT_TRUE(bundle.readyForAdoptionClaim);

  auto rec = recommendWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Adaptive);
  EXPECT_EQ(rec.advice, WorldGenerationScaleProfileAdvice::PreferDynamicBias);
  EXPECT_TRUE(rec.allowsGpuSelection);
  EXPECT_TRUE(rec.requiresExplicitUserOptIn);
}
