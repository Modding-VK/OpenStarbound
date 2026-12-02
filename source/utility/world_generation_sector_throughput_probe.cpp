#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeGl.hpp"
#include "StarWorldGenerationComputeSectorThroughput.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Star;

namespace {

List<uint32_t> sectorInput(size_t sectorIndex, size_t words) {
  List<uint32_t> out;
  out.reserve(words);
  uint32_t seed = 0xC0FFEEu ^ (uint32_t)sectorIndex * 0x9E3779B9u;
  for (size_t i = 0; i < words; ++i) {
    seed = seed * 1664525u + 1013904223u;
    out.append(seed);
  }
  return out;
}

List<uint32_t> runCpuProductionStack(List<uint32_t> input, uint32_t passes) {
  // Production-shaped BaseTiles prep stack (no DenseUint32).
  for (uint32_t pass = 0; pass < passes; ++pass) {
    input = WorldGenerationComputeService::runKernel(
        WorldGenerationComputeKernel::TerrainFieldMax2, 1u, input, 0u);
    input = WorldGenerationComputeService::runKernel(
        WorldGenerationComputeKernel::TerrainFieldClampU16, 1u, input, 0xffffu);
    input = WorldGenerationComputeService::runKernel(
        WorldGenerationComputeKernel::BiomeIdBucket, 1u, input, 0x10u);
  }
  return input;
}

bool valuesEqual(List<uint32_t> const& a, List<uint32_t> const& b) {
  if (a.size() != b.size())
    return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i] != b[i])
      return false;
  }
  return true;
}

}

// Desktop: production-shaped setores/s (32×32 words × terrain/biome stack).
// Distinct from gain_pipeline ratio and transport stage us.
// usage: world_generation_sector_throughput_probe [sectors] [passes] [warmup]
int main(int argc, char** argv) {
  std::printf("world_generation_sector_throughput_probe\n");
  std::printf("contract: production-shaped setores/s (not gain; not transport stages)\n");

  size_t sectors = 64u;
  uint32_t passes = 1u;
  size_t warmup = 2u;
  if (argc >= 2)
    sectors = (size_t)std::strtoul(argv[1], nullptr, 10);
  if (argc >= 3)
    passes = (uint32_t)std::strtoul(argv[2], nullptr, 10);
  if (argc >= 4)
    warmup = (size_t)std::strtoul(argv[3], nullptr, 10);
  if (char const* e = std::getenv("STAR_WORLDGEN_SECTOR_THROUGHPUT_SECTORS")) {
    unsigned long v = std::strtoul(e, nullptr, 10);
    if (v >= 1ul && v <= 100000ul)
      sectors = (size_t)v;
  }
  if (char const* e = std::getenv("STAR_WORLDGEN_SECTOR_THROUGHPUT_PASSES")) {
    unsigned long v = std::strtoul(e, nullptr, 10);
    if (v >= 1ul && v <= 256ul)
      passes = (uint32_t)v;
  }
  if (char const* e = std::getenv("STAR_WORLDGEN_SECTOR_THROUGHPUT_WARMUP")) {
    unsigned long v = std::strtoul(e, nullptr, 10);
    if (v <= 100ul)
      warmup = (size_t)v;
  }

  size_t const words = WorldGenerationComputeSectorThroughput::productionWordsPerSector();
  if (sectors < 1u || passes < 1u) {
    std::printf("FAIL: sectors>=1 passes>=1\n");
    return 2;
  }

  WorldGenerationComputeGlDevice::adoptOwnerThread();
  auto caps = WorldGenerationComputeGlDevice::probeCapabilities();
  auto const& info = WorldGenerationComputeGlDevice::lastProbeInfo();
  std::printf("probe: build=%d compute=%d vendor='%s' renderer='%s' words_per_sector=%zu\n",
      info.buildEnabled ? 1 : 0, caps.gpuOpenGlCompute ? 1 : 0, info.glVendor, info.glRenderer,
      words);
  if (!caps.gpuOpenGlCompute) {
    std::printf("FAIL: gpuOpenGlCompute unavailable (%s)\n", info.failureReason);
    WorldGenerationComputeGlDevice::shutdown();
    return 1;
  }

  List<WorldGenerationComputeKernel> kernels;
  kernels.append(WorldGenerationComputeKernel::TerrainFieldMax2);
  kernels.append(WorldGenerationComputeKernel::TerrainFieldClampU16);
  kernels.append(WorldGenerationComputeKernel::BiomeIdBucket);
  List<uint32_t> parameters;
  parameters.append(0u);
  parameters.append(0xffffu);
  parameters.append(0x10u);

  for (size_t w = 0; w < warmup; ++w) {
    auto in = sectorInput(w + 9000u, words);
    auto cpu = runCpuProductionStack(in, passes);
    List<uint32_t> gpu;
    if (!WorldGenerationComputeGlDevice::dispatchPipeline(
            kernels, parameters, 1u, in, gpu, passes)
        || !valuesEqual(cpu, gpu)) {
      std::printf("FAIL: warmup equal/dispatch\n");
      WorldGenerationComputeGlDevice::shutdown();
      return 1;
    }
  }

  // Prebuild inputs so allocation is outside the timed window.
  List<List<uint32_t>> inputs;
  inputs.reserve(sectors);
  for (size_t s = 0; s < sectors; ++s)
    inputs.append(sectorInput(s, words));

  using Clock = std::chrono::steady_clock;
  bool equalOk = true;

  auto tCpu0 = Clock::now();
  List<List<uint32_t>> cpuOut;
  cpuOut.reserve(sectors);
  for (size_t s = 0; s < sectors; ++s)
    cpuOut.append(runCpuProductionStack(inputs[s], passes));
  auto tCpu1 = Clock::now();

  auto tGpu0 = Clock::now();
  List<List<uint32_t>> gpuOut;
  gpuOut.reserve(sectors);
  for (size_t s = 0; s < sectors; ++s) {
    List<uint32_t> out;
    if (!WorldGenerationComputeGlDevice::dispatchPipeline(
            kernels, parameters, 1u, inputs[s], out, passes)) {
      std::printf("FAIL: gpu dispatch sector %zu\n", s);
      WorldGenerationComputeGlDevice::shutdown();
      return 1;
    }
    gpuOut.append(std::move(out));
  }
  auto tGpu1 = Clock::now();

  for (size_t s = 0; s < sectors; ++s) {
    if (!valuesEqual(cpuOut[s], gpuOut[s])) {
      equalOk = false;
      std::printf("FAIL: mismatch sector %zu\n", s);
      break;
    }
  }

  uint64_t cpuWallUs =
      (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(tCpu1 - tCpu0).count();
  uint64_t gpuWallUs =
      (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(tGpu1 - tGpu0).count();

  WorldGenerationComputeSectorThroughput meter;
  meter.setEnabled(true);
  WorldGenerationComputeSectorThroughputOffer offer;
  offer.sectors = sectors;
  offer.wordsPerSector = words;
  offer.stackPasses = passes;
  offer.cpuWallUs = cpuWallUs;
  offer.gpuWallUs = gpuWallUs;
  offer.equalOk = equalOk;
  offer.gpuAvailable = true;
  auto rec = meter.measure(offer);

  std::printf(
      "production_sector_throughput: sectors=%zu words=%zu passes=%u cpu_wall_us=%llu "
      "gpu_wall_us=%llu cpu_setores_per_s=%.3f gpu_setores_per_s=%.3f ratio_cpu_over_gpu=%.3f "
      "gpu_faster=%d equal=%d verdict=%s\n",
      rec.sectors, rec.wordsPerSector, rec.stackPasses, (unsigned long long)rec.cpuWallUs,
      (unsigned long long)rec.gpuWallUs, rec.cpuSetoresPerS, rec.gpuSetoresPerS, rec.ratioCpuOverGpu,
      rec.gpuFaster ? 1 : 0, equalOk ? 1 : 0,
      WorldGenerationComputeSectorThroughput::verdictName(rec.verdict));

  WorldGenerationComputeGlDevice::clearOwnerThread();
  WorldGenerationComputeGlDevice::shutdown();

  if (rec.verdict != WorldGenerationComputeSectorThroughputVerdict::MeasuredProductionShaped) {
    std::printf("FAIL: verdict\n");
    return 1;
  }
  std::printf(
      "PASS: production-shaped setores/s measured (not 50%% claim; DenseUint32 skipped; "
      "not live WorldStorage)\n");
  return 0;
}
