#pragma once

#include "StarSectorNodeRead.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarSectorStepDriver.hpp"

#include <cstdint>

namespace Star {

// F5c / W-object-tick-binder — planTicks → scripts hook costura (etapas 4/5).
// Cap KEEP: regionalSimOff ⇒ never planTicks / never updateCount (oracle identical).
// Harness-only: updateCount dublê · ¬Object · ¬WorldServer · ¬StarObject.cpp.
// NodeRead snapshot is test-owned; selectInput path proves etapa 5 without Object.cpp.

struct SectorObjectTickBinder {
  List<SectorObjectTickInput> objects;
  AllowlistView allow;
  SectorObjectTickPlan last;
  HashMap<int64_t, uint32_t> updateCount;
  SectorNodeRead nodeRead; // publish from prior Fase B (immutable during scripts)
  uint32_t planTicksCalls = 0;
  uint32_t nodeMapReads = 0;
  // Cap KEEP: true ⇒ selectInput never touches nodeRead (N6).
  bool nodeReadModeOff = true;
  bool regionalSimOff = false;
  bool ran = false;
};

// Generic fixture (source/relay/sink names · ¬mod symbols).
SectorObjectTickInput objectTickFixture(
    int64_t entityId, String name, Vec2I tile, bool master = true, bool tileFinite = true);

// Cap KEEP: regionalSimOff → no-op. Else planTicks + ++updateCount per admitted id.
void objectTickRunScripts(SectorObjectTickBinder& b);

// Read prior publish for an admitted object during scripts (etapa 5 harness).
// Increments nodeMapReads only when nodeReadModeOff is false.
bool objectTickReadInput(SectorObjectTickBinder& b, Vec2I tile, uint16_t node, bool* staleOut);

List<SectorTickBatch> const& objectTickBatches(SectorObjectTickBinder const& b);
SkipSet const& objectTickSkip(SectorObjectTickBinder const& b);
uint32_t objectTickUpdateCount(SectorObjectTickBinder const& b, int64_t entityId);

// Wire hooks.scripts only (phase / batch remain caller-owned).
void objectTickBindStepHooks(SectorStepHooks& hooks, SectorObjectTickBinder& binder);

}
