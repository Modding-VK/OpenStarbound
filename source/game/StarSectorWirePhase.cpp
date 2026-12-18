#include "StarSectorWirePhase.hpp"
#include "StarSet.hpp"
#include "StarAlgorithm.hpp"

namespace Star {

namespace {
  bool nodeLess(PhaseInput const& a, PhaseInput const& b) {
    if (a.sector.sx != b.sector.sx)
      return a.sector.sx < b.sector.sx;
    if (a.sector.sy != b.sector.sy)
      return a.sector.sy < b.sector.sy;
    if (a.tile[0] != b.tile[0])
      return a.tile[0] < b.tile[0];
    if (a.tile[1] != b.tile[1])
      return a.tile[1] < b.tile[1];
    return a.entityId < b.entityId;
  }

  bool previousLevel(PhaseInput const& node, size_t inputIndex) {
    if (inputIndex < node.previousInputs.size())
      return node.previousInputs[inputIndex];
    return false;
  }
}

PhaseResult runPhase(
    List<PhaseInput> nodes,
    SectorWirePublish const& previous,
    PhaseBorderFn border,
    WirePeerFill* peerFill) {
  PhaseResult result;
  result.publish.step = previous.step;

  nodes.sort(nodeLess);

  HashSet<SectorIndex> batchSectors;
  for (auto const& n : nodes)
    batchSectors.add(n.sector);

  // Phase A — publish current outputs; first writer wins per tile (lowest entityId via sort).
  for (auto const& n : nodes) {
    if (result.publish.outputs.contains(n.tile)) {
      ++result.duplicateTile;
      continue;
    }
    List<OutputPin> pins;
    for (bool level : n.currentOutputs)
      pins.append(OutputPin{level});
    result.publish.outputs[n.tile] = std::move(pins);

    // Peers empty / stale until etapa 3b.
    List<WirePeerSlot> emptyIn;
    for (size_t i = 0; i < n.inputsByNode.size(); ++i)
      emptyIn.append(WirePeerSlot{});
    result.publish.inputPeers[n.tile] = std::move(emptyIn);
    List<WirePeerSlot> emptyOut;
    for (size_t i = 0; i < n.currentOutputs.size(); ++i)
      emptyOut.append(WirePeerSlot{});
    result.publish.outputPeers[n.tile] = std::move(emptyOut);
  }

  if (peerFill)
    peerFill->fill(result.publish, nodes);

  // Phase B — OR inputs from this run's publish only.
  for (auto const& n : nodes) {
    for (size_t i = 0; i < n.inputsByNode.size(); ++i) {
      bool acc = false;
      bool anyStale = false;
      size_t saw = 0;

      for (auto const& conn : n.inputsByNode[i]) {
        SectorIndex remoteSector = sectorIndexForTile(conn.entityLocation);
        bool inBatch = batchSectors.contains(remoteSector);
        bool evaluable = inBatch && border(remoteSector);
        if (!evaluable) {
          anyStale = true;
          continue;
        }

        auto const* pins = result.publish.outputs.ptr(conn.entityLocation);
        if (!pins) {
          anyStale = true;
          continue;
        }
        if (conn.nodeIndex >= pins->size()) {
          anyStale = true;
          continue;
        }
        acc = acc || (*pins)[conn.nodeIndex].level;
        ++saw;
      }

      bool level = false;
      bool stale = false;
      if (saw > 0 && !anyStale) {
        level = acc;
        stale = false;
      } else if (anyStale && saw == 0) {
        level = previousLevel(n, i);
        stale = true;
      } else {
        // Mixed live + stale: keep OR of live tips, mark stale.
        level = acc;
        stale = true;
      }

      bool prev = previousLevel(n, i);
      bool changed = level != prev;
      if (changed) {
        InputChange ch;
        ch.entityId = n.entityId;
        ch.tile = n.tile;
        ch.nodeIndex = (uint16_t)i;
        ch.level = level;
        ch.stale = stale;
        result.changes.append(std::move(ch));
      }
    }
  }

  return result;
}

bool includeResidualOutputSnapshot(bool producerSectorOwned, bool producerRegionKnown) {
  return !producerSectorOwned && producerRegionKnown;
}

void mergeResidualOutputSnapshots(List<PhaseInput>& nodes, List<PhaseInput> const& residualOutputs) {
  HashSet<Vec2I> tiles;
  for (auto const& n : nodes)
    tiles.add(n.tile);
  for (auto extra : residualOutputs) {
    if (extra.currentOutputs.empty())
      continue;
    if (tiles.contains(extra.tile))
      continue;
    tiles.add(extra.tile);
    extra.inputsByNode.clear();
    extra.previousInputs.clear();
    nodes.append(std::move(extra));
  }
}

}
