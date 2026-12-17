#pragma once

#include "StarWorldGenerationPlatformMatrix.hpp"

#include <cstdint>

namespace Star {

// H5 TD-03 (fora-painel): NoAssets cite of the Linux diagnostic-only CI contract.
// Preset `linux-tracy-ci` + workflow `ci-linux-tracy-diag.yml` build/gtest with
// STAR_ENABLE_TRACY=ON. Normal presets (linux-release / windows-release-ci) keep
// default OFF. Never dispatches build.yml / build-tracy.yml, never Desktop TD-05,
// never flips tracyAllowed on Normal, never sole-proofs VAL/L5.

struct WorldGenerationH5Td03LinuxTracyDiagCiCatalog {
  static constexpr unsigned ModelVersion = 1;
  static constexpr char const* ConfigurePreset = "linux-tracy-ci";
  static constexpr char const* WorkflowFile = "ci-linux-tracy-diag.yml";
  static constexpr char const* NormalLinuxPreset = "linux-release";
  static constexpr char const* NormalWindowsCiPreset = "windows-release-ci";
  static constexpr char const* WindowsTracyManualWorkflow = "build-tracy.yml";
  // Pinned Tracy revision (same as windows-tracy-ci / FetchContent).
  static constexpr char const* TracyRevision =
      "f2a4f2529e7e71844c9e434b877770a21ecf7587";
};

struct WorldGenerationH5Td03LinuxTracyDiagCiCite {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  bool linuxTracyPresetNamed = true;
  bool workflowDiagnosticOnly = true;
  bool doesNotDispatchBuildYml = true;
  bool doesNotDispatchBuildTracyYml = true;
  bool normalLinuxPresetKeepsTracyOff = true;
  bool normalWindowsCiKeepsTracyOff = true;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool desktopTd05CaptureRequired = false;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;

  bool valid() const noexcept {
    return tipPrefix != 0 && linuxTracyPresetNamed && workflowDiagnosticOnly
        && doesNotDispatchBuildYml && doesNotDispatchBuildTracyYml
        && normalLinuxPresetKeepsTracyOff && normalWindowsCiKeepsTracyOff
        && !tracyInNormalBuild && tracyNormalBuildRefused && !diagnosticSoleProof
        && !desktopTd05CaptureRequired && !writesWorldStorage
        && !streamingRealSoleProof;
  }
};

struct WorldGenerationH5Td03LinuxTracyDiagCiInputs {
  uint32_t tipPrefix = 0;
  bool requireNormalTracyRefused = true;
};

struct WorldGenerationH5Td03LinuxTracyDiagCiReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  bool catalogLiteralsStable = false;
  bool normalBuildDistinctFromDiagnostic = false;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool desktopTd05CaptureRequired = false;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;
  bool readyForTd03Cite = false;
  WorldGenerationH5Td03LinuxTracyDiagCiCite cite{};
};

inline bool worldGenerationH5Td03LinuxTracyDiagCiCatalogComplete() noexcept {
  using Cat = WorldGenerationH5Td03LinuxTracyDiagCiCatalog;
  return Cat::ConfigurePreset[0] != '\0' && Cat::WorkflowFile[0] != '\0'
      && Cat::NormalLinuxPreset[0] != '\0' && Cat::NormalWindowsCiPreset[0] != '\0'
      && Cat::WindowsTracyManualWorkflow[0] != '\0' && Cat::TracyRevision[0] != '\0';
}

inline bool composeWorldGenerationH5Td03LinuxTracyDiagCiCite(
    WorldGenerationH5Td03LinuxTracyDiagCiInputs const& inputs,
    WorldGenerationH5Td03LinuxTracyDiagCiReport& report) {
  report = {};
  report.tipPrefix = inputs.tipPrefix;
  report.tracyInNormalBuild = false;
  report.tracyNormalBuildRefused = true;
  report.diagnosticSoleProof = false;
  report.desktopTd05CaptureRequired = false;
  report.writesWorldStorage = false;
  report.streamingRealSoleProof = false;
  report.catalogLiteralsStable = worldGenerationH5Td03LinuxTracyDiagCiCatalogComplete();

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

  report.cite.tipPrefix = inputs.tipPrefix;
  report.cite.linuxTracyPresetNamed = true;
  report.cite.workflowDiagnosticOnly = true;
  report.cite.doesNotDispatchBuildYml = true;
  report.cite.doesNotDispatchBuildTracyYml = true;
  report.cite.normalLinuxPresetKeepsTracyOff = true;
  report.cite.normalWindowsCiKeepsTracyOff = true;
  report.cite.tracyInNormalBuild = false;
  report.cite.tracyNormalBuildRefused = true;
  report.cite.diagnosticSoleProof = false;
  report.cite.desktopTd05CaptureRequired = false;
  report.cite.writesWorldStorage = false;
  report.cite.streamingRealSoleProof = false;

  report.readyForTd03Cite = report.cite.valid() && report.catalogLiteralsStable
      && report.normalBuildDistinctFromDiagnostic && !report.diagnosticSoleProof;
  return report.readyForTd03Cite;
}

inline bool worldGenerationH5Td03LinuxTracyDiagCiCiteReady(
    WorldGenerationH5Td03LinuxTracyDiagCiReport const& report) noexcept {
  return report.readyForTd03Cite;
}

}
