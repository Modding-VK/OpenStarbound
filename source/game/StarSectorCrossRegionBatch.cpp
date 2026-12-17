#include "StarSectorCrossRegionBatch.hpp"
#include "StarMap.hpp"
#include "StarSet.hpp"

namespace Star {


BatchResult apply(List<OutboxDump> dumps, PresenceFn presence, HandlerFn handler) {
  BatchResult result;

  dumps.sort([](OutboxDump const& a, OutboxDump const& b) {
    if (a.sourceRegionX != b.sourceRegionX)
      return a.sourceRegionX < b.sourceRegionX;
    return a.sourceRegionY < b.sourceRegionY;
  });

  // Flatten with arrival order across sorted dumps.
  struct OrderedItem {
    BatchItem item;
    size_t arrival = 0;
  };
  List<OrderedItem> flat;
  size_t arrival = 0;
  for (auto const& dump : dumps) {
    for (auto const& bi : dump.items) {
      OrderedItem oi;
      oi.item = bi;
      oi.arrival = arrival++;
      flat.append(std::move(oi));
    }
  }

  // Group by target sector.
  HashMap<SectorIndex, List<OrderedItem>> bySector;
  List<SectorIndex> sectors;
  for (auto& oi : flat) {
    SectorIndex t = oi.item.call.targetSector;
    if (!bySector.contains(t))
      sectors.append(t);
    bySector[t].append(std::move(oi));
  }
  sectors.sort();

  HashSet<int64_t> dirtySeen;

  for (SectorIndex sector : sectors) {
    auto& items = bySector[sector];
    items.sort([](OrderedItem const& a, OrderedItem const& b) {
      if (a.item.componentId != b.item.componentId)
        return a.item.componentId < b.item.componentId;
      return a.arrival < b.arrival;
    });

    SectorPresence p = presence(sector);
    bool active = p == SectorPresence::Active;

    for (auto const& oi : items) {
      CallReply reply;
      reply.step = oi.item.call.step;
      reply.sourceId = oi.item.call.sourceId;
      reply.targetId = oi.item.call.targetId;

      if (!active) {
        reply.dropped = true;
        ++result.dropped;
        result.replies.append(std::move(reply));
        continue;
      }

      HandlerOutcome out = handler(oi.item.call);
      ++result.applied;
      if (out.requestedSchedule)
        ++result.scheduleCalls;
      reply.value = std::move(out.value);
      reply.dropped = false;
      result.replies.append(std::move(reply));

      if (out.dirtiedOutput && !dirtySeen.contains(oi.item.call.targetId)) {
        dirtySeen.add(oi.item.call.targetId);
        result.dirtyOutputs.append(oi.item.call.targetId);
      }
    }
  }

  return result;
}

}
