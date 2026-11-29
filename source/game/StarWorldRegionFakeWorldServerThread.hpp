#pragma once

#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarWorldRegionInterestStreamingHarness.hpp"
#include "StarWorldRegionRegionalSnapshotShadow.hpp"
#include "StarWorldRegionRuntime.hpp"
#include "StarWorldRegionStorageLoadShadow.hpp"

#include <cstdint>

namespace Star {

// R1-BRIDGE BR-05-H m25: Fake WorldServerThread shadow harness.
// One synthetic tick wires FakeInterest → RuntimeCoordinator::noteInterest →
// StorageLoadShadow promote → RegionalSnapshotShadow capture/store →
// consumeReadOnly by the active owner identity.
//
// Cloud-safe stub: no WorldServerThread construction, no .world / SQLite, no MP,
// no GUI / mouse. Does not claim full BR-05 live surfaces (.world write, live
// WST, MP) — those remain Desktop residual under an explicit sample manifesto.
struct WorldRegionFakeWstTickRequest {
  List<WorldRegionInterestRequest> interest;
  WorldRegionSectorLoadLevel promoteLevel = WorldRegionSectorLoadLevel::Tiles;
  bool promoteInstalled = true;
  bool captureSnapshots = true;
  bool consumeByActiveOwner = true;
};

struct WorldRegionFakeWstTickResult {
  uint64_t step = 0;
  uint64_t noted = 0;
  uint64_t promoted = 0;
  uint64_t promoteRejected = 0;
  uint64_t snapshotsCaptured = 0;
  uint64_t versionsStored = 0;
  uint64_t consumed = 0;
  uint64_t consumeRejected = 0;
  uint64_t ownersAfter = 0;
  bool ran = false;
};

struct WorldRegionFakeWstMetrics {
  uint64_t ticks = 0;
  uint64_t noted = 0;
  uint64_t promoted = 0;
  uint64_t promoteRejected = 0;
  uint64_t snapshotsCaptured = 0;
  uint64_t versionsStored = 0;
  uint64_t consumed = 0;
  uint64_t consumeRejected = 0;
};

class WorldRegionFakeWorldServerThread {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool ConstructsWorldServerThread = false;
  static constexpr bool OpensMultiplayer = false;
  static constexpr bool RequiresGui = false;

  explicit WorldRegionFakeWorldServerThread(uint64_t worldEpoch, WorldRegionPartition partition,
      bool requireInstalledSectors = true)
    : m_runtime(worldEpoch, std::move(partition), /*creationAllowed*/ true, /*regionalMode*/ true,
          requireInstalledSectors),
      m_loadShadow(m_runtime.fakeStorage()),
      m_interest(m_runtime, &m_loadShadow),
      m_snapshots(m_runtime.owners().partition(), m_runtime.fakeStorage(), &m_loadShadow) {}

  WorldRegionRuntimeCoordinator& runtime() { return m_runtime; }
  WorldRegionRuntimeCoordinator const& runtime() const { return m_runtime; }
  WorldRegionInterestStreamingHarness& interest() { return m_interest; }
  WorldRegionStorageLoadShadow& loadShadow() { return m_loadShadow; }
  WorldRegionRegionalSnapshotShadow& snapshots() { return m_snapshots; }
  WorldRegionFakeWstMetrics metrics() const { return m_metrics; }
  uint64_t step() const { return m_step; }

  // Synthetic headless tick — FakeWST stand-in for one WorldServerThread update
  // without constructing the live thread or touching product storage.
  WorldRegionFakeWstTickResult tickOnce(WorldRegionFakeWstTickRequest const& request) {
    WorldRegionFakeWstTickResult result;
    result.step = ++m_step;
    result.ran = true;

    auto interestMetricsBefore = m_interest.metrics();
    m_interest.applyBatch(request.interest, /*installMissing*/ true);
    auto interestMetricsAfter = m_interest.metrics();
    result.noted = interestMetricsAfter.noted - interestMetricsBefore.noted;
    m_metrics.noted += result.noted;

    // Keep snapshot discovery index aligned with installs performed by interest.
    for (auto const& req : request.interest) {
      if (m_runtime.fakeStorage().isInstalled(req.sector))
        m_snapshots.noteInstalled(req.sector);
    }
    m_snapshots.noteInstalledFromStorage(m_runtime.fakeStorage().installedSectors());

    if (request.promoteInstalled) {
      for (auto const& sector : m_runtime.fakeStorage().installedSectors()) {
        auto promote = m_loadShadow.promoteTo(sector, request.promoteLevel);
        if (promote == WorldRegionStorageLoadResult::Applied
            || promote == WorldRegionStorageLoadResult::AlreadyAtLevel) {
          ++result.promoted;
          ++m_metrics.promoted;
        } else {
          ++result.promoteRejected;
          ++m_metrics.promoteRejected;
        }
      }
    }

    if (request.captureSnapshots) {
      auto frame = m_snapshots.captureRegionalSnapshots(result.step);
      if (frame) {
        result.snapshotsCaptured = frame->size();
        m_metrics.snapshotsCaptured += result.snapshotsCaptured;
        for (auto const& snap : *frame) {
          auto version = m_snapshots.storeVersioned(m_runtime.worldEpoch(), snap);
          if (!version)
            continue;
          ++result.versionsStored;
          ++m_metrics.versionsStored;
          if (!request.consumeByActiveOwner)
            continue;
          auto owner = m_runtime.activeOwner(snap.region);
          if (!owner) {
            ++result.consumeRejected;
            ++m_metrics.consumeRejected;
            continue;
          }
          if (m_snapshots.consumeReadOnly(*owner, *version)) {
            ++result.consumed;
            ++m_metrics.consumed;
          } else {
            ++result.consumeRejected;
            ++m_metrics.consumeRejected;
          }
        }
      }
    }

    result.ownersAfter = m_runtime.ownerCount();
    ++m_metrics.ticks;
    m_runtime.advanceClock();
    return result;
  }

private:
  WorldRegionRuntimeCoordinator m_runtime;
  WorldRegionStorageLoadShadow m_loadShadow;
  WorldRegionInterestStreamingHarness m_interest;
  WorldRegionRegionalSnapshotShadow m_snapshots;
  WorldRegionFakeWstMetrics m_metrics;
  uint64_t m_step = 0;
};

}
