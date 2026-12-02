#pragma once

#include "StarGameTypes.hpp"

#include <cstdint>

namespace Star {

// GPU-05 / m50 production-shaped setor throughput (limited):
// Wall-clock setores/s for a BaseTiles-like sector unit (WorldSectorSize^2 words
// × TerrainFieldMax2 → ClampU16 → BiomeIdBucket). Distinct from gain_pipeline
// ratio and transport stage us. DenseUint32 refused. Not a 50% claim.

enum class WorldGenerationComputeSectorThroughputVerdict : uint8_t {
  MeasuredProductionShaped = 0,
  RefusedDisabled = 1,
  RefusedNoSectors = 2,
  RefusedZeroWall = 3,
  RefusedNotEqual = 4,
  RefusedNoGpu = 5
};

struct WorldGenerationComputeSectorThroughputOffer {
  size_t sectors = 0;
  size_t wordsPerSector = WorldSectorSize * WorldSectorSize;
  uint32_t stackPasses = 1u;
  uint64_t cpuWallUs = 0;
  uint64_t gpuWallUs = 0;
  bool equalOk = false;
  bool gpuAvailable = false;
};

struct WorldGenerationComputeSectorThroughputRecord {
  size_t sectors = 0;
  size_t wordsPerSector = 0;
  uint32_t stackPasses = 0;
  uint64_t cpuWallUs = 0;
  uint64_t gpuWallUs = 0;
  double cpuSetoresPerS = 0.0;
  double gpuSetoresPerS = 0.0;
  double ratioCpuOverGpu = 0.0;
  bool measured = false;
  bool gpuFaster = false;
  WorldGenerationComputeSectorThroughputVerdict verdict =
      WorldGenerationComputeSectorThroughputVerdict::RefusedDisabled;
};

class WorldGenerationComputeSectorThroughput {
public:
  WorldGenerationComputeSectorThroughput() = default;

  void setEnabled(bool enabled) noexcept { m_enabled = enabled; }
  bool enabled() const noexcept { return m_enabled; }

  WorldGenerationComputeSectorThroughputRecord measure(
      WorldGenerationComputeSectorThroughputOffer const& offer);

  WorldGenerationComputeSectorThroughputRecord const& lastRecord() const noexcept {
    return m_last;
  }
  size_t clear() noexcept;

  static size_t productionWordsPerSector() noexcept;
  static double setoresPerSecond(size_t sectors, uint64_t wallUs) noexcept;
  static char const* verdictName(
      WorldGenerationComputeSectorThroughputVerdict verdict) noexcept;

private:
  bool m_enabled = false;
  WorldGenerationComputeSectorThroughputRecord m_last{};
};

}
