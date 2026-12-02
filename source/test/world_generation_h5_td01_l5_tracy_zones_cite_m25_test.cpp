#include "StarWorldGenerationH5Td01L5TracyZonesCiteNoAssets.hpp"
#include "StarTrace.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationH5Td01L5TracyZonesInputs makeReadyInputs() {
  WorldGenerationH5Td01L5TracyZonesInputs inputs;
  // Material tip SHA prefix e2257e99.
  inputs.tipPrefix = 0xe2257e99u;
  inputs.requireNormalTracyRefused = true;
  return inputs;
}

} // namespace

TEST(WorldGenerationH5Td01L5TracyZonesCiteM25Test, Td01_CatalogLiteralsStable) {
  EXPECT_EQ(WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount, 5u);
  EXPECT_STREQ(WorldGenerationH5Td01L5TracyZoneCatalog::Envelope,
      "WG L5 materializeServerTileThenInstallLive");
  EXPECT_STREQ(WorldGenerationH5Td01L5TracyZoneCatalog::ServerTileMaterializePrivate,
      "WG L5 serverTileMaterialize private");
  EXPECT_STREQ(WorldGenerationH5Td01L5TracyZoneCatalog::BridgeChannelsForLiveInstall,
      "WG L5 bridgeChannelsForLiveInstall");
  EXPECT_STREQ(WorldGenerationH5Td01L5TracyZoneCatalog::LiveInstallInstall,
      "WG L5 liveInstall install");
  EXPECT_STREQ(WorldGenerationH5Td01L5TracyZoneCatalog::LiveInstallRollback,
      "WG L5 liveInstall rollback");
  EXPECT_TRUE(worldGenerationH5Td01L5TracyZonesCatalogComplete());
  EXPECT_EQ(worldGenerationH5Td01L5TracyZoneSetFingerprint(),
      WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint);
}

TEST(WorldGenerationH5Td01L5TracyZonesCiteM25Test, Td01_CiteReady_NoTracyNormal) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td01L5TracyZonesReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td01L5TracyZonesCite(inputs, report));
  EXPECT_TRUE(report.readyForTd01Cite);
  EXPECT_FALSE(report.tracyInNormalBuild);
  EXPECT_TRUE(report.tracyNormalBuildRefused);
  EXPECT_FALSE(report.diagnosticSoleProof);
  EXPECT_TRUE(report.cite.valid());
  EXPECT_EQ(report.cite.tipPrefix, inputs.tipPrefix);
}

TEST(WorldGenerationH5Td01L5TracyZonesCiteM25Test, Td01_OutFlags) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5Td01L5TracyZonesReport report;
  ASSERT_TRUE(composeWorldGenerationH5Td01L5TracyZonesCite(inputs, report));
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_TRUE(report.l5PathCovered);
  EXPECT_TRUE(report.normalBuildDistinctFromDiagnostic);
  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  EXPECT_FALSE(normal.tracyAllowed);
}

TEST(WorldGenerationH5Td01L5TracyZonesCiteM25Test, Td01_FingerprintChangesWhenLiteralChanges) {
  char const* mutated[WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount] = {
      WorldGenerationH5Td01L5TracyZoneCatalog::Envelope,
      WorldGenerationH5Td01L5TracyZoneCatalog::ServerTileMaterializePrivate,
      WorldGenerationH5Td01L5TracyZoneCatalog::BridgeChannelsForLiveInstall,
      WorldGenerationH5Td01L5TracyZoneCatalog::LiveInstallInstall,
      "WG L5 liveInstall rollback MUTATED"};
  uint64_t mutatedFp = worldGenerationH5Td01L5TracyZoneSetFingerprintFromLiterals(
      mutated, WorldGenerationH5Td01L5TracyZoneCatalog::ZoneCount);
  EXPECT_NE(mutatedFp, WorldGenerationH5Td01L5TracyZoneCatalog::GoldenZoneSetFingerprint);
  EXPECT_NE(mutatedFp, 0ull);
}

TEST(WorldGenerationH5Td01L5TracyZonesCiteM25Test, Td01_MacroCompilesNoOp) {
  // STAR_TRACE_ZONE is ((void)0) without STAR_ENABLE_TRACY — must compile on Normal CI.
  STAR_TRACE_ZONE("WG L5 materializeServerTileThenInstallLive");
  STAR_TRACE_ZONE("WG L5 serverTileMaterialize private");
  STAR_TRACE_ZONE("WG L5 bridgeChannelsForLiveInstall");
  STAR_TRACE_ZONE("WG L5 liveInstall install");
  STAR_TRACE_ZONE("WG L5 liveInstall rollback");
#ifndef STAR_ENABLE_TRACY
  SUCCEED() << "Normal build: zones are no-ops";
#else
  SUCCEED() << "Diagnostic build: zones expand to ZoneScopedN";
#endif
}
