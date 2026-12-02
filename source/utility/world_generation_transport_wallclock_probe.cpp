#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeGl.hpp"
#include "StarWorldGenerationComputeTransportCost.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Star;

namespace {

List<uint32_t> corpus(size_t words) {
  List<uint32_t> out;
  out.reserve(words);
  for (size_t i = 0; i < words; ++i)
    out.append((uint32_t)(0xA5000000u ^ (uint32_t)i));
  return out;
}

uint64_t avg(uint64_t sum, size_t n) {
  return n ? sum / (uint64_t)n : 0ull;
}

}

// Desktop RTX wall-clock transport stages → TransportCostModel sample.
// usage: world_generation_transport_wallclock_probe [words] [iters] [warmup]
// Env: STAR_WORLDGEN_TRANSPORT_WORDS / _ITERS / _WARMUP
// Kernels: TerrainFieldMax2 + BiomeIdBucket only (no DenseUint32 tip).
int main(int argc, char** argv) {
  std::printf("world_generation_transport_wallclock_probe\n");

  size_t words = 65536u;
  size_t iters = 8u;
  size_t warmup = 2u;
  if (argc >= 2)
    words = (size_t)std::strtoul(argv[1], nullptr, 10);
  if (argc >= 3)
    iters = (size_t)std::strtoul(argv[2], nullptr, 10);
  if (argc >= 4)
    warmup = (size_t)std::strtoul(argv[3], nullptr, 10);
  if (char const* e = std::getenv("STAR_WORLDGEN_TRANSPORT_WORDS")) {
    unsigned long v = std::strtoul(e, nullptr, 10);
    if (v >= 64ul && v <= 4000000ul)
      words = (size_t)v;
  }
  if (char const* e = std::getenv("STAR_WORLDGEN_TRANSPORT_ITERS")) {
    unsigned long v = std::strtoul(e, nullptr, 10);
    if (v >= 1ul && v <= 1000ul)
      iters = (size_t)v;
  }
  if (char const* e = std::getenv("STAR_WORLDGEN_TRANSPORT_WARMUP")) {
    unsigned long v = std::strtoul(e, nullptr, 10);
    if (v <= 100ul)
      warmup = (size_t)v;
  }
  if (words < 64u || iters < 1u) {
    std::printf("FAIL: words>=64 iters>=1 required\n");
    return 2;
  }

  WorldGenerationComputeGlDevice::adoptOwnerThread();
  auto caps = WorldGenerationComputeGlDevice::probeCapabilities();
  auto const& info = WorldGenerationComputeGlDevice::lastProbeInfo();
  std::printf("probe: build=%d compute=%d vendor='%s' renderer='%s'\n", info.buildEnabled ? 1 : 0,
      caps.gpuOpenGlCompute ? 1 : 0, info.glVendor, info.glRenderer);
  if (!caps.gpuOpenGlCompute) {
    std::printf("FAIL: gpuOpenGlCompute unavailable (%s)\n", info.failureReason);
    WorldGenerationComputeGlDevice::shutdown();
    return 1;
  }

  auto input = corpus(words);
  WorldGenerationComputeKernel kernels[] = {
      WorldGenerationComputeKernel::TerrainFieldMax2,
      WorldGenerationComputeKernel::BiomeIdBucket};
  uint32_t params[] = {0u, 0x10u};
  char const* names[] = {"TerrainFieldMax2", "BiomeIdBucket"};

  WorldGenerationComputeTransportCostModel model;
  int rc = 0;

  for (size_t k = 0; k < 2; ++k) {
    uint64_t sumUpload = 0, sumDispatch = 0, sumFence = 0, sumRead = 0, sumCpu = 0;
    size_t measured = 0;

    for (size_t w = 0; w < warmup; ++w) {
      List<uint32_t> out;
      if (!WorldGenerationComputeGlDevice::dispatch(kernels[k], 1u, input, params[k], out)) {
        std::printf("FAIL: warmup dispatch %s\n", names[k]);
        rc = 1;
        break;
      }
    }
    if (rc)
      break;

    for (size_t i = 0; i < iters; ++i) {
      auto t0 = std::chrono::steady_clock::now();
      auto cpu = WorldGenerationComputeService::runKernel(kernels[k], 1u, input, params[k]);
      auto t1 = std::chrono::steady_clock::now();
      List<uint32_t> gpuOut;
      WorldGenerationComputeGlDevice::clearTransportTiming();
      if (!WorldGenerationComputeGlDevice::dispatch(kernels[k], 1u, input, params[k], gpuOut)) {
        std::printf("FAIL: dispatch %s iter %zu\n", names[k], i);
        rc = 1;
        break;
      }
      auto timing = WorldGenerationComputeGlDevice::lastTransportTiming();
      if (!timing.valid || timing.wordCount != words || gpuOut.size() != cpu.size()) {
        std::printf("FAIL: timing/equal %s iter %zu valid=%d\n", names[k], i, timing.valid ? 1 : 0);
        rc = 1;
        break;
      }
      for (size_t j = 0; j < cpu.size(); ++j) {
        if (cpu[j] != gpuOut[j]) {
          std::printf("FAIL: mismatch %s iter %zu at %zu\n", names[k], i, j);
          rc = 1;
          break;
        }
      }
      if (rc)
        break;

      uint64_t cpuUs =
          (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
      sumUpload += timing.uploadUs;
      sumDispatch += timing.dispatchUs;
      sumFence += timing.fenceUs;
      sumRead += timing.readbackUs;
      sumCpu += cpuUs;
      ++measured;

      std::printf(
          "sample kernel=%s iter=%zu words=%zu upload_us=%llu dispatch_us=%llu fence_us=%llu "
          "readback_us=%llu cpu_us=%llu total_gpu_us=%llu\n",
          names[k], i, words, (unsigned long long)timing.uploadUs,
          (unsigned long long)timing.dispatchUs, (unsigned long long)timing.fenceUs,
          (unsigned long long)timing.readbackUs, (unsigned long long)cpuUs,
          (unsigned long long)(timing.uploadUs + timing.dispatchUs + timing.fenceUs
              + timing.readbackUs));
    }
    if (rc)
      break;
    if (!measured) {
      std::printf("FAIL: no samples %s\n", names[k]);
      rc = 1;
      break;
    }

    WorldGenerationComputeTransportCostSample sample;
    sample.wordCount = words;
    sample.uploadBytes = words * sizeof(uint32_t);
    sample.downloadBytes = words * sizeof(uint32_t);
    sample.uploadUs = avg(sumUpload, measured);
    sample.dispatchUs = avg(sumDispatch, measured);
    sample.fenceUs = avg(sumFence, measured);
    sample.readbackUs = avg(sumRead, measured);
    sample.cpuUs = avg(sumCpu, measured);
    sample.measured = true;
    model.recordSample(sample);

    auto decision = model.chooseBackend(caps, words, false, false);
    std::printf(
        "avg kernel=%s words=%zu iters=%zu upload_us=%llu dispatch_us=%llu fence_us=%llu "
        "readback_us=%llu cpu_us=%llu backend=%s reason=%s measured=1\n",
        names[k], words, measured, (unsigned long long)sample.uploadUs,
        (unsigned long long)sample.dispatchUs, (unsigned long long)sample.fenceUs,
        (unsigned long long)sample.readbackUs, (unsigned long long)sample.cpuUs,
        decision.backend == WorldGenerationComputeBackend::GpuOpenGlCompute ? "GpuOpenGlCompute"
                                                                            : "CpuReference",
        decision.reason);
  }

  WorldGenerationComputeGlDevice::clearOwnerThread();
  WorldGenerationComputeGlDevice::shutdown();
  if (rc == 0) {
    std::printf(
        "PASS: transport wall-clock samples recorded (not setores/s; not 50%% claim; "
        "DenseUint32 skipped)\n");
    return 0;
  }
  std::printf("FAIL: rc=%d\n", rc);
  return 1;
}
