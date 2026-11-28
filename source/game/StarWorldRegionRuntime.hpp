#pragma once

#include "StarWorldRegionAuthority.hpp"
#include "StarWorldRegionBorder.hpp"
#include "StarWorldRegionCheckpoint.hpp"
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
  UnknownRegion
};

// WT-05 coordinator: routes interest to region owners, promotes exclusive
// authoritative write ownership, starts owner local-shadow OS threads, and
// exposes confirmed borders/checkpoints. Does not publish live WorldServer
// simulation or touch WorldStorage.
class WorldRegionRuntimeCoordinator {
public:
  WorldRegionRuntimeCoordinator(uint64_t worldEpoch, WorldRegionPartition partition, bool creationAllowed = true);
  WorldRegionRuntimeCoordinator(WorldRegionRuntimeCoordinator const&) = delete;
  WorldRegionRuntimeCoordinator& operator=(WorldRegionRuntimeCoordinator const&) = delete;

  WorldRegionRuntimeInterestResult noteInterest(Vec2U const& sector, WorldRegionMemberLevel level);
  WorldRegionOwnerReleaseResult releaseInterest(Vec2U const& sector);
  WorldRegionOwnerReleaseResult completeDrain(Vec2U const& region);

  bool addPendingWork(Vec2U const& region, uint64_t units = 1);
  bool clearPendingWork(Vec2U const& region, uint64_t units = 1);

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
  WorldRegionLocalShadowPhase localShadowPhase(Vec2U const& region) const;
  Maybe<WorldRegionLocalShadowSnapshot> localShadow(Vec2U const& region) const;
  void setLocalShadowCreationAllowed(bool allowed);

  WorldRegionBorderCaptureResult publishBorder(Vec2U const& region, List<WorldRegionBorderCell> cells);
  WorldRegionBorderCaptureResult publishAuthoritativeBorder(Vec2U const& region, List<WorldRegionBorderCell> cells);
  WorldRegionBorderCaptureResult publishPerimeterSkeleton(Vec2U const& region);
  Maybe<WorldRegionBorderSnapshot> border(Vec2U const& region) const;
  Maybe<WorldRegionOwnerIdentity> activeOwner(Vec2U const& region) const;
  size_t retireAllOwners();

  WorldRegionLocalDeclareResult declareLocalKinds(Vec2U const& region, uint8_t kinds);
  WorldRegionLocalDeclareResult declareAuthoritativeLocalKinds(Vec2U const& region, uint8_t kinds);
  Maybe<WorldRegionLocalInventorySnapshot> localInventory(Vec2U const& region) const;
  WorldRegionCheckpointNoteResult confirmCheckpoint(Vec2U const& region, uint64_t step);
  WorldRegionCheckpointNoteResult confirmAuthoritativeCheckpoint(Vec2U const& region, uint64_t step);
  WorldRegionCheckpointAdvanceResult advanceCheckpoint(uint64_t targetStep);
  uint64_t committedCheckpoint() const;

  uint64_t advanceClock();
  uint64_t clock() const;
  size_t ownerCount() const;
  size_t authoritativeOwnerCount() const;
  size_t runningThreadStubCount() const;
  size_t runningLocalShadowCount() const;
  WorldRegionOwnerRegistry const& owners() const;
  WorldRegionAuthoritativeOwnerLedger const& authority() const;

private:
  WorldRegionLocalShadowStartResult ensureLocalShadow(Vec2U const& region);
  void joinLocalShadow(Vec2U const& region);

  WorldRegionOwnerRegistry m_owners;
  WorldRegionBorderLedger m_borders;
  WorldRegionLocalStateLedger m_localState;
  WorldRegionCheckpointBarrier m_checkpoints;
  WorldRegionAuthoritativeOwnerLedger m_authority;
  WorldRegionOwnerThreadStubLedger m_threadStubs;
  WorldRegionOwnerLocalShadowLedger m_localShadows;
  uint64_t m_clock = 0;
};

}
