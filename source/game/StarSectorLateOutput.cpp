#include "StarSectorLateOutput.hpp"

namespace Star {

namespace {
  bool s_lateOutputMarkingActive = false;
  HashSet<EntityId> const* s_sectorOwnedSkip = nullptr;
  LateOutputDirtySet* s_dirty = nullptr;
}

void beginLateOutputMarking(HashSet<EntityId> const* sectorOwnedSkip, LateOutputDirtySet* dirty) {
  s_sectorOwnedSkip = sectorOwnedSkip;
  s_dirty = dirty;
  s_lateOutputMarkingActive = sectorOwnedSkip && dirty;
}

void endLateOutputMarking() {
  s_lateOutputMarkingActive = false;
  s_sectorOwnedSkip = nullptr;
  s_dirty = nullptr;
}

bool lateOutputMarkingActive() {
  return s_lateOutputMarkingActive;
}

void noteLateOutputChange(EntityId entityId) {
  if (!s_lateOutputMarkingActive || !s_sectorOwnedSkip || !s_dirty)
    return;
  if (!s_sectorOwnedSkip->contains(entityId))
    return;
  s_dirty->add(entityId);
}

bool shouldRunLateOutputRepass(
    bool ownerPhaseABPath, bool wiringUpdateThisStep, LateOutputDirtySet const& dirty) {
  return ownerPhaseABPath && wiringUpdateThisStep && !dirty.empty();
}

}
