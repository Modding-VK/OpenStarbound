#include "StarWorldGenerationA2Md02VivoHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

// A2-MD-02 OT-204 · NoAssets parity (Shadow fixture ↔ Root-shaped Fake source).
// Does not construct Root. DenseUint32 OFF.

TEST(WorldGenerationTmxRootAssetsParityTest, Flags_DenseOff_NoBrushes) {
  EXPECT_FALSE(WorldGenerationA2Md02VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2Md02VivoFlags::MaterializesBrushes);
  EXPECT_FALSE(WorldGenerationA2Md02VivoFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2Md02VivoFlags::RequiresGui);
}

TEST(WorldGenerationTmxRootAssetsParityTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2Md02VivoTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2Md02VivoTokens::MissNoParity, "HARNESS_MISS_MD02_NO_PARITY");
  EXPECT_STREQ(WorldGenerationA2Md02VivoTokens::Probe, "world_generation_a2_md02_vivo_probe");
}

TEST(WorldGenerationTmxRootAssetsParityTest, FakeHost_ShadowVsRootParity) {
  WorldGenerationA2Md02VivoFakeHost fake;
  auto line = fake.runShadowVsRootParityFake();
  EXPECT_EQ(1u, line.pathNormalizeOk);
  EXPECT_EQ(1u, line.shadowDecodeOk);
  EXPECT_EQ(1u, line.rootParityDecodeOk);
  EXPECT_EQ(1u, line.contentHashMatch);
  EXPECT_EQ(1u, line.tilesetRefMatch);
  EXPECT_EQ(0u, line.dense);
  EXPECT_STREQ(WorldGenerationA2Md02VivoTokens::Ok, line.token);
  EXPECT_TRUE(line.aceitaOk());
}

TEST(WorldGenerationTmxRootAssetsParityTest, TemplateDecode_RootParityFakeSource) {
  WorldGenerationTmxRootParityFakeSource source;
  source.put("/tilesets/packed/materials.json", WorldGenerationA2Md02VivoFakeHost::makeTilesetJson(4));

  WorldGenerationTmxStaticDecodeRequest request;
  request.assetKey = "dungeons/md02/parity.json";
  request.assetGeneration = 2;
  request.mapJson = WorldGenerationA2Md02VivoFakeHost::makeMap("/tilesets/packed/materials.json");

  auto product = tryDecodeWorldGenerationTmxStaticProductWithAssets(std::move(request), source);
  ASSERT_TRUE(product.has_value());
  ASSERT_EQ(1u, product->tilesetRefs().size());
  EXPECT_EQ(String("/tilesets/packed/materials.json"), product->tilesetRefs()[0].assetPath);
  EXPECT_EQ(4u, product->tilesetRefs()[0].tileCount);
}
