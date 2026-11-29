#pragma once

#include "StarList.hpp"
#include "StarWorldGenerationRegionDemandBatch.hpp"
#include "StarWorldRegionRuntime.hpp"
#include "StarWorldRegionStorageLoadShadow.hpp"

#include <cstdint>

namespace Star {

// R1-BRIDGE BR-02 + P3 glue: interest batches → noteInterest/releaseInterest,
// optionally auto-promote/demote WorldRegionStorageLoadShadow tokens to mirror
// MemberLevel (Tiles/Entities). Cloud-safe: no WorldServer / WorldStorage / SQLite.
struct WorldRegionInterestRequest {
  Vec2U sector{};
  WorldRegionMemberLevel level = WorldRegionMemberLevel::Queued;
};

enum class WorldRegionInterestStreamingApplyMode : uint8_t {
  ReadyOnly = 0,
  AdmittedOrReady = 1
};

struct WorldRegionInterestStreamingMetrics {
  uint64_t noted = 0;
  uint64_t ignoredQueued = 0;
  uint64_t rejected = 0;
  uint64_t sectorNotInstalled = 0;
  uint64_t creationFailed = 0;
  uint64_t unknownRegion = 0;
  uint64_t memberRemoved = 0;
  uint64_t drainStarted = 0;
  uint64_t ownerRetired = 0;
  uint64_t releaseUnchanged = 0;
  uint64_t installs = 0;
  uint64_t batchApplies = 0;
  uint64_t batchReleases = 0;
  uint64_t loadPromotes = 0;
  uint64_t loadDemotes = 0;
  uint64_t loadPromoteSkipped = 0;
};

class WorldRegionInterestStreamingHarness {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool RunsLiveStreaming = false;

  explicit WorldRegionInterestStreamingHarness(WorldRegionRuntimeCoordinator& runtime,
      WorldRegionStorageLoadShadow* loadShadow = nullptr)
    : m_runtime(runtime), m_loadShadow(loadShadow) {}

  void setLoadShadow(WorldRegionStorageLoadShadow* loadShadow) { m_loadShadow = loadShadow; }
  WorldRegionStorageLoadShadow* loadShadow() const { return m_loadShadow; }

  WorldRegionRuntimeCoordinator& runtime() { return m_runtime; }
  WorldRegionRuntimeCoordinator const& runtime() const { return m_runtime; }
  WorldRegionInterestStreamingMetrics metrics() const { return m_metrics; }

  // Install FakeStorage for any request that is above Queued when the runtime
  // requires installed sectors. Idempotent AlreadyInstalled is fine.
  size_t installForBatch(List<WorldRegionInterestRequest> const& requests) {
    size_t installed = 0;
    if (!m_runtime.requireInstalledSectors())
      return 0;
    for (auto const& req : requests) {
      if (req.level == WorldRegionMemberLevel::Queued || req.level == WorldRegionMemberLevel::None)
        continue;
      auto result = m_runtime.fakeStorage().installSector(req.sector);
      if (result == WorldRegionFakeStorageInstallResult::Installed) {
        ++installed;
        ++m_metrics.installs;
      }
    }
    return installed;
  }

  WorldRegionInterestStreamingMetrics applyBatch(List<WorldRegionInterestRequest> const& requests,
      bool installMissing = true) {
    if (installMissing)
      installForBatch(requests);
    for (auto const& req : requests) {
      auto note = m_runtime.noteInterest(req.sector, req.level);
      recordNote(note);
      if (note == WorldRegionRuntimeInterestResult::Noted)
        autoPromoteLoad(req.sector, req.level);
    }
    ++m_metrics.batchApplies;
    return m_metrics;
  }

  // Bridge read-only H1 WT-03 RegionDemandBatch → noteInterest. Iterates the
  // demand rectangle; does not mutate the H1 batch.
  WorldRegionInterestStreamingMetrics applyDemandBatch(WorldGenerationRegionDemandBatch const& batch,
      WorldRegionMemberLevel level, WorldRegionInterestStreamingApplyMode mode =
          WorldRegionInterestStreamingApplyMode::ReadyOnly,
      bool installMissing = true) {
    List<WorldRegionInterestRequest> requests;
    auto origin = batch.regionOrigin();
    auto size = batch.regionSize();
    for (unsigned y = 0; y < size[1]; ++y) {
      for (unsigned x = 0; x < size[0]; ++x) {
        Vec2U sector{origin[0] + x, origin[1] + y};
        auto state = batch.state(sector);
        bool take = false;
        if (mode == WorldRegionInterestStreamingApplyMode::ReadyOnly)
          take = state == WorldGenerationRegionDemandState::Ready;
        else
          take = state == WorldGenerationRegionDemandState::Ready
              || state == WorldGenerationRegionDemandState::Admitted;
        if (take)
          requests.append(WorldRegionInterestRequest{sector, level});
      }
    }
    return applyBatch(requests, installMissing);
  }

  WorldRegionInterestStreamingMetrics releaseBatch(List<Vec2U> const& sectors) {
    for (auto const& sector : sectors) {
      auto released = m_runtime.releaseInterest(sector);
      recordRelease(released);
      if (released == WorldRegionOwnerReleaseResult::MemberRemoved
          || released == WorldRegionOwnerReleaseResult::DrainStarted
          || released == WorldRegionOwnerReleaseResult::OwnerRetired)
        autoDemoteLoad(sector);
    }
    ++m_metrics.batchReleases;
    return m_metrics;
  }

private:
  static Maybe<WorldRegionSectorLoadLevel> loadLevelForMember(WorldRegionMemberLevel level) {
    switch (level) {
      case WorldRegionMemberLevel::Tiles:
        return WorldRegionSectorLoadLevel::Tiles;
      case WorldRegionMemberLevel::Entities:
        return WorldRegionSectorLoadLevel::Entities;
      case WorldRegionMemberLevel::None:
      case WorldRegionMemberLevel::Queued:
        return {};
    }
    return {};
  }

  void autoPromoteLoad(Vec2U const& sector, WorldRegionMemberLevel level) {
    if (!m_loadShadow) {
      ++m_metrics.loadPromoteSkipped;
      return;
    }
    auto target = loadLevelForMember(level);
    if (!target) {
      ++m_metrics.loadPromoteSkipped;
      return;
    }
    auto result = m_loadShadow->promoteTo(sector, *target);
    if (result == WorldRegionStorageLoadResult::Applied
        || result == WorldRegionStorageLoadResult::AlreadyAtLevel)
      ++m_metrics.loadPromotes;
  }

  void autoDemoteLoad(Vec2U const& sector) {
    if (!m_loadShadow)
      return;
    auto result = m_loadShadow->demoteTo(sector, WorldRegionSectorLoadLevel::None);
    if (result == WorldRegionStorageLoadResult::Applied
        || result == WorldRegionStorageLoadResult::AlreadyAtLevel)
      ++m_metrics.loadDemotes;
  }

  void recordNote(WorldRegionRuntimeInterestResult result) {
    switch (result) {
      case WorldRegionRuntimeInterestResult::Noted:
        ++m_metrics.noted;
        break;
      case WorldRegionRuntimeInterestResult::IgnoredQueued:
        ++m_metrics.ignoredQueued;
        break;
      case WorldRegionRuntimeInterestResult::Rejected:
      case WorldRegionRuntimeInterestResult::LegacyOnly:
        ++m_metrics.rejected;
        break;
      case WorldRegionRuntimeInterestResult::SectorNotInstalled:
        ++m_metrics.sectorNotInstalled;
        break;
      case WorldRegionRuntimeInterestResult::CreationFailed:
        ++m_metrics.creationFailed;
        break;
      case WorldRegionRuntimeInterestResult::UnknownRegion:
        ++m_metrics.unknownRegion;
        break;
    }
  }

  void recordRelease(WorldRegionOwnerReleaseResult result) {
    switch (result) {
      case WorldRegionOwnerReleaseResult::MemberRemoved:
        ++m_metrics.memberRemoved;
        break;
      case WorldRegionOwnerReleaseResult::DrainStarted:
        ++m_metrics.drainStarted;
        break;
      case WorldRegionOwnerReleaseResult::OwnerRetired:
        ++m_metrics.ownerRetired;
        break;
      case WorldRegionOwnerReleaseResult::Unchanged:
      case WorldRegionOwnerReleaseResult::PendingWork:
      case WorldRegionOwnerReleaseResult::Foreign:
      case WorldRegionOwnerReleaseResult::NotMember:
      case WorldRegionOwnerReleaseResult::UnknownRegion:
        ++m_metrics.releaseUnchanged;
        break;
    }
  }

  WorldRegionRuntimeCoordinator& m_runtime;
  WorldRegionStorageLoadShadow* m_loadShadow = nullptr;
  WorldRegionInterestStreamingMetrics m_metrics;
};

}
