#pragma once

#include "StarSectorObjectTick.hpp"
#include "StarJson.hpp"
#include "StarString.hpp"
#include "StarList.hpp"

namespace Star {

// Etapa 5b — spawn/place/break as intents (pure). No StarLocalWorldApi.hpp edits.

enum class SpawnIntentKind : uint8_t { SpawnItem, PlaceObject, BreakObject };

struct SectorSpawnIntent {
  uint64 step = 0;
  int64 sourceEntityId = 0;
  SectorIndex sourceSector;
  SpawnIntentKind kind = SpawnIntentKind::SpawnItem;
  Vec2I tile;
  String itemName;
  uint32 count = 1;
  Json options;
};

struct IntentQueue {
  List<SectorSpawnIntent> items;
  uint32 rejected = 0;
  uint32 capPerSource = 64; // production default; tests set 2
};

bool enqueueSpawnIntent(IntentQueue& q, SectorSpawnIntent intent);
List<SectorSpawnIntent> drainSpawnIntent(IntentQueue& q);

// modeOff / !admitted → worldFn; admitted on → queue only.
template <typename WorldFn>
void dispatchSpawn(
    bool modeOff, bool admitted, SectorSpawnIntent intent, WorldFn worldFn, IntentQueue& queue) {
  if (modeOff || !admitted) {
    worldFn(intent);
    return;
  }
  enqueueSpawnIntent(queue, std::move(intent));
}

}
