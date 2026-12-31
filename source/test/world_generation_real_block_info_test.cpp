#include "StarRoot.hpp"
#include "StarBiomeDatabase.hpp"
#include "StarWorldTemplateTypes.hpp"
#include "StarWorldGenerationBlockInfo.hpp"
#include "StarWorldGenerationSelectorSnapshot.hpp"
#include "StarWorldGenerationCompositeContext.hpp"
#include "StarWorldGenerationSectorShadow.hpp"
#include "StarWorldGenerationLookupSources.hpp"
#include "StarWorldGenerationTasks.hpp"
#include "StarWorkerPool.hpp"
#include "StarWorldParameters.hpp"
#include "StarWorldGenerationBaseTiles.hpp"
#include "StarWorldGenerationBaseTileInput.hpp"
#include "StarWorldGenerationLookupResolver.hpp"
#include "StarConstantSelector.hpp"
#include "StarFlatSurfaceSelector.hpp"
#include "StarCacheSelector.hpp"
#include "StarPerlinSelector.hpp"
#include "StarIslandSurfaceSelector.hpp"
#include "StarWorldGenerationTestDirectory.hpp"
#include "StarLogicalTemplatePool.hpp"

#include <array>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <future>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"

namespace Star {
// Layout graph is controlled metadata, not a terrestrial/asset layout builder.
// No fixture constructor/tag for Root, WorldTemplate or selectors: all sampling
// methods and Constant/FlatSurface constructors/getters are production bodies.
struct WorldGenerationRealBlockInfoTestAccess {
  static TerrainSelectorParameters parameters(uint64_t seed = 1234, float height = 16) {
    return TerrainSelectorParameters(JsonObject{{"worldWidth", 64}, {"baseHeight", height}, {"seed", seed}, {"commonality", 1}});
  }
  static Json noiseConfig(float amplitude = 2, float bias = 0) {
    return JsonObject{{"type", "perlin"}, {"octaves", 2}, {"frequency", 0.0625}, {"amplitude", amplitude}, {"bias", bias}};
  }
  static Json selectorNoiseConfig(String function = "perlin") {
    return JsonObject{{"type", "perlin"}, {"function", function}, {"octaves", 2}, {"freq", 0.0625}, {"amp", 0.8}, {"bias", 0.125}};
  }
  static Json cached(Json source, uint64_t limit = 3) {
    return JsonObject{{"type", "cache"}, {"source", std::move(source)}, {"lruCacheSize", limit}};
  }
  static Json treeConfig() {
    return cached(JsonObject{{"type", "mix"}, {"mixSource", cached(selectorNoiseConfig())},
      {"aSource", cached(JsonObject{{"type", "flatSurface"}})},
      {"bSource", cached(JsonObject{{"type", "flatSurface"}, {"adjustment", 6}})}});
  }
  static Json blockNoiseConfig() {
    return JsonObject{{"horizontalNoise", noiseConfig(2)}, {"verticalNoise", noiseConfig(2)}, {"noise", noiseConfig(3)}};
  }
  static WorldLayoutPtr layout(bool horizontal = false, bool vertical = false,
      float foregroundCave = -1, float backgroundCave = -1, bool subBlocks = false, bool ores = false) {
    auto out = std::make_shared<WorldLayout>(); out->m_worldSize = {64, 64}; out->m_regionBlending = 8;
    TerrainSelectorParameters params(JsonObject{{"worldWidth", 64}, {"baseHeight", 16}, {"seed", 1234}, {"commonality", 1}});
    auto constant = [&](float value) { return std::make_shared<ConstantSelector>(JsonObject{{"value", value}}, params); };
    out->m_terrainSelectors = {std::make_shared<FlatSurfaceSelector>(JsonObject{}, params),
      constant(foregroundCave), constant(backgroundCave), constant(-1), constant(1)};
    params.baseHeight = 40;
    out->m_terrainSelectors.append(std::make_shared<FlatSurfaceSelector>(JsonObject{}, params));
    out->m_terrainSelectors.append(constant(1));
    for (int i = 0; i != 2; ++i) {
      auto b = std::make_shared<Biome>(); b->mainBlock = MaterialId(21 + i); b->materialHueShift = MaterialHue(9 + i * 18);
      if (subBlocks) b->subBlocks = {MaterialId(21 + i), MaterialId(22 - i)};
      if (ores) { b->ores = {{31, 1}}; b->surfacePlaceables.grassMod = 31; }
      out->m_biomes.append(std::move(b));
    }
    auto region = [&](BiomeIndex biome, TerrainSelectorIndex terrain) {
      auto r = std::make_shared<WorldRegion>(); r->terrainSelectorIndex = terrain;
      r->foregroundCaveSelectorIndex = 2; r->backgroundCaveSelectorIndex = 3;
      r->blockBiomeIndex = r->environmentBiomeIndex = biome;
      // The inherited WorldRegion default omits liquids; initialize every field.
      r->regionLiquids = {0, 0, 0, 0, false, false};
      if (subBlocks) r->subBlockSelectorIndexes = {4, 5};
      if (ores) { r->foregroundOreSelectorIndexes = {7}; r->backgroundOreSelectorIndexes = {7}; }
      return r;
    };
    WorldLayout::WorldLayer lower; lower.yStart = 0; lower.cells.append(region(1, 1));
    if (horizontal) { lower.boundaries.append(32); lower.cells.append(region(2, 1)); }
    out->m_layers.append(std::move(lower));
    if (vertical) {
      WorldLayout::WorldLayer upper; upper.yStart = 32; upper.cells.append(region(2, 6)); out->m_layers.append(std::move(upper));
    }
    return out;
  }
  static WorldRegion& first(WorldLayout& layout) { return *layout.m_layers.first().cells.first(); }
  static size_t cacheSize(WorldTemplate const& world) { return world.m_blockCache.currentSize(); }
  static void clearCache(WorldTemplate& world) { world.m_blockCache.clear(); }
  static void fixtureSelectorsOnly() {
    auto out = std::make_shared<WorldLayout>();
    TerrainSelectorParameters params(JsonObject{{"worldWidth", 64}, {"baseHeight", 16}, {"seed", 1234}, {"commonality", 1}});
    auto constant = [&](float value) { return std::make_shared<ConstantSelector>(JsonObject{{"value", value}}, params); };
    out->m_terrainSelectors = {std::make_shared<FlatSurfaceSelector>(JsonObject{}, params),
      constant(-1), constant(-1), constant(-1), constant(1)};
    params.baseHeight = 40;
    out->m_terrainSelectors.append(std::make_shared<FlatSurfaceSelector>(JsonObject{}, params));
    out->m_terrainSelectors.append(constant(1));
  }
  static void fixtureBiomesOnly() {
    auto out = std::make_shared<WorldLayout>();
    for (int i = 0; i != 2; ++i) {
      auto b = std::make_shared<Biome>(); b->mainBlock = MaterialId(21 + i); b->materialHueShift = MaterialHue(9 + i * 18);
      out->m_biomes.append(std::move(b));
    }
  }
  static void fixtureLayersOnly() {
    auto out = std::make_shared<WorldLayout>();
    WorldLayout::WorldLayer lower; lower.yStart = 0;
    lower.cells.append(std::make_shared<WorldRegion>());
    lower.boundaries.append(32); lower.cells.append(std::make_shared<WorldRegion>());
    out->m_layers.append(std::move(lower));
    WorldLayout::WorldLayer upper; upper.yStart = 32;
    upper.cells.append(std::make_shared<WorldRegion>()); out->m_layers.append(std::move(upper));
  }
  static WorldLayoutPtr procedural(TerrainDatabase const& database, bool withNoise = true) {
    auto out = layout(true, true);
    out->m_terrainSelectors[0] = database.createSelectorType("cache", treeConfig(), parameters());
    out->m_terrainSelectors[5] = database.createSelectorType("cache", treeConfig(), parameters(2348, 40));
    out->m_terrainSelectors[1] = database.createSelectorType("cache", cached(JsonObject{{"type", "constant"}, {"value", -1}}), parameters());
    out->m_terrainSelectors[2] = database.createSelectorType("cache", cached(JsonObject{{"type", "constant"}, {"value", -1}}), parameters());
    if (withNoise) {
      out->m_blendNoise = PerlinF(noiseConfig(3), 177);
      out->m_blockNoise = WorldLayout::BlockNoise::build(blockNoiseConfig(), 181);
    }
    return out;
  }
  static Json islandConfig() {
    return JsonObject{{"islandElevation", 3}, {"islandTaperPoint", 0.5},
      {"islandHeight", noiseConfig(2, 4)}, {"islandDepth", noiseConfig(2, 4)},
      {"islandDecision", noiseConfig(0.5, 0.5)}};
  }
  static WorldLayoutPtr island(TerrainDatabase const& database) {
    auto out = layout(true, true);
    auto config = islandConfig();
    out->m_terrainSelectors[0] = database.createSelectorType("islandSurface", config, parameters());
    out->m_terrainSelectors[5] = database.createSelectorType("islandSurface", config, parameters(2348, 40));
    return out;
  }
  static void emptyBlend(WorldLayout& layout) { layout.m_blendNoise = PerlinF(); }
  // Independent inherited reference from f22cf9c9; only receiver access is adapted.
  static WorldLayout legacyTerrestrialLayout(TerrestrialWorldParameters const& terrestrialParameters, uint64_t seed) {
    auto& root = Root::singleton();
    auto assets = root.assets();
    auto terrainDatabase = root.terrainDatabase();
    auto biomeDatabase = root.biomeDatabase();

    RandomSource randSource(seed);

    WorldLayout layout;
    layout.m_worldSize = terrestrialParameters.worldSize;

    auto addLayer = [&](TerrestrialWorldParameters::TerrestrialLayer const& terrestrialLayer) {
      WorldLayout::RegionParams primaryRegionParams = {
        terrestrialLayer.layerBaseHeight,
        terrestrialParameters.threatLevel,
        terrestrialLayer.primaryRegion.biome,
        terrestrialLayer.primaryRegion.blockSelector,
        terrestrialLayer.primaryRegion.fgCaveSelector,
        terrestrialLayer.primaryRegion.bgCaveSelector,
        terrestrialLayer.primaryRegion.fgOreSelector,
        terrestrialLayer.primaryRegion.bgOreSelector,
        terrestrialLayer.primaryRegion.subBlockSelector,
        {
          terrestrialLayer.primaryRegion.caveLiquid,
          terrestrialLayer.primaryRegion.caveLiquidSeedDensity,
          terrestrialLayer.primaryRegion.oceanLiquid,
          terrestrialLayer.primaryRegion.oceanLiquidLevel,
          terrestrialLayer.primaryRegion.encloseLiquids,
          terrestrialLayer.primaryRegion.fillMicrodungeons
        }
      };

      WorldLayout::RegionParams primarySubRegionParams = {
        terrestrialLayer.layerBaseHeight,
        terrestrialParameters.threatLevel,
        terrestrialLayer.primarySubRegion.biome,
        terrestrialLayer.primarySubRegion.blockSelector,
        terrestrialLayer.primarySubRegion.fgCaveSelector,
        terrestrialLayer.primarySubRegion.bgCaveSelector,
        terrestrialLayer.primarySubRegion.fgOreSelector,
        terrestrialLayer.primarySubRegion.bgOreSelector,
        terrestrialLayer.primarySubRegion.subBlockSelector,
        {
          terrestrialLayer.primarySubRegion.caveLiquid,
          terrestrialLayer.primarySubRegion.caveLiquidSeedDensity,
          terrestrialLayer.primarySubRegion.oceanLiquid,
          terrestrialLayer.primarySubRegion.oceanLiquidLevel,
          terrestrialLayer.primarySubRegion.encloseLiquids,
          terrestrialLayer.primarySubRegion.fillMicrodungeons
        }
      };

      List<WorldLayout::RegionParams> secondaryRegions;
      for (auto const& secondaryRegion : terrestrialLayer.secondaryRegions) {
        WorldLayout::RegionParams secondaryRegionParams = {
          terrestrialLayer.layerBaseHeight,
          terrestrialParameters.threatLevel,
          secondaryRegion.biome,
          secondaryRegion.blockSelector,
          secondaryRegion.fgCaveSelector,
          secondaryRegion.bgCaveSelector,
          secondaryRegion.fgOreSelector,
          secondaryRegion.bgOreSelector,
          secondaryRegion.subBlockSelector,
          {
            secondaryRegion.caveLiquid,
            secondaryRegion.caveLiquidSeedDensity,
            secondaryRegion.oceanLiquid,
            secondaryRegion.oceanLiquidLevel,
            secondaryRegion.encloseLiquids,
            secondaryRegion.fillMicrodungeons
          }
        };

        secondaryRegions.append(secondaryRegionParams);
      }

      List<WorldLayout::RegionParams> secondarySubRegions;
      for (auto const& secondarySubRegion : terrestrialLayer.secondarySubRegions) {
        WorldLayout::RegionParams secondarySubRegionParams = {
          terrestrialLayer.layerBaseHeight,
          terrestrialParameters.threatLevel,
          secondarySubRegion.biome,
          secondarySubRegion.blockSelector,
          secondarySubRegion.fgCaveSelector,
          secondarySubRegion.bgCaveSelector,
          secondarySubRegion.fgOreSelector,
          secondarySubRegion.bgOreSelector,
          secondarySubRegion.subBlockSelector,
          {
            secondarySubRegion.caveLiquid,
            secondarySubRegion.caveLiquidSeedDensity,
            secondarySubRegion.oceanLiquid,
            secondarySubRegion.oceanLiquidLevel,
            secondarySubRegion.encloseLiquids,
            secondarySubRegion.fillMicrodungeons
          }
        };

        secondarySubRegions.append(secondarySubRegionParams);
      }

      legacyAddLayer(layout, seed,
          terrestrialLayer.layerMinHeight,
          terrestrialLayer.layerBaseHeight,
          terrestrialParameters.primaryBiome,
          primaryRegionParams,
          primarySubRegionParams,
          secondaryRegions,
          secondarySubRegions,
          terrestrialLayer.secondaryRegionSizeRange,
          terrestrialLayer.subRegionSizeRange);
    };

    addLayer(terrestrialParameters.coreLayer);
    for (auto const& undergroundLayer : reverseIterate(terrestrialParameters.undergroundLayers))
      addLayer(undergroundLayer);

    addLayer(terrestrialParameters.subsurfaceLayer);
    addLayer(terrestrialParameters.surfaceLayer);
    addLayer(terrestrialParameters.atmosphereLayer);
    addLayer(terrestrialParameters.spaceLayer);

    layout.m_regionBlending = terrestrialParameters.blendSize;
    if (terrestrialParameters.blockNoiseConfig)
      layout.m_blockNoise = WorldLayout::BlockNoise::build(terrestrialParameters.blockNoiseConfig, seed);
    if (terrestrialParameters.blendNoiseConfig)
      layout.m_blendNoise = PerlinF(terrestrialParameters.blendNoiseConfig, staticRandomU64(seed, "BlendNoise"));

    layout.finalize(terrestrialParameters.skyColoring.mainColor);

    return layout;
  }

  static void legacyAddLayer(WorldLayout& layout, uint64_t seed, int yStart, int yBase, String const& primaryBiome,
      WorldLayout::RegionParams primaryRegionParams, WorldLayout::RegionParams primarySubRegionParams,
      List<WorldLayout::RegionParams> secondaryRegions, List<WorldLayout::RegionParams> secondarySubRegions,
      Vec2F secondaryRegionSize, Vec2F subRegionSize) {
    WorldLayout::WorldLayer layer;
    layer.yStart = yStart;

    List<float> relativeRegionSizes;
    float totalRelativeSize = 0.0;
    int mix = 0;

    BiomeIndex primaryEnvironmentBiomeIndex = legacyBuildRegion(layout, seed, primaryRegionParams).environmentBiomeIndex;

    Set<BiomeIndex> spawnBiomeIndexes;

    auto addRegion = [&](WorldLayout::RegionParams const& regionParams, WorldLayout::RegionParams const& subRegionParams, Vec2F const& regionSizeRange) {
      WorldRegionPtr region = make_shared<WorldRegion>(legacyBuildRegion(layout, seed, regionParams));
      WorldRegionPtr subRegion = make_shared<WorldRegion>(legacyBuildRegion(layout, seed, subRegionParams));
      if (!Root::singleton().assets()->json("/terrestrial_worlds.config:useSecondaryEnvironmentBiomeIndex").toBool())
        region->environmentBiomeIndex = primaryEnvironmentBiomeIndex;
      subRegion->environmentBiomeIndex = region->environmentBiomeIndex;

      if (regionParams.biomeName == primaryBiome)
        spawnBiomeIndexes.add(region->blockBiomeIndex);
      if (subRegionParams.biomeName == primaryBiome)
        spawnBiomeIndexes.add(subRegion->blockBiomeIndex);

      layer.cells.append(region);
      layer.cells.append(subRegion);
      layer.cells.append(region);

      float regionRelativeSize = staticRandomFloatRange(regionSizeRange[0], regionSizeRange[1], seed, ++mix, yStart);
      float subRegionRelativeSize = staticRandomFloatRange(subRegionSize[0], subRegionSize[1], seed, ++mix, yStart);
      totalRelativeSize += regionRelativeSize;

      if (subRegionRelativeSize >= 1.0f)
        throw StarException("Relative size of subRegion must be less than 1.0!");

      subRegionRelativeSize *= regionRelativeSize;
      regionRelativeSize -= subRegionRelativeSize;

      relativeRegionSizes.append(regionRelativeSize / 2);
      relativeRegionSizes.append(subRegionRelativeSize);
      relativeRegionSizes.append(regionRelativeSize / 2);
    };

    // construct list of region cells and relative sizes
    addRegion(primaryRegionParams, primarySubRegionParams, Vec2F(1, 1));
    for (size_t i = 0; i < secondaryRegions.size(); ++i)
      addRegion(secondaryRegions[i], secondarySubRegions[i], secondaryRegionSize);

    // construct boundaries based on normalized sizes
    int nextBoundary = staticRandomI32Range(0, layout.m_worldSize[0] - 1, seed, yStart, "LayerOffset");
    layer.boundaries.append(nextBoundary);
    for (size_t i = 0; i + 1 < relativeRegionSizes.size(); ++i) {
      int regionSize = (int)layout.m_worldSize[0] * (relativeRegionSizes[i] / totalRelativeSize);
      nextBoundary += regionSize;
      layer.boundaries.append(nextBoundary);
    }

    // wrap cells + boundaries
    while (layer.boundaries.last() > (int)layout.m_worldSize[0]) {
      layer.cells.prepend(layer.cells.takeLast());
      layer.boundaries.prepend(layer.boundaries.takeLast() - layout.m_worldSize[0]);
    }
    layer.cells.prepend(layer.cells.last());

    int yRange = Root::singleton().assets()->json("/world_template.config:playerStartSearchYRange").toInt();
    int i = 0;
    int lastBoundary = 0;
    for (auto region : layer.cells) {
      int nextBoundary = i < (int)layer.boundaries.size() ? layer.boundaries[i] : layout.m_worldSize[0];
      if (spawnBiomeIndexes.contains(region->blockBiomeIndex))
        layout.m_playerStartSearchRegions.append(RectI(lastBoundary, std::max(0, yBase - yRange), nextBoundary, std::min((int)layout.m_worldSize[1], yBase + yRange)));
      lastBoundary = nextBoundary;
      i++;
    }

    layout.m_layers.append(layer);
  }
  // Independent reference copied from inherited f22cf9c9 before snapshot integration.
  static WorldRegion legacyBuildRegion(WorldLayout& layout, uint64_t seed, WorldLayout::RegionParams const& regionParams) {
    auto terrainDatabase = Root::singleton().terrainDatabase();
    auto biomeDatabase = Root::singleton().biomeDatabase();

    WorldRegion region;

    TerrainSelectorParameters baseSelectorParameters;
    baseSelectorParameters.worldWidth = layout.m_worldSize[0];
    baseSelectorParameters.baseHeight = regionParams.baseHeight;

    TerrainSelectorParameters terrainSelectorParameters = baseSelectorParameters.withSeed(staticRandomU64(seed, "Terrain"));
    TerrainSelectorParameters foregroundCaveSelectorParameters = baseSelectorParameters.withSeed(staticRandomU64(seed, "ForegroundCaveSeed"));
    TerrainSelectorParameters backgroundCaveSelectorParameters = baseSelectorParameters.withSeed(staticRandomU64(seed, "BackgroundCave"));

    if (regionParams.terrainSelector)
      region.terrainSelectorIndex = layout.registerTerrainSelector(terrainDatabase->createNamedSelector(*regionParams.terrainSelector, terrainSelectorParameters));
    if (regionParams.fgCaveSelector)
      region.foregroundCaveSelectorIndex = layout.registerTerrainSelector(terrainDatabase->createNamedSelector(*regionParams.fgCaveSelector, foregroundCaveSelectorParameters));
    if (regionParams.bgCaveSelector)
      region.backgroundCaveSelectorIndex = layout.registerTerrainSelector(terrainDatabase->createNamedSelector(*regionParams.bgCaveSelector, backgroundCaveSelectorParameters));

    if (regionParams.biomeName) {
      auto biome = biomeDatabase->createBiome(*regionParams.biomeName, staticRandomU64(seed, "BiomeSeed"), regionParams.baseHeight, regionParams.threatLevel);

      if (regionParams.subBlockSelector) {
        for (size_t i = 0; i < biome->subBlocks.size(); ++i) {
          auto selector = terrainDatabase->createNamedSelector(*regionParams.subBlockSelector, terrainSelectorParameters.withSeed(staticRandomU64(seed, i, "subBlocks")));
          region.subBlockSelectorIndexes.append(layout.registerTerrainSelector(selector));
        }
      }

      for (auto const& p : enumerateIterator(biome->ores)) {
        auto oreSelectorTerrainParameters = terrainSelectorParameters.withCommonality(p.first.second);

        if (regionParams.fgOreSelector) {
          auto fgSelector = terrainDatabase->createNamedSelector(*regionParams.fgOreSelector, oreSelectorTerrainParameters.withSeed(staticRandomU64(seed, p.second, "FGOreSelector")));
          region.foregroundOreSelectorIndexes.append(layout.registerTerrainSelector(fgSelector));
        }

        if (regionParams.bgOreSelector) {
          auto bgSelector = terrainDatabase->createNamedSelector(*regionParams.bgOreSelector, oreSelectorTerrainParameters.withSeed(staticRandomU64(seed, p.second, "BGOreSelector")));
          region.backgroundOreSelectorIndexes.append(layout.registerTerrainSelector(bgSelector));
        }
      }

      region.blockBiomeIndex = layout.registerBiome(biome);
      region.environmentBiomeIndex = region.blockBiomeIndex;
    }

    region.regionLiquids = regionParams.regionLiquids;

    return region;
  }
  static WorldRegion buildRealRegion(WorldLayout& layout, uint64_t seed, bool withBiome = false, bool missingCave = false, bool ocean = false) {
    layout.m_worldSize = {64, 64};
    return layout.buildRegion(seed, realRegionParams(withBiome, missingCave, ocean));
  }
  static WorldRegion buildLegacyRealRegion(WorldLayout& layout, uint64_t seed, bool withBiome = false, bool missingCave = false, bool ocean = false) {
    layout.m_worldSize = {64, 64};
    return legacyBuildRegion(layout, seed, realRegionParams(withBiome, missingCave, ocean));
  }
  static WorldLayout::RegionParams realRegionParams(bool withBiome, bool missingCave, bool ocean) {
    WorldLayout::RegionParams params{};
    params.baseHeight = 16;
    params.terrainSelector = String("fixture-flat");
    params.fgCaveSelector = String(missingCave ? "fixture-missing" : "fixture-cave");
    params.bgCaveSelector = String("fixture-cave");
    if (withBiome) {
      params.biomeName = String("fixture-biome");
      params.subBlockSelector = String("fixture-cave");
    }
    params.regionLiquids = {0, 0, 0, 0, false, false};
    if (ocean) params.regionLiquids = {0, 0, 3, 24, false, false};
    return params;
  }
  static WorldLayoutPtr realRegionLayout(uint64_t seed, bool ocean = false) {
    auto layout = std::make_shared<WorldLayout>();
    auto region = buildRealRegion(*layout, seed, true, false, ocean);
    WorldLayout::WorldLayer layer;
    layer.yStart = 0;
    layer.cells.append(std::make_shared<WorldRegion>(std::move(region)));
    layout->m_layers.append(std::move(layer));
    layout->m_regionBlending = 8;
    return layout;
  }
  static size_t selectorCount(WorldLayout const& layout) { return layout.m_terrainSelectors.size(); }
  template <typename Function>
  static void withRootMaintenanceLocked(Root& root, Function function) {
    MutexLocker lock(root.m_maintenanceStopMutex);
    function();
  }
};
}

using namespace Star;
namespace {
using Access = WorldGenerationRealBlockInfoTestAccess;
using Inputs = WorldGenerationBlockInfoStaticInputs;
uint32_t bits(float value) { uint32_t out; std::memcpy(&out, &value, sizeof(out)); return out; }
auto fields(WorldTemplate::BlockInfo const& b) {
  return std::make_tuple(b.blockBiomeIndex, b.environmentBiomeIndex, b.biomeTransition, b.terrain,
    b.foregroundCave, b.backgroundCave, b.foreground, b.foregroundMod, b.background, b.backgroundMod,
    b.caveLiquid, bits(b.caveLiquidSeedDensity), b.oceanLiquid, b.oceanLiquidLevel, b.encloseLiquids, b.fillMicrodungeons);
}
// Test adapter composes the captured inputs with REAL layout/noise/selector
// queries. Layout is borrowed and must be private to each reader; not a frozen
// production layout/context or a substitute implementation of those methods.
struct RealSource {
  Inputs const& inputs;
  WorldLayoutConstPtr layout;
  WorldGeometry geometry{Vec2U{64, 64}};
  bool hasLayout() const { return bool(layout); }
  auto getWeighting(int x, int y) const { return layout->getWeighting(x, y); }
  int blendNoiseOffset(uint32_t x, uint32_t y) const {
    if (auto const& noise = layout->blendNoise()) return (int)noise->get(x, y);
    return 0;
  }
  Maybe<Vec2I> blockNoisePosition(uint32_t x, uint32_t y) const {
    if (auto const& noise = layout->blockNoise()) return noise->apply(Vec2I(x, y), geometry.size());
    return {};
  }
  float terrainSelectorValue(TerrainSelectorIndex index, int x, int y) const { return layout->getTerrainSelector(index)->get(x, y); }
  BiomeConstPtr biome(BiomeIndex index) const { return index == NullBiomeIndex ? BiomeConstPtr{} : layout->getBiome(index); }
  float configFloat(char const* key, float fallback) const { return inputs.configFloat(key, fallback); }
  pair<float, float> customTerrainWeighting(int x, int y) const { return inputs.customTerrainWeighting(x, y); }
  WorldTemplate::BlockInfo sample(int x, int y) { return calculateWorldGenerationBlockInfo(*this, geometry.xwrap(x), y); }
};
void initialize(ServerTile& tile) {
  tile.foreground = tile.background = NullMaterialId;
  tile.foregroundHueShift = tile.backgroundHueShift = 0;
  tile.foregroundMod = tile.backgroundMod = NoModId;
  tile.foregroundModHueShift = tile.backgroundModHueShift = 0;
  tile.foregroundColorVariant = tile.backgroundColorVariant = DefaultMaterialColorVariant;
  tile.collision = tile.objectCollision = CollisionKind::None; tile.collisionCacheDirty = false; tile.collisionCache.clear();
  tile.blockBiomeIndex = tile.environmentBiomeIndex = 0; tile.biomeTransition = false;
  tile.foregroundDamage.reset(); tile.backgroundDamage.reset(); tile.dungeonId = 0;
  tile.liquid = LiquidStore(); tile.rootSource = {};
}
WorldGenerationBaseTileInput tileInput(WorldTemplate::BlockInfo const& b, int y) {
  return {b.blockBiomeIndex, b.environmentBiomeIndex, b.biomeTransition, {b.foreground, b.foregroundMod},
    {b.background, b.backgroundMod}, b.oceanLiquid, b.oceanLiquidLevel, b.encloseLiquids, y};
}
class WorldGenerationRealBlockInfoTest : public testing::Test {
protected:
  Star::Test::GenerationTestDirectory source, storage, mods;
  WorldGenerationMemoryLedger ledger;
  Json config = JsonObject{{"customTerrainBlendSize", 4}, {"customTerrainBlendWeight", 32}, {"blockCacheSize", 16},
    {"biomeTransitionThreshold", 0.75}, {"surfaceCaveAttenuationDist", 0}, {"surfaceCaveAttenuationFactor", 1}};
  void SetUp() override {
    ASSERT_EQ(RootBase::singletonPtr(), nullptr);
    source.write("preload.config", "[]"); source.write("_metadata", "{\"name\":\"real-block-info-fixture\"}");
    source.write("metamaterials.config", "[]"); source.write("client.config", "{\"defaultFootstepSound\":\"\"}");
    source.write("world_template.config", config.repr());
    for (int id : {21, 22}) {
      Json material = JsonObject{{"materialId", id}, {"materialName", String("realfixture") + toString(id)}, {"category", "fixture"},
        {"supportsMods", true}, {"damageTable", JsonObject{{"damageFactors", JsonObject{{"blockish", 1}}}, {"damageRecovery", 1}}}};
      source.write(String("probe") + toString(id) + ".material", material.repr());
    }
  }
  void TearDown() override { EXPECT_EQ(RootBase::singletonPtr(), nullptr); }
  std::unique_ptr<Root> root() const {
    Root::Settings s{}; s.assetsSettings.assetTimeToLive = 60; s.assetsSettings.audioDecompressLimit = 0; s.assetsSettings.workerPoolSize = 0;
    s.assetSources = {source.path()}; s.storageDirectory = storage.path();
    s.defaultConfiguration = JsonObject{{"configurationVersion", 1}, {"safe", JsonObject{{"allowRemoteAssets", false}}}};
    s.logLevel = LogLevel::Error; s.quiet = false; s.includeUGC = false;
    return std::make_unique<Root>(s);
  }
  std::unique_ptr<WorldTemplate> planet(WorldLayoutPtr layout = {}) const {
    auto result = std::make_unique<WorldTemplate>(Vec2U{64, 64}); if (layout) result->setWorldLayout(std::move(layout)); return result;
  }
  void writeRegionAssets() {
    source.write("flat.terrain", "{\"name\":\"fixture-flat\",\"type\":\"flatSurface\"}");
    source.write("cave.terrain", "{\"name\":\"fixture-cave\",\"type\":\"constant\",\"value\":-1}");
    source.write("fixture.biome", "{\"name\":\"fixture-biome\",\"mainBlock\":\"realfixture21\",\"subBlocks\":[\"realfixture22\"]}");
  }
  void writeTerrestrialAssets() {
    writeRegionAssets();
    source.write("terrestrial_worlds.config", "{\"useSecondaryEnvironmentBiomeIndex\":false}");
    config = config.set("playerStartSearchYRange", 4);
    source.write("world_template.config", config.repr());
  }
  void prepareModOverride() {
    auto overridePath = File::relativeTo(mods.path(), "override");
    File::makeDirectory(overridePath);
    File::writeFile(String("{\"name\":\"real-block-info-override\",\"priority\":10}"),
        File::relativeTo(overridePath, "_metadata"));
    File::writeFile(String("{\"marker\":9}"), File::relativeTo(overridePath, "probe.config"));
    Json material = JsonObject{{"materialId", 21}, {"materialName", String("realfixture21")}, {"category", "fixture"},
      {"supportsMods", false}, {"damageTable", JsonObject{{"damageFactors", JsonObject{{"blockish", 1}}}, {"damageRecovery", 1}}}};
    File::writeFile(material.repr(), File::relativeTo(overridePath, "probe21.material"));
  }
  static void setupTerrestrial(TerrestrialWorldParameters& params, bool ocean = false) {
    params.worldSize = {64, 64}; params.primaryBiome = "fixture-biome";
    params.blendSize = 8; params.skyColoring.mainColor = Color::Black;
    auto setupLayer = [ocean](TerrestrialWorldParameters::TerrestrialLayer& layer, int start) {
      layer.layerMinHeight = start; layer.layerBaseHeight = 16;
      layer.subRegionSizeRange = {0.25f, 0.25f};
      layer.primaryRegion.biome = layer.primarySubRegion.biome = "fixture-biome";
      layer.primaryRegion.blockSelector = layer.primarySubRegion.blockSelector = "fixture-flat";
      layer.primaryRegion.fgCaveSelector = layer.primarySubRegion.fgCaveSelector = "fixture-cave";
      layer.primaryRegion.bgCaveSelector = layer.primarySubRegion.bgCaveSelector = "fixture-cave";
      layer.primaryRegion.subBlockSelector = layer.primarySubRegion.subBlockSelector = "fixture-cave";
      if (ocean) {
        layer.primaryRegion.oceanLiquid = layer.primarySubRegion.oceanLiquid = 3;
        layer.primaryRegion.oceanLiquidLevel = layer.primarySubRegion.oceanLiquidLevel = 24;
      }
    };
    setupLayer(params.coreLayer, 0); setupLayer(params.subsurfaceLayer, 16);
    setupLayer(params.surfaceLayer, 32); setupLayer(params.atmosphereLayer, 48); setupLayer(params.spaceLayer, 56);
  }
  void grid(WorldTemplate& world, WorldLayoutPtr privateLayout) {
    auto inputs = world.captureBlockInfoStaticInputs(ledger, true); RealSource candidate{inputs, privateLayout};
    for (int x = -8; x <= 72; x += 2) for (int y = -2; y <= 66; y += 2)
      EXPECT_EQ(fields(world.blockInfo(x, y)), fields(candidate.sample(x, y))) << x << ',' << y;
  }
  void sector(WorldTemplate& world, WorldLayoutPtr privateLayout, LiquidId ocean = EmptyLiquidId, bool flatExpectations = true, MaterialHue hue = 9) {
    auto inputs = world.captureBlockInfoStaticInputs(ledger, true); RealSource candidate{inputs, privateLayout};
    auto materials = Root::singleton().materialDatabase(); WorldGenerationLookupResolver resolver{world, *materials};
    auto expected = std::make_unique<ServerTileSectorArray::Array>(); auto actual = std::make_unique<ServerTileSectorArray::Array>();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      auto normal = world.blockInfo(x, y), captured = candidate.sample(x, y); EXPECT_EQ(fields(normal), fields(captured));
      initialize((*expected)(x, y)); initialize((*actual)(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
      applyWorldGenerationBaseTile((*actual)(x, y), tileInput(captured, y), resolver);
    }
    WorldGenerationBaseTilesIdentity identity{{1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles},
      1, world.generationRevision(), {64, 64}, RectI(0, 0, 32, 32)};
    auto comparison = compareWorldGenerationBaseTiles(*expected, *actual, identity);
    EXPECT_TRUE(comparison.equal()); EXPECT_EQ(1024u, comparison.comparedTiles);
    if (!flatExpectations) {
      size_t solid = 0, empty = 0;
      for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
        if ((*actual)(x, y).foreground == EmptyMaterialId) ++empty;
        else ++solid;
      }
      EXPECT_GT(solid, 0u); EXPECT_GT(empty, 0u);
      return;
    }
    EXPECT_EQ(21, (*actual)(8, 4).foreground); EXPECT_EQ(EmptyMaterialId, (*actual)(8, 20).foreground);
    EXPECT_EQ(hue, (*actual)(8, 4).foregroundHueShift);
    EXPECT_EQ(EmptyLiquidId, (*actual)(8, 4).liquid.liquid);
    auto const& liquid = (*actual)(8, 20).liquid;
    EXPECT_EQ(ocean, liquid.liquid);
    EXPECT_EQ(bits(ocean == EmptyLiquidId ? 0.0f : 1.0f), bits(liquid.level));
    EXPECT_EQ(bits(ocean == EmptyLiquidId ? 0.0f : 4.0f), bits(liquid.pressure));
    EXPECT_EQ(ocean != EmptyLiquidId, liquid.source);
  }
};
}

TEST_F(WorldGenerationRealBlockInfoTest, NormalConstructorLoadsRealAssetConfigAndSamplesNoLayout) {
  auto r = root(); auto world = planet(); EXPECT_EQ(Vec2U(64, 64), world->size());
  EXPECT_EQ(fields(WorldTemplate::BlockInfo{}), fields(world->blockInfo(7, 13))); EXPECT_EQ(1u, Access::cacheSize(*world));
}
TEST_F(WorldGenerationRealBlockInfoTest, FlatSurfaceUsesRealSelectorAndLayoutWeighting) {
  auto r = root(); auto world = planet(Access::layout()); grid(*world, Access::layout());
  EXPECT_TRUE(world->blockInfo(8, 4).terrain); EXPECT_FALSE(world->blockInfo(8, 20).terrain);
}
TEST_F(WorldGenerationRealBlockInfoTest, HorizontalBiomeTransitionsAndWrapAgree) {
  auto r = root(); auto world = planet(Access::layout(true)); grid(*world, Access::layout(true));
  EXPECT_EQ(1, world->blockInfo(16, 4).blockBiomeIndex); EXPECT_EQ(2, world->blockInfo(48, 4).blockBiomeIndex);
  EXPECT_TRUE(world->blockInfo(32, 4).biomeTransition); EXPECT_EQ(fields(world->blockInfo(63, 4)), fields(world->blockInfo(-1, 4)));
}
TEST_F(WorldGenerationRealBlockInfoTest, VerticalLayerBlendingUsesTheRealCells) {
  auto r = root(); auto world = planet(Access::layout(false, true)); grid(*world, Access::layout(false, true));
  EXPECT_EQ(2, world->blockInfo(16, 38).blockBiomeIndex); EXPECT_TRUE(world->blockInfo(16, 38).terrain);
}
TEST_F(WorldGenerationRealBlockInfoTest, ForegroundCaveLeavesActualBackgroundMaterial) {
  auto r = root(); auto world = planet(Access::layout(false, false, 1)); grid(*world, Access::layout(false, false, 1));
  auto b = world->blockInfo(8, 4); EXPECT_EQ(EmptyMaterialId, b.foreground); EXPECT_EQ(21, b.background);
}
TEST_F(WorldGenerationRealBlockInfoTest, BothCavesRemainEmpty) {
  auto r = root(); auto world = planet(Access::layout(false, false, 1, 1)); grid(*world, Access::layout(false, false, 1, 1));
  auto b = world->blockInfo(8, 4); EXPECT_EQ(EmptyMaterialId, b.foreground); EXPECT_EQ(EmptyMaterialId, b.background);
}
TEST_F(WorldGenerationRealBlockInfoTest, RealSubBlockAndOreSelectorsKeepFirstMatch) {
  auto r = root(); auto world = planet(Access::layout(false, false, -1, -1, true, true));
  grid(*world, Access::layout(false, false, -1, -1, true, true)); auto b = world->blockInfo(8, 4);
  EXPECT_EQ(22, b.foreground); EXPECT_EQ(31, b.foregroundMod); EXPECT_EQ(31, b.backgroundMod);
}
TEST_F(WorldGenerationRealBlockInfoTest, CacheHitDoesNotNeedRootButMissRetainsLegacyFailure) {
  auto r = root(); auto world = planet(Access::layout()); auto before = fields(world->blockInfo(8, 4)); r.reset();
  EXPECT_EQ(before, fields(world->blockInfo(8, 4))); EXPECT_THROW(world->blockInfo(9, 4), RootException);
}
TEST_F(WorldGenerationRealBlockInfoTest, CacheLimitEvictsTheOldestComputedPoint) {
  config = config.set("blockCacheSize", 2); source.write("world_template.config", config.repr());
  auto r = root(); auto world = planet(Access::layout()); world->blockInfo(1, 4); auto recent = fields(world->blockInfo(2, 4)); world->blockInfo(3, 4);
  EXPECT_EQ(2u, Access::cacheSize(*world)); r.reset(); EXPECT_EQ(recent, fields(world->blockInfo(2, 4))); EXPECT_THROW(world->blockInfo(1, 4), RootException);
}
TEST_F(WorldGenerationRealBlockInfoTest, IndependentTemplatesKeepSeparateBlockCachesUnderConcurrentSampling) {
  auto r = root();
  auto first = planet(Access::layout());
  auto second = planet(Access::layout());
  auto sample = [](WorldTemplate& world) {
    std::vector<decltype(fields(WorldTemplate::BlockInfo{}))> values;
    values.reserve(64 * 64);
    for (int y = 0; y < 64; ++y) {
      for (int x = 0; x < 64; ++x)
        values.push_back(fields(world.blockInfo(x, y)));
    }
    return values;
  };
  auto expectedWorld = planet(Access::layout());
  auto expected = sample(*expectedWorld);
  auto left = std::async(std::launch::async, [&] { return sample(*first); });
  auto right = std::async(std::launch::async, [&] { return sample(*second); });
  EXPECT_EQ(expected, left.get());
  EXPECT_EQ(expected, right.get());
  EXPECT_GT(Access::cacheSize(*first), 0u);
  EXPECT_GT(Access::cacheSize(*second), 0u);
}
TEST_F(WorldGenerationRealBlockInfoTest, LentTemplatesMatchOneTemplatePerThread) {
  auto r = root();
  using Slot = std::unique_ptr<WorldTemplate>;
  auto database = r->terrainDatabase();
  // Each thread samples one overlapping region, in the shape of the stages.
  auto sample = [](WorldTemplate& world, int thread, int stage) {
    std::vector<decltype(fields(WorldTemplate::BlockInfo{}))> values;
    int left = (thread * 5) % 64;
    for (int y = stage * 16; y < stage * 16 + 32; ++y)
      for (int x = left - 2; x < left + 34; ++x)
        values.push_back(fields(world.blockInfo(x, y)));
    return values;
  };
  constexpr int Threads = 16;
  constexpr int Stages = 3;
  auto run = [&](std::function<decltype(sample(std::declval<WorldTemplate&>(), 0, 0))(int, int, Slot&)> stage) {
    std::vector<std::future<std::vector<decltype(stage(0, 0, std::declval<Slot&>()))>>> pending;
    for (int i = 0; i < Threads; ++i) {
      pending.push_back(std::async(std::launch::async, [&stage, i] {
        Slot own;
        std::vector<decltype(stage(0, 0, own))> out;
        for (int s = 0; s < Stages; ++s)
          out.push_back(stage(i, s, own));
        return out;
      }));
    }
    std::vector<std::vector<decltype(stage(0, 0, std::declval<Slot&>()))>> out;
    for (auto& p : pending)
      out.push_back(p.get());
    return out;
  };
  auto filled = [&](Slot& slot) -> WorldTemplate& {
    if (!slot)
      slot = planet(Access::procedural(*database));
    return *slot;
  };
  auto perThread = run([&](int thread, int stage, Slot& own) { return sample(filled(own), thread, stage); });

  LogicalTemplatePool<Slot> pool(3);
  auto lent = run([&](int thread, int stage, Slot&) {
    auto lease = pool.acquireCompute();
    if (!lease)
      throw std::runtime_error("compute lease was empty");
    return sample(filled(*lease), thread, stage);
  });
  EXPECT_EQ(perThread, lent);
  EXPECT_LE(pool.usage().idle, 3u);
}
TEST_F(WorldGenerationRealBlockInfoTest, CustomSpaceInvalidatesRealCacheAndOldCaptureStaysOld) {
  auto r = root(); auto world = planet(Access::layout()); auto old = world->captureBlockInfoStaticInputs(ledger, true);
  EXPECT_TRUE(world->blockInfo(7, 4).terrain); world->addCustomSpaceRegion(PolyF(RectF::withSize({0, 0}, {10, 10})));
  EXPECT_EQ(0u, Access::cacheSize(*world)); EXPECT_FALSE(world->blockInfo(7, 4).terrain);
  RealSource previous{old, Access::layout()}; EXPECT_TRUE(previous.sample(7, 4).terrain); grid(*world, Access::layout());
}
TEST_F(WorldGenerationRealBlockInfoTest, ClearCustomTerrainAndSetLayoutInvalidateRealCache) {
  auto r = root(); auto world = planet(Access::layout()); world->addCustomSpaceRegion(PolyF(RectF::withSize({0, 0}, {10, 10})));
  EXPECT_FALSE(world->blockInfo(7, 4).terrain); world->clearCustomTerrains(); EXPECT_EQ(0u, Access::cacheSize(*world)); EXPECT_TRUE(world->blockInfo(7, 4).terrain);
  world->setWorldLayout(Access::layout(false, false, 1, 1)); EXPECT_EQ(0u, Access::cacheSize(*world)); EXPECT_EQ(EmptyMaterialId, world->blockInfo(7, 4).foreground);
}
TEST_F(WorldGenerationRealBlockInfoTest, RealConfigFailureIsNotInsertedInCache) {
  config = config.set("biomeTransitionThreshold", "bad"); source.write("world_template.config", config.repr());
  auto r = root(); auto world = planet(Access::layout()); EXPECT_THROW(world->blockInfo(7, 4), JsonException); EXPECT_EQ(0u, Access::cacheSize(*world));
  EXPECT_THROW(world->blockInfo(7, 4), JsonException); EXPECT_EQ(0u, Access::cacheSize(*world));
  auto inputs = world->captureBlockInfoStaticInputs(ledger, true); RealSource candidate{inputs, Access::layout()}; EXPECT_THROW(candidate.sample(7, 4), JsonException);
}
TEST_F(WorldGenerationRealBlockInfoTest, NegativeYReturnsBeforeInvalidConfigIsQueried) {
  config = config.set("biomeTransitionThreshold", "bad"); source.write("world_template.config", config.repr());
  auto r = root(); auto world = planet(Access::layout()); EXPECT_EQ(fields(WorldTemplate::BlockInfo{}), fields(world->blockInfo(7, -1)));
}
TEST_F(WorldGenerationRealBlockInfoTest, UnreachedInvalidFactorRemainsLazyOnNormalPath) {
  config = config.set("surfaceCaveAttenuationDist", 0).set("surfaceCaveAttenuationFactor", "bad"); source.write("world_template.config", config.repr());
  auto r = root(); auto world = planet(Access::layout()); grid(*world, Access::layout());
}
TEST_F(WorldGenerationRealBlockInfoTest, InvalidRealSelectorIndexPropagatesWithoutCachedPartialResult) {
  auto r = root(); auto layout = Access::layout(); Access::first(*layout).terrainSelectorIndex = 999; auto world = planet(layout);
  EXPECT_THROW(world->blockInfo(7, 4), StarException); EXPECT_EQ(0u, Access::cacheSize(*world));
}
TEST_F(WorldGenerationRealBlockInfoTest, HotReloadDoesNotReplaceExistingTemplateConfigJson) {
  auto r = root(); auto world = planet(Access::layout()); auto old = fields(world->blockInfo(7, 4));
  config = config.set("biomeTransitionThreshold", "bad"); source.write("world_template.config", config.repr()); r->hotReload();
  Access::clearCache(*world); EXPECT_EQ(old, fields(world->blockInfo(7, 4)));
  auto fresh = planet(Access::layout()); EXPECT_THROW(fresh->blockInfo(7, 4), JsonException);
}
TEST_F(WorldGenerationRealBlockInfoTest, ThreePrivateRealLayoutsSampleAfterTemplateAndRootDestruction) {
  auto r = root(); auto world = planet(Access::layout(true, true)); auto inputs = world->captureBlockInfoStaticInputs(ledger, true);
  std::vector<decltype(fields(WorldTemplate::BlockInfo{}))> expected;
  for (int x = -4; x != 68; ++x) expected.push_back(fields(world->blockInfo(x, 12)));
  world.reset(); r.reset(); std::array<std::future<decltype(expected)>, 3> results;
  for (auto& result : results) result = std::async(std::launch::async, [&inputs] {
    RealSource candidate{inputs, Access::layout(true, true)}; decltype(expected) out;
    for (int x = -4; x != 68; ++x)
      out.push_back(fields(candidate.sample(x, 12)));
    return out;
  });
  for (auto& result : results) EXPECT_EQ(expected, result.get());
}
TEST_F(WorldGenerationRealBlockInfoTest, BaseTiles32x32MatchesAll25FieldsUsingRealMaterialParserAndResolver) {
  auto r = root(); auto world = planet(Access::layout()); sector(*world, Access::layout());
}
TEST_F(WorldGenerationRealBlockInfoTest, BaseTiles32x32WithOceanMetadataMatchesTheNormalSamplingRoute) {
  auto r = root(); auto normal = Access::layout(), captured = Access::layout();
  Access::first(*normal).regionLiquids = Access::first(*captured).regionLiquids = {0, 0, 3, 24, false, false};
  auto world = planet(normal); sector(*world, captured, 3);
}

TEST_F(WorldGenerationRealBlockInfoTest, CacheFactoryUsesItsDeclaredSourceType) {
  auto r = root();
  auto database = r->terrainDatabase();
  TerrainSelectorParameters params(JsonObject{{"worldWidth", 64}, {"baseHeight", 16}, {"seed", 1234}, {"commonality", 1}});
  TerrainSelectorConstPtr selector;
  ASSERT_NO_THROW(selector = database->createSelectorType("cache",
    JsonObject{{"source", JsonObject{{"type", "constant"}, {"value", 0.375}}}, {"lruCacheSize", 2}}, params));
  auto cached = std::dynamic_pointer_cast<CacheSelector const>(selector);
  ASSERT_TRUE(cached);
  EXPECT_EQ("constant", cached->m_source->type);
  EXPECT_EQ(bits(0.375f), bits(cached->get(4, 8)));
  EXPECT_EQ(bits(0.375f), bits(cached->get(4, 8)));
  EXPECT_EQ(1u, cached->m_cache.currentSize());
}

TEST_F(WorldGenerationRealBlockInfoTest, NestedCacheSeedBiasAndStoreLoadUseRealFactory) {
  auto r = root(); auto database = r->terrainDatabase();
  auto params = Access::parameters(UINT64_MAX - 4);
  auto config = Access::cached(Access::cached(JsonObject{{"type", "constant"}, {"value", -0.25}, {"seedBias", 7}}).set("seedBias", 9));
  auto first = database->createSelectorType("cache", config, params);
  auto outer = std::dynamic_pointer_cast<CacheSelector const>(first);
  ASSERT_TRUE(outer);
  auto inner = std::dynamic_pointer_cast<CacheSelector const>(outer->m_source);
  ASSERT_TRUE(inner);
  EXPECT_EQ(4u, inner->parameters.seed); EXPECT_EQ(11u, inner->m_source->parameters.seed);
  auto second = database->loadSelector(database->storeSelector(first));
  EXPECT_NE(first.get(), second.get());
  EXPECT_EQ(database->storeSelector(first), database->storeSelector(second));
  EXPECT_EQ(bits(-0.25f), bits(first->get(1, 2)));
  EXPECT_EQ(bits(first->get(1, 2)), bits(second->get(1, 2)));
}

TEST_F(WorldGenerationRealBlockInfoTest, CacheOfPerlinMatchesUncachedAcrossEvictionAndFunctionTypes) {
  auto r = root(); auto database = r->terrainDatabase();
  for (String type : {String("perlin"), String("billow"), String("ridgedMulti")}) {
    auto config = Access::selectorNoiseConfig(type).set("seedBias", 17);
    auto cached = std::dynamic_pointer_cast<CacheSelector const>(database->createSelectorType("cache", Access::cached(config, 2), Access::parameters()));
    auto direct = database->createSelectorType("perlin", config, Access::parameters(1251));
    ASSERT_TRUE(cached);
    for (int x = -8; x != 12; ++x) {
      EXPECT_EQ(bits(direct->get(x, 11)), bits(cached->get(x, 11)));
      EXPECT_EQ(bits(direct->get(x, 11)), bits(cached->get(x, 11)));
    }
    EXPECT_EQ(2u, cached->m_cache.currentSize());
    EXPECT_EQ(bits(direct->get(-8, 11)), bits(cached->get(-8, 11)));
  }
}

TEST_F(WorldGenerationRealBlockInfoTest, CacheFactoryKeepsUnknownAndMalformedSourceErrors) {
  auto r = root(); auto database = r->terrainDatabase(); auto params = Access::parameters();
  EXPECT_THROW(database->createSelectorType("cache", Access::cached(JsonObject{{"type", "not-a-selector"}}), params), TerrainException);
  EXPECT_THROW(database->createSelectorType("cache", JsonObject{}, params), JsonException);
  EXPECT_THROW(database->createSelectorType("cache", Access::cached(JsonObject{{"type", "constant"}, {"value", "bad"}}), params), JsonException);
  auto valid = database->createSelectorType("cache", Access::cached(JsonObject{{"type", "constant"}, {"value", 1}}), params);
  EXPECT_EQ(bits(1.0f), bits(valid->get(0, 0)));
}

TEST_F(WorldGenerationRealBlockInfoTest, NamedCachedTreeLoadsFromRealTerrainAssetRegistry) {
  source.write("cached.terrain", Access::treeConfig().set("name", "fixture-cached-tree").repr());
  auto r = root(); auto database = r->terrainDatabase();
  auto named = database->createNamedSelector("fixture-cached-tree", Access::parameters());
  auto direct = database->createSelectorType("cache", Access::treeConfig(), Access::parameters());
  for (int y = 0; y != 32; ++y) EXPECT_EQ(bits(named->get(23, y)), bits(direct->get(23, y)));
}

TEST_F(WorldGenerationRealBlockInfoTest, BlockNoiseBuildJsonCopyAndMoveKeepNonzeroSamples) {
  auto original = WorldLayout::BlockNoise::build(Access::blockNoiseConfig(), 181);
  WorldLayout::BlockNoise loaded(original.toJson()), copied(original);
  auto moved = std::move(copied);
  EXPECT_EQ(original.toJson(), loaded.toJson()); EXPECT_EQ(original.toJson(), moved.toJson());
  size_t changed = 0;
  for (int x = 0; x != 64; ++x) {
    Vec2I point(x, 28);
    auto expected = original.apply(point, {64, 64});
    EXPECT_EQ(expected, loaded.apply(point, {64, 64})); EXPECT_EQ(expected, moved.apply(point, {64, 64}));
    if (expected != point) ++changed;
  }
  EXPECT_GT(changed, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, RealNoisesAndCachedSelectorTreeMatchGridAndFullBaseTiles) {
  auto r = root(); auto database = r->terrainDatabase();
  auto world = planet(Access::procedural(*database));
  grid(*world, Access::procedural(*database));
  sector(*world, Access::procedural(*database), EmptyLiquidId, false);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentSectorShadowsMatchIndependentTerrestrialSectors) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto firstLayout = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateOrigin = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateAdjacent = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(firstLayout);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task.sequence = 2;
  adjacentIdentity.task.sector = {1, 0};
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  selectors.sequence = 2;
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto before = ledger.snapshot();
  auto originShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originShadow.has_value());
  ASSERT_TRUE(adjacentShadow.has_value());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 2,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(originShadow->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentShadow->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_FALSE(originShadow->matches(adjacentContext->baseTilesIdentity()));

  originShadow->discard();
  EXPECT_TRUE(adjacentShadow->active());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 1,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  adjacentShadow->discard();
  EXPECT_EQ(before.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentFourSectorShadowsFillIndependentTerrestrialSectors) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto live = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateLayouts = std::array<WorldLayoutPtr, 4>{
      std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42)),
      std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42)),
      std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42)),
      std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42))};
  auto world = planet(live);
  auto revision = world->generationRevision();

  std::array<Vec2U, 4> sectors{{{0, 0}, {1, 0}, {0, 1}, {1, 1}}};
  std::array<RectI, 4> regions{{
      RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize)),
      RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize)),
      RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2),
      RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2)}};

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  std::array<std::optional<WorldGenerationCompositeContext>, 4> contexts;
  std::array<std::optional<WorldGenerationSectorShadow>, 4> shadows;
  for (size_t i = 0; i != 4; ++i) {
    selectors.sequence = i + 1;
    WorldGenerationBaseTilesIdentity identity;
    identity.task = {1, selectors.sequence, sectors[i], {0, 0}, WorldGenerationTaskStage::BaseTiles};
    identity.tileRevision = 1;
    identity.templateRevision = revision;
    identity.worldSize = {64, 64};
    identity.tileRegion = regions[i];
    Random::init(918);
    contexts[i] = WorldGenerationCompositeContext::tryCapture(ledger, selectors, identity, *world);
    ASSERT_TRUE(contexts[i].has_value()) << i;
  }
  // Snapshot after captures so residual equals capture holdings once shadows discard.
  auto before = ledger.snapshot();
  for (size_t i = 0; i != 4; ++i) {
    shadows[i] = WorldGenerationSectorShadow::tryAdmit(ledger, *contexts[i]);
    ASSERT_TRUE(shadows[i].has_value()) << i;
  }
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 4,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);

  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  for (size_t i = 0; i != 4; ++i) {
    RealSource candidate{contexts[i]->staticInputs(), privateLayouts[i]};
    auto expected = std::make_unique<ServerTileSectorArray::Array>();
    int ox = regions[i].xMin(), oy = regions[i].yMin();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      int wx = ox + x, wy = oy + y;
      auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
      EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
      initialize((*expected)(x, y));
      initialize(shadows[i]->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
      applyWorldGenerationBaseTile(shadows[i]->tiles()(x, y), tileInput(captured, wy), resolver);
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadows[i]->tiles(),
        contexts[i]->baseTilesIdentity()).equal()) << i;
    EXPECT_TRUE(shadows[i]->matches(contexts[i]->baseTilesIdentity())) << i;
  }

  for (size_t i = 0; i != 4; ++i) {
    shadows[i]->discard();
    EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + (3 - i),
        ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]) << i;
  }
  EXPECT_EQ(before.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, OceanTightLedgerAdmitsOneShadowAndRefusesTheSecond) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task.sequence = 2;
  adjacentIdentity.task.sector = {1, 0};
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  selectors.sequence = 2;
  Random::init(918);
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  // Shadow admission budget is independent of composite capture: one array only.
  WorldGenerationMemoryLedger tight(WorldGenerationSectorShadow::retainedBytes());
  auto originShadow = WorldGenerationSectorShadow::tryAdmit(tight, *originContext);
  ASSERT_TRUE(originShadow.has_value());
  EXPECT_FALSE(WorldGenerationSectorShadow::tryAdmit(tight, *adjacentContext).has_value());
  EXPECT_EQ(1u, tight.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);

  RealSource candidate{originContext->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (originShadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);

  originShadow->discard();
  EXPECT_EQ(0u, tight.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  auto retry = WorldGenerationSectorShadow::tryAdmit(tight, *adjacentContext);
  ASSERT_TRUE(retry.has_value());
  retry->discard();
  EXPECT_EQ(0u, tight.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentOceanSectorShadowsMatchIndependentSectors) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto firstLayout = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateOrigin = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateAdjacent = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(firstLayout);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task.sequence = 2;
  adjacentIdentity.task.sector = {1, 0};
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  selectors.sequence = 2;
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto before = ledger.snapshot();
  auto originShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originShadow.has_value());
  ASSERT_TRUE(adjacentShadow.has_value());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 2,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanOrigin = 0, oceanAdjacent = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);
    if (originShadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanOrigin;

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
    if (adjacentShadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanAdjacent;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());
  EXPECT_GT(oceanOrigin, 0u);
  EXPECT_GT(oceanAdjacent, 0u);
  EXPECT_TRUE(originShadow->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentShadow->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_FALSE(originShadow->matches(adjacentContext->baseTilesIdentity()));

  originShadow->discard();
  EXPECT_TRUE(adjacentShadow->active());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 1,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  adjacentShadow->discard();
  EXPECT_EQ(before.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentIslandSurfaceSectorShadowsMatchIndependentSectors) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto firstLayout = Access::island(*database);
  auto privateOrigin = Access::island(*database);
  auto privateAdjacent = Access::island(*database);
  auto world = planet(firstLayout);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task.sequence = 2;
  adjacentIdentity.task.sector = {1, 0};
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  selectors.sequence = 2;
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto before = ledger.snapshot();
  auto originShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originShadow.has_value());
  ASSERT_TRUE(adjacentShadow.has_value());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 2,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(originShadow->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentShadow->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_FALSE(originShadow->matches(adjacentContext->baseTilesIdentity()));

  originShadow->discard();
  EXPECT_TRUE(adjacentShadow->active());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 1,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  adjacentShadow->discard();
  EXPECT_EQ(before.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentNoiseCacheSectorShadowsMatchIndependentSectors) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto firstLayout = Access::procedural(*database);
  auto privateOrigin = Access::procedural(*database);
  auto privateAdjacent = Access::procedural(*database);
  auto world = planet(firstLayout);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task.sequence = 2;
  adjacentIdentity.task.sector = {1, 0};
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  selectors.sequence = 2;
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, selectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto before = ledger.snapshot();
  auto originShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentShadow = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originShadow.has_value());
  ASSERT_TRUE(adjacentShadow.has_value());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 2,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);
    if (originShadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);
  EXPECT_TRUE(originShadow->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentShadow->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_FALSE(originShadow->matches(adjacentContext->baseTilesIdentity()));

  originShadow->discard();
  EXPECT_TRUE(adjacentShadow->active());
  EXPECT_EQ(before.classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)] + 1,
      ledger.snapshot().classResources[size_t(WorldGenerationMemoryClass::BaseTilesArray)]);
  adjacentShadow->discard();
  EXPECT_EQ(before.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowPrivateNoiseCachesMatchCompositeBaseTiles) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto unusedLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  world->addCustomTerrainRegion(PolyF(RectF::withSize({4, 4}, {8, 8})));
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  EXPECT_EQ(1u, context->staticInputs().customTerrainRegionCount());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  auto comparison = compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity());
  EXPECT_TRUE(comparison.equal());
  EXPECT_EQ(1024u, comparison.comparedTiles);
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  auto warm = std::dynamic_pointer_cast<CacheSelector const>(privateLayout->getTerrainSelector(1));
  auto unused = std::dynamic_pointer_cast<CacheSelector const>(unusedLayout->getTerrainSelector(1));
  ASSERT_TRUE(warm);
  ASSERT_TRUE(unused);
  EXPECT_NE(warm.get(), unused.get());
  EXPECT_GT(warm->m_cache.currentSize(), 0u);
  EXPECT_EQ(0u, unused->m_cache.currentSize());
  warm->m_cache.clear();
  EXPECT_EQ(0u, unused->m_cache.currentSize());

  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(bits(0.75f), bits(context->configFloat("biomeTransitionThreshold", 0)));
}

TEST_F(WorldGenerationRealBlockInfoTest, ColdWarmAndRebuiltCachedTreesKeepSampleBits) {
  auto r = root(); auto database = r->terrainDatabase();
  auto warm = database->createSelectorType("cache", Access::treeConfig(), Access::parameters());
  auto cold = database->loadSelector(database->storeSelector(warm));
  auto cache = std::dynamic_pointer_cast<CacheSelector const>(warm);
  auto coldCache = std::dynamic_pointer_cast<CacheSelector const>(cold);
  ASSERT_TRUE(cache); ASSERT_TRUE(coldCache);
  for (int x = -4; x != 68; ++x) warm->get(x, 12);
  EXPECT_EQ(3u, cache->m_cache.currentSize()); EXPECT_EQ(0u, coldCache->m_cache.currentSize());
  for (int x = 67; x != -5; --x) EXPECT_EQ(bits(warm->get(x, 12)), bits(cold->get(x, 12)));
  auto retained = coldCache->m_cache.currentSize(); cache->m_cache.clear();
  EXPECT_EQ(retained, coldCache->m_cache.currentSize());
}

TEST_F(WorldGenerationRealBlockInfoTest, IslandColumnCachesArePrivateAndMatchUncachedColumnCalculation) {
  auto r = root(); auto database = r->terrainDatabase();
  Json config = JsonObject{{"islandElevation", 3}, {"islandTaperPoint", 0.5},
    {"islandHeight", Access::noiseConfig(2, 4)}, {"islandDepth", Access::noiseConfig(2, 4)}, {"islandDecision", Access::noiseConfig(0.5, 0.5)}};
  auto first = std::dynamic_pointer_cast<IslandSurfaceSelector const>(database->createSelectorType("islandSurface", config, Access::parameters()));
  auto second = std::dynamic_pointer_cast<IslandSurfaceSelector const>(database->loadSelector(database->storeSelector(first)));
  ASSERT_TRUE(first); ASSERT_TRUE(second); EXPECT_NE(first.get(), second.get());
  first->columnCache.setMaxSize(2); second->columnCache.setMaxSize(2);
  for (int x = -4; x != 68; ++x) {
    auto column = first->generateColumn(x);
    for (int y : {0, 12, 16, 20, 32}) {
      float expected = (column.topLevel - column.bottomLevel) / 2 - abs((column.topLevel + column.bottomLevel) / 2 - y);
      EXPECT_EQ(bits(expected), bits(first->get(x, y))); EXPECT_EQ(bits(expected), bits(second->get(x, y)));
    }
  }
  EXPECT_EQ(2u, first->columnCache.currentSize()); EXPECT_EQ(2u, second->columnCache.currentSize());
  first->columnCache.clear(); EXPECT_EQ(2u, second->columnCache.currentSize());
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowIslandSurfaceColumnsStayPrivateThroughComposite) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto unusedLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  auto comparison = compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity());
  EXPECT_TRUE(comparison.equal());
  EXPECT_EQ(1024u, comparison.comparedTiles);
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);

  auto privateIsland = std::dynamic_pointer_cast<IslandSurfaceSelector const>(
      privateLayout->getTerrainSelector(1));
  auto unusedIsland = std::dynamic_pointer_cast<IslandSurfaceSelector const>(
      unusedLayout->getTerrainSelector(1));
  ASSERT_TRUE(privateIsland);
  ASSERT_TRUE(unusedIsland);
  EXPECT_NE(privateIsland.get(), unusedIsland.get());
  privateIsland->columnCache.setMaxSize(2);
  unusedIsland->columnCache.setMaxSize(2);
  for (int x = 0; x != 32; ++x)
    privateIsland->get(x, 12);
  EXPECT_GT(privateIsland->columnCache.currentSize(), 0u);
  EXPECT_EQ(0u, unusedIsland->columnCache.currentSize());
  privateIsland->columnCache.clear();
  EXPECT_EQ(0u, unusedIsland->columnCache.currentSize());

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ThreePrivateNoiseTreesSampleAfterRootAndTemplateDestruction) {
  auto r = root(); auto database = r->terrainDatabase(); auto world = planet(Access::procedural(*database));
  auto inputs = world->captureBlockInfoStaticInputs(ledger, true);
  std::vector<decltype(fields(WorldTemplate::BlockInfo{}))> expected;
  for (int x = -4; x != 68; ++x) expected.push_back(fields(world->blockInfo(x, 12)));
  world.reset(); r.reset();
  std::array<std::future<decltype(expected)>, 3> results;
  for (auto& result : results) result = std::async(std::launch::async, [&inputs, database] {
    RealSource candidate{inputs, Access::procedural(*database)};
    decltype(expected) out;
    for (int x = -4; x != 68; ++x) out.push_back(fields(candidate.sample(x, 12)));
    return out;
  });
  for (auto& result : results) EXPECT_EQ(expected, result.get());
}

TEST_F(WorldGenerationRealBlockInfoTest, UninitializedBlendNoiseFailureDoesNotCachePartialBlockInfo) {
  auto r = root(); auto layout = Access::procedural(*r->terrainDatabase()); Access::emptyBlend(*layout);
  auto world = planet(layout);
  EXPECT_THROW(world->blockInfo(7, 4), PerlinException); EXPECT_EQ(0u, Access::cacheSize(*world));
  EXPECT_THROW(world->blockInfo(7, 4), PerlinException); EXPECT_EQ(0u, Access::cacheSize(*world));
}

TEST_F(WorldGenerationRealBlockInfoTest, BuildingNoiseTreePreservesGlobalRngAfterRootStops) {
  auto r = root(); auto database = r->terrainDatabase();
  r.reset(); // Join Root's maintenance thread, which independently adds entropy.
  Random::init(918); auto first = Random::randu64(), next = Random::randu64();
  Random::init(918); EXPECT_EQ(first, Random::randu64());
  auto layout = Access::procedural(*database);
  (void)layout;
  EXPECT_EQ(next, Random::randu64());
}

TEST_F(WorldGenerationRealBlockInfoTest, LocateGlobalRngConsumptionDuringTreeConstruction) {
  auto r = root(); auto database = r->terrainDatabase();
  r.reset();
  auto check = [&](char const* label, bool consumes, auto construct) {
    Random::init(918); auto expected = Random::randu64();
    Random::init(918); construct(); auto actual = Random::randu64();
    EXPECT_EQ(consumes, expected != actual) << label;
  };
  check("layout fixture", false, [&] { auto value = Access::layout(true, true); });
  check("empty layout", false, [&] { WorldLayout value; });
  check("empty region", false, [&] { WorldRegion value; });
  check("empty biome", false, [&] { Biome value; });
  check("selector parameters", false, [&] { auto value = Access::parameters(); });
  check("fixture selectors", false, [&] { Access::fixtureSelectorsOnly(); });
  check("fixture biomes", false, [&] { Access::fixtureBiomesOnly(); });
  check("fixture layers", false, [&] { Access::fixtureLayersOnly(); });
  auto params = Access::parameters();
  auto constant = Access::cached(JsonObject{{"type", "constant"}, {"value", -1}});
  auto tree = Access::treeConfig();
  auto noise = Access::noiseConfig();
  auto blockNoise = Access::blockNoiseConfig();
  check("cache constant", false, [&] { auto value = database->createSelectorType("cache", constant, params); });
  check("cache tree", false, [&] { auto value = database->createSelectorType("cache", tree, params); });
  check("blend noise", false, [&] { PerlinF value(noise, 177); });
  check("block noise", false, [&] { auto value = WorldLayout::BlockNoise::build(blockNoise, 181); });
}

TEST_F(WorldGenerationRealBlockInfoTest, DefaultTerrainParametersConsumeOneGlobalSeedBeforeOverride) {
  RandomSource reference(918);
  auto expectedSeed = reference.randu64(), expectedNext = reference.randu64();
  Random::init(918);
  TerrainSelectorParameters base;
  EXPECT_EQ(expectedSeed, base.seed);
  // The inherited default omits this field; initialize it before copying.
  base.baseHeight = 16;
  auto derived = base.withSeed(1234);
  EXPECT_EQ(1234u, derived.seed);
  EXPECT_EQ(expectedNext, Random::randu64());
}

TEST_F(WorldGenerationRealBlockInfoTest, RegionSnapshotsCreateEquivalentRealSelectors) {
  auto r = root(); auto database = r->terrainDatabase(); r.reset();
  auto tree = Access::treeConfig();
  auto params = Access::parameters(918, 16);
  for (uint64_t seed : {uint64_t(0), uint64_t(917), UINT64_MAX}) {
    auto legacy = params.withSeed(staticRandomU64(seed, "Terrain"));
    Random::init(918);
    auto snapshots = WorldGenerationRegionSelectorSnapshots::capture(64, 16, seed);
    auto actual = database->createSelectorType("cache", tree, snapshots.terrain.materialize());
    auto reference = database->createSelectorType("cache", tree, legacy);
    EXPECT_EQ(database->storeSelector(reference), database->storeSelector(actual));
    for (int x = -8; x != 72; x += 2) for (int y = 0; y != 32; y += 4)
      EXPECT_EQ(bits(reference->get(x, y)), bits(actual->get(x, y))) << seed << ':' << x << ',' << y;
  }
}

TEST_F(WorldGenerationRealBlockInfoTest, RegionSnapshotsPreserveCaveSelectorsAcrossEvictionAndRebuild) {
  auto r = root(); auto database = r->terrainDatabase(); r.reset();
  auto source = Access::selectorNoiseConfig("billow");
  auto config = Access::cached(source, 2);
  auto snapshots = WorldGenerationRegionSelectorSnapshots::capture(64, 16, 42);
  for (auto const& snapshot : {snapshots.foregroundCave, snapshots.backgroundCave}) {
    auto selector = database->createSelectorType("cache", config, snapshot.materialize());
    auto copy = database->loadSelector(database->storeSelector(selector));
    for (int x = -8; x != 40; ++x) {
      auto expected = bits(selector->get(x, 9));
      EXPECT_EQ(expected, bits(copy->get(x, 9)));
      EXPECT_EQ(expected, bits(selector->get(x, 9)));
    }
  }
}

TEST_F(WorldGenerationRealBlockInfoTest, RegionSnapshotFactoryErrorsPreserveLegacyRngDraw) {
  auto r = root(); auto database = r->terrainDatabase(); r.reset();
  RandomSource reference(918); reference.randu64(); auto expectedNext = reference.randu64();
  Random::init(918);
  auto snapshot = WorldGenerationRegionSelectorSnapshots::capture(64, 16, 42);
  EXPECT_THROW(database->createSelectorType("invalid", JsonObject{}, snapshot.terrain.materialize()), TerrainException);
  EXPECT_EQ(expectedNext, Random::randu64());
  auto valid = database->createSelectorType("constant", JsonObject{{"value", 1}}, snapshot.terrain.materialize());
  EXPECT_EQ(bits(1.0f), bits(valid->get(0, 0)));
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderUsesNamedSelectorsAndExpectedParameters) {
  writeRegionAssets();
  auto r = root();
  WorldLayout layout;
  auto region = Access::buildRealRegion(layout, 42);
  auto terrain = layout.getTerrainSelector(region.terrainSelectorIndex);
  auto fg = layout.getTerrainSelector(region.foregroundCaveSelectorIndex);
  auto bg = layout.getTerrainSelector(region.backgroundCaveSelectorIndex);
  EXPECT_EQ(staticRandomU64(uint64_t(42), "Terrain"), terrain->parameters.seed);
  EXPECT_EQ(staticRandomU64(uint64_t(42), "ForegroundCaveSeed"), fg->parameters.seed);
  EXPECT_EQ(staticRandomU64(uint64_t(42), "BackgroundCave"), bg->parameters.seed);
  EXPECT_EQ(64u, terrain->parameters.worldWidth); EXPECT_FLOAT_EQ(16, terrain->parameters.baseHeight);
  EXPECT_EQ(bits(12.0f), bits(terrain->get(8, 4))); EXPECT_EQ(bits(-1.0f), bits(fg->get(8, 4)));
  EXPECT_EQ(bits(-1.0f), bits(bg->get(8, 4)));
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderLoadsBiomeAndSubBlockSelector) {
  writeRegionAssets(); auto r = root(); WorldLayout layout;
  auto region = Access::buildRealRegion(layout, 42, true);
  ASSERT_NE(NullBiomeIndex, region.blockBiomeIndex);
  EXPECT_EQ(region.blockBiomeIndex, region.environmentBiomeIndex);
  auto biome = layout.getBiome(region.blockBiomeIndex);
  EXPECT_EQ(21, biome->mainBlock);
  ASSERT_EQ(1u, biome->subBlocks.size()); EXPECT_EQ(22, biome->subBlocks[0]);
  ASSERT_EQ(1u, region.subBlockSelectorIndexes.size());
  auto selector = layout.getTerrainSelector(region.subBlockSelectorIndexes[0]);
  EXPECT_EQ(staticRandomU64(uint64_t(42), size_t(0), "subBlocks"), selector->parameters.seed);
  EXPECT_EQ(bits(-1.0f), bits(selector->get(8, 4)));
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderProducesEquivalentCompleteBaseTiles) {
  writeRegionAssets(); auto r = root();
  auto world = planet(Access::realRegionLayout(42));
  auto privateLayout = Access::realRegionLayout(42);
  grid(*world, privateLayout);
  sector(*world, Access::realRegionLayout(42), EmptyLiquidId, false);
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderPreservesPartialRegistrationOnMissingSelector) {
  writeRegionAssets(); auto r = root(); WorldLayout layout;
  EXPECT_THROW(Access::buildRealRegion(layout, 42, false, true), TerrainException);
  EXPECT_EQ(1u, Access::selectorCount(layout));
  auto first = layout.getTerrainSelector(1);
  EXPECT_EQ(String("flatSurface"), first->type);
  EXPECT_EQ(bits(12.0f), bits(first->get(8, 4)));
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderPreservesOceanMetadataAndBaseTiles) {
  writeRegionAssets(); auto r = root(); WorldLayout layout;
  auto region = Access::buildRealRegion(layout, 42, true, false, true);
  EXPECT_EQ(3, region.regionLiquids.oceanLiquid); EXPECT_EQ(24, region.regionLiquids.oceanLiquidLevel);
  EXPECT_FALSE(region.regionLiquids.encloseLiquids); EXPECT_FALSE(region.regionLiquids.fillMicrodungeons);
  auto world = planet(Access::realRegionLayout(42, true));
  sector(*world, Access::realRegionLayout(42, true), 3, true, 0);
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderRecoversAfterMissingSelectorWithoutDiscardingPriorWrites) {
  writeRegionAssets(); auto r = root(); WorldLayout layout;
  EXPECT_THROW(Access::buildRealRegion(layout, 42, false, true), TerrainException);
  ASSERT_EQ(1u, Access::selectorCount(layout));
  auto region = Access::buildRealRegion(layout, 42);
  EXPECT_EQ(4u, Access::selectorCount(layout));
  EXPECT_EQ(2u, region.terrainSelectorIndex);
  EXPECT_EQ(bits(12.0f), bits(layout.getTerrainSelector(region.terrainSelectorIndex)->get(8, 4)));
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderAppliesTerrainAssetPatch) {
  writeRegionAssets();
  source.write("flat.terrain.patch", "[{\"op\":\"add\",\"path\":\"/adjustment\",\"value\":4}]");
  auto r = root(); WorldLayout layout;
  auto region = Access::buildRealRegion(layout, 42);
  EXPECT_EQ(bits(16.0f), bits(layout.getTerrainSelector(region.terrainSelectorIndex)->get(8, 4)));
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderUsesCachedTerrainSelector) {
  writeRegionAssets();
  source.write("flat.terrain", "{\"name\":\"fixture-flat\",\"type\":\"cache\",\"lruCacheSize\":2,\"source\":{\"type\":\"flatSurface\"}}");
  auto r = root(); WorldLayout layout;
  auto region = Access::buildRealRegion(layout, 42);
  auto cached = std::dynamic_pointer_cast<CacheSelector const>(layout.getTerrainSelector(region.terrainSelectorIndex));
  ASSERT_TRUE(cached); EXPECT_EQ(0u, cached->m_cache.currentSize());
  EXPECT_EQ(bits(12.0f), bits(cached->get(8, 4))); EXPECT_EQ(bits(12.0f), bits(cached->get(8, 4)));
  EXPECT_EQ(1u, cached->m_cache.currentSize());
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderSeedsRemainStableAcrossSeparateLayouts) {
  writeRegionAssets(); auto r = root();
  for (uint64_t seed : {uint64_t(0), uint64_t(1), uint64_t(42), UINT64_MAX}) {
    WorldLayout first, second;
    auto a = Access::buildRealRegion(first, seed, true);
    auto b = Access::buildRealRegion(second, seed, true);
    auto sa = first.getTerrainSelector(a.terrainSelectorIndex);
    auto sb = second.getTerrainSelector(b.terrainSelectorIndex);
    EXPECT_NE(sa.get(), sb.get()); EXPECT_EQ(sa->parameters.toJson(), sb->parameters.toJson());
    EXPECT_EQ(staticRandomU64(seed, "Terrain"), sa->parameters.seed);
    for (int y = 0; y != 32; ++y) EXPECT_EQ(bits(sa->get(8, y)), bits(sb->get(8, y)));
  }
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionInputsRemainUsableAfterTemplateAndRootDestruction) {
  writeRegionAssets(); auto r = root(); auto world = planet(Access::realRegionLayout(42));
  auto inputs = world->captureBlockInfoStaticInputs(ledger, true);
  std::vector<decltype(fields(WorldTemplate::BlockInfo{}))> expected;
  for (int y = 0; y != 32; ++y) expected.push_back(fields(world->blockInfo(8, y)));
  auto privateLayout = Access::realRegionLayout(42);
  world.reset(); r.reset();
  RealSource candidate{inputs, privateLayout};
  for (int y = 0; y != 32; ++y) EXPECT_EQ(expected[y], fields(candidate.sample(8, y)));
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialBuilderWithMinimalAssetsProducesStableBaseTiles) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  grid(*world, second);
  sector(*world, second, EmptyLiquidId, false);
}

TEST_F(WorldGenerationRealBlockInfoTest, CompositeContextStaticInputsMatchTerrestrialBaseTiles) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  world->addCustomTerrainRegion(PolyF(RectF::withSize({2, 2}, {6, 6})));
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  EXPECT_TRUE(context->matches(selectors, baseTiles));
  EXPECT_EQ(1u, context->staticInputs().customTerrainRegionCount());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  auto actual = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y)); initialize((*actual)(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile((*actual)(x, y), tileInput(captured, y), resolver);
  }
  auto comparison = compareWorldGenerationBaseTiles(*expected, *actual, context->baseTilesIdentity());
  EXPECT_TRUE(comparison.equal());
  EXPECT_EQ(1024u, comparison.comparedTiles);

  world.reset();
  EXPECT_EQ(bits(0.75f), bits(context->configFloat("biomeTransitionThreshold", 0)));
  EXPECT_GT(context->customTerrainWeighting(4, 4).second, 0);
}

TEST_F(WorldGenerationRealBlockInfoTest, NoiseCacheShadowTaskHandoffRetiresStale) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);

  WorkerPool pool("Noise cache sector shadow handoff", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  auto owner = context->baseTilesIdentity();
  ++owner.tileRevision;
  auto const& result = promise.get();
  EXPECT_FALSE(result->matches(owner));
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, NoiseCacheShadowTaskInvalidateDiscardsFilled) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);

  WorkerPool pool("Noise cache sector shadow invalidate", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, AbandonedPreparationDiscardsFilledNoiseCacheShadow) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  std::unique_ptr<ServerTileSectorArray::Array> expected;
  size_t beforeResources = 0;
  {
    WorldGenerationTaskPreparation preparation(tasks, {0, 0}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());

    WorldGenerationSelectorContextIdentity selectors;
    selectors.worldEpoch = 1;
    selectors.sequence = preparation.task()->identity.sequence;
    selectors.templateRevision = revision;
    selectors.worldWidth = 64;
    selectors.baseHeight = 16;
    selectors.regionSeed = 42;

    WorldGenerationBaseTilesIdentity baseTiles;
    baseTiles.task = preparation.task()->identity;
    baseTiles.tileRevision = 1;
    baseTiles.templateRevision = revision;
    baseTiles.worldSize = {64, 64};
    baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

    Random::init(918);
    auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
    ASSERT_TRUE(context.has_value());
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
    ASSERT_TRUE(shadow.has_value());
    beforeResources = ledger.snapshot().resources;

    RealSource candidate{context->staticInputs(), privateLayout};
    auto materials = Root::singleton().materialDatabase();
    WorldGenerationLookupResolver resolver{*world, *materials};
    expected = std::make_unique<ServerTileSectorArray::Array>();
    size_t solid = 0, empty = 0;
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
      EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
      initialize((*expected)(x, y));
      initialize(shadow->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
      applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
      if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
        ++empty;
      else
        ++solid;
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
    EXPECT_GT(solid, 0u);
    EXPECT_GT(empty, 0u);
    EXPECT_EQ(1u, tasks.size());
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(1u, ledger.snapshot().resources);
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), shadow->identity()).equal());
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
  EXPECT_GT(beforeResources, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, ProducerFailureDiscardsFilledNoiseCacheShadow) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);

  WorkerPool pool("Noise cache sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled noise-cache sector shadow failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
  EXPECT_EQ(context->staticInputs().templateRevision(), revision);
}

TEST_F(WorldGenerationRealBlockInfoTest, OceanShadowTaskHandoffRetiresStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);

  WorkerPool pool("Ocean sector shadow handoff", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  auto owner = context->baseTilesIdentity();
  ++owner.tileRevision;
  auto const& result = promise.get();
  EXPECT_FALSE(result->matches(owner));
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, OceanShadowTaskInvalidateDiscardsFilled) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);

  WorkerPool pool("Ocean sector shadow invalidate", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, AbandonedPreparationDiscardsFilledOceanShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  std::unique_ptr<ServerTileSectorArray::Array> expected;
  size_t beforeResources = 0;
  size_t oceanTiles = 0;
  {
    WorldGenerationTaskPreparation preparation(tasks, {0, 0}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());

    WorldGenerationSelectorContextIdentity selectors;
    selectors.worldEpoch = 1;
    selectors.sequence = preparation.task()->identity.sequence;
    selectors.templateRevision = revision;
    selectors.worldWidth = 64;
    selectors.baseHeight = 16;
    selectors.regionSeed = 42;

    WorldGenerationBaseTilesIdentity baseTiles;
    baseTiles.task = preparation.task()->identity;
    baseTiles.tileRevision = 1;
    baseTiles.templateRevision = revision;
    baseTiles.worldSize = {64, 64};
    baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

    Random::init(918);
    auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
    ASSERT_TRUE(context.has_value());
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
    ASSERT_TRUE(shadow.has_value());
    beforeResources = ledger.snapshot().resources;

    RealSource candidate{context->staticInputs(), second};
    auto materials = Root::singleton().materialDatabase();
    WorldGenerationLookupResolver resolver{*world, *materials};
    expected = std::make_unique<ServerTileSectorArray::Array>();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
      EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
      initialize((*expected)(x, y));
      initialize(shadow->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
      applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
      if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
        ++oceanTiles;
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
    EXPECT_GT(oceanTiles, 0u);
    EXPECT_EQ(1u, tasks.size());
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(1u, ledger.snapshot().resources);
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), shadow->identity()).equal());
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
  EXPECT_GT(beforeResources, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, ProducerFailureDiscardsFilledOceanShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);

  WorkerPool pool("Ocean sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled ocean sector shadow failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
  EXPECT_EQ(context->staticInputs().templateRevision(), revision);
}

TEST_F(WorldGenerationRealBlockInfoTest, IslandSurfaceShadowTaskHandoffRetiresStale) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("IslandSurface sector shadow handoff", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  auto owner = context->baseTilesIdentity();
  ++owner.tileRevision;
  auto const& result = promise.get();
  EXPECT_FALSE(result->matches(owner));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, IslandSurfaceShadowTaskInvalidateDiscardsFilled) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("IslandSurface sector shadow invalidate", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, AbandonedPreparationDiscardsFilledIslandSurfaceShadow) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  std::unique_ptr<ServerTileSectorArray::Array> expected;
  size_t beforeResources = 0;
  {
    WorldGenerationTaskPreparation preparation(tasks, {0, 0}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());

    WorldGenerationSelectorContextIdentity selectors;
    selectors.worldEpoch = 1;
    selectors.sequence = preparation.task()->identity.sequence;
    selectors.templateRevision = revision;
    selectors.worldWidth = 64;
    selectors.baseHeight = 16;
    selectors.regionSeed = 42;

    WorldGenerationBaseTilesIdentity baseTiles;
    baseTiles.task = preparation.task()->identity;
    baseTiles.tileRevision = 1;
    baseTiles.templateRevision = revision;
    baseTiles.worldSize = {64, 64};
    baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

    Random::init(918);
    auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
    ASSERT_TRUE(context.has_value());
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
    ASSERT_TRUE(shadow.has_value());
    beforeResources = ledger.snapshot().resources;

    RealSource candidate{context->staticInputs(), privateLayout};
    auto materials = Root::singleton().materialDatabase();
    WorldGenerationLookupResolver resolver{*world, *materials};
    expected = std::make_unique<ServerTileSectorArray::Array>();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
      EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
      initialize((*expected)(x, y));
      initialize(shadow->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
      applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
    EXPECT_EQ(1u, tasks.size());
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(1u, ledger.snapshot().resources);
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), shadow->identity()).equal());
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
  EXPECT_GT(beforeResources, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, ProducerFailureDiscardsFilledIslandSurfaceShadow) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("IslandSurface sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled IslandSurface sector shadow failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
  EXPECT_EQ(context->staticInputs().templateRevision(), revision);
}

TEST_F(WorldGenerationRealBlockInfoTest, TaskInvalidateDiscardsFilledTerrestrialShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Terrestrial sector shadow invalidate", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, ProducerFailureDiscardsFilledTerrestrialShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Terrestrial sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled terrestrial sector shadow failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
  EXPECT_EQ(context->staticInputs().templateRevision(), revision);
}

TEST_F(WorldGenerationRealBlockInfoTest, AbandonedPreparationDiscardsFilledTerrestrialShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  std::unique_ptr<ServerTileSectorArray::Array> expected;
  size_t beforeResources = 0;
  {
    WorldGenerationTaskPreparation preparation(tasks, {0, 0}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());

    WorldGenerationSelectorContextIdentity selectors;
    selectors.worldEpoch = 1;
    selectors.sequence = preparation.task()->identity.sequence;
    selectors.templateRevision = revision;
    selectors.worldWidth = 64;
    selectors.baseHeight = 16;
    selectors.regionSeed = 42;

    WorldGenerationBaseTilesIdentity baseTiles;
    baseTiles.task = preparation.task()->identity;
    baseTiles.tileRevision = 1;
    baseTiles.templateRevision = revision;
    baseTiles.worldSize = {64, 64};
    baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

    Random::init(918);
    auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
    ASSERT_TRUE(context.has_value());
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
    ASSERT_TRUE(shadow.has_value());
    beforeResources = ledger.snapshot().resources;

    RealSource candidate{context->staticInputs(), second};
    auto materials = Root::singleton().materialDatabase();
    WorldGenerationLookupResolver resolver{*world, *materials};
    expected = std::make_unique<ServerTileSectorArray::Array>();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
      EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
      initialize((*expected)(x, y));
      initialize(shadow->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
      applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
    EXPECT_EQ(1u, tasks.size());
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  // Composite left the scope with the preparation; only the shadow remains.
  EXPECT_EQ(1u, ledger.snapshot().resources);
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), shadow->identity()).equal());
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
  EXPECT_GT(beforeResources, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowSurvivesLoadModsWithReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, true);
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);
  EXPECT_NE(after.assets(), sources.assets());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, OceanSectorShadowSurvivesLoadModsWithReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);

  r->loadMods(StringList{mods.path()}, true);
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);
  EXPECT_NE(after.assets(), sources.assets());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, IslandSurfaceSectorShadowSurvivesLoadModsWithReloadUntilOwnerDiscards) {
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, true);
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);
  EXPECT_NE(after.assets(), sources.assets());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, NoiseCacheSectorShadowSurvivesLoadModsWithReloadUntilOwnerDiscards) {
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);

  r->loadMods(StringList{mods.path()}, true);
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);
  EXPECT_NE(after.assets(), sources.assets());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, AdjacentSectorShadowSurvivesLoadModsWithReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 2;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 2, {1, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, true);
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);
  EXPECT_NE(after.assets(), sources.assets());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowSurvivesLoadModsUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, false);
  EXPECT_FALSE(sources.valid());
  auto deferred = r->worldGenerationLookupSources();
  ASSERT_TRUE(deferred.valid());
  auto deferredScope = deferred.scope(1, revision);
  ASSERT_TRUE(deferredScope.has_value());
  EXPECT_NE(deferredScope->sourceEpoch, sourcesScope->sourceEpoch);
  EXPECT_EQ(deferred.assets(), sources.assets());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);

  r->reload();
  auto applied = r->worldGenerationLookupSources();
  ASSERT_TRUE(applied.valid());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));
}

TEST_F(WorldGenerationRealBlockInfoTest, OceanSectorShadowSurvivesLoadModsUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);

  r->loadMods(StringList{mods.path()}, false);
  EXPECT_FALSE(sources.valid());
  auto deferred = r->worldGenerationLookupSources();
  ASSERT_TRUE(deferred.valid());
  auto deferredScope = deferred.scope(1, revision);
  ASSERT_TRUE(deferredScope.has_value());
  EXPECT_NE(deferredScope->sourceEpoch, sourcesScope->sourceEpoch);
  EXPECT_EQ(deferred.assets(), sources.assets());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);

  r->reload();
  auto applied = r->worldGenerationLookupSources();
  ASSERT_TRUE(applied.valid());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));
}

TEST_F(WorldGenerationRealBlockInfoTest, IslandSurfaceSectorShadowSurvivesLoadModsUntilOwnerDiscards) {
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, false);
  EXPECT_FALSE(sources.valid());
  auto deferred = r->worldGenerationLookupSources();
  ASSERT_TRUE(deferred.valid());
  auto deferredScope = deferred.scope(1, revision);
  ASSERT_TRUE(deferredScope.has_value());
  EXPECT_NE(deferredScope->sourceEpoch, sourcesScope->sourceEpoch);
  EXPECT_EQ(deferred.assets(), sources.assets());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);

  r->reload();
  auto applied = r->worldGenerationLookupSources();
  ASSERT_TRUE(applied.valid());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowSurvivesAssetHotReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  source.write("world_template.config", config.set("biomeTransitionThreshold", 0.5).repr());
  r->hotReload();
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);

  // Product identity is not an asset lease: matches still holds until the
  // owner discards. Lookup sources must be revalidated separately before any
  // future publish path.
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, OceanSectorShadowSurvivesAssetHotReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  source.write("world_template.config", config.set("biomeTransitionThreshold", 0.5).repr());
  r->hotReload();
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, IslandSurfaceSectorShadowSurvivesAssetHotReloadUntilOwnerDiscards) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  source.write("world_template.config", config.set("biomeTransitionThreshold", 0.5).repr());
  r->hotReload();
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, NoiseCacheSectorShadowSurvivesAssetHotReloadUntilOwnerDiscards) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  source.write("world_template.config", config.set("biomeTransitionThreshold", 0.5).repr());
  r->hotReload();
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, NoiseCacheSectorShadowSurvivesLoadModsUntilOwnerDiscards) {
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);

  r->loadMods(StringList{mods.path()}, false);
  EXPECT_FALSE(sources.valid());
  auto deferred = r->worldGenerationLookupSources();
  ASSERT_TRUE(deferred.valid());
  auto deferredScope = deferred.scope(1, revision);
  ASSERT_TRUE(deferredScope.has_value());
  EXPECT_NE(deferredScope->sourceEpoch, sourcesScope->sourceEpoch);
  EXPECT_EQ(deferred.assets(), sources.assets());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);

  r->reload();
  auto applied = r->worldGenerationLookupSources();
  ASSERT_TRUE(applied.valid());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentSectorShadowTaskHandoffsFillIndependentTerrestrialSectors) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto live = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateOrigin = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateAdjacent = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(live);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 2,
      WorldGenerationSectorShadow::retainedBytes() * 2);
  auto originTask = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  auto adjacentTask = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(originTask);
  ASSERT_TRUE(adjacentTask);

  WorldGenerationSelectorContextIdentity originSelectors;
  originSelectors.worldEpoch = 1;
  originSelectors.sequence = originTask->identity.sequence;
  originSelectors.templateRevision = revision;
  originSelectors.worldWidth = 64;
  originSelectors.baseHeight = 16;
  originSelectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = originTask->identity;
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationSelectorContextIdentity adjacentSelectors = originSelectors;
  adjacentSelectors.sequence = adjacentTask->identity.sequence;
  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task = adjacentTask->identity;
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, originSelectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  Random::init(918);
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, adjacentSelectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto originAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originAdmitted.has_value());
  ASSERT_TRUE(adjacentAdmitted.has_value());
  auto originShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*originAdmitted));
  auto adjacentShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*adjacentAdmitted));

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());

  WorkerPool pool("Concurrent terrestrial sector shadow handoffs", 2);
  auto before = ledger.snapshot();
  auto originPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [originTask, originShadow] {
        EXPECT_TRUE(originTask->start());
        EXPECT_TRUE(originTask->ready());
        return originShadow;
      });
  auto adjacentPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [adjacentTask, adjacentShadow] {
        EXPECT_TRUE(adjacentTask->start());
        EXPECT_TRUE(adjacentTask->ready());
        return adjacentShadow;
      });
  auto const& originResult = originPromise.get();
  auto const& adjacentResult = adjacentPromise.get();
  EXPECT_TRUE(originResult->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentResult->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_TRUE(tasks.retire(originTask, WorldGenerationTaskOutcome::Cancelled));
  originResult->discard();
  EXPECT_TRUE(adjacentResult->active());
  EXPECT_TRUE(tasks.retire(adjacentTask, WorldGenerationTaskOutcome::Stale));
  adjacentResult->discard();
  pool.finish();
  EXPECT_EQ(before.resources - 2, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentOceanSectorShadowTaskHandoffsFillIndependentSectors) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto live = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateOrigin = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateAdjacent = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(live);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 2,
      WorldGenerationSectorShadow::retainedBytes() * 2);
  auto originTask = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  auto adjacentTask = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(originTask);
  ASSERT_TRUE(adjacentTask);

  WorldGenerationSelectorContextIdentity originSelectors;
  originSelectors.worldEpoch = 1;
  originSelectors.sequence = originTask->identity.sequence;
  originSelectors.templateRevision = revision;
  originSelectors.worldWidth = 64;
  originSelectors.baseHeight = 16;
  originSelectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = originTask->identity;
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationSelectorContextIdentity adjacentSelectors = originSelectors;
  adjacentSelectors.sequence = adjacentTask->identity.sequence;
  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task = adjacentTask->identity;
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, originSelectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  Random::init(918);
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, adjacentSelectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto originAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originAdmitted.has_value());
  ASSERT_TRUE(adjacentAdmitted.has_value());
  auto originShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*originAdmitted));
  auto adjacentShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*adjacentAdmitted));

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanOrigin = 0, oceanAdjacent = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);
    if (originShadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanOrigin;

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
    if (adjacentShadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanAdjacent;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());
  EXPECT_GT(oceanOrigin, 0u);
  EXPECT_GT(oceanAdjacent, 0u);

  WorkerPool pool("Concurrent ocean sector shadow handoffs", 2);
  auto before = ledger.snapshot();
  auto originPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [originTask, originShadow] {
        EXPECT_TRUE(originTask->start());
        EXPECT_TRUE(originTask->ready());
        return originShadow;
      });
  auto adjacentPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [adjacentTask, adjacentShadow] {
        EXPECT_TRUE(adjacentTask->start());
        EXPECT_TRUE(adjacentTask->ready());
        return adjacentShadow;
      });
  auto const& originResult = originPromise.get();
  auto const& adjacentResult = adjacentPromise.get();
  EXPECT_TRUE(originResult->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentResult->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_TRUE(tasks.retire(originTask, WorldGenerationTaskOutcome::Cancelled));
  originResult->discard();
  EXPECT_TRUE(adjacentResult->active());
  EXPECT_TRUE(tasks.retire(adjacentTask, WorldGenerationTaskOutcome::Stale));
  adjacentResult->discard();
  pool.finish();
  EXPECT_EQ(before.resources - 2, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentNoiseCacheSectorShadowTaskHandoffsFillIndependentSectors) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto live = Access::procedural(*database);
  auto privateOrigin = Access::procedural(*database);
  auto privateAdjacent = Access::procedural(*database);
  auto world = planet(live);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 2,
      WorldGenerationSectorShadow::retainedBytes() * 2);
  auto originTask = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  auto adjacentTask = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(originTask);
  ASSERT_TRUE(adjacentTask);

  WorldGenerationSelectorContextIdentity originSelectors;
  originSelectors.worldEpoch = 1;
  originSelectors.sequence = originTask->identity.sequence;
  originSelectors.templateRevision = revision;
  originSelectors.worldWidth = 64;
  originSelectors.baseHeight = 16;
  originSelectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = originTask->identity;
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationSelectorContextIdentity adjacentSelectors = originSelectors;
  adjacentSelectors.sequence = adjacentTask->identity.sequence;
  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task = adjacentTask->identity;
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, originSelectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  Random::init(918);
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, adjacentSelectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto originAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originAdmitted.has_value());
  ASSERT_TRUE(adjacentAdmitted.has_value());
  auto originShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*originAdmitted));
  auto adjacentShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*adjacentAdmitted));

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);
    if (originShadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);

  WorkerPool pool("Concurrent noise-cache sector shadow handoffs", 2);
  auto before = ledger.snapshot();
  auto originPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [originTask, originShadow] {
        EXPECT_TRUE(originTask->start());
        EXPECT_TRUE(originTask->ready());
        return originShadow;
      });
  auto adjacentPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [adjacentTask, adjacentShadow] {
        EXPECT_TRUE(adjacentTask->start());
        EXPECT_TRUE(adjacentTask->ready());
        return adjacentShadow;
      });
  auto const& originResult = originPromise.get();
  auto const& adjacentResult = adjacentPromise.get();
  EXPECT_TRUE(originResult->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentResult->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_TRUE(tasks.retire(originTask, WorldGenerationTaskOutcome::Cancelled));
  originResult->discard();
  EXPECT_TRUE(adjacentResult->active());
  EXPECT_TRUE(tasks.retire(adjacentTask, WorldGenerationTaskOutcome::Stale));
  adjacentResult->discard();
  pool.finish();
  EXPECT_EQ(before.resources - 2, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentIslandSurfaceSectorShadowTaskHandoffsFillIndependentSectors) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto live = Access::island(*database);
  auto privateOrigin = Access::island(*database);
  auto privateAdjacent = Access::island(*database);
  auto world = planet(live);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 2,
      WorldGenerationSectorShadow::retainedBytes() * 2);
  auto originTask = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  auto adjacentTask = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(originTask);
  ASSERT_TRUE(adjacentTask);

  WorldGenerationSelectorContextIdentity originSelectors;
  originSelectors.worldEpoch = 1;
  originSelectors.sequence = originTask->identity.sequence;
  originSelectors.templateRevision = revision;
  originSelectors.worldWidth = 64;
  originSelectors.baseHeight = 16;
  originSelectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = originTask->identity;
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationSelectorContextIdentity adjacentSelectors = originSelectors;
  adjacentSelectors.sequence = adjacentTask->identity.sequence;
  WorldGenerationBaseTilesIdentity adjacentIdentity = originIdentity;
  adjacentIdentity.task = adjacentTask->identity;
  adjacentIdentity.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, originSelectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  Random::init(918);
  auto adjacentContext = WorldGenerationCompositeContext::tryCapture(ledger, adjacentSelectors, adjacentIdentity, *world);
  ASSERT_TRUE(adjacentContext.has_value());

  auto originAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto adjacentAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *adjacentContext);
  ASSERT_TRUE(originAdmitted.has_value());
  ASSERT_TRUE(adjacentAdmitted.has_value());
  auto originShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*originAdmitted));
  auto adjacentShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*adjacentAdmitted));

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource adjacentCandidate{adjacentContext->staticInputs(), privateAdjacent};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedAdjacent = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);

    int wx = x + int(WorldSectorSize);
    auto an = world->blockInfo(wx, y), ac = adjacentCandidate.sample(wx, y);
    EXPECT_EQ(fields(an), fields(ac)) << wx << ',' << y;
    initialize((*expectedAdjacent)(x, y));
    initialize(adjacentShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedAdjacent)(x, y), tileInput(an, y), resolver);
    applyWorldGenerationBaseTile(adjacentShadow->tiles()(x, y), tileInput(ac, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedAdjacent, adjacentShadow->tiles(),
      adjacentContext->baseTilesIdentity()).equal());

  WorkerPool pool("Concurrent IslandSurface sector shadow handoffs", 2);
  auto before = ledger.snapshot();
  auto originPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [originTask, originShadow] {
        EXPECT_TRUE(originTask->start());
        EXPECT_TRUE(originTask->ready());
        return originShadow;
      });
  auto adjacentPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [adjacentTask, adjacentShadow] {
        EXPECT_TRUE(adjacentTask->start());
        EXPECT_TRUE(adjacentTask->ready());
        return adjacentShadow;
      });
  auto const& originResult = originPromise.get();
  auto const& adjacentResult = adjacentPromise.get();
  EXPECT_TRUE(originResult->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(adjacentResult->matches(adjacentContext->baseTilesIdentity()));
  EXPECT_TRUE(tasks.retire(originTask, WorldGenerationTaskOutcome::Cancelled));
  originResult->discard();
  EXPECT_TRUE(adjacentResult->active());
  EXPECT_TRUE(tasks.retire(adjacentTask, WorldGenerationTaskOutcome::Stale));
  adjacentResult->discard();
  pool.finish();
  EXPECT_EQ(before.resources - 2, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowTaskHandoffFillsTerrestrialThenRetiresStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Sector shadow terrestrial handoff", 1);
  auto before = ledger.snapshot();
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  auto owner = context->baseTilesIdentity();
  ++owner.tileRevision;
  auto const& result = promise.get();
  EXPECT_FALSE(result->matches(owner));
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
  pool.finish();
  EXPECT_EQ(before.resources, ledger.snapshot().resources);
  result->discard();
  EXPECT_EQ(before.resources - 1, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowDiscardsWhenTemplateRevisionGoesStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  world->addCustomTerrainRegion(PolyF(RectF::withSize({8, 8}, {4, 4})));
  EXPECT_NE(revision, world->generationRevision());
  auto liveExpectation = context->baseTilesIdentity();
  liveExpectation.templateRevision = world->generationRevision();
  EXPECT_FALSE(shadow->matches(liveExpectation));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  // Captured static inputs stay at the pre-bump snapshot; live world moved on.
  EXPECT_EQ(0u, context->staticInputs().customTerrainRegionCount());
  EXPECT_EQ(revision, context->baseTilesIdentity().templateRevision);
}

TEST_F(WorldGenerationRealBlockInfoTest, OceanSectorShadowDiscardsWhenTemplateRevisionGoesStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(oceanTiles, 0u);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  world->addCustomTerrainRegion(PolyF(RectF::withSize({8, 8}, {4, 4})));
  EXPECT_NE(revision, world->generationRevision());
  auto liveExpectation = context->baseTilesIdentity();
  liveExpectation.templateRevision = world->generationRevision();
  EXPECT_FALSE(shadow->matches(liveExpectation));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(0u, context->staticInputs().customTerrainRegionCount());
  EXPECT_EQ(revision, context->baseTilesIdentity().templateRevision);
}

TEST_F(WorldGenerationRealBlockInfoTest, IslandSurfaceSectorShadowDiscardsWhenTemplateRevisionGoesStale) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::island(*database);
  auto privateLayout = Access::island(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  world->addCustomTerrainRegion(PolyF(RectF::withSize({8, 8}, {4, 4})));
  EXPECT_NE(revision, world->generationRevision());
  auto liveExpectation = context->baseTilesIdentity();
  liveExpectation.templateRevision = world->generationRevision();
  EXPECT_FALSE(shadow->matches(liveExpectation));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(0u, context->staticInputs().customTerrainRegionCount());
  EXPECT_EQ(revision, context->baseTilesIdentity().templateRevision);
}

TEST_F(WorldGenerationRealBlockInfoTest, NoiseCacheSectorShadowDiscardsWhenTemplateRevisionGoesStale) {
  auto r = root();
  auto database = r->terrainDatabase();
  auto liveLayout = Access::procedural(*database);
  auto privateLayout = Access::procedural(*database);
  auto world = planet(liveLayout);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), privateLayout};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t solid = 0, empty = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).foreground == EmptyMaterialId)
      ++empty;
    else
      ++solid;
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_GT(solid, 0u);
  EXPECT_GT(empty, 0u);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  world->addCustomTerrainRegion(PolyF(RectF::withSize({8, 8}, {4, 4})));
  EXPECT_NE(revision, world->generationRevision());
  auto liveExpectation = context->baseTilesIdentity();
  liveExpectation.templateRevision = world->generationRevision();
  EXPECT_FALSE(shadow->matches(liveExpectation));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(0u, context->staticInputs().customTerrainRegionCount());
  EXPECT_EQ(revision, context->baseTilesIdentity().templateRevision);
}

TEST_F(WorldGenerationRealBlockInfoTest, AdjacentSectorShadowDiscardsWhenTemplateRevisionGoesStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 2;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 2, {1, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  world->addCustomTerrainRegion(PolyF(RectF::withSize({8, 8}, {4, 4})));
  EXPECT_NE(revision, world->generationRevision());
  auto liveExpectation = context->baseTilesIdentity();
  liveExpectation.templateRevision = world->generationRevision();
  EXPECT_FALSE(shadow->matches(liveExpectation));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(0u, context->staticInputs().customTerrainRegionCount());
  EXPECT_EQ(revision, context->baseTilesIdentity().templateRevision);
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowProducesPrivateTerrestrialBaseTilesThenDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  world->addCustomTerrainRegion(PolyF(RectF::withSize({2, 2}, {6, 6})));
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_EQ(beforeShadow.reservedBytes + WorldGenerationSectorShadow::retainedBytes(),
      ledger.snapshot().reservedBytes);

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  auto comparison = compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity());
  EXPECT_TRUE(comparison.equal());
  EXPECT_EQ(1024u, comparison.comparedTiles);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  auto stale = context->baseTilesIdentity();
  ++stale.tileRevision;
  EXPECT_FALSE(shadow->matches(stale));
  EXPECT_TRUE(shadow->active());

  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(bits(0.75f), bits(context->configFloat("biomeTransitionThreshold", 0)));
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowOceanTerrestrialBaseTilesThenDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  size_t oceanTiles = 0;
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto normal = world->blockInfo(x, y), captured = candidate.sample(x, y);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    if (shadow->tiles()(x, y).liquid.liquid == LiquidId(3))
      ++oceanTiles;
  }
  auto comparison = compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity());
  EXPECT_TRUE(comparison.equal());
  EXPECT_EQ(1024u, comparison.comparedTiles);
  EXPECT_GT(oceanTiles, 0u);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, SectorShadowAdjacentSectorTerrestrialBaseTilesThenDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 2;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 2, {1, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());
  EXPECT_EQ(Vec2U(1, 0), shadow->identity().task.sector);
  EXPECT_EQ(RectI(32, 0, 64, 32), shadow->identity().tileRegion);

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  auto comparison = compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity());
  EXPECT_TRUE(comparison.equal());
  EXPECT_EQ(1024u, comparison.comparedTiles);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, AdjacentSectorShadowSurvivesAssetHotReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 2;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 2, {1, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  source.write("world_template.config", config.set("biomeTransitionThreshold", 0.5).repr());
  r->hotReload();
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, AdjacentSectorShadowSurvivesLoadModsUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 2;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 2, {1, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, false);
  EXPECT_FALSE(sources.valid());
  auto deferred = r->worldGenerationLookupSources();
  ASSERT_TRUE(deferred.valid());
  auto deferredScope = deferred.scope(1, revision);
  ASSERT_TRUE(deferredScope.has_value());
  EXPECT_NE(deferredScope->sourceEpoch, sourcesScope->sourceEpoch);
  EXPECT_EQ(deferred.assets(), sources.assets());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);

  r->reload();
  auto applied = r->worldGenerationLookupSources();
  ASSERT_TRUE(applied.valid());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));
}

TEST_F(WorldGenerationRealBlockInfoTest, ConcurrentVerticalAdjacentSectorShadowTaskHandoffsFillIndependentSectors) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto live = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateOrigin = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto privateVertical = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(live);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 2,
      WorldGenerationSectorShadow::retainedBytes() * 2);
  auto originTask = tasks.reserve({0, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  auto verticalTask = tasks.reserve({0, 1}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(originTask);
  ASSERT_TRUE(verticalTask);

  WorldGenerationSelectorContextIdentity originSelectors;
  originSelectors.worldEpoch = 1;
  originSelectors.sequence = originTask->identity.sequence;
  originSelectors.templateRevision = revision;
  originSelectors.worldWidth = 64;
  originSelectors.baseHeight = 16;
  originSelectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity originIdentity;
  originIdentity.task = originTask->identity;
  originIdentity.tileRevision = 1;
  originIdentity.templateRevision = revision;
  originIdentity.worldSize = {64, 64};
  originIdentity.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  WorldGenerationSelectorContextIdentity verticalSelectors = originSelectors;
  verticalSelectors.sequence = verticalTask->identity.sequence;
  WorldGenerationBaseTilesIdentity verticalIdentity = originIdentity;
  verticalIdentity.task = verticalTask->identity;
  verticalIdentity.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto originContext = WorldGenerationCompositeContext::tryCapture(ledger, originSelectors, originIdentity, *world);
  ASSERT_TRUE(originContext.has_value());
  Random::init(918);
  auto verticalContext = WorldGenerationCompositeContext::tryCapture(ledger, verticalSelectors, verticalIdentity, *world);
  ASSERT_TRUE(verticalContext.has_value());

  auto originAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *originContext);
  auto verticalAdmitted = WorldGenerationSectorShadow::tryAdmit(ledger, *verticalContext);
  ASSERT_TRUE(originAdmitted.has_value());
  ASSERT_TRUE(verticalAdmitted.has_value());
  auto originShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*originAdmitted));
  auto verticalShadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*verticalAdmitted));

  RealSource originCandidate{originContext->staticInputs(), privateOrigin};
  RealSource verticalCandidate{verticalContext->staticInputs(), privateVertical};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expectedOrigin = std::make_unique<ServerTileSectorArray::Array>();
  auto expectedVertical = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    auto on = world->blockInfo(x, y), oc = originCandidate.sample(x, y);
    EXPECT_EQ(fields(on), fields(oc)) << x << ',' << y;
    initialize((*expectedOrigin)(x, y));
    initialize(originShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedOrigin)(x, y), tileInput(on, y), resolver);
    applyWorldGenerationBaseTile(originShadow->tiles()(x, y), tileInput(oc, y), resolver);

    int wy = y + int(WorldSectorSize);
    auto vn = world->blockInfo(x, wy), vc = verticalCandidate.sample(x, wy);
    EXPECT_EQ(fields(vn), fields(vc)) << x << ',' << wy;
    initialize((*expectedVertical)(x, y));
    initialize(verticalShadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expectedVertical)(x, y), tileInput(vn, wy), resolver);
    applyWorldGenerationBaseTile(verticalShadow->tiles()(x, y), tileInput(vc, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedOrigin, originShadow->tiles(),
      originContext->baseTilesIdentity()).equal());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expectedVertical, verticalShadow->tiles(),
      verticalContext->baseTilesIdentity()).equal());

  WorkerPool pool("Concurrent vertical adjacent sector shadow handoffs", 2);
  auto before = ledger.snapshot();
  auto originPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [originTask, originShadow] {
        EXPECT_TRUE(originTask->start());
        EXPECT_TRUE(originTask->ready());
        return originShadow;
      });
  auto verticalPromise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [verticalTask, verticalShadow] {
        EXPECT_TRUE(verticalTask->start());
        EXPECT_TRUE(verticalTask->ready());
        return verticalShadow;
      });
  auto const& originResult = originPromise.get();
  auto const& verticalResult = verticalPromise.get();
  EXPECT_TRUE(originResult->matches(originContext->baseTilesIdentity()));
  EXPECT_TRUE(verticalResult->matches(verticalContext->baseTilesIdentity()));
  EXPECT_TRUE(tasks.retire(originTask, WorldGenerationTaskOutcome::Cancelled));
  originResult->discard();
  EXPECT_TRUE(verticalResult->active());
  EXPECT_TRUE(tasks.retire(verticalTask, WorldGenerationTaskOutcome::Stale));
  verticalResult->discard();
  pool.finish();
  EXPECT_EQ(before.resources - 2, ledger.snapshot().resources);
}


TEST_F(WorldGenerationRealBlockInfoTest, DiagonalAdjacentSectorShadowProducesPrivateBaseTilesThenDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 4;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 4, {1, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());
  EXPECT_EQ(Vec2U(1, 1), shadow->identity().task.sector);
  EXPECT_EQ(RectI(32, 32, 64, 64), shadow->identity().tileRegion);

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize), wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, DiagonalAdjacentShadowTaskHandoffRetiresStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({1, 1}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize), wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Diagonal adjacent sector shadow handoff", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  auto owner = context->baseTilesIdentity();
  ++owner.tileRevision;
  auto const& result = promise.get();
  EXPECT_FALSE(result->matches(owner));
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, DiagonalAdjacentShadowTaskInvalidateDiscardsFilled) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({1, 1}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize), wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Diagonal adjacent sector shadow invalidate", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, AbandonedPreparationDiscardsFilledDiagonalAdjacentShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  std::unique_ptr<ServerTileSectorArray::Array> expected;
  size_t beforeResources = 0;
  {
    WorldGenerationTaskPreparation preparation(tasks, {1, 1}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());

    WorldGenerationSelectorContextIdentity selectors;
    selectors.worldEpoch = 1;
    selectors.sequence = preparation.task()->identity.sequence;
    selectors.templateRevision = revision;
    selectors.worldWidth = 64;
    selectors.baseHeight = 16;
    selectors.regionSeed = 42;

    WorldGenerationBaseTilesIdentity baseTiles;
    baseTiles.task = preparation.task()->identity;
    baseTiles.tileRevision = 1;
    baseTiles.templateRevision = revision;
    baseTiles.worldSize = {64, 64};
    baseTiles.tileRegion = RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2);

    Random::init(918);
    auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
    ASSERT_TRUE(context.has_value());
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
    ASSERT_TRUE(shadow.has_value());
    beforeResources = ledger.snapshot().resources;

    RealSource candidate{context->staticInputs(), second};
    auto materials = Root::singleton().materialDatabase();
    WorldGenerationLookupResolver resolver{*world, *materials};
    expected = std::make_unique<ServerTileSectorArray::Array>();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      int wx = x + int(WorldSectorSize), wy = y + int(WorldSectorSize);
      auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
      EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
      initialize((*expected)(x, y));
      initialize(shadow->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
      applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
    EXPECT_EQ(1u, tasks.size());
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(1u, ledger.snapshot().resources);
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
  EXPECT_GT(beforeResources, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, ProducerFailureDiscardsFilledDiagonalAdjacentShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({1, 1}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize), wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Diagonal adjacent sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled diagonal adjacent sector shadow failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, DiagonalAdjacentSectorShadowSurvivesAssetHotReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 4;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 4, {1, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize), wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  source.write("world_template.config", config.set("biomeTransitionThreshold", 0.5).repr());
  r->hotReload();
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, DiagonalAdjacentSectorShadowDiscardsWhenTemplateRevisionGoesStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 4;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 4, {1, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2, int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize), wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, wy), captured = candidate.sample(wx, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  world->addCustomTerrainRegion(PolyF(RectF::withSize({8, 8}, {4, 4})));
  EXPECT_NE(revision, world->generationRevision());
  auto liveExpectation = context->baseTilesIdentity();
  liveExpectation.templateRevision = world->generationRevision();
  EXPECT_FALSE(shadow->matches(liveExpectation));
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(revision, context->baseTilesIdentity().templateRevision);
}


TEST_F(WorldGenerationRealBlockInfoTest, VerticalAdjacentSectorShadowProducesPrivateBaseTilesThenDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 3;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 3, {0, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());
  EXPECT_EQ(Vec2U(0, 1), shadow->identity().task.sector);
  EXPECT_EQ(RectI(0, 32, 32, 64), shadow->identity().tileRegion);

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, VerticalAdjacentShadowTaskHandoffRetiresStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 1}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Vertical adjacent sector shadow handoff", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  auto owner = context->baseTilesIdentity();
  ++owner.tileRevision;
  auto const& result = promise.get();
  EXPECT_FALSE(result->matches(owner));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, VerticalAdjacentShadowTaskInvalidateDiscardsFilled) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 1}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Vertical adjacent sector shadow invalidate", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, AbandonedPreparationDiscardsFilledVerticalAdjacentShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  std::unique_ptr<ServerTileSectorArray::Array> expected;
  size_t beforeResources = 0;
  {
    WorldGenerationTaskPreparation preparation(tasks, {0, 1}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());

    WorldGenerationSelectorContextIdentity selectors;
    selectors.worldEpoch = 1;
    selectors.sequence = preparation.task()->identity.sequence;
    selectors.templateRevision = revision;
    selectors.worldWidth = 64;
    selectors.baseHeight = 16;
    selectors.regionSeed = 42;

    WorldGenerationBaseTilesIdentity baseTiles;
    baseTiles.task = preparation.task()->identity;
    baseTiles.tileRevision = 1;
    baseTiles.templateRevision = revision;
    baseTiles.worldSize = {64, 64};
    baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

    Random::init(918);
    auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
    ASSERT_TRUE(context.has_value());
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
    ASSERT_TRUE(shadow.has_value());
    beforeResources = ledger.snapshot().resources;

    RealSource candidate{context->staticInputs(), second};
    auto materials = Root::singleton().materialDatabase();
    WorldGenerationLookupResolver resolver{*world, *materials};
    expected = std::make_unique<ServerTileSectorArray::Array>();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      int wy = y + int(WorldSectorSize);
      auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
      EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
      initialize((*expected)(x, y));
      initialize(shadow->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
      applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
    EXPECT_EQ(1u, tasks.size());
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(1u, ledger.snapshot().resources);
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), shadow->identity()).equal());
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
  EXPECT_GT(beforeResources, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, ProducerFailureDiscardsFilledVerticalAdjacentShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({0, 1}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Vertical adjacent sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled vertical adjacent sector shadow failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
  EXPECT_EQ(context->staticInputs().templateRevision(), revision);
}

TEST_F(WorldGenerationRealBlockInfoTest, VerticalAdjacentSectorShadowSurvivesAssetHotReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 3;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 3, {0, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  source.write("world_template.config", config.set("biomeTransitionThreshold", 0.5).repr());
  r->hotReload();
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, VerticalAdjacentSectorShadowSurvivesLoadModsUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 3;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 3, {0, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, false);
  EXPECT_FALSE(sources.valid());
  auto deferred = r->worldGenerationLookupSources();
  ASSERT_TRUE(deferred.valid());
  auto deferredScope = deferred.scope(1, revision);
  ASSERT_TRUE(deferredScope.has_value());
  EXPECT_NE(deferredScope->sourceEpoch, sourcesScope->sourceEpoch);
  EXPECT_EQ(deferred.assets(), sources.assets());
  EXPECT_EQ(1u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);

  r->reload();
  auto applied = r->worldGenerationLookupSources();
  ASSERT_TRUE(applied.valid());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));
}

TEST_F(WorldGenerationRealBlockInfoTest, VerticalAdjacentSectorShadowSurvivesLoadModsWithReloadUntilOwnerDiscards) {
  writeTerrestrialAssets();
  source.write("probe.config", "{\"marker\":1}");
  prepareModOverride();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();
  auto sources = r->worldGenerationLookupSources();
  ASSERT_TRUE(sources.valid());
  auto sourcesScope = sources.scope(1, revision);
  ASSERT_TRUE(sourcesScope.has_value());

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 3;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 3, {0, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  r->loadMods(StringList{mods.path()}, true);
  EXPECT_FALSE(sources.valid());
  auto after = r->worldGenerationLookupSources();
  ASSERT_TRUE(after.valid());
  auto afterScope = after.scope(1, revision);
  ASSERT_TRUE(afterScope.has_value());
  EXPECT_FALSE(*sourcesScope == *afterScope);
  EXPECT_NE(after.assets(), sources.assets());
  EXPECT_EQ(9u, r->assets()->json("/probe.config").getUInt("marker"));

  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  shadow->discard();
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
}

TEST_F(WorldGenerationRealBlockInfoTest, VerticalAdjacentSectorShadowDiscardsWhenTemplateRevisionGoesStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 3;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 3, {0, 1}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, int(WorldSectorSize), int(WorldSectorSize), int(WorldSectorSize) * 2);

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto beforeShadow = ledger.snapshot();
  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(shadow.has_value());

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wy = y + int(WorldSectorSize);
    auto normal = world->blockInfo(x, wy), captured = candidate.sample(x, wy);
    EXPECT_EQ(fields(normal), fields(captured)) << x << ',' << wy;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, wy), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, wy), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(shadow->matches(context->baseTilesIdentity()));

  world->addCustomTerrainRegion(PolyF(RectF::withSize({8, 8}, {4, 4})));
  EXPECT_NE(revision, world->generationRevision());
  auto liveExpectation = context->baseTilesIdentity();
  liveExpectation.templateRevision = world->generationRevision();
  EXPECT_FALSE(shadow->matches(liveExpectation));
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  shadow->discard();
  EXPECT_FALSE(shadow->active());
  EXPECT_EQ(beforeShadow.resources, ledger.snapshot().resources);
  EXPECT_EQ(0u, context->staticInputs().customTerrainRegionCount());
  EXPECT_EQ(revision, context->baseTilesIdentity().templateRevision);
}

TEST_F(WorldGenerationRealBlockInfoTest, AdjacentShadowTaskHandoffRetiresStale) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));
  EXPECT_EQ(Vec2U(1, 0), shadow->identity().task.sector);
  EXPECT_EQ(RectI(32, 0, 64, 32), shadow->identity().tileRegion);

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Adjacent sector shadow handoff", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  auto owner = context->baseTilesIdentity();
  ++owner.tileRevision;
  auto const& result = promise.get();
  EXPECT_FALSE(result->matches(owner));
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Stale));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, AdjacentShadowTaskInvalidateDiscardsFilled) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Adjacent sector shadow invalidate", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>([task, shadow] {
    EXPECT_TRUE(task->start());
    if (!task->valid()) {
      EXPECT_TRUE(task->fail());
      return shadow;
    }
    EXPECT_TRUE(task->ready());
    return shadow;
  });
  task->invalidate();
  auto const& result = promise.get();
  EXPECT_FALSE(task->valid());
  EXPECT_TRUE(result->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, result->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Cancelled));
  pool.finish();
  result->discard();
}

TEST_F(WorldGenerationRealBlockInfoTest, AbandonedPreparationDiscardsFilledAdjacentShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  std::optional<WorldGenerationSectorShadow> shadow;
  std::unique_ptr<ServerTileSectorArray::Array> expected;
  size_t beforeResources = 0;
  {
    WorldGenerationTaskPreparation preparation(tasks, {1, 0}, WorldGenerationTaskStage::BaseTiles,
        WorldGenerationSectorShadow::retainedBytes());
    ASSERT_TRUE(preparation.task());

    WorldGenerationSelectorContextIdentity selectors;
    selectors.worldEpoch = 1;
    selectors.sequence = preparation.task()->identity.sequence;
    selectors.templateRevision = revision;
    selectors.worldWidth = 64;
    selectors.baseHeight = 16;
    selectors.regionSeed = 42;

    WorldGenerationBaseTilesIdentity baseTiles;
    baseTiles.task = preparation.task()->identity;
    baseTiles.tileRevision = 1;
    baseTiles.templateRevision = revision;
    baseTiles.worldSize = {64, 64};
    baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

    Random::init(918);
    auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
    ASSERT_TRUE(context.has_value());
    shadow = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
    ASSERT_TRUE(shadow.has_value());
    beforeResources = ledger.snapshot().resources;

    RealSource candidate{context->staticInputs(), second};
    auto materials = Root::singleton().materialDatabase();
    WorldGenerationLookupResolver resolver{*world, *materials};
    expected = std::make_unique<ServerTileSectorArray::Array>();
    for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
      int wx = x + int(WorldSectorSize);
      auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
      EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
      initialize((*expected)(x, y));
      initialize(shadow->tiles()(x, y));
      applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
      applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
    }
    EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
    EXPECT_EQ(1u, tasks.size());
  }
  EXPECT_EQ(0u, tasks.size());
  EXPECT_TRUE(shadow->active());
  EXPECT_EQ(1u, ledger.snapshot().resources);
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), shadow->identity()).equal());
  shadow->discard();
  EXPECT_EQ(0u, ledger.snapshot().resources);
  EXPECT_GT(beforeResources, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, ProducerFailureDiscardsFilledAdjacentShadow) {
  writeTerrestrialAssets();
  auto r = root();
  TerrestrialWorldParameters params{};
  setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  auto revision = world->generationRevision();

  WorldGenerationTasks tasks(1, WorldRegionPartition(WorldGeometry(Vec2U{64, 64})), 1,
      WorldGenerationSectorShadow::retainedBytes());
  auto task = tasks.reserve({1, 0}, WorldGenerationTaskStage::BaseTiles,
      WorldGenerationSectorShadow::retainedBytes());
  ASSERT_TRUE(task);

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = task->identity.sequence;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = task->identity;
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(int(WorldSectorSize), 0, int(WorldSectorSize) * 2, int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  auto admitted = WorldGenerationSectorShadow::tryAdmit(ledger, *context);
  ASSERT_TRUE(admitted.has_value());
  auto shadow = std::make_shared<WorldGenerationSectorShadow>(std::move(*admitted));

  RealSource candidate{context->staticInputs(), second};
  auto materials = Root::singleton().materialDatabase();
  WorldGenerationLookupResolver resolver{*world, *materials};
  auto expected = std::make_unique<ServerTileSectorArray::Array>();
  for (int x = 0; x != 32; ++x) for (int y = 0; y != 32; ++y) {
    int wx = x + int(WorldSectorSize);
    auto normal = world->blockInfo(wx, y), captured = candidate.sample(wx, y);
    EXPECT_EQ(fields(normal), fields(captured)) << wx << ',' << y;
    initialize((*expected)(x, y));
    initialize(shadow->tiles()(x, y));
    applyWorldGenerationBaseTile((*expected)(x, y), tileInput(normal, y), resolver);
    applyWorldGenerationBaseTile(shadow->tiles()(x, y), tileInput(captured, y), resolver);
  }
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());

  WorkerPool pool("Adjacent sector shadow producer failure", 1);
  auto promise = pool.addProducer<std::shared_ptr<WorldGenerationSectorShadow>>(
      [task, shadow]() -> std::shared_ptr<WorldGenerationSectorShadow> {
        EXPECT_TRUE(task->start());
        EXPECT_TRUE(task->fail());
        throw StarException("controlled adjacent sector shadow failure");
      });
  EXPECT_THROW(promise.get(), StarException);
  EXPECT_TRUE(shadow->active());
  EXPECT_TRUE(compareWorldGenerationBaseTiles(*expected, shadow->tiles(), context->baseTilesIdentity()).equal());
  EXPECT_TRUE(tasks.retire(task, WorldGenerationTaskOutcome::Failed));
  pool.finish();
  shadow->discard();
  EXPECT_EQ(context->staticInputs().templateRevision(), revision);
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialLayoutJsonRoundTripPreservesBlockInfoAndBaseTiles) {
  writeTerrestrialAssets(); auto r = root(); TerrestrialWorldParameters params{}; setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto loaded = std::make_shared<WorldLayout>(first->toJson());
  auto world = planet(first);
  grid(*world, loaded); sector(*world, loaded, EmptyLiquidId, false);
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialBuilderOceanPreservesBaseTiles) {
  writeTerrestrialAssets(); auto r = root(); TerrestrialWorldParameters params{}; setupTerrestrial(params, true);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  sector(*world, second, 3, true, 0);
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialBuilderUsesPatchedCachedTerrain) {
  writeTerrestrialAssets();
  source.write("flat.terrain", "{\"name\":\"fixture-flat\",\"type\":\"cache\",\"source\":{\"type\":\"flatSurface\"}}");
  source.write("flat.terrain.patch", "[{\"op\":\"add\",\"path\":\"/source/adjustment\",\"value\":4}]");
  auto r = root(); TerrestrialWorldParameters params{}; setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto second = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first);
  EXPECT_EQ(21, world->blockInfo(8, 18).foreground);
  grid(*world, second);
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialBuilderFailureLeavesDatabaseUsable) {
  writeTerrestrialAssets(); auto r = root(); TerrestrialWorldParameters params{}; setupTerrestrial(params);
  params.coreLayer.primaryRegion.fgCaveSelector = "fixture-missing";
  EXPECT_THROW(WorldLayout::buildTerrestrialLayout(params, 42), TerrainException);
  auto valid = r->terrainDatabase()->createNamedSelector("fixture-flat", Access::parameters());
  EXPECT_EQ(bits(12.0f), bits(valid->get(8, 4)));
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialLayoutsRemainUsableAfterRootDestruction) {
  writeTerrestrialAssets(); auto r = root(); TerrestrialWorldParameters params{}; setupTerrestrial(params);
  auto first = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto world = planet(first); auto inputs = world->captureBlockInfoStaticInputs(ledger, true);
  std::vector<decltype(fields(WorldTemplate::BlockInfo{}))> expected;
  for (int x = 0; x != 64; ++x) expected.push_back(fields(world->blockInfo(x, 12)));
  std::array<WorldLayoutPtr, 3> layouts;
  for (auto& layout : layouts) layout = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  world.reset(); first.reset(); r.reset();
  std::array<std::future<decltype(expected)>, 3> workers;
  for (size_t i = 0; i != workers.size(); ++i) workers[i] = std::async(std::launch::async, [&inputs, layout = layouts[i]] {
    RealSource candidate{inputs, layout}; decltype(expected) result;
    for (int x = 0; x != 64; ++x) result.push_back(fields(candidate.sample(x, 12)));
    return result;
  });
  for (auto& worker : workers) EXPECT_EQ(expected, worker.get());
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialSecondaryEnvironmentFollowsAssetConfiguration) {
  writeTerrestrialAssets();
  source.write("secondary.biome", "{\"name\":\"fixture-secondary\",\"mainBlock\":\"realfixture22\"}");
  auto r = root(); TerrestrialWorldParameters params{}; setupTerrestrial(params);
  auto secondary = params.coreLayer.primaryRegion;
  secondary.biome = "fixture-secondary";
  params.coreLayer.secondaryRegions.append(secondary);
  params.coreLayer.secondarySubRegions.append(secondary);
  params.coreLayer.secondaryRegionSizeRange = {1, 1};
  auto primaryEnvironment = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto firstWorld = planet(primaryEnvironment);
  size_t primaryMatches = 0;
  for (int x = 0; x != 64; ++x) {
    auto b = firstWorld->blockInfo(x, 4);
    if (primaryEnvironment->getBiome(b.blockBiomeIndex)->baseName == "fixture-secondary") {
      EXPECT_EQ(String("fixture-biome"), primaryEnvironment->getBiome(b.environmentBiomeIndex)->baseName);
      ++primaryMatches;
    }
  }
  EXPECT_GT(primaryMatches, 0u);

  source.write("terrestrial_worlds.config", "{\"useSecondaryEnvironmentBiomeIndex\":true}");
  r->hotReload();
  auto secondaryEnvironment = std::make_shared<WorldLayout>(WorldLayout::buildTerrestrialLayout(params, 42));
  auto secondWorld = planet(secondaryEnvironment);
  size_t secondaryMatches = 0;
  for (int x = 0; x != 64; ++x) {
    auto b = secondWorld->blockInfo(x, 4);
    if (secondaryEnvironment->getBiome(b.blockBiomeIndex)->baseName == "fixture-secondary") {
      EXPECT_EQ(String("fixture-secondary"), secondaryEnvironment->getBiome(b.environmentBiomeIndex)->baseName);
      ++secondaryMatches;
    }
  }
  EXPECT_GT(secondaryMatches, 0u);
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialBuilderMatchesIndependentPreSnapshotReference) {
  writeTerrestrialAssets(); auto r = root();
  r->terrainDatabase(); r->biomeDatabase(); r->materialDatabase();
  TerrestrialWorldParameters params{}; setupTerrestrial(params);
  Access::withRootMaintenanceLocked(*r, [&] {
    for (uint64_t seed : {uint64_t(0), uint64_t(42), UINT64_MAX}) {
      Random::init(918);
      auto legacy = Access::legacyTerrestrialLayout(params, seed);
      auto legacyNext = Random::randu64();
      Random::init(918);
      auto actual = WorldLayout::buildTerrestrialLayout(params, seed);
      EXPECT_EQ(legacyNext, Random::randu64());
      EXPECT_EQ(legacy.toJson(), actual.toJson());
      auto legacyLayout = std::make_shared<WorldLayout>(std::move(legacy));
      auto actualLayout = std::make_shared<WorldLayout>(std::move(actual));
      auto world = planet(actualLayout);
      grid(*world, legacyLayout);
      sector(*world, legacyLayout, EmptyLiquidId, false);
    }
  });
}

TEST_F(WorldGenerationRealBlockInfoTest, TerrestrialBuilderFailureMatchesIndependentPreSnapshotReference) {
  writeTerrestrialAssets(); auto r = root();
  r->terrainDatabase(); r->biomeDatabase(); r->materialDatabase();
  TerrestrialWorldParameters params{}; setupTerrestrial(params);
  params.coreLayer.subRegionSizeRange = {1, 1};
  Access::withRootMaintenanceLocked(*r, [&] {
    Random::init(918); EXPECT_THROW(Access::legacyTerrestrialLayout(params, 42), StarException);
    auto legacyNext = Random::randu64();
    Random::init(918); EXPECT_THROW(WorldLayout::buildTerrestrialLayout(params, 42), StarException);
    EXPECT_EQ(legacyNext, Random::randu64());
  });
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderPreservesOneGlobalDrawWithRootActive) {
  writeRegionAssets(); auto r = root();
  r->terrainDatabase(); r->biomeDatabase();
  Access::withRootMaintenanceLocked(*r, [&] {
    RandomSource reference(918); reference.randu64(); auto next = reference.randu64();
    Random::init(918); WorldLayout layout;
    auto region = Access::buildRealRegion(layout, 42);
    EXPECT_EQ(staticRandomU64(uint64_t(42), "Terrain"), layout.getTerrainSelector(region.terrainSelectorIndex)->parameters.seed);
    EXPECT_EQ(next, Random::randu64());
  });
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderFailurePreservesOneGlobalDrawWithRootActive) {
  writeRegionAssets(); auto r = root();
  r->terrainDatabase(); r->biomeDatabase();
  Access::withRootMaintenanceLocked(*r, [&] {
    RandomSource reference(918); reference.randu64(); auto next = reference.randu64();
    Random::init(918); WorldLayout layout;
    EXPECT_THROW(Access::buildRealRegion(layout, 42, false, true), TerrainException);
    EXPECT_EQ(next, Random::randu64());
  });
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderMatchesIndependentPreSnapshotReference) {
  writeRegionAssets(); auto r = root(); auto db = r->terrainDatabase(); r->biomeDatabase(); r->materialDatabase();
  Access::withRootMaintenanceLocked(*r, [&] {
    for (uint64_t seed : {uint64_t(0), uint64_t(42), UINT64_MAX}) {
      WorldLayout legacyLayout, actualLayout;
      Random::init(918);
      auto legacy = Access::buildLegacyRealRegion(legacyLayout, seed, true, false, true);
      auto legacyNext = Random::randu64();
      Random::init(918);
      auto actual = Access::buildRealRegion(actualLayout, seed, true, false, true);
      EXPECT_EQ(legacyNext, Random::randu64());
      EXPECT_EQ(legacy.toJson(), actual.toJson());
      ASSERT_EQ(Access::selectorCount(legacyLayout), Access::selectorCount(actualLayout));
      for (size_t index = 1; index <= Access::selectorCount(legacyLayout); ++index) {
        auto left = legacyLayout.getTerrainSelector(index), right = actualLayout.getTerrainSelector(index);
        EXPECT_EQ(db->storeSelector(left), db->storeSelector(right));
        for (int y = 0; y != 32; ++y) EXPECT_EQ(bits(left->get(8, y)), bits(right->get(8, y)));
      }
      EXPECT_EQ(legacyLayout.getBiome(legacy.blockBiomeIndex)->toJson(), actualLayout.getBiome(actual.blockBiomeIndex)->toJson());
    }
  });
}

TEST_F(WorldGenerationRealBlockInfoTest, RealRegionBuilderFailureMatchesIndependentPreSnapshotReference) {
  writeRegionAssets(); auto r = root(); r->terrainDatabase(); r->biomeDatabase();
  Access::withRootMaintenanceLocked(*r, [&] {
    WorldLayout legacy, actual;
    Random::init(918); EXPECT_THROW(Access::buildLegacyRealRegion(legacy, 42, false, true), TerrainException);
    auto legacyNext = Random::randu64();
    Random::init(918); EXPECT_THROW(Access::buildRealRegion(actual, 42, false, true), TerrainException);
    EXPECT_EQ(legacyNext, Random::randu64());
    EXPECT_EQ(Access::selectorCount(legacy), Access::selectorCount(actual));
    EXPECT_EQ(bits(legacy.getTerrainSelector(1)->get(8, 4)), bits(actual.getTerrainSelector(1)->get(8, 4)));
  });
}

TEST_F(WorldGenerationRealBlockInfoTest, RegionSnapshotsBuildPrivateRealSelectorTreesConcurrently) {
  writeRegionAssets(); auto r = root(); auto database = r->terrainDatabase(); r.reset();
  auto snapshots = WorldGenerationRegionSelectorSnapshots::capture(64, 16, 42);
  auto config = Access::treeConfig();
  auto expected = database->createSelectorType("cache", config, snapshots.terrain.materialize());
  std::vector<uint32_t> samples;
  for (int x = 0; x != 64; ++x) samples.push_back(bits(expected->get(x, 12)));
  std::array<std::future<std::vector<uint32_t>>, 3> workers;
  for (auto& worker : workers) worker = std::async(std::launch::async, [database, config, snapshots] {
    auto selector = database->createSelectorType("cache", config, snapshots.terrain.materialize());
    std::vector<uint32_t> result;
    for (int x = 0; x != 64; ++x) result.push_back(bits(selector->get(x, 12)));
    return result;
  });
  for (auto& worker : workers) EXPECT_EQ(samples, worker.get());
}

TEST_F(WorldGenerationRealBlockInfoTest, CompositeContextMatchesRealRegionParametersAndPrivateSelectors) {
  writeRegionAssets();
  auto r = root();
  auto world = planet();
  world->addCustomTerrainRegion(PolyF(RectF::withSize({0, 10}, {10, 10})));
  auto revision = world->generationRevision();

  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = 1;
  selectors.sequence = 1;
  selectors.templateRevision = revision;
  selectors.worldWidth = 64;
  selectors.baseHeight = 16;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 1;
  baseTiles.templateRevision = revision;
  baseTiles.worldSize = {64, 64};
  baseTiles.tileRegion = RectI(0, 0, int(WorldSectorSize), int(WorldSectorSize));

  Random::init(918);
  auto context = WorldGenerationCompositeContext::tryCapture(ledger, selectors, baseTiles, *world);
  ASSERT_TRUE(context.has_value());
  EXPECT_EQ(bits(0.75f), bits(context->configFloat("biomeTransitionThreshold", 0)));
  EXPECT_EQ(1u, context->staticInputs().customTerrainRegionCount());

  WorldLayout layout;
  Access::withRootMaintenanceLocked(*r, [&] {
    Random::init(918);
    auto region = Access::buildRealRegion(layout, 42);
    auto terrain = layout.getTerrainSelector(region.terrainSelectorIndex);
    auto foreground = layout.getTerrainSelector(region.foregroundCaveSelectorIndex);
    auto background = layout.getTerrainSelector(region.backgroundCaveSelectorIndex);
    EXPECT_EQ(context->terrain().toJson(), terrain->parameters.toJson());
    EXPECT_EQ(context->foregroundCave().toJson(), foreground->parameters.toJson());
    EXPECT_EQ(context->backgroundCave().toJson(), background->parameters.toJson());

    auto database = Root::singleton().terrainDatabase();
    auto privateTerrain = database->createNamedSelector("fixture-flat", context->terrain());
    auto privateForeground = database->createNamedSelector("fixture-cave", context->foregroundCave());
    auto privateBackground = database->createNamedSelector("fixture-cave", context->backgroundCave());
    for (int x = -8; x != 72; x += 4) for (int y = 0; y != 32; y += 4) {
      EXPECT_EQ(bits(terrain->get(x, y)), bits(privateTerrain->get(x, y))) << x << ',' << y;
      EXPECT_EQ(bits(foreground->get(x, y)), bits(privateForeground->get(x, y))) << x << ',' << y;
      EXPECT_EQ(bits(background->get(x, y)), bits(privateBackground->get(x, y))) << x << ',' << y;
    }
  });

  world.reset();
  EXPECT_TRUE(context->matches(selectors, baseTiles));
  EXPECT_EQ(bits(0.75f), bits(context->configFloat("biomeTransitionThreshold", 0)));
  EXPECT_GT(context->customTerrainWeighting(5, 15).second, 0);
}
