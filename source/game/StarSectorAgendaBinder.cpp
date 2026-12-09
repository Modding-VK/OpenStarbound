#include "StarSectorAgendaBinder.hpp"

namespace Star {

void agendaRunSchedule(SectorAgendaBinder& b) {
  b.last = schedule(b.input);
  b.phaseAWave.clear();
  for (auto const& cs : b.last) {
    for (int64_t id : cs.localTick)
      b.phaseAWave.append(id);
  }
  b.ran = true;
}

List<int64_t> const& agendaPhaseAWave(SectorAgendaBinder const& b) {
  return b.phaseAWave;
}

SchedNode agendaFixtureNode(int64_t entityId,
    int32_t sx,
    int32_t sy,
    int32_t tileX,
    int32_t tileY,
    int32_t regionX,
    int32_t regionY) {
  SchedNode n;
  n.entityId = entityId;
  n.sector = SectorIndex{sx, sy};
  n.tile = Vec2I(tileX, tileY);
  n.regionX = regionX;
  n.regionY = regionY;
  return n;
}

void agendaBindStepHooks(SectorStepHooks& hooks, SectorAgendaBinder& binder) {
  hooks.schedule = [&binder]() { agendaRunSchedule(binder); };
  hooks.phaseA = [&binder]() {
    // Wave materialised by schedule; phaseA hook is the consume point.
    (void)agendaPhaseAWave(binder);
  };
}

}
