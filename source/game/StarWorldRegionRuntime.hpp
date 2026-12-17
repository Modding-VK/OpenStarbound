#pragma once

#include "StarWorldRegionAdoption.hpp"
#include "StarWorldRegionAuthority.hpp"
#include "StarWorldRegionBorder.hpp"
#include "StarWorldRegionCheckpoint.hpp"
#include "StarWorldRegionFakeJournal.hpp"
#include "StarWorldRegionFakeStorage.hpp"
#include "StarWorldRegionLocalShadow.hpp"
#include "StarWorldRegionLocalState.hpp"
#include "StarWorldRegionOwner.hpp"
#include "StarWorldRegionThreadStub.hpp"

namespace Star {

enum class WorldRegionRuntimeInterestResult {
  Noted,
  IgnoredQueued,
  Rejected,
  CreationFailed,
  UnknownRegion,
  LegacyOnly,
  SectorNotInstalled
};

enum class WorldRegionModeSwitchResult {
  Switched,
  Unchanged,
  RejectedMidCommand,
  RejectedUnstableFrontier
};

enum class WorldRegionAuxiliaryRejectResult {
  RejectedNotOwnerThread,
  RegionalModeOff
};

struct WorldRegionRuntimeMetrics {
  WorldRegionLocalShadowMetrics localShadow;
  WorldRegionFakeStorageMetrics fakeStorage;
  WorldRegionAdoptionRecord adoption;
  uint64_t readyToConfirm = 0;
  uint64_t barrierWaits = 0;
  uint64_t barrierAdvances = 0;
  uint64_t modeSwitches = 0;
  uint64_t auxiliaryRejects = 0;
  uint64_t stepInterruptions = 0;
  // Cost ledger sombra (unidades = appliedCommands agregados).
  uint64_t regionalAppliedCost = 0;
  uint64_t serialBaselineCost = 0;
};

// WT-05 coordinator: routes interest to region owners, promotes exclusive
// authoritative write ownership, starts owner local-shadow OS threads, and
// exposes confirmed borders/checkpoints. Dual-mode legado↔regional. Does not
// publish live WorldServer simulation or touch WorldStorage.
class WorldRegionRuntimeCoordinator {
public:
  WorldRegionRuntimeCoordinator(uint64_t worldEpoch, WorldRegionPartition partition, bool creationAllowed = true,
      bool regionalMode = true, bool requireInstalledSectors = false);
  WorldRegionRuntimeCoordinator(WorldRegionRuntimeCoordinator const&) = delete;
  WorldRegionRuntimeCoordinator& operator=(WorldRegionRuntimeCoordinator const&) = delete;

  // Adoption defaults (m100 opt-in): construct with
  // regionalMode=WorldRegionAdoptionPolicy::RecommendedDefaultRegionalMode and
  // requireInstalledSectors=WorldRegionAdoptionPolicy::RecommendedRequireInstalledSectors.

  // FakeInterest sombra: Queued alone must not create owners; Tiles/Entities do.
  // When requireInstalledSectors, Tiles/Entities need FakeStorage install first.
  WorldRegionRuntimeInterestResult noteInterest(Vec2U const& sector, WorldRegionMemberLevel level);
  WorldRegionOwnerReleaseResult releaseInterest(Vec2U const& sector);
  WorldRegionOwnerReleaseResult completeDrain(Vec2U const& region);

  bool addPendingWork(Vec2U const& region, uint64_t units = 1);
  bool clearPendingWork(Vec2U const& region, uint64_t units = 1);

  bool regionalMode() const;
  WorldRegionModeSwitchResult setRegionalMode(bool enabled);
  WorldRegionAdoptionResult adoptRegional(bool enabled);
  WorldRegionAdoptionRecord adoptionRecord() const;
  bool requireInstalledSectors() const;
  void setRequireInstalledSectors(bool required);
  WorldRegionFakeStorage& fakeStorage();
  WorldRegionFakeStorage const& fakeStorage() const;
  bool effectAllowed(char const* effectName) const;
  void recordSerialBaselineCost(uint64_t units);
  void refreshRegionalAppliedCost();

  WorldRegionAuthorityPromoteResult promoteAuthoritative(Vec2U const& region);
  WorldRegionAuthorityDemoteResult demoteAuthoritative(Vec2U const& region);
  bool isAuthoritative(Vec2U const& region) const;
  Maybe<WorldRegionOwnerIdentity> authoritativeOwner(Vec2U const& region) const;
  WorldRegionAuthorityGrade authorityGrade(Vec2U const& region) const;

  WorldRegionThreadStubStartResult startAuthoritativeThreadStub(Vec2U const& region);
  WorldRegionThreadStubStopResult beginAuthoritativeThreadJoin(Vec2U const& region);
  WorldRegionThreadStubStopResult completeAuthoritativeThreadJoin(Vec2U const& region);
  WorldRegionThreadStubPhase threadStubPhase(Vec2U const& region) const;
  uint64_t threadStubCpuTicks(Vec2U const& region) const;
  void setThreadStubCreationAllowed(bool allowed);

  WorldRegionLocalShadowStartResult startAuthoritativeLocalShadow(Vec2U const& region);
  WorldRegionLocalShadowStopResult beginAuthoritativeLocalShadowJoin(Vec2U const& region);
  WorldRegionLocalShadowStopResult completeAuthoritativeLocalShadowJoin(Vec2U const& region);
  WorldRegionLocalShadowStopResult forceStopLocalShadow(Vec2U const& region);
  WorldRegionLocalShadowPhase localShadowPhase(Vec2U const& region) const;
  Maybe<WorldRegionLocalShadowSnapshot> localShadow(Vec2U const& region) const;
  List<WorldRegionOwnerThreadSample> ownerThreadSamples() const;
  void setLocalShadowCreationAllowed(bool allowed);

  WorldRegionBorderCaptureResult publishBorder(Vec2U const& region, List<WorldRegionBorderCell> cells);
  WorldRegionBorderCaptureResult publishAuthoritativeBorder(Vec2U const& region, List<WorldRegionBorderCell> cells);
  WorldRegionBorderCaptureResult publishPerimeterSkeleton(Vec2U const& region);
  Maybe<WorldRegionBorderSnapshot> border(Vec2U const& region) const;
  Maybe<WorldRegionOwnerIdentity> activeOwner(Vec2U const& region) const;
  size_t retireAllOwners();

  WorldRegionLocalDeclareResult declareLocalKinds(Vec2U const& region, uint8_t kinds);
  WorldRegionLocalDeclareResult declareAuthoritativeLocalKinds(Vec2U const& region, uint8_t kinds);
  WorldRegionLocalShadowPayloadResult putAuthoritativeLocalPayload(Vec2U const& region, WorldRegionLocalKind kind,
      ByteArray contentToken);
  // F3/OT-457: enqueue sector/wiring step onto the authoritative LocalShadow OS thread.
  WorldRegionSectorStepResult runAuthoritativeSectorStep(Vec2U const& region, std::function<void()> stepFn);
  // F2: async enqueue; join with waitAuthoritativeSectorStepFence (barrier).
  Maybe<WorldRegionOwnerLocalShadowLedger::SectorStepFence> enqueueAuthoritativeSectorStep(Vec2U const& region,
      std::function<void()> stepFn);
  WorldRegionSectorStepResult waitAuthoritativeSectorStepFence(
      WorldRegionOwnerLocalShadowLedger::SectorStepFence const& fence);
  // Pool auxiliar sombra: always reject writes — only owner thread applies.
  WorldRegionAuxiliaryRejectResult auxiliaryDeclareKinds(Vec2U const& region, uint8_t kinds);
  Maybe<WorldRegionLocalInventorySnapshot> localInventory(Vec2U const& region) const;
  Maybe<WorldRegionLocalShadowPayload> localPayload(Vec2U const& region, WorldRegionLocalKind kind) const;
  WorldRegionCheckpointNoteResult confirmCheckpoint(Vec2U const& region, uint64_t step);
  WorldRegionCheckpointNoteResult confirmAuthoritativeCheckpoint(Vec2U const& region, uint64_t step);
  WorldRegionCheckpointAdvanceResult advanceCheckpoint(uint64_t targetStep);
  uint64_t committedCheckpoint() const;

  // Interrupt current logical step: invalidate unconfirmed checkpoint notes.
  void interruptStep();
  bool stepInterrupted() const;
  // Clear interrupt after recovery (journal reject/remount) so a new step can run.
  void clearStepInterrupted();

  WorldRegionFakeJournal& fakeJournal();
  WorldRegionFakeJournal const& fakeJournal() const;

  uint64_t advanceClock();
  uint64_t clock() const;
  uint64_t worldEpoch() const;
  size_t ownerCount() const;
  size_t authoritativeOwnerCount() const;
  size_t runningThreadStubCount() const;
  size_t runningLocalShadowCount() const;
  WorldRegionRuntimeMetrics metrics() const;
  WorldRegionOwnerRegistry const& owners() const;
  WorldRegionAuthoritativeOwnerLedger const& authority() const;

private:
  WorldRegionLocalShadowStartResult ensureLocalShadow(Vec2U const& region);
  void joinLocalShadow(Vec2U const& region);
  bool frontierStableForModeSwitch() const;

  WorldRegionOwnerRegistry m_owners;
  WorldRegionBorderLedger m_borders;
  WorldRegionLocalStateLedger m_localState;
  WorldRegionCheckpointBarrier m_checkpoints;
  WorldRegionAuthoritativeOwnerLedger m_authority;
  WorldRegionOwnerThreadStubLedger m_threadStubs;
  WorldRegionOwnerLocalShadowLedger m_localShadows;
  WorldRegionFakeJournal m_fakeJournal;
  WorldRegionFakeStorage m_fakeStorage;
  WorldRegionAdoptionRecord m_adoption;
  uint64_t m_clock = 0;
  uint64_t m_worldEpoch = 0;
  bool m_regionalMode = true;
  bool m_requireInstalledSectors = false;
  bool m_stepInterrupted = false;
  uint64_t m_readyToConfirm = 0;
  uint64_t m_barrierWaits = 0;
  uint64_t m_barrierAdvances = 0;
  uint64_t m_modeSwitches = 0;
  uint64_t m_auxiliaryRejects = 0;
  uint64_t m_stepInterruptions = 0;
  uint64_t m_regionalAppliedCost = 0;
  uint64_t m_serialBaselineCost = 0;
};

}
