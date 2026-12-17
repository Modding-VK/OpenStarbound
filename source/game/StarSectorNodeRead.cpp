#include "StarSectorNodeRead.hpp"

namespace Star {

bool readInput(SectorNodeRead const& r, Vec2I tile, uint16_t node, bool* staleOut) {
  auto* levels = r.inputLevel.ptr(tile);
  if (!levels || (size_t)node >= levels->size()) {
    if (staleOut)
      *staleOut = true;
    return false;
  }
  bool stale = true;
  if (auto* stales = r.inputStale.ptr(tile)) {
    if ((size_t)node < stales->size())
      stale = (*stales)[node];
  }
  if (staleOut)
    *staleOut = stale;
  return (*levels)[node];
}

bool readOwnOutput(List<bool> const& localOutputs, uint16_t node) {
  if ((size_t)node >= localOutputs.size())
    return false;
  return localOutputs[node];
}

bool hasPublishedInput(SectorNodeRead const& r, Vec2I tile, uint16_t node) {
  auto* levels = r.inputLevel.ptr(tile);
  return levels && (size_t)node < levels->size();
}

bool readInputColdStart(SectorNodeRead const& r, Vec2I tile, uint16_t node, bool localLevel,
    bool* staleOut) {
  if (!hasPublishedInput(r, tile, node)) {
    // Cold-start / never published into the sector-owned prior (#331 residual).
    if (staleOut)
      *staleOut = false;
    return localLevel;
  }
  return readInput(r, tile, node, staleOut);
}

void seedNodeReadFromPrior(SectorNodeRead& accum, SectorNodeRead const& prior) {
  accum = prior;
}

void writeNodeLevel(SectorNodeRead& dst, Vec2I tile, uint16_t node, bool level, bool stale) {
  auto& levels = dst.inputLevel[tile];
  auto& stales = dst.inputStale[tile];
  if (levels.size() <= node)
    levels.resize(node + 1, false);
  if (stales.size() <= node)
    stales.resize(node + 1, true);
  levels[node] = level;
  stales[node] = stale;
}

}
