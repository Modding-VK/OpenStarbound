#pragma once

#include <cstdint>

#include "StarGameTypes.hpp"
#include "StarEntity.hpp" // EntityType
#include "StarJson.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarList.hpp"
#include "StarSet.hpp"
#include "StarMap.hpp"

#include <functional>

namespace Star {

// Etapa 4 — Object master tick planning (pure). Integrator owns W-ws-3 / update.
// Cap KEEP: default regionalSim off never calls planTicks.
//
// SectorIndex: same guarded canonical as etapa 7/8 (#278) for A1 restack.
#ifndef STAR_SECTOR_INDEX_DEFINED
#define STAR_SECTOR_INDEX_DEFINED
struct SectorIndex {
  int32_t sx = 0;
  int32_t sy = 0;

  bool operator==(SectorIndex const& o) const {
    return sx == o.sx && sy == o.sy;
  }
  bool operator!=(SectorIndex const& o) const {
    return !(*this == o);
  }
  bool operator<(SectorIndex const& o) const {
    if (sx != o.sx)
      return sx < o.sx;
    return sy < o.sy;
  }
};
#endif

#ifndef STAR_SECTOR_INDEX_FOR_TILE_DEFINED
#define STAR_SECTOR_INDEX_FOR_TILE_DEFINED
inline SectorIndex sectorIndexForTile(Vec2I tile) {
  // Truncate toward -inf for negatives (same as floor-division for WorldSectorSize).
  auto div = [](int v) -> int32_t {
    if (v >= 0)
      return (int32_t)(v / (int)WorldSectorSize);
    return (int32_t)((v - (int)WorldSectorSize + 1) / (int)WorldSectorSize);
  };
  return SectorIndex{div(tile[0]), div(tile[1])};
}
#endif

struct SectorObjectTickInput {
  int64_t entityId = 0;
  EntityType type = EntityType::Object;
  bool master = true;
  Vec2I tile;
  bool tileFinite = true; // false → skipped (O5)
  SectorIndex anchor; // ignored when tileFinite; filled by planTicks from tile
  String name;
  uint64_t worldStep = 0;
};

struct SectorTickBatch {
  SectorIndex sector;
  List<int64_t> ids; // caller EntityMap order; planTicks does not reorder
};

struct SkipSet {
  HashSet<int64_t> admittedThisStep;
};

struct AllowlistView {
  std::function<bool(String const&)> listed;
  std::function<bool(String const&)> denied;
};

struct SectorObjectTickPlan {
  List<SectorTickBatch> batches; // sorted by (sx, sy)
  SkipSet skip;
  uint32_t skipped = 0; // non-finite tiles
};

bool admitObjectTick(SectorObjectTickInput const& o, AllowlistView const& allow);
SectorObjectTickPlan planTicks(List<SectorObjectTickInput> const& objects, AllowlistView const& allow);

// Etapa 12 — open admission by binding use (no name). W-admit-2 routes via RegionalSim
// when wiringAdmissionEnabled; W-ws-4 (WorldServer skip/process) is a separate window.
// OT-493 Cap flip: packaged defaults ON (wiringAdmission + regionalSim on).

enum class BindingId : uint16_t {
  GetInputLevel = 0,
  GetOutputLevel,
  GetInputIds,
  GetOutputIds,
  ConnectWire,
  DisconnectWire,
  SendMessage,
  CallScript,
  Query,
  ExportPublic,
  SpawnItem,
  PlaceObject,
  BreakObject,
  // OT-492: cross-entity container inventory. Counts as residual Unsupported for
  // admission, but never sectorOwns even when wiringResidualSectorOwned (05b:
  // sync take/add stays on WT until IntentHop can return bags).
  Container,
  Unsupported
};

struct ScriptBindingUse {
  int64_t entityId = 0;
  List<BindingId> used;
};

struct AdmitDecision {
  bool sectorOwned = false;
  bool residual = false;
};

// Process-global gates. OT-493 Cap flip: packaged omitted keys default ON.
// Explicit false still opts out (oráculo / harness off path).
bool wiringAdmissionEnabled();
void setWiringAdmissionEnabled(bool enabled);

// F3/OT-457: when true + handoff set, WorldServer enqueues the wiring step onto
// a region owner mailbox instead of running it on WT. Packaged default ON (OT-493).
bool wiringRegionStepHandoffEnabled();
void setWiringRegionStepHandoffEnabled(bool enabled);

// F2: when true with handoff, WorldServer enqueues async and joins once at end
// of entities (¬enqueueAndWait mid-handoff). Packaged default ON (OT-493).
bool wiringRegionStepAsyncBarrierEnabled();
void setWiringRegionStepAsyncBarrierEnabled(bool enabled);

// F4: when true with admission+handoff, Fase A/B for sectorOwned runs on the
// region owner; WT WireProcessor uses processExcluding(sectorOwnedSkip) for
// residual only. Packaged default ON (OT-493).
bool wiringOwnerPhaseABEnabled();
void setWiringOwnerPhaseABEnabled(bool enabled);

// OT-491 / OT-493: when true, Unsupported BindingId still marks residual
// (metrics) but also sectorOwned so the Object leaves the WT loop and ticks on
// the region owner with admitted masters. Packaged default ON (Cap flip).
// Explicit false restores etapa-12 D3 residual-only on WT. OT-492:
// BindingId::Container residual stays on WT even when this flag is on
// (sync inventory / 05b).
bool wiringResidualSectorOwnedEnabled();
void setWiringResidualSectorOwnedEnabled(bool enabled);

// Returns true if the step was accepted/executed by the owner path (caller must
// not also run it on WT). Empty handoff fn ⇒ WorldServer keeps WT path for step.
using WiringRegionStepHandoffFn = std::function<bool(Vec2U const& region, std::function<void()> step)>;
// Test injection. One process-wide slot: live worlds must not install here.
// Two WorldServer threads replacing it race the std::function and each other's
// fence lists (waitSectorStepFence add_ref on a dead control block).
void setWiringRegionStepHandoff(WiringRegionStepHandoffFn fn);
WiringRegionStepHandoffFn const& wiringRegionStepHandoff();

// OT-493 Cap flip: missing keys → gates ON. Explicit false opts out.
// Does not install the LocalShadow callback — WorldServer does.
void syncWiringGatesFromWorldThreadingJson(Json const& threading);

// modeOn && master && Object && no Unsupported → sectorOwned.
// Unsupported → residual; with wiringResidualSectorOwned also sectorOwned
// unless the use includes BindingId::Container (OT-492 → WT serial).
// Off → both false. Does not call isHardDenied.
AdmitDecision admitOpen(bool modeOn, bool master, EntityType type, ScriptBindingUse const& use);

inline bool bindingIsUnsupported(BindingId id) {
  return id == BindingId::Unsupported || id == BindingId::Container;
}

inline bool bindingIsContainer(BindingId id) {
  return id == BindingId::Container;
}

bool scriptUseHasUnsupported(ScriptBindingUse const& use);
bool scriptUseHasContainer(ScriptBindingUse const& use);

// Append BindingId once (integrator marks during update; next step reads prior set).
void noteBindingUse(ScriptBindingUse& use, BindingId id);

// W-ws-4 residual — TLS capture while WorldServer ticks an Object master.
// Cap KEEP: inactive by default; packaged path never begins capture.
void beginWiringBindingCapture(int64_t entityId);
ScriptBindingUse endWiringBindingCapture();
bool wiringBindingCaptureActive();
// No-op when capture inactive (mode off / packaged). Marks Unsupported etc. on the
// active ScriptBindingUse so the next step's admitOpen reads prior use.
void noteActiveBindingUse(BindingId id);

// Integrator residualDenied counter (classify per step). Test reset; packaged unused.
uint64_t wiringResidualDeniedTotal();
void addWiringResidualDenied(uint32_t n);
void resetWiringResidualDenied();

struct AdmissionClassifyInput {
  bool master = true;
  EntityType type = EntityType::Object;
  ScriptBindingUse use;
};

struct AdmissionClassifyResult {
  List<int64_t> sectorOwnedIds;
  List<int64_t> residualIds;
  uint32_t residualDenied = 0; // +1 per residual object this step (not per mod name)
};

// Pure partition for W-ws-4 harness prep. No WorldServer / WireProcessor.
AdmissionClassifyResult classifyOpenAdmissions(
    bool modeOn, List<AdmissionClassifyInput> const& inputs);

}
