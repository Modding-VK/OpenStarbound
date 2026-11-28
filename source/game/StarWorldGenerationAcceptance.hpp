#pragma once

#include "StarByteArray.hpp"
#include "StarWorldGenerationDecodePromotion.hpp"
#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationProductRevisionCache.hpp"
#include "StarWorldGenerationRegionDemandBatch.hpp"
#include "StarWorldGenerationShadowLifecycle.hpp"

#include <cstdint>
#include <functional>

namespace Star {

// H2 m100 cloud-safe acceptance: FakeStorage install bridge, sync-batch
// producers-before-wait, and revisit/prefetch metrics. Never opens live
// WorldStorage / SQLite / WorldThread OS (T1).

enum class WorldGenerationAuthorizedInstallOutcome : uint8_t {
  Applied = 0,
  NotAuthorized,
  StaleToken,
  MissingBytes,
  RefusedEmpty
};

struct WorldGenerationAuthorizedInstallResult {
  WorldGenerationAuthorizedInstallOutcome outcome = WorldGenerationAuthorizedInstallOutcome::NotAuthorized;
  // True only when Applied onto FakeStorage. Never a live WorldStorage write.
  bool appliedToFakeStorage = false;
  bool usesLiveWorldStorage = false;
};

// IO-01 / RAM-02: authorize → token check → apply bytes into FakeStorage.
struct WorldGenerationAuthorizedInstallBridge {
  static constexpr bool UsesLiveWorldStorage = false;
  static constexpr bool OpensSqlite = false;

  uint64_t applied = 0;
  uint64_t staleRefused = 0;
  uint64_t unauthorized = 0;
  uint64_t duplicateDecodeBlocked = 0;

  WorldGenerationAuthorizedInstallResult tryApply(WorldGenerationFakeStorage& storage, uint64_t worldEpoch,
      Vec2U sector, ByteArray const& bytes, uint64_t expectedToken, uint64_t liveToken, bool installAuthorized) {
    WorldGenerationAuthorizedInstallResult out;
    out.usesLiveWorldStorage = UsesLiveWorldStorage;
    if (!installAuthorized) {
      ++unauthorized;
      out.outcome = WorldGenerationAuthorizedInstallOutcome::NotAuthorized;
      return out;
    }
    if (bytes.empty()) {
      out.outcome = WorldGenerationAuthorizedInstallOutcome::RefusedEmpty;
      return out;
    }
    if (expectedToken != liveToken) {
      ++staleRefused;
      out.outcome = WorldGenerationAuthorizedInstallOutcome::StaleToken;
      return out;
    }
    if (!storage.put(worldEpoch, sector, ByteArray(bytes))) {
      out.outcome = WorldGenerationAuthorizedInstallOutcome::MissingBytes;
      return out;
    }
    ++applied;
    out.outcome = WorldGenerationAuthorizedInstallOutcome::Applied;
    out.appliedToFakeStorage = true;
    return out;
  }

  // Decode Prefetch→Visible once, apply install, block a second completion.
  WorldGenerationAuthorizedInstallResult promoteAndApplyOnce(WorldGenerationFakeStorage& storage,
      WorldGenerationDecodePromotionRegistry& registry, WorldGenerationDecodePromotionTicket& ticket,
      WorldGenerationDecodePromotionIdentity const& live, uint64_t worldEpoch, Vec2U sector, ByteArray const& bytes,
      bool installAuthorized) {
    if (ticket.state() == WorldGenerationDecodePromotionState::PendingDecode) {
      if (!ticket.completeDecode(bytes.size(), (uint64_t)bytes.size())) {
        WorldGenerationAuthorizedInstallResult denied;
        denied.outcome = WorldGenerationAuthorizedInstallOutcome::MissingBytes;
        return denied;
      }
    }
    if (!ticket.upgradeToVisible()) {
      WorldGenerationAuthorizedInstallResult denied;
      denied.outcome = WorldGenerationAuthorizedInstallOutcome::NotAuthorized;
      return denied;
    }
    if (!registry.completePromotion(ticket, live)) {
      ++duplicateDecodeBlocked;
      WorldGenerationAuthorizedInstallResult denied;
      denied.outcome = WorldGenerationAuthorizedInstallOutcome::NotAuthorized;
      return denied;
    }
    auto first = tryApply(storage, worldEpoch, sector, bytes, ticket.contentToken(), ticket.contentToken(),
        installAuthorized);
    if (first.outcome != WorldGenerationAuthorizedInstallOutcome::Applied)
      return first;
    if (registry.completePromotion(ticket, live)) {
      WorldGenerationAuthorizedInstallResult bad;
      bad.outcome = WorldGenerationAuthorizedInstallOutcome::NotAuthorized;
      return bad;
    }
    ++duplicateDecodeBlocked;
    return first;
  }
};

// WT-03: plan/admit region, run N independent producers, then mark Ready.
struct WorldGenerationSyncBatchStartup {
  uint64_t producersCompletedBeforeWait = 0;
  uint64_t waitInvocations = 0;
  uint64_t readyOnReturn = 0;

  bool run(WorldGenerationRegionDemandBatch& batch, std::function<bool(Vec2U)> producer) {
    producersCompletedBeforeWait = 0;
    for (auto const& sector : batch.admittedSectors()) {
      if (producer(sector))
        ++producersCompletedBeforeWait;
    }
    ++waitInvocations;
    size_t marked = batch.markAllAdmittedReady();
    readyOnReturn = marked;
    return marked > 0 && producersCompletedBeforeWait >= marked;
  }
};

// Acceptance metrics: revisit/prefetch gain + multi-world retention hygiene.
struct WorldGenerationAcceptanceMetrics {
  uint64_t coldMisses = 0;
  uint64_t revisitHits = 0;
  uint64_t bytesAfterFlush = 0;
  uint64_t worldsCycled = 0;

  bool prefetchGain() const { return revisitHits > 0 && revisitHits >= coldMisses; }
  bool noPersistentGrowth() const { return bytesAfterFlush == 0; }

  void measurePrefetchGain(WorldGenerationProductRevisionCache& cache, WorldGenerationPrefetchPlan const& plan,
      uint64_t worldId) {
    size_t seeded = seedPrefetchPayloads(plan, cache, /*template*/ 1, /*tile*/ 1, worldId, /*asset*/ 1);
    if (plan.sectors.size() > seeded)
      coldMisses += plan.sectors.size() - seeded;
    for (auto const& sector : plan.sectors) {
      WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, sector, 1, 1, 1,
          worldId};
      if (cache.contains(key))
        ++revisitHits;
      else
        ++coldMisses;
    }
  }

  size_t cycleWorlds(WorldGenerationProductRevisionCache& cache, WorldGenerationFakeStorage& storage, size_t worlds,
      size_t seedsPerWorld) {
    worldsCycled = 0;
    for (size_t w = 1; w <= worlds; ++w) {
      WorldGenerationShadowWorldLifecycle life;
      if (!life.open(w, cache, storage))
        continue;
      for (size_t s = 0; s < seedsPerWorld; ++s)
        life.seedSector(Vec2U((uint32_t)s, 0), ByteArray(16, (char)('a' + (int)(w % 26))));
      life.close();
      ++worldsCycled;
    }
    flushShadowProcess(cache, storage);
    bytesAfterFlush = cache.retainedBytes();
    return worldsCycled;
  }
};

}
