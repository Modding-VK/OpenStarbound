#pragma once

#include "StarWorldGenerationPlatformMatrix.hpp"

#include <cstdint>

namespace Star {

// H5 TD-01 (fora-painel): catalog + cite of L5 Tracy *diagnostic* zone literals.
// Zones themselves are STAR_TRACE_ZONE no-ops on Normal builds. This header never
// enables STAR_ENABLE_TRACY, never flips tracyAllowed on Normal, and never treats
// Tracy as sole proof for VAL-03/L5. DenseUint32 / Desktop TD-05 / Build out of scope.

enum class WorldGenerationH5Td01L5TracyZoneId : uint8_t {
  Envelope = 0,
  ServerTileMaterializePrivate = 1,
  BridgeChannelsForLiveInstall = 2,
  LiveInstallInstall = 3,
  LiveInstallRollback = 4,
  Count = 5
};

struct WorldGenerationH5Td01L5TracyZoneCatalog {
  static constexpr unsigned ModelVersion = 1;
  static constexpr uint32_t ZoneCount = 5;

  static constexpr char const* Envelope =
      "WG L5 materializeServerTileThenInstallLive";
  static constexpr char const* ServerTileMaterializePrivate =
      "WG L5 serverTileMaterialize private";
  static constexpr char const* BridgeChannelsForLiveInstall =
      "WG L5 bridgeChannelsForLiveInstall";
  static constexpr char const* LiveInstallInstall = "WG L5 liveInstall install";
  static constexpr char const* LiveInstallRollback = "WG L5 liveInstall rollback";

  // FNV-1a 64 of the five literals in enum order, each followed by NUL.
  static constexpr uint64_t GoldenZoneSetFingerprint = 0xa2d6413d62eb6cd7ull;
};

inline char const* worldGenerationH5Td01L5TracyZoneLiteral(
    WorldGenerationH5Td01L5TracyZoneId id) noexcept {
  switch (id) {
    case WorldGenerationH5Td01L5TracyZoneId::Envelope:
      return WorldGenerationH5Td01L5TracyZoneCatalog::Envelope;
    case WorldGenerationH5Td01L5TracyZoneId::ServerTileMaterializePrivate:
      return WorldGenerationH5Td01L5TracyZoneCatalog::ServerTileMaterializePrivate;
    case WorldGenerationH5Td01L5TracyZoneId::BridgeChannelsForLiveInstall:
      return WorldGenerationH5Td01L5TracyZoneCatalog::BridgeChannelsForLiveInstall;
    case WorldGenerationH5Td01L5TracyZoneId::LiveInstallInstall:
      return WorldGenerationH5Td01L5TracyZoneCatalog::LiveInstallInstall;
    case WorldGenerationH5Td01L5TracyZoneId::LiveInstallRollback:
      return WorldGenerationH5Td01L5TracyZoneCatalog::LiveInstallRollback;
    case WorldGenerationH5Td01L5TracyZoneId::Count:
      break;
  }
  return nullptr;
}

inline uint64_t worldGenerationH5Td01L5TracyZoneSetFingerprintFromLiterals(
    char const* const* literals, uint32_t count) noexcept {
  uint64_t hash = 0xcbf29ce484222325ull;
  for (uint32_t i = 0; i < count; ++i) {
    char const* s = literals[i];
    if (!s)
      continue;
    for (char const* p = s; *p; ++p) {
      hash ^= static_cast<uint64_t>(static_cast<unsigned char>(*p));
      hash *= 0x100000001b3ull;
    }
    hash ^= 0ull;
    hash *= 0x100000001b3ull;
  }
  return hash;
}

inline uint64_t worldGenerationH5Td01L5TracyZoneSetFingerprint() noexcept {
  char const* literals[WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount] = {
      WorldGenerationH5Td01L5TracyZoneCatalog::Envelope,
      WorldGenerationH5Td01L5TracyZoneCatalog::ServerTileMaterializePrivate,
      WorldGenerationH5Td01L5TracyZoneCatalog::BridgeChannelsForLiveInstall,
      WorldGenerationH5Td01L5TracyZoneCatalog::LiveInstallInstall,
      WorldGenerationH5Td01L5TracyZoneCatalog::LiveInstallRollback};
  return worldGenerationH5Td01L5TracyZoneSetFingerprintFromLiterals(
      literals, WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount);
}

inline bool worldGenerationH5Td01L5TracyZonesCatalogComplete() noexcept {
  if (WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount
      != static_cast<uint32_t>(WorldGenerationH5Td01L5TracyZoneId::Count))
    return false;
  for (uint32_t i = 0; i < WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount; ++i) {
    auto id = static_cast<WorldGenerationH5Td01L5TracyZoneId>(i);
    char const* lit = worldGenerationH5Td01L5TracyZoneLiteral(id);
    if (!lit || lit[0] == '\0')
      return false;
  }
  return worldGenerationH5Td01L5TracyZoneSetFingerprint()
      == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
}

struct WorldGenerationH5Td01L5TracyZonesCite {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  uint32_t zoneCount = WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount;
  uint64_t zoneSetFingerprint = 0;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool l5PathCovered = true;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;

  bool valid() const noexcept {
    return tipPrefix != 0 && zoneCount == WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount
        && zoneSetFingerprint != 0
        && zoneSetFingerprint == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint
        && !tracyInNormalBuild && tracyNormalBuildRefused && !diagnosticSoleProof
        && l5PathCovered && !writesWorldStorage && !streamingRealSoleProof;
  }
};

struct WorldGenerationH5Td01L5TracyZonesInputs {
  uint32_t tipPrefix = 0;
  bool requireNormalTracyRefused = true;
};

struct WorldGenerationH5Td01L5TracyZonesReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  uint64_t zoneSetFingerprint = 0;
  bool catalogComplete = false;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool l5PathCovered = false;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;
  bool normalBuildDistinctFromDiagnostic = false;
  bool readyForTd01Cite = false;
  WorldGenerationH5Td01L5TracyZonesCite cite{};
};

inline bool composeWorldGenerationH5Td01L5TracyZonesCite(
    WorldGenerationH5Td01L5TracyZonesInputs const& inputs,
    WorldGenerationH5Td01L5TracyZonesReport& report) {
  report = {};
  report.tipPrefix = inputs.tipPrefix;
  report.tracyInNormalBuild = false;
  report.tracyNormalBuildRefused = true;
  report.diagnosticSoleProof = false;
  report.writesWorldStorage = false;
  report.streamingRealSoleProof = false;
  report.l5PathCovered = true;
  report.catalogComplete = worldGenerationH5Td01L5TracyZonesCatalogComplete();
  report.zoneSetFingerprint = worldGenerationH5Td01L5TracyZoneSetFingerprint();

  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  auto diagnostic = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Diagnostic);
  report.normalBuildDistinctFromDiagnostic = normal.distinguishableFromOther
      && diagnostic.distinguishableFromOther && !normal.tracyAllowed && diagnostic.tracyAllowed
      && normal.tracyAllowed != diagnostic.tracyAllowed;

  if (inputs.tipPrefix == 0 || !report.catalogComplete || !report.normalBuildDistinctFromDiagnostic)
    return false;
  if (inputs.requireNormalTracyRefused
      && (normal.tracyAllowed || report.tracyInNormalBuild || !report.tracyNormalBuildRefused))
    return false;

  report.cite.tipPrefix = inputs.tipPrefix;
  report.cite.zoneCount = WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount;
  report.cite.zoneSetFingerprint = report.zoneSetFingerprint;
  report.cite.tracyInNormalBuild = false;
  report.cite.tracyNormalBuildRefused = true;
  report.cite.diagnosticSoleProof = false;
  report.cite.l5PathCovered = true;
  report.cite.writesWorldStorage = false;
  report.cite.streamingRealSoleProof = false;

  report.readyForTd01Cite = report.cite.valid() && report.catalogComplete
      && report.normalBuildDistinctFromDiagnostic && !report.diagnosticSoleProof;
  return report.readyForTd01Cite;
}

inline bool worldGenerationH5Td01L5TracyZonesCiteReady(
    WorldGenerationH5Td01L5TracyZonesReport const& report) noexcept {
  return report.readyForTd01Cite;
}

}
