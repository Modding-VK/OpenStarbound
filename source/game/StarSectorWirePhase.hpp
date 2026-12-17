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

}
