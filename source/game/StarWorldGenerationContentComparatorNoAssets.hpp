#pragma once

#include "StarWorldGenerationEquivalenceVersion.hpp"

#include <cstddef>
#include <cstdint>

namespace Star {

// H5 MOD-02 residual m25 (fora-painel): digest synthetic content buffers into
// domain digests and decide equivalence. Never opens WorldStorage/saves,
// multiplayer, or live world content.

struct WorldGenerationSyntheticContentView {
  uint32_t const* tiles = nullptr;
  size_t tileCount = 0;
  uint32_t const* liquids = nullptr;
  size_t liquidCount = 0;
  uint32_t const* collision = nullptr;
  size_t collisionCount = 0;
  uint64_t const* identities = nullptr;
  size_t identityCount = 0;
  uint64_t metadata = 0;
  bool metadataPresent = false;
};

struct WorldGenerationContentComparatorNoAssetsReport {
  static constexpr unsigned ModelVersion = 1;
  WorldGenerationEquivalenceDomainDigest digest;
  WorldGenerationEquivalenceDecision decision;
  bool writesWorldStorage = false;
  bool multiplayerComparatorRefused = true;
  bool liveWorldRefused = true;
  bool readyForTwentyFivePctClaim = false;
};

inline uint64_t fingerprintWorldGenerationWords32(
    uint32_t const* words, size_t count, uint64_t seed) noexcept {
  uint64_t h = 0xcbf29ce484222325ull ^ seed;
  if (!words || count == 0)
    return h;
  for (size_t i = 0; i < count; ++i) {
    h ^= static_cast<uint64_t>(words[i]) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    h *= 0x100000001b3ull;
  }
  h ^= static_cast<uint64_t>(count);
  return h;
}

inline uint64_t fingerprintWorldGenerationWords64(
    uint64_t const* words, size_t count, uint64_t seed) noexcept {
  uint64_t h = 0xcbf29ce484222325ull ^ seed;
  if (!words || count == 0)
    return h;
  for (size_t i = 0; i < count; ++i) {
    h ^= words[i] + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    h *= 0x100000001b3ull;
  }
  h ^= static_cast<uint64_t>(count);
  return h;
}

inline bool digestWorldGenerationSyntheticContent(
    WorldGenerationSyntheticContentView const& view,
    WorldGenerationEquivalenceDomainDigest& out) noexcept {
  out = {};
  bool any = false;
  if (view.tiles && view.tileCount > 0) {
    out.present.include(WorldGenerationEquivalenceDomain::Tiles);
    out.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Tiles)] =
        fingerprintWorldGenerationWords32(view.tiles, view.tileCount, 0x74696c65ull);
    any = true;
  }
  if (view.liquids && view.liquidCount > 0) {
    out.present.include(WorldGenerationEquivalenceDomain::Liquids);
    out.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Liquids)] =
        fingerprintWorldGenerationWords32(view.liquids, view.liquidCount, 0x6c697175ull);
    any = true;
  }
  if (view.collision && view.collisionCount > 0) {
    out.present.include(WorldGenerationEquivalenceDomain::Collision);
    out.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Collision)] =
        fingerprintWorldGenerationWords32(view.collision, view.collisionCount, 0x636f6c6cull);
    any = true;
  }
  if (view.identities && view.identityCount > 0) {
    out.present.include(WorldGenerationEquivalenceDomain::Identities);
    out.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Identities)] =
        fingerprintWorldGenerationWords64(view.identities, view.identityCount, 0x6964656eull);
    any = true;
  }
  if (view.metadataPresent) {
    out.present.include(WorldGenerationEquivalenceDomain::Metadata);
    out.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Metadata)] =
        view.metadata ^ 0x6d657461ull;
    any = true;
  }
  return any;
}

inline bool compareWorldGenerationSyntheticContent(
    WorldGenerationEquivalenceVersion const& leftVer,
    WorldGenerationEquivalenceVersion const& rightVer,
    WorldGenerationSyntheticContentView const& left,
    WorldGenerationSyntheticContentView const& right,
    WorldGenerationEquivalenceFieldMask allowedNormalization,
    WorldGenerationContentComparatorNoAssetsReport& report) noexcept {
  report = {};
  report.writesWorldStorage = false;
  report.multiplayerComparatorRefused = true;
  report.liveWorldRefused = true;

  WorldGenerationEquivalenceDomainDigest leftDigest;
  WorldGenerationEquivalenceDomainDigest rightDigest;
  if (!digestWorldGenerationSyntheticContent(left, leftDigest))
    return false;
  if (!digestWorldGenerationSyntheticContent(right, rightDigest))
    return false;

  report.digest = leftDigest;
  report.decision = compareWorldGenerationEquivalenceDigests(
      leftVer, rightVer, leftDigest, rightDigest, allowedNormalization);
  report.readyForTwentyFivePctClaim = report.decision.equivalent
      && report.decision.versionCompatible && !report.writesWorldStorage
      && report.multiplayerComparatorRefused && report.liveWorldRefused;
  return report.decision.equivalent;
}

}
