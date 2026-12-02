#include "StarWorldGenerationH5TdEpS2StdoutEpCorrNoAssets.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationH5TdEpS2StdoutEpCorrInputs makeReadyInputs() {
  WorldGenerationH5TdEpS2StdoutEpCorrInputs inputs;
  // Tip material SHA prefix filled after first material commit.
  inputs.tipPrefix = 0x0c4713e4u;
  inputs.session.tipPrefix = inputs.tipPrefix;
  inputs.session.zoneSetFingerprint =
      WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint;
  inputs.session.harnessCiteHash =
      WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash;
  inputs.session.epSessionCiteHash =
      WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash;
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
  return inputs;
}

} // namespace

TEST(WorldGenerationH5TdEpS2StdoutEpCorrM25Test, TdEpS2_CloudFixtureHashesStable) {
  EXPECT_EQ(WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash,
      0x72dbd8d286742b2full);
  EXPECT_EQ(WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash,
      0x7302730ce2675bcfull);
  EXPECT_EQ(WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint,
      0xa2d6413d62eb6cd7ull);
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Ok, "HARNESS_OK");
}

TEST(WorldGenerationH5TdEpS2StdoutEpCorrM25Test, TdEpS2_CorrReady_CorrelatesHarnessAndEpCite) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5TdEpS2StdoutEpCorrReport report;
  ASSERT_TRUE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
  EXPECT_TRUE(report.readyForTdEpS2Cite);
  EXPECT_TRUE(worldGenerationH5TdEpS2StdoutEpCorrNoAssetsReady(report));
  EXPECT_TRUE(report.zoneSetMatchesTd01);
  EXPECT_TRUE(report.harnessOk);
  EXPECT_TRUE(report.samePassOk);
  EXPECT_TRUE(report.sessionCorrelated);
  EXPECT_NE(report.correlationDigest, 0u);
  EXPECT_EQ(report.session.tipPrefix, inputs.tipPrefix);
  EXPECT_EQ(report.session.harnessCiteHash,
      WorldGenerationH5TdEpS2HarnessCite::GoldenCloudHarnessCiteHash);
  EXPECT_EQ(report.session.epSessionCiteHash,
      WorldGenerationH5TdEpS2HarnessCite::GoldenCloudEpSessionCiteHash);
}

TEST(WorldGenerationH5TdEpS2StdoutEpCorrM25Test, TdEpS2_OutFlags_NoDesktop_NoSoleProof) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5TdEpS2StdoutEpCorrReport report;
  ASSERT_TRUE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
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

TEST(WorldGenerationH5TdEpS2StdoutEpCorrM25Test, TdEpS2_HarnessMismatchBlocks) {
  {
    auto inputs = makeReadyInputs();
    inputs.session.samePass = false;
    WorldGenerationH5TdEpS2StdoutEpCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
  }
  {
    auto inputs = makeReadyInputs();
    inputs.session.entitiesSeen = 0;
    WorldGenerationH5TdEpS2StdoutEpCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
  }
  {
    auto inputs = makeReadyInputs();
    inputs.session.harnessTokenOk = false;
    WorldGenerationH5TdEpS2StdoutEpCorrReport report;
    EXPECT_FALSE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
  }
}

TEST(WorldGenerationH5TdEpS2StdoutEpCorrM25Test, TdEpS2_EpCiteMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.epSessionCiteHash = 0x1111111111111111ull;
  WorldGenerationH5TdEpS2StdoutEpCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
}

TEST(WorldGenerationH5TdEpS2StdoutEpCorrM25Test, TdEpS2_TipPrefixMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.tipPrefix = inputs.tipPrefix ^ 0x1u;
  WorldGenerationH5TdEpS2StdoutEpCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
}

TEST(WorldGenerationH5TdEpS2StdoutEpCorrM25Test, TdEpS2_ZoneSetMismatchBlocks) {
  auto inputs = makeReadyInputs();
  inputs.session.zoneSetFingerprint = 0xdeadbeefull;
  WorldGenerationH5TdEpS2StdoutEpCorrReport report;
  EXPECT_FALSE(composeWorldGenerationH5TdEpS2StdoutEpCorrNoAssets(inputs, report));
}
