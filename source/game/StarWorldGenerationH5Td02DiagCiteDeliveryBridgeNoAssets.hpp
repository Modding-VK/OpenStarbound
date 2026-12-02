#pragma once

#include "StarWorldGenerationDeliveryMetrics.hpp"
#include "StarWorldGenerationH5Td01L5TracyZonesCiteNoAssets.hpp"
#include "StarWorldGenerationPlatformMatrix.hpp"

#include <cstdint>

namespace Star {

// H5 TD-02 (fora-painel): NoAssets bridge correlating a diagnostic *session cite*
// (zone-set fingerprint / tipPrefix / capture hash) with DeliveryMetrics L01
// coverage. Cloud-safe fixture capture hash — never Desktop TD-05 .tracy.
// Tracy never sole-proofs VAL-03/L5; Normal tracyAllowed stays false.
// DenseUint32 / Build dispatch / Programs / mouse out of scope.

struct WorldGenerationH5Td02DiagSessionCite {
  static constexpr unsigned ModelVersion = 1;

  // Stable cloud fixture identity (NOT a Desktop Tracy capture).
  // FNV-1a 64 of "h5-td02-cloud-fixture-capture-no-desktop-tracy" + NUL.
  static constexpr uint64_t GoldenCloudFixtureCaptureHash = 0x2387e970c0e0e2d3ull;

  uint32_t tipPrefix = 0;
  uint64_t zoneSetFingerprint = 0;
  uint64_t captureHash = 0;
  bool cloudFixtureNotDesktopCapture = true;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;

  bool valid() const noexcept {
    return tipPrefix != 0
        && zoneSetFingerprint == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint
        && captureHash == GoldenCloudFixtureCaptureHash && captureHash != 0
        && cloudFixtureNotDesktopCapture && !tracyInNormalBuild && tracyNormalBuildRefused
        && !diagnosticSoleProof;
  }
};

struct WorldGenerationH5Td02DiagCiteDeliveryBridgeInputs {
  uint32_t tipPrefix = 0;
  WorldGenerationH5Td02DiagSessionCite session{};
  WorldGenerationDeliveryPipelineFixture delivery{};
  bool requireNormalTracyRefused = true;
  bool requireTd01ZoneSetMatch = true;
};

struct WorldGenerationH5Td02DiagCiteDeliveryBridgeReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  WorldGenerationH5Td02DiagSessionCite session{};
  WorldGenerationDeliveryCoverageReport deliveryCoverage{};
  uint64_t deliveryFingerprint = 0;
  uint64_t correlationDigest = 0;
  bool zoneSetMatchesTd01 = false;
  bool deliveryMetricsComplete = false;
  bool sessionCorrelated = false;
  bool tracyInNormalBuild = false;
  bool tracyNormalBuildRefused = true;
  bool diagnosticSoleProof = false;
  bool writesWorldStorage = false;
  bool streamingRealSoleProof = false;
  bool desktopTd05CaptureRequired = false;
  bool normalBuildDistinctFromDiagnostic = false;
  bool readyForTd02Cite = false;
};

inline uint64_t worldGenerationH5Td02DeliveryFingerprint(
    WorldGenerationDeliveryMetricsSnapshot const& snap, uint32_t tipPrefix) noexcept {
  uint64_t h = 0xcbf29ce484222325ull;
  auto mix = [&](uint64_t v) {
    h ^= v;
    h *= 0x100000001b3ull;
  };
  mix(tipPrefix);
  mix(snap.recordedMask);
  mix(snap.interest.sequence);
  mix(snap.preparation.reservationId);
  mix(static_cast<uint64_t>(snap.preparation.bytes));
  mix(static_cast<uint64_t>(snap.resources.uniqueRamBytes));
  if (snap.resources.transferTimingCalibrated)
    mix(static_cast<uint64_t>(snap.resources.transferMs * 1000.0));
  if (snap.resources.materializeTimingCalibrated)
    mix(static_cast<uint64_t>(snap.resources.materializeMs * 1000.0));
  return h;
}

inline uint64_t worldGenerationH5Td02CorrelationDigest(
    WorldGenerationH5Td02DiagSessionCite const& session, uint64_t deliveryFingerprint) noexcept {
  return session.captureHash ^ session.zoneSetFingerprint ^ uint64_t{session.tipPrefix}
      ^ deliveryFingerprint;
}

inline bool composeWorldGenerationH5Td02DiagCiteDeliveryBridge(
    WorldGenerationH5Td02DiagCiteDeliveryBridgeInputs const& inputs,
    WorldGenerationH5Td02DiagCiteDeliveryBridgeReport& report) {
  report = {};
  report.tipPrefix = inputs.tipPrefix;
  report.session = inputs.session;
  report.tracyInNormalBuild = false;
  report.tracyNormalBuildRefused = true;
  report.diagnosticSoleProof = false;
  report.writesWorldStorage = false;
  report.streamingRealSoleProof = false;
  report.desktopTd05CaptureRequired = false;

  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  auto diagnostic = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Diagnostic);
  report.normalBuildDistinctFromDiagnostic = normal.distinguishableFromOther
      && diagnostic.distinguishableFromOther && !normal.tracyAllowed && diagnostic.tracyAllowed
      && normal.tracyAllowed != diagnostic.tracyAllowed;

  if (inputs.tipPrefix == 0 || inputs.session.tipPrefix == 0
      || inputs.tipPrefix != inputs.session.tipPrefix)
    return false;

  // Force OUT flags on the session cite path (caller cannot flip sole-proof on).
  report.session.tipPrefix = inputs.tipPrefix;
  report.session.tracyInNormalBuild = false;
  report.session.tracyNormalBuildRefused = true;
  report.session.diagnosticSoleProof = false;
  report.session.cloudFixtureNotDesktopCapture = true;
  if (report.session.zoneSetFingerprint == 0 && inputs.requireTd01ZoneSetMatch)
    report.session.zoneSetFingerprint =
        WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (report.session.captureHash == 0)
    report.session.captureHash =
        WorldGenerationH5Td02DiagSessionCite::GoldenCloudFixtureCaptureHash;

  report.zoneSetMatchesTd01 = worldGenerationH5Td01L5TracyZonesCatalogComplete()
      && report.session.zoneSetFingerprint
          == WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  if (inputs.requireTd01ZoneSetMatch && !report.zoneSetMatchesTd01)
    return false;

  if (!report.session.valid())
    return false;

  if (inputs.requireNormalTracyRefused
      && (normal.tracyAllowed || report.tracyInNormalBuild || !report.tracyNormalBuildRefused))
    return false;
  if (!report.normalBuildDistinctFromDiagnostic)
    return false;

  WorldGenerationDeliveryMetricsRecorder recorder;
  if (!recordNoAssetsDeliveryPipeline(recorder, inputs.delivery))
    return false;
  auto const& snap = recorder.snapshot();
  report.deliveryCoverage = summarizeWorldGenerationDeliveryCoverage(
      snap, inputs.delivery.truncatedOrLostEvents);
  report.deliveryMetricsComplete = report.deliveryCoverage.windowComplete
      && report.deliveryCoverage.observedCostReady && snap.allMilestonesRecorded();
  if (!report.deliveryMetricsComplete)
    return false;

  report.deliveryFingerprint = worldGenerationH5Td02DeliveryFingerprint(snap, inputs.tipPrefix);
  report.correlationDigest =
      worldGenerationH5Td02CorrelationDigest(report.session, report.deliveryFingerprint);
  report.sessionCorrelated = report.correlationDigest != 0 && report.deliveryFingerprint != 0
      && report.session.tipPrefix == inputs.tipPrefix && report.zoneSetMatchesTd01
      && report.session.captureHash
          == WorldGenerationH5Td02DiagSessionCite::GoldenCloudFixtureCaptureHash;

  report.readyForTd02Cite = report.sessionCorrelated && report.deliveryMetricsComplete
      && report.session.valid() && !report.diagnosticSoleProof && !report.tracyInNormalBuild
      && report.tracyNormalBuildRefused && !report.writesWorldStorage
      && !report.streamingRealSoleProof && !report.desktopTd05CaptureRequired
      && report.normalBuildDistinctFromDiagnostic;
  return report.readyForTd02Cite;
}

inline bool worldGenerationH5Td02DiagCiteDeliveryBridgeReady(
    WorldGenerationH5Td02DiagCiteDeliveryBridgeReport const& report) noexcept {
  return report.readyForTd02Cite;
}

}
