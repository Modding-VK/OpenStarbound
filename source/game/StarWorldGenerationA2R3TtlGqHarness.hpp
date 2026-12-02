#pragma once

#include "StarOrderedMap.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"

// A2 residual R3 — cloud-safe Fake observe of generateQueue TTL expire.
// Mirrors WorldStorage::tick eraseWhere on m_generationQueue (product C4):
// remainingTTL -= dt; if <=0 → drop + event "expired" (same string as
// WorldStorage::recordGenerationRequest(..., "expired")).
// Ban: PrefetchPlan TTL tip · S1 expiryRisk preview-as-Ok · DenseUint32 ·
// tip-só-docs. Does not reopen S2/R1/R2.

namespace Star {

struct WorldGenerationA2R3TtlGqFlags {
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
  static constexpr bool AllowsExpiryRiskPreviewAsOk = false;
  static constexpr bool AllowsPrefetchPlanTtlAsOk = false;
  static constexpr bool AllowsS1PreviewOnlyAsOk = false;
};

struct WorldGenerationA2R3TtlGqTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
  static constexpr char const* MissNoTtl = "HARNESS_MISS_NO_TTL";
  static constexpr char const* MissNoExpire = "HARNESS_MISS_NO_EXPIRE";
  static constexpr char const* MissPreviewOnly = "HARNESS_MISS_PREVIEW_ONLY";
  static constexpr char const* MissNoAssets = "HARNESS_MISS_NO_ASSETS";
  static constexpr char const* MissNoLiveWork = "HARNESS_MISS_NO_LIVEWORK";
  static constexpr char const* Probe = "world_generation_a2_r3_ttl_gq_probe";
  static constexpr char const* ExpiredEvent = "expired";
  static constexpr char const* ExpiryRiskPromotedEvent = "expiryRiskPromoted";
};

struct WorldGenerationA2R3ExpireAction {
  unsigned ttlStamped = 0;
  unsigned overdue = 0;
  unsigned expireAction = 0;
  unsigned previewOnly = 0;
  unsigned expiredEvents = 0;
  char const* token = WorldGenerationA2R3TtlGqTokens::MissNoExpire;

  bool aceitaOk() const {
    return ttlStamped >= 1 && expireAction >= 1 && previewOnly == 0
        && expiredEvents >= 1
        && token == WorldGenerationA2R3TtlGqTokens::Ok
        && !WorldGenerationA2R3TtlGqFlags::DenseUint32
        && !WorldGenerationA2R3TtlGqFlags::AllowsExpiryRiskPreviewAsOk
        && !WorldGenerationA2R3TtlGqFlags::AllowsS1PreviewOnlyAsOk;
  }
};

// Fake generation-queue TTL host — cloud-safe, no Root/assets.
class WorldGenerationA2R3TtlGqFakeHost {
public:
  using Sector = Vec2I;

  bool enqueue(Sector sector, float ttlSeconds) {
    if (ttlSeconds <= 0.0f)
      return false;
    auto inserted = m_generationQueue.insert(sector, ttlSeconds);
    if (inserted.second)
      ++m_ttlStamped;
    else
      inserted.first->second = ttlSeconds;
    return true;
  }

  bool contains(Sector sector) const {
    return m_generationQueue.contains(sector);
  }

  size_t queueSize() const {
    return m_generationQueue.size();
  }

  unsigned ttlStampedCount() const {
    return m_ttlStamped;
  }

  unsigned expiredEventCount() const {
    return m_expiredEvents;
  }

  unsigned previewPromoteCount() const {
    return m_previewPromotes;
  }

  List<String> const& events() const {
    return m_events;
  }

  // Mirrors WorldStorage::tick generation-queue eraseWhere (product C4).
  unsigned tickQueueTtl(float dt) {
    if (dt <= 0.0f)
      return 0;
    unsigned dropped = 0;
    eraseWhere(m_generationQueue, [this, dt, &dropped](auto& p) {
      p.second -= dt;
      if (p.second <= 0.0f) {
        m_events.append(WorldGenerationA2R3TtlGqTokens::ExpiredEvent);
        ++m_expiredEvents;
        ++dropped;
        return true;
      }
      return false;
    });
    return dropped;
  }

  // Ban path: S1-style expiryRisk promote must never count as expire_action.
  void recordExpiryRiskPreviewPromote(Sector sector) {
    if (!m_generationQueue.contains(sector))
      return;
    m_generationQueue.toFront(sector);
    m_events.append(WorldGenerationA2R3TtlGqTokens::ExpiryRiskPromotedEvent);
    ++m_previewPromotes;
  }

  WorldGenerationA2R3ExpireAction runExpireScenario(float ttlSeconds, float tickDt) {
    WorldGenerationA2R3ExpireAction line;
    Sector sector{0, 0};
    if (!enqueue(sector, ttlSeconds)) {
      line.token = WorldGenerationA2R3TtlGqTokens::MissNoTtl;
      return line;
    }
    line.ttlStamped = m_ttlStamped;
    if (tickDt + 1e-6f >= ttlSeconds)
      line.overdue = 1;
    unsigned dropped = tickQueueTtl(tickDt);
    line.expireAction = dropped;
    line.expiredEvents = m_expiredEvents;
    line.previewOnly = m_previewPromotes > 0 && dropped == 0 ? 1u : 0u;
    if (line.previewOnly) {
      line.token = WorldGenerationA2R3TtlGqTokens::MissPreviewOnly;
      return line;
    }
    if (dropped == 0 || contains(sector)) {
      line.token = WorldGenerationA2R3TtlGqTokens::MissNoExpire;
      return line;
    }
    line.token = WorldGenerationA2R3TtlGqTokens::Ok;
    return line;
  }

private:
  OrderedHashMap<Sector, float> m_generationQueue;
  List<String> m_events;
  unsigned m_ttlStamped = 0;
  unsigned m_expiredEvents = 0;
  unsigned m_previewPromotes = 0;
};

}
