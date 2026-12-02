#include "StarWorldGenerationComputeGl.hpp"
#include "StarFormat.hpp"
#include "StarGlShareDonor.hpp"
#include "StarLogging.hpp"

#include <mutex>
#include <string>

#ifndef STAR_ENABLE_WORLDGEN_GL_COMPUTE

#include <thread>
#include <unordered_map>

namespace Star {

namespace {
WorldGenerationComputeGlProbeInfo g_info{};
WorldGenerationComputeGlTransportTiming g_lastTransportTiming{};
std::once_flag g_once;
std::mutex g_glMutex;
std::thread::id g_ownerThread{};
bool g_hasOwnerThread = false;
uint64_t g_nextFenceId = 1;

struct StubFenceEntry {
  WorldGenerationComputeGlFenceStatus status = WorldGenerationComputeGlFenceStatus::Pending;
};

std::unordered_map<uint64_t, StubFenceEntry> g_fences;

bool ownerAllowsUnlocked() noexcept {
  return !g_hasOwnerThread || std::this_thread::get_id() == g_ownerThread;
}
}

bool WorldGenerationComputeGlDevice::isBuildEnabled() noexcept {
  return false;
}

WorldGenerationComputeGlContextRole WorldGenerationComputeGlDevice::contextRole() noexcept {
  return WorldGenerationComputeGlContextRole::Inactive;
}

char const* WorldGenerationComputeGlDevice::contextRoleName(
    WorldGenerationComputeGlContextRole role) noexcept {
  switch (role) {
    case WorldGenerationComputeGlContextRole::Inactive: return "Inactive";
    case WorldGenerationComputeGlContextRole::WorldThreadHidden: return "WorldThreadHidden";
    case WorldGenerationComputeGlContextRole::RendererShared: return "RendererShared";
  }
  return "Unknown";
}

bool WorldGenerationComputeGlDevice::rendererShareSupported() noexcept {
  // Cloud/stub: never product-supported (no SHARE_WITH GlDevice path).
  return false;
}

void WorldGenerationComputeGlDevice::setRendererShareProductOptIn(bool enabled) noexcept {
  GlShareDonorRegistry::setProductShareOptIn(enabled);
}

bool WorldGenerationComputeGlDevice::rendererShareProductOptIn() noexcept {
  return GlShareDonorRegistry::productShareOptIn();
}

bool WorldGenerationComputeGlDevice::shareSyncWired() noexcept {
  return false;
}

bool WorldGenerationComputeGlDevice::claimPendingShareSibling() noexcept {
  return false;
}

bool WorldGenerationComputeGlDevice::makeCurrentCompute() noexcept {
  return false;
}

bool WorldGenerationComputeGlDevice::clearComputeCurrent() noexcept {
  return false;
}

char const* WorldGenerationComputeGlDevice::dualContextPrepStatus() noexcept {
  return "stub_build; role=Inactive; renderer_share=opt_in_off; share_sync=not_wired; "
         "desktop_validation=n/a";
}

WorldGenerationComputeCapabilities WorldGenerationComputeGlDevice::probeCapabilities() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked()) {
    WorldGenerationComputeCapabilities caps;
    caps.cpuReference = true;
    caps.gpuOpenGlCompute = false;
    return caps;
  }
  std::call_once(g_once, [] {
    g_info.buildEnabled = false;
    g_info.failureReason = "STAR_ENABLE_WORLDGEN_GL_COMPUTE not enabled in this build";
  });
  WorldGenerationComputeCapabilities caps;
  caps.cpuReference = true;
  caps.gpuOpenGlCompute = false;
  caps.maxWorkGroupInvocations = 64;
  caps.maxInFlight = 8;
  caps.maxImmutableBufferBytes = 16ull * 1024ull * 1024ull;
  caps.maxStagingBytes = 32ull * 1024ull * 1024ull;
  return caps;
}

WorldGenerationComputeGlProbeInfo const& WorldGenerationComputeGlDevice::lastProbeInfo() noexcept {
  probeCapabilities();
  return g_info;
}

WorldGenerationComputeGlTransportTiming const&
WorldGenerationComputeGlDevice::lastTransportTiming() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_lastTransportTiming;
}

void WorldGenerationComputeGlDevice::clearTransportTiming() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_lastTransportTiming = {};
}

bool WorldGenerationComputeGlDevice::dispatch(WorldGenerationComputeKernel, uint32_t,
    List<uint32_t> const&, uint32_t, List<uint32_t>&) {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_lastTransportTiming = {};
  return false;
}

bool WorldGenerationComputeGlDevice::dispatchPipeline(List<WorldGenerationComputeKernel> const&,
    List<uint32_t> const&, uint32_t, List<uint32_t> const&, List<uint32_t>&, uint32_t) {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return false;
}

void WorldGenerationComputeGlDevice::adoptOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_ownerThread = std::this_thread::get_id();
  g_hasOwnerThread = true;
}

void WorldGenerationComputeGlDevice::clearOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_hasOwnerThread = false;
  g_ownerThread = std::thread::id{};
}

bool WorldGenerationComputeGlDevice::hasOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_hasOwnerThread;
}

bool WorldGenerationComputeGlDevice::isOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_hasOwnerThread && std::this_thread::get_id() == g_ownerThread;
}

Maybe<WorldGenerationComputeGlFence> WorldGenerationComputeGlDevice::createFence() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return {};
  WorldGenerationComputeGlFence fence;
  fence.id = g_nextFenceId++;
  g_fences[fence.id] = StubFenceEntry{};
  return fence;
}

WorldGenerationComputeGlFenceStatus WorldGenerationComputeGlDevice::pollFence(
    WorldGenerationComputeGlFence fence) noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked() || fence.id == 0)
    return WorldGenerationComputeGlFenceStatus::Invalid;
  auto it = g_fences.find(fence.id);
  if (it == g_fences.end())
    return WorldGenerationComputeGlFenceStatus::Invalid;
  return it->second.status;
}

size_t WorldGenerationComputeGlDevice::pumpFences(size_t maxCompletions) noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return 0;
  size_t completed = 0;
  for (auto& pair : g_fences) {
    if (maxCompletions && completed >= maxCompletions)
      break;
    if (pair.second.status != WorldGenerationComputeGlFenceStatus::Pending)
      continue;
    // Stub path: non-blocking signal (no GPU wait).
    pair.second.status = WorldGenerationComputeGlFenceStatus::Signaled;
    ++completed;
  }
  return completed;
}

bool WorldGenerationComputeGlDevice::retireFence(WorldGenerationComputeGlFence fence) noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked() || fence.id == 0)
    return false;
  return g_fences.erase(fence.id) != 0;
}

size_t WorldGenerationComputeGlDevice::pendingFenceCount() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  size_t n = 0;
  for (auto const& pair : g_fences) {
    if (pair.second.status == WorldGenerationComputeGlFenceStatus::Pending)
      ++n;
  }
  return n;
}

void WorldGenerationComputeGlDevice::shutdown() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return;
  g_fences.clear();
}

}

#else

#include "GL/glew.h"
#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <new>
#include <thread>
#include <unordered_map>

namespace Star {

namespace {

WorldGenerationComputeGlProbeInfo g_info{};
WorldGenerationComputeGlTransportTiming g_lastTransportTiming{};
std::once_flag g_probeOnce;
std::mutex g_glMutex;
std::thread::id g_ownerThread{};
bool g_hasOwnerThread = false;
uint64_t g_nextFenceId = 1;
SDL_Window* g_window = nullptr;
SDL_GLContext g_context = nullptr;
bool g_shareSyncWired = false;
GlShareDonorToken g_claimedSiblingToken{};

struct GlFenceEntry {
  WorldGenerationComputeGlFenceStatus status = WorldGenerationComputeGlFenceStatus::Pending;
  GLsync sync = nullptr;
};

std::unordered_map<uint64_t, GlFenceEntry> g_fences;

bool ownerAllowsUnlocked() noexcept {
  return !g_hasOwnerThread || std::this_thread::get_id() == g_ownerThread;
}

void destroyFenceSyncUnlocked(GlFenceEntry& entry) noexcept {
  if (entry.sync) {
    glDeleteSync(entry.sync);
    entry.sync = nullptr;
  }
}

WorldGenerationComputeGlFenceStatus pollFenceEntryUnlocked(GlFenceEntry& entry) noexcept {
  if (entry.status != WorldGenerationComputeGlFenceStatus::Pending)
    return entry.status;
  if (!entry.sync) {
    // Simulated fence (no live GL sync): stays Pending until pumpFences.
    return WorldGenerationComputeGlFenceStatus::Pending;
  }
  GLenum wait = glClientWaitSync(entry.sync, GL_SYNC_FLUSH_COMMANDS_BIT, 0);
  if (wait == GL_ALREADY_SIGNALED || wait == GL_CONDITION_SATISFIED) {
    destroyFenceSyncUnlocked(entry);
    entry.status = WorldGenerationComputeGlFenceStatus::Signaled;
  } else if (wait == GL_WAIT_FAILED) {
    destroyFenceSyncUnlocked(entry);
    entry.status = WorldGenerationComputeGlFenceStatus::Failed;
  }
  return entry.status;
}
GLuint g_xorProgram = 0;
GLuint g_addProgram = 0;
GLuint g_andProgram = 0;
GLuint g_orProgram = 0;
GLuint g_mulProgram = 0;
GLuint g_minProgram = 0;
GLuint g_maxProgram = 0;
GLuint g_subProgram = 0;
GLuint g_shlProgram = 0;
GLuint g_shrProgram = 0;
GLuint g_rotlProgram = 0;
GLuint g_rotrProgram = 0;
GLuint g_notProgram = 0;
GLuint g_clzProgram = 0;
GLuint g_ctzProgram = 0;
GLuint g_popcountProgram = 0;
GLuint g_eqProgram = 0;
GLuint g_neProgram = 0;
GLuint g_bitReverseProgram = 0;
GLuint g_ltProgram = 0;
GLuint g_leuProgram = 0;
GLuint g_absDiffProgram = 0;
GLuint g_gtProgram = 0;
GLuint g_geuProgram = 0;
GLuint g_xnorProgram = 0;
GLuint g_nandProgram = 0;
GLuint g_norProgram = 0;
GLuint g_mulHiProgram = 0;
GLuint g_andNotProgram = 0;
GLuint g_satAddProgram = 0;
GLuint g_satSubProgram = 0;
GLuint g_orNotProgram = 0;
GLuint g_avgProgram = 0;
GLuint g_isPow2Program = 0;
GLuint g_bswapProgram = 0;
GLuint g_parityProgram = 0;
GLuint g_bitTestProgram = 0;
GLuint g_hasZeroByteProgram = 0;
GLuint g_nextPow2Program = 0;
GLuint g_maskLowProgram = 0;
GLuint g_ilog2Program = 0;
GLuint g_broadcastByteProgram = 0;
GLuint g_byteSumProgram = 0;
GLuint g_sext8Program = 0;
GLuint g_sext16Program = 0;
GLuint g_extractByteProgram = 0;
GLuint g_bitSetProgram = 0;
GLuint g_bitClearProgram = 0;
GLuint g_bitToggleProgram = 0;
GLuint g_negProgram = 0;
GLuint g_absProgram = 0;
GLuint g_rolBytesProgram = 0;
GLuint g_rorBytesProgram = 0;
GLuint g_signMaskProgram = 0;
GLuint g_isZeroProgram = 0;
GLuint g_isNonzeroProgram = 0;
GLuint g_maskHighProgram = 0;
GLuint g_satMulProgram = 0;
GLuint g_swapHalvesProgram = 0;
GLuint g_cloProgram = 0;
GLuint g_ctoProgram = 0;
GLuint g_reverseNibblesProgram = 0;
GLuint g_byteMaxProgram = 0;
GLuint g_byteMinProgram = 0;
GLuint g_dupLow16Program = 0;
GLuint g_dupHigh16Program = 0;
GLuint g_reverseBitsInBytesProgram = 0;
GLuint g_isolateLsbProgram = 0;
GLuint g_isolateMsbProgram = 0;
GLuint g_lsbMaskProgram = 0;
GLuint g_clearLsbProgram = 0;
GLuint g_grayEncodeProgram = 0;
GLuint g_grayDecodeProgram = 0;
GLuint g_smearLsbProgram = 0;
GLuint g_clearMsbProgram = 0;
GLuint g_byteXorProgram = 0;
GLuint g_smearMsbProgram = 0;
GLuint g_byteOrProgram = 0;
GLuint g_byteAndProgram = 0;
GLuint g_keepOddBitsProgram = 0;
GLuint g_keepEvenBitsProgram = 0;
GLuint g_swapAdjacentBitsProgram = 0;
GLuint g_compressOddBitsProgram = 0;
GLuint g_compressEvenBitsProgram = 0;
GLuint g_expandLow16ToOddProgram = 0;
GLuint g_expandLow16ToEvenProgram = 0;
GLuint g_interleaveHalvesProgram = 0;
GLuint g_deinterleaveHalvesProgram = 0;
GLuint g_nibbleXorProgram = 0;
GLuint g_nibbleOrProgram = 0;
GLuint g_nibbleAndProgram = 0;
GLuint g_nibbleSumProgram = 0;
GLuint g_nibbleMaxProgram = 0;
GLuint g_nibbleMinProgram = 0;
GLuint g_extractNibbleProgram = 0;
GLuint g_insertNibbleProgram = 0;
GLuint g_broadcastNibbleProgram = 0;
GLuint g_swapAdjacentNibblesProgram = 0;
GLuint g_rolNibblesProgram = 0;
GLuint g_rorNibblesProgram = 0;
GLuint g_hasZeroNibbleProgram = 0;
GLuint g_sextNibbleProgram = 0;
GLuint g_countZeroNibblesProgram = 0;
GLuint g_packLowNibblesProgram = 0;
GLuint g_packHighNibblesProgram = 0;
GLuint g_expandLowNibblesProgram = 0;
GLuint g_expandHighNibblesProgram = 0;
GLuint g_replaceNibbleProgram = 0;
GLuint g_maskNibblesProgram = 0;
GLuint g_allNibblesEqualProgram = 0;
GLuint g_nibbleRangeProgram = 0;
GLuint g_broadcastNibbleAtProgram = 0;
GLuint g_halfSumProgram = 0;
GLuint g_halfMaxProgram = 0;
GLuint g_halfMinProgram = 0;
GLuint g_halfXorProgram = 0;
GLuint g_halfOrProgram = 0;
GLuint g_halfAndProgram = 0;
GLuint g_broadcastHalfProgram = 0;
GLuint g_halfEqProgram = 0;
GLuint g_halfRangeProgram = 0;
GLuint g_halfLtProgram = 0;
GLuint g_halfGtProgram = 0;
GLuint g_halfNeProgram = 0;
GLuint g_halfLeuProgram = 0;
GLuint g_halfGeuProgram = 0;
GLuint g_halfAvgProgram = 0;
GLuint g_broadcastHighHalfProgram = 0;
GLuint g_halfSubProgram = 0;
GLuint g_halfMulProgram = 0;
GLuint g_halfSatAddProgram = 0;
GLuint g_halfSatSubProgram = 0;
GLuint g_halfMulHiProgram = 0;
GLuint g_halfDivProgram = 0;
GLuint g_halfModProgram = 0;
GLuint g_halfCeilDivProgram = 0;
GLuint g_halfIsDivisibleProgram = 0;
GLuint g_halfGcdProgram = 0;
GLuint g_halfSelectProgram = 0;
GLuint g_halfLcmProgram = 0;
GLuint g_halfCoprimeProgram = 0;
GLuint g_halfAlignUpProgram = 0;
GLuint g_halfAlignDownProgram = 0;
GLuint g_halfRotlProgram = 0;
GLuint g_halfRotrProgram = 0;
GLuint g_halfPopcountProgram = 0;
GLuint g_halfClzProgram = 0;
GLuint g_halfCtzProgram = 0;
GLuint g_halfParityProgram = 0;
GLuint g_halfBitReverseProgram = 0;
GLuint g_halfBswapProgram = 0;
GLuint g_halfNotProgram = 0;
GLuint g_halfNegProgram = 0;
GLuint g_halfAbsProgram = 0;
GLuint g_halfSignMaskProgram = 0;
GLuint g_halfIsZeroProgram = 0;
GLuint g_halfIsNonzeroProgram = 0;
GLuint g_halfCloProgram = 0;
GLuint g_halfCtoProgram = 0;
GLuint g_halfIsPow2Program = 0;
GLuint g_halfIlog2Program = 0;
GLuint g_halfNextPow2Program = 0;
GLuint g_halfMaskLowProgram = 0;
GLuint g_halfMaskHighProgram = 0;
GLuint g_halfBitTestProgram = 0;
GLuint g_halfIsolateLsbProgram = 0;
GLuint g_halfIsolateMsbProgram = 0;
GLuint g_halfClearLsbProgram = 0;
GLuint g_halfLsbMaskProgram = 0;
GLuint g_halfGrayEncodeProgram = 0;
GLuint g_halfGrayDecodeProgram = 0;
GLuint g_halfSmearLsbProgram = 0;
GLuint g_halfClearMsbProgram = 0;
GLuint g_halfSmearMsbProgram = 0;
GLuint g_halfKeepOddBitsProgram = 0;
GLuint g_halfKeepEvenBitsProgram = 0;
GLuint g_halfSwapAdjacentBitsProgram = 0;
GLuint g_halfCompressOddBitsProgram = 0;
GLuint g_halfCompressEvenBitsProgram = 0;
GLuint g_halfExpandLow8ToOddProgram = 0;
GLuint g_halfExpandLow8ToEvenProgram = 0;
GLuint g_halfInterleaveBytesProgram = 0;
GLuint g_halfDeinterleaveBytesProgram = 0;
GLuint g_halfSwapBytesProgram = 0;
GLuint g_halfNibbleXorProgram = 0;
GLuint g_halfNibbleOrProgram = 0;
GLuint g_halfNibbleAndProgram = 0;
GLuint g_halfNibbleSumProgram = 0;
GLuint g_halfNibbleMaxProgram = 0;
GLuint g_halfNibbleMinProgram = 0;
GLuint g_halfSwapAdjacentNibblesProgram = 0;
GLuint g_halfRolNibblesProgram = 0;
GLuint g_halfRorNibblesProgram = 0;
GLuint g_halfHasZeroNibbleProgram = 0;
GLuint g_halfCountZeroNibblesProgram = 0;
GLuint g_halfBroadcastNibbleProgram = 0;
GLuint g_halfSextNibbleProgram = 0;
GLuint g_halfExtractNibbleProgram = 0;
GLuint g_halfInsertNibbleProgram = 0;
GLuint g_halfAllNibblesEqualProgram = 0;
GLuint g_halfNibbleRangeProgram = 0;
GLuint g_halfMaskNibblesProgram = 0;
GLuint g_halfBroadcastNibbleAtProgram = 0;
GLuint g_halfReplaceNibbleProgram = 0;
GLuint g_halfReverseNibblesProgram = 0;
GLuint g_halfWidenNibblesProgram = 0;
GLuint g_halfDupNibblesProgram = 0;
GLuint g_halfFoldAdjacentNibblesProgram = 0;
GLuint g_halfCountNonzeroNibblesProgram = 0;
GLuint g_halfAddNibbleProgram = 0;
GLuint g_halfSatAddNibbleProgram = 0;
GLuint g_halfSubNibbleProgram = 0;
GLuint g_halfSatSubNibbleProgram = 0;
GLuint g_halfMulNibbleProgram = 0;
GLuint g_halfSatMulNibbleProgram = 0;
GLuint g_halfDivNibbleProgram = 0;
GLuint g_halfModNibbleProgram = 0;
GLuint g_halfMinNibbleProgram = 0;
GLuint g_halfMaxNibbleProgram = 0;
GLuint g_halfClampNibbleProgram = 0;
GLuint g_halfAndNibbleProgram = 0;
GLuint g_halfOrNibbleProgram = 0;
GLuint g_halfXorNibbleProgram = 0;
GLuint g_halfShlNibbleProgram = 0;
GLuint g_halfShrNibbleProgram = 0;
GLuint g_halfRolNibbleProgram = 0;
GLuint g_halfRorNibbleProgram = 0;
GLuint g_halfNotNibbleProgram = 0;
GLuint g_halfNegNibbleProgram = 0;
GLuint g_halfAbsNibbleProgram = 0;
GLuint g_halfSignMaskNibbleProgram = 0;
GLuint g_halfIsZeroNibbleProgram = 0;
GLuint g_halfIsNonzeroNibbleProgram = 0;
GLuint g_halfEqNibbleProgram = 0;
GLuint g_halfNeNibbleProgram = 0;
GLuint g_halfLtNibbleProgram = 0;
GLuint g_halfLeNibbleProgram = 0;
GLuint g_halfGtNibbleProgram = 0;
GLuint g_halfGeNibbleProgram = 0;
GLuint g_halfBetweenNibbleProgram = 0;
GLuint g_halfOutsideNibbleProgram = 0;
GLuint g_halfPopcountNibbleProgram = 0;
GLuint g_halfParityNibbleProgram = 0;
GLuint g_halfReverseBitsNibbleProgram = 0;
GLuint g_halfIsolateLsbNibbleProgram = 0;
GLuint g_halfClearLsbNibbleProgram = 0;
GLuint g_halfSmearLsbNibbleProgram = 0;
GLuint g_halfIsolateMsbNibbleProgram = 0;
GLuint g_halfClearMsbNibbleProgram = 0;
GLuint g_halfSmearMsbNibbleProgram = 0;
GLuint g_halfLsbMaskNibbleProgram = 0;
GLuint g_halfKeepOddBitsNibbleProgram = 0;
GLuint g_halfKeepEvenBitsNibbleProgram = 0;
GLuint g_halfSwapAdjacentBitsNibbleProgram = 0;
GLuint g_halfGrayEncodeNibbleProgram = 0;
GLuint g_halfGrayDecodeNibbleProgram = 0;
GLuint g_halfClzNibbleProgram = 0;
GLuint g_halfCtzNibbleProgram = 0;
GLuint g_halfCloNibbleProgram = 0;
GLuint g_halfCtoNibbleProgram = 0;
GLuint g_halfBitLengthNibbleProgram = 0;
GLuint g_halfIsPowerOfTwoNibbleProgram = 0;
GLuint g_halfNextPow2NibbleProgram = 0;
GLuint g_halfPrevPow2NibbleProgram = 0;
GLuint g_halfBroadcastLsbNibbleProgram = 0;
GLuint g_halfBroadcastMsbNibbleProgram = 0;
GLuint g_halfParityFillNibbleProgram = 0;
GLuint g_halfRotl1NibbleProgram = 0;
GLuint g_halfRotr1NibbleProgram = 0;
GLuint g_halfNegateNibbleProgram = 0;
GLuint g_halfIncWrapNibbleProgram = 0;
GLuint g_halfDecWrapNibbleProgram = 0;
GLuint g_halfNandNibbleProgram = 0;
GLuint g_halfNorNibbleProgram = 0;
GLuint g_halfXnorNibbleProgram = 0;
GLuint g_halfMajNibbleProgram = 0;
GLuint g_halfMuxNibbleProgram = 0;
GLuint g_halfImpliesNibbleProgram = 0;
GLuint g_halfNeqFillNibbleProgram = 0;
GLuint g_halfAbsDiffNibbleProgram = 0;
GLuint g_halfEqFillNibbleProgram = 0;
GLuint g_halfOddFillNibbleProgram = 0;
GLuint g_halfEvenFillNibbleProgram = 0;
GLuint g_halfLtFillNibbleProgram = 0;
GLuint g_halfLeFillNibbleProgram = 0;
GLuint g_halfGtFillNibbleProgram = 0;
GLuint g_halfGeFillNibbleProgram = 0;
GLuint g_halfSatIncNibbleProgram = 0;
GLuint g_halfSatDecNibbleProgram = 0;
GLuint g_halfRotl2NibbleProgram = 0;
GLuint g_halfRotl3NibbleProgram = 0;
GLuint g_halfAvgNibbleProgram = 0;
GLuint g_halfMidNibbleProgram = 0;
GLuint g_halfMin3NibbleProgram = 0;
GLuint g_halfMax3NibbleProgram = 0;
GLuint g_halfRange3NibbleProgram = 0;
GLuint g_halfSum3NibbleProgram = 0;
GLuint g_halfSatSum3NibbleProgram = 0;
GLuint g_halfAvg3NibbleProgram = 0;
GLuint g_halfXor3NibbleProgram = 0;
GLuint g_halfMulAddNibbleProgram = 0;
GLuint g_halfSatMulAddNibbleProgram = 0;
GLuint g_halfMulSubNibbleProgram = 0;
GLuint g_halfEqual3FillNibbleProgram = 0;
GLuint g_halfNeq3FillNibbleProgram = 0;
GLuint g_halfAnyEqFillNibbleProgram = 0;
GLuint g_halfAllDistinctFillNibbleProgram = 0;
GLuint g_halfBlendNibbleProgram = 0;
GLuint g_halfWeightedAddNibbleProgram = 0;
GLuint g_halfBitMergeNibbleProgram = 0;
GLuint g_halfSatWeightedAddNibbleProgram = 0;
GLuint g_halfMaskSelectNibbleProgram = 0;
GLuint g_halfIfEqPickNibbleProgram = 0;
GLuint g_halfIfNePickNibbleProgram = 0;
GLuint g_halfThresholdPickNibbleProgram = 0;
GLuint g_halfModMulNibbleProgram = 0;
GLuint g_halfModAddNibbleProgram = 0;
GLuint g_halfModSubNibbleProgram = 0;
GLuint g_halfCeilDivNibbleProgram = 0;
GLuint g_halfFloorDivNibbleProgram = 0;
GLuint g_halfRoundDivNibbleProgram = 0;
GLuint g_halfRemNibbleProgram = 0;
GLuint g_halfShlWrapNibbleProgram = 0;
GLuint g_halfShrWrapNibbleProgram = 0;
GLuint g_halfFunnelShiftNibbleProgram = 0;
GLuint g_halfRotlWrapNibbleProgram = 0;
GLuint g_halfRotrWrapNibbleProgram = 0;
GLuint g_halfBitPairSwapNibbleProgram = 0;
GLuint g_halfNibbleMirrorProgram = 0;
GLuint g_halfXorShiftNibbleProgram = 0;
GLuint g_halfAddCarryFillNibbleProgram = 0;
GLuint g_halfSubBorrowFillNibbleProgram = 0;
GLuint g_halfMulOverflowFillNibbleProgram = 0;
GLuint g_halfInterleaveLowNibbleProgram = 0;
GLuint g_halfDeinterleaveEvenNibbleProgram = 0;
GLuint g_halfDeinterleaveOddNibbleProgram = 0;
GLuint g_halfBitDepositNibbleProgram = 0;
GLuint g_halfBitExtractNibbleProgram = 0;
GLuint g_halfReversePairsNibbleProgram = 0;
GLuint g_halfSatShlNibbleProgram = 0;
GLuint g_halfRoundShrNibbleProgram = 0;
GLuint g_halfMinParamNibbleProgram = 0;
GLuint g_halfAvgTruncNibbleProgram = 0;
GLuint g_halfMaxParamNibbleProgram = 0;
GLuint g_halfAbsDiffParamNibbleProgram = 0;
GLuint g_halfMulHiNibbleProgram = 0;
GLuint g_halfSquareNibbleProgram = 0;
GLuint g_halfIsOneFillNibbleProgram = 0;
GLuint g_halfRevBitsNibbleProgram = 0;
GLuint g_halfCubeNibbleProgram = 0;
GLuint g_halfSatSquareNibbleProgram = 0;
GLuint g_halfOnesCompNibbleProgram = 0;
GLuint g_halfTwosCompNibbleProgram = 0;
GLuint g_halfIncNibbleProgram = 0;
GLuint g_halfToggleBitNibbleProgram = 0;
GLuint g_halfDecNibbleProgram = 0;
GLuint g_halfSetBitNibbleProgram = 0;
GLuint g_halfClearBitNibbleProgram = 0;
GLuint g_halfTestBitNibbleProgram = 0;
GLuint g_halfExtractBitNibbleProgram = 0;
GLuint g_halfKeepLowBitsNibbleProgram = 0;
GLuint g_halfAndNotNibbleProgram = 0;
GLuint g_halfOrNotNibbleProgram = 0;
GLuint g_halfXorNotNibbleProgram = 0;
GLuint g_halfKeepHighBitsNibbleProgram = 0;
GLuint g_halfScatterLsbNibbleProgram = 0;
GLuint g_halfInsertBitNibbleProgram = 0;
GLuint g_halfAvgRoundNibbleProgram = 0;
GLuint g_halfMulLoNibbleProgram = 0;
GLuint g_halfAddSatParamNibbleProgram = 0;
GLuint g_halfSubSatParamNibbleProgram = 0;
GLuint g_halfNextMultipleNibbleProgram = 0;
GLuint g_halfPrevMultipleNibbleProgram = 0;
GLuint g_halfMulSatNibbleProgram = 0;
GLuint g_halfStepNibbleProgram = 0;
GLuint g_halfGateNibbleProgram = 0;
GLuint g_halfPassLtNibbleProgram = 0;
GLuint g_halfPassGtNibbleProgram = 0;
GLuint g_halfStepLtNibbleProgram = 0;
GLuint g_halfPassLeNibbleProgram = 0;
GLuint g_halfStepGtNibbleProgram = 0;
GLuint g_halfStepLeNibbleProgram = 0;
GLuint g_halfPassEqNibbleProgram = 0;
GLuint g_halfPassNeNibbleProgram = 0;
GLuint g_halfStepNeNibbleProgram = 0;
GLuint g_halfStepEqNibbleProgram = 0;
GLuint g_halfMirrorNibbleProgram = 0;
GLuint g_halfSatMirrorNibbleProgram = 0;
GLuint g_halfScale15NibbleProgram = 0;
GLuint g_halfInvScale15NibbleProgram = 0;
GLuint g_halfSquareDiffNibbleProgram = 0;
GLuint g_halfSameSignNibbleProgram = 0;
GLuint g_halfDiffSignNibbleProgram = 0;
GLuint g_halfParityMatchNibbleProgram = 0;
GLuint g_halfSignCopyNibbleProgram = 0;
GLuint g_halfMagnitudeNibbleProgram = 0;
GLuint g_halfNegIfSignNibbleProgram = 0;
GLuint g_halfIsqrtNibbleProgram = 0;
GLuint g_halfPow2FillNibbleProgram = 0;
GLuint g_halfLog2FloorNibbleProgram = 0;
GLuint g_halfCeilPow2NibbleProgram = 0;
GLuint g_halfFloorPow2NibbleProgram = 0;
GLuint g_halfToggleLowNibbleProgram = 0;
GLuint g_halfAsrNibbleProgram = 0;
GLuint g_halfMod3NibbleProgram = 0;
GLuint g_halfMod5NibbleProgram = 0;
GLuint g_halfGcdNibbleProgram = 0;
GLuint g_halfLcmNibbleProgram = 0;
GLuint g_halfCoprimeFillNibbleProgram = 0;
GLuint g_halfIsDivisibleNibbleProgram = 0;
GLuint g_halfShareNibbleProgram = 0;
GLuint g_halfReduceNibbleProgram = 0;
GLuint g_halfBitAndFillNibbleProgram = 0;
GLuint g_halfSubsetMaskNibbleProgram = 0;
GLuint g_halfSupersetMaskNibbleProgram = 0;
GLuint g_halfHammingNibbleProgram = 0;
GLuint g_halfIntersectPopNibbleProgram = 0;
GLuint g_halfUnionPopNibbleProgram = 0;
GLuint g_halfDisjointFillNibbleProgram = 0;
GLuint g_halfEqualPopNibbleProgram = 0;
GLuint g_halfGtPopNibbleProgram = 0;
GLuint g_halfLtPopNibbleProgram = 0;
GLuint g_halfGePopNibbleProgram = 0;
GLuint g_halfLePopNibbleProgram = 0;
GLuint g_halfAvgBitsNibbleProgram = 0;
GLuint g_halfMaxPopPickNibbleProgram = 0;
GLuint g_halfMinPopPickNibbleProgram = 0;
GLuint g_halfPopDeltaNibbleProgram = 0;
GLuint g_halfPopSumNibbleProgram = 0;
GLuint g_halfPopParityFillNibbleProgram = 0;
GLuint g_halfPopSubSatNibbleProgram = 0;
GLuint g_halfPopMulNibbleProgram = 0;
GLuint g_halfEvenPopFillNibbleProgram = 0;
GLuint g_halfNePopFillNibbleProgram = 0;
GLuint g_halfPopMinNibbleProgram = 0;
GLuint g_halfPopMaxNibbleProgram = 0;
GLuint g_halfOddPopFillNibbleProgram = 0;
GLuint g_halfPopMod3NibbleProgram = 0;
GLuint g_halfMaj3FillNibbleProgram = 0;
GLuint g_halfZeroPopFillNibbleProgram = 0;
GLuint g_halfFullPopFillNibbleProgram = 0;
GLuint g_halfPopEqCountFillNibbleProgram = 0;
GLuint g_terrainFieldMax2Program = 0;
GLuint g_terrainFieldMin2Program = 0;
GLuint g_terrainFieldClampU16Program = 0;
GLuint g_biomeIdBucketProgram = 0;
GLuint g_ssbo = 0;
std::string g_version;
std::string g_vendor;
std::string g_renderer;
std::string g_glsl;
std::string g_failure;

char const* XorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] ^ uParameter;
}
)GLSL";

char const* AddShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] + uParameter;
}
)GLSL";

char const* AndShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] & uParameter;
}
)GLSL";

char const* OrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] | uParameter;
}
)GLSL";

char const* MulShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] * uParameter;
}
)GLSL";

char const* MinShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = min(values[i], uParameter);
}
)GLSL";

char const* MaxShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = max(values[i], uParameter);
}
)GLSL";

char const* SubShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] - uParameter;
}
)GLSL";

char const* ShlShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] << (uParameter & 31u);
}
)GLSL";

char const* ShrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] >> (uParameter & 31u);
}
)GLSL";

char const* RotlShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint r = uParameter & 31u;
  values[i] = (values[i] << r) | (values[i] >> ((32u - r) & 31u));
}
)GLSL";

char const* RotrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint r = uParameter & 31u;
  values[i] = (values[i] >> r) | (values[i] << ((32u - r) & 31u));
}
)GLSL";

char const* NotShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = ~values[i];
}
)GLSL";

char const* ClzShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v == 0u ? 32u : (31u - uint(findMSB(v)));
}
)GLSL";

char const* CtzShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v == 0u ? 32u : uint(findLSB(v));
}
)GLSL";

char const* PopcountShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = bitCount(values[i]);
}
)GLSL";

char const* EqShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] == uParameter ? 0xffffffffu : 0u;
}
)GLSL";

char const* NeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] != uParameter ? 0xffffffffu : 0u;
}
)GLSL";

char const* BitReverseShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = bitfieldReverse(values[i]);
}
)GLSL";

char const* LtShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] < uParameter ? 0xffffffffu : 0u;
}
)GLSL";

char const* LeuShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] <= uParameter ? 0xffffffffu : 0u;
}
)GLSL";

char const* AbsDiffShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v > uParameter ? (v - uParameter) : (uParameter - v);
}
)GLSL";

char const* GtShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] > uParameter ? 0xffffffffu : 0u;
}
)GLSL";

char const* GeuShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] >= uParameter ? 0xffffffffu : 0u;
}
)GLSL";

char const* XnorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = ~(values[i] ^ uParameter);
}
)GLSL";

char const* NandShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = ~(values[i] & uParameter);
}
)GLSL";

char const* NorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = ~(values[i] | uParameter);
}
)GLSL";

char const* MulHiShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint msb;
  uint lsb;
  umulExtended(values[i], uParameter, msb, lsb);
  values[i] = msb;
}
)GLSL";

char const* AndNotShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] & ~uParameter;
}
)GLSL";

char const* SatAddShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (0xffffffffu - v < uParameter) ? 0xffffffffu : (v + uParameter);
}
)GLSL";

char const* SatSubShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v > uParameter ? (v - uParameter) : 0u;
}
)GLSL";

char const* OrNotShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] | ~uParameter;
}
)GLSL";

char const* AvgShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v >> 1u) + (uParameter >> 1u) + (v & uParameter & 1u);
}
)GLSL";

char const* IsPow2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v != 0u && (v & (v - 1u)) == 0u) ? 0xffffffffu : 0u;
}
)GLSL";

char const* BswapShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = ((v & 0x000000ffu) << 24) | ((v & 0x0000ff00u) << 8)
      | ((v & 0x00ff0000u) >> 8) | ((v & 0xff000000u) >> 24);
}
)GLSL";

char const* ParityShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = bitCount(values[i]) & 1u;
}
)GLSL";

char const* BitTestShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 31u;
  values[i] = ((values[i] >> bit) & 1u) != 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* HasZeroByteShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = ((v - 0x01010101u) & ~v & 0x80808080u) != 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* NextPow2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  if (v == 0u) {
    values[i] = 0u;
    return;
  }
  v = v - 1u;
  v |= v >> 1;
  v |= v >> 2;
  v |= v >> 4;
  v |= v >> 8;
  v |= v >> 16;
  values[i] = v + 1u;
}
)GLSL";

char const* MaskLowShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bits = uParameter > 32u ? 32u : uParameter;
  uint mask = bits == 32u ? 0xffffffffu : (bits == 0u ? 0u : ((1u << bits) - 1u));
  values[i] = values[i] & mask;
}
)GLSL";

char const* Ilog2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  // findMSB matches floor(log2) for nonzero values; define 0 -> 0 like the CPU path.
  values[i] = v == 0u ? 0u : uint(findMSB(v));
}
)GLSL";

char const* BroadcastByteShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = values[i] & 0xffu;
  values[i] = b * 0x01010101u;
}
)GLSL";

char const* ByteSumShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & 0xffu) + ((v >> 8) & 0xffu) + ((v >> 16) & 0xffu) + ((v >> 24) & 0xffu);
}
)GLSL";

char const* Sext8Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint low = values[i] & 0xffu;
  values[i] = (low & 0x80u) != 0u ? (low | 0xffffff00u) : low;
}
)GLSL";

char const* Sext16Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint low = values[i] & 0xffffu;
  values[i] = (low & 0x8000u) != 0u ? (low | 0xffff0000u) : low;
}
)GLSL";

char const* ExtractByteShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 3u) * 8u;
  values[i] = (values[i] >> shift) & 0xffu;
}
)GLSL";

char const* BitSetShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = 1u << (uParameter & 31u);
  values[i] = values[i] | mask;
}
)GLSL";

char const* BitClearShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = 1u << (uParameter & 31u);
  values[i] = values[i] & ~mask;
}
)GLSL";

char const* BitToggleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = 1u << (uParameter & 31u);
  values[i] = values[i] ^ mask;
}
)GLSL";

char const* NegShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = uint(-int(values[i]));
}
)GLSL";

char const* AbsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & 0x80000000u) != 0u ? uint(-int(v)) : v;
}
)GLSL";

char const* RolBytesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 3u) * 8u;
  uint v = values[i];
  values[i] = shift == 0u ? v : ((v << shift) | (v >> (32u - shift)));
}
)GLSL";

char const* RorBytesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 3u) * 8u;
  uint v = values[i];
  values[i] = shift == 0u ? v : ((v >> shift) | (v << (32u - shift)));
}
)GLSL";

char const* SignMaskShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (values[i] & 0x80000000u) != 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* IsZeroShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] == 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* IsNonzeroShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] != 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* MaskHighShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bits = uParameter > 32u ? 32u : uParameter;
  uint mask = bits == 0u ? 0u : (bits == 32u ? 0xffffffffu : (0xffffffffu << (32u - bits)));
  values[i] = values[i] & mask;
}
)GLSL";

char const* SatMulShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint msb;
  uint lsb;
  umulExtended(values[i], uParameter, msb, lsb);
  values[i] = msb != 0u ? 0xffffffffu : lsb;
}
)GLSL";

char const* SwapHalvesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v << 16) | (v >> 16);
}
)GLSL";

char const* CloShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = findMSB(~values[i]) == -1 ? 32u : (31u - uint(findMSB(~values[i])));
}
)GLSL";

char const* CtoShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = findLSB(~values[i]) == -1 ? 32u : uint(findLSB(~values[i]));
}
)GLSL";

char const* ReverseNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint value = values[i];
  uint v = ((value & 0x000000ffu) << 24) | ((value & 0x0000ff00u) << 8)
      | ((value & 0x00ff0000u) >> 8) | ((value & 0xff000000u) >> 24);
  values[i] = ((v & 0x0f0f0f0fu) << 4) | ((v & 0xf0f0f0f0u) >> 4);
}
)GLSL";

char const* ByteMaxShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint b0 = v & 0xffu;
  uint b1 = (v >> 8) & 0xffu;
  uint b2 = (v >> 16) & 0xffu;
  uint b3 = (v >> 24) & 0xffu;
  uint m = max(max(b0, b1), max(b2, b3));
  values[i] = m;
}
)GLSL";

char const* ByteMinShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint b0 = v & 0xffu;
  uint b1 = (v >> 8) & 0xffu;
  uint b2 = (v >> 16) & 0xffu;
  uint b3 = (v >> 24) & 0xffu;
  uint m = min(min(b0, b1), min(b2, b3));
  values[i] = m;
}
)GLSL";

char const* DupLow16Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint low = values[i] & 0xffffu;
  values[i] = low | (low << 16);
}
)GLSL";

char const* DupHigh16Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint high = values[i] & 0xffff0000u;
  values[i] = high | (high >> 16);
}
)GLSL";

char const* ReverseBitsInBytesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  v = ((v >> 1) & 0x55555555u) | ((v & 0x55555555u) << 1);
  v = ((v >> 2) & 0x33333333u) | ((v & 0x33333333u) << 2);
  v = ((v >> 4) & 0x0f0f0f0fu) | ((v & 0x0f0f0f0fu) << 4);
  values[i] = v;
}
)GLSL";

char const* IsolateLsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v & uint(-int(v));
}
)GLSL";

char const* IsolateMsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v == 0u ? 0u : (1u << uint(findMSB(v)));
}
)GLSL";

char const* LsbMaskShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v ^ (v - 1u);
}
)GLSL";

char const* ClearLsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v & (v - 1u);
}
)GLSL";

char const* GrayEncodeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v ^ (v >> 1);
}
)GLSL";

char const* GrayDecodeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  v ^= v >> 1;
  v ^= v >> 2;
  v ^= v >> 4;
  v ^= v >> 8;
  v ^= v >> 16;
  values[i] = v;
}
)GLSL";

char const* SmearLsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = v | (v - 1u);
}
)GLSL";

char const* ClearMsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  if (v == 0u) {
    values[i] = 0u;
    return;
  }
  values[i] = v ^ (1u << findMSB(v));
}
)GLSL";

char const* ByteXorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v ^ (v >> 8) ^ (v >> 16) ^ (v >> 24)) & 0xffu;
}
)GLSL";

char const* SmearMsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  v |= v >> 1;
  v |= v >> 2;
  v |= v >> 4;
  v |= v >> 8;
  v |= v >> 16;
  values[i] = v;
}
)GLSL";

char const* ByteOrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v | (v >> 8) | (v >> 16) | (v >> 24)) & 0xffu;
}
)GLSL";

char const* ByteAndShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & (v >> 8) & (v >> 16) & (v >> 24)) & 0xffu;
}
)GLSL";

char const* KeepOddBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] & 0x55555555u;
}
)GLSL";

char const* KeepEvenBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = values[i] & 0xaaaaaaaau;
}
)GLSL";

char const* SwapAdjacentBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = ((v & 0x55555555u) << 1) | ((v & 0xaaaaaaaau) >> 1);
}
)GLSL";

char const* CompressOddBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i] & 0x55555555u;
  x = (x | (x >> 1)) & 0x33333333u;
  x = (x | (x >> 2)) & 0x0f0f0f0fu;
  x = (x | (x >> 4)) & 0x00ff00ffu;
  x = (x | (x >> 8)) & 0x0000ffffu;
  values[i] = x;
}
)GLSL";

char const* CompressEvenBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = (values[i] >> 1) & 0x55555555u;
  x = (x | (x >> 1)) & 0x33333333u;
  x = (x | (x >> 2)) & 0x0f0f0f0fu;
  x = (x | (x >> 4)) & 0x00ff00ffu;
  x = (x | (x >> 8)) & 0x0000ffffu;
  values[i] = x;
}
)GLSL";

char const* ExpandLow16ToOddShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i] & 0xffffu;
  x = (x | (x << 8)) & 0x00ff00ffu;
  x = (x | (x << 4)) & 0x0f0f0f0fu;
  x = (x | (x << 2)) & 0x33333333u;
  x = (x | (x << 1)) & 0x55555555u;
  values[i] = x;
}
)GLSL";

char const* ExpandLow16ToEvenShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i] & 0xffffu;
  x = (x | (x << 8)) & 0x00ff00ffu;
  x = (x | (x << 4)) & 0x0f0f0f0fu;
  x = (x | (x << 2)) & 0x33333333u;
  x = (x | (x << 1)) & 0x55555555u;
  values[i] = x << 1;
}
)GLSL";

char const* InterleaveHalvesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
uint expandOdd(uint x) {
  x &= 0xffffu;
  x = (x | (x << 8)) & 0x00ff00ffu;
  x = (x | (x << 4)) & 0x0f0f0f0fu;
  x = (x | (x << 2)) & 0x33333333u;
  x = (x | (x << 1)) & 0x55555555u;
  return x;
}
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (expandOdd(v >> 16) << 1) | expandOdd(v);
}
)GLSL";

char const* DeinterleaveHalvesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
uint compressOdd(uint x) {
  x &= 0x55555555u;
  x = (x | (x >> 1)) & 0x33333333u;
  x = (x | (x >> 2)) & 0x0f0f0f0fu;
  x = (x | (x >> 4)) & 0x00ff00ffu;
  x = (x | (x >> 8)) & 0x0000ffffu;
  return x;
}
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (compressOdd(v >> 1) << 16) | compressOdd(v);
}
)GLSL";

char const* NibbleXorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i];
  x ^= x >> 4;
  x ^= x >> 8;
  x ^= x >> 16;
  values[i] = x & 0xfu;
}
)GLSL";

char const* NibbleOrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i];
  x |= x >> 4;
  x |= x >> 8;
  x |= x >> 16;
  values[i] = x & 0xfu;
}
)GLSL";

char const* NibbleAndShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint m = (v & 0x0f0f0f0fu) & ((v >> 4) & 0x0f0f0f0fu);
  m &= m >> 8;
  m &= m >> 16;
  values[i] = m & 0xfu;
}
)GLSL";

char const* NibbleSumShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint x = (v & 0x0f0f0f0fu) + ((v >> 4) & 0x0f0f0f0fu);
  x = (x & 0xffu) + ((x >> 8) & 0xffu) + ((x >> 16) & 0xffu) + ((x >> 24) & 0xffu);
  values[i] = x;
}
)GLSL";

char const* NibbleMaxShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint m = v & 0xfu;
  m = max(m, (v >> 4) & 0xfu);
  m = max(m, (v >> 8) & 0xfu);
  m = max(m, (v >> 12) & 0xfu);
  m = max(m, (v >> 16) & 0xfu);
  m = max(m, (v >> 20) & 0xfu);
  m = max(m, (v >> 24) & 0xfu);
  m = max(m, (v >> 28) & 0xfu);
  values[i] = m;
}
)GLSL";

char const* NibbleMinShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint m = v & 0xfu;
  m = min(m, (v >> 4) & 0xfu);
  m = min(m, (v >> 8) & 0xfu);
  m = min(m, (v >> 12) & 0xfu);
  m = min(m, (v >> 16) & 0xfu);
  m = min(m, (v >> 20) & 0xfu);
  m = min(m, (v >> 24) & 0xfu);
  m = min(m, (v >> 28) & 0xfu);
  values[i] = m;
}
)GLSL";

char const* ExtractNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 7u) * 4u;
  values[i] = (values[i] >> shift) & 0xfu;
}
)GLSL";

char const* InsertNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 7u) * 4u;
  uint nib = (uParameter >> 8) & 0xfu;
  uint mask = ~(0xfu << shift);
  values[i] = (values[i] & mask) | (nib << shift);
}
)GLSL";

char const* BroadcastNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint n = values[i] & 0xfu;
  values[i] = n * 0x11111111u;
}
)GLSL";

char const* SwapAdjacentNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = ((v & 0x0f0f0f0fu) << 4) | ((v & 0xf0f0f0f0u) >> 4);
}
)GLSL";

char const* RolNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint r = (uParameter & 7u) * 4u;
  values[i] = (values[i] << r) | (values[i] >> ((32u - r) & 31u));
}
)GLSL";

char const* RorNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint r = (uParameter & 7u) * 4u;
  values[i] = (values[i] >> r) | (values[i] << ((32u - r) & 31u));
}
)GLSL";

char const* HasZeroNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  bool hasZero = ((v - 0x11111111u) & ~v & 0x88888888u) != 0u;
  values[i] = hasZero ? 0xffffffffu : 0u;
}
)GLSL";

char const* SextNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 7u) * 4u;
  uint n = (values[i] >> shift) & 0xfu;
  values[i] = (n & 0x8u) != 0u ? (n | 0xfffffff0u) : n;
}
)GLSL";

char const* CountZeroNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint count = 0u;
  for (uint shift = 0u; shift < 32u; shift += 4u) {
    if (((v >> shift) & 0xfu) == 0u)
      count += 1u;
  }
  values[i] = count;
}
)GLSL";

char const* PackLowNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & 0xfu) | (((v >> 8) & 0xfu) << 4) | (((v >> 16) & 0xfu) << 8)
      | (((v >> 24) & 0xfu) << 12);
}
)GLSL";

char const* PackHighNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = ((v >> 4) & 0xfu) | (((v >> 12) & 0xfu) << 4) | (((v >> 20) & 0xfu) << 8)
      | (((v >> 28) & 0xfu) << 12);
}
)GLSL";

char const* ExpandLowNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = values[i] & 0xffffu;
  values[i] = (p & 0xfu) | (((p >> 4) & 0xfu) << 8) | (((p >> 8) & 0xfu) << 16)
      | (((p >> 12) & 0xfu) << 24);
}
)GLSL";

char const* ExpandHighNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = values[i] & 0xffffu;
  values[i] = ((p & 0xfu) << 4) | (((p >> 4) & 0xfu) << 12) | (((p >> 8) & 0xfu) << 20)
      | (((p >> 12) & 0xfu) << 28);
}
)GLSL";

char const* ReplaceNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint from = uParameter & 0xfu;
  uint to = (uParameter >> 8) & 0xfu;
  uint v = values[i];
  uint result = 0u;
  for (uint n = 0u; n < 8u; ++n) {
    uint shift = n * 4u;
    uint nib = (v >> shift) & 0xfu;
    result |= (nib == from ? to : nib) << shift;
  }
  values[i] = result;
}
)GLSL";

char const* MaskNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint select = uParameter & 0xffu;
  uint v = values[i];
  uint result = 0u;
  for (uint n = 0u; n < 8u; ++n) {
    if ((select & (1u << n)) != 0u) {
      uint shift = n * 4u;
      result |= v & (0xfu << shift);
    }
  }
  values[i] = result;
}
)GLSL";

char const* AllNibblesEqualShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint first = v & 0xfu;
  bool equal = true;
  for (uint shift = 4u; shift < 32u; shift += 4u) {
    if (((v >> shift) & 0xfu) != first) {
      equal = false;
      break;
    }
  }
  values[i] = equal ? 0xffffffffu : 0u;
}
)GLSL";

char const* NibbleRangeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xfu;
  uint hi = lo;
  for (uint shift = 4u; shift < 32u; shift += 4u) {
    uint n = (v >> shift) & 0xfu;
    lo = min(lo, n);
    hi = max(hi, n);
  }
  values[i] = hi - lo;
}
)GLSL";

char const* BroadcastNibbleAtShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 7u) * 4u;
  uint n = (values[i] >> shift) & 0xfu;
  values[i] = n * 0x11111111u;
}
)GLSL";

char const* HalfSumShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & 0xffffu) + (v >> 16);
}
)GLSL";

char const* HalfMaxShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = max(lo, hi);
}
)GLSL";

char const* HalfMinShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = min(lo, hi);
}
)GLSL";

char const* HalfXorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & 0xffffu) ^ (v >> 16);
}
)GLSL";

char const* HalfOrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & 0xffffu) | (v >> 16);
}
)GLSL";

char const* HalfAndShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  values[i] = (v & 0xffffu) & (v >> 16);
}
)GLSL";

char const* BroadcastHalfShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo | (lo << 16);
}
)GLSL";

char const* HalfEqShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo == hi) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfRangeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = lo > hi ? (lo - hi) : (hi - lo);
}
)GLSL";

char const* HalfLtShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo < hi) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfGtShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo > hi) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfNeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo != hi) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfLeuShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo <= hi) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfGeuShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo >= hi) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfAvgShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo + hi) >> 1;
}
)GLSL";

char const* BroadcastHighHalfShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint hi = values[i] >> 16;
  values[i] = hi | (hi << 16);
}
)GLSL";

char const* HalfSubShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = lo - hi;
}
)GLSL";

char const* HalfMulShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = lo * hi;
}
)GLSL";

char const* HalfSatAddShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  uint sum = lo + hi;
  values[i] = sum > 0xffffu ? 0xffffu : sum;
}
)GLSL";

char const* HalfSatSubShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = lo > hi ? (lo - hi) : 0u;
}
)GLSL";

char const* HalfMulHiShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (lo * hi) >> 16;
}
)GLSL";

char const* HalfDivShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (hi == 0u) ? 0u : (lo / hi);
}
)GLSL";

char const* HalfModShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (hi == 0u) ? 0u : (lo % hi);
}
)GLSL";

char const* HalfCeilDivShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (hi == 0u) ? 0u : ((lo + hi - 1u) / hi);
}
)GLSL";

char const* HalfIsDivisibleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = (hi != 0u && (lo % hi) == 0u) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfGcdShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint a = values[i] & 0xffffu;
  uint b = values[i] >> 16;
  while (b != 0u) {
    uint t = a % b;
    a = b;
    b = t;
  }
  values[i] = a;
}
)GLSL";

char const* HalfSelectShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i];
  uint lo = v & 0xffffu;
  uint hi = v >> 16;
  values[i] = ((uParameter & 1u) != 0u) ? hi : lo;
}
)GLSL";

char const* HalfLcmShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint a = values[i] & 0xffffu;
  uint b = values[i] >> 16;
  if (a == 0u || b == 0u) {
    values[i] = 0u;
    return;
  }
  uint x = a;
  uint y = b;
  while (y != 0u) {
    uint t = x % y;
    x = y;
    y = t;
  }
  values[i] = (a / x) * b;
}
)GLSL";

char const* HalfCoprimeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint a = values[i] & 0xffffu;
  uint b = values[i] >> 16;
  while (b != 0u) {
    uint t = a % b;
    a = b;
    b = t;
  }
  values[i] = (a == 1u) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfAlignUpShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint hi = values[i] >> 16;
  values[i] = (hi == 0u) ? lo : ((lo + hi - 1u) / hi) * hi;
}
)GLSL";

char const* HalfAlignDownShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint hi = values[i] >> 16;
  values[i] = (hi == 0u) ? lo : (lo / hi) * hi;
}
)GLSL";

char const* HalfRotlShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint rot = (values[i] >> 16) & 15u;
  values[i] = ((lo << rot) | (lo >> ((16u - rot) & 15u))) & 0xffffu;
}
)GLSL";

char const* HalfRotrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint rot = (values[i] >> 16) & 15u;
  values[i] = ((lo >> rot) | (lo << ((16u - rot) & 15u))) & 0xffffu;
}
)GLSL";

char const* HalfPopcountShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = bitCount(values[i] & 0xffffu);
}
)GLSL";

char const* HalfClzShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo == 0u ? 16u : (15u - uint(findMSB(lo)));
}
)GLSL";

char const* HalfCtzShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo == 0u ? 16u : uint(findLSB(lo));
}
)GLSL";

char const* HalfParityShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = bitCount(values[i] & 0xffffu) & 1u;
}
)GLSL";

char const* HalfBitReverseShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = bitfieldReverse(values[i] & 0xffffu) >> 16;
}
)GLSL";

char const* HalfBswapShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = ((lo & 0xffu) << 8) | ((lo >> 8) & 0xffu);
}
)GLSL";

char const* HalfNotShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (~values[i]) & 0xffffu;
}
)GLSL";

char const* HalfNegShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (0u - (values[i] & 0xffffu)) & 0xffffu;
}
)GLSL";

char const* HalfAbsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = (lo & 0x8000u) != 0u ? ((0u - lo) & 0xffffu) : lo;
}
)GLSL";

char const* HalfSignMaskShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (values[i] & 0x8000u) != 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfIsZeroShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (values[i] & 0xffffu) == 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfIsNonzeroShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (values[i] & 0xffffu) != 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfCloShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint ones = (~values[i]) & 0xffffu;
  values[i] = ones == 0u ? 16u : (15u - uint(findMSB(ones)));
}
)GLSL";

char const* HalfCtoShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint ones = (~values[i]) & 0xffffu;
  values[i] = ones == 0u ? 16u : uint(findLSB(ones));
}
)GLSL";

char const* HalfIsPow2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = (lo != 0u && (lo & (lo - 1u)) == 0u) ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfIlog2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo == 0u ? 0u : uint(findMSB(lo));
}
)GLSL";

char const* HalfNextPow2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  if (lo == 0u) {
    values[i] = 0u;
    return;
  }
  uint v = lo - 1u;
  v |= v >> 1;
  v |= v >> 2;
  v |= v >> 4;
  v |= v >> 8;
  values[i] = (v + 1u) & 0xffffu;
}
)GLSL";

char const* HalfMaskLowShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bits = uParameter > 16u ? 16u : uParameter;
  uint mask = bits == 16u ? 0xffffu : (bits == 0u ? 0u : ((1u << bits) - 1u));
  values[i] = (values[i] & 0xffffu) & mask;
}
)GLSL";

char const* HalfMaskHighShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bits = uParameter > 16u ? 16u : uParameter;
  uint mask = bits == 0u ? 0u : (bits == 16u ? 0xffffu : ((0xffffu << (16u - bits)) & 0xffffu));
  values[i] = (values[i] & 0xffffu) & mask;
}
)GLSL";

char const* HalfBitTestShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 15u;
  values[i] = (((values[i] & 0xffffu) >> bit) & 1u) != 0u ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfIsolateLsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo & uint(-int(lo));
}
)GLSL";

char const* HalfIsolateMsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo == 0u ? 0u : (1u << uint(findMSB(lo)));
}
)GLSL";

char const* HalfClearLsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo & (lo - 1u);
}
)GLSL";

char const* HalfLsbMaskShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = ((lo - 1u) & 0xffffu) ^ lo;
}
)GLSL";

char const* HalfGrayEncodeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo ^ (lo >> 1);
}
)GLSL";

char const* HalfGrayDecodeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i] & 0xffffu;
  v ^= v >> 1;
  v ^= v >> 2;
  v ^= v >> 4;
  v ^= v >> 8;
  values[i] = v & 0xffffu;
}
)GLSL";

char const* HalfSmearLsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = lo | ((lo - 1u) & 0xffffu);
}
)GLSL";

char const* HalfClearMsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  if (lo == 0u) {
    values[i] = 0u;
    return;
  }
  values[i] = lo ^ (1u << findMSB(lo));
}
)GLSL";

char const* HalfSmearMsbShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint v = values[i] & 0xffffu;
  v |= v >> 1;
  v |= v >> 2;
  v |= v >> 4;
  v |= v >> 8;
  values[i] = v & 0xffffu;
}
)GLSL";

char const* HalfKeepOddBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (values[i] & 0xffffu) & 0x5555u;
}
)GLSL";

char const* HalfKeepEvenBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  values[i] = (values[i] & 0xffffu) & 0xaaaau;
}
)GLSL";

char const* HalfSwapAdjacentBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = (((lo & 0x5555u) << 1) | ((lo & 0xaaaau) >> 1)) & 0xffffu;
}
)GLSL";

char const* HalfCompressOddBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = (values[i] & 0xffffu) & 0x5555u;
  x = (x | (x >> 1)) & 0x3333u;
  x = (x | (x >> 2)) & 0x0f0fu;
  x = (x | (x >> 4)) & 0x00ffu;
  values[i] = x;
}
)GLSL";

char const* HalfCompressEvenBitsShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = ((values[i] & 0xffffu) >> 1) & 0x5555u;
  x = (x | (x >> 1)) & 0x3333u;
  x = (x | (x >> 2)) & 0x0f0fu;
  x = (x | (x >> 4)) & 0x00ffu;
  values[i] = x;
}
)GLSL";

char const* HalfExpandLow8ToOddShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i] & 0xffu;
  x = (x | (x << 4)) & 0x0f0fu;
  x = (x | (x << 2)) & 0x3333u;
  x = (x | (x << 1)) & 0x5555u;
  values[i] = x;
}
)GLSL";

char const* HalfExpandLow8ToEvenShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i] & 0xffu;
  x = (x | (x << 4)) & 0x0f0fu;
  x = (x | (x << 2)) & 0x3333u;
  x = (x | (x << 1)) & 0x5555u;
  values[i] = (x << 1) & 0xffffu;
}
)GLSL";

char const* HalfInterleaveBytesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
uint expandOdd8(uint x) {
  x &= 0xffu;
  x = (x | (x << 4)) & 0x0f0fu;
  x = (x | (x << 2)) & 0x3333u;
  x = (x | (x << 1)) & 0x5555u;
  return x;
}
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = ((expandOdd8(lo >> 8) << 1) | expandOdd8(lo)) & 0xffffu;
}
)GLSL";

char const* HalfDeinterleaveBytesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
uint compressOdd16(uint x) {
  x &= 0x5555u;
  x = (x | (x >> 1)) & 0x3333u;
  x = (x | (x >> 2)) & 0x0f0fu;
  x = (x | (x >> 4)) & 0x00ffu;
  return x;
}
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = ((compressOdd16(lo >> 1) << 8) | compressOdd16(lo)) & 0xffffu;
}
)GLSL";

char const* HalfSwapBytesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = (((lo & 0xffu) << 8) | ((lo >> 8) & 0xffu)) & 0xffffu;
}
)GLSL";

char const* HalfNibbleXorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i] & 0xffffu;
  x ^= x >> 4;
  x ^= x >> 8;
  values[i] = x & 0xfu;
}
)GLSL";

char const* HalfNibbleOrShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint x = values[i] & 0xffffu;
  x |= x >> 4;
  x |= x >> 8;
  values[i] = x & 0xfu;
}
)GLSL";

char const* HalfNibbleAndShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint even = lo & 0x0f0fu;
  uint odd = (lo >> 4) & 0x0f0fu;
  uint m = even & odd;
  m &= m >> 8;
  values[i] = m & 0xfu;
}
)GLSL";

char const* HalfNibbleSumShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint x = (lo & 0x0f0fu) + ((lo >> 4) & 0x0f0fu);
  x = (x & 0xffu) + ((x >> 8) & 0xffu);
  values[i] = x;
}
)GLSL";

char const* HalfNibbleMaxShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint m = lo & 0xfu;
  m = max(m, (lo >> 4) & 0xfu);
  m = max(m, (lo >> 8) & 0xfu);
  m = max(m, (lo >> 12) & 0xfu);
  values[i] = m;
}
)GLSL";

char const* HalfNibbleMinShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint m = lo & 0xfu;
  m = min(m, (lo >> 4) & 0xfu);
  m = min(m, (lo >> 8) & 0xfu);
  m = min(m, (lo >> 12) & 0xfu);
  values[i] = m;
}
)GLSL";

char const* HalfSwapAdjacentNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  values[i] = (((lo & 0x0f0fu) << 4) | ((lo & 0xf0f0u) >> 4)) & 0xffffu;
}
)GLSL";

char const* HalfRolNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint rot = (uParameter & 3u) * 4u;
  if (rot == 0u)
    values[i] = lo;
  else
    values[i] = ((lo << rot) | (lo >> (16u - rot))) & 0xffffu;
}
)GLSL";

char const* HalfRorNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint rot = (uParameter & 3u) * 4u;
  if (rot == 0u)
    values[i] = lo;
  else
    values[i] = ((lo >> rot) | (lo << (16u - rot))) & 0xffffu;
}
)GLSL";

char const* HalfHasZeroNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  bool hasZero = ((lo - 0x1111u) & ~lo & 0x8888u) != 0u;
  values[i] = hasZero ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfCountZeroNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint count = 0u;
  for (uint shift = 0u; shift < 16u; shift += 4u) {
    if (((lo >> shift) & 0xfu) == 0u)
      ++count;
  }
  values[i] = count;
}
)GLSL";

char const* HalfBroadcastNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint n = values[i] & 0xfu;
  values[i] = (n * 0x1111u) & 0xffffu;
}
)GLSL";

char const* HalfSextNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 3u) * 4u;
  uint n = ((values[i] & 0xffffu) >> shift) & 0xfu;
  values[i] = ((n & 0x8u) != 0u) ? (n | 0xfffffff0u) : n;
}
)GLSL";

char const* HalfExtractNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 3u) * 4u;
  values[i] = ((values[i] & 0xffffu) >> shift) & 0xfu;
}
)GLSL";

char const* HalfInsertNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 3u) * 4u;
  uint nib = (uParameter >> 8) & 0xfu;
  uint mask = ~(0xfu << shift) & 0xffffu;
  uint lo = values[i] & 0xffffu;
  values[i] = (lo & mask) | (nib << shift);
}
)GLSL";

char const* HalfAllNibblesEqualShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint first = lo & 0xfu;
  bool equal = true;
  for (uint shift = 4u; shift < 16u; shift += 4u) {
    if (((lo >> shift) & 0xfu) != first) {
      equal = false;
      break;
    }
  }
  values[i] = equal ? 0xffffffffu : 0u;
}
)GLSL";

char const* HalfNibbleRangeShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo16 = values[i] & 0xffffu;
  uint lo = lo16 & 0xfu;
  uint hi = lo;
  for (uint shift = 4u; shift < 16u; shift += 4u) {
    uint n = (lo16 >> shift) & 0xfu;
    lo = min(lo, n);
    hi = max(hi, n);
  }
  values[i] = hi - lo;
}
)GLSL";

char const* HalfMaskNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint select = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    if ((select & (1u << n)) != 0u) {
      uint shift = n * 4u;
      result |= lo & (0xfu << shift);
    }
  }
  values[i] = result;
}
)GLSL";

char const* HalfBroadcastNibbleAtShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = (uParameter & 3u) * 4u;
  uint n = ((values[i] & 0xffffu) >> shift) & 0xfu;
  values[i] = (n * 0x1111u) & 0xffffu;
}
)GLSL";

char const* HalfReplaceNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint from = uParameter & 0xfu;
  uint to = (uParameter >> 8) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint shift = n * 4u;
    uint nib = (lo >> shift) & 0xfu;
    result |= (nib == from ? to : nib) << shift;
  }
  values[i] = result;
}
)GLSL";

char const* HalfReverseNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n)
    result |= ((lo >> (n * 4u)) & 0xfu) << ((3u - n) * 4u);
  values[i] = result;
}
)GLSL";

char const* HalfWidenNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n)
    result |= ((lo >> (n * 4u)) & 0xfu) << (n * 8u);
  values[i] = result;
}
)GLSL";

char const* HalfDupNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= nib << (n * 8u);
    result |= nib << (n * 8u + 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfFoldAdjacentNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint a = (lo & 0xfu) ^ ((lo >> 4) & 0xfu);
  uint b = ((lo >> 8) & 0xfu) ^ ((lo >> 12) & 0xfu);
  values[i] = a | (b << 4);
}
)GLSL";

char const* HalfCountNonzeroNibblesShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint count = 0u;
  for (uint shift = 0u; shift < 16u; shift += 4u) {
    if (((lo >> shift) & 0xfu) != 0u)
      ++count;
  }
  values[i] = count;
}
)GLSL";

char const* HalfAddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint add = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (((lo >> (n * 4u)) & 0xfu) + add) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatAddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint add = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) + add;
    if (nib > 0xfu)
      nib = 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSubNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint sub = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (((lo >> (n * 4u)) & 0xfu) - sub) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatSubNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint sub = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib > sub) ? (nib - sub) : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMulNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mul = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (((lo >> (n * 4u)) & 0xfu) * mul) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatMulNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mul = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) * mul;
    if (nib > 0xfu)
      nib = 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfDivNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint div = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (div == 0u) ? 0u : (nib / div);
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfModNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint modv = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (modv == 0u) ? 0u : (nib % modv);
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMinNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bound = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if (nib > bound)
      nib = bound;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMaxNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bound = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if (nib < bound)
      nib = bound;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfClampNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint loBound = uParameter & 0xfu;
  uint hiBound = (uParameter >> 8u) & 0xfu;
  if (loBound > hiBound) {
    uint tmp = loBound;
    loBound = hiBound;
    hiBound = tmp;
  }
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if (nib < loBound)
      nib = loBound;
    if (nib > hiBound)
      nib = hiBound;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAndNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) & mask;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfOrNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) | mask;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfXorNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) ^ mask;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfShlNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (((lo >> (n * 4u)) & 0xfu) << shift) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfShrNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint shift = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) >> shift;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRolNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint rot = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if (rot != 0u)
      nib = ((nib << rot) | (nib >> (4u - rot))) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRorNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint rot = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if (rot != 0u)
      nib = ((nib >> rot) | (nib << (4u - rot))) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNotNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (~((lo >> (n * 4u)) & 0xfu)) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNegNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (0u - ((lo >> (n * 4u)) & 0xfu)) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAbsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if ((nib & 0x8u) != 0u)
      nib = (0u - nib) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSignMaskNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = ((nib & 0x8u) != 0u) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsZeroNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib == 0u) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsNonzeroNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib != 0u) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfEqNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib == target) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib != target) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLtNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib < target) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib <= target) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGtNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib > target) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib >= target) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBetweenNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint loBound = uParameter & 0xfu;
  uint hiBound = (uParameter >> 8u) & 0xfu;
  if (loBound > hiBound) {
    uint tmp = loBound;
    loBound = hiBound;
    hiBound = tmp;
  }
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib >= loBound && nib <= hiBound) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfOutsideNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint loBound = uParameter & 0xfu;
  uint hiBound = (uParameter >> 8u) & 0xfu;
  if (loBound > hiBound) {
    uint tmp = loBound;
    loBound = hiBound;
    hiBound = tmp;
  }
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib < loBound || nib > hiBound) ? 0xfu : 0u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopcountNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint pc = 0u;
    uint tmp = nib;
    while (tmp != 0u) {
      pc += tmp & 1u;
      tmp >>= 1u;
    }
    result |= pc << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfParityNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint pc = 0u;
    uint tmp = nib;
    while (tmp != 0u) {
      pc ^= tmp & 1u;
      tmp >>= 1u;
    }
    result |= pc << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfReverseBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint rev = ((nib & 1u) << 3) | ((nib & 2u) << 1) | ((nib & 4u) >> 1) | ((nib & 8u) >> 3);
    result |= rev << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsolateLsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = nib & ((~nib + 1u) & 0xfu);
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfClearLsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = nib & ((nib - 1u) & 0xfu);
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSmearLsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib | ((nib - 1u) & 0xfu)) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsolateMsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if (nib != 0u) {
      uint bit = 8u;
      while ((nib & bit) == 0u)
        bit >>= 1u;
      nib = bit;
    }
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfClearMsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    if (nib != 0u) {
      uint bit = 8u;
      while ((nib & bit) == 0u)
        bit >>= 1u;
      nib ^= bit;
    }
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSmearMsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib |= nib >> 1u;
    nib |= nib >> 2u;
    nib &= 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLsbMaskNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib ^ ((nib - 1u) & 0xfu)) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfKeepOddBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) & 0x5u;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfKeepEvenBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = ((lo >> (n * 4u)) & 0xfu) & 0xau;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSwapAdjacentBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (((nib & 0x5u) << 1) | ((nib & 0xau) >> 1)) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGrayEncodeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib = (nib ^ (nib >> 1u)) & 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGrayDecodeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    nib ^= nib >> 1u;
    nib ^= nib >> 2u;
    nib &= 0xfu;
    result |= nib << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfClzNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint z = 0u;
    if (nib == 0u)
      z = 4u;
    else {
      uint bit = 8u;
      while ((nib & bit) == 0u) {
        z += 1u;
        bit >>= 1u;
      }
    }
    result |= z << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfCtzNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint z = 0u;
    if (nib == 0u)
      z = 4u;
    else {
      while ((nib & 1u) == 0u) {
        z += 1u;
        nib >>= 1u;
      }
    }
    result |= z << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfCloNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint ones = 0u;
    if (nib == 0xfu)
      ones = 4u;
    else {
      uint bit = 8u;
      while ((nib & bit) != 0u) {
        ones += 1u;
        bit >>= 1u;
      }
    }
    result |= ones << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfCtoNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint ones = 0u;
    if (nib == 0xfu)
      ones = 4u;
    else {
      while ((nib & 1u) != 0u) {
        ones += 1u;
        nib >>= 1u;
      }
    }
    result |= ones << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBitLengthNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint len = 0u;
    if (nib != 0u) {
      uint bit = 8u;
      len = 4u;
      while ((nib & bit) == 0u) {
        len -= 1u;
        bit >>= 1u;
      }
    }
    result |= len << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsPowerOfTwoNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint flag = (nib != 0u && (nib & (nib - 1u)) == 0u) ? 1u : 0u;
    result |= flag << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNextPow2NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (nib != 0u) {
      if ((nib & (nib - 1u)) == 0u)
        outN = nib;
      else {
        uint v = nib - 1u;
        v |= v >> 1u;
        v |= v >> 2u;
        outN = (v + 1u) & 0xfu;
        if (outN == 0u)
          outN = 0xfu;
      }
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPrevPow2NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (nib != 0u) {
      uint bit = 8u;
      while ((nib & bit) == 0u)
        bit >>= 1u;
      outN = bit;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBroadcastLsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib & 1u) != 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBroadcastMsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib & 8u) != 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfParityFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint parity = ((nib >> 0u) ^ (nib >> 1u) ^ (nib >> 2u) ^ (nib >> 3u)) & 1u;
    uint outN = (parity != 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRotl1NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib << 1u) | (nib >> 3u)) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRotr1NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib >> 1u) | (nib << 3u)) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNegateNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= ((~nib) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIncWrapNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= ((nib + 1u) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfDecWrapNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= ((nib - 1u) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNandNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= ((~(nib & mask)) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNorNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= ((~(nib | mask)) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfXnorNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= ((~(nib ^ mask)) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMajNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint maj = (a & b) | (a & cbits) | (b & cbits);
    result |= (maj & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMuxNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint sel = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a & ~sel) | (b & sel);
    result |= (outN & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfImpliesNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    result |= (((~nib) | mask) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNeqFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib != target) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAbsDiffNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint diff = (nib >= p) ? (nib - p) : (p - nib);
    result |= (diff & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfEqFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib == target) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfOddFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib & 1u) != 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfEvenFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib & 1u) != 0u) ? 0u : 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLtFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint thr = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib < thr) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLeFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint thr = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib <= thr) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGtFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint thr = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib > thr) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGeFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint thr = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib >= thr) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatIncNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib >= 0xfu) ? 0xfu : (nib + 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatDecNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib == 0u) ? 0u : (nib - 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRotl2NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib << 2u) | (nib >> 2u)) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRotl3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((nib << 3u) | (nib >> 1u)) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAvgNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint add = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint nib = (lo >> (n * 4u)) & 0xfu;
    uint outN = (nib + add) >> 1u;
    result |= (outN & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMidNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint mn = a < b ? a : b;
    mn = mn < cbits ? mn : cbits;
    uint mx = a > b ? a : b;
    mx = mx > cbits ? mx : cbits;
    uint mid = a + b + cbits - mn - mx;
    result |= (mid & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMin3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a < b ? a : b;
    outN = outN < cbits ? outN : cbits;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMax3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a > b ? a : b;
    outN = outN > cbits ? outN : cbits;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRange3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint mn = a < b ? a : b;
    mn = mn < cbits ? mn : cbits;
    uint mx = a > b ? a : b;
    mx = mx > cbits ? mx : cbits;
    result |= ((mx - mn) & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSum3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a + b + cbits) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatSum3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint sum = a + b + cbits;
    uint outN = sum > 0xfu ? 0xfu : sum;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAvg3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a + b + cbits) / 3u;
    result |= (outN & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfXor3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a ^ b ^ cbits) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMulAddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * b + cbits) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatMulAddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint sum = a * b + cbits;
    uint outN = sum > 0xfu ? 0xfu : sum;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMulSubNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * b - cbits) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfEqual3FillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a == b && b == cbits) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNeq3FillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a == b && b == cbits) ? 0u : 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAnyEqFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a == b || a == cbits || b == cbits) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAllDistinctFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint b = uParameter & 0xfu;
  uint cbits = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a != b && a != cbits && b != cbits) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBlendNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint w = uParameter & 0xfu;
  uint p = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * (15u - w) + p * w) / 15u;
    result |= (outN & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfWeightedAddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint w = uParameter & 0xfu;
  uint p = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * w + p * (15u - w)) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBitMergeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint m = uParameter & 0xfu;
  uint p = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a & (~m & 0xfu)) | (p & m);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatWeightedAddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint w = uParameter & 0xfu;
  uint p = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint sum = a * w + p * (15u - w);
    uint outN = sum > 0xfu ? 0xfu : sum;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMaskSelectNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint m = uParameter & 0xfu;
  uint p = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a & m) != 0u ? p : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIfEqPickNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint eq = uParameter & 0xfu;
  uint pick = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a == eq) ? pick : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIfNePickNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint ne = uParameter & 0xfu;
  uint pick = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a != ne) ? pick : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfThresholdPickNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint thr = uParameter & 0xfu;
  uint pick = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a >= thr) ? pick : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfModMulNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mul = uParameter & 0xfu;
  uint mod = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = mod != 0u ? ((a * mul) % mod) : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfModAddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint add = uParameter & 0xfu;
  uint mod = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = mod != 0u ? ((a + add) % mod) : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfModSubNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint sub = uParameter & 0xfu;
  uint mod = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (mod != 0u) {
      uint s = sub % mod;
      outN = (a + mod - s) % mod;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfCeilDivNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint d = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = d != 0u ? ((a + d - 1u) / d) : 0u;
    result |= (outN & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfFloorDivNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint d = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = d != 0u ? (a / d) : 0u;
    result |= (outN & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRoundDivNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint d = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = d != 0u ? ((a + d / 2u) / d) : 0u;
    result |= (outN & 0xfu) << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRemNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint d = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = d != 0u ? (a % d) : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfShlWrapNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a << k) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfShrWrapNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a >> k;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfFunnelShiftNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint p = (uParameter >> 4u) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = k != 0u ? (((a << k) | (p >> (4u - k))) & 0xfu) : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRotlWrapNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = k != 0u ? (((a << k) | (a >> (4u - k))) & 0xfu) : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRotrWrapNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = k != 0u ? (((a >> k) | (a << (4u - k))) & 0xfu) : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBitPairSwapNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & 0xcu) >> 2u) | ((a & 0x3u) << 2u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNibbleMirrorShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & 1u) << 3u) | ((a & 2u) << 1u) | ((a & 4u) >> 1u) | ((a & 8u) >> 3u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfXorShiftNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a ^ (a << k)) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAddCarryFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint add = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a + add > 0xfu) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSubBorrowFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint sub = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a < sub) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMulOverflowFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mul = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * mul > 0xfu) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfInterleaveLowNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    for (uint b = 0u; b < 2u; ++b) {
      if ((a & (1u << b)) != 0u)
        outN |= 1u << (2u * b + 1u);
      if ((p & (1u << b)) != 0u)
        outN |= 1u << (2u * b);
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfDeinterleaveEvenNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a >> 0u) & 1u) | (((a >> 2u) & 1u) << 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfDeinterleaveOddNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a >> 1u) & 1u) | (((a >> 3u) & 1u) << 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBitDepositNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint src = a;
    uint outN = 0u;
    for (uint b = 0u; b < 4u; ++b) {
      if ((mask & (1u << b)) != 0u) {
        if ((src & 1u) != 0u)
          outN |= 1u << b;
        src >>= 1u;
      }
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBitExtractNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint mask = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    uint bit = 0u;
    for (uint b = 0u; b < 4u; ++b) {
      if ((mask & (1u << b)) != 0u) {
        if ((a & (1u << b)) != 0u)
          outN |= 1u << bit;
        bit += 1u;
      }
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfReversePairsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & 0xau) >> 1u) | ((a & 0x5u) << 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatShlNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint shifted = a << k;
    uint outN = shifted > 0xfu ? 0xfu : shifted;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRoundShrNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a;
    if (k != 0u)
      outN = (a + (1u << (k - 1u))) >> k;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMinParamNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lim = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a < lim ? a : lim;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAvgTruncNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a + p) >> 1u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMaxParamNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a > p ? a : p;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAbsDiffParamNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a > p ? a - p : p - a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMulHiNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * p) >> 4u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSquareNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * a) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsOneFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a == 1u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfRevBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    for (uint b = 0u; b < 4u; ++b) {
      if ((a & (1u << b)) != 0u)
        outN |= 1u << (3u - b);
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfCubeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * a * a) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatSquareNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint sq = a * a;
    uint outN = sq > 0xfu ? 0xfu : sq;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfOnesCompNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a ^ 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfTwosCompNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (0u - a) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIncNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a + 1u) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfToggleBitNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a ^ (1u << bit);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfDecNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a - 1u) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSetBitNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a | (1u << bit);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfClearBitNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a & ~(1u << bit);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfTestBitNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & (1u << bit)) != 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfExtractBitNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a >> bit) & 1u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfKeepLowBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint width = (uParameter & 3u) + 1u;
  uint mask = (1u << width) - 1u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a & mask;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAndNotNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint notP = (~(uParameter & 0xfu)) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a & notP;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfOrNotNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint notP = (~(uParameter & 0xfu)) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a | notP) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfXorNotNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint notP = (~(uParameter & 0xfu)) & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a ^ notP;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfKeepHighBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint width = (uParameter & 3u) + 1u;
  uint shift = 4u - width;
  uint mask = ((1u << width) - 1u) << shift;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a & mask;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfScatterLsbNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a & 1u) << bit;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfInsertBitNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint bit = uParameter & 3u;
  uint bitVal = (uParameter >> 2u) & 1u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a & ~(1u << bit)) | (bitVal << bit);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAvgRoundNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a + p + 1u) >> 1u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMulLoNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * p) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAddSatParamNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint sum = a + p;
    uint outN = sum > 0xfu ? 0xfu : sum;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSubSatParamNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a > p ? a - p : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNextMultipleNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint m = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a;
    if (m != 0u) {
      outN = ((a + m - 1u) / m) * m;
      if (outN > 0xfu)
        outN = 0xfu;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPrevMultipleNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint m = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a;
    if (m != 0u)
      outN = (a / m) * m;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMulSatNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint prod = a * p;
    uint outN = prod > 0xfu ? 0xfu : prod;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfStepNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a >= p ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGateNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a >= p ? a : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPassLtNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a < p ? a : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPassGtNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a > p ? a : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfStepLtNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a < p ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPassLeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a <= p ? a : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfStepGtNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a > p ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfStepLeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a <= p ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPassEqNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a == p ? a : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPassNeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a != p ? a : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfStepNeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a != p ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfStepEqNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a == p ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMirrorNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (p - a) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSatMirrorNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a <= p ? (p - a) : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfScale15NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a * p) / 15u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfInvScale15NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (p != 0u) {
      uint q = (a * 15u) / p;
      outN = q > 0xfu ? 0xfu : q;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSquareDiffNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint d = a > p ? a - p : p - a;
    uint outN = (d * d) & 0xfu;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSameSignNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & 8u) == (p & 8u)) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfDiffSignNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & 8u) != (p & 8u)) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfParityMatchNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aParity = ((a >> 0) & 1u) ^ ((a >> 1) & 1u) ^ ((a >> 2) & 1u) ^ ((a >> 3) & 1u);
    uint outN = (aParity == (p & 1u)) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSignCopyNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (a & 7u) | (p & 8u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMagnitudeNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a & 7u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNegIfSignNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (p & 8u) != 0u ? ((0u - a) & 0xfu) : a;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsqrtNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    while ((outN + 1u) * (outN + 1u) <= a)
      outN = outN + 1u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPow2FillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 1u << (a & 3u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLog2FloorNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (a != 0u) {
      while ((1u << (outN + 1u)) <= a)
        outN = outN + 1u;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfCeilPow2NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (a != 0u) {
      outN = 1u;
      while (outN < a) {
        if (outN >= 8u) {
          outN = 0xfu;
          break;
        }
        outN = outN << 1u;
      }
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfFloorPow2NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (a != 0u) {
      outN = 1u;
      while ((outN << 1u) <= a)
        outN = outN << 1u;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfToggleLowNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a ^ 1u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAsrNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint k = uParameter & 3u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a;
    for (uint s = 0u; s < k; ++s) {
      uint sign = outN & 8u;
      outN = (outN >> 1u) | sign;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMod3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a % 3u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMod5NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = a % 5u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGcdNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint x = a;
    uint y = p;
    while (y != 0u) {
      uint t = x % y;
      x = y;
      y = t;
    }
    result |= x << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLcmNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = 0u;
    if (a != 0u && p != 0u) {
      uint x = a;
      uint y = p;
      while (y != 0u) {
        uint t = x % y;
        x = y;
        y = t;
      }
      uint l = (a * p) / x;
      outN = l > 0xfu ? 0xfu : l;
    }
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfCoprimeFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint x = a;
    uint y = p;
    while (y != 0u) {
      uint t = x % y;
      x = y;
      y = t;
    }
    uint outN = (x == 1u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIsDivisibleNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = (p != 0u && (a % p) == 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfShareNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint x = a;
    uint y = p;
    while (y != 0u) {
      uint t = x % y;
      x = y;
      y = t;
    }
    uint outN = (x == 0u) ? 0u : (a / x);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfReduceNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint x = a;
    uint y = p;
    while (y != 0u) {
      uint t = x % y;
      x = y;
      y = t;
    }
    uint outN = (x == 0u) ? 0u : (p / x);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfBitAndFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & p) != 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSubsetMaskNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & ~p) == 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfSupersetMaskNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((p & ~a) == 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfHammingNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint x = a ^ p;
    uint outN = ((x >> 0) & 1u) + ((x >> 1) & 1u) + ((x >> 2) & 1u) + ((x >> 3) & 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfIntersectPopNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint x = a & p;
    uint outN = ((x >> 0) & 1u) + ((x >> 1) & 1u) + ((x >> 2) & 1u) + ((x >> 3) & 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfUnionPopNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint x = a | p;
    uint outN = ((x >> 0) & 1u) + ((x >> 1) & 1u) + ((x >> 2) & 1u) + ((x >> 3) & 1u);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfDisjointFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint outN = ((a & p) == 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfEqualPopNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop == pPop) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGtPopNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop > pPop) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLtPopNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop < pPop) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfGePopNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop >= pPop) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfLePopNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop <= pPop) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfAvgBitsNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop + pPop) / 2u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMaxPopPickNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop >= pPop) ? a : p;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMinPopPickNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop <= pPop) ? a : p;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopDeltaNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop > pPop) ? (aPop - pPop) : (pPop - aPop);
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopSumNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = aPop + pPop;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopParityFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = ((aPop & 1u) == (pPop & 1u)) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopSubSatNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop > pPop) ? (aPop - pPop) : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopMulNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = aPop * pPop;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfEvenPopFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = ((aPop & 1u) == 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfNePopFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop != pPop) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopMinNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop < pPop) ? aPop : pPop;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopMaxNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint p = uParameter & 0xfu;
  uint pPop = ((p >> 0) & 1u) + ((p >> 1) & 1u) + ((p >> 2) & 1u) + ((p >> 3) & 1u);
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop > pPop) ? aPop : pPop;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfOddPopFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = ((aPop & 1u) != 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopMod3NibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = aPop % 3u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfMaj3FillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop >= 3u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfZeroPopFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop == 0u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfFullPopFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop == 4u) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* HalfPopEqCountFillNibbleShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint target = uParameter & 7u;
  uint lo = values[i] & 0xffffu;
  uint result = 0u;
  for (uint n = 0u; n < 4u; ++n) {
    uint a = (lo >> (n * 4u)) & 0xfu;
    uint aPop = ((a >> 0) & 1u) + ((a >> 1) & 1u) + ((a >> 2) & 1u) + ((a >> 3) & 1u);
    uint outN = (aPop == target) ? 0xfu : 0u;
    result |= outN << (n * 4u);
  }
  values[i] = result;
}
)GLSL";

char const* TerrainFieldMax2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint value = values[i];
  uint a = value & 0xffffu;
  uint b = (value >> 16) & 0xffffu;
  values[i] = (a > b) ? a : b;
}
)GLSL";

char const* TerrainFieldMin2Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint value = values[i];
  uint a = value & 0xffffu;
  uint b = (value >> 16) & 0xffffu;
  values[i] = (a < b) ? a : b;
}
)GLSL";

char const* TerrainFieldClampU16Shader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint hi = uParameter & 0xffffu;
  uint a = values[i] & 0xffffu;
  values[i] = (a > hi) ? hi : a;
}
)GLSL";

char const* BiomeIdBucketShader = R"GLSL(
#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer Data { uint values[]; };
uniform uint uParameter;
uniform uint uCount;
void main() {
  uint i = gl_GlobalInvocationID.x;
  if (i >= uCount)
    return;
  uint width = uParameter & 0xffffu;
  if (width == 0u)
    width = 1u;
  uint a = values[i] & 0xffffu;
  uint id = a / width;
  if (id > 255u)
    id = 255u;
  values[i] = id;
}
)GLSL";

bool clearGlErrors() {
  bool had = false;
  while (glGetError() != GL_NO_ERROR)
    had = true;
  return had;
}

GLuint compileComputeProgram(char const* source, std::string& errorOut) {
  GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint ok = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
    std::string log(len > 0 ? (size_t)len : 0, '\0');
    if (!log.empty())
      glGetShaderInfoLog(shader, len, nullptr, &log[0]);
    errorOut = log;
    glDeleteShader(shader);
    return 0;
  }
  GLuint program = glCreateProgram();
  glAttachShader(program, shader);
  glLinkProgram(program);
  glDeleteShader(shader);
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
    std::string log(len > 0 ? (size_t)len : 0, '\0');
    if (!log.empty())
      glGetProgramInfoLog(program, len, nullptr, &log[0]);
    errorOut = log;
    glDeleteProgram(program);
    return 0;
  }
  return program;
}

void destroyContextUnlocked() {
  if (g_context && g_window)
    SDL_GL_MakeCurrent(g_window, g_context);
  if (g_ssbo) {
    glDeleteBuffers(1, &g_ssbo);
    g_ssbo = 0;
  }
  if (g_xorProgram) {
    glDeleteProgram(g_xorProgram);
    g_xorProgram = 0;
  }
  if (g_addProgram) {
    glDeleteProgram(g_addProgram);
    g_addProgram = 0;
  }
  if (g_andProgram) {
    glDeleteProgram(g_andProgram);
    g_andProgram = 0;
  }
  if (g_orProgram) {
    glDeleteProgram(g_orProgram);
    g_orProgram = 0;
  }
  if (g_mulProgram) {
    glDeleteProgram(g_mulProgram);
    g_mulProgram = 0;
  }
  if (g_minProgram) {
    glDeleteProgram(g_minProgram);
    g_minProgram = 0;
  }
  if (g_maxProgram) {
    glDeleteProgram(g_maxProgram);
    g_maxProgram = 0;
  }
  if (g_subProgram) {
    glDeleteProgram(g_subProgram);
    g_subProgram = 0;
  }
  if (g_shlProgram) {
    glDeleteProgram(g_shlProgram);
    g_shlProgram = 0;
  }
  if (g_shrProgram) {
    glDeleteProgram(g_shrProgram);
    g_shrProgram = 0;
  }
  if (g_rotlProgram) {
    glDeleteProgram(g_rotlProgram);
    g_rotlProgram = 0;
  }
  if (g_rotrProgram) {
    glDeleteProgram(g_rotrProgram);
    g_rotrProgram = 0;
  }
  if (g_notProgram) {
    glDeleteProgram(g_notProgram);
    g_notProgram = 0;
  }
  if (g_clzProgram) {
    glDeleteProgram(g_clzProgram);
    g_clzProgram = 0;
  }
  if (g_ctzProgram) {
    glDeleteProgram(g_ctzProgram);
    g_ctzProgram = 0;
  }
  if (g_popcountProgram) {
    glDeleteProgram(g_popcountProgram);
    g_popcountProgram = 0;
  }
  if (g_eqProgram) {
    glDeleteProgram(g_eqProgram);
    g_eqProgram = 0;
  }
  if (g_neProgram) {
    glDeleteProgram(g_neProgram);
    g_neProgram = 0;
  }
  if (g_bitReverseProgram) {
    glDeleteProgram(g_bitReverseProgram);
    g_bitReverseProgram = 0;
  }
  if (g_ltProgram) {
    glDeleteProgram(g_ltProgram);
    g_ltProgram = 0;
  }
  if (g_leuProgram) {
    glDeleteProgram(g_leuProgram);
    g_leuProgram = 0;
  }
  if (g_absDiffProgram) {
    glDeleteProgram(g_absDiffProgram);
    g_absDiffProgram = 0;
  }
  if (g_gtProgram) {
    glDeleteProgram(g_gtProgram);
    g_gtProgram = 0;
  }
  if (g_geuProgram) {
    glDeleteProgram(g_geuProgram);
    g_geuProgram = 0;
  }
  if (g_xnorProgram) {
    glDeleteProgram(g_xnorProgram);
    g_xnorProgram = 0;
  }
  if (g_nandProgram) {
    glDeleteProgram(g_nandProgram);
    g_nandProgram = 0;
  }
  if (g_norProgram) {
    glDeleteProgram(g_norProgram);
    g_norProgram = 0;
  }
  if (g_mulHiProgram) {
    glDeleteProgram(g_mulHiProgram);
    g_mulHiProgram = 0;
  }
  if (g_andNotProgram) {
    glDeleteProgram(g_andNotProgram);
    g_andNotProgram = 0;
  }
  if (g_satAddProgram) {
    glDeleteProgram(g_satAddProgram);
    g_satAddProgram = 0;
  }
  if (g_satSubProgram) {
    glDeleteProgram(g_satSubProgram);
    g_satSubProgram = 0;
  }
  if (g_orNotProgram) {
    glDeleteProgram(g_orNotProgram);
    g_orNotProgram = 0;
  }
  if (g_avgProgram) {
    glDeleteProgram(g_avgProgram);
    g_avgProgram = 0;
  }
  if (g_isPow2Program) {
    glDeleteProgram(g_isPow2Program);
    g_isPow2Program = 0;
  }
  if (g_bswapProgram) {
    glDeleteProgram(g_bswapProgram);
    g_bswapProgram = 0;
  }
  if (g_parityProgram) {
    glDeleteProgram(g_parityProgram);
    g_parityProgram = 0;
  }
  if (g_bitTestProgram) {
    glDeleteProgram(g_bitTestProgram);
    g_bitTestProgram = 0;
  }
  if (g_hasZeroByteProgram) {
    glDeleteProgram(g_hasZeroByteProgram);
    g_hasZeroByteProgram = 0;
  }
  if (g_nextPow2Program) {
    glDeleteProgram(g_nextPow2Program);
    g_nextPow2Program = 0;
  }
  if (g_maskLowProgram) {
    glDeleteProgram(g_maskLowProgram);
    g_maskLowProgram = 0;
  }
  if (g_ilog2Program) {
    glDeleteProgram(g_ilog2Program);
    g_ilog2Program = 0;
  }
  if (g_broadcastByteProgram) {
    glDeleteProgram(g_broadcastByteProgram);
    g_broadcastByteProgram = 0;
  }
  if (g_byteSumProgram) {
    glDeleteProgram(g_byteSumProgram);
    g_byteSumProgram = 0;
  }
  if (g_sext8Program) {
    glDeleteProgram(g_sext8Program);
    g_sext8Program = 0;
  }
  if (g_sext16Program) {
    glDeleteProgram(g_sext16Program);
    g_sext16Program = 0;
  }
  if (g_extractByteProgram) {
    glDeleteProgram(g_extractByteProgram);
    g_extractByteProgram = 0;
  }
  if (g_bitSetProgram) {
    glDeleteProgram(g_bitSetProgram);
    g_bitSetProgram = 0;
  }
  if (g_bitClearProgram) {
    glDeleteProgram(g_bitClearProgram);
    g_bitClearProgram = 0;
  }
  if (g_bitToggleProgram) {
    glDeleteProgram(g_bitToggleProgram);
    g_bitToggleProgram = 0;
  }
  if (g_negProgram) {
    glDeleteProgram(g_negProgram);
    g_negProgram = 0;
  }
  if (g_absProgram) {
    glDeleteProgram(g_absProgram);
    g_absProgram = 0;
  }
  if (g_rolBytesProgram) {
    glDeleteProgram(g_rolBytesProgram);
    g_rolBytesProgram = 0;
  }
  if (g_rorBytesProgram) {
    glDeleteProgram(g_rorBytesProgram);
    g_rorBytesProgram = 0;
  }
  if (g_signMaskProgram) {
    glDeleteProgram(g_signMaskProgram);
    g_signMaskProgram = 0;
  }
  if (g_isZeroProgram) {
    glDeleteProgram(g_isZeroProgram);
    g_isZeroProgram = 0;
  }
  if (g_isNonzeroProgram) {
    glDeleteProgram(g_isNonzeroProgram);
    g_isNonzeroProgram = 0;
  }
  if (g_maskHighProgram) {
    glDeleteProgram(g_maskHighProgram);
    g_maskHighProgram = 0;
  }
  if (g_satMulProgram) {
    glDeleteProgram(g_satMulProgram);
    g_satMulProgram = 0;
  }
  if (g_swapHalvesProgram) {
    glDeleteProgram(g_swapHalvesProgram);
    g_swapHalvesProgram = 0;
  }
  if (g_cloProgram) {
    glDeleteProgram(g_cloProgram);
    g_cloProgram = 0;
  }
  if (g_ctoProgram) {
    glDeleteProgram(g_ctoProgram);
    g_ctoProgram = 0;
  }
  if (g_reverseNibblesProgram) {
    glDeleteProgram(g_reverseNibblesProgram);
    g_reverseNibblesProgram = 0;
  }
  if (g_byteMaxProgram) {
    glDeleteProgram(g_byteMaxProgram);
    g_byteMaxProgram = 0;
  }
  if (g_byteMinProgram) {
    glDeleteProgram(g_byteMinProgram);
    g_byteMinProgram = 0;
  }
  if (g_dupLow16Program) {
    glDeleteProgram(g_dupLow16Program);
    g_dupLow16Program = 0;
  }
  if (g_dupHigh16Program) {
    glDeleteProgram(g_dupHigh16Program);
    g_dupHigh16Program = 0;
  }
  if (g_reverseBitsInBytesProgram) {
    glDeleteProgram(g_reverseBitsInBytesProgram);
    g_reverseBitsInBytesProgram = 0;
  }
  if (g_isolateLsbProgram) {
    glDeleteProgram(g_isolateLsbProgram);
    g_isolateLsbProgram = 0;
  }
  if (g_isolateMsbProgram) {
    glDeleteProgram(g_isolateMsbProgram);
    g_isolateMsbProgram = 0;
  }
  if (g_lsbMaskProgram) {
    glDeleteProgram(g_lsbMaskProgram);
    g_lsbMaskProgram = 0;
  }
  if (g_clearLsbProgram) {
    glDeleteProgram(g_clearLsbProgram);
    g_clearLsbProgram = 0;
  }
  if (g_grayEncodeProgram) {
    glDeleteProgram(g_grayEncodeProgram);
    g_grayEncodeProgram = 0;
  }
  if (g_grayDecodeProgram) {
    glDeleteProgram(g_grayDecodeProgram);
    g_grayDecodeProgram = 0;
  }
  if (g_smearLsbProgram) {
    glDeleteProgram(g_smearLsbProgram);
    g_smearLsbProgram = 0;
  }
  if (g_clearMsbProgram) {
    glDeleteProgram(g_clearMsbProgram);
    g_clearMsbProgram = 0;
  }
  if (g_byteXorProgram) {
    glDeleteProgram(g_byteXorProgram);
    g_byteXorProgram = 0;
  }
  if (g_smearMsbProgram) {
    glDeleteProgram(g_smearMsbProgram);
    g_smearMsbProgram = 0;
  }
  if (g_byteOrProgram) {
    glDeleteProgram(g_byteOrProgram);
    g_byteOrProgram = 0;
  }
  if (g_byteAndProgram) {
    glDeleteProgram(g_byteAndProgram);
    g_byteAndProgram = 0;
  }
  if (g_keepOddBitsProgram) {
    glDeleteProgram(g_keepOddBitsProgram);
    g_keepOddBitsProgram = 0;
  }
  if (g_keepEvenBitsProgram) {
    glDeleteProgram(g_keepEvenBitsProgram);
    g_keepEvenBitsProgram = 0;
  }
  if (g_swapAdjacentBitsProgram) {
    glDeleteProgram(g_swapAdjacentBitsProgram);
    g_swapAdjacentBitsProgram = 0;
  }
  if (g_compressOddBitsProgram) {
    glDeleteProgram(g_compressOddBitsProgram);
    g_compressOddBitsProgram = 0;
  }
  if (g_compressEvenBitsProgram) {
    glDeleteProgram(g_compressEvenBitsProgram);
    g_compressEvenBitsProgram = 0;
  }
  if (g_expandLow16ToOddProgram) {
    glDeleteProgram(g_expandLow16ToOddProgram);
    g_expandLow16ToOddProgram = 0;
  }
  if (g_expandLow16ToEvenProgram) {
    glDeleteProgram(g_expandLow16ToEvenProgram);
    g_expandLow16ToEvenProgram = 0;
  }
  if (g_interleaveHalvesProgram) {
    glDeleteProgram(g_interleaveHalvesProgram);
    g_interleaveHalvesProgram = 0;
  }
  if (g_deinterleaveHalvesProgram) {
    glDeleteProgram(g_deinterleaveHalvesProgram);
    g_deinterleaveHalvesProgram = 0;
  }
  if (g_nibbleXorProgram) {
    glDeleteProgram(g_nibbleXorProgram);
    g_nibbleXorProgram = 0;
  }
  if (g_nibbleOrProgram) {
    glDeleteProgram(g_nibbleOrProgram);
    g_nibbleOrProgram = 0;
  }
  if (g_nibbleAndProgram) {
    glDeleteProgram(g_nibbleAndProgram);
    g_nibbleAndProgram = 0;
  }
  if (g_nibbleSumProgram) {
    glDeleteProgram(g_nibbleSumProgram);
    g_nibbleSumProgram = 0;
  }
  if (g_nibbleMaxProgram) {
    glDeleteProgram(g_nibbleMaxProgram);
    g_nibbleMaxProgram = 0;
  }
  if (g_nibbleMinProgram) {
    glDeleteProgram(g_nibbleMinProgram);
    g_nibbleMinProgram = 0;
  }
  if (g_extractNibbleProgram) {
    glDeleteProgram(g_extractNibbleProgram);
    g_extractNibbleProgram = 0;
  }
  if (g_insertNibbleProgram) {
    glDeleteProgram(g_insertNibbleProgram);
    g_insertNibbleProgram = 0;
  }
  if (g_broadcastNibbleProgram) {
    glDeleteProgram(g_broadcastNibbleProgram);
    g_broadcastNibbleProgram = 0;
  }
  if (g_swapAdjacentNibblesProgram) {
    glDeleteProgram(g_swapAdjacentNibblesProgram);
    g_swapAdjacentNibblesProgram = 0;
  }
  if (g_rolNibblesProgram) {
    glDeleteProgram(g_rolNibblesProgram);
    g_rolNibblesProgram = 0;
  }
  if (g_rorNibblesProgram) {
    glDeleteProgram(g_rorNibblesProgram);
    g_rorNibblesProgram = 0;
  }
  if (g_hasZeroNibbleProgram) {
    glDeleteProgram(g_hasZeroNibbleProgram);
    g_hasZeroNibbleProgram = 0;
  }
  if (g_sextNibbleProgram) {
    glDeleteProgram(g_sextNibbleProgram);
    g_sextNibbleProgram = 0;
  }
  if (g_countZeroNibblesProgram) {
    glDeleteProgram(g_countZeroNibblesProgram);
    g_countZeroNibblesProgram = 0;
  }
  if (g_packLowNibblesProgram) {
    glDeleteProgram(g_packLowNibblesProgram);
    g_packLowNibblesProgram = 0;
  }
  if (g_packHighNibblesProgram) {
    glDeleteProgram(g_packHighNibblesProgram);
    g_packHighNibblesProgram = 0;
  }
  if (g_expandLowNibblesProgram) {
    glDeleteProgram(g_expandLowNibblesProgram);
    g_expandLowNibblesProgram = 0;
  }
  if (g_expandHighNibblesProgram) {
    glDeleteProgram(g_expandHighNibblesProgram);
    g_expandHighNibblesProgram = 0;
  }
  if (g_replaceNibbleProgram) {
    glDeleteProgram(g_replaceNibbleProgram);
    g_replaceNibbleProgram = 0;
  }
  if (g_maskNibblesProgram) {
    glDeleteProgram(g_maskNibblesProgram);
    g_maskNibblesProgram = 0;
  }
  if (g_allNibblesEqualProgram) {
    glDeleteProgram(g_allNibblesEqualProgram);
    g_allNibblesEqualProgram = 0;
  }
  if (g_nibbleRangeProgram) {
    glDeleteProgram(g_nibbleRangeProgram);
    g_nibbleRangeProgram = 0;
  }
  if (g_broadcastNibbleAtProgram) {
    glDeleteProgram(g_broadcastNibbleAtProgram);
    g_broadcastNibbleAtProgram = 0;
  }
  if (g_halfSumProgram) {
    glDeleteProgram(g_halfSumProgram);
    g_halfSumProgram = 0;
  }
  if (g_halfMaxProgram) {
    glDeleteProgram(g_halfMaxProgram);
    g_halfMaxProgram = 0;
  }
  if (g_halfMinProgram) {
    glDeleteProgram(g_halfMinProgram);
    g_halfMinProgram = 0;
  }
  if (g_halfXorProgram) {
    glDeleteProgram(g_halfXorProgram);
    g_halfXorProgram = 0;
  }
  if (g_halfOrProgram) {
    glDeleteProgram(g_halfOrProgram);
    g_halfOrProgram = 0;
  }
  if (g_halfAndProgram) {
    glDeleteProgram(g_halfAndProgram);
    g_halfAndProgram = 0;
  }
  if (g_broadcastHalfProgram) {
    glDeleteProgram(g_broadcastHalfProgram);
    g_broadcastHalfProgram = 0;
  }
  if (g_halfEqProgram) {
    glDeleteProgram(g_halfEqProgram);
    g_halfEqProgram = 0;
  }
  if (g_halfRangeProgram) {
    glDeleteProgram(g_halfRangeProgram);
    g_halfRangeProgram = 0;
  }
  if (g_halfLtProgram) {
    glDeleteProgram(g_halfLtProgram);
    g_halfLtProgram = 0;
  }
  if (g_halfGtProgram) {
    glDeleteProgram(g_halfGtProgram);
    g_halfGtProgram = 0;
  }
  if (g_halfNeProgram) {
    glDeleteProgram(g_halfNeProgram);
    g_halfNeProgram = 0;
  }
  if (g_halfLeuProgram) {
    glDeleteProgram(g_halfLeuProgram);
    g_halfLeuProgram = 0;
  }
  if (g_halfGeuProgram) {
    glDeleteProgram(g_halfGeuProgram);
    g_halfGeuProgram = 0;
  }
  if (g_halfAvgProgram) {
    glDeleteProgram(g_halfAvgProgram);
    g_halfAvgProgram = 0;
  }
  if (g_broadcastHighHalfProgram) {
    glDeleteProgram(g_broadcastHighHalfProgram);
    g_broadcastHighHalfProgram = 0;
  }
  if (g_halfSubProgram) {
    glDeleteProgram(g_halfSubProgram);
    g_halfSubProgram = 0;
  }
  if (g_halfMulProgram) {
    glDeleteProgram(g_halfMulProgram);
    g_halfMulProgram = 0;
  }
  if (g_halfSatAddProgram) {
    glDeleteProgram(g_halfSatAddProgram);
    g_halfSatAddProgram = 0;
  }
  if (g_halfSatSubProgram) {
    glDeleteProgram(g_halfSatSubProgram);
    g_halfSatSubProgram = 0;
  }
  if (g_halfMulHiProgram) {
    glDeleteProgram(g_halfMulHiProgram);
    g_halfMulHiProgram = 0;
  }
  if (g_halfDivProgram) {
    glDeleteProgram(g_halfDivProgram);
    g_halfDivProgram = 0;
  }
  if (g_halfModProgram) {
    glDeleteProgram(g_halfModProgram);
    g_halfModProgram = 0;
  }
  if (g_halfCeilDivProgram) {
    glDeleteProgram(g_halfCeilDivProgram);
    g_halfCeilDivProgram = 0;
  }
  if (g_halfIsDivisibleProgram) {
    glDeleteProgram(g_halfIsDivisibleProgram);
    g_halfIsDivisibleProgram = 0;
  }
  if (g_halfGcdProgram) {
    glDeleteProgram(g_halfGcdProgram);
    g_halfGcdProgram = 0;
  }
  if (g_halfSelectProgram) {
    glDeleteProgram(g_halfSelectProgram);
    g_halfSelectProgram = 0;
  }
  if (g_halfLcmProgram) {
    glDeleteProgram(g_halfLcmProgram);
    g_halfLcmProgram = 0;
  }
  if (g_halfCoprimeProgram) {
    glDeleteProgram(g_halfCoprimeProgram);
    g_halfCoprimeProgram = 0;
  }
  if (g_halfAlignUpProgram) {
    glDeleteProgram(g_halfAlignUpProgram);
    g_halfAlignUpProgram = 0;
  }
  if (g_halfAlignDownProgram) {
    glDeleteProgram(g_halfAlignDownProgram);
    g_halfAlignDownProgram = 0;
  }
  if (g_halfRotlProgram) {
    glDeleteProgram(g_halfRotlProgram);
    g_halfRotlProgram = 0;
  }
  if (g_halfRotrProgram) {
    glDeleteProgram(g_halfRotrProgram);
    g_halfRotrProgram = 0;
  }
  if (g_halfPopcountProgram) {
    glDeleteProgram(g_halfPopcountProgram);
    g_halfPopcountProgram = 0;
  }
  if (g_halfClzProgram) {
    glDeleteProgram(g_halfClzProgram);
    g_halfClzProgram = 0;
  }
  if (g_halfCtzProgram) {
    glDeleteProgram(g_halfCtzProgram);
    g_halfCtzProgram = 0;
  }
  if (g_halfParityProgram) {
    glDeleteProgram(g_halfParityProgram);
    g_halfParityProgram = 0;
  }
  if (g_halfBitReverseProgram) {
    glDeleteProgram(g_halfBitReverseProgram);
    g_halfBitReverseProgram = 0;
  }
  if (g_halfBswapProgram) {
    glDeleteProgram(g_halfBswapProgram);
    g_halfBswapProgram = 0;
  }
  if (g_halfNotProgram) {
    glDeleteProgram(g_halfNotProgram);
    g_halfNotProgram = 0;
  }
  if (g_halfNegProgram) {
    glDeleteProgram(g_halfNegProgram);
    g_halfNegProgram = 0;
  }
  if (g_halfAbsProgram) {
    glDeleteProgram(g_halfAbsProgram);
    g_halfAbsProgram = 0;
  }
  if (g_halfSignMaskProgram) {
    glDeleteProgram(g_halfSignMaskProgram);
    g_halfSignMaskProgram = 0;
  }
  if (g_halfIsZeroProgram) {
    glDeleteProgram(g_halfIsZeroProgram);
    g_halfIsZeroProgram = 0;
  }
  if (g_halfIsNonzeroProgram) {
    glDeleteProgram(g_halfIsNonzeroProgram);
    g_halfIsNonzeroProgram = 0;
  }
  if (g_halfCloProgram) {
    glDeleteProgram(g_halfCloProgram);
    g_halfCloProgram = 0;
  }
  if (g_halfCtoProgram) {
    glDeleteProgram(g_halfCtoProgram);
    g_halfCtoProgram = 0;
  }
  if (g_halfIsPow2Program) {
    glDeleteProgram(g_halfIsPow2Program);
    g_halfIsPow2Program = 0;
  }
  if (g_halfIlog2Program) {
    glDeleteProgram(g_halfIlog2Program);
    g_halfIlog2Program = 0;
  }
  if (g_halfNextPow2Program) {
    glDeleteProgram(g_halfNextPow2Program);
    g_halfNextPow2Program = 0;
  }
  if (g_halfMaskLowProgram) {
    glDeleteProgram(g_halfMaskLowProgram);
    g_halfMaskLowProgram = 0;
  }
  if (g_halfMaskHighProgram) {
    glDeleteProgram(g_halfMaskHighProgram);
    g_halfMaskHighProgram = 0;
  }
  if (g_halfBitTestProgram) {
    glDeleteProgram(g_halfBitTestProgram);
    g_halfBitTestProgram = 0;
  }
  if (g_halfIsolateLsbProgram) {
    glDeleteProgram(g_halfIsolateLsbProgram);
    g_halfIsolateLsbProgram = 0;
  }
  if (g_halfIsolateMsbProgram) {
    glDeleteProgram(g_halfIsolateMsbProgram);
    g_halfIsolateMsbProgram = 0;
  }
  if (g_halfClearLsbProgram) {
    glDeleteProgram(g_halfClearLsbProgram);
    g_halfClearLsbProgram = 0;
  }
  if (g_halfLsbMaskProgram) {
    glDeleteProgram(g_halfLsbMaskProgram);
    g_halfLsbMaskProgram = 0;
  }
  if (g_halfGrayEncodeProgram) {
    glDeleteProgram(g_halfGrayEncodeProgram);
    g_halfGrayEncodeProgram = 0;
  }
  if (g_halfGrayDecodeProgram) {
    glDeleteProgram(g_halfGrayDecodeProgram);
    g_halfGrayDecodeProgram = 0;
  }
  if (g_halfSmearLsbProgram) {
    glDeleteProgram(g_halfSmearLsbProgram);
    g_halfSmearLsbProgram = 0;
  }
  if (g_halfClearMsbProgram) {
    glDeleteProgram(g_halfClearMsbProgram);
    g_halfClearMsbProgram = 0;
  }
  if (g_halfSmearMsbProgram) {
    glDeleteProgram(g_halfSmearMsbProgram);
    g_halfSmearMsbProgram = 0;
  }
  if (g_halfKeepOddBitsProgram) {
    glDeleteProgram(g_halfKeepOddBitsProgram);
    g_halfKeepOddBitsProgram = 0;
  }
  if (g_halfKeepEvenBitsProgram) {
    glDeleteProgram(g_halfKeepEvenBitsProgram);
    g_halfKeepEvenBitsProgram = 0;
  }
  if (g_halfSwapAdjacentBitsProgram) {
    glDeleteProgram(g_halfSwapAdjacentBitsProgram);
    g_halfSwapAdjacentBitsProgram = 0;
  }
  if (g_halfCompressOddBitsProgram) {
    glDeleteProgram(g_halfCompressOddBitsProgram);
    g_halfCompressOddBitsProgram = 0;
  }
  if (g_halfCompressEvenBitsProgram) {
    glDeleteProgram(g_halfCompressEvenBitsProgram);
    g_halfCompressEvenBitsProgram = 0;
  }
  if (g_halfExpandLow8ToOddProgram) {
    glDeleteProgram(g_halfExpandLow8ToOddProgram);
    g_halfExpandLow8ToOddProgram = 0;
  }
  if (g_halfExpandLow8ToEvenProgram) {
    glDeleteProgram(g_halfExpandLow8ToEvenProgram);
    g_halfExpandLow8ToEvenProgram = 0;
  }
  if (g_halfInterleaveBytesProgram) {
    glDeleteProgram(g_halfInterleaveBytesProgram);
    g_halfInterleaveBytesProgram = 0;
  }
  if (g_halfDeinterleaveBytesProgram) {
    glDeleteProgram(g_halfDeinterleaveBytesProgram);
    g_halfDeinterleaveBytesProgram = 0;
  }
  if (g_halfSwapBytesProgram) {
    glDeleteProgram(g_halfSwapBytesProgram);
    g_halfSwapBytesProgram = 0;
  }
  if (g_halfNibbleXorProgram) {
    glDeleteProgram(g_halfNibbleXorProgram);
    g_halfNibbleXorProgram = 0;
  }
  if (g_halfNibbleOrProgram) {
    glDeleteProgram(g_halfNibbleOrProgram);
    g_halfNibbleOrProgram = 0;
  }
  if (g_halfNibbleAndProgram) {
    glDeleteProgram(g_halfNibbleAndProgram);
    g_halfNibbleAndProgram = 0;
  }
  if (g_halfNibbleSumProgram) {
    glDeleteProgram(g_halfNibbleSumProgram);
    g_halfNibbleSumProgram = 0;
  }
  if (g_halfNibbleMaxProgram) {
    glDeleteProgram(g_halfNibbleMaxProgram);
    g_halfNibbleMaxProgram = 0;
  }
  if (g_halfNibbleMinProgram) {
    glDeleteProgram(g_halfNibbleMinProgram);
    g_halfNibbleMinProgram = 0;
  }
  if (g_halfSwapAdjacentNibblesProgram) {
    glDeleteProgram(g_halfSwapAdjacentNibblesProgram);
    g_halfSwapAdjacentNibblesProgram = 0;
  }
  if (g_halfRolNibblesProgram) {
    glDeleteProgram(g_halfRolNibblesProgram);
    g_halfRolNibblesProgram = 0;
  }
  if (g_halfRorNibblesProgram) {
    glDeleteProgram(g_halfRorNibblesProgram);
    g_halfRorNibblesProgram = 0;
  }
  if (g_halfHasZeroNibbleProgram) {
    glDeleteProgram(g_halfHasZeroNibbleProgram);
    g_halfHasZeroNibbleProgram = 0;
  }
  if (g_halfCountZeroNibblesProgram) {
    glDeleteProgram(g_halfCountZeroNibblesProgram);
    g_halfCountZeroNibblesProgram = 0;
  }
  if (g_halfBroadcastNibbleProgram) {
    glDeleteProgram(g_halfBroadcastNibbleProgram);
    g_halfBroadcastNibbleProgram = 0;
  }
  if (g_halfSextNibbleProgram) {
    glDeleteProgram(g_halfSextNibbleProgram);
    g_halfSextNibbleProgram = 0;
  }
  if (g_halfExtractNibbleProgram) {
    glDeleteProgram(g_halfExtractNibbleProgram);
    g_halfExtractNibbleProgram = 0;
  }
  if (g_halfInsertNibbleProgram) {
    glDeleteProgram(g_halfInsertNibbleProgram);
    g_halfInsertNibbleProgram = 0;
  }
  if (g_halfAllNibblesEqualProgram) {
    glDeleteProgram(g_halfAllNibblesEqualProgram);
    g_halfAllNibblesEqualProgram = 0;
  }
  if (g_halfNibbleRangeProgram) {
    glDeleteProgram(g_halfNibbleRangeProgram);
    g_halfNibbleRangeProgram = 0;
  }
  if (g_halfMaskNibblesProgram) {
    glDeleteProgram(g_halfMaskNibblesProgram);
    g_halfMaskNibblesProgram = 0;
  }
  if (g_halfBroadcastNibbleAtProgram) {
    glDeleteProgram(g_halfBroadcastNibbleAtProgram);
    g_halfBroadcastNibbleAtProgram = 0;
  }
  if (g_halfReplaceNibbleProgram) {
    glDeleteProgram(g_halfReplaceNibbleProgram);
    g_halfReplaceNibbleProgram = 0;
  }
  if (g_halfReverseNibblesProgram) {
    glDeleteProgram(g_halfReverseNibblesProgram);
    g_halfReverseNibblesProgram = 0;
  }
  if (g_halfWidenNibblesProgram) {
    glDeleteProgram(g_halfWidenNibblesProgram);
    g_halfWidenNibblesProgram = 0;
  }
  if (g_halfDupNibblesProgram) {
    glDeleteProgram(g_halfDupNibblesProgram);
    g_halfDupNibblesProgram = 0;
  }
  if (g_halfFoldAdjacentNibblesProgram) {
    glDeleteProgram(g_halfFoldAdjacentNibblesProgram);
    g_halfFoldAdjacentNibblesProgram = 0;
  }
  if (g_halfCountNonzeroNibblesProgram) {
    glDeleteProgram(g_halfCountNonzeroNibblesProgram);
    g_halfCountNonzeroNibblesProgram = 0;
  }
  if (g_halfAddNibbleProgram) {
    glDeleteProgram(g_halfAddNibbleProgram);
    g_halfAddNibbleProgram = 0;
  }
  if (g_halfSatAddNibbleProgram) {
    glDeleteProgram(g_halfSatAddNibbleProgram);
    g_halfSatAddNibbleProgram = 0;
  }
  if (g_halfSubNibbleProgram) {
    glDeleteProgram(g_halfSubNibbleProgram);
    g_halfSubNibbleProgram = 0;
  }
  if (g_halfSatSubNibbleProgram) {
    glDeleteProgram(g_halfSatSubNibbleProgram);
    g_halfSatSubNibbleProgram = 0;
  }
  if (g_halfMulNibbleProgram) {
    glDeleteProgram(g_halfMulNibbleProgram);
    g_halfMulNibbleProgram = 0;
  }
  if (g_halfSatMulNibbleProgram) {
    glDeleteProgram(g_halfSatMulNibbleProgram);
    g_halfSatMulNibbleProgram = 0;
  }
  if (g_halfDivNibbleProgram) {
    glDeleteProgram(g_halfDivNibbleProgram);
    g_halfDivNibbleProgram = 0;
  }
  if (g_halfModNibbleProgram) {
    glDeleteProgram(g_halfModNibbleProgram);
    g_halfModNibbleProgram = 0;
  }
  if (g_halfMinNibbleProgram) {
    glDeleteProgram(g_halfMinNibbleProgram);
    g_halfMinNibbleProgram = 0;
  }
  if (g_halfMaxNibbleProgram) {
    glDeleteProgram(g_halfMaxNibbleProgram);
    g_halfMaxNibbleProgram = 0;
  }
  if (g_halfClampNibbleProgram) {
    glDeleteProgram(g_halfClampNibbleProgram);
    g_halfClampNibbleProgram = 0;
  }
  if (g_halfAndNibbleProgram) {
    glDeleteProgram(g_halfAndNibbleProgram);
    g_halfAndNibbleProgram = 0;
  }
  if (g_halfOrNibbleProgram) {
    glDeleteProgram(g_halfOrNibbleProgram);
    g_halfOrNibbleProgram = 0;
  }
  if (g_halfXorNibbleProgram) {
    glDeleteProgram(g_halfXorNibbleProgram);
    g_halfXorNibbleProgram = 0;
  }
  if (g_halfShlNibbleProgram) {
    glDeleteProgram(g_halfShlNibbleProgram);
    g_halfShlNibbleProgram = 0;
  }
  if (g_halfShrNibbleProgram) {
    glDeleteProgram(g_halfShrNibbleProgram);
    g_halfShrNibbleProgram = 0;
  }
  if (g_halfRolNibbleProgram) {
    glDeleteProgram(g_halfRolNibbleProgram);
    g_halfRolNibbleProgram = 0;
  }
  if (g_halfRorNibbleProgram) {
    glDeleteProgram(g_halfRorNibbleProgram);
    g_halfRorNibbleProgram = 0;
  }
  if (g_halfNotNibbleProgram) {
    glDeleteProgram(g_halfNotNibbleProgram);
    g_halfNotNibbleProgram = 0;
  }
  if (g_halfNegNibbleProgram) {
    glDeleteProgram(g_halfNegNibbleProgram);
    g_halfNegNibbleProgram = 0;
  }
  if (g_halfAbsNibbleProgram) {
    glDeleteProgram(g_halfAbsNibbleProgram);
    g_halfAbsNibbleProgram = 0;
  }
  if (g_halfSignMaskNibbleProgram) {
    glDeleteProgram(g_halfSignMaskNibbleProgram);
    g_halfSignMaskNibbleProgram = 0;
  }
  if (g_halfIsZeroNibbleProgram) {
    glDeleteProgram(g_halfIsZeroNibbleProgram);
    g_halfIsZeroNibbleProgram = 0;
  }
  if (g_halfIsNonzeroNibbleProgram) {
    glDeleteProgram(g_halfIsNonzeroNibbleProgram);
    g_halfIsNonzeroNibbleProgram = 0;
  }
  if (g_halfEqNibbleProgram) {
    glDeleteProgram(g_halfEqNibbleProgram);
    g_halfEqNibbleProgram = 0;
  }
  if (g_halfNeNibbleProgram) {
    glDeleteProgram(g_halfNeNibbleProgram);
    g_halfNeNibbleProgram = 0;
  }
  if (g_halfLtNibbleProgram) {
    glDeleteProgram(g_halfLtNibbleProgram);
    g_halfLtNibbleProgram = 0;
  }
  if (g_halfLeNibbleProgram) {
    glDeleteProgram(g_halfLeNibbleProgram);
    g_halfLeNibbleProgram = 0;
  }
  if (g_halfGtNibbleProgram) {
    glDeleteProgram(g_halfGtNibbleProgram);
    g_halfGtNibbleProgram = 0;
  }
  if (g_halfGeNibbleProgram) {
    glDeleteProgram(g_halfGeNibbleProgram);
    g_halfGeNibbleProgram = 0;
  }
  if (g_halfBetweenNibbleProgram) {
    glDeleteProgram(g_halfBetweenNibbleProgram);
    g_halfBetweenNibbleProgram = 0;
  }
  if (g_halfOutsideNibbleProgram) {
    glDeleteProgram(g_halfOutsideNibbleProgram);
    g_halfOutsideNibbleProgram = 0;
  }
  if (g_halfPopcountNibbleProgram) {
    glDeleteProgram(g_halfPopcountNibbleProgram);
    g_halfPopcountNibbleProgram = 0;
  }
  if (g_halfParityNibbleProgram) {
    glDeleteProgram(g_halfParityNibbleProgram);
    g_halfParityNibbleProgram = 0;
  }
  if (g_halfReverseBitsNibbleProgram) {
    glDeleteProgram(g_halfReverseBitsNibbleProgram);
    g_halfReverseBitsNibbleProgram = 0;
  }
  if (g_halfIsolateLsbNibbleProgram) {
    glDeleteProgram(g_halfIsolateLsbNibbleProgram);
    g_halfIsolateLsbNibbleProgram = 0;
  }
  if (g_halfClearLsbNibbleProgram) {
    glDeleteProgram(g_halfClearLsbNibbleProgram);
    g_halfClearLsbNibbleProgram = 0;
  }
  if (g_halfSmearLsbNibbleProgram) {
    glDeleteProgram(g_halfSmearLsbNibbleProgram);
    g_halfSmearLsbNibbleProgram = 0;
  }
  if (g_halfIsolateMsbNibbleProgram) {
    glDeleteProgram(g_halfIsolateMsbNibbleProgram);
    g_halfIsolateMsbNibbleProgram = 0;
  }
  if (g_halfClearMsbNibbleProgram) {
    glDeleteProgram(g_halfClearMsbNibbleProgram);
    g_halfClearMsbNibbleProgram = 0;
  }
  if (g_halfSmearMsbNibbleProgram) {
    glDeleteProgram(g_halfSmearMsbNibbleProgram);
    g_halfSmearMsbNibbleProgram = 0;
  }
  if (g_halfLsbMaskNibbleProgram) {
    glDeleteProgram(g_halfLsbMaskNibbleProgram);
    g_halfLsbMaskNibbleProgram = 0;
  }
  if (g_halfKeepOddBitsNibbleProgram) {
    glDeleteProgram(g_halfKeepOddBitsNibbleProgram);
    g_halfKeepOddBitsNibbleProgram = 0;
  }
  if (g_halfKeepEvenBitsNibbleProgram) {
    glDeleteProgram(g_halfKeepEvenBitsNibbleProgram);
    g_halfKeepEvenBitsNibbleProgram = 0;
  }
  if (g_halfSwapAdjacentBitsNibbleProgram) {
    glDeleteProgram(g_halfSwapAdjacentBitsNibbleProgram);
    g_halfSwapAdjacentBitsNibbleProgram = 0;
  }
  if (g_halfGrayEncodeNibbleProgram) {
    glDeleteProgram(g_halfGrayEncodeNibbleProgram);
    g_halfGrayEncodeNibbleProgram = 0;
  }
  if (g_halfGrayDecodeNibbleProgram) {
    glDeleteProgram(g_halfGrayDecodeNibbleProgram);
    g_halfGrayDecodeNibbleProgram = 0;
  }
  if (g_halfClzNibbleProgram) {
    glDeleteProgram(g_halfClzNibbleProgram);
    g_halfClzNibbleProgram = 0;
  }
  if (g_halfCtzNibbleProgram) {
    glDeleteProgram(g_halfCtzNibbleProgram);
    g_halfCtzNibbleProgram = 0;
  }
  if (g_halfCloNibbleProgram) {
    glDeleteProgram(g_halfCloNibbleProgram);
    g_halfCloNibbleProgram = 0;
  }
  if (g_halfCtoNibbleProgram) {
    glDeleteProgram(g_halfCtoNibbleProgram);
    g_halfCtoNibbleProgram = 0;
  }
  if (g_halfBitLengthNibbleProgram) {
    glDeleteProgram(g_halfBitLengthNibbleProgram);
    g_halfBitLengthNibbleProgram = 0;
  }
  if (g_halfIsPowerOfTwoNibbleProgram) {
    glDeleteProgram(g_halfIsPowerOfTwoNibbleProgram);
    g_halfIsPowerOfTwoNibbleProgram = 0;
  }
  if (g_halfNextPow2NibbleProgram) {
    glDeleteProgram(g_halfNextPow2NibbleProgram);
    g_halfNextPow2NibbleProgram = 0;
  }
  if (g_halfPrevPow2NibbleProgram) {
    glDeleteProgram(g_halfPrevPow2NibbleProgram);
    g_halfPrevPow2NibbleProgram = 0;
  }
  if (g_halfBroadcastLsbNibbleProgram) {
    glDeleteProgram(g_halfBroadcastLsbNibbleProgram);
    g_halfBroadcastLsbNibbleProgram = 0;
  }
  if (g_halfBroadcastMsbNibbleProgram) {
    glDeleteProgram(g_halfBroadcastMsbNibbleProgram);
    g_halfBroadcastMsbNibbleProgram = 0;
  }
  if (g_halfParityFillNibbleProgram) {
    glDeleteProgram(g_halfParityFillNibbleProgram);
    g_halfParityFillNibbleProgram = 0;
  }
  if (g_halfRotl1NibbleProgram) {
    glDeleteProgram(g_halfRotl1NibbleProgram);
    g_halfRotl1NibbleProgram = 0;
  }
  if (g_halfRotr1NibbleProgram) {
    glDeleteProgram(g_halfRotr1NibbleProgram);
    g_halfRotr1NibbleProgram = 0;
  }
  if (g_halfNegateNibbleProgram) {
    glDeleteProgram(g_halfNegateNibbleProgram);
    g_halfNegateNibbleProgram = 0;
  }
  if (g_halfIncWrapNibbleProgram) {
    glDeleteProgram(g_halfIncWrapNibbleProgram);
    g_halfIncWrapNibbleProgram = 0;
  }
  if (g_halfDecWrapNibbleProgram) {
    glDeleteProgram(g_halfDecWrapNibbleProgram);
    g_halfDecWrapNibbleProgram = 0;
  }
  if (g_halfNandNibbleProgram) {
    glDeleteProgram(g_halfNandNibbleProgram);
    g_halfNandNibbleProgram = 0;
  }
  if (g_halfNorNibbleProgram) {
    glDeleteProgram(g_halfNorNibbleProgram);
    g_halfNorNibbleProgram = 0;
  }
  if (g_halfXnorNibbleProgram) {
    glDeleteProgram(g_halfXnorNibbleProgram);
    g_halfXnorNibbleProgram = 0;
  }
  if (g_halfMajNibbleProgram) {
    glDeleteProgram(g_halfMajNibbleProgram);
    g_halfMajNibbleProgram = 0;
  }
  if (g_halfMuxNibbleProgram) {
    glDeleteProgram(g_halfMuxNibbleProgram);
    g_halfMuxNibbleProgram = 0;
  }
  if (g_halfImpliesNibbleProgram) {
    glDeleteProgram(g_halfImpliesNibbleProgram);
    g_halfImpliesNibbleProgram = 0;
  }
  if (g_halfNeqFillNibbleProgram) {
    glDeleteProgram(g_halfNeqFillNibbleProgram);
    g_halfNeqFillNibbleProgram = 0;
  }
  if (g_halfAbsDiffNibbleProgram) {
    glDeleteProgram(g_halfAbsDiffNibbleProgram);
    g_halfAbsDiffNibbleProgram = 0;
  }
  if (g_halfEqFillNibbleProgram) {
    glDeleteProgram(g_halfEqFillNibbleProgram);
    g_halfEqFillNibbleProgram = 0;
  }
  if (g_halfOddFillNibbleProgram) {
    glDeleteProgram(g_halfOddFillNibbleProgram);
    g_halfOddFillNibbleProgram = 0;
  }
  if (g_halfEvenFillNibbleProgram) {
    glDeleteProgram(g_halfEvenFillNibbleProgram);
    g_halfEvenFillNibbleProgram = 0;
  }
  if (g_halfLtFillNibbleProgram) {
    glDeleteProgram(g_halfLtFillNibbleProgram);
    g_halfLtFillNibbleProgram = 0;
  }
  if (g_halfLeFillNibbleProgram) {
    glDeleteProgram(g_halfLeFillNibbleProgram);
    g_halfLeFillNibbleProgram = 0;
  }
  if (g_halfGtFillNibbleProgram) {
    glDeleteProgram(g_halfGtFillNibbleProgram);
    g_halfGtFillNibbleProgram = 0;
  }
  if (g_halfGeFillNibbleProgram) {
    glDeleteProgram(g_halfGeFillNibbleProgram);
    g_halfGeFillNibbleProgram = 0;
  }
  if (g_halfSatIncNibbleProgram) {
    glDeleteProgram(g_halfSatIncNibbleProgram);
    g_halfSatIncNibbleProgram = 0;
  }
  if (g_halfSatDecNibbleProgram) {
    glDeleteProgram(g_halfSatDecNibbleProgram);
    g_halfSatDecNibbleProgram = 0;
  }
  if (g_halfRotl2NibbleProgram) {
    glDeleteProgram(g_halfRotl2NibbleProgram);
    g_halfRotl2NibbleProgram = 0;
  }
  if (g_halfRotl3NibbleProgram) {
    glDeleteProgram(g_halfRotl3NibbleProgram);
    g_halfRotl3NibbleProgram = 0;
  }
  if (g_halfAvgNibbleProgram) {
    glDeleteProgram(g_halfAvgNibbleProgram);
    g_halfAvgNibbleProgram = 0;
  }
  if (g_halfMidNibbleProgram) {
    glDeleteProgram(g_halfMidNibbleProgram);
    g_halfMidNibbleProgram = 0;
  }
  if (g_halfMin3NibbleProgram) {
    glDeleteProgram(g_halfMin3NibbleProgram);
    g_halfMin3NibbleProgram = 0;
  }
  if (g_halfMax3NibbleProgram) {
    glDeleteProgram(g_halfMax3NibbleProgram);
    g_halfMax3NibbleProgram = 0;
  }
  if (g_halfRange3NibbleProgram) {
    glDeleteProgram(g_halfRange3NibbleProgram);
    g_halfRange3NibbleProgram = 0;
  }
  if (g_halfSum3NibbleProgram) {
    glDeleteProgram(g_halfSum3NibbleProgram);
    g_halfSum3NibbleProgram = 0;
  }
  if (g_halfSatSum3NibbleProgram) {
    glDeleteProgram(g_halfSatSum3NibbleProgram);
    g_halfSatSum3NibbleProgram = 0;
  }
  if (g_halfAvg3NibbleProgram) {
    glDeleteProgram(g_halfAvg3NibbleProgram);
    g_halfAvg3NibbleProgram = 0;
  }
  if (g_halfXor3NibbleProgram) {
    glDeleteProgram(g_halfXor3NibbleProgram);
    g_halfXor3NibbleProgram = 0;
  }
  if (g_halfMulAddNibbleProgram) {
    glDeleteProgram(g_halfMulAddNibbleProgram);
    g_halfMulAddNibbleProgram = 0;
  }
  if (g_halfSatMulAddNibbleProgram) {
    glDeleteProgram(g_halfSatMulAddNibbleProgram);
    g_halfSatMulAddNibbleProgram = 0;
  }
  if (g_halfMulSubNibbleProgram) {
    glDeleteProgram(g_halfMulSubNibbleProgram);
    g_halfMulSubNibbleProgram = 0;
  }
  if (g_halfEqual3FillNibbleProgram) {
    glDeleteProgram(g_halfEqual3FillNibbleProgram);
    g_halfEqual3FillNibbleProgram = 0;
  }
  if (g_halfNeq3FillNibbleProgram) {
    glDeleteProgram(g_halfNeq3FillNibbleProgram);
    g_halfNeq3FillNibbleProgram = 0;
  }
  if (g_halfAnyEqFillNibbleProgram) {
    glDeleteProgram(g_halfAnyEqFillNibbleProgram);
    g_halfAnyEqFillNibbleProgram = 0;
  }
  if (g_halfAllDistinctFillNibbleProgram) {
    glDeleteProgram(g_halfAllDistinctFillNibbleProgram);
    g_halfAllDistinctFillNibbleProgram = 0;
  }
  if (g_halfBlendNibbleProgram) {
    glDeleteProgram(g_halfBlendNibbleProgram);
    g_halfBlendNibbleProgram = 0;
  }
  if (g_halfWeightedAddNibbleProgram) {
    glDeleteProgram(g_halfWeightedAddNibbleProgram);
    g_halfWeightedAddNibbleProgram = 0;
  }
  if (g_halfBitMergeNibbleProgram) {
    glDeleteProgram(g_halfBitMergeNibbleProgram);
    g_halfBitMergeNibbleProgram = 0;
  }
  if (g_halfSatWeightedAddNibbleProgram) {
    glDeleteProgram(g_halfSatWeightedAddNibbleProgram);
    g_halfSatWeightedAddNibbleProgram = 0;
  }
  if (g_halfMaskSelectNibbleProgram) {
    glDeleteProgram(g_halfMaskSelectNibbleProgram);
    g_halfMaskSelectNibbleProgram = 0;
  }
  if (g_halfIfEqPickNibbleProgram) {
    glDeleteProgram(g_halfIfEqPickNibbleProgram);
    g_halfIfEqPickNibbleProgram = 0;
  }
  if (g_halfIfNePickNibbleProgram) {
    glDeleteProgram(g_halfIfNePickNibbleProgram);
    g_halfIfNePickNibbleProgram = 0;
  }
  if (g_halfThresholdPickNibbleProgram) {
    glDeleteProgram(g_halfThresholdPickNibbleProgram);
    g_halfThresholdPickNibbleProgram = 0;
  }
  if (g_halfModMulNibbleProgram) {
    glDeleteProgram(g_halfModMulNibbleProgram);
    g_halfModMulNibbleProgram = 0;
  }
  if (g_halfModAddNibbleProgram) {
    glDeleteProgram(g_halfModAddNibbleProgram);
    g_halfModAddNibbleProgram = 0;
  }
  if (g_halfModSubNibbleProgram) {
    glDeleteProgram(g_halfModSubNibbleProgram);
    g_halfModSubNibbleProgram = 0;
  }
  if (g_halfCeilDivNibbleProgram) {
    glDeleteProgram(g_halfCeilDivNibbleProgram);
    g_halfCeilDivNibbleProgram = 0;
  }
  if (g_halfFloorDivNibbleProgram) {
    glDeleteProgram(g_halfFloorDivNibbleProgram);
    g_halfFloorDivNibbleProgram = 0;
  }
  if (g_halfRoundDivNibbleProgram) {
    glDeleteProgram(g_halfRoundDivNibbleProgram);
    g_halfRoundDivNibbleProgram = 0;
  }
  if (g_halfRemNibbleProgram) {
    glDeleteProgram(g_halfRemNibbleProgram);
    g_halfRemNibbleProgram = 0;
  }
  if (g_halfShlWrapNibbleProgram) {
    glDeleteProgram(g_halfShlWrapNibbleProgram);
    g_halfShlWrapNibbleProgram = 0;
  }
  if (g_halfShrWrapNibbleProgram) {
    glDeleteProgram(g_halfShrWrapNibbleProgram);
    g_halfShrWrapNibbleProgram = 0;
  }
  if (g_halfFunnelShiftNibbleProgram) {
    glDeleteProgram(g_halfFunnelShiftNibbleProgram);
    g_halfFunnelShiftNibbleProgram = 0;
  }
  if (g_halfRotlWrapNibbleProgram) {
    glDeleteProgram(g_halfRotlWrapNibbleProgram);
    g_halfRotlWrapNibbleProgram = 0;
  }
  if (g_halfRotrWrapNibbleProgram) {
    glDeleteProgram(g_halfRotrWrapNibbleProgram);
    g_halfRotrWrapNibbleProgram = 0;
  }
  if (g_halfBitPairSwapNibbleProgram) {
    glDeleteProgram(g_halfBitPairSwapNibbleProgram);
    g_halfBitPairSwapNibbleProgram = 0;
  }
  if (g_halfNibbleMirrorProgram) {
    glDeleteProgram(g_halfNibbleMirrorProgram);
    g_halfNibbleMirrorProgram = 0;
  }
  if (g_halfXorShiftNibbleProgram) {
    glDeleteProgram(g_halfXorShiftNibbleProgram);
    g_halfXorShiftNibbleProgram = 0;
  }
  if (g_halfAddCarryFillNibbleProgram) {
    glDeleteProgram(g_halfAddCarryFillNibbleProgram);
    g_halfAddCarryFillNibbleProgram = 0;
  }
  if (g_halfSubBorrowFillNibbleProgram) {
    glDeleteProgram(g_halfSubBorrowFillNibbleProgram);
    g_halfSubBorrowFillNibbleProgram = 0;
  }
  if (g_halfMulOverflowFillNibbleProgram) {
    glDeleteProgram(g_halfMulOverflowFillNibbleProgram);
    g_halfMulOverflowFillNibbleProgram = 0;
  }
  if (g_halfInterleaveLowNibbleProgram) {
    glDeleteProgram(g_halfInterleaveLowNibbleProgram);
    g_halfInterleaveLowNibbleProgram = 0;
  }
  if (g_halfDeinterleaveEvenNibbleProgram) {
    glDeleteProgram(g_halfDeinterleaveEvenNibbleProgram);
    g_halfDeinterleaveEvenNibbleProgram = 0;
  }
  if (g_halfDeinterleaveOddNibbleProgram) {
    glDeleteProgram(g_halfDeinterleaveOddNibbleProgram);
    g_halfDeinterleaveOddNibbleProgram = 0;
  }
  if (g_halfBitDepositNibbleProgram) {
    glDeleteProgram(g_halfBitDepositNibbleProgram);
    g_halfBitDepositNibbleProgram = 0;
  }
  if (g_halfBitExtractNibbleProgram) {
    glDeleteProgram(g_halfBitExtractNibbleProgram);
    g_halfBitExtractNibbleProgram = 0;
  }
  if (g_halfReversePairsNibbleProgram) {
    glDeleteProgram(g_halfReversePairsNibbleProgram);
    g_halfReversePairsNibbleProgram = 0;
  }
  if (g_halfSatShlNibbleProgram) {
    glDeleteProgram(g_halfSatShlNibbleProgram);
    g_halfSatShlNibbleProgram = 0;
  }
  if (g_halfRoundShrNibbleProgram) {
    glDeleteProgram(g_halfRoundShrNibbleProgram);
    g_halfRoundShrNibbleProgram = 0;
  }
  if (g_halfMinParamNibbleProgram) {
    glDeleteProgram(g_halfMinParamNibbleProgram);
    g_halfMinParamNibbleProgram = 0;
  }
  if (g_halfAvgTruncNibbleProgram) {
    glDeleteProgram(g_halfAvgTruncNibbleProgram);
    g_halfAvgTruncNibbleProgram = 0;
  }
  if (g_halfMaxParamNibbleProgram) {
    glDeleteProgram(g_halfMaxParamNibbleProgram);
    g_halfMaxParamNibbleProgram = 0;
  }
  if (g_halfAbsDiffParamNibbleProgram) {
    glDeleteProgram(g_halfAbsDiffParamNibbleProgram);
    g_halfAbsDiffParamNibbleProgram = 0;
  }
  if (g_halfMulHiNibbleProgram) {
    glDeleteProgram(g_halfMulHiNibbleProgram);
    g_halfMulHiNibbleProgram = 0;
  }
  if (g_halfSquareNibbleProgram) {
    glDeleteProgram(g_halfSquareNibbleProgram);
    g_halfSquareNibbleProgram = 0;
  }
  if (g_halfIsOneFillNibbleProgram) {
    glDeleteProgram(g_halfIsOneFillNibbleProgram);
    g_halfIsOneFillNibbleProgram = 0;
  }
  if (g_halfRevBitsNibbleProgram) {
    glDeleteProgram(g_halfRevBitsNibbleProgram);
    g_halfRevBitsNibbleProgram = 0;
  }
  if (g_halfCubeNibbleProgram) {
    glDeleteProgram(g_halfCubeNibbleProgram);
    g_halfCubeNibbleProgram = 0;
  }
  if (g_halfSatSquareNibbleProgram) {
    glDeleteProgram(g_halfSatSquareNibbleProgram);
    g_halfSatSquareNibbleProgram = 0;
  }
  if (g_halfOnesCompNibbleProgram) {
    glDeleteProgram(g_halfOnesCompNibbleProgram);
    g_halfOnesCompNibbleProgram = 0;
  }
  if (g_halfTwosCompNibbleProgram) {
    glDeleteProgram(g_halfTwosCompNibbleProgram);
    g_halfTwosCompNibbleProgram = 0;
  }
  if (g_halfIncNibbleProgram) {
    glDeleteProgram(g_halfIncNibbleProgram);
    g_halfIncNibbleProgram = 0;
  }
  if (g_halfToggleBitNibbleProgram) {
    glDeleteProgram(g_halfToggleBitNibbleProgram);
    g_halfToggleBitNibbleProgram = 0;
  }
  if (g_halfDecNibbleProgram) {
    glDeleteProgram(g_halfDecNibbleProgram);
    g_halfDecNibbleProgram = 0;
  }
  if (g_halfSetBitNibbleProgram) {
    glDeleteProgram(g_halfSetBitNibbleProgram);
    g_halfSetBitNibbleProgram = 0;
  }
  if (g_halfClearBitNibbleProgram) {
    glDeleteProgram(g_halfClearBitNibbleProgram);
    g_halfClearBitNibbleProgram = 0;
  }
  if (g_halfTestBitNibbleProgram) {
    glDeleteProgram(g_halfTestBitNibbleProgram);
    g_halfTestBitNibbleProgram = 0;
  }
  if (g_halfExtractBitNibbleProgram) {
    glDeleteProgram(g_halfExtractBitNibbleProgram);
    g_halfExtractBitNibbleProgram = 0;
  }
  if (g_halfKeepLowBitsNibbleProgram) {
    glDeleteProgram(g_halfKeepLowBitsNibbleProgram);
    g_halfKeepLowBitsNibbleProgram = 0;
  }
  if (g_halfAndNotNibbleProgram) {
    glDeleteProgram(g_halfAndNotNibbleProgram);
    g_halfAndNotNibbleProgram = 0;
  }
  if (g_halfOrNotNibbleProgram) {
    glDeleteProgram(g_halfOrNotNibbleProgram);
    g_halfOrNotNibbleProgram = 0;
  }
  if (g_halfXorNotNibbleProgram) {
    glDeleteProgram(g_halfXorNotNibbleProgram);
    g_halfXorNotNibbleProgram = 0;
  }
  if (g_halfKeepHighBitsNibbleProgram) {
    glDeleteProgram(g_halfKeepHighBitsNibbleProgram);
    g_halfKeepHighBitsNibbleProgram = 0;
  }
  if (g_halfScatterLsbNibbleProgram) {
    glDeleteProgram(g_halfScatterLsbNibbleProgram);
    g_halfScatterLsbNibbleProgram = 0;
  }
  if (g_halfInsertBitNibbleProgram) {
    glDeleteProgram(g_halfInsertBitNibbleProgram);
    g_halfInsertBitNibbleProgram = 0;
  }
  if (g_halfAvgRoundNibbleProgram) {
    glDeleteProgram(g_halfAvgRoundNibbleProgram);
    g_halfAvgRoundNibbleProgram = 0;
  }
  if (g_halfMulLoNibbleProgram) {
    glDeleteProgram(g_halfMulLoNibbleProgram);
    g_halfMulLoNibbleProgram = 0;
  }
  if (g_halfAddSatParamNibbleProgram) {
    glDeleteProgram(g_halfAddSatParamNibbleProgram);
    g_halfAddSatParamNibbleProgram = 0;
  }
  if (g_halfSubSatParamNibbleProgram) {
    glDeleteProgram(g_halfSubSatParamNibbleProgram);
    g_halfSubSatParamNibbleProgram = 0;
  }
  if (g_halfNextMultipleNibbleProgram) {
    glDeleteProgram(g_halfNextMultipleNibbleProgram);
    g_halfNextMultipleNibbleProgram = 0;
  }
  if (g_halfPrevMultipleNibbleProgram) {
    glDeleteProgram(g_halfPrevMultipleNibbleProgram);
    g_halfPrevMultipleNibbleProgram = 0;
  }
  if (g_halfMulSatNibbleProgram) {
    glDeleteProgram(g_halfMulSatNibbleProgram);
    g_halfMulSatNibbleProgram = 0;
  }
  if (g_halfStepNibbleProgram) {
    glDeleteProgram(g_halfStepNibbleProgram);
    g_halfStepNibbleProgram = 0;
  }
  if (g_halfGateNibbleProgram) {
    glDeleteProgram(g_halfGateNibbleProgram);
    g_halfGateNibbleProgram = 0;
  }
  if (g_halfPassLtNibbleProgram) {
    glDeleteProgram(g_halfPassLtNibbleProgram);
    g_halfPassLtNibbleProgram = 0;
  }
  if (g_halfPassGtNibbleProgram) {
    glDeleteProgram(g_halfPassGtNibbleProgram);
    g_halfPassGtNibbleProgram = 0;
  }
  if (g_halfStepLtNibbleProgram) {
    glDeleteProgram(g_halfStepLtNibbleProgram);
    g_halfStepLtNibbleProgram = 0;
  }
  if (g_halfPassLeNibbleProgram) {
    glDeleteProgram(g_halfPassLeNibbleProgram);
    g_halfPassLeNibbleProgram = 0;
  }
  if (g_halfStepGtNibbleProgram) {
    glDeleteProgram(g_halfStepGtNibbleProgram);
    g_halfStepGtNibbleProgram = 0;
  }
  if (g_halfStepLeNibbleProgram) {
    glDeleteProgram(g_halfStepLeNibbleProgram);
    g_halfStepLeNibbleProgram = 0;
  }
  if (g_halfPassEqNibbleProgram) {
    glDeleteProgram(g_halfPassEqNibbleProgram);
    g_halfPassEqNibbleProgram = 0;
  }
  if (g_halfPassNeNibbleProgram) {
    glDeleteProgram(g_halfPassNeNibbleProgram);
    g_halfPassNeNibbleProgram = 0;
  }
  if (g_halfStepNeNibbleProgram) {
    glDeleteProgram(g_halfStepNeNibbleProgram);
    g_halfStepNeNibbleProgram = 0;
  }
  if (g_halfStepEqNibbleProgram) {
    glDeleteProgram(g_halfStepEqNibbleProgram);
    g_halfStepEqNibbleProgram = 0;
  }
  if (g_halfMirrorNibbleProgram) {
    glDeleteProgram(g_halfMirrorNibbleProgram);
    g_halfMirrorNibbleProgram = 0;
  }
  if (g_halfSatMirrorNibbleProgram) {
    glDeleteProgram(g_halfSatMirrorNibbleProgram);
    g_halfSatMirrorNibbleProgram = 0;
  }
  if (g_halfScale15NibbleProgram) {
    glDeleteProgram(g_halfScale15NibbleProgram);
    g_halfScale15NibbleProgram = 0;
  }
  if (g_halfInvScale15NibbleProgram) {
    glDeleteProgram(g_halfInvScale15NibbleProgram);
    g_halfInvScale15NibbleProgram = 0;
  }
  if (g_halfSquareDiffNibbleProgram) {
    glDeleteProgram(g_halfSquareDiffNibbleProgram);
    g_halfSquareDiffNibbleProgram = 0;
  }
  if (g_halfSameSignNibbleProgram) {
    glDeleteProgram(g_halfSameSignNibbleProgram);
    g_halfSameSignNibbleProgram = 0;
  }
  if (g_halfDiffSignNibbleProgram) {
    glDeleteProgram(g_halfDiffSignNibbleProgram);
    g_halfDiffSignNibbleProgram = 0;
  }
  if (g_halfParityMatchNibbleProgram) {
    glDeleteProgram(g_halfParityMatchNibbleProgram);
    g_halfParityMatchNibbleProgram = 0;
  }
  if (g_halfSignCopyNibbleProgram) {
    glDeleteProgram(g_halfSignCopyNibbleProgram);
    g_halfSignCopyNibbleProgram = 0;
  }
  if (g_halfMagnitudeNibbleProgram) {
    glDeleteProgram(g_halfMagnitudeNibbleProgram);
    g_halfMagnitudeNibbleProgram = 0;
  }
  if (g_halfNegIfSignNibbleProgram) {
    glDeleteProgram(g_halfNegIfSignNibbleProgram);
    g_halfNegIfSignNibbleProgram = 0;
  }
  if (g_halfIsqrtNibbleProgram) {
    glDeleteProgram(g_halfIsqrtNibbleProgram);
    g_halfIsqrtNibbleProgram = 0;
  }
  if (g_halfPow2FillNibbleProgram) {
    glDeleteProgram(g_halfPow2FillNibbleProgram);
    g_halfPow2FillNibbleProgram = 0;
  }
  if (g_halfLog2FloorNibbleProgram) {
    glDeleteProgram(g_halfLog2FloorNibbleProgram);
    g_halfLog2FloorNibbleProgram = 0;
  }
  if (g_halfCeilPow2NibbleProgram) {
    glDeleteProgram(g_halfCeilPow2NibbleProgram);
    g_halfCeilPow2NibbleProgram = 0;
  }
  if (g_halfFloorPow2NibbleProgram) {
    glDeleteProgram(g_halfFloorPow2NibbleProgram);
    g_halfFloorPow2NibbleProgram = 0;
  }
  if (g_halfToggleLowNibbleProgram) {
    glDeleteProgram(g_halfToggleLowNibbleProgram);
    g_halfToggleLowNibbleProgram = 0;
  }
  if (g_halfAsrNibbleProgram) {
    glDeleteProgram(g_halfAsrNibbleProgram);
    g_halfAsrNibbleProgram = 0;
  }
  if (g_halfMod3NibbleProgram) {
    glDeleteProgram(g_halfMod3NibbleProgram);
    g_halfMod3NibbleProgram = 0;
  }
  if (g_halfMod5NibbleProgram) {
    glDeleteProgram(g_halfMod5NibbleProgram);
    g_halfMod5NibbleProgram = 0;
  }
  if (g_halfGcdNibbleProgram) {
    glDeleteProgram(g_halfGcdNibbleProgram);
    g_halfGcdNibbleProgram = 0;
  }
  if (g_halfLcmNibbleProgram) {
    glDeleteProgram(g_halfLcmNibbleProgram);
    g_halfLcmNibbleProgram = 0;
  }
  if (g_halfCoprimeFillNibbleProgram) {
    glDeleteProgram(g_halfCoprimeFillNibbleProgram);
    g_halfCoprimeFillNibbleProgram = 0;
  }
  if (g_halfIsDivisibleNibbleProgram) {
    glDeleteProgram(g_halfIsDivisibleNibbleProgram);
    g_halfIsDivisibleNibbleProgram = 0;
  }
  if (g_halfShareNibbleProgram) {
    glDeleteProgram(g_halfShareNibbleProgram);
    g_halfShareNibbleProgram = 0;
  }
  if (g_halfReduceNibbleProgram) {
    glDeleteProgram(g_halfReduceNibbleProgram);
    g_halfReduceNibbleProgram = 0;
  }
  if (g_halfBitAndFillNibbleProgram) {
    glDeleteProgram(g_halfBitAndFillNibbleProgram);
    g_halfBitAndFillNibbleProgram = 0;
  }
  if (g_halfSubsetMaskNibbleProgram) {
    glDeleteProgram(g_halfSubsetMaskNibbleProgram);
    g_halfSubsetMaskNibbleProgram = 0;
  }
  if (g_halfSupersetMaskNibbleProgram) {
    glDeleteProgram(g_halfSupersetMaskNibbleProgram);
    g_halfSupersetMaskNibbleProgram = 0;
  }
  if (g_halfHammingNibbleProgram) {
    glDeleteProgram(g_halfHammingNibbleProgram);
    g_halfHammingNibbleProgram = 0;
  }
  if (g_halfIntersectPopNibbleProgram) {
    glDeleteProgram(g_halfIntersectPopNibbleProgram);
    g_halfIntersectPopNibbleProgram = 0;
  }
  if (g_halfUnionPopNibbleProgram) {
    glDeleteProgram(g_halfUnionPopNibbleProgram);
    g_halfUnionPopNibbleProgram = 0;
  }
  if (g_halfDisjointFillNibbleProgram) {
    glDeleteProgram(g_halfDisjointFillNibbleProgram);
    g_halfDisjointFillNibbleProgram = 0;
  }
  if (g_halfEqualPopNibbleProgram) {
    glDeleteProgram(g_halfEqualPopNibbleProgram);
    g_halfEqualPopNibbleProgram = 0;
  }
  if (g_halfGtPopNibbleProgram) {
    glDeleteProgram(g_halfGtPopNibbleProgram);
    g_halfGtPopNibbleProgram = 0;
  }
  if (g_halfLtPopNibbleProgram) {
    glDeleteProgram(g_halfLtPopNibbleProgram);
    g_halfLtPopNibbleProgram = 0;
  }
  if (g_halfGePopNibbleProgram) {
    glDeleteProgram(g_halfGePopNibbleProgram);
    g_halfGePopNibbleProgram = 0;
  }
  if (g_halfLePopNibbleProgram) {
    glDeleteProgram(g_halfLePopNibbleProgram);
    g_halfLePopNibbleProgram = 0;
  }
  if (g_halfAvgBitsNibbleProgram) {
    glDeleteProgram(g_halfAvgBitsNibbleProgram);
    g_halfAvgBitsNibbleProgram = 0;
  }
  if (g_halfMaxPopPickNibbleProgram) {
    glDeleteProgram(g_halfMaxPopPickNibbleProgram);
    g_halfMaxPopPickNibbleProgram = 0;
  }
  if (g_halfMinPopPickNibbleProgram) {
    glDeleteProgram(g_halfMinPopPickNibbleProgram);
    g_halfMinPopPickNibbleProgram = 0;
  }
  if (g_halfPopDeltaNibbleProgram) {
    glDeleteProgram(g_halfPopDeltaNibbleProgram);
    g_halfPopDeltaNibbleProgram = 0;
  }
  if (g_halfPopSumNibbleProgram) {
    glDeleteProgram(g_halfPopSumNibbleProgram);
    g_halfPopSumNibbleProgram = 0;
  }
  if (g_halfPopParityFillNibbleProgram) {
    glDeleteProgram(g_halfPopParityFillNibbleProgram);
    g_halfPopParityFillNibbleProgram = 0;
  }
  if (g_halfPopSubSatNibbleProgram) {
    glDeleteProgram(g_halfPopSubSatNibbleProgram);
    g_halfPopSubSatNibbleProgram = 0;
  }
  if (g_halfPopMulNibbleProgram) {
    glDeleteProgram(g_halfPopMulNibbleProgram);
    g_halfPopMulNibbleProgram = 0;
  }
  if (g_halfEvenPopFillNibbleProgram) {
    glDeleteProgram(g_halfEvenPopFillNibbleProgram);
    g_halfEvenPopFillNibbleProgram = 0;
  }
  if (g_halfNePopFillNibbleProgram) {
    glDeleteProgram(g_halfNePopFillNibbleProgram);
    g_halfNePopFillNibbleProgram = 0;
  }
  if (g_halfPopMinNibbleProgram) {
    glDeleteProgram(g_halfPopMinNibbleProgram);
    g_halfPopMinNibbleProgram = 0;
  }
  if (g_halfPopMaxNibbleProgram) {
    glDeleteProgram(g_halfPopMaxNibbleProgram);
    g_halfPopMaxNibbleProgram = 0;
  }
  if (g_halfOddPopFillNibbleProgram) {
    glDeleteProgram(g_halfOddPopFillNibbleProgram);
    g_halfOddPopFillNibbleProgram = 0;
  }
  if (g_halfPopMod3NibbleProgram) {
    glDeleteProgram(g_halfPopMod3NibbleProgram);
    g_halfPopMod3NibbleProgram = 0;
  }
  if (g_halfMaj3FillNibbleProgram) {
    glDeleteProgram(g_halfMaj3FillNibbleProgram);
    g_halfMaj3FillNibbleProgram = 0;
  }
  if (g_halfZeroPopFillNibbleProgram) {
    glDeleteProgram(g_halfZeroPopFillNibbleProgram);
    g_halfZeroPopFillNibbleProgram = 0;
  }
  if (g_halfFullPopFillNibbleProgram) {
    glDeleteProgram(g_halfFullPopFillNibbleProgram);
    g_halfFullPopFillNibbleProgram = 0;
  }
  if (g_halfPopEqCountFillNibbleProgram) {
    glDeleteProgram(g_halfPopEqCountFillNibbleProgram);
    g_halfPopEqCountFillNibbleProgram = 0;
  }
  if (g_terrainFieldMax2Program) {
    glDeleteProgram(g_terrainFieldMax2Program);
    g_terrainFieldMax2Program = 0;
  }
  if (g_terrainFieldMin2Program) {
    glDeleteProgram(g_terrainFieldMin2Program);
    g_terrainFieldMin2Program = 0;
  }
  if (g_terrainFieldClampU16Program) {
    glDeleteProgram(g_terrainFieldClampU16Program);
    g_terrainFieldClampU16Program = 0;
  }
  if (g_biomeIdBucketProgram) {
    glDeleteProgram(g_biomeIdBucketProgram);
    g_biomeIdBucketProgram = 0;
  }
  if (g_context) {
    SDL_GL_DestroyContext(g_context);
    g_context = nullptr;
  }
  if (g_window) {
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
  }
  if (g_claimedSiblingToken.valid()) {
    GlShareDonorRegistry::notifyClaimedSiblingDestroyed(g_claimedSiblingToken);
    g_claimedSiblingToken = {};
  }
  g_shareSyncWired = false;
}

bool createContext(std::string& failure) {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    failure = strf("SDL_Init(VIDEO) failed: {}", SDL_GetError());
    return false;
  }

  g_shareSyncWired = false;
  g_claimedSiblingToken = {};
  bool usedSharedSibling = false;

  // Prefer Application-created SHARE_WITH sibling (MakeCurrent handoff to owner thread).
  if (auto token = GlShareDonorRegistry::activeToken()) {
    if (auto sibling = GlShareDonorRegistry::claimSharedSibling(*token)) {
      g_window = (SDL_Window*)sibling->window;
      g_context = (SDL_GLContext)sibling->context;
      g_claimedSiblingToken = *token;
      g_shareSyncWired = true;
      usedSharedSibling = true;
      g_info.contextMajor = 0;
      g_info.contextMinor = 0;
      if (!SDL_GL_MakeCurrent(g_window, g_context)) {
        failure = strf("SDL_GL_MakeCurrent(shared sibling) failed: {}", SDL_GetError());
        SDL_GL_DestroyContext(g_context);
        SDL_DestroyWindow(g_window);
        g_context = nullptr;
        g_window = nullptr;
        GlShareDonorRegistry::notifyClaimedSiblingDestroyed(g_claimedSiblingToken);
        g_claimedSiblingToken = {};
        g_shareSyncWired = false;
        return false;
      }
      Logger::info(
          "WorldGenerationComputeGl: SHARE_WITH sibling claimed on WorldThread; "
          "share_sync={}; rendererShareSupported stays false; status='{}'",
          GlShareDonorRegistry::shareSyncClaimState(), GlShareDonorRegistry::status());
    }
  }

  if (!usedSharedSibling) {
    g_window = SDL_CreateWindow("worldgen-gl-compute-probe", 64, 64,
        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!g_window) {
      failure = strf("SDL_CreateWindow failed: {}", SDL_GetError());
      return false;
    }

    static const std::pair<int, int> versions[] = {
        {4, 6}, {4, 5}, {4, 4}, {4, 3}};
    for (auto const& ver : versions) {
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, ver.first);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, ver.second);
      SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
      g_context = SDL_GL_CreateContext(g_window);
      if (g_context) {
        g_info.contextMajor = ver.first;
        g_info.contextMinor = ver.second;
        break;
      }
    }
    if (!g_context) {
      failure = strf("SDL_GL_CreateContext failed (need GL 4.3+): {}", SDL_GetError());
      destroyContextUnlocked();
      return false;
    }
    if (!SDL_GL_MakeCurrent(g_window, g_context)) {
      failure = strf("SDL_GL_MakeCurrent failed: {}", SDL_GetError());
      destroyContextUnlocked();
      return false;
    }
  }

  glewExperimental = GL_TRUE;
  GLenum glewResult = glewInit();
  if (glewResult != GLEW_OK && glewResult != GLEW_ERROR_NO_GLX_DISPLAY) {
    failure = strf("glewInit failed: {}", (char const*)glewGetErrorString(glewResult));
    destroyContextUnlocked();
    return false;
  }
  clearGlErrors();

  auto asCStr = [](GLubyte const* p) -> char const* {
    return p ? (char const*)p : "";
  };
  g_version = asCStr(glGetString(GL_VERSION));
  g_vendor = asCStr(glGetString(GL_VENDOR));
  g_renderer = asCStr(glGetString(GL_RENDERER));
  g_glsl = asCStr(glGetString(GL_SHADING_LANGUAGE_VERSION));
  g_info.glVersion = g_version.c_str();
  g_info.glVendor = g_vendor.c_str();
  g_info.glRenderer = g_renderer.c_str();
  g_info.glslVersion = g_glsl.c_str();
  g_info.contextCreated = true;

  bool compute = (GLEW_VERSION_4_3 != 0) || (GLEW_ARB_compute_shader != 0);
  if (!compute || !glDispatchCompute || !glFenceSync || !glBindBufferBase) {
    failure = "OpenGL compute entry points unavailable (need 4.3+ or ARB_compute_shader)";
    destroyContextUnlocked();
    return false;
  }

  std::string shaderError;
  auto requireProgram = [&](GLuint& slot, char const* source, char const* label) -> bool {
    slot = compileComputeProgram(source, shaderError);
    if (!slot) {
      failure = strf("{} shader failed: {}", label, shaderError);
      destroyContextUnlocked();
      return false;
    }
    return true;
  };
  if (!requireProgram(g_xorProgram, XorShader, "DenseUint32Xor")
      || !requireProgram(g_addProgram, AddShader, "DenseUint32Add")
      || !requireProgram(g_andProgram, AndShader, "DenseUint32And")
      || !requireProgram(g_orProgram, OrShader, "DenseUint32Or")
      || !requireProgram(g_mulProgram, MulShader, "DenseUint32Mul")
      || !requireProgram(g_minProgram, MinShader, "DenseUint32Min")
      || !requireProgram(g_maxProgram, MaxShader, "DenseUint32Max")
      || !requireProgram(g_subProgram, SubShader, "DenseUint32Sub")
      || !requireProgram(g_shlProgram, ShlShader, "DenseUint32Shl")
      || !requireProgram(g_shrProgram, ShrShader, "DenseUint32Shr")
      || !requireProgram(g_rotlProgram, RotlShader, "DenseUint32Rotl")
      || !requireProgram(g_rotrProgram, RotrShader, "DenseUint32Rotr")
      || !requireProgram(g_notProgram, NotShader, "DenseUint32Not")
      || !requireProgram(g_clzProgram, ClzShader, "DenseUint32Clz")
      || !requireProgram(g_ctzProgram, CtzShader, "DenseUint32Ctz")
      || !requireProgram(g_popcountProgram, PopcountShader, "DenseUint32Popcount")
      || !requireProgram(g_eqProgram, EqShader, "DenseUint32Eq")
      || !requireProgram(g_neProgram, NeShader, "DenseUint32Ne")
      || !requireProgram(g_bitReverseProgram, BitReverseShader, "DenseUint32BitReverse")
      || !requireProgram(g_ltProgram, LtShader, "DenseUint32Lt")
      || !requireProgram(g_leuProgram, LeuShader, "DenseUint32Leu")
      || !requireProgram(g_absDiffProgram, AbsDiffShader, "DenseUint32AbsDiff")
      || !requireProgram(g_gtProgram, GtShader, "DenseUint32Gt")
      || !requireProgram(g_geuProgram, GeuShader, "DenseUint32Geu")
      || !requireProgram(g_xnorProgram, XnorShader, "DenseUint32Xnor")
      || !requireProgram(g_nandProgram, NandShader, "DenseUint32Nand")
      || !requireProgram(g_norProgram, NorShader, "DenseUint32Nor")
      || !requireProgram(g_mulHiProgram, MulHiShader, "DenseUint32MulHi")
      || !requireProgram(g_andNotProgram, AndNotShader, "DenseUint32AndNot")
      || !requireProgram(g_satAddProgram, SatAddShader, "DenseUint32SatAdd")
      || !requireProgram(g_satSubProgram, SatSubShader, "DenseUint32SatSub")
      || !requireProgram(g_orNotProgram, OrNotShader, "DenseUint32OrNot")
      || !requireProgram(g_avgProgram, AvgShader, "DenseUint32Avg")
      || !requireProgram(g_isPow2Program, IsPow2Shader, "DenseUint32IsPow2")
      || !requireProgram(g_bswapProgram, BswapShader, "DenseUint32Bswap")
      || !requireProgram(g_parityProgram, ParityShader, "DenseUint32Parity")
      || !requireProgram(g_bitTestProgram, BitTestShader, "DenseUint32BitTest")
      || !requireProgram(g_hasZeroByteProgram, HasZeroByteShader, "DenseUint32HasZeroByte")
      || !requireProgram(g_nextPow2Program, NextPow2Shader, "DenseUint32NextPow2")
      || !requireProgram(g_maskLowProgram, MaskLowShader, "DenseUint32MaskLow")
      || !requireProgram(g_ilog2Program, Ilog2Shader, "DenseUint32Ilog2")
      || !requireProgram(g_broadcastByteProgram, BroadcastByteShader, "DenseUint32BroadcastByte")
      || !requireProgram(g_byteSumProgram, ByteSumShader, "DenseUint32ByteSum")
      || !requireProgram(g_sext8Program, Sext8Shader, "DenseUint32Sext8")
      || !requireProgram(g_sext16Program, Sext16Shader, "DenseUint32Sext16")
      || !requireProgram(g_extractByteProgram, ExtractByteShader, "DenseUint32ExtractByte")
      || !requireProgram(g_bitSetProgram, BitSetShader, "DenseUint32BitSet")
      || !requireProgram(g_bitClearProgram, BitClearShader, "DenseUint32BitClear")
      || !requireProgram(g_bitToggleProgram, BitToggleShader, "DenseUint32BitToggle")
      || !requireProgram(g_negProgram, NegShader, "DenseUint32Neg")
      || !requireProgram(g_absProgram, AbsShader, "DenseUint32Abs")
      || !requireProgram(g_rolBytesProgram, RolBytesShader, "DenseUint32RolBytes")
      || !requireProgram(g_rorBytesProgram, RorBytesShader, "DenseUint32RorBytes")
      || !requireProgram(g_signMaskProgram, SignMaskShader, "DenseUint32SignMask")
      || !requireProgram(g_isZeroProgram, IsZeroShader, "DenseUint32IsZero")
      || !requireProgram(g_isNonzeroProgram, IsNonzeroShader, "DenseUint32IsNonzero")
      || !requireProgram(g_maskHighProgram, MaskHighShader, "DenseUint32MaskHigh")
      || !requireProgram(g_satMulProgram, SatMulShader, "DenseUint32SatMul")
      || !requireProgram(g_swapHalvesProgram, SwapHalvesShader, "DenseUint32SwapHalves")
      || !requireProgram(g_cloProgram, CloShader, "DenseUint32Clo")
      || !requireProgram(g_ctoProgram, CtoShader, "DenseUint32Cto")
      || !requireProgram(g_reverseNibblesProgram, ReverseNibblesShader, "DenseUint32ReverseNibbles")
      || !requireProgram(g_byteMaxProgram, ByteMaxShader, "DenseUint32ByteMax")
      || !requireProgram(g_byteMinProgram, ByteMinShader, "DenseUint32ByteMin")
      || !requireProgram(g_dupLow16Program, DupLow16Shader, "DenseUint32DupLow16")
      || !requireProgram(g_dupHigh16Program, DupHigh16Shader, "DenseUint32DupHigh16")
      || !requireProgram(g_reverseBitsInBytesProgram, ReverseBitsInBytesShader,
            "DenseUint32ReverseBitsInBytes")
      || !requireProgram(g_isolateLsbProgram, IsolateLsbShader, "DenseUint32IsolateLsb")
      || !requireProgram(g_isolateMsbProgram, IsolateMsbShader, "DenseUint32IsolateMsb")
      || !requireProgram(g_lsbMaskProgram, LsbMaskShader, "DenseUint32LsbMask")
      || !requireProgram(g_clearLsbProgram, ClearLsbShader, "DenseUint32ClearLsb")
      || !requireProgram(g_grayEncodeProgram, GrayEncodeShader, "DenseUint32GrayEncode")
      || !requireProgram(g_grayDecodeProgram, GrayDecodeShader, "DenseUint32GrayDecode")
      || !requireProgram(g_smearLsbProgram, SmearLsbShader, "DenseUint32SmearLsb")
      || !requireProgram(g_clearMsbProgram, ClearMsbShader, "DenseUint32ClearMsb")
      || !requireProgram(g_byteXorProgram, ByteXorShader, "DenseUint32ByteXor")
      || !requireProgram(g_smearMsbProgram, SmearMsbShader, "DenseUint32SmearMsb")
      || !requireProgram(g_byteOrProgram, ByteOrShader, "DenseUint32ByteOr")
      || !requireProgram(g_byteAndProgram, ByteAndShader, "DenseUint32ByteAnd")
      || !requireProgram(g_keepOddBitsProgram, KeepOddBitsShader, "DenseUint32KeepOddBits")
      || !requireProgram(g_keepEvenBitsProgram, KeepEvenBitsShader, "DenseUint32KeepEvenBits")
      || !requireProgram(g_swapAdjacentBitsProgram, SwapAdjacentBitsShader,
            "DenseUint32SwapAdjacentBits")
      || !requireProgram(g_compressOddBitsProgram, CompressOddBitsShader,
            "DenseUint32CompressOddBits")
      || !requireProgram(g_compressEvenBitsProgram, CompressEvenBitsShader,
            "DenseUint32CompressEvenBits")
      || !requireProgram(g_expandLow16ToOddProgram, ExpandLow16ToOddShader,
            "DenseUint32ExpandLow16ToOdd")
      || !requireProgram(g_expandLow16ToEvenProgram, ExpandLow16ToEvenShader,
            "DenseUint32ExpandLow16ToEven")
      || !requireProgram(g_interleaveHalvesProgram, InterleaveHalvesShader,
            "DenseUint32InterleaveHalves")
      || !requireProgram(g_deinterleaveHalvesProgram, DeinterleaveHalvesShader,
            "DenseUint32DeinterleaveHalves")
      || !requireProgram(g_nibbleXorProgram, NibbleXorShader, "DenseUint32NibbleXor")
      || !requireProgram(g_nibbleOrProgram, NibbleOrShader, "DenseUint32NibbleOr")
      || !requireProgram(g_nibbleAndProgram, NibbleAndShader, "DenseUint32NibbleAnd")
      || !requireProgram(g_nibbleSumProgram, NibbleSumShader, "DenseUint32NibbleSum")
      || !requireProgram(g_nibbleMaxProgram, NibbleMaxShader, "DenseUint32NibbleMax")
      || !requireProgram(g_nibbleMinProgram, NibbleMinShader, "DenseUint32NibbleMin")
      || !requireProgram(g_extractNibbleProgram, ExtractNibbleShader, "DenseUint32ExtractNibble")
      || !requireProgram(g_insertNibbleProgram, InsertNibbleShader, "DenseUint32InsertNibble")
      || !requireProgram(g_broadcastNibbleProgram, BroadcastNibbleShader,
            "DenseUint32BroadcastNibble")
      || !requireProgram(g_swapAdjacentNibblesProgram, SwapAdjacentNibblesShader,
            "DenseUint32SwapAdjacentNibbles")
      || !requireProgram(g_rolNibblesProgram, RolNibblesShader, "DenseUint32RolNibbles")
      || !requireProgram(g_rorNibblesProgram, RorNibblesShader, "DenseUint32RorNibbles")
      || !requireProgram(g_hasZeroNibbleProgram, HasZeroNibbleShader, "DenseUint32HasZeroNibble")
      || !requireProgram(g_sextNibbleProgram, SextNibbleShader, "DenseUint32SextNibble")
      || !requireProgram(g_countZeroNibblesProgram, CountZeroNibblesShader,
            "DenseUint32CountZeroNibbles")
      || !requireProgram(g_packLowNibblesProgram, PackLowNibblesShader, "DenseUint32PackLowNibbles")
      || !requireProgram(g_packHighNibblesProgram, PackHighNibblesShader,
            "DenseUint32PackHighNibbles")
      || !requireProgram(g_expandLowNibblesProgram, ExpandLowNibblesShader,
            "DenseUint32ExpandLowNibbles")
      || !requireProgram(g_expandHighNibblesProgram, ExpandHighNibblesShader,
            "DenseUint32ExpandHighNibbles")
      || !requireProgram(g_replaceNibbleProgram, ReplaceNibbleShader, "DenseUint32ReplaceNibble")
      || !requireProgram(g_maskNibblesProgram, MaskNibblesShader, "DenseUint32MaskNibbles")
      || !requireProgram(g_allNibblesEqualProgram, AllNibblesEqualShader,
            "DenseUint32AllNibblesEqual")
      || !requireProgram(g_nibbleRangeProgram, NibbleRangeShader, "DenseUint32NibbleRange")
      || !requireProgram(g_broadcastNibbleAtProgram, BroadcastNibbleAtShader,
            "DenseUint32BroadcastNibbleAt")
      || !requireProgram(g_halfSumProgram, HalfSumShader, "DenseUint32HalfSum")
      || !requireProgram(g_halfMaxProgram, HalfMaxShader, "DenseUint32HalfMax")
      || !requireProgram(g_halfMinProgram, HalfMinShader, "DenseUint32HalfMin")
      || !requireProgram(g_halfXorProgram, HalfXorShader, "DenseUint32HalfXor")
      || !requireProgram(g_halfOrProgram, HalfOrShader, "DenseUint32HalfOr")
      || !requireProgram(g_halfAndProgram, HalfAndShader, "DenseUint32HalfAnd")
      || !requireProgram(g_broadcastHalfProgram, BroadcastHalfShader, "DenseUint32BroadcastHalf")
      || !requireProgram(g_halfEqProgram, HalfEqShader, "DenseUint32HalfEq")
      || !requireProgram(g_halfRangeProgram, HalfRangeShader, "DenseUint32HalfRange")
      || !requireProgram(g_halfLtProgram, HalfLtShader, "DenseUint32HalfLt")
      || !requireProgram(g_halfGtProgram, HalfGtShader, "DenseUint32HalfGt")
      || !requireProgram(g_halfNeProgram, HalfNeShader, "DenseUint32HalfNe")
      || !requireProgram(g_halfLeuProgram, HalfLeuShader, "DenseUint32HalfLeu")
      || !requireProgram(g_halfGeuProgram, HalfGeuShader, "DenseUint32HalfGeu")
      || !requireProgram(g_halfAvgProgram, HalfAvgShader, "DenseUint32HalfAvg")
      || !requireProgram(g_broadcastHighHalfProgram, BroadcastHighHalfShader, "DenseUint32BroadcastHighHalf")
      || !requireProgram(g_halfSubProgram, HalfSubShader, "DenseUint32HalfSub")
      || !requireProgram(g_halfMulProgram, HalfMulShader, "DenseUint32HalfMul")
      || !requireProgram(g_halfSatAddProgram, HalfSatAddShader, "DenseUint32HalfSatAdd")
      || !requireProgram(g_halfSatSubProgram, HalfSatSubShader, "DenseUint32HalfSatSub")
      || !requireProgram(g_halfMulHiProgram, HalfMulHiShader, "DenseUint32HalfMulHi")
      || !requireProgram(g_halfDivProgram, HalfDivShader, "DenseUint32HalfDiv")
      || !requireProgram(g_halfModProgram, HalfModShader, "DenseUint32HalfMod")
      || !requireProgram(g_halfCeilDivProgram, HalfCeilDivShader, "DenseUint32HalfCeilDiv")
      || !requireProgram(g_halfIsDivisibleProgram, HalfIsDivisibleShader, "DenseUint32HalfIsDivisible")
      || !requireProgram(g_halfGcdProgram, HalfGcdShader, "DenseUint32HalfGcd")
      || !requireProgram(g_halfSelectProgram, HalfSelectShader, "DenseUint32HalfSelect")
      || !requireProgram(g_halfLcmProgram, HalfLcmShader, "DenseUint32HalfLcm")
      || !requireProgram(g_halfCoprimeProgram, HalfCoprimeShader, "DenseUint32HalfCoprime")
      || !requireProgram(g_halfAlignUpProgram, HalfAlignUpShader, "DenseUint32HalfAlignUp")
      || !requireProgram(g_halfAlignDownProgram, HalfAlignDownShader, "DenseUint32HalfAlignDown")
      || !requireProgram(g_halfRotlProgram, HalfRotlShader, "DenseUint32HalfRotl")
      || !requireProgram(g_halfRotrProgram, HalfRotrShader, "DenseUint32HalfRotr")
      || !requireProgram(g_halfPopcountProgram, HalfPopcountShader, "DenseUint32HalfPopcount")
      || !requireProgram(g_halfClzProgram, HalfClzShader, "DenseUint32HalfClz")
      || !requireProgram(g_halfCtzProgram, HalfCtzShader, "DenseUint32HalfCtz")
      || !requireProgram(g_halfParityProgram, HalfParityShader, "DenseUint32HalfParity")
      || !requireProgram(g_halfBitReverseProgram, HalfBitReverseShader, "DenseUint32HalfBitReverse")
      || !requireProgram(g_halfBswapProgram, HalfBswapShader, "DenseUint32HalfBswap")
      || !requireProgram(g_halfNotProgram, HalfNotShader, "DenseUint32HalfNot")
      || !requireProgram(g_halfNegProgram, HalfNegShader, "DenseUint32HalfNeg")
      || !requireProgram(g_halfAbsProgram, HalfAbsShader, "DenseUint32HalfAbs")
      || !requireProgram(g_halfSignMaskProgram, HalfSignMaskShader, "DenseUint32HalfSignMask")
      || !requireProgram(g_halfIsZeroProgram, HalfIsZeroShader, "DenseUint32HalfIsZero")
      || !requireProgram(g_halfIsNonzeroProgram, HalfIsNonzeroShader, "DenseUint32HalfIsNonzero")
      || !requireProgram(g_halfCloProgram, HalfCloShader, "DenseUint32HalfClo")
      || !requireProgram(g_halfCtoProgram, HalfCtoShader, "DenseUint32HalfCto")
      || !requireProgram(g_halfIsPow2Program, HalfIsPow2Shader, "DenseUint32HalfIsPow2")
      || !requireProgram(g_halfIlog2Program, HalfIlog2Shader, "DenseUint32HalfIlog2")
      || !requireProgram(g_halfNextPow2Program, HalfNextPow2Shader, "DenseUint32HalfNextPow2")
      || !requireProgram(g_halfMaskLowProgram, HalfMaskLowShader, "DenseUint32HalfMaskLow")
      || !requireProgram(g_halfMaskHighProgram, HalfMaskHighShader, "DenseUint32HalfMaskHigh")
      || !requireProgram(g_halfBitTestProgram, HalfBitTestShader, "DenseUint32HalfBitTest")
      || !requireProgram(g_halfIsolateLsbProgram, HalfIsolateLsbShader, "DenseUint32HalfIsolateLsb")
      || !requireProgram(g_halfIsolateMsbProgram, HalfIsolateMsbShader, "DenseUint32HalfIsolateMsb")
      || !requireProgram(g_halfClearLsbProgram, HalfClearLsbShader, "DenseUint32HalfClearLsb")
      || !requireProgram(g_halfLsbMaskProgram, HalfLsbMaskShader, "DenseUint32HalfLsbMask")
      || !requireProgram(g_halfGrayEncodeProgram, HalfGrayEncodeShader, "DenseUint32HalfGrayEncode")
      || !requireProgram(g_halfGrayDecodeProgram, HalfGrayDecodeShader, "DenseUint32HalfGrayDecode")
      || !requireProgram(g_halfSmearLsbProgram, HalfSmearLsbShader, "DenseUint32HalfSmearLsb")
      || !requireProgram(g_halfClearMsbProgram, HalfClearMsbShader, "DenseUint32HalfClearMsb")
      || !requireProgram(g_halfSmearMsbProgram, HalfSmearMsbShader, "DenseUint32HalfSmearMsb")
      || !requireProgram(g_halfKeepOddBitsProgram, HalfKeepOddBitsShader, "DenseUint32HalfKeepOddBits")
      || !requireProgram(g_halfKeepEvenBitsProgram, HalfKeepEvenBitsShader, "DenseUint32HalfKeepEvenBits")
      || !requireProgram(g_halfSwapAdjacentBitsProgram, HalfSwapAdjacentBitsShader,
            "DenseUint32HalfSwapAdjacentBits")
      || !requireProgram(g_halfCompressOddBitsProgram, HalfCompressOddBitsShader,
            "DenseUint32HalfCompressOddBits")
      || !requireProgram(g_halfCompressEvenBitsProgram, HalfCompressEvenBitsShader,
            "DenseUint32HalfCompressEvenBits")
      || !requireProgram(g_halfExpandLow8ToOddProgram, HalfExpandLow8ToOddShader,
            "DenseUint32HalfExpandLow8ToOdd")
      || !requireProgram(g_halfExpandLow8ToEvenProgram, HalfExpandLow8ToEvenShader,
            "DenseUint32HalfExpandLow8ToEven")
      || !requireProgram(g_halfInterleaveBytesProgram, HalfInterleaveBytesShader,
            "DenseUint32HalfInterleaveBytes")
      || !requireProgram(g_halfDeinterleaveBytesProgram, HalfDeinterleaveBytesShader,
            "DenseUint32HalfDeinterleaveBytes")
      || !requireProgram(g_halfSwapBytesProgram, HalfSwapBytesShader, "DenseUint32HalfSwapBytes")
      || !requireProgram(g_halfNibbleXorProgram, HalfNibbleXorShader, "DenseUint32HalfNibbleXor")
      || !requireProgram(g_halfNibbleOrProgram, HalfNibbleOrShader, "DenseUint32HalfNibbleOr")
      || !requireProgram(g_halfNibbleAndProgram, HalfNibbleAndShader, "DenseUint32HalfNibbleAnd")
      || !requireProgram(g_halfNibbleSumProgram, HalfNibbleSumShader, "DenseUint32HalfNibbleSum")
      || !requireProgram(g_halfNibbleMaxProgram, HalfNibbleMaxShader, "DenseUint32HalfNibbleMax")
      || !requireProgram(g_halfNibbleMinProgram, HalfNibbleMinShader, "DenseUint32HalfNibbleMin")
      || !requireProgram(g_halfSwapAdjacentNibblesProgram, HalfSwapAdjacentNibblesShader,
            "DenseUint32HalfSwapAdjacentNibbles")
      || !requireProgram(g_halfRolNibblesProgram, HalfRolNibblesShader, "DenseUint32HalfRolNibbles")
      || !requireProgram(g_halfRorNibblesProgram, HalfRorNibblesShader, "DenseUint32HalfRorNibbles")
      || !requireProgram(g_halfHasZeroNibbleProgram, HalfHasZeroNibbleShader,
            "DenseUint32HalfHasZeroNibble")
      || !requireProgram(g_halfCountZeroNibblesProgram, HalfCountZeroNibblesShader,
            "DenseUint32HalfCountZeroNibbles")
      || !requireProgram(g_halfBroadcastNibbleProgram, HalfBroadcastNibbleShader,
            "DenseUint32HalfBroadcastNibble")
      || !requireProgram(g_halfSextNibbleProgram, HalfSextNibbleShader, "DenseUint32HalfSextNibble")
      || !requireProgram(g_halfExtractNibbleProgram, HalfExtractNibbleShader,
            "DenseUint32HalfExtractNibble")
      || !requireProgram(g_halfInsertNibbleProgram, HalfInsertNibbleShader,
            "DenseUint32HalfInsertNibble")
      || !requireProgram(g_halfAllNibblesEqualProgram, HalfAllNibblesEqualShader,
            "DenseUint32HalfAllNibblesEqual")
      || !requireProgram(g_halfNibbleRangeProgram, HalfNibbleRangeShader,
            "DenseUint32HalfNibbleRange")
      || !requireProgram(g_halfMaskNibblesProgram, HalfMaskNibblesShader,
            "DenseUint32HalfMaskNibbles")
      || !requireProgram(g_halfBroadcastNibbleAtProgram, HalfBroadcastNibbleAtShader,
            "DenseUint32HalfBroadcastNibbleAt")
      || !requireProgram(g_halfReplaceNibbleProgram, HalfReplaceNibbleShader,
            "DenseUint32HalfReplaceNibble")
      || !requireProgram(g_halfReverseNibblesProgram, HalfReverseNibblesShader,
            "DenseUint32HalfReverseNibbles")
      || !requireProgram(g_halfWidenNibblesProgram, HalfWidenNibblesShader,
            "DenseUint32HalfWidenNibbles")
      || !requireProgram(g_halfDupNibblesProgram, HalfDupNibblesShader, "DenseUint32HalfDupNibbles")
      || !requireProgram(g_halfFoldAdjacentNibblesProgram, HalfFoldAdjacentNibblesShader,
            "DenseUint32HalfFoldAdjacentNibbles")
      || !requireProgram(g_halfCountNonzeroNibblesProgram, HalfCountNonzeroNibblesShader,
            "DenseUint32HalfCountNonzeroNibbles")
      || !requireProgram(g_halfAddNibbleProgram, HalfAddNibbleShader, "DenseUint32HalfAddNibble")
      || !requireProgram(g_halfSatAddNibbleProgram, HalfSatAddNibbleShader,
            "DenseUint32HalfSatAddNibble")
      || !requireProgram(g_halfSubNibbleProgram, HalfSubNibbleShader, "DenseUint32HalfSubNibble")
      || !requireProgram(g_halfSatSubNibbleProgram, HalfSatSubNibbleShader,
            "DenseUint32HalfSatSubNibble")
      || !requireProgram(g_halfMulNibbleProgram, HalfMulNibbleShader, "DenseUint32HalfMulNibble")
      || !requireProgram(g_halfSatMulNibbleProgram, HalfSatMulNibbleShader,
            "DenseUint32HalfSatMulNibble")
      || !requireProgram(g_halfDivNibbleProgram, HalfDivNibbleShader, "DenseUint32HalfDivNibble")
      || !requireProgram(g_halfModNibbleProgram, HalfModNibbleShader, "DenseUint32HalfModNibble")
      || !requireProgram(g_halfMinNibbleProgram, HalfMinNibbleShader, "DenseUint32HalfMinNibble")
      || !requireProgram(g_halfMaxNibbleProgram, HalfMaxNibbleShader, "DenseUint32HalfMaxNibble")
      || !requireProgram(g_halfClampNibbleProgram, HalfClampNibbleShader,
            "DenseUint32HalfClampNibble")
      || !requireProgram(g_halfAndNibbleProgram, HalfAndNibbleShader, "DenseUint32HalfAndNibble")
      || !requireProgram(g_halfOrNibbleProgram, HalfOrNibbleShader, "DenseUint32HalfOrNibble")
      || !requireProgram(g_halfXorNibbleProgram, HalfXorNibbleShader, "DenseUint32HalfXorNibble")
      || !requireProgram(g_halfShlNibbleProgram, HalfShlNibbleShader, "DenseUint32HalfShlNibble")
      || !requireProgram(g_halfShrNibbleProgram, HalfShrNibbleShader, "DenseUint32HalfShrNibble")
      || !requireProgram(g_halfRolNibbleProgram, HalfRolNibbleShader, "DenseUint32HalfRolNibble")
      || !requireProgram(g_halfRorNibbleProgram, HalfRorNibbleShader, "DenseUint32HalfRorNibble")
      || !requireProgram(g_halfNotNibbleProgram, HalfNotNibbleShader, "DenseUint32HalfNotNibble")
      || !requireProgram(g_halfNegNibbleProgram, HalfNegNibbleShader, "DenseUint32HalfNegNibble")
      || !requireProgram(g_halfAbsNibbleProgram, HalfAbsNibbleShader, "DenseUint32HalfAbsNibble")
      || !requireProgram(g_halfSignMaskNibbleProgram, HalfSignMaskNibbleShader,
            "DenseUint32HalfSignMaskNibble")
      || !requireProgram(g_halfIsZeroNibbleProgram, HalfIsZeroNibbleShader,
            "DenseUint32HalfIsZeroNibble")
      || !requireProgram(g_halfIsNonzeroNibbleProgram, HalfIsNonzeroNibbleShader,
            "DenseUint32HalfIsNonzeroNibble")
      || !requireProgram(g_halfEqNibbleProgram, HalfEqNibbleShader, "DenseUint32HalfEqNibble")
      || !requireProgram(g_halfNeNibbleProgram, HalfNeNibbleShader, "DenseUint32HalfNeNibble")
      || !requireProgram(g_halfLtNibbleProgram, HalfLtNibbleShader, "DenseUint32HalfLtNibble")
      || !requireProgram(g_halfLeNibbleProgram, HalfLeNibbleShader, "DenseUint32HalfLeNibble")
      || !requireProgram(g_halfGtNibbleProgram, HalfGtNibbleShader, "DenseUint32HalfGtNibble")
      || !requireProgram(g_halfGeNibbleProgram, HalfGeNibbleShader, "DenseUint32HalfGeNibble")
      || !requireProgram(g_halfBetweenNibbleProgram, HalfBetweenNibbleShader,
            "DenseUint32HalfBetweenNibble")
      || !requireProgram(g_halfOutsideNibbleProgram, HalfOutsideNibbleShader,
            "DenseUint32HalfOutsideNibble")
      || !requireProgram(g_halfPopcountNibbleProgram, HalfPopcountNibbleShader,
            "DenseUint32HalfPopcountNibble")
      || !requireProgram(g_halfParityNibbleProgram, HalfParityNibbleShader,
            "DenseUint32HalfParityNibble")
      || !requireProgram(g_halfReverseBitsNibbleProgram, HalfReverseBitsNibbleShader,
            "DenseUint32HalfReverseBitsNibble")
      || !requireProgram(g_halfIsolateLsbNibbleProgram, HalfIsolateLsbNibbleShader,
            "DenseUint32HalfIsolateLsbNibble")
      || !requireProgram(g_halfClearLsbNibbleProgram, HalfClearLsbNibbleShader,
            "DenseUint32HalfClearLsbNibble")
      || !requireProgram(g_halfSmearLsbNibbleProgram, HalfSmearLsbNibbleShader,
            "DenseUint32HalfSmearLsbNibble")
      || !requireProgram(g_halfIsolateMsbNibbleProgram, HalfIsolateMsbNibbleShader,
            "DenseUint32HalfIsolateMsbNibble")
      || !requireProgram(g_halfClearMsbNibbleProgram, HalfClearMsbNibbleShader,
            "DenseUint32HalfClearMsbNibble")
      || !requireProgram(g_halfSmearMsbNibbleProgram, HalfSmearMsbNibbleShader,
            "DenseUint32HalfSmearMsbNibble")
      || !requireProgram(g_halfLsbMaskNibbleProgram, HalfLsbMaskNibbleShader,
            "DenseUint32HalfLsbMaskNibble")
      || !requireProgram(g_halfKeepOddBitsNibbleProgram, HalfKeepOddBitsNibbleShader,
            "DenseUint32HalfKeepOddBitsNibble")
      || !requireProgram(g_halfKeepEvenBitsNibbleProgram, HalfKeepEvenBitsNibbleShader,
            "DenseUint32HalfKeepEvenBitsNibble")
      || !requireProgram(g_halfSwapAdjacentBitsNibbleProgram, HalfSwapAdjacentBitsNibbleShader,
            "DenseUint32HalfSwapAdjacentBitsNibble")
      || !requireProgram(g_halfGrayEncodeNibbleProgram, HalfGrayEncodeNibbleShader,
            "DenseUint32HalfGrayEncodeNibble")
      || !requireProgram(g_halfGrayDecodeNibbleProgram, HalfGrayDecodeNibbleShader,
            "DenseUint32HalfGrayDecodeNibble")
      || !requireProgram(g_halfClzNibbleProgram, HalfClzNibbleShader, "DenseUint32HalfClzNibble")
      || !requireProgram(g_halfCtzNibbleProgram, HalfCtzNibbleShader, "DenseUint32HalfCtzNibble")
      || !requireProgram(g_halfCloNibbleProgram, HalfCloNibbleShader, "DenseUint32HalfCloNibble")
      || !requireProgram(g_halfCtoNibbleProgram, HalfCtoNibbleShader, "DenseUint32HalfCtoNibble")
      || !requireProgram(g_halfBitLengthNibbleProgram, HalfBitLengthNibbleShader,
            "DenseUint32HalfBitLengthNibble")
      || !requireProgram(g_halfIsPowerOfTwoNibbleProgram, HalfIsPowerOfTwoNibbleShader,
            "DenseUint32HalfIsPowerOfTwoNibble")
      || !requireProgram(g_halfNextPow2NibbleProgram, HalfNextPow2NibbleShader,
            "DenseUint32HalfNextPow2Nibble")
      || !requireProgram(g_halfPrevPow2NibbleProgram, HalfPrevPow2NibbleShader,
            "DenseUint32HalfPrevPow2Nibble")
      || !requireProgram(g_halfBroadcastLsbNibbleProgram, HalfBroadcastLsbNibbleShader,
            "DenseUint32HalfBroadcastLsbNibble")
      || !requireProgram(g_halfBroadcastMsbNibbleProgram, HalfBroadcastMsbNibbleShader,
            "DenseUint32HalfBroadcastMsbNibble")
      || !requireProgram(g_halfParityFillNibbleProgram, HalfParityFillNibbleShader,
            "DenseUint32HalfParityFillNibble")
      || !requireProgram(g_halfRotl1NibbleProgram, HalfRotl1NibbleShader,
            "DenseUint32HalfRotl1Nibble")
      || !requireProgram(g_halfRotr1NibbleProgram, HalfRotr1NibbleShader,
            "DenseUint32HalfRotr1Nibble")
      || !requireProgram(g_halfNegateNibbleProgram, HalfNegateNibbleShader,
            "DenseUint32HalfNegateNibble")
      || !requireProgram(g_halfIncWrapNibbleProgram, HalfIncWrapNibbleShader,
            "DenseUint32HalfIncWrapNibble")
      || !requireProgram(g_halfDecWrapNibbleProgram, HalfDecWrapNibbleShader,
            "DenseUint32HalfDecWrapNibble")
      || !requireProgram(g_halfNandNibbleProgram, HalfNandNibbleShader,
            "DenseUint32HalfNandNibble")
      || !requireProgram(g_halfNorNibbleProgram, HalfNorNibbleShader,
            "DenseUint32HalfNorNibble")
      || !requireProgram(g_halfXnorNibbleProgram, HalfXnorNibbleShader,
            "DenseUint32HalfXnorNibble")
      || !requireProgram(g_halfMajNibbleProgram, HalfMajNibbleShader,
            "DenseUint32HalfMajNibble")
      || !requireProgram(g_halfMuxNibbleProgram, HalfMuxNibbleShader,
            "DenseUint32HalfMuxNibble")
      || !requireProgram(g_halfImpliesNibbleProgram, HalfImpliesNibbleShader,
            "DenseUint32HalfImpliesNibble")
      || !requireProgram(g_halfNeqFillNibbleProgram, HalfNeqFillNibbleShader,
            "DenseUint32HalfNeqFillNibble")
      || !requireProgram(g_halfAbsDiffNibbleProgram, HalfAbsDiffNibbleShader,
            "DenseUint32HalfAbsDiffNibble")
      || !requireProgram(g_halfEqFillNibbleProgram, HalfEqFillNibbleShader,
            "DenseUint32HalfEqFillNibble")
      || !requireProgram(g_halfOddFillNibbleProgram, HalfOddFillNibbleShader,
            "DenseUint32HalfOddFillNibble")
      || !requireProgram(g_halfEvenFillNibbleProgram, HalfEvenFillNibbleShader,
            "DenseUint32HalfEvenFillNibble")
      || !requireProgram(g_halfLtFillNibbleProgram, HalfLtFillNibbleShader,
            "DenseUint32HalfLtFillNibble")
      || !requireProgram(g_halfLeFillNibbleProgram, HalfLeFillNibbleShader,
            "DenseUint32HalfLeFillNibble")
      || !requireProgram(g_halfGtFillNibbleProgram, HalfGtFillNibbleShader,
            "DenseUint32HalfGtFillNibble")
      || !requireProgram(g_halfGeFillNibbleProgram, HalfGeFillNibbleShader,
            "DenseUint32HalfGeFillNibble")
      || !requireProgram(g_halfSatIncNibbleProgram, HalfSatIncNibbleShader,
            "DenseUint32HalfSatIncNibble")
      || !requireProgram(g_halfSatDecNibbleProgram, HalfSatDecNibbleShader,
            "DenseUint32HalfSatDecNibble")
      || !requireProgram(g_halfRotl2NibbleProgram, HalfRotl2NibbleShader,
            "DenseUint32HalfRotl2Nibble")
      || !requireProgram(g_halfRotl3NibbleProgram, HalfRotl3NibbleShader,
            "DenseUint32HalfRotl3Nibble")
      || !requireProgram(g_halfAvgNibbleProgram, HalfAvgNibbleShader,
            "DenseUint32HalfAvgNibble")
      || !requireProgram(g_halfMidNibbleProgram, HalfMidNibbleShader,
            "DenseUint32HalfMidNibble")
      || !requireProgram(g_halfMin3NibbleProgram, HalfMin3NibbleShader,
            "DenseUint32HalfMin3Nibble")
      || !requireProgram(g_halfMax3NibbleProgram, HalfMax3NibbleShader,
            "DenseUint32HalfMax3Nibble")
      || !requireProgram(g_halfRange3NibbleProgram, HalfRange3NibbleShader,
            "DenseUint32HalfRange3Nibble")
      || !requireProgram(g_halfSum3NibbleProgram, HalfSum3NibbleShader,
            "DenseUint32HalfSum3Nibble")
      || !requireProgram(g_halfSatSum3NibbleProgram, HalfSatSum3NibbleShader,
            "DenseUint32HalfSatSum3Nibble")
      || !requireProgram(g_halfAvg3NibbleProgram, HalfAvg3NibbleShader,
            "DenseUint32HalfAvg3Nibble")
      || !requireProgram(g_halfXor3NibbleProgram, HalfXor3NibbleShader,
            "DenseUint32HalfXor3Nibble")
      || !requireProgram(g_halfMulAddNibbleProgram, HalfMulAddNibbleShader,
            "DenseUint32HalfMulAddNibble")
      || !requireProgram(g_halfSatMulAddNibbleProgram, HalfSatMulAddNibbleShader,
            "DenseUint32HalfSatMulAddNibble")
      || !requireProgram(g_halfMulSubNibbleProgram, HalfMulSubNibbleShader,
            "DenseUint32HalfMulSubNibble")
      || !requireProgram(g_halfEqual3FillNibbleProgram, HalfEqual3FillNibbleShader,
            "DenseUint32HalfEqual3FillNibble")
      || !requireProgram(g_halfNeq3FillNibbleProgram, HalfNeq3FillNibbleShader,
            "DenseUint32HalfNeq3FillNibble")
      || !requireProgram(g_halfAnyEqFillNibbleProgram, HalfAnyEqFillNibbleShader,
            "DenseUint32HalfAnyEqFillNibble")
      || !requireProgram(g_halfAllDistinctFillNibbleProgram, HalfAllDistinctFillNibbleShader,
            "DenseUint32HalfAllDistinctFillNibble")
      || !requireProgram(g_halfBlendNibbleProgram, HalfBlendNibbleShader,
            "DenseUint32HalfBlendNibble")
      || !requireProgram(g_halfWeightedAddNibbleProgram, HalfWeightedAddNibbleShader,
            "DenseUint32HalfWeightedAddNibble")
      || !requireProgram(g_halfBitMergeNibbleProgram, HalfBitMergeNibbleShader,
            "DenseUint32HalfBitMergeNibble")
      || !requireProgram(g_halfSatWeightedAddNibbleProgram, HalfSatWeightedAddNibbleShader,
            "DenseUint32HalfSatWeightedAddNibble")
      || !requireProgram(g_halfMaskSelectNibbleProgram, HalfMaskSelectNibbleShader,
            "DenseUint32HalfMaskSelectNibble")
      || !requireProgram(g_halfIfEqPickNibbleProgram, HalfIfEqPickNibbleShader,
            "DenseUint32HalfIfEqPickNibble")
      || !requireProgram(g_halfIfNePickNibbleProgram, HalfIfNePickNibbleShader,
            "DenseUint32HalfIfNePickNibble")
      || !requireProgram(g_halfThresholdPickNibbleProgram, HalfThresholdPickNibbleShader,
            "DenseUint32HalfThresholdPickNibble")
      || !requireProgram(g_halfModMulNibbleProgram, HalfModMulNibbleShader,
            "DenseUint32HalfModMulNibble")
      || !requireProgram(g_halfModAddNibbleProgram, HalfModAddNibbleShader,
            "DenseUint32HalfModAddNibble")
      || !requireProgram(g_halfModSubNibbleProgram, HalfModSubNibbleShader,
            "DenseUint32HalfModSubNibble")
      || !requireProgram(g_halfCeilDivNibbleProgram, HalfCeilDivNibbleShader,
            "DenseUint32HalfCeilDivNibble")
      || !requireProgram(g_halfFloorDivNibbleProgram, HalfFloorDivNibbleShader,
            "DenseUint32HalfFloorDivNibble")
      || !requireProgram(g_halfRoundDivNibbleProgram, HalfRoundDivNibbleShader,
            "DenseUint32HalfRoundDivNibble")
      || !requireProgram(g_halfRemNibbleProgram, HalfRemNibbleShader,
            "DenseUint32HalfRemNibble")
      || !requireProgram(g_halfShlWrapNibbleProgram, HalfShlWrapNibbleShader,
            "DenseUint32HalfShlWrapNibble")
      || !requireProgram(g_halfShrWrapNibbleProgram, HalfShrWrapNibbleShader,
            "DenseUint32HalfShrWrapNibble")
      || !requireProgram(g_halfFunnelShiftNibbleProgram, HalfFunnelShiftNibbleShader,
            "DenseUint32HalfFunnelShiftNibble")
      || !requireProgram(g_halfRotlWrapNibbleProgram, HalfRotlWrapNibbleShader,
            "DenseUint32HalfRotlWrapNibble")
      || !requireProgram(g_halfRotrWrapNibbleProgram, HalfRotrWrapNibbleShader,
            "DenseUint32HalfRotrWrapNibble")
      || !requireProgram(g_halfBitPairSwapNibbleProgram, HalfBitPairSwapNibbleShader,
            "DenseUint32HalfBitPairSwapNibble")
      || !requireProgram(g_halfNibbleMirrorProgram, HalfNibbleMirrorShader,
            "DenseUint32HalfNibbleMirror")
      || !requireProgram(g_halfXorShiftNibbleProgram, HalfXorShiftNibbleShader,
            "DenseUint32HalfXorShiftNibble")
      || !requireProgram(g_halfAddCarryFillNibbleProgram, HalfAddCarryFillNibbleShader,
            "DenseUint32HalfAddCarryFillNibble")
      || !requireProgram(g_halfSubBorrowFillNibbleProgram, HalfSubBorrowFillNibbleShader,
            "DenseUint32HalfSubBorrowFillNibble")
      || !requireProgram(g_halfMulOverflowFillNibbleProgram, HalfMulOverflowFillNibbleShader,
            "DenseUint32HalfMulOverflowFillNibble")
      || !requireProgram(g_halfInterleaveLowNibbleProgram, HalfInterleaveLowNibbleShader,
            "DenseUint32HalfInterleaveLowNibble")
      || !requireProgram(g_halfDeinterleaveEvenNibbleProgram, HalfDeinterleaveEvenNibbleShader,
            "DenseUint32HalfDeinterleaveEvenNibble")
      || !requireProgram(g_halfDeinterleaveOddNibbleProgram, HalfDeinterleaveOddNibbleShader,
            "DenseUint32HalfDeinterleaveOddNibble")
      || !requireProgram(g_halfBitDepositNibbleProgram, HalfBitDepositNibbleShader,
            "DenseUint32HalfBitDepositNibble")
      || !requireProgram(g_halfBitExtractNibbleProgram, HalfBitExtractNibbleShader,
            "DenseUint32HalfBitExtractNibble")
      || !requireProgram(g_halfReversePairsNibbleProgram, HalfReversePairsNibbleShader,
            "DenseUint32HalfReversePairsNibble")
      || !requireProgram(g_halfSatShlNibbleProgram, HalfSatShlNibbleShader,
            "DenseUint32HalfSatShlNibble")
      || !requireProgram(g_halfRoundShrNibbleProgram, HalfRoundShrNibbleShader,
            "DenseUint32HalfRoundShrNibble")
      || !requireProgram(g_halfMinParamNibbleProgram, HalfMinParamNibbleShader,
            "DenseUint32HalfMinParamNibble")
      || !requireProgram(g_halfAvgTruncNibbleProgram, HalfAvgTruncNibbleShader,
            "DenseUint32HalfAvgTruncNibble")
      || !requireProgram(g_halfMaxParamNibbleProgram, HalfMaxParamNibbleShader,
            "DenseUint32HalfMaxParamNibble")
      || !requireProgram(g_halfAbsDiffParamNibbleProgram, HalfAbsDiffParamNibbleShader,
            "DenseUint32HalfAbsDiffParamNibble")
      || !requireProgram(g_halfMulHiNibbleProgram, HalfMulHiNibbleShader,
            "DenseUint32HalfMulHiNibble")
      || !requireProgram(g_halfSquareNibbleProgram, HalfSquareNibbleShader,
            "DenseUint32HalfSquareNibble")
      || !requireProgram(g_halfIsOneFillNibbleProgram, HalfIsOneFillNibbleShader,
            "DenseUint32HalfIsOneFillNibble")
      || !requireProgram(g_halfRevBitsNibbleProgram, HalfRevBitsNibbleShader,
            "DenseUint32HalfRevBitsNibble")
      || !requireProgram(g_halfCubeNibbleProgram, HalfCubeNibbleShader,
            "DenseUint32HalfCubeNibble")
      || !requireProgram(g_halfSatSquareNibbleProgram, HalfSatSquareNibbleShader,
            "DenseUint32HalfSatSquareNibble")
      || !requireProgram(g_halfOnesCompNibbleProgram, HalfOnesCompNibbleShader,
            "DenseUint32HalfOnesCompNibble")
      || !requireProgram(g_halfTwosCompNibbleProgram, HalfTwosCompNibbleShader,
            "DenseUint32HalfTwosCompNibble")
      || !requireProgram(g_halfIncNibbleProgram, HalfIncNibbleShader,
            "DenseUint32HalfIncNibble")
      || !requireProgram(g_halfToggleBitNibbleProgram, HalfToggleBitNibbleShader,
            "DenseUint32HalfToggleBitNibble")
      || !requireProgram(g_halfDecNibbleProgram, HalfDecNibbleShader,
            "DenseUint32HalfDecNibble")
      || !requireProgram(g_halfSetBitNibbleProgram, HalfSetBitNibbleShader,
            "DenseUint32HalfSetBitNibble")
      || !requireProgram(g_halfClearBitNibbleProgram, HalfClearBitNibbleShader,
            "DenseUint32HalfClearBitNibble")
      || !requireProgram(g_halfTestBitNibbleProgram, HalfTestBitNibbleShader,
            "DenseUint32HalfTestBitNibble")
      || !requireProgram(g_halfExtractBitNibbleProgram, HalfExtractBitNibbleShader,
            "DenseUint32HalfExtractBitNibble")
      || !requireProgram(g_halfKeepLowBitsNibbleProgram, HalfKeepLowBitsNibbleShader,
            "DenseUint32HalfKeepLowBitsNibble")
      || !requireProgram(g_halfAndNotNibbleProgram, HalfAndNotNibbleShader,
            "DenseUint32HalfAndNotNibble")
      || !requireProgram(g_halfOrNotNibbleProgram, HalfOrNotNibbleShader,
            "DenseUint32HalfOrNotNibble")
      || !requireProgram(g_halfXorNotNibbleProgram, HalfXorNotNibbleShader,
            "DenseUint32HalfXorNotNibble")
      || !requireProgram(g_halfKeepHighBitsNibbleProgram, HalfKeepHighBitsNibbleShader,
            "DenseUint32HalfKeepHighBitsNibble")
      || !requireProgram(g_halfScatterLsbNibbleProgram, HalfScatterLsbNibbleShader,
            "DenseUint32HalfScatterLsbNibble")
      || !requireProgram(g_halfInsertBitNibbleProgram, HalfInsertBitNibbleShader,
            "DenseUint32HalfInsertBitNibble")
      || !requireProgram(g_halfAvgRoundNibbleProgram, HalfAvgRoundNibbleShader,
            "DenseUint32HalfAvgRoundNibble")
      || !requireProgram(g_halfMulLoNibbleProgram, HalfMulLoNibbleShader,
            "DenseUint32HalfMulLoNibble")
      || !requireProgram(g_halfAddSatParamNibbleProgram, HalfAddSatParamNibbleShader,
            "DenseUint32HalfAddSatParamNibble")
      || !requireProgram(g_halfSubSatParamNibbleProgram, HalfSubSatParamNibbleShader,
            "DenseUint32HalfSubSatParamNibble")
      || !requireProgram(g_halfNextMultipleNibbleProgram, HalfNextMultipleNibbleShader,
            "DenseUint32HalfNextMultipleNibble")
      || !requireProgram(g_halfPrevMultipleNibbleProgram, HalfPrevMultipleNibbleShader,
            "DenseUint32HalfPrevMultipleNibble")
      || !requireProgram(g_halfMulSatNibbleProgram, HalfMulSatNibbleShader,
            "DenseUint32HalfMulSatNibble")
      || !requireProgram(g_halfStepNibbleProgram, HalfStepNibbleShader,
            "DenseUint32HalfStepNibble")
      || !requireProgram(g_halfGateNibbleProgram, HalfGateNibbleShader,
            "DenseUint32HalfGateNibble")
      || !requireProgram(g_halfPassLtNibbleProgram, HalfPassLtNibbleShader,
            "DenseUint32HalfPassLtNibble")
      || !requireProgram(g_halfPassGtNibbleProgram, HalfPassGtNibbleShader,
            "DenseUint32HalfPassGtNibble")
      || !requireProgram(g_halfStepLtNibbleProgram, HalfStepLtNibbleShader,
            "DenseUint32HalfStepLtNibble")
      || !requireProgram(g_halfPassLeNibbleProgram, HalfPassLeNibbleShader,
            "DenseUint32HalfPassLeNibble")
      || !requireProgram(g_halfStepGtNibbleProgram, HalfStepGtNibbleShader,
            "DenseUint32HalfStepGtNibble")
      || !requireProgram(g_halfStepLeNibbleProgram, HalfStepLeNibbleShader,
            "DenseUint32HalfStepLeNibble")
      || !requireProgram(g_halfPassEqNibbleProgram, HalfPassEqNibbleShader,
            "DenseUint32HalfPassEqNibble")
      || !requireProgram(g_halfPassNeNibbleProgram, HalfPassNeNibbleShader,
            "DenseUint32HalfPassNeNibble")
      || !requireProgram(g_halfStepNeNibbleProgram, HalfStepNeNibbleShader,
            "DenseUint32HalfStepNeNibble")
      || !requireProgram(g_halfStepEqNibbleProgram, HalfStepEqNibbleShader,
            "DenseUint32HalfStepEqNibble")
      || !requireProgram(g_halfMirrorNibbleProgram, HalfMirrorNibbleShader,
            "DenseUint32HalfMirrorNibble")
      || !requireProgram(g_halfSatMirrorNibbleProgram, HalfSatMirrorNibbleShader,
            "DenseUint32HalfSatMirrorNibble")
      || !requireProgram(g_halfScale15NibbleProgram, HalfScale15NibbleShader,
            "DenseUint32HalfScale15Nibble")
      || !requireProgram(g_halfInvScale15NibbleProgram, HalfInvScale15NibbleShader,
            "DenseUint32HalfInvScale15Nibble")
      || !requireProgram(g_halfSquareDiffNibbleProgram, HalfSquareDiffNibbleShader,
            "DenseUint32HalfSquareDiffNibble")
      || !requireProgram(g_halfSameSignNibbleProgram, HalfSameSignNibbleShader,
            "DenseUint32HalfSameSignNibble")
      || !requireProgram(g_halfDiffSignNibbleProgram, HalfDiffSignNibbleShader,
            "DenseUint32HalfDiffSignNibble")
      || !requireProgram(g_halfParityMatchNibbleProgram, HalfParityMatchNibbleShader,
            "DenseUint32HalfParityMatchNibble")
      || !requireProgram(g_halfSignCopyNibbleProgram, HalfSignCopyNibbleShader,
            "DenseUint32HalfSignCopyNibble")
      || !requireProgram(g_halfMagnitudeNibbleProgram, HalfMagnitudeNibbleShader,
            "DenseUint32HalfMagnitudeNibble")
      || !requireProgram(g_halfNegIfSignNibbleProgram, HalfNegIfSignNibbleShader,
            "DenseUint32HalfNegIfSignNibble")
      || !requireProgram(g_halfIsqrtNibbleProgram, HalfIsqrtNibbleShader,
            "DenseUint32HalfIsqrtNibble")
      || !requireProgram(g_halfPow2FillNibbleProgram, HalfPow2FillNibbleShader,
            "DenseUint32HalfPow2FillNibble")
      || !requireProgram(g_halfLog2FloorNibbleProgram, HalfLog2FloorNibbleShader,
            "DenseUint32HalfLog2FloorNibble")
      || !requireProgram(g_halfCeilPow2NibbleProgram, HalfCeilPow2NibbleShader,
            "DenseUint32HalfCeilPow2Nibble")
      || !requireProgram(g_halfFloorPow2NibbleProgram, HalfFloorPow2NibbleShader,
            "DenseUint32HalfFloorPow2Nibble")
      || !requireProgram(g_halfToggleLowNibbleProgram, HalfToggleLowNibbleShader,
            "DenseUint32HalfToggleLowNibble")
      || !requireProgram(g_halfAsrNibbleProgram, HalfAsrNibbleShader,
            "DenseUint32HalfAsrNibble")
      || !requireProgram(g_halfMod3NibbleProgram, HalfMod3NibbleShader,
            "DenseUint32HalfMod3Nibble")
      || !requireProgram(g_halfMod5NibbleProgram, HalfMod5NibbleShader,
            "DenseUint32HalfMod5Nibble")
      || !requireProgram(g_halfGcdNibbleProgram, HalfGcdNibbleShader,
            "DenseUint32HalfGcdNibble")
      || !requireProgram(g_halfLcmNibbleProgram, HalfLcmNibbleShader,
            "DenseUint32HalfLcmNibble")
      || !requireProgram(g_halfCoprimeFillNibbleProgram, HalfCoprimeFillNibbleShader,
            "DenseUint32HalfCoprimeFillNibble")
      || !requireProgram(g_halfIsDivisibleNibbleProgram, HalfIsDivisibleNibbleShader,
            "DenseUint32HalfIsDivisibleNibble")
      || !requireProgram(g_halfShareNibbleProgram, HalfShareNibbleShader,
            "DenseUint32HalfShareNibble")
      || !requireProgram(g_halfReduceNibbleProgram, HalfReduceNibbleShader,
            "DenseUint32HalfReduceNibble")
      || !requireProgram(g_halfBitAndFillNibbleProgram, HalfBitAndFillNibbleShader,
            "DenseUint32HalfBitAndFillNibble")
      || !requireProgram(g_halfSubsetMaskNibbleProgram, HalfSubsetMaskNibbleShader,
            "DenseUint32HalfSubsetMaskNibble")
      || !requireProgram(g_halfSupersetMaskNibbleProgram, HalfSupersetMaskNibbleShader,
            "DenseUint32HalfSupersetMaskNibble")
      || !requireProgram(g_halfHammingNibbleProgram, HalfHammingNibbleShader,
            "DenseUint32HalfHammingNibble")
      || !requireProgram(g_halfIntersectPopNibbleProgram, HalfIntersectPopNibbleShader,
            "DenseUint32HalfIntersectPopNibble")
      || !requireProgram(g_halfUnionPopNibbleProgram, HalfUnionPopNibbleShader,
            "DenseUint32HalfUnionPopNibble")
      || !requireProgram(g_halfDisjointFillNibbleProgram, HalfDisjointFillNibbleShader,
            "DenseUint32HalfDisjointFillNibble")
      || !requireProgram(g_halfEqualPopNibbleProgram, HalfEqualPopNibbleShader,
            "DenseUint32HalfEqualPopNibble")
      || !requireProgram(g_halfGtPopNibbleProgram, HalfGtPopNibbleShader,
            "DenseUint32HalfGtPopNibble")
      || !requireProgram(g_halfLtPopNibbleProgram, HalfLtPopNibbleShader,
            "DenseUint32HalfLtPopNibble")
      || !requireProgram(g_halfGePopNibbleProgram, HalfGePopNibbleShader,
            "DenseUint32HalfGePopNibble")
      || !requireProgram(g_halfLePopNibbleProgram, HalfLePopNibbleShader,
            "DenseUint32HalfLePopNibble")
      || !requireProgram(g_halfAvgBitsNibbleProgram, HalfAvgBitsNibbleShader,
            "DenseUint32HalfAvgBitsNibble")
      || !requireProgram(g_halfMaxPopPickNibbleProgram, HalfMaxPopPickNibbleShader,
            "DenseUint32HalfMaxPopPickNibble")
      || !requireProgram(g_halfMinPopPickNibbleProgram, HalfMinPopPickNibbleShader,
            "DenseUint32HalfMinPopPickNibble")
      || !requireProgram(g_halfPopDeltaNibbleProgram, HalfPopDeltaNibbleShader,
            "DenseUint32HalfPopDeltaNibble")
      || !requireProgram(g_halfPopSumNibbleProgram, HalfPopSumNibbleShader,
            "DenseUint32HalfPopSumNibble")
      || !requireProgram(g_halfPopParityFillNibbleProgram, HalfPopParityFillNibbleShader,
            "DenseUint32HalfPopParityFillNibble")
      || !requireProgram(g_halfPopSubSatNibbleProgram, HalfPopSubSatNibbleShader,
            "DenseUint32HalfPopSubSatNibble")
      || !requireProgram(g_halfPopMulNibbleProgram, HalfPopMulNibbleShader,
            "DenseUint32HalfPopMulNibble")
      || !requireProgram(g_halfEvenPopFillNibbleProgram, HalfEvenPopFillNibbleShader,
            "DenseUint32HalfEvenPopFillNibble")
      || !requireProgram(g_halfNePopFillNibbleProgram, HalfNePopFillNibbleShader,
            "DenseUint32HalfNePopFillNibble")
      || !requireProgram(g_halfPopMinNibbleProgram, HalfPopMinNibbleShader,
            "DenseUint32HalfPopMinNibble")
      || !requireProgram(g_halfPopMaxNibbleProgram, HalfPopMaxNibbleShader,
            "DenseUint32HalfPopMaxNibble")
      || !requireProgram(g_halfOddPopFillNibbleProgram, HalfOddPopFillNibbleShader,
            "DenseUint32HalfOddPopFillNibble")
      || !requireProgram(g_halfPopMod3NibbleProgram, HalfPopMod3NibbleShader,
            "DenseUint32HalfPopMod3Nibble")
      || !requireProgram(g_halfMaj3FillNibbleProgram, HalfMaj3FillNibbleShader,
            "DenseUint32HalfMaj3FillNibble")
      || !requireProgram(g_halfZeroPopFillNibbleProgram, HalfZeroPopFillNibbleShader,
            "DenseUint32HalfZeroPopFillNibble")
      || !requireProgram(g_halfFullPopFillNibbleProgram, HalfFullPopFillNibbleShader,
            "DenseUint32HalfFullPopFillNibble")
      || !requireProgram(g_halfPopEqCountFillNibbleProgram, HalfPopEqCountFillNibbleShader,
            "DenseUint32HalfPopEqCountFillNibble")
      || !requireProgram(g_terrainFieldMax2Program, TerrainFieldMax2Shader,
            "TerrainFieldMax2")
      || !requireProgram(g_terrainFieldMin2Program, TerrainFieldMin2Shader,
            "TerrainFieldMin2")
      || !requireProgram(g_terrainFieldClampU16Program, TerrainFieldClampU16Shader,
            "TerrainFieldClampU16")
      || !requireProgram(g_biomeIdBucketProgram, BiomeIdBucketShader,
            "BiomeIdBucket"))
    return false;
  glGenBuffers(1, &g_ssbo);
  if (!g_ssbo) {
    failure = "glGenBuffers failed for SSBO";
    destroyContextUnlocked();
    return false;
  }
  g_info.computeAvailable = true;
  return true;
}

void runProbe() {
  g_info = {};
  g_info.buildEnabled = true;
  std::string failure;
  if (!createContext(failure)) {
    g_failure = failure;
    g_info.failureReason = g_failure.c_str();
    g_info.computeAvailable = false;
    return;
  }
  g_info.failureReason = "";
}

} // namespace

bool WorldGenerationComputeGlDevice::isBuildEnabled() noexcept {
  return true;
}

WorldGenerationComputeGlContextRole WorldGenerationComputeGlDevice::contextRole() noexcept {
  // Hidden or SHARE_WITH sibling owned by WorldThread when probe succeeded.
  // RendererShared stays reserved until activation tip (still false).
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!g_info.computeAvailable || !g_context)
    return WorldGenerationComputeGlContextRole::Inactive;
  return WorldGenerationComputeGlContextRole::WorldThreadHidden;
}

char const* WorldGenerationComputeGlDevice::contextRoleName(
    WorldGenerationComputeGlContextRole role) noexcept {
  switch (role) {
    case WorldGenerationComputeGlContextRole::Inactive: return "Inactive";
    case WorldGenerationComputeGlContextRole::WorldThreadHidden: return "WorldThreadHidden";
    case WorldGenerationComputeGlContextRole::RendererShared: return "RendererShared";
  }
  return "Unknown";
}

bool WorldGenerationComputeGlDevice::rendererShareSupported() noexcept {
  // Opt-in product flag + claimed SHARE_WITH sibling. Never RendererShared role.
  if (!GlShareDonorRegistry::productShareOptIn())
    return false;
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_shareSyncWired && g_context && g_claimedSiblingToken.valid();
}

void WorldGenerationComputeGlDevice::setRendererShareProductOptIn(bool enabled) noexcept {
  GlShareDonorRegistry::setProductShareOptIn(enabled);
}

bool WorldGenerationComputeGlDevice::rendererShareProductOptIn() noexcept {
  return GlShareDonorRegistry::productShareOptIn();
}

bool WorldGenerationComputeGlDevice::shareSyncWired() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_shareSyncWired;
}

bool WorldGenerationComputeGlDevice::claimPendingShareSibling() noexcept {
  {
    std::lock_guard<std::mutex> lock(g_glMutex);
    if (!ownerAllowsUnlocked())
      return false;
    if (g_shareSyncWired && g_context && g_window)
      return true;
  }
  if (!GlShareDonorRegistry::hasUnclaimedSharedSibling())
    return false;
  // Full probe → createContext prefers claimSharedSibling + MakeCurrent + programs.
  (void)probeCapabilities();
  return shareSyncWired();
}

bool WorldGenerationComputeGlDevice::makeCurrentCompute() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked() || !g_window || !g_context)
    return false;
  return SDL_GL_MakeCurrent(g_window, g_context);
}

bool WorldGenerationComputeGlDevice::clearComputeCurrent() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return false;
  // Detach compute current so Application may MakeCurrent(donor) safely.
  return SDL_GL_MakeCurrent(g_window, nullptr) || SDL_GL_MakeCurrent(nullptr, nullptr);
}

char const* WorldGenerationComputeGlDevice::dualContextPrepStatus() noexcept {
  auto role = contextRole();
  bool wired = shareSyncWired();
  bool share = rendererShareSupported();
  if (role == WorldGenerationComputeGlContextRole::WorldThreadHidden && wired)
    return share
        ? "gl_build; role=WorldThreadHidden; share_sync=wired_claimed; "
          "renderer_share=opt_in_supported; desktop_validation=share_with_handoff_ok"
        : "gl_build; role=WorldThreadHidden; share_sync=wired_claimed; "
          "renderer_share=opt_in_off; desktop_validation=share_with_handoff_ok";
  if (role == WorldGenerationComputeGlContextRole::WorldThreadHidden)
    return "gl_build; role=WorldThreadHidden; share_sync=not_wired; "
           "renderer_share=opt_in_off; desktop_validation=worldthread_hidden_ok";
  return "gl_build; role=Inactive; share_sync=not_wired; renderer_share=opt_in_off; "
         "desktop_validation=pending";
}

WorldGenerationComputeCapabilities WorldGenerationComputeGlDevice::probeCapabilities() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked()) {
    WorldGenerationComputeCapabilities caps;
    caps.cpuReference = true;
    caps.gpuOpenGlCompute = false;
    return caps;
  }
  std::call_once(g_probeOnce, runProbe);
  WorldGenerationComputeCapabilities caps;
  caps.cpuReference = true;
  caps.gpuOpenGlCompute = g_info.computeAvailable;
  caps.maxWorkGroupInvocations = 64;
  caps.maxInFlight = 8;
  caps.maxImmutableBufferBytes = 16ull * 1024ull * 1024ull;
  caps.maxStagingBytes = 32ull * 1024ull * 1024ull;
  if (g_info.computeAvailable) {
    GLint invocations = 0;
    glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &invocations);
    if (invocations > 0)
      caps.maxWorkGroupInvocations = (uint32_t)invocations;
  }
  return caps;
}

WorldGenerationComputeGlProbeInfo const& WorldGenerationComputeGlDevice::lastProbeInfo() noexcept {
  probeCapabilities();
  return g_info;
}

WorldGenerationComputeGlTransportTiming const&
WorldGenerationComputeGlDevice::lastTransportTiming() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_lastTransportTiming;
}

void WorldGenerationComputeGlDevice::clearTransportTiming() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_lastTransportTiming = {};
}

bool WorldGenerationComputeGlDevice::dispatch(WorldGenerationComputeKernel kernel,
    uint32_t kernelVersion, List<uint32_t> const& input, uint32_t parameter,
    List<uint32_t>& output) {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_lastTransportTiming = {};
  if (!ownerAllowsUnlocked())
    return false;
  std::call_once(g_probeOnce, runProbe);
  if (!g_info.computeAvailable || !g_context || !g_window)
    return false;
  if (kernelVersion != 1u)
    return false;
  GLuint program = 0;
  if (kernel == WorldGenerationComputeKernel::DenseUint32Xor)
    program = g_xorProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Add)
    program = g_addProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32And)
    program = g_andProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Or)
    program = g_orProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Mul)
    program = g_mulProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Min)
    program = g_minProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Max)
    program = g_maxProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Sub)
    program = g_subProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Shl)
    program = g_shlProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Shr)
    program = g_shrProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Rotl)
    program = g_rotlProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Rotr)
    program = g_rotrProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Not)
    program = g_notProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Clz)
    program = g_clzProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Ctz)
    program = g_ctzProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Popcount)
    program = g_popcountProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Eq)
    program = g_eqProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Ne)
    program = g_neProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BitReverse)
    program = g_bitReverseProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Lt)
    program = g_ltProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Leu)
    program = g_leuProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32AbsDiff)
    program = g_absDiffProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Gt)
    program = g_gtProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Geu)
    program = g_geuProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Xnor)
    program = g_xnorProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Nand)
    program = g_nandProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Nor)
    program = g_norProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32MulHi)
    program = g_mulHiProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32AndNot)
    program = g_andNotProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SatAdd)
    program = g_satAddProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SatSub)
    program = g_satSubProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32OrNot)
    program = g_orNotProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Avg)
    program = g_avgProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32IsPow2)
    program = g_isPow2Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Bswap)
    program = g_bswapProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Parity)
    program = g_parityProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BitTest)
    program = g_bitTestProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HasZeroByte)
    program = g_hasZeroByteProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NextPow2)
    program = g_nextPow2Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32MaskLow)
    program = g_maskLowProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Ilog2)
    program = g_ilog2Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BroadcastByte)
    program = g_broadcastByteProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ByteSum)
    program = g_byteSumProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Sext8)
    program = g_sext8Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Sext16)
    program = g_sext16Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ExtractByte)
    program = g_extractByteProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BitSet)
    program = g_bitSetProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BitClear)
    program = g_bitClearProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BitToggle)
    program = g_bitToggleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Neg)
    program = g_negProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Abs)
    program = g_absProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32RolBytes)
    program = g_rolBytesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32RorBytes)
    program = g_rorBytesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SignMask)
    program = g_signMaskProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32IsZero)
    program = g_isZeroProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32IsNonzero)
    program = g_isNonzeroProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32MaskHigh)
    program = g_maskHighProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SatMul)
    program = g_satMulProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SwapHalves)
    program = g_swapHalvesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Clo)
    program = g_cloProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32Cto)
    program = g_ctoProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ReverseNibbles)
    program = g_reverseNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ByteMax)
    program = g_byteMaxProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ByteMin)
    program = g_byteMinProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32DupLow16)
    program = g_dupLow16Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32DupHigh16)
    program = g_dupHigh16Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ReverseBitsInBytes)
    program = g_reverseBitsInBytesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32IsolateLsb)
    program = g_isolateLsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32IsolateMsb)
    program = g_isolateMsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32LsbMask)
    program = g_lsbMaskProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ClearLsb)
    program = g_clearLsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32GrayEncode)
    program = g_grayEncodeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32GrayDecode)
    program = g_grayDecodeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SmearLsb)
    program = g_smearLsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ClearMsb)
    program = g_clearMsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ByteXor)
    program = g_byteXorProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SmearMsb)
    program = g_smearMsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ByteOr)
    program = g_byteOrProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ByteAnd)
    program = g_byteAndProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32KeepOddBits)
    program = g_keepOddBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32KeepEvenBits)
    program = g_keepEvenBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SwapAdjacentBits)
    program = g_swapAdjacentBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32CompressOddBits)
    program = g_compressOddBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32CompressEvenBits)
    program = g_compressEvenBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ExpandLow16ToOdd)
    program = g_expandLow16ToOddProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ExpandLow16ToEven)
    program = g_expandLow16ToEvenProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32InterleaveHalves)
    program = g_interleaveHalvesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32DeinterleaveHalves)
    program = g_deinterleaveHalvesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NibbleXor)
    program = g_nibbleXorProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NibbleOr)
    program = g_nibbleOrProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NibbleAnd)
    program = g_nibbleAndProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NibbleSum)
    program = g_nibbleSumProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NibbleMax)
    program = g_nibbleMaxProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NibbleMin)
    program = g_nibbleMinProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ExtractNibble)
    program = g_extractNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32InsertNibble)
    program = g_insertNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BroadcastNibble)
    program = g_broadcastNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SwapAdjacentNibbles)
    program = g_swapAdjacentNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32RolNibbles)
    program = g_rolNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32RorNibbles)
    program = g_rorNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HasZeroNibble)
    program = g_hasZeroNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32SextNibble)
    program = g_sextNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32CountZeroNibbles)
    program = g_countZeroNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32PackLowNibbles)
    program = g_packLowNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32PackHighNibbles)
    program = g_packHighNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ExpandLowNibbles)
    program = g_expandLowNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ExpandHighNibbles)
    program = g_expandHighNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32ReplaceNibble)
    program = g_replaceNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32MaskNibbles)
    program = g_maskNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32AllNibblesEqual)
    program = g_allNibblesEqualProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32NibbleRange)
    program = g_nibbleRangeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BroadcastNibbleAt)
    program = g_broadcastNibbleAtProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSum)
    program = g_halfSumProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMax)
    program = g_halfMaxProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMin)
    program = g_halfMinProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfXor)
    program = g_halfXorProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfOr)
    program = g_halfOrProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAnd)
    program = g_halfAndProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BroadcastHalf)
    program = g_broadcastHalfProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfEq)
    program = g_halfEqProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRange)
    program = g_halfRangeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLt)
    program = g_halfLtProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGt)
    program = g_halfGtProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNe)
    program = g_halfNeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLeu)
    program = g_halfLeuProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGeu)
    program = g_halfGeuProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAvg)
    program = g_halfAvgProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32BroadcastHighHalf)
    program = g_broadcastHighHalfProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSub)
    program = g_halfSubProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMul)
    program = g_halfMulProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatAdd)
    program = g_halfSatAddProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatSub)
    program = g_halfSatSubProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulHi)
    program = g_halfMulHiProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDiv)
    program = g_halfDivProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMod)
    program = g_halfModProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCeilDiv)
    program = g_halfCeilDivProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsDivisible)
    program = g_halfIsDivisibleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGcd)
    program = g_halfGcdProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSelect)
    program = g_halfSelectProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLcm)
    program = g_halfLcmProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCoprime)
    program = g_halfCoprimeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAlignUp)
    program = g_halfAlignUpProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAlignDown)
    program = g_halfAlignDownProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotl)
    program = g_halfRotlProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotr)
    program = g_halfRotrProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopcount)
    program = g_halfPopcountProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClz)
    program = g_halfClzProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCtz)
    program = g_halfCtzProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfParity)
    program = g_halfParityProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitReverse)
    program = g_halfBitReverseProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBswap)
    program = g_halfBswapProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNot)
    program = g_halfNotProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNeg)
    program = g_halfNegProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAbs)
    program = g_halfAbsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSignMask)
    program = g_halfSignMaskProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsZero)
    program = g_halfIsZeroProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsNonzero)
    program = g_halfIsNonzeroProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClo)
    program = g_halfCloProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCto)
    program = g_halfCtoProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsPow2)
    program = g_halfIsPow2Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIlog2)
    program = g_halfIlog2Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNextPow2)
    program = g_halfNextPow2Program;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaskLow)
    program = g_halfMaskLowProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaskHigh)
    program = g_halfMaskHighProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitTest)
    program = g_halfBitTestProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsolateLsb)
    program = g_halfIsolateLsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsolateMsb)
    program = g_halfIsolateMsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClearLsb)
    program = g_halfClearLsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLsbMask)
    program = g_halfLsbMaskProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGrayEncode)
    program = g_halfGrayEncodeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGrayDecode)
    program = g_halfGrayDecodeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSmearLsb)
    program = g_halfSmearLsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClearMsb)
    program = g_halfClearMsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSmearMsb)
    program = g_halfSmearMsbProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfKeepOddBits)
    program = g_halfKeepOddBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfKeepEvenBits)
    program = g_halfKeepEvenBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSwapAdjacentBits)
    program = g_halfSwapAdjacentBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCompressOddBits)
    program = g_halfCompressOddBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCompressEvenBits)
    program = g_halfCompressEvenBitsProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfExpandLow8ToOdd)
    program = g_halfExpandLow8ToOddProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfExpandLow8ToEven)
    program = g_halfExpandLow8ToEvenProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfInterleaveBytes)
    program = g_halfInterleaveBytesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDeinterleaveBytes)
    program = g_halfDeinterleaveBytesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSwapBytes)
    program = g_halfSwapBytesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleXor)
    program = g_halfNibbleXorProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleOr)
    program = g_halfNibbleOrProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleAnd)
    program = g_halfNibbleAndProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleSum)
    program = g_halfNibbleSumProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleMax)
    program = g_halfNibbleMaxProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleMin)
    program = g_halfNibbleMinProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSwapAdjacentNibbles)
    program = g_halfSwapAdjacentNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRolNibbles)
    program = g_halfRolNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRorNibbles)
    program = g_halfRorNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfHasZeroNibble)
    program = g_halfHasZeroNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCountZeroNibbles)
    program = g_halfCountZeroNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBroadcastNibble)
    program = g_halfBroadcastNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSextNibble)
    program = g_halfSextNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfExtractNibble)
    program = g_halfExtractNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfInsertNibble)
    program = g_halfInsertNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAllNibblesEqual)
    program = g_halfAllNibblesEqualProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleRange)
    program = g_halfNibbleRangeProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaskNibbles)
    program = g_halfMaskNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBroadcastNibbleAt)
    program = g_halfBroadcastNibbleAtProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfReplaceNibble)
    program = g_halfReplaceNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfReverseNibbles)
    program = g_halfReverseNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfWidenNibbles)
    program = g_halfWidenNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDupNibbles)
    program = g_halfDupNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfFoldAdjacentNibbles)
    program = g_halfFoldAdjacentNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCountNonzeroNibbles)
    program = g_halfCountNonzeroNibblesProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAddNibble)
    program = g_halfAddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatAddNibble)
    program = g_halfSatAddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSubNibble)
    program = g_halfSubNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatSubNibble)
    program = g_halfSatSubNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulNibble)
    program = g_halfMulNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatMulNibble)
    program = g_halfSatMulNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDivNibble)
    program = g_halfDivNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfModNibble)
    program = g_halfModNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMinNibble)
    program = g_halfMinNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaxNibble)
    program = g_halfMaxNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClampNibble)
    program = g_halfClampNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAndNibble)
    program = g_halfAndNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfOrNibble)
    program = g_halfOrNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfXorNibble)
    program = g_halfXorNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfShlNibble)
    program = g_halfShlNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfShrNibble)
    program = g_halfShrNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRolNibble)
    program = g_halfRolNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRorNibble)
    program = g_halfRorNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNotNibble)
    program = g_halfNotNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNegNibble)
    program = g_halfNegNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAbsNibble)
    program = g_halfAbsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSignMaskNibble)
    program = g_halfSignMaskNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsZeroNibble)
    program = g_halfIsZeroNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsNonzeroNibble)
    program = g_halfIsNonzeroNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfEqNibble)
    program = g_halfEqNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNeNibble)
    program = g_halfNeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLtNibble)
    program = g_halfLtNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLeNibble)
    program = g_halfLeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGtNibble)
    program = g_halfGtNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGeNibble)
    program = g_halfGeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBetweenNibble)
    program = g_halfBetweenNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfOutsideNibble)
    program = g_halfOutsideNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopcountNibble)
    program = g_halfPopcountNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfParityNibble)
    program = g_halfParityNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfReverseBitsNibble)
    program = g_halfReverseBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsolateLsbNibble)
    program = g_halfIsolateLsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClearLsbNibble)
    program = g_halfClearLsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSmearLsbNibble)
    program = g_halfSmearLsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsolateMsbNibble)
    program = g_halfIsolateMsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClearMsbNibble)
    program = g_halfClearMsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSmearMsbNibble)
    program = g_halfSmearMsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLsbMaskNibble)
    program = g_halfLsbMaskNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfKeepOddBitsNibble)
    program = g_halfKeepOddBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfKeepEvenBitsNibble)
    program = g_halfKeepEvenBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSwapAdjacentBitsNibble)
    program = g_halfSwapAdjacentBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGrayEncodeNibble)
    program = g_halfGrayEncodeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGrayDecodeNibble)
    program = g_halfGrayDecodeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClzNibble)
    program = g_halfClzNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCtzNibble)
    program = g_halfCtzNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCloNibble)
    program = g_halfCloNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCtoNibble)
    program = g_halfCtoNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitLengthNibble)
    program = g_halfBitLengthNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsPowerOfTwoNibble)
    program = g_halfIsPowerOfTwoNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNextPow2Nibble)
    program = g_halfNextPow2NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPrevPow2Nibble)
    program = g_halfPrevPow2NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBroadcastLsbNibble)
    program = g_halfBroadcastLsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBroadcastMsbNibble)
    program = g_halfBroadcastMsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfParityFillNibble)
    program = g_halfParityFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotl1Nibble)
    program = g_halfRotl1NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotr1Nibble)
    program = g_halfRotr1NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNegateNibble)
    program = g_halfNegateNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIncWrapNibble)
    program = g_halfIncWrapNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDecWrapNibble)
    program = g_halfDecWrapNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNandNibble)
    program = g_halfNandNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNorNibble)
    program = g_halfNorNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfXnorNibble)
    program = g_halfXnorNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMajNibble)
    program = g_halfMajNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMuxNibble)
    program = g_halfMuxNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfImpliesNibble)
    program = g_halfImpliesNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNeqFillNibble)
    program = g_halfNeqFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAbsDiffNibble)
    program = g_halfAbsDiffNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfEqFillNibble)
    program = g_halfEqFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfOddFillNibble)
    program = g_halfOddFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfEvenFillNibble)
    program = g_halfEvenFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLtFillNibble)
    program = g_halfLtFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLeFillNibble)
    program = g_halfLeFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGtFillNibble)
    program = g_halfGtFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGeFillNibble)
    program = g_halfGeFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatIncNibble)
    program = g_halfSatIncNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatDecNibble)
    program = g_halfSatDecNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotl2Nibble)
    program = g_halfRotl2NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotl3Nibble)
    program = g_halfRotl3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAvgNibble)
    program = g_halfAvgNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMidNibble)
    program = g_halfMidNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMin3Nibble)
    program = g_halfMin3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMax3Nibble)
    program = g_halfMax3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRange3Nibble)
    program = g_halfRange3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSum3Nibble)
    program = g_halfSum3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatSum3Nibble)
    program = g_halfSatSum3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAvg3Nibble)
    program = g_halfAvg3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfXor3Nibble)
    program = g_halfXor3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulAddNibble)
    program = g_halfMulAddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatMulAddNibble)
    program = g_halfSatMulAddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulSubNibble)
    program = g_halfMulSubNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfEqual3FillNibble)
    program = g_halfEqual3FillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNeq3FillNibble)
    program = g_halfNeq3FillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAnyEqFillNibble)
    program = g_halfAnyEqFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAllDistinctFillNibble)
    program = g_halfAllDistinctFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBlendNibble)
    program = g_halfBlendNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfWeightedAddNibble)
    program = g_halfWeightedAddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitMergeNibble)
    program = g_halfBitMergeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatWeightedAddNibble)
    program = g_halfSatWeightedAddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaskSelectNibble)
    program = g_halfMaskSelectNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIfEqPickNibble)
    program = g_halfIfEqPickNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIfNePickNibble)
    program = g_halfIfNePickNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfThresholdPickNibble)
    program = g_halfThresholdPickNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfModMulNibble)
    program = g_halfModMulNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfModAddNibble)
    program = g_halfModAddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfModSubNibble)
    program = g_halfModSubNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCeilDivNibble)
    program = g_halfCeilDivNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfFloorDivNibble)
    program = g_halfFloorDivNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRoundDivNibble)
    program = g_halfRoundDivNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRemNibble)
    program = g_halfRemNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfShlWrapNibble)
    program = g_halfShlWrapNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfShrWrapNibble)
    program = g_halfShrWrapNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfFunnelShiftNibble)
    program = g_halfFunnelShiftNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotlWrapNibble)
    program = g_halfRotlWrapNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRotrWrapNibble)
    program = g_halfRotrWrapNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitPairSwapNibble)
    program = g_halfBitPairSwapNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNibbleMirror)
    program = g_halfNibbleMirrorProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfXorShiftNibble)
    program = g_halfXorShiftNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAddCarryFillNibble)
    program = g_halfAddCarryFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSubBorrowFillNibble)
    program = g_halfSubBorrowFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulOverflowFillNibble)
    program = g_halfMulOverflowFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfInterleaveLowNibble)
    program = g_halfInterleaveLowNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDeinterleaveEvenNibble)
    program = g_halfDeinterleaveEvenNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDeinterleaveOddNibble)
    program = g_halfDeinterleaveOddNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitDepositNibble)
    program = g_halfBitDepositNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitExtractNibble)
    program = g_halfBitExtractNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfReversePairsNibble)
    program = g_halfReversePairsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatShlNibble)
    program = g_halfSatShlNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRoundShrNibble)
    program = g_halfRoundShrNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMinParamNibble)
    program = g_halfMinParamNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAvgTruncNibble)
    program = g_halfAvgTruncNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaxParamNibble)
    program = g_halfMaxParamNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAbsDiffParamNibble)
    program = g_halfAbsDiffParamNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulHiNibble)
    program = g_halfMulHiNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSquareNibble)
    program = g_halfSquareNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsOneFillNibble)
    program = g_halfIsOneFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfRevBitsNibble)
    program = g_halfRevBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCubeNibble)
    program = g_halfCubeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatSquareNibble)
    program = g_halfSatSquareNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfOnesCompNibble)
    program = g_halfOnesCompNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfTwosCompNibble)
    program = g_halfTwosCompNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIncNibble)
    program = g_halfIncNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfToggleBitNibble)
    program = g_halfToggleBitNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDecNibble)
    program = g_halfDecNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSetBitNibble)
    program = g_halfSetBitNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfClearBitNibble)
    program = g_halfClearBitNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfTestBitNibble)
    program = g_halfTestBitNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfExtractBitNibble)
    program = g_halfExtractBitNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfKeepLowBitsNibble)
    program = g_halfKeepLowBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAndNotNibble)
    program = g_halfAndNotNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfOrNotNibble)
    program = g_halfOrNotNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfXorNotNibble)
    program = g_halfXorNotNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfKeepHighBitsNibble)
    program = g_halfKeepHighBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfScatterLsbNibble)
    program = g_halfScatterLsbNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfInsertBitNibble)
    program = g_halfInsertBitNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAvgRoundNibble)
    program = g_halfAvgRoundNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulLoNibble)
    program = g_halfMulLoNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAddSatParamNibble)
    program = g_halfAddSatParamNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSubSatParamNibble)
    program = g_halfSubSatParamNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNextMultipleNibble)
    program = g_halfNextMultipleNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPrevMultipleNibble)
    program = g_halfPrevMultipleNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMulSatNibble)
    program = g_halfMulSatNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfStepNibble)
    program = g_halfStepNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGateNibble)
    program = g_halfGateNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPassLtNibble)
    program = g_halfPassLtNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPassGtNibble)
    program = g_halfPassGtNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfStepLtNibble)
    program = g_halfStepLtNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPassLeNibble)
    program = g_halfPassLeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfStepGtNibble)
    program = g_halfStepGtNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfStepLeNibble)
    program = g_halfStepLeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPassEqNibble)
    program = g_halfPassEqNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPassNeNibble)
    program = g_halfPassNeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfStepNeNibble)
    program = g_halfStepNeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfStepEqNibble)
    program = g_halfStepEqNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMirrorNibble)
    program = g_halfMirrorNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSatMirrorNibble)
    program = g_halfSatMirrorNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfScale15Nibble)
    program = g_halfScale15NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfInvScale15Nibble)
    program = g_halfInvScale15NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSquareDiffNibble)
    program = g_halfSquareDiffNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSameSignNibble)
    program = g_halfSameSignNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDiffSignNibble)
    program = g_halfDiffSignNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfParityMatchNibble)
    program = g_halfParityMatchNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSignCopyNibble)
    program = g_halfSignCopyNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMagnitudeNibble)
    program = g_halfMagnitudeNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNegIfSignNibble)
    program = g_halfNegIfSignNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsqrtNibble)
    program = g_halfIsqrtNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPow2FillNibble)
    program = g_halfPow2FillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLog2FloorNibble)
    program = g_halfLog2FloorNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCeilPow2Nibble)
    program = g_halfCeilPow2NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfFloorPow2Nibble)
    program = g_halfFloorPow2NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfToggleLowNibble)
    program = g_halfToggleLowNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAsrNibble)
    program = g_halfAsrNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMod3Nibble)
    program = g_halfMod3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMod5Nibble)
    program = g_halfMod5NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGcdNibble)
    program = g_halfGcdNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLcmNibble)
    program = g_halfLcmNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfCoprimeFillNibble)
    program = g_halfCoprimeFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIsDivisibleNibble)
    program = g_halfIsDivisibleNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfShareNibble)
    program = g_halfShareNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfReduceNibble)
    program = g_halfReduceNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfBitAndFillNibble)
    program = g_halfBitAndFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSubsetMaskNibble)
    program = g_halfSubsetMaskNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfSupersetMaskNibble)
    program = g_halfSupersetMaskNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfHammingNibble)
    program = g_halfHammingNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfIntersectPopNibble)
    program = g_halfIntersectPopNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfUnionPopNibble)
    program = g_halfUnionPopNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfDisjointFillNibble)
    program = g_halfDisjointFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfEqualPopNibble)
    program = g_halfEqualPopNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGtPopNibble)
    program = g_halfGtPopNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLtPopNibble)
    program = g_halfLtPopNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfGePopNibble)
    program = g_halfGePopNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfLePopNibble)
    program = g_halfLePopNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfAvgBitsNibble)
    program = g_halfAvgBitsNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaxPopPickNibble)
    program = g_halfMaxPopPickNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMinPopPickNibble)
    program = g_halfMinPopPickNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopDeltaNibble)
    program = g_halfPopDeltaNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopSumNibble)
    program = g_halfPopSumNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopParityFillNibble)
    program = g_halfPopParityFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopSubSatNibble)
    program = g_halfPopSubSatNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopMulNibble)
    program = g_halfPopMulNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfEvenPopFillNibble)
    program = g_halfEvenPopFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfNePopFillNibble)
    program = g_halfNePopFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopMinNibble)
    program = g_halfPopMinNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopMaxNibble)
    program = g_halfPopMaxNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfOddPopFillNibble)
    program = g_halfOddPopFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopMod3Nibble)
    program = g_halfPopMod3NibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfMaj3FillNibble)
    program = g_halfMaj3FillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfZeroPopFillNibble)
    program = g_halfZeroPopFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfFullPopFillNibble)
    program = g_halfFullPopFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::DenseUint32HalfPopEqCountFillNibble)
    program = g_halfPopEqCountFillNibbleProgram;
  else if (kernel == WorldGenerationComputeKernel::TerrainFieldMax2)
    program = g_terrainFieldMax2Program;
  else if (kernel == WorldGenerationComputeKernel::TerrainFieldMin2)
    program = g_terrainFieldMin2Program;
  else if (kernel == WorldGenerationComputeKernel::TerrainFieldClampU16)
    program = g_terrainFieldClampU16Program;
  else if (kernel == WorldGenerationComputeKernel::BiomeIdBucket)
    program = g_biomeIdBucketProgram;
  else
    return false;
  if (!program || !SDL_GL_MakeCurrent(g_window, g_context))
    return false;

  using Clock = std::chrono::steady_clock;
  clearGlErrors();
  uint32_t count = (uint32_t)input.size();
  auto tUpload0 = Clock::now();
  glBindBuffer(GL_SHADER_STORAGE_BUFFER, g_ssbo);
  glBufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)(count * sizeof(uint32_t)),
      count ? input.ptr() : nullptr, GL_DYNAMIC_COPY);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, g_ssbo);
  auto tUpload1 = Clock::now();

  glUseProgram(program);
  GLint locParam = glGetUniformLocation(program, "uParameter");
  GLint locCount = glGetUniformLocation(program, "uCount");
  if (locParam >= 0)
    glUniform1ui(locParam, parameter);
  if (locCount >= 0)
    glUniform1ui(locCount, count);

  GLuint groups = count == 0 ? 1u : (count + 63u) / 64u;
  auto tDispatch0 = Clock::now();
  glDispatchCompute(groups, 1, 1);
  glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
  auto tDispatch1 = Clock::now();

  // Synchronous dispatch still waits here; async path uses createFence/pollFence/pumpFences
  // so WorldThread can advance without a blocking ClientWaitSync on the update tick.
  GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
  if (!fence)
    return false;
  auto tFence0 = Clock::now();
  GLenum wait = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 5'000'000'000ULL);
  auto tFence1 = Clock::now();
  glDeleteSync(fence);
  if (wait != GL_ALREADY_SIGNALED && wait != GL_CONDITION_SATISFIED)
    return false;

  output = List<uint32_t>(count, 0u);
  auto tRead0 = Clock::now();
  if (count)
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)(count * sizeof(uint32_t)),
        output.ptr());
  auto tRead1 = Clock::now();
  glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
  glUseProgram(0);
  if (clearGlErrors())
    return false;

  WorldGenerationComputeGlTransportTiming timing;
  timing.wordCount = input.size();
  timing.uploadUs =
      (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(tUpload1 - tUpload0).count();
  timing.dispatchUs =
      (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(tDispatch1 - tDispatch0).count();
  timing.fenceUs =
      (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(tFence1 - tFence0).count();
  timing.readbackUs =
      (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(tRead1 - tRead0).count();
  timing.valid = true;
  g_lastTransportTiming = timing;
  return true;
}

GLuint terrainProgramFor(WorldGenerationComputeKernel kernel) {
  if (kernel == WorldGenerationComputeKernel::TerrainFieldMax2)
    return g_terrainFieldMax2Program;
  if (kernel == WorldGenerationComputeKernel::TerrainFieldMin2)
    return g_terrainFieldMin2Program;
  if (kernel == WorldGenerationComputeKernel::TerrainFieldClampU16)
    return g_terrainFieldClampU16Program;
  if (kernel == WorldGenerationComputeKernel::BiomeIdBucket)
    return g_biomeIdBucketProgram;
  return 0;
}

bool WorldGenerationComputeGlDevice::dispatchPipeline(List<WorldGenerationComputeKernel> const& kernels,
    List<uint32_t> const& parameters, uint32_t kernelVersion, List<uint32_t> const& input,
    List<uint32_t>& output, uint32_t passes) {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return false;
  std::call_once(g_probeOnce, runProbe);
  if (!g_info.computeAvailable || !g_context || !g_window)
    return false;
  if (kernelVersion != 1u || passes == 0u || kernels.empty() || kernels.size() != parameters.size())
    return false;
  if (!SDL_GL_MakeCurrent(g_window, g_context))
    return false;

  for (WorldGenerationComputeKernel kernel : kernels) {
    if (!terrainProgramFor(kernel))
      return false;
  }

  clearGlErrors();
  uint32_t count = (uint32_t)input.size();
  glBindBuffer(GL_SHADER_STORAGE_BUFFER, g_ssbo);
  glBufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)(count * sizeof(uint32_t)),
      count ? input.ptr() : nullptr, GL_DYNAMIC_COPY);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, g_ssbo);

  GLuint groups = count == 0 ? 1u : (count + 63u) / 64u;
  for (uint32_t pass = 0; pass < passes; ++pass) {
    for (size_t i = 0; i < kernels.size(); ++i) {
      GLuint program = terrainProgramFor(kernels[i]);
      glUseProgram(program);
      GLint locParam = glGetUniformLocation(program, "uParameter");
      GLint locCount = glGetUniformLocation(program, "uCount");
      if (locParam >= 0)
        glUniform1ui(locParam, parameters[i]);
      if (locCount >= 0)
        glUniform1ui(locCount, count);
      glDispatchCompute(groups, 1, 1);
      glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }
  }
  glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);

  GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
  if (!fence)
    return false;
  GLenum wait = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 5'000'000'000ULL);
  glDeleteSync(fence);
  if (wait != GL_ALREADY_SIGNALED && wait != GL_CONDITION_SATISFIED)
    return false;

  output = List<uint32_t>(count, 0u);
  if (count)
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)(count * sizeof(uint32_t)),
        output.ptr());
  glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
  glUseProgram(0);
  return !clearGlErrors();
}

void WorldGenerationComputeGlDevice::adoptOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_ownerThread = std::this_thread::get_id();
  g_hasOwnerThread = true;
}

void WorldGenerationComputeGlDevice::clearOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  g_hasOwnerThread = false;
  g_ownerThread = std::thread::id{};
}

bool WorldGenerationComputeGlDevice::hasOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_hasOwnerThread;
}

bool WorldGenerationComputeGlDevice::isOwnerThread() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  return g_hasOwnerThread && std::this_thread::get_id() == g_ownerThread;
}

Maybe<WorldGenerationComputeGlFence> WorldGenerationComputeGlDevice::createFence() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return {};
  std::call_once(g_probeOnce, runProbe);

  GlFenceEntry entry;
  if (g_info.computeAvailable && g_context && g_window && SDL_GL_MakeCurrent(g_window, g_context)) {
    entry.sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!entry.sync) {
      entry.status = WorldGenerationComputeGlFenceStatus::Failed;
    } else {
      // Ensure the fence is flushable for non-blocking polls.
      glFlush();
    }
  } else {
    // No live compute context: simulated Pending fence (pumpFences signals).
    entry.sync = nullptr;
  }

  WorldGenerationComputeGlFence fence;
  fence.id = g_nextFenceId++;
  g_fences[fence.id] = entry;
  return fence;
}

WorldGenerationComputeGlFenceStatus WorldGenerationComputeGlDevice::pollFence(
    WorldGenerationComputeGlFence fence) noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked() || fence.id == 0)
    return WorldGenerationComputeGlFenceStatus::Invalid;
  auto it = g_fences.find(fence.id);
  if (it == g_fences.end())
    return WorldGenerationComputeGlFenceStatus::Invalid;
  if (it->second.sync && g_window && g_context)
    SDL_GL_MakeCurrent(g_window, g_context);
  return pollFenceEntryUnlocked(it->second);
}

size_t WorldGenerationComputeGlDevice::pumpFences(size_t maxCompletions) noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return 0;
  if (g_window && g_context)
    SDL_GL_MakeCurrent(g_window, g_context);
  size_t completed = 0;
  for (auto& pair : g_fences) {
    if (maxCompletions && completed >= maxCompletions)
      break;
    if (pair.second.status != WorldGenerationComputeGlFenceStatus::Pending)
      continue;
    if (pair.second.sync) {
      auto before = pair.second.status;
      pollFenceEntryUnlocked(pair.second);
      if (pair.second.status != before
          && pair.second.status != WorldGenerationComputeGlFenceStatus::Pending)
        ++completed;
    } else {
      // Simulated fence: non-blocking signal.
      pair.second.status = WorldGenerationComputeGlFenceStatus::Signaled;
      ++completed;
    }
  }
  return completed;
}

bool WorldGenerationComputeGlDevice::retireFence(WorldGenerationComputeGlFence fence) noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked() || fence.id == 0)
    return false;
  auto it = g_fences.find(fence.id);
  if (it == g_fences.end())
    return false;
  destroyFenceSyncUnlocked(it->second);
  g_fences.erase(it);
  return true;
}

size_t WorldGenerationComputeGlDevice::pendingFenceCount() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  size_t n = 0;
  for (auto const& pair : g_fences) {
    if (pair.second.status == WorldGenerationComputeGlFenceStatus::Pending)
      ++n;
  }
  return n;
}

void WorldGenerationComputeGlDevice::shutdown() noexcept {
  std::lock_guard<std::mutex> lock(g_glMutex);
  if (!ownerAllowsUnlocked())
    return;
  for (auto& pair : g_fences)
    destroyFenceSyncUnlocked(pair.second);
  g_fences.clear();
  destroyContextUnlocked();
  // Preserve buildEnabled; clear live probe state so a later probeCapabilities()
  // can recreate the context (tests / multi-driver harness isolation).
  bool buildEnabled = g_info.buildEnabled;
  g_info = {};
  g_info.buildEnabled = buildEnabled;
  g_probeOnce.~once_flag();
  new (&g_probeOnce) std::once_flag();
}

}

#endif
