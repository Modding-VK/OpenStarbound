#include "StarWorldRegionRuntime.hpp"

#include <limits>

namespace Star {

WorldRegionRuntimeCoordinator::WorldRegionRuntimeCoordinator(uint64_t worldEpoch, WorldRegionPartition partition,
    bool creationAllowed, bool regionalMode, bool requireInstalledSectors)
  : m_owners(worldEpoch, std::move(partition), creationAllowed), m_borders(m_owners), m_localState(m_owners),
    m_checkpoints(m_owners), m_authority(m_owners), m_threadStubs(m_authority, creationAllowed),
    m_localShadows(m_authority, m_owners, creationAllowed), m_worldEpoch(worldEpoch), m_regionalMode(regionalMode),
    m_requireInstalledSectors(requireInstalledSectors) {
  m_adoption.regionalEnabled = regionalMode;
}

WorldRegionRuntimeInterestResult WorldRegionRuntimeCoordinator::noteInterest(Vec2U const& sector,
    WorldRegionMemberLevel level) {
  if (m_requireInstalledSectors && level != WorldRegionMemberLevel::Queued && !m_fakeStorage.isInstalled(sector))
    return WorldRegionRuntimeInterestResult::SectorNotInstalled;
  switch (m_owners.admit(sector, level)) {
    case WorldRegionOwnerAdmitResult::Created:
    case WorldRegionOwnerAdmitResult::MemberAdded:
    case WorldRegionOwnerAdmitResult::MemberRaised:
    case WorldRegionOwnerAdmitResult::Unchanged:
      return WorldRegionRuntimeInterestResult::Noted;
    case WorldRegionOwnerAdmitResult::IgnoredQueued:
      return WorldRegionRuntimeInterestResult::IgnoredQueued;
    case WorldRegionOwnerAdmitResult::CreationFailed:
      return WorldRegionRuntimeInterestResult::CreationFailed;
    case WorldRegionOwnerAdmitResult::UnknownRegion:
      return WorldRegionRuntimeInterestResult::UnknownRegion;
    case WorldRegionOwnerAdmitResult::RejectedWhileDraining:
      return WorldRegionRuntimeInterestResult::Rejected;
  }
  return WorldRegionRuntimeInterestResult::Rejected;
}

void WorldRegionRuntimeCoordinator::joinLocalShadow(Vec2U const& region) {
  m_localShadows.beginJoin(region);
  m_localShadows.completeJoin(region);
}

WorldRegionLocalShadowStartResult WorldRegionRuntimeCoordinator::ensureLocalShadow(Vec2U const& region) {
  if (!m_regionalMode)
    return WorldRegionLocalShadowStartResult::CreationFailed;
  auto phase = m_localShadows.phase(region);
  if (phase == WorldRegionLocalShadowPhase::Running)
    return WorldRegionLocalShadowStartResult::AlreadyRunning;
  return startAuthoritativeLocalShadow(region);
}

bool WorldRegionRuntimeCoordinator::regionalMode() const {
  return m_regionalMode;
}

bool WorldRegionRuntimeCoordinator::frontierStableForModeSwitch() const {
  if (m_stepInterrupted)
    return false;
  if (runningLocalShadowCount() != 0)
    return false;
  // Stable frontier: no draining owners and no pending journal intents.
  for (auto const& key : m_owners.activeRegions()) {
    if (m_owners.phase(key) == WorldRegionOwnerPhase::Draining)
      return false;
  }
  if (m_fakeJournal.pendingCount() != 0)
    return false;
  return true;
}

WorldRegionModeSwitchResult WorldRegionRuntimeCoordinator::setRegionalMode(bool enabled) {
  if (m_regionalMode == enabled)
    return WorldRegionModeSwitchResult::Unchanged;
  if (!frontierStableForModeSwitch())
    return WorldRegionModeSwitchResult::RejectedUnstableFrontier;
  // Mid-command guard: active authoritative owners block switch.
  if (m_authority.authoritativeCount() != 0)
    return WorldRegionModeSwitchResult::RejectedMidCommand;
  m_regionalMode = enabled;
  m_adoption.regionalEnabled = enabled;
  ++m_modeSwitches;
  return WorldRegionModeSwitchResult::Switched;
}

WorldRegionAdoptionResult WorldRegionRuntimeCoordinator::adoptRegional(bool enabled) {
  auto switched = setRegionalMode(enabled);
  switch (switched) {
    case WorldRegionModeSwitchResult::Unchanged:
      if (!m_adoption.decided) {
        m_adoption.decided = true;
        m_adoption.regionalEnabled = enabled;
        m_adoption.lastDecisionClock = m_clock;
        ++m_adoption.decisionCount;
        return WorldRegionAdoptionResult::Adopted;
      }
      return WorldRegionAdoptionResult::Unchanged;
    case WorldRegionModeSwitchResult::Switched:
      m_adoption.decided = true;
      m_adoption.regionalEnabled = enabled;
      m_adoption.lastDecisionClock = m_clock;
      ++m_adoption.decisionCount;
      return WorldRegionAdoptionResult::Adopted;
    case WorldRegionModeSwitchResult::RejectedUnstableFrontier:
      return WorldRegionAdoptionResult::RejectedUnstableFrontier;
    case WorldRegionModeSwitchResult::RejectedMidCommand:
      return WorldRegionAdoptionResult::RejectedMidCommand;
  }
  return WorldRegionAdoptionResult::RejectedMidCommand;
}

WorldRegionAdoptionRecord WorldRegionRuntimeCoordinator::adoptionRecord() const {
  return m_adoption;
}

bool WorldRegionRuntimeCoordinator::requireInstalledSectors() const {
  return m_requireInstalledSectors;
}

void WorldRegionRuntimeCoordinator::setRequireInstalledSectors(bool required) {
  m_requireInstalledSectors = required;
}

WorldRegionFakeStorage& WorldRegionRuntimeCoordinator::fakeStorage() {
  return m_fakeStorage;
}

WorldRegionFakeStorage const& WorldRegionRuntimeCoordinator::fakeStorage() const {
  return m_fakeStorage;
}

bool WorldRegionRuntimeCoordinator::effectAllowed(char const* effectName) const {
  return regionalEffectAllowed(classifyRegionalEffect(effectName), m_regionalMode);
}

void WorldRegionRuntimeCoordinator::recordSerialBaselineCost(uint64_t units) {
  m_serialBaselineCost = units;
}

void WorldRegionRuntimeCoordinator::refreshRegionalAppliedCost() {
  m_regionalAppliedCost = m_localShadows.liveAppliedCommands();
}

WorldRegionOwnerReleaseResult WorldRegionRuntimeCoordinator::releaseInterest(Vec2U const& sector) {
  auto region = m_owners.partition().regionForSector(sector);
  auto result = m_owners.release(sector);
  if (region && (result == WorldRegionOwnerReleaseResult::DrainStarted
          || result == WorldRegionOwnerReleaseResult::OwnerRetired)) {
    m_threadStubs.beginJoin(*region);
    m_threadStubs.completeJoin(*region);
    joinLocalShadow(*region);
    m_authority.demote(*region);
  }
  if (region && result == WorldRegionOwnerReleaseResult::OwnerRetired) {
    // Keep local-shadow worker in Stopped (R01B); only drop soft ledgers.
    m_localState.discard(*region);
    m_borders.discard(*region);
  }
  return result;
}

WorldRegionOwnerReleaseResult WorldRegionRuntimeCoordinator::completeDrain(Vec2U const& region) {
  auto result = m_owners.completeDrain(region);
  if (result == WorldRegionOwnerReleaseResult::OwnerRetired) {
    m_threadStubs.beginJoin(region);
    m_threadStubs.completeJoin(region);
    joinLocalShadow(region);
    m_authority.demote(region);
    // Shadow stays Stopped after join — do not discard worker (Absent breaks R01B).
    m_localState.discard(region);
    m_borders.discard(region);
  }
  return result;
}

bool WorldRegionRuntimeCoordinator::addPendingWork(Vec2U const& region, uint64_t units) {
  return m_owners.addPendingWork(region, units);
}

bool WorldRegionRuntimeCoordinator::clearPendingWork(Vec2U const& region, uint64_t units) {
  return m_owners.clearPendingWork(region, units);
}

WorldRegionAuthorityPromoteResult WorldRegionRuntimeCoordinator::promoteAuthoritative(Vec2U const& region) {
  if (!m_regionalMode)
    return WorldRegionAuthorityPromoteResult::NotActive;
  auto owner = activeOwner(region);
  if (!owner)
    return WorldRegionAuthorityPromoteResult::RegionAbsent;
  return m_authority.promote(*owner);
}

WorldRegionAuthorityDemoteResult WorldRegionRuntimeCoordinator::demoteAuthoritative(Vec2U const& region) {
  m_threadStubs.beginJoin(region);
  m_threadStubs.completeJoin(region);
  joinLocalShadow(region);
  return m_authority.demote(region);
}

WorldRegionThreadStubStartResult WorldRegionRuntimeCoordinator::startAuthoritativeThreadStub(Vec2U const& region) {
  auto owner = authoritativeOwner(region);
  if (!owner)
    return WorldRegionThreadStubStartResult::NotAuthoritative;
  return m_threadStubs.start(*owner);
}

WorldRegionThreadStubStopResult WorldRegionRuntimeCoordinator::beginAuthoritativeThreadJoin(Vec2U const& region) {
  return m_threadStubs.beginJoin(region);
}

WorldRegionThreadStubStopResult WorldRegionRuntimeCoordinator::completeAuthoritativeThreadJoin(Vec2U const& region) {
  return m_threadStubs.completeJoin(region);
}

WorldRegionThreadStubPhase WorldRegionRuntimeCoordinator::threadStubPhase(Vec2U const& region) const {
  return m_threadStubs.phase(region);
}

uint64_t WorldRegionRuntimeCoordinator::threadStubCpuTicks(Vec2U const& region) const {
  return m_threadStubs.cpuTicks(region);
}

void WorldRegionRuntimeCoordinator::setThreadStubCreationAllowed(bool allowed) {
  m_threadStubs.setCreationAllowed(allowed);
}

WorldRegionLocalShadowStartResult WorldRegionRuntimeCoordinator::startAuthoritativeLocalShadow(Vec2U const& region) {
  if (!m_regionalMode)
    return WorldRegionLocalShadowStartResult::CreationFailed;
  auto owner = authoritativeOwner(region);
  if (!owner)
    return WorldRegionLocalShadowStartResult::NotAuthoritative;
  return m_localShadows.start(*owner);
}

WorldRegionLocalShadowStopResult WorldRegionRuntimeCoordinator::beginAuthoritativeLocalShadowJoin(Vec2U const& region) {
  return m_localShadows.beginJoin(region);
}

WorldRegionLocalShadowStopResult WorldRegionRuntimeCoordinator::completeAuthoritativeLocalShadowJoin(
    Vec2U const& region) {
  return m_localShadows.completeJoin(region);
}

WorldRegionLocalShadowStopResult WorldRegionRuntimeCoordinator::forceStopLocalShadow(Vec2U const& region) {
  return m_localShadows.forceStop(region);
}

WorldRegionLocalShadowPhase WorldRegionRuntimeCoordinator::localShadowPhase(Vec2U const& region) const {
  return m_localShadows.phase(region);
}

Maybe<WorldRegionLocalShadowSnapshot> WorldRegionRuntimeCoordinator::localShadow(Vec2U const& region) const {
  return m_localShadows.snapshot(region);
}

List<WorldRegionOwnerThreadSample> WorldRegionRuntimeCoordinator::ownerThreadSamples() const {
  return m_localShadows.ownerThreadSamples();
}

void WorldRegionRuntimeCoordinator::setLocalShadowCreationAllowed(bool allowed) {
  m_localShadows.setCreationAllowed(allowed);
}

bool WorldRegionRuntimeCoordinator::isAuthoritative(Vec2U const& region) const {
  return m_authority.isAuthoritative(region);
}

Maybe<WorldRegionOwnerIdentity> WorldRegionRuntimeCoordinator::authoritativeOwner(Vec2U const& region) const {
  return m_authority.authoritativeIdentity(region);
}

WorldRegionAuthorityGrade WorldRegionRuntimeCoordinator::authorityGrade(Vec2U const& region) const {
  return m_authority.grade(region);
}

WorldRegionBorderCaptureResult WorldRegionRuntimeCoordinator::publishBorder(Vec2U const& region,
    List<WorldRegionBorderCell> cells) {
  return m_borders.capture(region, m_clock, m_clock, std::move(cells));
}

WorldRegionBorderCaptureResult WorldRegionRuntimeCoordinator::publishAuthoritativeBorder(Vec2U const& region,
    List<WorldRegionBorderCell> cells) {
  if (!m_regionalMode)
    return WorldRegionBorderCaptureResult::NotAuthoritative;
  if (!m_authority.isAuthoritative(region))
    return WorldRegionBorderCaptureResult::NotAuthoritative;
  auto owner = authoritativeOwner(region);
  if (!owner)
    return WorldRegionBorderCaptureResult::RegionAbsent;
  auto started = ensureLocalShadow(region);
  if (started == WorldRegionLocalShadowStartResult::CreationFailed)
    return WorldRegionBorderCaptureResult::OwnerThreadAbsent;
  if (started != WorldRegionLocalShadowStartResult::Started
      && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
    return WorldRegionBorderCaptureResult::OwnerThreadAbsent;
  return m_localShadows.submitPublishBorder(*owner, m_clock, m_clock, std::move(cells));
}

WorldRegionBorderCaptureResult WorldRegionRuntimeCoordinator::publishPerimeterSkeleton(Vec2U const& region) {
  auto positions = WorldRegionBorderOutline::perimeterPositions(m_owners.partition(), region);
  if (!positions)
    return WorldRegionBorderCaptureResult::RegionAbsent;
  return publishBorder(region, WorldRegionBorderOutline::unavailableSkeleton(*positions));
}

Maybe<WorldRegionBorderSnapshot> WorldRegionRuntimeCoordinator::border(Vec2U const& region) const {
  if (auto shadow = m_localShadows.snapshot(region)) {
    if (shadow->border)
      return shadow->border;
  }
  return m_borders.latest(region);
}

size_t WorldRegionRuntimeCoordinator::retireAllOwners() {
  m_threadStubs.clear();
  m_localShadows.clear();
  m_authority.clear();
  m_localState.clear();
  m_borders.clear();
  m_fakeJournal.seal();
  return m_owners.retireAll();
}

Maybe<WorldRegionOwnerIdentity> WorldRegionRuntimeCoordinator::activeOwner(Vec2U const& region) const {
  if (m_owners.phase(region) != WorldRegionOwnerPhase::Active)
    return {};
  return m_owners.identity(region);
}

WorldRegionLocalDeclareResult WorldRegionRuntimeCoordinator::declareLocalKinds(Vec2U const& region, uint8_t kinds) {
  auto owner = activeOwner(region);
  if (!owner)
    return WorldRegionLocalDeclareResult::RegionAbsent;
  return m_localState.declareKinds(*owner, kinds);
}

WorldRegionLocalDeclareResult WorldRegionRuntimeCoordinator::declareAuthoritativeLocalKinds(Vec2U const& region,
    uint8_t kinds) {
  if (!m_regionalMode)
    return WorldRegionLocalDeclareResult::NotAuthoritative;
  if (!m_authority.isAuthoritative(region))
    return WorldRegionLocalDeclareResult::NotAuthoritative;
  auto owner = authoritativeOwner(region);
  if (!owner)
    return WorldRegionLocalDeclareResult::RegionAbsent;
  auto started = ensureLocalShadow(region);
  if (started == WorldRegionLocalShadowStartResult::CreationFailed)
    return WorldRegionLocalDeclareResult::OwnerThreadAbsent;
  if (started != WorldRegionLocalShadowStartResult::Started
      && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
    return WorldRegionLocalDeclareResult::OwnerThreadAbsent;
  return m_localShadows.submitDeclareKinds(*owner, kinds);
}

WorldRegionLocalShadowPayloadResult WorldRegionRuntimeCoordinator::putAuthoritativeLocalPayload(Vec2U const& region,
    WorldRegionLocalKind kind, ByteArray contentToken) {
  if (!m_regionalMode)
    return WorldRegionLocalShadowPayloadResult::OwnerThreadAbsent;
  if (!m_authority.isAuthoritative(region))
    return WorldRegionLocalShadowPayloadResult::OwnerThreadAbsent;
  auto owner = authoritativeOwner(region);
  if (!owner)
    return WorldRegionLocalShadowPayloadResult::OwnerThreadAbsent;
  auto started = ensureLocalShadow(region);
  if (started != WorldRegionLocalShadowStartResult::Started
      && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
    return WorldRegionLocalShadowPayloadResult::OwnerThreadAbsent;
  return m_localShadows.submitPutPayload(*owner, kind, std::move(contentToken));
}

WorldRegionSectorStepResult WorldRegionRuntimeCoordinator::runAuthoritativeSectorStep(Vec2U const& region,
    std::function<void()> stepFn) {
  if (!m_regionalMode)
    return WorldRegionSectorStepResult::OwnerThreadAbsent;
  if (!m_authority.isAuthoritative(region))
    return WorldRegionSectorStepResult::OwnerThreadAbsent;
  auto owner = authoritativeOwner(region);
  if (!owner)
    return WorldRegionSectorStepResult::OwnerThreadAbsent;
  auto started = ensureLocalShadow(region);
  if (started != WorldRegionLocalShadowStartResult::Started
      && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
    return WorldRegionSectorStepResult::OwnerThreadAbsent;
  return m_localShadows.submitRunSectorStep(*owner, std::move(stepFn));
}

Maybe<WorldRegionOwnerLocalShadowLedger::SectorStepFence> WorldRegionRuntimeCoordinator::enqueueAuthoritativeSectorStep(
    Vec2U const& region, std::function<void()> stepFn) {
  if (!m_regionalMode)
    return {};
  if (!m_authority.isAuthoritative(region))
    return {};
  auto owner = authoritativeOwner(region);
  if (!owner)
    return {};
  auto started = ensureLocalShadow(region);
  if (started != WorldRegionLocalShadowStartResult::Started
      && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
    return {};
  return m_localShadows.submitRunSectorStepAsync(*owner, std::move(stepFn));
}

WorldRegionSectorStepResult WorldRegionRuntimeCoordinator::waitAuthoritativeSectorStepFence(
    WorldRegionOwnerLocalShadowLedger::SectorStepFence const& fence) {
  return m_localShadows.waitSectorStepFence(fence);
}

WorldRegionAuxiliaryRejectResult WorldRegionRuntimeCoordinator::auxiliaryDeclareKinds(Vec2U const& region,
    uint8_t) {
  if (!m_regionalMode) {
    ++m_auxiliaryRejects;
    return WorldRegionAuxiliaryRejectResult::RegionalModeOff;
  }
  (void)region;
  ++m_auxiliaryRejects;
  return WorldRegionAuxiliaryRejectResult::RejectedNotOwnerThread;
}

Maybe<WorldRegionLocalInventorySnapshot> WorldRegionRuntimeCoordinator::localInventory(Vec2U const& region) const {
  if (auto shadow = m_localShadows.snapshot(region)) {
    if (shadow->stateRevision != 0 || shadow->kinds != 0) {
      WorldRegionLocalInventorySnapshot inventory;
      inventory.owner = shadow->owner;
      inventory.kinds = shadow->kinds;
      inventory.stateRevision = shadow->stateRevision;
      return inventory;
    }
  }
  return m_localState.snapshot(region);
}

Maybe<WorldRegionLocalShadowPayload> WorldRegionRuntimeCoordinator::localPayload(Vec2U const& region,
    WorldRegionLocalKind kind) const {
  return m_localShadows.payload(region, kind);
}

WorldRegionCheckpointNoteResult WorldRegionRuntimeCoordinator::confirmCheckpoint(Vec2U const& region, uint64_t step) {
  auto owner = activeOwner(region);
  if (!owner)
    return WorldRegionCheckpointNoteResult::RegionAbsent;
  return m_checkpoints.noteConfirmed(*owner, step);
}

WorldRegionCheckpointNoteResult WorldRegionRuntimeCoordinator::confirmAuthoritativeCheckpoint(Vec2U const& region,
    uint64_t step) {
  if (!m_regionalMode)
    return WorldRegionCheckpointNoteResult::NotAuthoritative;
  if (m_stepInterrupted)
    return WorldRegionCheckpointNoteResult::RegionDraining;
  if (!m_authority.isAuthoritative(region))
    return WorldRegionCheckpointNoteResult::NotAuthoritative;
  auto owner = authoritativeOwner(region);
  if (!owner)
    return WorldRegionCheckpointNoteResult::RegionAbsent;
  auto started = ensureLocalShadow(region);
  if (started == WorldRegionLocalShadowStartResult::CreationFailed)
    return WorldRegionCheckpointNoteResult::OwnerThreadAbsent;
  if (started != WorldRegionLocalShadowStartResult::Started
      && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
    return WorldRegionCheckpointNoteResult::OwnerThreadAbsent;
  auto noted = m_localShadows.submitConfirmCheckpoint(*owner, step);
  if (noted != WorldRegionCheckpointNoteResult::Noted)
    return noted;
  ++m_readyToConfirm;
  m_fakeJournal.append(*owner, step);
  return m_checkpoints.noteConfirmed(*owner, step);
}

WorldRegionCheckpointAdvanceResult WorldRegionRuntimeCoordinator::advanceCheckpoint(uint64_t targetStep) {
  if (m_stepInterrupted) {
    ++m_barrierWaits;
    return WorldRegionCheckpointAdvanceResult::WaitingOnOwners;
  }
  if (m_fakeJournal.pendingCount() != 0) {
    // Durabilidade sombra: pending journal must commit before barrier advance.
    ++m_barrierWaits;
    return WorldRegionCheckpointAdvanceResult::WaitingOnOwners;
  }
  auto result = m_checkpoints.tryAdvance(targetStep);
  if (result == WorldRegionCheckpointAdvanceResult::WaitingOnOwners)
    ++m_barrierWaits;
  else if (result == WorldRegionCheckpointAdvanceResult::Advanced)
    ++m_barrierAdvances;
  return result;
}

uint64_t WorldRegionRuntimeCoordinator::committedCheckpoint() const {
  return m_checkpoints.committedStep();
}

void WorldRegionRuntimeCoordinator::interruptStep() {
  m_stepInterrupted = true;
  ++m_stepInterruptions;
  m_fakeJournal.crashBeforeCommit();
}

bool WorldRegionRuntimeCoordinator::stepInterrupted() const {
  return m_stepInterrupted;
}

void WorldRegionRuntimeCoordinator::clearStepInterrupted() {
  m_stepInterrupted = false;
}

WorldRegionFakeJournal& WorldRegionRuntimeCoordinator::fakeJournal() {
  return m_fakeJournal;
}

WorldRegionFakeJournal const& WorldRegionRuntimeCoordinator::fakeJournal() const {
  return m_fakeJournal;
}

uint64_t WorldRegionRuntimeCoordinator::advanceClock() {
  if (m_clock != std::numeric_limits<uint64_t>::max())
    ++m_clock;
  return m_clock;
}

uint64_t WorldRegionRuntimeCoordinator::clock() const {
  return m_clock;
}

uint64_t WorldRegionRuntimeCoordinator::worldEpoch() const {
  return m_worldEpoch;
}

size_t WorldRegionRuntimeCoordinator::ownerCount() const {
  return m_owners.ownerCount();
}

size_t WorldRegionRuntimeCoordinator::authoritativeOwnerCount() const {
  return m_authority.authoritativeCount();
}

size_t WorldRegionRuntimeCoordinator::runningThreadStubCount() const {
  return m_threadStubs.runningCount();
}

size_t WorldRegionRuntimeCoordinator::runningLocalShadowCount() const {
  return m_localShadows.runningCount();
}

WorldRegionRuntimeMetrics WorldRegionRuntimeCoordinator::metrics() const {
  WorldRegionRuntimeMetrics out;
  out.localShadow = m_localShadows.metrics();
  out.fakeStorage = m_fakeStorage.metrics();
  out.adoption = m_adoption;
  out.readyToConfirm = m_readyToConfirm;
  out.barrierWaits = m_barrierWaits;
  out.barrierAdvances = m_barrierAdvances;
  out.modeSwitches = m_modeSwitches;
  out.auxiliaryRejects = m_auxiliaryRejects;
  out.stepInterruptions = m_stepInterruptions;
  out.regionalAppliedCost = m_regionalAppliedCost;
  out.serialBaselineCost = m_serialBaselineCost;
  return out;
}

WorldRegionOwnerRegistry const& WorldRegionRuntimeCoordinator::owners() const {
  return m_owners;
}

WorldRegionAuthoritativeOwnerLedger const& WorldRegionRuntimeCoordinator::authority() const {
  return m_authority;
}

}
