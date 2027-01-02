#include "StarBiome.hpp"
#include "StarBiomeDatabase.hpp"
#include "StarLogicalWindowTestWorld.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarObject.hpp"
#include "StarTime.hpp"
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
  // A region border, so the tile above the ground is in another region.
  static constexpr int OpenSurfaceY = 128;
  static constexpr int ZoneWidth = 64;

  void writeAssets() override {
    LogicalWindowTestWorld::writeAssets();
    source.write("terrestrial_worlds.config", R"({"useSecondaryEnvironmentBiomeIndex": false})");
    writeBiome("oldbiome", "oldblock", 1);
    writeBiome("newbiome", "newblock", 2);
    source.write("versioning.config", R"({"WorldMetadata": 1, "ObjectEntity": 1})");
    source.write("surface.terrain", R"({"name": "surface", "type": "flatSurface"})");
    source.write("solid.terrain", R"({"name": "solid", "type": "constant", "value": 1})");
    source.write("none.terrain", R"({"name": "none", "type": "constant", "value": -1})");
  }

  // Each biome has its own block, grass and object, named after the biome.
  void writeBiome(String const& biome, String const& block, int id) {
    source.write(biome + ".biome", Json(JsonObject{{"name", biome}, {"friendlyName", biome}, {"mainBlock", block},
        {"surfacePlaceables", JsonObject{
          {"grassMod", JsonArray{biome + "grass"}}, {"grassModDensity", 1},
          {"items", JsonArray{JsonObject{
            {"mode", "floor"}, {"type", "object"},
            {"distribution", JsonObject{{"type", "random"}, {"blockProbability", 0.5}}},
            {"objectSets", JsonArray{JsonObject{{"pool", JsonArray{JsonArray{1, biome + "object"}}}}}}}}}}}}).printJson());
    Json damageTable = JsonObject{{"damageFactors", JsonObject()}, {"damageRecovery", 1}};
    source.write(block + ".material", Json(JsonObject{{"materialName", block}, {"materialId", id},
        {"category", "fixture"}, {"damageTable", damageTable}}).printJson());
    source.write(biome + ".matmod", Json(JsonObject{{"modName", biome + "grass"}, {"modId", id},
        {"damageTable", damageTable}}).printJson());
    source.write(biome + ".object", Json(JsonObject{{"objectName", biome + "object"}, {"biomePlaced", true},
        {"hasObjectItem", false}, {"damageTable", damageTable},
        {"orientations", JsonArray{JsonObject{{"image", ""}, {"anchors", JsonArray{"bottom"}}}}}}).printJson());
  }

  // Solid ground, or ground up to OpenSurfaceY with air above it.
  void createTerrestrialWorld(bool openSurface = false) {
    TerrestrialWorldParameters::TerrestrialRegion region;
    region.biome = "oldbiome";
    region.blockSelector = openSurface ? "surface" : "solid";
    for (auto selector : {&region.fgCaveSelector, &region.bgCaveSelector, &region.fgOreSelector, &region.bgOreSelector, &region.subBlockSelector})
      *selector = "none";
    auto layer = [&](int bottom) {
      TerrestrialWorldParameters::TerrestrialLayer result{};
      result.layerMinHeight = bottom;
      result.layerBaseHeight = openSurface ? OpenSurfaceY : bottom;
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
    // Required in game configurations. Without it, columns on a region border have
    // no biome.
    parameters->blendSize = 30;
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
    // The universe server always sets one, and the sky needs it.
    server->setReferenceClock(make_shared<Clock>());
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

  // Preview off: generateRegion only queues. The generation thread finishes it.
  bool waitForRegion(RectI const& region) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
      if (regionActive(region))
        return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
  }

  StringList objectsIn(RectI const& region) {
    StringList objects;
    server->lockLogicalWindowLive();
    // The query also finds objects next to the region.
    for (auto const& object : server->query<Object>(RectF(region))) {
      if (region.contains(object->tilePosition()))
        objects.append(strf("{} at {}", object->name(), object->tilePosition()));
    }
    server->unlockLogicalWindowLive();
    objects.sort();
    return objects;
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
  ASSERT_TRUE(waitForRegion(surroundingsAt(1000)));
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
    server->generateRegion(surroundingsAt(1000).padded(Vec2I(ZoneWidth, 0)));
  });
  ASSERT_TRUE(waitForRegion(surroundingsAt(1000).padded(Vec2I(ZoneWidth, 0))));
  expectGround(zoneAt(1000).padded(Vec2I(ZoneWidth, 0)), "newblock");
  expectTilesFollowTheTemplate(surroundingsAt(1000).padded(Vec2I(ZoneWidth, 0)));
}

TEST_F(LogicalWindowTerraformTest, StoredTerraformSectorsCompleteAfterReopening) {
  setPreview(false);
  createTerrestrialWorld();
  server->generateRegion(surroundingsAt(1000));
  server->addBiomeRegion({1000, SurfaceY}, "newbiome", "none", ZoneWidth);
  server->generateRegion(surroundingsAt(1000));
  ASSERT_TRUE(waitForRegion(surroundingsAt(1000)));
  expectGround(zoneAt(1000), "newblock");

  setPreview(true);
  requireReturns("Entering a zone stored before it was terraformed", [&] {
    reopenWorld();
    server->generateRegion(surroundingsAt(1000));
  });
  ASSERT_TRUE(waitForRegion(surroundingsAt(1000)));
  expectGround(zoneAt(1000), "newblock");
  expectTilesFollowTheTemplate(surroundingsAt(1000));
}

// Terraforming reads biomeTransition from stored tiles to choose where biome
// items go, so a stored sector must keep it. This holds without the preview too.
TEST_F(LogicalWindowTerraformTest, StoredTilesKeepEveryField) {
  setPreview(false);
  createTerrestrialWorld();
  server->addBiomeRegion({1000, SurfaceY}, "newbiome", "none", ZoneWidth);
  server->generateRegion(surroundingsAt(1000));
  ASSERT_TRUE(waitForRegion(surroundingsAt(1000)));
  auto region = surroundingsAt(1000);
  unsigned transitions = 0;
  for (int x = region.xMin(); x < region.xMax(); ++x)
    transitions += server->getServerTile({x, SurfaceY}).biomeTransition;
  EXPECT_GT(transitions, 0u);
  EXPECT_LT(transitions, (unsigned)region.width());
  auto before = tilesOf(region);
  reopenWorld();
  server->generateRegion(region);
  ASSERT_TRUE(waitForRegion(region));
  EXPECT_EQ(before, tilesOf(region));
}

// The sequence of /objects/terraformer/terraformer.lua, in the turn of the world
// thread that runs scripts: add the biome, expand it several times, then change
// the planet. It waits for pregenerate* before each biome change.
TEST_F(LogicalWindowTerraformTest, PregenerateFinishesAfterEachChange) {
  constexpr int Expansions = 4;
  constexpr int FinalWidth = ZoneWidth + Expansions * 16;
  setPreview(true);
  std::atomic<int> expansions{-1};
  std::atomic<bool> finished{false};
  requireReturns("Creating the world", [&] { createTerrestrialWorld(); });
  Vec2I position(1000, SurfaceY);
  RectI finalZone = zoneAt(1000).padded(Vec2I((FinalWidth - ZoneWidth) / 2, 0));
  thread->setUpdateAction([&](WorldServerThread*, WorldServer* world) {
    if (expansions < 0) {
      if (world->pregenerateAddBiome(position, ZoneWidth)) {
        world->addBiomeRegion(position, "newbiome", "none", ZoneWidth);
        expansions = 0;
      }
    } else if (expansions < Expansions) {
      int width = ZoneWidth + (expansions + 1) * 16;
      if (world->pregenerateExpandBiome(position, width)) {
        world->expandBiomeRegion(position, width);
        ++expansions;
        if (expansions == Expansions) {
          world->setPlanetType("newfixture", "newbiome");
          world->setLayerEnvironmentBiome(position);
        }
      }
    } else if (world->signalRegion(finalZone.padded(WorldSectorSize))) {
      finished = true;
    }
  });
  thread->start();
  EXPECT_TRUE(waitFor([&] { return finished.load(); })) << "stopped after " << expansions << " expansions";
  EXPECT_FALSE(thread->serverErrorOccurred());
  requireReturns("Stopping the world", [&] { thread->stop(); });
  auto world = server->worldTemplate();
  EXPECT_EQ(world->worldParameters()->typeName, "newfixture");
  auto environment = world->environmentBiome(position[0], position[1]);
  ASSERT_TRUE(environment);
  EXPECT_EQ(environment->baseName, "newbiome");
  expectGround(finalZone, "newblock");
  expectTilesFollowTheTemplate(finalZone.padded(WorldSectorSize));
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
      ASSERT_TRUE(waitForRegion(surroundingsAt(1000)));
      server->addBiomeRegion({1000, SurfaceY}, "newbiome", "none", ZoneWidth);
      server->generateRegion(surroundingsAt(1000));
      ASSERT_TRUE(waitForRegion(surroundingsAt(1000)));
      tiles.append(tilesOf(surroundingsAt(1000)));
      thread.reset();
      server.reset();
    });
  }
  EXPECT_FALSE(tiles[0].empty());
  EXPECT_EQ(tiles[0], tiles[1]);
}

// A sector can have its tiles before its entities and its neighbors. The biome
// is only reapplied with all of them, or old objects and wrong grass remain.
TEST_F(LogicalWindowTerraformTest, StoredSurfaceTerraformsWithItsNeighborsAndObjects) {
  setPreview(false);
  createTerrestrialWorld(true);
  Vec2I position(1000, SurfaceY);
  RectI around = RectI::withCenter({1000, OpenSurfaceY}, {ZoneWidth * 3, ZoneWidth * 2});
  RectI zone = RectI::withCenter({1000, OpenSurfaceY}, {ZoneWidth - 4, 32});
  server->generateRegion(around);
  ASSERT_TRUE(waitForRegion(around));
  auto before = objectsIn(zone);
  ASSERT_FALSE(before.empty());
  server->addBiomeRegion(position, "newbiome", "none", ZoneWidth);
  auto stored = thread->readChunks();
  thread.reset();
  server.reset();

  List<ByteArray> tiles;
  List<StringList> objects;
  for (bool preview : {false, true}) {
    setPreview(preview);
    requireReturns("Entering a stored surface", [&] {
      adoptWorld(make_shared<WorldServer>(stored));
      server->generateRegion(around);
      ASSERT_TRUE(waitForRegion(around));
    });
    auto grass = root->materialDatabase()->modId("newbiomegrass");
    for (int x = zone.xMin(); x < zone.xMax(); ++x)
      EXPECT_EQ(server->getServerTile({x, OpenSurfaceY - 1}).foregroundMod, grass) << "at x = " << x;
    for (auto const& object : objectsIn(zone))
      EXPECT_TRUE(object.beginsWith("newbiomeobject")) << object.utf8Ptr();
    tiles.append(tilesOf(around));
    objects.append(objectsIn(around));
    requireReturns("Closing the world", [&] {
      thread.reset();
      server.reset();
    });
  }
  EXPECT_NE(objects[0], before);
  EXPECT_EQ(objects[0], objects[1]);
  EXPECT_EQ(tiles[0], tiles[1]);
}
