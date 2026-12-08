#pragma once

#include "StarInventoryTypes.hpp"
#include "StarMathCommon.hpp"

namespace Star {

// Wheel / agentCycle / pad L1·R1 ActionBar cycle with essentials mid-bar
// (vanilla interleaved): custom[0..N/2) → EssentialItem×4 → custom[N/2..N) → wrap.
// Example N=6: 0,1,2 → BeamAxe,WireTool,PaintTool,InspectionTool → 3,4,5 → 0…
inline SelectedActionBarLocation cycleCustomBarIndexes(
    SelectedActionBarLocation const& abl, int delta, int customCount) {
  if (delta == 0 || customCount <= 0)
    return abl;

  int half = customCount / 2;
  int total = customCount + (int)EssentialItemCount;
  int index = 0;
  if (!abl) {
    index = delta > 0 ? 0 : total - 1;
  } else if (auto cbi = abl.ptr<CustomBarIndex>()) {
    if (*cbi < half)
      index = *cbi;
    else
      index = *cbi + (int)EssentialItemCount;
  } else {
    index = half + (int)abl.get<EssentialItem>();
  }

  index = pmod(index + delta, total);

  if (index < half)
    return SelectedActionBarLocation((CustomBarIndex)index);
  if (index < half + (int)EssentialItemCount)
    return SelectedActionBarLocation((EssentialItem)(index - half));
  return SelectedActionBarLocation((CustomBarIndex)(index - (int)EssentialItemCount));
}

}
