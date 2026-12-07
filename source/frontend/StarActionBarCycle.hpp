#pragma once

#include "StarInventoryTypes.hpp"
#include "StarMathCommon.hpp"

namespace Star {

// Contiguous custom ActionBar cycle for wheel / agentCycle / pad LB/RB.
// Visits CustomBarIndex 0..customCount-1 in order (vanilla: 0→1→2→3→4→5→0).
// Essentials are not interleaved — use number keys / essentialCycle / agentSelectEssential.
// "Halves" in docs = visual left (0..N/2) then right (N/2..N) in one continuous run.
inline SelectedActionBarLocation cycleCustomBarIndexes(
    SelectedActionBarLocation const& abl, int delta, int customCount) {
  if (delta == 0 || customCount <= 0)
    return abl;

  int index = 0;
  if (auto cbi = abl.ptr<CustomBarIndex>()) {
    index = pmod((int)*cbi + delta, customCount);
  } else if (abl.is<EssentialItem>()) {
    // Leave essentials toward the nearer custom half edge, then continue contiguous.
    int half = customCount / 2;
    index = delta > 0 ? half : (half > 0 ? half - 1 : 0);
  } else {
    index = delta > 0 ? 0 : customCount - 1;
  }
  return SelectedActionBarLocation((CustomBarIndex)index);
}

}
