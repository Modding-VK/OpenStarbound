#pragma once

#include "StarList.hpp"

#include <cstdint>
#include <functional>

namespace Star {

// W-driver — closed step order from docs/wiring-objects-etapas/00-fan-out.md §7.
// Cap KEEP: WorldServer / regionalSim off never call runStep (see runStepIfOn).
// Ownership on a live region thread is W-ws-4 + mode on — this window only owns
// StarSectorStepDriver.* (no StarWorldServer.cpp).

enum class SectorStepPhase : uint8_t {
  CensusVisible = 0,
  Scripts,
  InboxLocal,
  WireMutate,
  SpawnIntent,
  Batch,
  WireMutateAfterBatch,
  Schedule,
  PhaseA,
  PhaseB,
  CensusPublish,
  Heat
};

struct SectorStepHooks {
  std::function<void()> censusVisible;
  std::function<void()> scripts;
  std::function<void()> inboxLocal;
  std::function<void()> applyWireMutate;
  std::function<void()> applySpawn;
  std::function<void()> applyBatch;
  // After batch: if true, drain WireMutate again before Fase A (fan-out §7.5).
  std::function<bool()> batchEnqueuedWireMutate;
  std::function<void()> schedule;
  std::function<void()> phaseA;
  std::function<void()> phaseB;
  std::function<void()> censusPublish;
  std::function<void()> heat;
};

struct SectorStepInput {
  // Legacy shouldRunThisStep("wiringUpdate") — gates Schedule / Fase A / Fase B only.
  bool wiringUpdateThisStep = false;
};

// Owner Fase A/B runs only on wiringUpdate steps. The publish those phases
// produce is the peer/node snapshot the next scripts read. A step that did
// not run the phases must keep the previous snapshot; replacing it with an
// empty accumulator drops getInputNodeIds / getOutputNodeIds until the next
// wiringUpdate. Scripts still run on every step.
inline bool shouldCommitOwnerPhasePriors(bool ownerPhaseABPath, bool wiringUpdateThisStep) {
  return ownerPhaseABPath && wiringUpdateThisStep;
}

struct SectorStepResult {
  List<SectorStepPhase> phases;
};

SectorStepResult runStep(SectorStepInput const& in, SectorStepHooks const& hooks);

inline SectorStepResult runStepIfOn(
    bool regionalSimOff, SectorStepInput const& in, SectorStepHooks const& hooks) {
  if (regionalSimOff)
    return {};
  return runStep(in, hooks);
}

}
