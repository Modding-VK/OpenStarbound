#include "StarWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrInputs makeReadyInputs() {
  WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrInputs inputs;
  // Tip material SHA prefix — provisional until first material commit SHA lands.
  inputs.tipPrefix = 0xe3e82ee8u;
  inputs.session.tipPrefix = inputs.tipPrefix;
  inputs.session.zoneSetFingerprint =
      WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  inputs.session.harnessCiteHash =
      WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash;
  inputs.session.epStdoutCiteHash =
      WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash;
  inputs.session.epTracyCiteHash =
      WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash;
  inputs.session.csvZ1CiteHash =
      WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash;
  inputs.session.completeReached = 1;
  inputs.session.entitiesSeen = 1;
  inputs.session.samePass = true;
  inputs.session.harnessTokenOk = true;
  inputs.session.cloudFixtureNotDesktopCapture = true;
  inputs.session.correlationNotSoleProof = true;
  inputs.session.denseUint32 = false;
  inputs.requireNormalTracyRefused = true;
  inputs.requireTd01ZoneSetMatch = true;
  inputs.requireHarnessSamePass = true;
  inputs.requireTd06bCsvCite = true;
  inputs.requireTdEpS2EpCite = true;
  return inputs;
}

} // namespace

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_CloudFixtureHashesStable) {
  EXPECT_EQ(WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash,
      0x72dbd8d286742b2full);
  EXPECT_EQ(WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash,
      0x7302730ce2675bcfull);
  EXPECT_EQ(WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash,
      0x36dee50c22559b83ull);
  EXPECT_EQ(WorldGenerationH5Td06EpTracySessionCite::GoldenCloudCsvZ1CiteHash,
      0xb048afe384c4f73full);
  EXPECT_EQ(WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint,
      0xa2d6413d62eb6cd7ull);
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Ok, "HARNESS_OK");
  // S2 EP cite and Td06b EP cite are distinct fixtures (both required).
  EXPECT_NE(WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash,
      WorldGenerationH5Td06EpTracySessionCite::GoldenCloudEpSessionCiteHash);
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test,
    TdEpS3_CorrReady_CorrelatesS2AndTd06bLegs) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
  ASSERT_TRUE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  EXPECT_TRUE(report.readyForTdEpS3Cite);
  EXPECT_TRUE(worldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssetsReady(report));
  EXPECT_TRUE(report.zoneSetMatchesTd01);
  EXPECT_TRUE(report.harnessOk);
  EXPECT_TRUE(report.samePassOk);
  EXPECT_TRUE(report.tdEpS2LegOk);
  EXPECT_TRUE(report.td06bLegOk);
  EXPECT_TRUE(report.sessionCorrelated);
  EXPECT_NE(report.correlationDigest, 0u);
  EXPECT_EQ(report.session.tipPrefix, inputs.tipPrefix);
  EXPECT_EQ(report.correlationDigest,
      worldGenerationH5TdEpS3CorrelationDigest(report.session));
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_OutFlags_NoDesktop_NoSoleProof) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
  ASSERT_TRUE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  EXPECT_FALSE(report.tracyInNormalBuild);
  EXPECT_TRUE(report.tracyNormalBuildRefused);
  EXPECT_FALSE(report.diagnosticSoleProof);
  EXPECT_TRUE(report.correlationNotSoleProof);
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_FALSE(report.desktopCaptureRequired);
  EXPECT_TRUE(report.session.cloudFixtureNotDesktopCapture);
  EXPECT_FALSE(report.denseUint32);
  EXPECT_FALSE(report.session.denseUint32);
  EXPECT_TRUE(report.normalBuildDistinctFromDiagnostic);
  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  EXPECT_FALSE(normal.tracyAllowed);
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_HarnessMismatchBlocks) {
  {
    auto inputs = makeReadyInputs();
    inputs.session.samePass = false;
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  }
  {
    auto inputs = makeReadyInputs();
    inputs.session.entitiesSeen = 0;
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  }
  {
    auto inputs = makeReadyInputs();
    inputs.session.harnessTokenOk = false;
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  }
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_TdEpS2LegMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.epStdoutCiteHash = 0x1111111111111111ull;
  WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_Td06bLegMismatchBlocks) {
  {
    auto inputs = makeReadyInputs();
    inputs.session.epTracyCiteHash = 0x2222222222222222ull;
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  }
  {
    auto inputs = makeReadyInputs();
    inputs.session.csvZ1CiteHash = 0x3333333333333333ull;
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  }
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_TipPrefixMismatchBlocks) {
  {
    auto inputs = makeReadyInputs();
    inputs.session.tipPrefix = inputs.tipPrefix ^ 0x1u;
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  }
  {
    auto inputs = makeReadyInputs();
    inputs.tipPrefix = 0;
    inputs.session.tipPrefix = 0;
    WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
  }
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_ZoneSetMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.zoneSetFingerprint = 0xdeadbeefull;
  WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
}

TEST(WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrM25Test, TdEpS3_DenseUint32Blocks) {
  auto inputs = makeReadyInputs();
  inputs.session.denseUint32 = true;
  WorldGenerationH5TdEpS3StdoutEpTracyTripleCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5TdEpS3StdoutEpTracyTripleCorrNoAssets(inputs, report));
}
