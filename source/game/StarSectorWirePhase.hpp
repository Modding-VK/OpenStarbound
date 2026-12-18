#pragma once

#include "StarSectorWirePublish.hpp"

#include <functional>

namespace Star {

// Optional peer fill (etapa 3b). Null in etapa 2 tests.
class WirePeerFill {
public:
  virtual ~WirePeerFill() = default;
  virtual void fill(SectorWirePublish& publish, List<PhaseInput> const& nodes) = 0;
};

// Distinct from StarSectorWireBorder.hpp::BorderFn (BorderDecision).
using PhaseBorderFn = std::function<bool(SectorIndex)>;

PhaseResult runPhase(
    List<PhaseInput> nodes,
    SectorWirePublish const& previous,
    PhaseBorderFn border,
    WirePeerFill* peerFill = nullptr);

// ORDER-C: publish a WT residual's current outputs into the same Phase A batch
// as the sector-owned consumers. Input lists are cleared so Phase B does not
// emit InputChange for the residual (its script stays on the world thread).
// Tiles already present, and residuals with no output pins, are skipped.
void mergeResidualOutputSnapshots(List<PhaseInput>& nodes, List<PhaseInput> const& residualOutputs);

// WT residual outputs join the consumer phase when the producer is not
// sector-owned and its region is known. The 2×2 region is not compared:
// a Container/ITD in another region still publishes output pins. Sector-owned
// producers stay on their own phase.
bool includeResidualOutputSnapshot(bool producerSectorOwned, bool producerRegionKnown);

}
