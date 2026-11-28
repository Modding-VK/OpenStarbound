#pragma once

#include <cstddef>
#include <cstdint>

namespace Star {

// GPU-02 / m50 renderer↔compute share admission (limited, cloud-safe):
// Name the gates required before a client-renderer GL context could be shared
// with WorldThread compute. This tip NEVER activates share:
//   rendererShareSupported() stays false; contextRole never becomes RendererShared.
// Activation is BLOCKED (see activationBlockReasons) — not safe without a public
// donor API, audited cross-thread GL plan, and independent review.
// No SDL/WGL/GLX share lists; no DenseUint32 path; no 50% claim.

enum class WorldGenerationComputeRendererShareVerdict : uint8_t {
  GatesNamedShareInactive = 0, // all gates present; share still inactive
  RefusedNoDonor = 1,
  RefusedCrossProcess = 2,
  RefusedNoSyncPlan = 3,
  RefusedNoWorldThreadOwner = 4,
  RefusedDenseUint32Policy = 5,
  RefusedActivationBlocked = 6 // explicit activation request refused
};

struct WorldGenerationComputeRendererShareOffer {
  // Opaque donor token presence only — never store a real GL/SDL pointer here.
  bool hasDonorContextToken = false;
  bool donorSameProcess = false;
  bool auditedSyncPlan = false;
  bool worldThreadOwnsCompute = false;
  // If true, refuse: DenseUint32 horizontal STOP extends to share policy.
  bool requestDenseUint32Share = false;
  // If true, refuse: activation is documented-blocked in this tip.
  bool requestActivation = false;
};

struct WorldGenerationComputeRendererShareRecord {
  WorldGenerationComputeRendererShareVerdict verdict =
      WorldGenerationComputeRendererShareVerdict::RefusedNoDonor;
  bool shareActivated = false; // always false in this tip
  char const* reason = "uninitialized";
};

class WorldGenerationComputeRendererShareGate {
public:
  WorldGenerationComputeRendererShareGate() = default;

  // Evaluate admission. Never activates share; never mutates GL contexts.
  WorldGenerationComputeRendererShareRecord evaluate(
      WorldGenerationComputeRendererShareOffer const& offer) noexcept;

  WorldGenerationComputeRendererShareRecord const& lastRecord() const noexcept {
    return m_last;
  }
  size_t clear() noexcept;

  static char const* shareVerdictName(
      WorldGenerationComputeRendererShareVerdict verdict) noexcept;
  // Stable observation string for probes/tests (share never supported here).
  static char const* admissionStatus() noexcept;
  // Why activation is refused even when admission gates are named.
  static char const* activationBlockReasons() noexcept;

private:
  WorldGenerationComputeRendererShareRecord m_last{};
};

}
