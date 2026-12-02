#include "StarWorldGenerationPrivateComputeContext.hpp"

namespace Star {

WorldGenerationPrivateComputeContext::WorldGenerationPrivateComputeContext(
    WorldGenerationSelectorContextIdentity selectors, WorldGenerationBaseTilesIdentity baseTiles,
    WorldGenerationH0GateSnapshot gates, WorldGenerationSectorShadow shadow)
  : m_selectors(std::move(selectors)), m_baseTiles(std::move(baseTiles)), m_gates(gates),
    m_shadow(std::move(shadow)) {}

WorldGenerationH0GateSnapshot WorldGenerationPrivateComputeContext::evaluateGates(
    WorldGenerationSelectorContextIdentity const& selectors,
    WorldGenerationBaseTilesIdentity const& baseTiles, uint64_t liveTemplateRevision,
    uint64_t assetGeneration, uint64_t expectedAssetGeneration, bool shadowAdmitted) {
  WorldGenerationH0GateSnapshot gates;
  gates.worldEpoch = selectors.worldEpoch;
  gates.templateRevision = selectors.templateRevision;
  gates.assetGeneration = assetGeneration;
  gates.identityAligned = selectors.valid() && baseTiles.valid()
      && selectors.templateRevision == baseTiles.templateRevision
      && selectors.worldEpoch == baseTiles.task.worldEpoch
      && selectors.worldWidth == baseTiles.worldSize[0];
  gates.liveRevisionFresh = gates.identityAligned
      && liveTemplateRevision == selectors.templateRevision;
  gates.assetGenerationFresh = assetGeneration == expectedAssetGeneration;
  gates.shadowAdmitted = shadowAdmitted;
  return gates;
}

std::optional<WorldGenerationPrivateComputeContext> WorldGenerationPrivateComputeContext::tryOpen(
    WorldGenerationMemoryLedger& ledger,
    WorldGenerationSelectorContextIdentity selectorIdentity,
    WorldGenerationBaseTilesIdentity baseTilesIdentity, uint64_t liveTemplateRevision,
    uint64_t assetGeneration, uint64_t expectedAssetGeneration) {
  auto pre = evaluateGates(selectorIdentity, baseTilesIdentity, liveTemplateRevision, assetGeneration,
      expectedAssetGeneration, false);
  if (!pre.identityAligned || !pre.liveRevisionFresh || !pre.assetGenerationFresh)
    return std::nullopt;

  auto shadow = WorldGenerationSectorShadow::tryAdmit(ledger, baseTilesIdentity);
  if (!shadow)
    return std::nullopt;

  auto gates = evaluateGates(selectorIdentity, baseTilesIdentity, liveTemplateRevision, assetGeneration,
      expectedAssetGeneration, true);
  if (!gates.allPassed()) {
    shadow->discard();
    return std::nullopt;
  }
  return WorldGenerationPrivateComputeContext(std::move(selectorIdentity), std::move(baseTilesIdentity),
      gates, std::move(*shadow));
}

bool WorldGenerationPrivateComputeContext::canReuse(uint64_t worldEpoch, uint64_t templateRevision,
    uint64_t assetGeneration) const {
  if (!active() || !m_gates.allPassed())
    return false;
  return m_gates.worldEpoch == worldEpoch && m_gates.templateRevision == templateRevision
      && m_gates.assetGeneration == assetGeneration;
}

WorldGenerationPrivateComputeOutcome WorldGenerationPrivateComputeContext::revalidate(
    uint64_t liveTemplateRevision, uint64_t liveAssetGeneration) {
  if (!m_shadow || !m_shadow->active())
    return WorldGenerationPrivateComputeOutcome::ShadowInactive;

  if (liveTemplateRevision != m_gates.templateRevision) {
    m_gates.liveRevisionFresh = false;
    return WorldGenerationPrivateComputeOutcome::StaleRevision;
  }
  if (liveAssetGeneration != m_gates.assetGeneration) {
    m_gates.assetGenerationFresh = false;
    return WorldGenerationPrivateComputeOutcome::StaleAssetGeneration;
  }
  m_gates.liveRevisionFresh = true;
  m_gates.assetGenerationFresh = true;
  m_gates.shadowAdmitted = m_shadow->active();
  return m_gates.allPassed() ? WorldGenerationPrivateComputeOutcome::Ready
                             : WorldGenerationPrivateComputeOutcome::GateRefused;
}

Maybe<WorldGenerationPreparedProductId> WorldGenerationPrivateComputeContext::handoffPrepared(
    WorldGenerationPreparedSectorStore& store, WorldGenerationPreparedProductIdentity productIdentity) {
  if (!active() || !m_gates.allPassed())
    return {};
  if (!m_shadow->matches(m_baseTiles))
    return {};
  if (productIdentity.templateRevision != m_gates.templateRevision)
    return {};
  // Product sector is Vec2I; task sector is Vec2U — compare numeric values.
  if (productIdentity.sector[0] != (int)m_baseTiles.task.sector[0]
      || productIdentity.sector[1] != (int)m_baseTiles.task.sector[1])
    return {};

  auto product = WorldGenerationPreparedSectorStore::makeBaseTilesPrivate(
      std::move(productIdentity), m_baseTiles, WorldGenerationSectorShadow::retainedBytes());
  // Handoff never authorizes live install in this cloud-safe slice.
  if (product.canInstall())
    return {};
  return store.put(std::move(product));
}

void WorldGenerationPrivateComputeContext::discard() {
  if (m_shadow)
    m_shadow->discard();
  m_shadow.reset();
  m_gates.shadowAdmitted = false;
  m_gates.liveRevisionFresh = false;
  m_gates.assetGenerationFresh = false;
  m_gates.identityAligned = false;
}

}
