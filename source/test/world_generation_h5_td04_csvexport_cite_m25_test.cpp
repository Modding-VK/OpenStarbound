#include "StarWorldGenerationH5Td04CsvExportCiteNoAssets.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

namespace {

WorldGenerationH5Td04CsvExportCiteInputs makeReadyInputs() {
  WorldGenerationH5Td04CsvExportCiteInputs inputs;
  // Material tip SHA prefix — updated by tipPrefix record commit.
  inputs.tipPrefix = 0x1u;
  inputs.requireNormalTracyRefused = true;
  inputs.forbidCsvExportBinary = true;
  inputs.forbidDesktopTd05 = true;
  return inputs;
}

} // namespace

TEST(WorldGenerationH5Td04CsvExportCiteM25Test, Td04_CatalogPinAndFilters) {
  using Cat = WorldGenerationH5Td04CsvExportCiteCatalog;
  EXPECT_STREQ(Cat::TracyVersion, "0.11.2");
  EXPECT_STREQ(Cat::TracyRevision, "b8c2e25c3d02009059e09f623072921677dd6bb4");
  EXPECT_STREQ(Cat::OptionLabel, "B");
  EXPECT_STREQ(Cat::ToolName, "tracy-csvexport");
  EXPECT_EQ(Cat::FilterCount, 5u);
  EXPECT_STREQ(Cat::FilterZ1, "WG L5 materializeServerTileThenInstallLive");
  EXPECT_STREQ(Cat::FilterZ2, "WG L5 serverTileMaterialize private");
  EXPECT_STREQ(Cat::FilterZ3, "WG L5 bridgeChannelsForLiveInstall");
  EXPECT_STREQ(Cat::FilterZ4, "WG L5 liveInstall install");
  EXPECT_STREQ(Cat::FilterZ5, "WG L5 liveInstall rollback");
  EXPECT_EQ(worldGenerationH5Td04CsvExportFilterSetFingerprint(),
      Cat::GoldenFilterSetFingerprint);
  EXPECT_EQ(worldGenerationH5Td04CsvExportCiteFingerprint(), Cat::GoldenCiteFingerprint);
  EXPECT_TRUE(worldGenerationH5Td04CsvExportCiteCatalogComplete());
}

TEST(WorldGenerationH5Td04CsvExportCiteM25Test, Td04_CiteReady_NoBinary_NoTd05) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td04CsvExportCiteReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td04CsvExportCite(inputs, report));
  EXPECT_TRUE(report.readyForTd04Cite);
  EXPECT_TRUE(worldGenerationH5Td04CsvExportCiteReady(report));
  EXPECT_TRUE(report.cite.valid());
  EXPECT_EQ(report.cite.tipPrefix, inputs.tipPrefix);
  EXPECT_EQ(report.cite.filterCount, 5u);
  EXPECT_FALSE(report.cite.shipsCsvExportBinary);
  EXPECT_FALSE(report.cite.requiresDesktopCapture);
  EXPECT_FALSE(report.cite.desktopTd05CaptureRequired);
  EXPECT_TRUE(report.cite.doesNotDispatchBuildYml);
  EXPECT_TRUE(report.cite.tracyRevisionPinned);
}

TEST(WorldGenerationH5Td04CsvExportCiteM25Test, Td04_OutFlags_NormalIntact) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td04CsvExportCiteReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td04CsvExportCite(inputs, report));
  EXPECT_FALSE(report.tracyInNormalBuild);
  EXPECT_TRUE(report.tracyNormalBuildRefused);
  EXPECT_FALSE(report.diagnosticSoleProof);
  EXPECT_FALSE(report.desktopTd05CaptureRequired);
  EXPECT_FALSE(report.shipsCsvExportBinary);
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_TRUE(report.normalBuildDistinctFromDiagnostic);
  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  EXPECT_FALSE(normal.tracyAllowed);
}

TEST(WorldGenerationH5Td04CsvExportCiteM25Test, Td04_ZeroTipPrefixBlocks) {
  auto inputs = makeReadyInputs();
  inputs.tipPrefix = 0;
  WorldGenerationH5Td04CsvExportCiteReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td04CsvExportCite(inputs, report));
}

TEST(WorldGenerationH5Td04CsvExportCiteM25Test, Td04_FiltersMatchTd01ZoneLiterals) {
  // Contract: csvexport `-f` strings stay locked to TD-01 L5 zone literals.
  EXPECT_EQ(WorldGenerationH5Td04CsvExportCiteCatalog::GoldenFilterSetFingerprint,
      0xa2d6413d62eb6cd7ull);
  EXPECT_STREQ(worldGenerationH5Td04CsvExportFilterLiteral(0),
      "WG L5 materializeServerTileThenInstallLive");
  EXPECT_EQ(worldGenerationH5Td04CsvExportFilterLiteral(5), nullptr);
}
