#pragma once

#include "StarMaybe.hpp"

#include <cstdint>

namespace Star {

// Opaque Application → WorldThread GL share *donor* handle (H4 Gap-3 unlock).
// Same-process only. Never exposes SDL_GLContext* / native pointers to callers.
// Publishing a donor does NOT activate renderer↔compute share; SHARE_WITH /
// MakeCurrent sync remains a separate tip. DenseUint32 unrelated. No 50% claim.

struct GlShareDonorToken {
  uint64_t id = 0;
  bool valid() const noexcept { return id != 0; }
  explicit operator bool() const noexcept { return valid(); }
  bool operator==(GlShareDonorToken const& o) const noexcept { return id == o.id; }
  bool operator!=(GlShareDonorToken const& o) const noexcept { return id != o.id; }
};

class GlShareDonorRegistry {
public:
  static constexpr char const* BackendSdl3 = "SDL3";

  // True once this Application-facing registry API exists in the build.
  static bool hookImplemented() noexcept;

  // Opt-in publish of the client renderer context as a donor. Pass the native
  // context only from Application; it is stored privately and never returned.
  static Maybe<GlShareDonorToken> publish(void* nativeContext, char const* backend) noexcept;
  static void revoke(GlShareDonorToken token) noexcept;
  static void revokeAll() noexcept;

  static bool isValid(GlShareDonorToken token) noexcept;
  static bool hasActiveDonor() noexcept;
  static Maybe<GlShareDonorToken> activeToken() noexcept;
  static char const* activeBackend() noexcept;

  // Observation string for probes/Desktop (no native pointers).
  static char const* status() noexcept;

private:
  GlShareDonorRegistry() = delete;
};

}
