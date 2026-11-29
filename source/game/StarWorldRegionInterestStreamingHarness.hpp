#pragma once

#include "StarList.hpp"
#include "StarWorldGenerationRegionDemandBatch.hpp"
#include "StarWorldRegionRuntime.hpp"

#include <cstdint>

namespace Star {

// R1-BRIDGE BR-02 m25: streaming interest harness — H1-style demand/interest
// batches feed WorldRegionRuntimeCoordinator::noteInterest / releaseInterest.
// Cloud-safe: no WorldServer, WorldStorage, SQLite, or live DAG wait loops.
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
};

class WorldRegionInterestStreamingHarness {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool RunsLiveStreaming = false;

  explicit WorldRegionInterestStreamingHarness(WorldRegionRuntimeCoordinator& runtime) : m_runtime(runtime) {}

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
    for (auto const& req : requests)
      recordNote(m_runtime.noteInterest(req.sector, req.level));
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
    for (auto const& sector : sectors)
      recordRelease(m_runtime.releaseInterest(sector));
    ++m_metrics.batchReleases;
    return m_metrics;
  }

private:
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
  WorldRegionInterestStreamingMetrics m_metrics;
};

}
