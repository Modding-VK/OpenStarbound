#include "StarSectorStepDriver.hpp"

namespace Star {

namespace {

void invoke(std::function<void()> const& fn) {
  if (fn)
    fn();
}

void record(SectorStepResult& out, SectorStepPhase phase) {
  out.phases.append(phase);
}

} // namespace

SectorStepResult runStep(SectorStepInput const& in, SectorStepHooks const& hooks) {
  SectorStepResult out;

  // 1. Census visível (publish do passo anterior) + barreira inter-região (caller).
  record(out, SectorStepPhase::CensusVisible);
  invoke(hooks.censusVisible);

  // 2. Scripts (EntityMap order; enqueue only for mutate/spawn/call-cross).
  record(out, SectorStepPhase::Scripts);
  invoke(hooks.scripts);

  // 3. Inbox local (depth-2 same-region calls).
  record(out, SectorStepPhase::InboxLocal);
  invoke(hooks.inboxLocal);

  // 4. Intent barrier: WireMutate then SpawnIntent.
  record(out, SectorStepPhase::WireMutate);
  invoke(hooks.applyWireMutate);
  record(out, SectorStepPhase::SpawnIntent);
  invoke(hooks.applySpawn);

  // 5. Cross-region batch; optional second WireMutate drain before Fase A.
  record(out, SectorStepPhase::Batch);
  invoke(hooks.applyBatch);
  bool redrain = hooks.batchEnqueuedWireMutate && hooks.batchEnqueuedWireMutate();
  if (redrain) {
    record(out, SectorStepPhase::WireMutateAfterBatch);
    invoke(hooks.applyWireMutate);
  }

  // 6–7. Agenda + Fase A/B only on wiringUpdate ticks.
  if (in.wiringUpdateThisStep) {
    record(out, SectorStepPhase::Schedule);
    invoke(hooks.schedule);
    record(out, SectorStepPhase::PhaseA);
    invoke(hooks.phaseA);
    record(out, SectorStepPhase::PhaseB);
    invoke(hooks.phaseB);
  }

  // 8. Publish census for next step + heat notes.
  record(out, SectorStepPhase::CensusPublish);
  invoke(hooks.censusPublish);
  record(out, SectorStepPhase::Heat);
  invoke(hooks.heat);

  return out;
}

}
