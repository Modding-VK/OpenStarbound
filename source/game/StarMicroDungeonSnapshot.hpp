#pragma once

#include "StarDungeonGenerator.hpp"
#include "StarWorldGeneration.hpp"
#include "StarWorldGenerationMemoryEstimate.hpp"
#include "StarWorldServer.hpp"
#include "StarWorldTemplate.hpp"

namespace Star {

// One facade call recorded while the factory ran on a private snapshot.
// The owner replays these on the live world, in the same order.
struct MicroDungeonJournalEntry {
  enum class Kind : uint8_t {
    MarkRegion,
    MarkTerrain,
    MarkSpace,
    ForegroundMaterial,
    BackgroundMaterial,
    ForegroundMod,
    BackgroundMod,
    PlaceObject,
    PlaceVehicle,
    SurfaceBiomeItems,
    BiomeTree,
    AddDrop,
    SpawnNpc,
    SpawnStagehand,
    Liquid,
    PlayerStart,
    WireGroup,
    TileProtection,
    DungeonId,
    ClearTileEntities
  };

  Kind kind = Kind::MarkRegion;
  Vec2I position;
  Vec2F positionF;
  RectI region;
  PolyF poly;
  MaterialId material = EmptyMaterialId;
  MaterialHue hue;
  MaterialColorVariant colorVariant = DefaultMaterialColorVariant;
  ModId mod = NoModId;
  String name;
  Direction direction = Direction::Right;
  Json parameters;
  ItemDescriptor item;
  LiquidStore liquid;
  List<Vec2I> wireGroup;
  DungeonId dungeonId = NoDungeonId;
  bool flag = false;
  Set<Vec2I> positions;
};

struct MicroDungeonFactoryPlanResult {
  bool generated = false;
  List<RectI> areas;
  Set<Vec2I> footprint;
};

struct MicroDungeonFactoryPlan {
  RectI bounds;
  Vec2I position;
  uint64_t seed = 0;
  String dungeonName;
  Maybe<WorldGenerationPlacementId> queuedPlacementId;
};

struct MicroDungeonFactoryCapture {
  WorldGeometry geometry;
  ServerTile defaultTile;
  float threatLevel = 0;
  bool tileProtectionEnabled = true;
  HashSet<DungeonId> protectedDungeonIds;
  HashMap<ServerTileSectorArray::Sector, shared_ptr<ServerTileSectorArray::Array>> sectors;
  HashMap<ServerTileSectorArray::Sector, uint64_t> revisions;
  HashSet<Vec2I> entityOccupied;
  struct CapturedTileEntity {
    Vec2I tilePosition;
    List<Vec2I> spaces;
    List<Vec2I> roots;
    List<Vec2I> anchors;
    bool object = false;
    bool plant = false;
  };
  List<CapturedTileEntity> tileEntities;
  WorldGenerationJsonSnapshotPtr templateStore;
  List<MicroDungeonFactoryPlan> plans;
  HashSet<WorldGenerationPlacementId> queuedPlacementIds;
};

struct MicroDungeonFactoryProduct {
  List<MicroDungeonFactoryPlanResult> results;
  List<MicroDungeonJournalEntry> journal;
  HashMap<ServerTileSectorArray::Sector, uint64_t> revisions;
  // Tiles after the factory ran on the snapshot. The live world receives these
  // in one install, and the journal is not replayed onto the live facade.
  HashMap<ServerTileSectorArray::Sector, shared_ptr<ServerTileSectorArray::Array>> sectors;
};

// Owner thread. Copies tiles, occupancy and protection. Does not run the factory.
MicroDungeonFactoryCapture captureMicroDungeonFactory(WorldServer* world, WorldStorage* worldStorage,
    WorldGenerationJsonSnapshotPtr templateStore, List<MicroDungeonFactoryPlan> plans,
    HashSet<WorldGenerationPlacementId> queuedPlacementIds);

// Worker thread. Runs MicroDungeonFactory::generate on the snapshot and records
// the facade calls. Does not touch WorldServer.
shared_ptr<MicroDungeonFactoryProduct> computeMicroDungeonFactories(MicroDungeonFactoryCapture capture);

// Owner thread. Applies the recorded facade calls to the live world.
void replayMicroDungeonJournal(DungeonGeneratorWorldFacade& facade, List<MicroDungeonJournalEntry> const& journal);

// Owner thread. Copies snapshot tiles into the live world and applies only the
// journal entries that create entities or other live state. Tile writes stay
// in the snapshot.
void installMicroDungeonProduct(WorldStorage* worldStorage, DungeonGeneratorWorldFacade& facade,
    MicroDungeonFactoryProduct const& product);

}
