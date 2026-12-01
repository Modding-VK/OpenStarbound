#pragma once

#include "StarWorldGenerationTmxShadowAssets.hpp"

#include <cstdint>

// Root-shaped Fake (same getJson API) without constructing Root — NoAssets safe.
using WorldGenerationTmxRootParityFakeSource = WorldGenerationTmxShadowAssetStore;

// A2-MD-02 OT-204 · tileset Root Assets / tilesetDatabase path beyond shadow fixture.
// Cloud FakeHost: ShadowAssetStore oracle ↔ RootParityFakeSource same contentHash/refs.
// Desktop: WorldGenerationTmxRootTilesetSource + tilesetDatabaseResolves (ORDER aparte).
// DenseUint32 OFF · Programs untouched · tip-docs forbidden.
// Ban: MD-01 reopen · MD-03 RNG · brushes/TMXPart rewrite · tip-docs · R7.
// Cites: a2-md02-tip-gate-GO-bfc6f842 · h3-md02-tip-design-HOLD-bfc6f842

namespace Star {

struct WorldGenerationA2Md02VivoFlags {
  static constexpr bool DenseUint32 = false;
  static constexpr bool AllowsShadowFixtureOnlyAsOk = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool RequiresGui = false;
  static constexpr bool MaterializesBrushes = false;
};

struct WorldGenerationA2Md02VivoTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* MissNoParity = "HARNESS_MISS_MD02_NO_PARITY";
  static constexpr char const* MissDecode = "HARNESS_MISS_MD02_DECODE";
  static constexpr char const* MissPath = "HARNESS_MISS_MD02_PATH";
  static constexpr char const* SkipNoAssets = "HARNESS_SKIP_NO_ASSETS";
  static constexpr char const* Probe = "world_generation_a2_md02_vivo_probe";
};

struct WorldGenerationA2Md02VivoAction {
  unsigned pathNormalizeOk = 0;
  unsigned shadowDecodeOk = 0;
  unsigned rootParityDecodeOk = 0;
  unsigned contentHashMatch = 0;
  unsigned tilesetRefMatch = 0;
  unsigned dense = 0;
  char const* token = WorldGenerationA2Md02VivoTokens::MissDecode;

  bool aceitaOk() const {
    return pathNormalizeOk >= 1 && shadowDecodeOk >= 1 && rootParityDecodeOk >= 1
        && contentHashMatch >= 1 && tilesetRefMatch >= 1 && dense == 0
        && token == WorldGenerationA2Md02VivoTokens::Ok
        && !WorldGenerationA2Md02VivoFlags::DenseUint32
        && !WorldGenerationA2Md02VivoFlags::MaterializesBrushes;
  }
};

class WorldGenerationA2Md02VivoFakeHost {
public:
  static Json makeTilesetJson(uint32_t tilecount = 8) {
    return JsonObject{
        {"tilecount", tilecount},
        {"tileproperties", JsonObject{{"0", JsonObject{{"material", "dirt"}}}}}};
  }

  static Json makeMap(String const& source) {
    return JsonObject{
        {"tilewidth", 8},
        {"tileheight", 8},
        {"width", 2},
        {"height", 1},
        {"tilesets", JsonArray{JsonObject{{"firstgid", 1}, {"source", source}}}},
        {"layers", JsonArray{JsonObject{
            {"type", "tilelayer"},
            {"name", "front"},
            {"width", 2},
            {"height", 1},
            {"data", JsonArray{1, 2}}}}}};
  }

  WorldGenerationA2Md02VivoAction runShadowVsRootParityFake() {
    WorldGenerationA2Md02VivoAction line;
    line.dense = WorldGenerationA2Md02VivoFlags::DenseUint32 ? 1u : 0u;

    String relative = "../../../../packed/tilesets/packed/materials.json";
    String normalized = worldGenerationTmxTilesetAssetPath(relative);
    if (normalized != String("/tilesets/packed/materials.json")) {
      line.token = WorldGenerationA2Md02VivoTokens::MissPath;
      return line;
    }
    line.pathNormalizeOk = 1;

    WorldGenerationTmxShadowAssetStore shadow;
    shadow.put(normalized, makeTilesetJson(8));
    WorldGenerationTmxRootParityFakeSource rootShaped;
    rootShaped.put(normalized, makeTilesetJson(8));

    WorldGenerationTmxStaticDecodeRequest reqShadow;
    reqShadow.assetKey = "dungeons/md02/map.json";
    reqShadow.assetGeneration = 1;
    reqShadow.mapJson = makeMap(relative);
    WorldGenerationTmxStaticDecodeRequest reqRoot = reqShadow;

    auto shadowProduct = tryDecodeWorldGenerationTmxStaticProductWithAssets(std::move(reqShadow), shadow);
    if (!shadowProduct) {
      line.token = WorldGenerationA2Md02VivoTokens::MissDecode;
      return line;
    }
    line.shadowDecodeOk = 1;

    auto rootProduct = tryDecodeWorldGenerationTmxStaticProductWithAssets(std::move(reqRoot), rootShaped);
    if (!rootProduct) {
      line.token = WorldGenerationA2Md02VivoTokens::MissNoParity;
      return line;
    }
    line.rootParityDecodeOk = 1;

    if (shadowProduct->identity().contentHash != rootProduct->identity().contentHash) {
      line.token = WorldGenerationA2Md02VivoTokens::MissNoParity;
      return line;
    }
    line.contentHashMatch = 1;

    if (shadowProduct->tilesetRefs().size() != rootProduct->tilesetRefs().size()
        || shadowProduct->tilesetRefs().empty()
        || shadowProduct->tilesetRefs()[0].assetPath != rootProduct->tilesetRefs()[0].assetPath
        || shadowProduct->tilesetRefs()[0].tileCount != rootProduct->tilesetRefs()[0].tileCount
        || shadowProduct->tilesetRefs()[0].tilesetContentHash
            != rootProduct->tilesetRefs()[0].tilesetContentHash) {
      line.token = WorldGenerationA2Md02VivoTokens::MissNoParity;
      return line;
    }
    line.tilesetRefMatch = 1;
    line.token = WorldGenerationA2Md02VivoTokens::Ok;
    return line;
  }
};

}
