#pragma once

#include "StarWorldGenerationH5Td01L5TracyZonesCiteNoAssets.hpp"
#include "StarWorldGenerationPlatformMatrix.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"

#include <cstdint>
#include <cstring>

namespace Star {

// H5 A6 / TD-EP-S2 (fora-painel follow-on): NoAssets correlator for A2-S2
// stdout/harness tokens (HARNESS_OK · complete≥1 · entities>0 · samePass) ↔
// EP/DeliveryMetrics session cite hashes. Cloud-safe fixture hashes — never
// Desktop .tracy/JSONL blobs. Tracy never sole-proofs VAL-03/L5; Normal
// tracyAllowed stays false. DenseUint32 / tip-docs / Programs / mouse out.
// Complements ACEITA_A6 PASS_PLENO @af9ab3ed (TD-06b CLOSED) with the
// same-session Desktop limitação named as residual TD-EP-S2.

struct WorldGenerationH5TdEpS2HarnessCite {
  static constexpr unsigned ModelVersion = 1;

  // FNV-1a 64 of "h5-td-ep-s2-cloud-fixture-harness-no-desktop" + NUL.
  static constexpr uint64_t GoldenCloudHarnessCiteHash = 0x72dbd8d286742b2full;
  // FNV-1a 64 of "h5-td-ep-s2-cloud-fixture-ep-session-no-desktop" + NUL.
  static constexpr uint64_t GoldenCloudEpSessionCiteHash = 0x7302730ce2675bcfull;

  uint32_t tipPrefix = 0;
  uint64_t zoneSetFingerprint = 0;
  uint64_t harnessCiteHash = 0;
  uint64_t epSessionCiteHash = 0;
  unsigned completeReached = 0;
  unsigned entitiesSeen = 0;
  bool samePass = false;
  bool harnessTokenOk = false;
  bool cloudFixtureNotDesktopCapture = true;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool correlationNotSoleProof = true;
  bool denseUint32 = false;

  bool valid() const noexcept {
    return tipPrefix != 0
        && zoneSetFingerprint == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint
        && harnessCiteHash == GoldenCloudHarnessCiteHash && harnessCiteHash != 0
        && epSessionCiteHash == GoldenCloudEpSessionCiteHash && epSessionCiteHash != 0
        && completeReached >= 1 && entitiesSeen > 0 && samePass && harnessTokenOk
        && cloudFixtureNotDesktopCapture && !tracyInNormalBuild && tracyNormalBuildRefused
        && !diagnosticSoleProof && correlationNotSoleProof && !denseUint32;
  }
};

struct WorldGenerationH5TdEpS2StdoutEpCorrInputs {
  uint32_t tipPrefix = 0;
  WorldGenerationH5TdEpS2HarnessCite session{};
  bool requireNormalTracyRefused = true;
  bool requireTd01ZoneSetMatch = true;
  bool requireHarnessSamePass = true;
};

struct WorldGenerationH5TdEpS2StdoutEpCorrReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  WorldGenerationH5TdEpS2HarnessCite session{};
  uint64_t correlationDigest = 0;
  bool zoneSetMatchesTd01 = false;
  bool harnessOk = false;
  bool samePassOk = false;
  bool sessionCorrelated = false;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool correlationNotSoleProof = true;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;
  bool desktopCaptureRequired = false;
  bool normalBuildDistinctFromDiagnostic = false;
  bool denseUint32 = false;
  bool readyForTdEpS2Cite = false;
};

inline uint64_t worldGenerationH5TdEpS2CorrelationDigest(
    WorldGenerationH5TdEpS2HarnessCite const& session) noexcept {
  return session.harnessCiteHash ^ session.epSessionCiteHash ^ session.zoneSetFingerprint
      ^ uint64_t{session.tipPrefix};
}

inline bool composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(
    WorldGenerationH5TdEpS2StdoutEpCorrInputs const& inputs,
    WorldGenerationH5TdEpS2StdoutEpCorrReport& report) {
  report = {};
  report.tipPrefix = inputs.tipPrefix;
  report.session = inputs.session;
  report.tracyInNormalBuild = false;
  report.tracyNormalBuildRefused = true;
  report.diagnosticSoleProof = false;
  report.correlationNotSoleProof = true;
  report.writesWorldStorage = false;
  report.streamingRealSoleProof = false;
  report.desktopCaptureRequired = false;
  report.denseUint32 = false;

  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  auto diagnostic = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Diagnostic);
  report.normalBuildDistinctFromDiagnostic = normal.distinguishableFromOther
      && diagnostic.distinguishableFromOther && !normal.tracyAllowed && diagnostic.tracyAllowed
      && normal.tracyAllowed != diagnostic.tracyAllowed;

  if (inputs.tipPrefix == 0 || inputs.session.tipPrefix == 0
      || inputs.tipPrefix != inputs.session.tipPrefix)
    return false;

  report.session.tipPrefix = inputs.tipPrefix;
  report.session.tracyInNormalBuild = false;
  report.session.tracyNormalBuildRefused = true;
  report.session.diagnosticSoleProof = false;
  report.session.correlationNotSoleProof = true;
  report.session.cloudFixtureNotDesktopCapture = true;
  report.session.denseUint32 = false;

  if (report.session.zoneSetFingerprint == 0 && inputs.requireTd01ZoneSetMatch)
    report.session.zoneSetFingerprint =
        WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (report.session.harnessCiteHash == 0)
    report.session.harnessCiteHash =
        WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash;
  if (report.session.epSessionCiteHash == 0)
    report.session.epSessionCiteHash =
        WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash;

  report.zoneSetMatchesTd01 = worldGenerationH5Td01L5TracyZonesCatalogComplete()
      && report.session.zoneSetFingerprint
          == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (inputs.requireTd01ZoneSetMatch && !report.zoneSetMatchesTd01)
    return false;

  // Harness/stdout cite: caller supplies session fields; Ok literal must match token.
  bool const okLiteral =
      std::strcmp(WorldGenerationPrefetchWsVivoHarnessTokens::Ok, "HARNESS_OK") == 0;
  report.harnessOk = report.session.harnessTokenOk && okLiteral
      && report.session.completeReached >= 1 && report.session.entitiesSeen > 0;
  report.samePassOk = report.session.samePass;
  if (inputs.requireHarnessSamePass && (!report.harnessOk || !report.samePassOk))
    return false;

  if (!report.session.valid())
    return false;

  if (inputs.requireNormalTracyRefused
      && (normal.tracyAllowed || report.tracyInNormalBuild || !report.tracyNormalBuildRefused))
    return false;
  if (!report.normalBuildDistinctFromDiagnostic)
    return false;
  if (report.denseUint32 || report.session.denseUint32)
    return false;

  report.correlationDigest = worldGenerationH5TdEpS2CorrelationDigest(report.session);
  report.sessionCorrelated = report.correlationDigest != 0 && report.zoneSetMatchesTd01
      && report.session.tipPrefix == inputs.tipPrefix
      && report.session.harnessCiteHash
          == WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash
      && report.session.epSessionCiteHash
          == WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash
      && report.harnessOk && report.samePassOk;

  report.readyForTdEpS2Cite = report.sessionCorrelated && report.session.valid()
      && report.harnessOk && report.samePassOk && !report.diagnosticSoleProof
      && report.correlationNotSoleProof && !report.tracyInNormalBuild
      && report.tracyNormalBuildRefused && !report.writesWorldStorage
      && !report.streamingRealSoleProof && !report.desktopCaptureRequired
      && report.normalBuildDistinctFromDiagnostic && !report.denseUint32;
  return report.readyForTdEpS2Cite;
}

inline bool worldGenerationH5TdEpS2StdoutEpCorrNoAssetsReady(
    WorldGenerationH5TdEpS2StdoutEpCorrReport const& report) noexcept {
  return report.readyForTdEpS2Cite;
}

}
