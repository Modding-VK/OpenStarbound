#pragma once

#include "StarMaybe.hpp"
#include "StarWorldGenerationEffectBoundary.hpp"

namespace Star {

// MOD-01 production call-site gate: consult the effect-boundary catalog before
// running an already-classified operation. Diagnostic-only refusal — does not
// publish, invoke Lua, or normalize audited defaults. Returns nothing when the
// role is refused for the catalog id.
template <typename Fn>
auto worldGenerationEffectCallSite(char const* id, WorldGenerationEffectExecutionRole role, Fn&& fn)
    -> Maybe<decltype(fn())> {
  if (!worldGenerationEffectBoundaryAllows(id, role))
    return {};
  return fn();
}

inline WorldGenerationEffectBoundaryDecision worldGenerationEffectCallSiteDecide(
    char const* id, WorldGenerationEffectExecutionRole role) {
  return worldGenerationEffectBoundaryDecide(id, role);
}

}
