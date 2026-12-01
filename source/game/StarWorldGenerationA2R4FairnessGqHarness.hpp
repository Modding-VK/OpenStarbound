#pragma once

#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarOrderedMap.hpp"
#include "StarSet.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"

#include <cstdint>

// A2 residual R4 — cloud-safe Fake observe of generateQueue fairness promote.
// Mirrors WorldStorage::generateQueue (product C4 ~1163–1228):
// on fairness interval → oldest sequence still queued → toFront + event
// "fairnessPromoted" (same string as recordGenerationRequest).
// A3 multi-cohort: ≥2 cohortId in one Fake session (proxy multi-world; NOT
// ProductRevisionCache worldId / NOT 2× WorldStorage*).
// Ban: S1 fairness_ok alone · expiryRisk · R3 expire · Prefetch Cache ·
// DenseUint32 · tip-só-docs. Does not reopen S2/R1/R2/R3 ACEITA.
// Cite: internal/a2-r4-tip-gate-GO-9897baaa-2026-12-01.md

namespace Star {

struct WorldGenerationA2R4FairnessGqFlags {
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
  static constexpr bool AllowsS1FairnessOkAloneAsOk = false;
  static constexpr bool AllowsExpiryRiskAsFairness = false;
  static constexpr bool AllowsTtlExpireAsFairness = false;
  static constexpr bool AllowsPrefetchCacheFairnessAsOk = false;
};

struct WorldGenerationA2R4FairnessTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
  static constexpr char const* MissNoPromote = "HARNESS_MISS_NO_PROMOTE";
  static constexpr char const* MissPreviewOnly = "HARNESS_MISS_PREVIEW_ONLY";
  static constexpr char const* MissNoMultiWorld = "HARNESS_MISS_NO_MULTIWORLD";
  static constexpr char const* MissNoAssets = "HARNESS_MISS_NO_ASSETS";
  static constexpr char const* MissNoLiveWork = "HARNESS_MISS_NO_LIVEWORK";
  static constexpr char const* Probe = "world_generation_a2_r4_fairness_gq_probe";
  static constexpr char const* FairnessPromotedEvent = "fairnessPromoted";
  static constexpr char const* ExpiryRiskPromotedEvent = "expiryRiskPromoted";
  static constexpr char const* ExpiredEvent = "expired";
  static constexpr char const* PrefetchCacheFairnessEvent = "prefetchCacheMultiWorld";
};

struct WorldGenerationA2R4FairnessAction {
  unsigned queuedCompeting = 0;
  unsigned fairnessAction = 0;
  unsigned previewOnly = 0;
  unsigned multiCohort = 0;
  unsigned bannedProxy = 0;
  char const* token = WorldGenerationA2R4FairnessTokens::MissNoPromote;

  // Tip-gate GO: fairness_action≥1 ∧ multi_cohort≥1 ∧ preview_only=0 ∧ banned_proxy=0
  bool aceitaOk() const {
    return queuedCompeting >= 2 && fairnessAction >= 1 && multiCohort >= 1
        && previewOnly == 0 && bannedProxy == 0
        && token == WorldGenerationA2R4FairnessTokens::Ok
        && !WorldGenerationA2R4FairnessGqFlags::DenseUint32
        && !WorldGenerationA2R4FairnessGqFlags::AllowsS1FairnessOkAloneAsOk
        && !WorldGenerationA2R4FairnessGqFlags::AllowsExpiryRiskAsFairness
        && !WorldGenerationA2R4FairnessGqFlags::AllowsTtlExpireAsFairness
        && !WorldGenerationA2R4FairnessGqFlags::AllowsPrefetchCacheFairnessAsOk;
  }
};

// Fake generation-queue fairness host — cloud-safe, no Root/assets.
class WorldGenerationA2R4FairnessGqFakeHost {
public:
  using Sector = Vec2I;

  void setFairnessIntervalPasses(unsigned interval) {
    m_fairnessInterval = interval == 0 ? 1u : interval;
  }

  unsigned fairnessIntervalPasses() const {
    return m_fairnessInterval;
  }

  bool enqueue(Sector sector, uint64_t sequenceAge, uint32_t cohortId = 0) {
    auto inserted = m_generationQueue.insert(sector, 1.0f);
    if (!inserted.second)
      inserted.first->second = 1.0f;
    m_sequences.set(sector, sequenceAge);
    m_cohorts.set(sector, cohortId);
    return true;
  }

  // Proximity / starve: move sector to head without fairness event.
  void setProximityHead(Sector sector) {
    if (!m_generationQueue.contains(sector))
      return;
    m_generationQueue.toFront(sector);
  }

  bool contains(Sector sector) const {
    return m_generationQueue.contains(sector);
  }

  size_t queueSize() const {
    return m_generationQueue.size();
  }

  Maybe<Sector> head() const {
    if (m_generationQueue.empty())
      return {};
    return m_generationQueue.firstKey();
  }

  unsigned fairnessPromotedCount() const {
    return m_fairnessPromoted;
  }

  char const* lastPromotedEvent() const {
    return m_lastPromotedEvent;
  }

  unsigned distinctCohortCount() const {
    Set<uint32_t> seen;
    for (auto const& entry : m_cohorts) {
      if (m_generationQueue.contains(entry.first))
        seen.add(entry.second);
    }
    return (unsigned)seen.size();
  }

  List<String> const& events() const {
    return m_events;
  }

  unsigned bannedProxyCount() const {
    return m_bannedProxy;
  }

  // Ban injectors — must never set fairness_action.
  void recordExpiryRiskPreviewPromote(Sector sector) {
    if (!m_generationQueue.contains(sector))
      return;
    m_generationQueue.toFront(sector);
    m_events.append(WorldGenerationA2R4FairnessTokens::ExpiryRiskPromotedEvent);
    ++m_bannedProxy;
  }

  void recordTtlExpireProxy(Sector sector) {
    if (!m_generationQueue.contains(sector))
      return;
    m_events.append(WorldGenerationA2R4FairnessTokens::ExpiredEvent);
    ++m_bannedProxy;
  }

  void recordPrefetchCacheMultiWorldProxy() {
    m_events.append(WorldGenerationA2R4FairnessTokens::PrefetchCacheFairnessEvent);
    ++m_bannedProxy;
  }

  // Mirrors generateQueue fairness interval promote of oldest sequence.
  unsigned tickFairnessPasses(unsigned passes) {
    unsigned promoted = 0;
    for (unsigned i = 0; i < passes; ++i) {
      if (m_generationQueue.empty())
        break;
      ++m_generationFairnessPasses;
      if (m_generationFairnessPasses % m_fairnessInterval != 0)
        continue;
      Maybe<Sector> oldest;
      uint64_t oldestSequence = 0;
      for (auto const& entry : m_sequences) {
        if (!m_generationQueue.contains(entry.first))
          continue;
        if (!oldest || entry.second < oldestSequence) {
          oldest = entry.first;
          oldestSequence = entry.second;
        }
      }
      if (!oldest)
        continue;
      auto selected = m_generationQueue.firstKey();
      if (selected != *oldest) {
        m_generationQueue.toFront(*oldest);
        m_events.append(WorldGenerationA2R4FairnessTokens::FairnessPromotedEvent);
        m_lastPromotedEvent = WorldGenerationA2R4FairnessTokens::FairnessPromotedEvent;
        ++m_fairnessPromoted;
        ++promoted;
        m_lastPromotedCohort = m_cohorts.value(*oldest);
      } else {
        // alreadySelected — still counts as reserved target, not a promote action
        m_lastPromotedEvent = WorldGenerationA2R4FairnessTokens::FairnessPromotedEvent;
      }
    }
    return promoted;
  }

  Maybe<uint32_t> lastPromotedCohort() const {
    return m_lastPromotedCohort;
  }

  // Happy path A3: two cohorts, starve oldest, interval promote across cohorts.
  WorldGenerationA2R4FairnessAction runMultiCohortFairnessScenario() {
    WorldGenerationA2R4FairnessAction line;
    clear();
    setFairnessIntervalPasses(1);
    Sector near{1, 0};
    Sector old{0, 0};
    enqueue(near, /*sequenceAge=*/10, /*cohortId=*/1);
    enqueue(old, /*sequenceAge=*/1, /*cohortId=*/2);
    setProximityHead(near);
    line.queuedCompeting = (unsigned)queueSize();
    line.multiCohort = distinctCohortCount() >= 2 ? 1u : 0u;
    if (line.multiCohort == 0) {
      line.token = WorldGenerationA2R4FairnessTokens::MissNoMultiWorld;
      return line;
    }
    unsigned promoted = tickFairnessPasses(1);
    line.fairnessAction = promoted;
    line.bannedProxy = m_bannedProxy;
    line.previewOnly = 0;
    auto after = head();
    if (promoted == 0 || !after || *after != old) {
      line.token = WorldGenerationA2R4FairnessTokens::MissNoPromote;
      return line;
    }
    line.token = WorldGenerationA2R4FairnessTokens::Ok;
    return line;
  }

  // S1-style preview token without fairness promote — must not aceitaOk.
  WorldGenerationA2R4FairnessAction runPreviewOnlyScenario() {
    WorldGenerationA2R4FairnessAction line;
    line.queuedCompeting = 2;
    line.fairnessAction = 0;
    line.multiCohort = 1;
    line.previewOnly = 1;
    line.bannedProxy = 0;
    line.token = WorldGenerationA2R4FairnessTokens::MissPreviewOnly;
    return line;
  }

  void clear() {
    m_generationQueue.clear();
    m_sequences.clear();
    m_cohorts.clear();
    m_events.clear();
    m_generationFairnessPasses = 0;
    m_fairnessPromoted = 0;
    m_bannedProxy = 0;
    m_lastPromotedEvent = nullptr;
    m_lastPromotedCohort.reset();
  }

private:
  OrderedHashMap<Sector, float> m_generationQueue;
  Map<Sector, uint64_t> m_sequences;
  Map<Sector, uint32_t> m_cohorts;
  List<String> m_events;
  unsigned m_fairnessInterval = 4;
  uint64_t m_generationFairnessPasses = 0;
  unsigned m_fairnessPromoted = 0;
  unsigned m_bannedProxy = 0;
  char const* m_lastPromotedEvent = nullptr;
  Maybe<uint32_t> m_lastPromotedCohort;
};

}
