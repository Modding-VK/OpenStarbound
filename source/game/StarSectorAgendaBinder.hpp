#pragma once

#include "StarSectorComponentSchedule.hpp"
#include "StarSectorStepDriver.hpp"

namespace Star {

// W-agenda-binder — schedule → FaseA wave costura (etapa 9 / gap9).
// Cap KEEP: empty input / schedule never run ⇒ empty phaseAWave (oracle identical).
// ¬WorldServer · ¬WireProcessor · ¬edit ComponentSchedule / StepDriver algorithms.

struct SectorAgendaBinder {
  ScheduleInput input;
  List<ComponentSchedule> last;
  List<int64_t> phaseAWave; // localTick ids, component order from schedule()
  bool ran = false;
};

// schedule hook: run schedule(input), flatten localTicks into phaseAWave.
void agendaRunSchedule(SectorAgendaBinder& b);

// phaseA consumer: wave for this wiring step (empty until agendaRunSchedule).
List<int64_t> const& agendaPhaseAWave(SectorAgendaBinder const& b);

// Generic fixture node (no mod / object names).
SchedNode agendaFixtureNode(int64_t entityId,
    int32_t sx,
    int32_t sy,
    int32_t tileX,
    int32_t tileY,
    int32_t regionX = 0,
    int32_t regionY = 0);

// Wire binder into SectorStepHooks (batch stays caller-owned; schedule+phaseA here).
void agendaBindStepHooks(SectorStepHooks& hooks, SectorAgendaBinder& binder);

}
