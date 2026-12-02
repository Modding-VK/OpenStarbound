#pragma once

#include "StarMaybe.hpp"

#include <cstdint>

namespace Star {

// Opaque Application → WorldThread GL share donor + optional SHARE_WITH sibling.
// Same-process only. Public API never returns native GL pointers.
// Creating a shared sibling does NOT activate rendererShareSupported(); MakeCurrent
// sync must complete first. DenseUint32 unrelated. No 50% claim.

struct GlShareDonorToken {
  uint64_t id = 0;
  bool valid() const noexcept { return id != 0; }
  explicit operator bool() const noexcept { return valid(); }
  bool operator==(GlShareDonorToken const& o) const noexcept { return id == o.id; }
  bool operator!=(GlShareDonorToken const& o) const noexcept { return id != o.id; }
};

struct GlShareNativePair {
  void* context = nullptr;
  void* window = nullptr;
};

class GlShareDonorRegistry {
public:
  static constexpr char const* BackendSdl3 = "SDL3";

  static bool hookImplemented() noexcept;
  static bool shareSyncWired() noexcept; // sibling created (handoff may be pending/claimed)
  // "not_wired" | "wired_unclaimed" | "wired_claimed"
  static char const* shareSyncClaimState() noexcept;
  // True while GlDevice owns a claimed sibling (OT-25 republish harden).
  static bool hasClaimedSharedSibling() noexcept;

  // Product opt-in latch (default off). Application sets on publish; clears on revoke.
  // GlDevice::rendererShareSupported also requires a claimed sibling.
  static void setProductShareOptIn(bool enabled) noexcept;
  static bool productShareOptIn() noexcept;

  // Application: publish donor context + window (needed for MakeCurrent + SHARE_WITH).
  // Refuses (returns {}) while a sibling is still registered (claimed or unclaimed):
  // never clear claimed bookkeeping without GlDevice notifyClaimedSiblingDestroyed;
  // unclaimed must be takeUnclaimedSharedSiblingForDestroy first.
  static Maybe<GlShareDonorToken> publish(
      void* nativeContext, void* nativeWindow, char const* backend) noexcept;
  static void revoke(GlShareDonorToken token) noexcept;
  static void revokeAll() noexcept;

  static bool isValid(GlShareDonorToken token) noexcept;
  static bool hasActiveDonor() noexcept;
  static Maybe<GlShareDonorToken> activeToken() noexcept;
  static char const* activeBackend() noexcept;

  // Application-thread only: after SHARE_WITH create, attach sibling for WorldThread.
  // Registry takes bookkeeping; native destroy is caller's duty until claim, then GlDevice's.
  static bool attachSharedSibling(
      GlShareDonorToken token, void* sharedContext, void* sharedWindow) noexcept;
  static bool hasUnclaimedSharedSibling() noexcept;

  // WorldThread / GlDevice: claim ownership of the sibling (at most once).
  static Maybe<GlShareNativePair> claimSharedSibling(GlShareDonorToken token) noexcept;

  // Restricted: Application MakeCurrent(donor) before SHARE_WITH create.
  static Maybe<GlShareNativePair> donorNativeForShareCreate(GlShareDonorToken token) noexcept;

  // When Application revokes and sibling was never claimed, returns natives to destroy.
  static Maybe<GlShareNativePair> takeUnclaimedSharedSiblingForDestroy(
      GlShareDonorToken token) noexcept;

  // GlDevice notifies registry that claimed sibling was destroyed on shutdown.
  static void notifyClaimedSiblingDestroyed(GlShareDonorToken token) noexcept;

  static char const* status() noexcept;

private:
  GlShareDonorRegistry() = delete;
};

}
