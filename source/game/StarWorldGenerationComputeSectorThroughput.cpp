#include "StarWorldGenerationComputeSectorThroughput.hpp"

namespace Star {

size_t WorldGenerationComputeSectorThroughput::productionWordsPerSector() noexcept {
  return WorldSectorSize * WorldSectorSize;
}

double WorldGenerationComputeSectorThroughput::setoresPerSecond(
    size_t sectors, uint64_t wallUs) noexcept {
  if (sectors == 0 || wallUs == 0)
    return 0.0;
  return (double)sectors * 1'000'000.0 / (double)wallUs;
}

WorldGenerationComputeSectorThroughputRecord WorldGenerationComputeSectorThroughput::measure(
    WorldGenerationComputeSectorThroughputOffer const& offer) {
  WorldGenerationComputeSectorThroughputRecord record;
  record.sectors = offer.sectors;
  record.wordsPerSector = offer.wordsPerSector;
  record.stackPasses = offer.stackPasses;
  record.cpuWallUs = offer.cpuWallUs;
  record.gpuWallUs = offer.gpuWallUs;
  record.measured = false;
  record.gpuFaster = false;

  if (!m_enabled) {
    record.verdict = WorldGenerationComputeSectorThroughputVerdict::RefusedDisabled;
    m_last = record;
    return record;
  }
  if (offer.sectors == 0 || offer.wordsPerSector == 0 || offer.stackPasses == 0) {
    record.verdict = WorldGenerationComputeSectorThroughputVerdict::RefusedNoSectors;
    m_last = record;
    return record;
  }
  if (offer.wordsPerSector != productionWordsPerSector()) {
    // Production-shaped contract: exactly one physical sector of words.
    record.verdict = WorldGenerationComputeSectorThroughputVerdict::RefusedNoSectors;
    m_last = record;
    return record;
  }
  if (!offer.equalOk) {
    record.verdict = WorldGenerationComputeSectorThroughputVerdict::RefusedNotEqual;
    m_last = record;
    return record;
  }
  if (!offer.gpuAvailable) {
    record.verdict = WorldGenerationComputeSectorThroughputVerdict::RefusedNoGpu;
    m_last = record;
    return record;
  }
  if (offer.cpuWallUs == 0 || offer.gpuWallUs == 0) {
    record.verdict = WorldGenerationComputeSectorThroughputVerdict::RefusedZeroWall;
    m_last = record;
    return record;
  }

  record.cpuSetoresPerS = setoresPerSecond(offer.sectors, offer.cpuWallUs);
  record.gpuSetoresPerS = setoresPerSecond(offer.sectors, offer.gpuWallUs);
  // ratio mirrors gain harness: cpu_wall / gpu_wall ( >1 ⇒ GPU faster wall).
  record.ratioCpuOverGpu =
      offer.gpuWallUs > 0 ? (double)offer.cpuWallUs / (double)offer.gpuWallUs : 0.0;
  record.gpuFaster = offer.gpuWallUs < offer.cpuWallUs;
  record.measured = true;
  record.verdict = WorldGenerationComputeSectorThroughputVerdict::MeasuredProductionShaped;
  m_last = record;
  return record;
}

size_t WorldGenerationComputeSectorThroughput::clear() noexcept {
  m_last = {};
  m_enabled = false;
  return 0;
}

char const* WorldGenerationComputeSectorThroughput::verdictName(
    WorldGenerationComputeSectorThroughputVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeSectorThroughputVerdict::MeasuredProductionShaped:
      return "MeasuredProductionShaped";
    case WorldGenerationComputeSectorThroughputVerdict::RefusedDisabled:
      return "RefusedDisabled";
    case WorldGenerationComputeSectorThroughputVerdict::RefusedNoSectors:
      return "RefusedNoSectors";
    case WorldGenerationComputeSectorThroughputVerdict::RefusedZeroWall:
      return "RefusedZeroWall";
    case WorldGenerationComputeSectorThroughputVerdict::RefusedNotEqual:
      return "RefusedNotEqual";
    case WorldGenerationComputeSectorThroughputVerdict::RefusedNoGpu:
      return "RefusedNoGpu";
  }
  return nullptr;
}

}
