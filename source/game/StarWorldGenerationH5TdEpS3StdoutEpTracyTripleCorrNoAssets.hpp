#pragma once

#include "StarWorldGenerationH5Td06EpTracyCorrNoAssets.hpp"
#include "StarWorldGenerationH5TdEpS2StdoutEpCorrNoAssets.hpp"

#include <cstdint>
#include <cstring>

namespace Star {

// H5 A6 / TD-EP-S3 (follow-on telemetria): NoAssets triple correlator binding
// TD-EP-S2 stdout/harness↔EP cites with TD-06b EP↔Tracy CSV cites under one
// tipPrefix + TD-01 zone set. Cloud-safe — never Desktop .tracy/JSONL blobs.
// Does not reopen TD-06b or TD-EP-S2 contracts; composes their goldens only.
// Tracy never sole-proofs VAL-03/L5; Normal tracyAllowed stays false.
// DenseUint32 / tip-docs / Programs / Menu / mouse out of scope.

struct WorldGenerationH5TdEpS3TripleSessionCite {
  static constexpr unsigned ModelVersion = 1;

  uint32_t tipPrefix = 0;
  uint64_t zoneSetFingerprint = 0;
  // TD-EP-S2 goldens (stdout/harness ↔ EP session).
  uint64_t harnessCiteHash = 0;
  uint64_t epStdoutCiteHash = 0;
  // TD-06b goldens (EP session ↔ Tracy CSV/Z1).
  uint64_t epTracyCiteHash = 0;
  uint64_t csvZ1CiteHash = 0;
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
        && harnessCiteHash == WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash
        && harnessCiteHash != 0
        && epStdoutCiteHash == WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash
        && epStdoutCiteHash != 0
        && epTracyCiteHash == WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash
        && epTracyCiteHash != 0
        && csvZ1CiteHash == WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash
        && csvZ1CiteHash != 0
        && completeReached >= 1 && entitiesSeen > 0 && samePass && harnessTokenOk
        && cloudFixtureNotDesktopCapture && !tracyInNormalBuild && tracyNormalBuildRefused
        && !diagnosticSoleProof && correlationNotSoleProof && !denseUint32;
  }
};

struct WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrInputs {
  uint32_t tipPrefix = 0;
  WorldGenerationH5TdEpS3TripleSessionCite session{};
  bool requireNormalTracyRefused = true;
  bool requireTd01ZoneSetMatch = true;
  bool requireHarnessSamePass = true;
  bool requireTd06bCsvCite = true;
  bool requireTdEpS2EpCite = true;
};

struct WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  WorldGenerationH5TdEpS3TripleSessionCite session{};
  uint64_t correlationDigest = 0;
  bool zoneSetMatchesTd01 = false;
  bool harnessOk = false;
  bool samePassOk = false;
  bool tdEpS2LegOk = false;
  bool td06bLegOk = false;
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
  bool readyForTdEpS3Cite = false;
};

inline uint64_t worldGenerationH5TdEpS3CorrelationDigest(
    WorldGenerationH5TdEpS3TripleSessionCite const& session) noexcept {
  return session.harnessCiteHash ^ session.epStdoutCiteHash ^ session.epTracyCiteHash
      ^ session.csvZ1CiteHash ^ session.zoneSetFingerprint ^ uint64_t{session.tipPrefix};
}

inline bool composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrInputs const& inputs,
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport& report) {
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

  // DenseUint32 must stay OFF: refuse before clearing the session flag so the
  // ban is observable (TdEpS3_DenseUint32Blocks expects compose==false).
  if (inputs.session.denseUint32) {
    report.denseUint32 = true;
    report.session.denseUint32 = true;
    return false;
  }
  report.denseUint32 = false;
  report.session.denseUint32 = false;

  if (report.session.zoneSetFingerprint == 0 && inputs.requireTd01ZoneSetMatch)
    report.session.zoneSetFingerprint =
        WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (report.session.harnessCiteHash == 0)
    report.session.harnessCiteHash =
        WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash;
  if (report.session.epStdoutCiteHash == 0)
    report.session.epStdoutCiteHash =
        WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash;
  if (report.session.epTracyCiteHash == 0)
    report.session.epTracyCiteHash =
        WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash;
  if (report.session.csvZ1CiteHash == 0)
    report.session.csvZ1CiteHash =
        WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash;

  report.zoneSetMatchesTd01 = worldGenerationH5Td01L5TracyZonesCatalogComplete()
      && report.session.zoneSetFingerprint
          == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (inputs.requireTd01ZoneSetMatch && !report.zoneSetMatchesTd01)
    return false;

  bool const okLiteral =
      std::strcmp(WorldGenerationPrefetchWsVivoHarnessTokens::Ok, "HARNESS_OK") == 0;
  report.harnessOk = report.session.harnessTokenOk && okLiteral
      && report.session.completeReached >= 1 && report.session.entitiesSeen > 0;
  report.samePassOk = report.session.samePass;
  if (inputs.requireHarnessSamePass && (!report.harnessOk || !report.samePassOk))
    return false;

  report.tdEpS2LegOk = report.session.harnessCiteHash
          == WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash
      && report.session.epStdoutCiteHash
          == WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash;
  if (inputs.requireTdEpS2EpCite && !report.tdEpS2LegOk)
    return false;

  report.td06bLegOk = report.session.epTracyCiteHash
          == WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash
      && report.session.csvZ1CiteHash
          == WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash;
  if (inputs.requireTd06bCsvCite && !report.td06bLegOk)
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

  report.correlationDigest = worldGenerationH5TdEpS3CorrelationDigest(report.session);
  report.sessionCorrelated = report.correlationDigest != 0 && report.zoneSetMatchesTd01
      && report.session.tipPrefix == inputs.tipPrefix && report.tdEpS2LegOk && report.td06bLegOk
      && report.harnessOk && report.samePassOk;

  report.readyForTdEpS3Cite = report.sessionCorrelated && report.session.valid()
      && report.harnessOk && report.samePassOk && report.tdEpS2LegOk && report.td06bLegOk
      && !report.diagnosticSoleProof && report.correlationNotSoleProof
      && !report.tracyInNormalBuild && report.tracyNormalBuildRefused
      && !report.writesWorldStorage && !report.streamingRealSoleProof
      && !report.desktopCaptureRequired && report.normalBuildDistinctFromDiagnostic
      && !report.denseUint32;
  return report.readyForTdEpS3Cite;
}

inline bool worldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssetsReady(
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport const& report) noexcept {
  return report.readyForTdEpS3Cite;
}

}
