#include "StarWorldGenerationComputeSelectionQuery.hpp"

namespace Star {

WorldGenerationComputeTransportCostSample
WorldGenerationComputeSelectionQuery::sampleFromGlTiming(
    WorldGenerationComputeGlTransportTiming const& timing) noexcept {
  WorldGenerationComputeTransportCostSample sample;
  sample.wordCount = timing.wordCount;
  sample.uploadBytes =
      (uint64_t)timing.wordCount * WorldGenerationComputeTransportCostModel::BytesPerWord;
  sample.downloadBytes = sample.uploadBytes;
  sample.uploadUs = timing.uploadUs;
  sample.dispatchUs = timing.dispatchUs;
  sample.fenceUs = timing.fenceUs;
  sample.readbackUs = timing.readbackUs;
  sample.cpuUs = 0;
  sample.measured = timing.valid && timing.wordCount != 0;
  return sample;
}

bool WorldGenerationComputeSelectionQuery::ingestLastGlTiming(
    WorldGenerationComputeTransportCostModel& model) noexcept {
  auto const& timing = WorldGenerationComputeGlDevice::lastTransportTiming();
  if (!timing.valid || timing.wordCount == 0)
    return false;
  model.recordSample(sampleFromGlTiming(timing));
  return true;
}

WorldGenerationComputeSelectionRecord WorldGenerationComputeSelectionQuery::query(
    WorldGenerationComputeTransportCostModel& model,
    WorldGenerationComputeSelectionOffer const& offer) noexcept {
  WorldGenerationComputeSelectionRecord record;
  if (offer.wordCount == 0) {
    record.refusedInvalidOffer = true;
    record.decision.reason = "refused_empty_word_count";
    record.decision.backend = WorldGenerationComputeBackend::CpuReference;
    return record;
  }

  if (offer.measuredSample) {
    model.recordSample(*offer.measuredSample);
    record.sampleUsed = *offer.measuredSample;
    record.usedMeasuredSample = offer.measuredSample->measured;
  } else if (offer.ingestLastGlTiming) {
    record.ingestedGlTiming = ingestLastGlTiming(model);
    if (record.ingestedGlTiming) {
      record.sampleUsed = model.lastSample();
      record.usedMeasuredSample = record.sampleUsed.measured;
    }
  }

  record.decision = model.chooseBackend(offer.capabilities, offer.wordCount,
      offer.preferLowLatency, offer.gpuFenceRehearsal);
  if (!record.usedMeasuredSample)
    record.usedMeasuredSample = record.decision.usedMeasuredSample;
  return record;
}

WorldGenerationComputeSelectionRecord WorldGenerationComputeSelectionQuery::evaluate(
    WorldGenerationComputeSelectionOffer const& offer) noexcept {
  WorldGenerationComputeTransportCostModel model;
  return query(model, offer);
}

}
