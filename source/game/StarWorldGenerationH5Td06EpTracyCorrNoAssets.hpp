#pragma once

#include "StarWorldGenerationH5Td01L5TracyZonesCiteNoAssets.hpp"
#include "StarWorldGenerationPlatformMatrix.hpp"

#include <cstdint>
#include <cstring>

namespace Star {

// H5 TD-06b / A6 (fora-painel): NoAssets correlator for ExplorationProfile session
// cite ↔ Tracy CSV/Z1 cite. Cloud-safe fixture hashes — never Desktop TD-06 .tracy /
// JSONL/CSV blobs. Tracy never sole-proofs VAL-03/L5; Normal tracyAllowed stays false.
// DenseUint32 / Build dispatch / Programs / mouse out of scope.
// Complements Desktop TD-06 ACEITA (same-session EP↔CSV) with a cloud digest bridge
// mirroring TD-02 style.

struct WorldGenerationH5Td06EpTracySessionCite {
  static constexpr unsigned ModelVersion = 1;

  // FNV-1a 64 of "h5-td06b-cloud-fixture-ep-tracy-corr-no-desktop" + NUL.
  static constexpr uint64_t GoldenCloudEpSessionCiteHash = 0x36dee50c22559b83ull;
  // FNV-1a 64 of "h5-td06b-cloud-fixture-csv-z1-cite-no-desktop" + NUL.
  static constexpr uint64_t GoldenCloudCsvZ1CiteHash = 0xb048afe384c4f73full;

  uint32_t tipPrefix = 0;
  uint64_t zoneSetFingerprint = 0;
  uint64_t epSessionCiteHash = 0;
  uint64_t csvZ1CiteHash = 0;
  bool cloudFixtureNotDesktopCapture = true;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool correlationNotSoleProof = true;

  bool valid() const noexcept {
    return tipPrefix != 0
        && zoneSetFingerprint == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint
        && epSessionCiteHash == GoldenCloudEpSessionCiteHash && epSessionCiteHash != 0
        && csvZ1CiteHash == GoldenCloudCsvZ1CiteHash && csvZ1CiteHash != 0
        && cloudFixtureNotDesktopCapture && !tracyInNormalBuild && tracyNormalBuildRefused
        && !diagnosticSoleProof && correlationNotSoleProof;
  }
};

struct WorldGenerationH5Td06EpTracyCorrInputs {
  uint32_t tipPrefix = 0;
  WorldGenerationH5Td06EpTracySessionCite session{};
  bool requireNormalTracyRefused = true;
  bool requireTd01ZoneSetMatch = true;
  bool requireEnvelopeZoneLiteral = true;
};

struct WorldGenerationH5Td06EpTracyCorrReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  WorldGenerationH5Td06EpTracySessionCite session{};
  uint64_t correlationDigest = 0;
  bool zoneSetMatchesTd01 = false;
  bool envelopeZoneCited = false;
  bool sessionCorrelated = false;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool correlationNotSoleProof = true;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;
  bool desktopTd06CaptureRequired = false;
  bool normalBuildDistinctFromDiagnostic = false;
  bool readyForTd06bCite = false;
};

inline uint64_t worldGenerationH5Td06EpTracyCorrelationDigest(
    WorldGenerationH5Td06EpTracySessionCite const& session) noexcept {
  return session.epSessionCiteHash ^ session.csvZ1CiteHash ^ session.zoneSetFingerprint
      ^ uint64_t{session.tipPrefix};
}

inline bool composeWorldGenerationH5Td06EpTracyCorrNoAssets(
    WorldGenerationH5Td06EpTracyCorrInputs const& inputs,
    WorldGenerationH5Td06EpTracyCorrReport& report) {
  report = {};
  report.tipPrefix = inputs.tipPrefix;
  report.session = inputs.session;
  report.tracyInNormalBuild = false;
  report.tracyNormalBuildRefused = true;
  report.diagnosticSoleProof = false;
  report.correlationNotSoleProof = true;
  report.writesWorldStorage = false;
  report.streamingRealSoleProof = false;
  report.desktopTd06CaptureRequired = false;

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
  if (report.session.zoneSetFingerprint == 0 && inputs.requireTd01ZoneSetMatch)
    report.session.zoneSetFingerprint =
        WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (report.session.epSessionCiteHash == 0)
    report.session.epSessionCiteHash =
        WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash;
  if (report.session.csvZ1CiteHash == 0)
    report.session.csvZ1CiteHash =
        WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash;

  report.zoneSetMatchesTd01 = worldGenerationH5Td01L5TracyZonesCatalogComplete()
      && report.session.zoneSetFingerprint
          == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (inputs.requireTd01ZoneSetMatch && !report.zoneSetMatchesTd01)
    return false;

  {
    char const* envelope =
        worldGenerationH5Td01L5TracyZoneLiteral(WorldGenerationH5Td01L5TracyZoneId::Envelope);
    report.envelopeZoneCited = envelope
        && std::strcmp(envelope, WorldGenerationH5Td01L5TracyZoneCatalog::Envelope) == 0;
  }
  if (inputs.requireEnvelopeZoneLiteral && !report.envelopeZoneCited)
    return false;

  if (!report.session.valid())
    return false;

  if (inputs.requireNormalTracyRefused
      && (normal.tracyAllowed || report.tracyInNormalBuild || !report.tracyNormalBuildRefused))
    return false;
  if (!report.normalBuildDistinctFromDiagnostic)
    return false;

  report.correlationDigest = worldGenerationH5Td06EpTracyCorrelationDigest(report.session);
  report.sessionCorrelated = report.correlationDigest != 0 && report.zoneSetMatchesTd01
      && report.session.tipPrefix == inputs.tipPrefix
      && report.session.epSessionCiteHash
          == WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash
      && report.session.csvZ1CiteHash
          == WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash;

  report.readyForTd06bCite = report.sessionCorrelated && report.session.valid()
      && report.envelopeZoneCited && !report.diagnosticSoleProof && report.correlationNotSoleProof
      && !report.tracyInNormalBuild && report.tracyNormalBuildRefused && !report.writesWorldStorage
      && !report.streamingRealSoleProof && !report.desktopTd06CaptureRequired
      && report.normalBuildDistinctFromDiagnostic;
  return report.readyForTd06bCite;
}

inline bool worldGenerationH5Td06EpTracyCorrNoAssetsReady(
    WorldGenerationH5Td06EpTracyCorrReport const& report) noexcept {
  return report.readyForTd06bCite;
}

}
