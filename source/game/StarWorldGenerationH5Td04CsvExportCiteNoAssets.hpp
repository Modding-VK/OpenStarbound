#pragma once

#include "StarWorldGenerationPlatformMatrix.hpp"

#include <cstdint>

namespace Star {

// H5 TD-04 option B (fora-painel): NoAssets cite of the tracy-csvexport contract.
// Pins Tracy revision (same FetchContent SHA) + Z1–Z5 `-f` filter catalog for
// headless export. Does NOT ship csvexport binary, does NOT require Desktop
// capture (TD-05 HOLD), never enables STAR_ENABLE_TRACY on Normal, never
// sole-proofs VAL/L5. DenseUint32 / Programs / Build dispatch out of scope.

struct WorldGenerationH5Td04CsvExportCiteCatalog {
  static constexpr unsigned ModelVersion = 1;
  static constexpr uint32_t FilterCount = 5;
  static constexpr char const* TracyVersion = "0.11.2";
  // Same revision as source/CMakeLists.txt FetchContent + windows-tracy-ci.
  static constexpr char const* TracyRevision =
      "b8c2e25c3d02009059e09f623072921677dd6bb4";
  static constexpr char const* OptionLabel = "B";
  static constexpr char const* ToolName = "tracy-csvexport";

  // Z1–Z5 csvexport `-f` filters (= TD-01 L5 zone literals).
  static constexpr char const* FilterZ1 =
      "WG L5 materializeServerTileThenInstallLive";
  static constexpr char const* FilterZ2 = "WG L5 serverTileMaterialize private";
  static constexpr char const* FilterZ3 = "WG L5 bridgeChannelsForLiveInstall";
  static constexpr char const* FilterZ4 = "WG L5 liveInstall install";
  static constexpr char const* FilterZ5 = "WG L5 liveInstall rollback";

  // FNV-1a 64 of the five filter literals in Z1–Z5 order, each followed by NUL
  // (matches TD-01 GoldenZoneSetFingerprint).
  static constexpr uint64_t GoldenFilterSetFingerprint = 0xa2d6413d62eb6cd7ull;

  // FNV-1a 64 of TracyRevision NUL + Z1..Z5 NUL (TD-04 cite identity).
  static constexpr uint64_t GoldenCiteFingerprint = 0x5313cdcf98e5692full;
};

inline char const* worldGenerationH5Td04CsvExportFilterLiteral(uint32_t index) noexcept {
  using Cat = WorldGenerationH5Td04CsvExportCiteCatalog;
  switch (index) {
    case 0:
      return Cat::FilterZ1;
    case 1:
      return Cat::FilterZ2;
    case 2:
      return Cat::FilterZ3;
    case 3:
      return Cat::FilterZ4;
    case 4:
      return Cat::FilterZ5;
    default:
      break;
  }
  return nullptr;
}

inline uint64_t worldGenerationH5Td04Fnv1aNulTerminatedParts(
    char const* const* parts, uint32_t count) noexcept {
  uint64_t hash = 0xcbf29ce484222325ull;
  for (uint32_t i = 0; i < count; ++i) {
    char const* s = parts[i];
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

inline uint64_t worldGenerationH5Td04CsvExportFilterSetFingerprint() noexcept {
  using Cat = WorldGenerationH5Td04CsvExportCiteCatalog;
  char const* parts[Cat::FilterCount] = {
      Cat::FilterZ1, Cat::FilterZ2, Cat::FilterZ3, Cat::FilterZ4, Cat::FilterZ5};
  return worldGenerationH5Td04Fnv1aNulTerminatedParts(parts, Cat::FilterCount);
}

inline uint64_t worldGenerationH5Td04CsvExportCiteFingerprint() noexcept {
  using Cat = WorldGenerationH5Td04CsvExportCiteCatalog;
  char const* parts[1 + Cat::FilterCount] = {Cat::TracyRevision,
      Cat::FilterZ1,
      Cat::FilterZ2,
      Cat::FilterZ3,
      Cat::FilterZ4,
      Cat::FilterZ5};
  return worldGenerationH5Td04Fnv1aNulTerminatedParts(parts, 1 + Cat::FilterCount);
}

inline bool worldGenerationH5Td04CsvExportCiteCatalogComplete() noexcept {
  using Cat = WorldGenerationH5Td04CsvExportCiteCatalog;
  if (Cat::TracyRevision[0] == '\0' || Cat::TracyVersion[0] == '\0'
      || Cat::ToolName[0] == '\0' || Cat::OptionLabel[0] == '\0')
    return false;
  for (uint32_t i = 0; i < Cat::FilterCount; ++i) {
    char const* lit = worldGenerationH5Td04CsvExportFilterLiteral(i);
    if (!lit || lit[0] == '\0')
      return false;
  }
  return worldGenerationH5Td04CsvExportFilterSetFingerprint()
          == Cat::GoldenFilterSetFingerprint
      && worldGenerationH5Td04CsvExportCiteFingerprint() == Cat::GoldenCiteFingerprint;
}

struct WorldGenerationH5Td04CsvExportCite {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  uint32_t filterCount = WorldGenerationH5Td04CsvExportCiteCatalog::FilterCount;
  uint64_t filterSetFingerprint = 0;
  uint64_t citeFingerprint = 0;
  bool tracyRevisionPinned = true;
  bool shipsCsvExportBinary = false;
  bool requiresDesktopCapture = false;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool desktopTd05CaptureRequired = false;
  bool doesNotDispatchBuildYml = true;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;

  bool valid() const noexcept {
    using Cat = WorldGenerationH5Td04CsvExportCiteCatalog;
    return tipPrefix != 0 && filterCount == Cat::FilterCount
        && filterSetFingerprint == Cat::GoldenFilterSetFingerprint
        && citeFingerprint == Cat::GoldenCiteFingerprint && tracyRevisionPinned
        && !shipsCsvExportBinary && !requiresDesktopCapture && !tracyInNormalBuild
        && tracyNormalBuildRefused && !diagnosticSoleProof
        && !desktopTd05CaptureRequired && doesNotDispatchBuildYml
        && !writesWorldStorage && !streamingRealSoleProof;
  }
};

struct WorldGenerationH5Td04CsvExportCiteInputs {
  uint32_t tipPrefix = 0;
  bool requireNormalTracyRefused = true;
  bool forbidCsvExportBinary = true;
  bool forbidDesktopTd05 = true;
};

struct WorldGenerationH5Td04CsvExportCiteReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  bool catalogLiteralsStable = false;
  bool normalBuildDistinctFromDiagnostic = false;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool desktopTd05CaptureRequired = false;
  bool shipsCsvExportBinary = false;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;
  bool readyForTd04Cite = false;
  WorldGenerationH5Td04CsvExportCite cite{};
};

inline bool composeWorldGenerationH5Td04CsvExportCite(
    WorldGenerationH5Td04CsvExportCiteInputs const& inputs,
    WorldGenerationH5Td04CsvExportCiteReport& report) {
  using Cat = WorldGenerationH5Td04CsvExportCiteCatalog;
  report = {};
  report.tipPrefix = inputs.tipPrefix;
  report.tracyInNormalBuild = false;
  report.tracyNormalBuildRefused = true;
  report.diagnosticSoleProof = false;
  report.desktopTd05CaptureRequired = false;
  report.shipsCsvExportBinary = false;
  report.writesWorldStorage = false;
  report.streamingRealSoleProof = false;
  report.catalogLiteralsStable = worldGenerationH5Td04CsvExportCiteCatalogComplete();

  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  auto diagnostic = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Diagnostic);
  report.normalBuildDistinctFromDiagnostic = normal.distinguishableFromOther
      && diagnostic.distinguishableFromOther && !normal.tracyAllowed && diagnostic.tracyAllowed
      && normal.tracyAllowed != diagnostic.tracyAllowed;

  if (inputs.tipPrefix == 0 || !report.catalogLiteralsStable
      || !report.normalBuildDistinctFromDiagnostic)
    return false;
  if (inputs.requireNormalTracyRefused
      && (normal.tracyAllowed || report.tracyInNormalBuild || !report.tracyNormalBuildRefused))
    return false;
  if (inputs.forbidCsvExportBinary && report.shipsCsvExportBinary)
    return false;
  if (inputs.forbidDesktopTd05 && report.desktopTd05CaptureRequired)
    return false;

  report.cite.tipPrefix = inputs.tipPrefix;
  report.cite.filterCount = Cat::FilterCount;
  report.cite.filterSetFingerprint = worldGenerationH5Td04CsvExportFilterSetFingerprint();
  report.cite.citeFingerprint = worldGenerationH5Td04CsvExportCiteFingerprint();
  report.cite.tracyRevisionPinned = true;
  report.cite.shipsCsvExportBinary = false;
  report.cite.requiresDesktopCapture = false;
  report.cite.tracyInNormalBuild = false;
  report.cite.tracyNormalBuildRefused = true;
  report.cite.diagnosticSoleProof = false;
  report.cite.desktopTd05CaptureRequired = false;
  report.cite.doesNotDispatchBuildYml = true;
  report.cite.writesWorldStorage = false;
  report.cite.streamingRealSoleProof = false;

  report.readyForTd04Cite = report.cite.valid() && report.catalogLiteralsStable
      && report.normalBuildDistinctFromDiagnostic && !report.diagnosticSoleProof
      && !report.shipsCsvExportBinary && !report.desktopTd05CaptureRequired;
  return report.readyForTd04Cite;
}

inline bool worldGenerationH5Td04CsvExportCiteReady(
    WorldGenerationH5Td04CsvExportCiteReport const& report) noexcept {
  return report.readyForTd04Cite;
}

}
