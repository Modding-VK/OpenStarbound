#include "StarWorldGenerationH5Td06EpTracyCorrNoAssets.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationH5Td06EpTracyCorrInputs makeReadyInputs() {
  WorldGenerationH5Td06EpTracyCorrInputs inputs;
  // Tip material SHA prefix filled after first material commit.
  inputs.tipPrefix = 0xbc49b100u;
  inputs.session.tipPrefix = inputs.tipPrefix;
  inputs.session.zoneSetFingerprint =
      WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  inputs.session.epSessionCiteHash =
      WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash;
  inputs.session.csvZ1CiteHash =
      WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash;
  inputs.session.cloudFixtureNotDesktopCapture = true;
  inputs.session.correlationNotSoleProof = true;
  inputs.requireNormalTracyRefused = true;
  inputs.requireTd01ZoneSetMatch = true;
  inputs.requireEnvelopeZoneLiteral = true;
  return inputs;
}

} // namespace

TEST(WorldGenerationH5Td06EpTracyCorrM25Test, Td06b_CloudFixtureHashesStable) {
  EXPECT_EQ(WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash,
      0x36dee50c22559b83ull);
  EXPECT_EQ(WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash,
      0xb048afe384c4f73full);
  EXPECT_EQ(WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint,
      0xa2d6413d62eb6cd7ull);
}

TEST(WorldGenerationH5Td06EpTracyCorrM25Test, Td06b_CorrReady_CorrelatesEpAndCsvCite) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td06EpTracyCorrReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td06EpTracyCorrNoAssets(inputs, report));
  EXPECT_TRUE(report.readyForTd06bCite);
  EXPECT_TRUE(worldGenerationH5Td06EpTracyCorrNoAssetsReady(report));
  EXPECT_TRUE(report.zoneSetMatchesTd01);
  EXPECT_TRUE(report.envelopeZoneCited);
  EXPECT_TRUE(report.sessionCorrelated);
  EXPECT_NE(report.correlationDigest, 0u);
  EXPECT_EQ(report.session.tipPrefix, inputs.tipPrefix);
  EXPECT_EQ(report.session.epSessionCiteHash,
      WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash);
  EXPECT_EQ(report.session.csvZ1CiteHash,
      WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash);
}

TEST(WorldGenerationH5Td06EpTracyCorrM25Test, Td06b_OutFlags_NoDesktop_NoSoleProof) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td06EpTracyCorrReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td06EpTracyCorrNoAssets(inputs, report));
  EXPECT_FALSE(report.tracyInNormalBuild);
  EXPECT_TRUE(report.tracyNormalBuildRefused);
  EXPECT_FALSE(report.diagnosticSoleProof);
  EXPECT_TRUE(report.correlationNotSoleProof);
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_FALSE(report.desktopTd06CaptureRequired);
  EXPECT_TRUE(report.session.cloudFixtureNotDesktopCapture);
  EXPECT_TRUE(report.normalBuildDistinctFromDiagnostic);
  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  EXPECT_FALSE(normal.tracyAllowed);
}

TEST(WorldGenerationH5Td06EpTracyCorrM25Test, Td06b_ZoneSetMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.zoneSetFingerprint = 0xdeadbeefull;
  WorldGenerationH5Td06EpTracyCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td06EpTracyCorrNoAssets(inputs, report));
}

TEST(WorldGenerationH5Td06EpTracyCorrM25Test, Td06b_TipPrefixMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.tipPrefix = inputs.tipPrefix ^ 0x1u;
  WorldGenerationH5Td06EpTracyCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td06EpTracyCorrNoAssets(inputs, report));
}

TEST(WorldGenerationH5Td06EpTracyCorrM25Test, Td06b_EpCiteMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.epSessionCiteHash = 0x1111111111111111ull;
  WorldGenerationH5Td06EpTracyCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td06EpTracyCorrNoAssets(inputs, report));
}

TEST(WorldGenerationH5Td06EpTracyCorrM25Test, Td06b_CsvCiteMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.csvZ1CiteHash = 0x2222222222222222ull;
  WorldGenerationH5Td06EpTracyCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td06EpTracyCorrNoAssets(inputs, report));
}
