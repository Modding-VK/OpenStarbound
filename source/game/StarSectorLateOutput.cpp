#include "StarSectorLateOutput.hpp"

namespace Star {

void LateOutputMarking::begin(HashSet<EntityId> const* sectorOwnedSkip, LateOutputDirtySet* dirty) {
  m_sectorOwnedSkip = sectorOwnedSkip;
  m_dirty = dirty;
  m_active = sectorOwnedSkip && dirty;
}

void LateOutputMarking::end() {
  m_active = false;
  m_sectorOwnedSkip = nullptr;
  m_dirty = nullptr;
}

bool LateOutputMarking::active() const {
  return m_active;
}

void LateOutputMarking::note(EntityId entityId) {
  if (!m_active || !m_sectorOwnedSkip || !m_dirty)
    return;
  if (!m_sectorOwnedSkip->contains(entityId))
    return;
  m_dirty->add(entityId);
}

LateOutputMarkingScope::LateOutputMarkingScope(LateOutputMarking& marking)
  : m_marking(&marking) {}

LateOutputMarkingScope::~LateOutputMarkingScope() {
  m_marking->end();
}

bool shouldRunLateOutputRepass(
    bool ownerPhaseABPath, bool wiringUpdateThisStep, LateOutputDirtySet const& dirty) {
  return ownerPhaseABPath && wiringUpdateThisStep && !dirty.empty();
}

}
