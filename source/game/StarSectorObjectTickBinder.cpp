#include "StarSectorObjectTickBinder.hpp"

namespace Star {

SectorObjectTickInput objectTickFixture(
    int64_t entityId, String name, Vec2I tile, bool master, bool tileFinite) {
  SectorObjectTickInput o;
  o.entityId = entityId;
  o.type = EntityType::Object;
  o.master = master;
  o.tile = tile;
  o.tileFinite = tileFinite;
  o.name = std::move(name);
  o.worldStep = 1;
  return o;
}

void objectTickRunScripts(SectorObjectTickBinder& b) {
  if (b.regionalSimOff)
    return;

  ++b.planTicksCalls;
  b.last = planTicks(b.objects, b.allow);
  for (auto const& batch : b.last.batches) {
    for (auto id : batch.ids) {
      uint32_t& n = b.updateCount[id];
      ++n;
    }
  }
  b.ran = true;
}

bool objectTickReadInput(SectorObjectTickBinder& b, Vec2I tile, uint16_t node, bool* staleOut) {
  return selectInput(b.nodeReadModeOff,
      [&]() {
        if (staleOut)
          *staleOut = false;
        return false;
      },
      [&]() {
        ++b.nodeMapReads;
        return readInput(b.nodeRead, tile, node, staleOut);
      });
}

List<SectorTickBatch> const& objectTickBatches(SectorObjectTickBinder const& b) {
  return b.last.batches;
}

SkipSet const& objectTickSkip(SectorObjectTickBinder const& b) {
  return b.last.skip;
}

uint32_t objectTickUpdateCount(SectorObjectTickBinder const& b, int64_t entityId) {
  if (auto const* n = b.updateCount.ptr(entityId))
    return *n;
  return 0;
}

void objectTickBindStepHooks(SectorStepHooks& hooks, SectorObjectTickBinder& binder) {
  hooks.scripts = [&binder]() { objectTickRunScripts(binder); };
}

}
