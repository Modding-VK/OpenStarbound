#include "StarWorldGenerationH5Td03LinuxTracyDiagCiNoAssets.hpp"
#include "StarTrace.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

namespace {

WorldGenerationH5Td03LinuxTracyDiagCiInputs makeReadyInputs() {
  WorldGenerationH5Td03LinuxTracyDiagCiInputs inputs;
  // Material tip SHA prefix dad9ca7f.
  inputs.tipPrefix = 0xdad9ca7fu;
  inputs.requireNormalTracyRefused = true;
  return inputs;
}

} // namespace

TEST(WorldGenerationH5Td03LinuxTracyDiagCiM25Test, Td03_CatalogLiteralsStable) {
  using Cat = WorldGenerationH5Td03LinuxTracyDiagCiCatalog;
  EXPECT_STREQ(Cat::ConfigurePreset, "linux-tracy-ci");
  EXPECT_STREQ(Cat::WorkflowFile, "ci-linux-tracy-diag.yml");
  EXPECT_STREQ(Cat::NormalLinuxPreset, "linux-release");
  EXPECT_STREQ(Cat::NormalWindowsCiPreset, "windows-release-ci");
  EXPECT_STREQ(Cat::WindowsTracyManualWorkflow, "build-tracy.yml");
  EXPECT_STREQ(Cat::TracyRevision, "b8c2e25c3d02009059e09f623072921677dd6bb4");
  EXPECT_TRUE(worldGenerationH5Td03LinuxTracyDiagCiCatalogComplete());
}

TEST(WorldGenerationH5Td03LinuxTracyDiagCiM25Test, Td03_CiteReady_NormalIntact) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td03LinuxTracyDiagCiReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td03LinuxTracyDiagCiCite(inputs, report));
  EXPECT_TRUE(report.readyForTd03Cite);
  EXPECT_TRUE(worldGenerationH5Td03LinuxTracyDiagCiCiteReady(report));
  EXPECT_TRUE(report.cite.valid());
  EXPECT_EQ(report.cite.tipPrefix, inputs.tipPrefix);
  EXPECT_TRUE(report.cite.doesNotDispatchBuildYml);
  EXPECT_TRUE(report.cite.doesNotDispatchBuildTracyYml);
  EXPECT_TRUE(report.cite.normalLinuxPresetKeepsTracyOff);
  EXPECT_TRUE(report.cite.normalWindowsCiKeepsTracyOff);
}

TEST(WorldGenerationH5Td03LinuxTracyDiagCiM25Test, Td03_OutFlags_NoTd05_NoSoleProof) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td03LinuxTracyDiagCiReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td03LinuxTracyDiagCiCite(inputs, report));
  EXPECT_FALSE(report.tracyInNormalBuild);
  EXPECT_TRUE(report.tracyNormalBuildRefused);
  EXPECT_FALSE(report.diagnosticSoleProof);
  EXPECT_FALSE(report.desktopTd05CaptureRequired);
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_TRUE(report.normalBuildDistinctFromDiagnostic);
  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  EXPECT_FALSE(normal.tracyAllowed);
}

TEST(WorldGenerationH5Td03LinuxTracyDiagCiM25Test, Td03_ZeroTipPrefixBlocks) {
  auto inputs = makeReadyInputs();
  inputs.tipPrefix = 0;
  WorldGenerationH5Td03LinuxTracyDiagCiReport report;
  EXPECT_FALSE(composeWorldGenerationH5Td03LinuxTracyDiagCiCite(inputs, report));
}

TEST(WorldGenerationH5Td03LinuxTracyDiagCiM25Test, Td03_TracyMacroCompiles) {
  // Must compile on both Normal (no-op) and Diagnostic (ZoneNamedN) CI.
  // Two zones in the same function — catches ___tracy_scoped_zone redeclaration
  // that ZoneScopedN would trigger (TD-01 L5 path / Linux Tracy CI).
  STAR_TRACE_ZONE("WG TD03 linux tracy diag ci");
  STAR_TRACE_ZONE("WG TD03 sibling zone same scope");
#ifdef STAR_ENABLE_TRACY
  SUCCEED() << "Diagnostic build: STAR_ENABLE_TRACY defined";
#else
  SUCCEED() << "Normal build: STAR_ENABLE_TRACY undefined (default OFF)";
#endif
}
