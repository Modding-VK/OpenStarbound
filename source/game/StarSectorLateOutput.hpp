#pragma once

#include "StarGameTypes.hpp"
#include "StarSet.hpp"

namespace Star {

// OT-502 Opção A — dirty late-output re-pass after owner Fase A/B.
// Cap KEEP: marking inactive by default; no-op until WorldServer begins a window.

using LateOutputDirtySet = HashSet<EntityId>;

// Begin marking: late setOutputNodeLevel on sector-owned ids appends to *dirty.
// sectorOwnedSkip and dirty must outlive the window (WorldServer::update locals).
void beginLateOutputMarking(HashSet<EntityId> const* sectorOwnedSkip, LateOutputDirtySet* dirty);
void endLateOutputMarking();
bool lateOutputMarkingActive();

// Cap KEEP no-op when inactive. Marks id only if present in sectorOwnedSkip.
void noteLateOutputChange(EntityId entityId);

// Drain gate: owner phase path + wiringUpdate + non-empty dirty.
bool shouldRunLateOutputRepass(
    bool ownerPhaseABPath, bool wiringUpdateThisStep, LateOutputDirtySet const& dirty);

}
