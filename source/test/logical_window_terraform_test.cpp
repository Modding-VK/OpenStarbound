#include "StarBiome.hpp"
#include "StarBiomeDatabase.hpp"
#include "StarLogicalWindowTestWorld.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarWorldLayout.hpp"
#include "StarWorldParameters.hpp"

#include <atomic>

using namespace Star;

namespace {

// A terrestrial world of solid ground with one biome. Terraforming replaces the
// main block, so the result shows in the tiles.
class LogicalWindowTerraformTest : public Star::Test::LogicalWindowTestWorld {
protected:
  static constexpr int SurfaceY = 100;
  static constexpr int ZoneWidth = 64;

  void writeAssets() override {
    LogicalWindowTestWorld::writeAssets();
    source.write("terrestrial_worlds.config", R"({"useSecondaryEnvironmentBiomeIndex": false})");
    writeBiome("oldbiome", "oldblock", 1);
    writeBiome("newbiome", "newblock", 2);
    source.write("solid.terrain", R"({"name": "solid", "type": "constant", "value": 1})");
    source.write("none.terrain", R"({"name": "none", "type": "constant", "value": -1})");
  }

  void writeBiome(String const& biome, String const& block, int materialId) {
    source.write(biome + ".biome", Json(JsonObject{{"name", biome}, {"friendlyName", biome}, {"mainBlock", block}}).printJson());
    source.write(block + ".material", Json(JsonObject{{"materialName", block}, {"materialId", materialId},
        {"category", "fixture"}, {"damageTable", JsonObject{{"damageFactors", JsonObject()}, {"damageRecovery", 1}}}}).printJson());
  }

  void createTerrestrialWorld() {
    TerrestrialWorldParameters::TerrestrialRegion region;
    region.biome = "oldbiome";
    region.blockSelector = "solid";
    for (auto selector : {&region.fgCaveSelector, &region.bgCaveSelector, &region.fgOreSelector, &region.bgOreSelector, &region.subBlockSelector})
      *selector = "none";
    auto layer = [&](int bottom) {
      TerrestrialWorldParameters::TerrestrialLayer result{};
      result.layerMinHeight = bottom;
      result.layerBaseHeight = bottom;
      result.primaryRegion = region;
      result.primarySubRegion = region;
      result.secondaryRegionSizeRange = Vec2F(1, 1);
      result.subRegionSizeRange = Vec2F(0.1f, 0.1f);
      return result;
    };
    auto parameters = make_shared<TerrestrialWorldParameters>();
    parameters->typeName = "fixture";
    parameters->primaryBiome = "oldbiome";
    parameters->worldSize = Vec2U(2048, 256);
    parameters->gravity = 80;
    parameters->beamUpRule = BeamUpRule::Surface;
    parameters->coreLayer = layer(0);
    parameters->subsurfaceLayer = layer(32);
    parameters->surfaceLayer = layer(64);
    parameters->atmosphereLayer = layer(192);
    parameters->spaceLayer = layer(224);
    adoptWorld(make_shared<WorldServer>(make_shared<WorldTemplate>(parameters, SkyParameters(), 1), File::ephemeralFile()));
  }

  void adoptWorld(WorldServerPtr world) {
    server = std::move(world);
    thread = std::make_unique<WorldServerThread>(server, InstanceWorldId("fixture"));
  }

  // Closes the world and opens it again from what it stored.
  void reopenWorld() {
    auto chunks = thread->readChunks();
    thread.reset();
    server.reset();
    adoptWorld(make_shared<WorldServer>(chunks));
  }

  static RectI zoneAt(int x) {
    return RectI(x - ZoneWidth / 2 + 2, SurfaceY - 16, x + ZoneWidth / 2 - 2, SurfaceY + 16);
  }

  // Sectors around the zone, so that its edges have ordinary neighbors.
  static RectI surroundingsAt(int x) {
    return zoneAt(x).padded(WorldSectorSize);
  }

  // Every tile has the biome that the world template gives it now, and the
  // ground of that biome.
  void expectTilesFollowTheTemplate(RectI const& region) {
    server->lockLogicalWindowLive();
    auto world = server->worldTemplate();
    unsigned wrong = 0;
    for (int x = region.xMin(); x < region.xMax(); ++x) {
      for (int y = region.yMin(); y < region.yMax(); ++y) {
        auto const& tile = server->getServerTile({x, y});
        auto biome = world->blockBiome(x, y);
        if (!biome || world->biome(tile.blockBiomeIndex) != biome || tile.foreground != biome->mainBlock || tile.background != biome->mainBlock)
          ++wrong;
      }
    }
    server->unlockLogicalWindowLive();
    EXPECT_EQ(wrong, 0u) << "in the region starting at x = " << region.xMin();
  }

  void expectGround(RectI const& region, String const& block) {
    auto id = root->materialDatabase()->materialId(block);
    server->lockLogicalWindowLive();
    unsigned wrong = 0;
    for (int x = region.xMin(); x < region.xMax(); ++x) {
      for (int y = region.yMin(); y < region.yMax(); ++y) {
        if (server->getServerTile({x, y}).foreground != id)
          ++wrong;
      }
    }
    server->unlockLogicalWindowLive();
    EXPECT_EQ(wrong, 0u) << "expected " << block.utf8Ptr() << " from x = " << region.xMin();
  }

  bool regionActive(RectI const& region) {
    server->lockLogicalWindowLive();
    bool active = server->regionActive(region);
    server->unlockLogicalWindowLive();
    return active;
  }

  ByteArray tilesOf(RectI const& region) {
    DataStreamBuffer ds;
    server->lockLogicalWindowLive();
    for (int x = region.xMin(); x < region.xMax(); ++x) {
      for (int y = region.yMin(); y < region.yMax(); ++y)
        server->getServerTile({x, y}).write(ds);
    }
    server->unlockLogicalWindowLive();
    return ds.takeData();
  }
};

}

TEST_F(LogicalWindowTerraformTest, EnteringATerraformedZoneReturns) {
  setPreview(true);
  requireReturns("Entering a terraformed zone", [&] {
    createTerrestrialWorld();
    server->generateRegion(surroundingsAt(1000));
    expectGround(zoneAt(1000), "oldblock");
    server->addBiomeRegion({1000, SurfaceY}, "newbiome", "none", ZoneWidth);
    server->generateRegion(surroundingsAt(1000));
  });
  EXPECT_TRUE(regionActive(surroundingsAt(1000)));
  expectGround(zoneAt(1000), "newblock");
  expectTilesFollowTheTemplate(surroundingsAt(1000));
}

TEST_F(LogicalWindowTerraformTest, EnteringAnExpandedZoneReturns) {
  setPreview(true);
  requireReturns("Entering an expanded zone", [&] {
    createTerrestrialWorld();
    // Nothing is generated yet, so the terraforming itself has to do it.
    server->addBiomeRegion({1000, SurfaceY}, "newbiome", "none", ZoneWidth);
    server->expandBiomeRegion({1000, SurfaceY}, ZoneWidth * 3);
    server->generateRegion(surroundingsAt(1000).padded(ZoneWidth));
  });
  expectGround(zoneAt(1000).padded(Vec2I(ZoneWidth, 0)), "newblock");
  expectTilesFollowTheTemplate(surroundingsAt(1000).padded(ZoneWidth));
}

TEST_F(LogicalWindowTerraformTest, StoredTerraformSectorsCompleteAfterReopening) {
  setPreview(false);
  createTerrestrialWorld();
  server->generateRegion(surroundingsAt(1000));
  server->addBiomeRegion({1000, SurfaceY}, "newbiome", "none", ZoneWidth);
  EXPECT_FALSE(server->regionActive(zoneAt(1000)));

  setPreview(true);
  requireReturns("Entering a zone stored before it was terraformed", [&] {
    reopenWorld();
    server->generateRegion(surroundingsAt(1000));
  });
  expectGround(zoneAt(1000), "newblock");
  expectTilesFollowTheTemplate(surroundingsAt(1000));
}

// The sequence of a terraforming script, in the turn of the world thread that
// runs scripts: wait for pregenerate*, then change the biome.
TEST_F(LogicalWindowTerraformTest, PregenerateFinishesAfterEachChange) {
  setPreview(true);
  std::atomic<int> stage{0};
  requireReturns("Creating the world", [&] { createTerrestrialWorld(); });
  thread->setUpdateAction([&](WorldServerThread*, WorldServer* world) {
    Vec2I position(1000, SurfaceY);
    if (stage == 0 && world->pregenerateAddBiome(position, ZoneWidth)) {
      world->addBiomeRegion(position, "newbiome", "none", ZoneWidth);
      stage = 1;
    } else if (stage == 1 && world->pregenerateExpandBiome(position, ZoneWidth + 16)) {
      world->expandBiomeRegion(position, ZoneWidth + 16);
      stage = 2;
    } else if (stage == 2 && world->signalRegion(surroundingsAt(1000))) {
      stage = 3;
    }
  });
  thread->start();
  EXPECT_TRUE(waitFor([&] { return stage == 3; })) << "stopped at stage " << stage;
  EXPECT_FALSE(thread->serverErrorOccurred());
  requireReturns("Stopping the world", [&] { thread->stop(); });
  expectGround(zoneAt(1000).padded(Vec2I(8, 0)), "newblock");
  expectTilesFollowTheTemplate(surroundingsAt(1000));
}

// Like the /addbiomeregion command: the caller holds no lock while the regions
// around each zone still generate. ThreadSanitizer sees unlocked accesses.
TEST_F(LogicalWindowTerraformTest, TerraformingWhileOtherRegionsGenerate) {
  setPreview(true);
  List<int> centers;
  for (int x = 160; x < 2048 - 160; x += 256)
    centers.append(x);
  requireReturns("Terraforming while regions generate", [&] {
    createTerrestrialWorld();
    for (int x : centers) {
      Vec2I position(x, SurfaceY);
      server->generateRegion(RectI::withSize(position, {1, 1}));
      server->addBiomeRegion(position, "newbiome", "none", ZoneWidth);
      server->setLayerEnvironmentBiome(position);
      server->setPlanetType(strf("fixture{}", x), "newbiome");
      server->expandBiomeRegion(position, ZoneWidth + 32);
    }
    for (int x : centers)
      server->generateRegion(surroundingsAt(x));
  });
  for (int x : centers) {
    expectGround(zoneAt(x), "newblock");
    expectTilesFollowTheTemplate(surroundingsAt(x));
  }
}

TEST_F(LogicalWindowTerraformTest, PreviewGivesTheSameTilesAsTheOrdinaryPath) {
  List<ByteArray> tiles;
  for (bool preview : {false, true}) {
    setPreview(preview);
    requireReturns("Terraforming one zone", [&] {
      createTerrestrialWorld();
      server->generateRegion(surroundingsAt(1000));
      server->addBiomeRegion({1000, SurfaceY}, "newbiome", "none", ZoneWidth);
      server->generateRegion(surroundingsAt(1000));
      tiles.append(tilesOf(surroundingsAt(1000)));
      thread.reset();
      server.reset();
    });
  }
  EXPECT_FALSE(tiles[0].empty());
  EXPECT_EQ(tiles[0], tiles[1]);
}
