#pragma once

#include "StarGameTypes.hpp"
#include "StarSet.hpp"

namespace Star {

// OT-502 Opção A — dirty late-output re-pass after owner Fase A/B.
// Cap KEEP: marking inactive by default; no-op until a WorldServer begins a window.
// Each WorldServer owns one LateOutputMarking. The skip set and dirty set stay
// on that world's update stack; they are not stored in process-wide pointers.

using LateOutputDirtySet = HashSet<EntityId>;

class LateOutputMarking {
public:
  // sectorOwnedSkip and dirty must outlive the window (WorldServer::update locals).
  void begin(HashSet<EntityId> const* sectorOwnedSkip, LateOutputDirtySet* dirty);
  void end();
  bool active() const;

  // No-op when inactive. Marks id only if present in this window's sectorOwnedSkip.
  void note(EntityId entityId);

private:
  bool m_active = false;
  HashSet<EntityId> const* m_sectorOwnedSkip = nullptr;
  LateOutputDirtySet* m_dirty = nullptr;
};

// Ends the window when WorldServer::update leaves, including on exception,
// so the marking object does not keep pointers into destroyed locals.
class LateOutputMarkingScope {
public:
  explicit LateOutputMarkingScope(LateOutputMarking& marking);
  ~LateOutputMarkingScope();

  LateOutputMarkingScope(LateOutputMarkingScope const&) = delete;
  LateOutputMarkingScope& operator=(LateOutputMarkingScope const&) = delete;

private:
  LateOutputMarking* m_marking;
};

// Drain gate: owner phase path + wiringUpdate + non-empty dirty.
bool shouldRunLateOutputRepass(
    bool ownerPhaseABPath, bool wiringUpdateThisStep, LateOutputDirtySet const& dirty);

}
