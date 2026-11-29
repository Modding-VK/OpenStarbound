#include "StarWorldGenerationH5Td02DiagCiteDeliveryBridgeNoAssets.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationDeliveryPipelineFixture makeL01DeliveryFixture() {
  WorldGenerationDeliveryPipelineFixture fixture;
  fixture.interest = {1, 2, 3, 1.0, 1, false};
  fixture.preparation = {9, 10.0, 25.0, WorldGenerationHardwareRoutingBackend::Cpu, 128, 1, false};
  fixture.eligibility = {0, 26.0, false};
  fixture.publication = {true, 1.5, 2, 1, false};
  fixture.delivery = {27.0, 28.0, 29.0, 30.0, false};
  fixture.passExit = {WorldGenerationPassExitReason::Worker, 31.0, false};
  fixture.resources.usefulCpuMs = 15.0;
  fixture.resources.uniqueRamBytes = 4096;
  fixture.resources.coverageComplete = true;
  fixture.resources.transferTimingCalibrated = true;
  fixture.resources.transferMs = 0.5;
  fixture.resources.materializeTimingCalibrated = true;
  fixture.resources.materializeMs = 0.25;
  fixture.truncatedOrLostEvents = false;
  return fixture;
}

WorldGenerationH5Td02DiagCiteDeliveryBridgeInputs makeReadyInputs() {
  WorldGenerationH5Td02DiagCiteDeliveryBridgeInputs inputs;
  // Tip material SHA prefix filled after first material commit.
  inputs.tipPrefix = 0xd02beef1u;
  inputs.session.tipPrefix = inputs.tipPrefix;
  inputs.session.zoneSetFingerprint =
      WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  inputs.session.captureHash =
      WorldGenerationH5Td02DiagSessionCite::GoldenCloudFixtureCaptureHash;
  inputs.session.cloudFixtureNotDesktopCapture = true;
  inputs.delivery = makeL01DeliveryFixture();
  inputs.requireNormalTracyRefused = true;
  inputs.requireTd01ZoneSetMatch = true;
  return inputs;
}

} // namespace

TEST(WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test, Td02_CloudFixtureHashStable) {
  EXPECT_EQ(WorldGenerationH5Td02DiagSessionCite::GoldenCloudFixtureCaptureHash,
      0x2387e970c0e0e2d3ull);
  EXPECT_EQ(WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint,
      0xa2d6413d62eb6cd7ull);
}

TEST(WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test, Td02_BridgeReady_CorrelatesDelivery) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td02DiagCiteDeliveryBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td02DiagCiteDeliveryBridge(inputs, report));
  EXPECT_TRUE(report.readyForTd02Cite);
  EXPECT_TRUE(worldGenerationH5Td02DiagCiteDeliveryBridgeReady(report));
  EXPECT_TRUE(report.zoneSetMatchesTd01);
  EXPECT_TRUE(report.deliveryMetricsComplete);
  EXPECT_TRUE(report.sessionCorrelated);
  EXPECT_NE(report.deliveryFingerprint, 0u);
  EXPECT_NE(report.correlationDigest, 0u);
  EXPECT_EQ(report.session.tipPrefix, inputs.tipPrefix);
  EXPECT_EQ(report.session.captureHash,
      WorldGenerationH5Td02DiagSessionCite::GoldenCloudFixtureCaptureHash);
}

TEST(WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test, Td02_OutFlags_NoTd05_NoSoleProof) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td02DiagCiteDeliveryBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td02DiagCiteDeliveryBridge(inputs, report));
  EXPECT_FALSE(report.tracyInNormalBuild);
  EXPECT_TRUE(report.tracyNormalBuildRefused);
  EXPECT_FALSE(report.diagnosticSoleProof);
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_FALSE(report.desktopTd05CaptureRequired);
  EXPECT_TRUE(report.session.cloudFixtureNotDesktopCapture);
  EXPECT_TRUE(report.normalBuildDistinctFromDiagnostic);
  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  EXPECT_FALSE(normal.tracyAllowed);
}

TEST(WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test, Td02_IncompleteDeliveryBlocks) {
  auto inputs = makeReadyInputs();
  inputs.delivery.resources.coverageComplete = false;
  WorldGenerationH5Td02DiagCiteDeliveryBridgeReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td02DiagCiteDeliveryBridge(inputs, report));
  EXPECT_FALSE(report.readyForTd02Cite);
}

TEST(WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test, Td02_ZoneSetMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.zoneSetFingerprint = 0xdeadbeefull;
  WorldGenerationH5Td02DiagCiteDeliveryBridgeReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td02DiagCiteDeliveryBridge(inputs, report));
}

TEST(WorldGenerationH5Td02DiagCiteDeliveryBridgeM25Test, Td02_TipPrefixMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.tipPrefix = inputs.tipPrefix ^ 0x1u;
  WorldGenerationH5Td02DiagCiteDeliveryBridgeReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td02DiagCiteDeliveryBridge(inputs, report));
}
