#pragma once

#include "StarWorldGenerationCompute.hpp"

#include <cstdint>

namespace Star {

// Opt-in OpenGL compute device for worldgen (GPU-01 probe + dispatch).
// Normal builds leave STAR_ENABLE_WORLDGEN_GL_COMPUTE undefined: probe never claims GPU.
// Diagnostic builds (-DSTAR_ENABLE_WORLDGEN_GL_COMPUTE=ON) perform a real 4.3+/ARB_compute
// probe on a hidden SDL context owned by this device (same thread as dispatch).
//
// Milestone-50 vertical step: GL owner-thread affinity + non-blocking fence harness.
// WorldThread must adopt the owner before GL calls; pumpFences never blocks the update.

struct WorldGenerationComputeGlProbeInfo {
  bool buildEnabled = false;
  bool contextCreated = false;
  bool computeAvailable = false;
  int contextMajor = 0;
  int contextMinor = 0;
  char const* glVersion = "";
  char const* glVendor = "";
  char const* glRenderer = "";
  char const* glslVersion = "";
  char const* failureReason = "";
};

// GPU-05 wall-clock stages from the last successful `dispatch` (Desktop probe).
// Zeros when dispatch fails or GL build is off. Not a setores/s / 50% claim.
struct WorldGenerationComputeGlTransportTiming {
  size_t wordCount = 0;
  uint64_t uploadUs = 0;
  uint64_t dispatchUs = 0;
  uint64_t fenceUs = 0;
  uint64_t readbackUs = 0;
  bool valid = false;
};

// Fence status/ticket types live in StarWorldGenerationCompute.hpp.

// Dual-context prep (m50 stub): WorldThread owns a hidden SDL compute context.
// Sharing with the client renderer is NOT implemented — Desktop must validate.
enum class WorldGenerationComputeGlContextRole : uint8_t {
  Inactive = 0,
  WorldThreadHidden = 1,
  RendererShared = 2 // reserved; rendererShareSupported() is always false today
};

class WorldGenerationComputeGlDevice {
public:
  static bool isBuildEnabled() noexcept;

  // Dual-context observation. WorldThreadHidden = real hidden SDL compute context.
  // RendererShared remains unsupported (share with client renderer not implemented).
  static WorldGenerationComputeGlContextRole contextRole() noexcept;
  static char const* contextRoleName(WorldGenerationComputeGlContextRole role) noexcept;
  // Product flag: default off. True only when setRendererShareProductOptIn(true)
  // and a SHARE_WITH sibling is claimed on this device (WorldThreadHidden).
  // Stub/cloud builds always false. Never implies contextRole=RendererShared.
  static bool rendererShareSupported() noexcept;
  static void setRendererShareProductOptIn(bool enabled) noexcept;
  static bool rendererShareProductOptIn() noexcept;
  static char const* dualContextPrepStatus() noexcept;

  // SHARE_WITH sibling claimed from Application donor (opt-in).
  static bool shareSyncWired() noexcept;
  // WorldThread: claim pending SHARE_WITH sibling (MakeCurrent). No product activate.
  static bool claimPendingShareSibling() noexcept;
  // Owner-thread MakeCurrent / clear for compute context (hidden or shared sibling).
  static bool makeCurrentCompute() noexcept;
  static bool clearComputeCurrent() noexcept;

  // Creates (or reuses) the hidden context and reports capabilities. Never claims
  // gpuOpenGlCompute unless compute shaders are actually detected.
  static WorldGenerationComputeCapabilities probeCapabilities() noexcept;

  static WorldGenerationComputeGlProbeInfo const& lastProbeInfo() noexcept;

  // Last upload/dispatch/fence/readback sample from `dispatch` (wall-clock us).
  static WorldGenerationComputeGlTransportTiming const& lastTransportTiming() noexcept;
  static void clearTransportTiming() noexcept;

  // Exact-integer DenseUint32* / TerrainField* dispatch. Returns false on any GL error
  // or if compute is unavailable. Uses SSBO + fence; does not publish world data.
  // Requires owner thread when one has been adopted.
  static bool dispatch(WorldGenerationComputeKernel kernel, uint32_t kernelVersion,
      List<uint32_t> const& input, uint32_t parameter, List<uint32_t>& output);

  // Milestone-50 gain path: one SSBO upload, then `passes` × sequential kernel list
  // with memory barriers only (no per-kernel readback), one ClientWaitSync, one readback.
  // kernels.size() must equal parameters.size(); empty/unequal → false.
  static bool dispatchPipeline(List<WorldGenerationComputeKernel> const& kernels,
      List<uint32_t> const& parameters, uint32_t kernelVersion, List<uint32_t> const& input,
      List<uint32_t>& output, uint32_t passes = 1u);

  // GPU-02 / milestone-50: GL context owner affinity (separate from service owner).
  // When adopted, probe/dispatch/fence/shutdown refuse foreign threads.
  static void adoptOwnerThread() noexcept;
  static void clearOwnerThread() noexcept;
  static bool hasOwnerThread() noexcept;
  static bool isOwnerThread() noexcept;

  // Fence harness (milestone-50): non-blocking completion tracking.
  // - Stub build (no STAR_ENABLE_WORLDGEN_GL_COMPUTE): creates a Pending fence that
  //   becomes Signaled on pumpFences (unit-testable without a GPU).
  // - GL build: inserts glFenceSync on the current context; poll uses ClientWaitSync
  //   with timeout 0 (never blocks the WorldThread update).
  static Maybe<WorldGenerationComputeGlFence> createFence() noexcept;
  static WorldGenerationComputeGlFenceStatus pollFence(WorldGenerationComputeGlFence fence) noexcept;
  // Advances Pending fences without blocking; returns how many became Signaled/Failed.
  static size_t pumpFences(size_t maxCompletions = 0) noexcept;
  static bool retireFence(WorldGenerationComputeGlFence fence) noexcept;
  static size_t pendingFenceCount() noexcept;

  static void shutdown() noexcept;
};

}
