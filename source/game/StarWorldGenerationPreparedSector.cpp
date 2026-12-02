#include "StarWorldGenerationPreparedSector.hpp"
#include "StarMathCommon.hpp"
#include "StarSet.hpp"

namespace Star {

bool WorldGenerationPreparedProductIdentity::operator==(
    WorldGenerationPreparedProductIdentity const& other) const {
  return sector == other.sector && templateRevision == other.templateRevision
      && distributionRevision == other.distributionRevision
      && placementEpoch == other.placementEpoch;
}

bool WorldGenerationPreparedTerrainFieldsPayload::valid() const {
  if (fieldRevision == 0 || width == 0 || height == 0 || sampleBytes == 0)
    return false;
  if (!sampleBody.empty() && sampleBody.size() != sampleBytes)
    return false;
  return true;
}

uint64_t WorldGenerationPreparedTerrainFieldsPayload::contentToken() const {
  uint64_t h = fieldRevision;
  h ^= biomeToken + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  h ^= terrainToken + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  h ^= ((uint64_t)width << 32) | height;
  h ^= sampleBytes;
  if (!sampleBody.empty()) {
    char const* p = sampleBody.ptr();
    for (size_t i = 0; i < sampleBody.size(); ++i)
      h ^= (uint64_t)(uint8_t)p[i] + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  }
  return h ? h : 1;
}

bool WorldGenerationPreparedStepDeltaPayload::valid() const {
  return semanticVersion != 0 && deltaBytes != 0;
}

uint64_t WorldGenerationPreparedStepDeltaPayload::contentToken() const {
  uint64_t h = semanticVersion;
  h ^= readSetToken + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  h ^= writeSetToken + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  h ^= (uint64_t)stageCode << 56;
  h ^= deltaBytes;
  return h ? h : 1;
}

bool WorldGenerationPreparedWorldStoragePath::operator==(
    WorldGenerationPreparedWorldStoragePath const& other) const {
  return worldEpoch == other.worldEpoch && sector == other.sector && productId == other.productId
      && kind == other.kind;
}

bool WorldGenerationPreparedWorldStoragePath::operator<(
    WorldGenerationPreparedWorldStoragePath const& other) const {
  if (worldEpoch != other.worldEpoch)
    return worldEpoch < other.worldEpoch;
  if (sector != other.sector)
    return sector < other.sector;
  if (productId != other.productId)
    return productId < other.productId;
  return (uint8_t)kind < (uint8_t)other.kind;
}

bool WorldGenerationPreparedSectorProduct::matches(
    WorldGenerationPreparedProductIdentity const& expected) const {
  return identity == expected;
}

bool WorldGenerationPreparedSectorProduct::mutatesPersistedLevel() const {
  return false;
}

bool WorldGenerationPreparedSectorProduct::canInstall() const {
  if (kind != WorldGenerationPreparedProductKind::BaseTilesPrivate)
    return false;
  return baseTiles && baseTiles->installAuthorized && baseTiles->ticket.valid();
}

uint64_t WorldGenerationPreparedSectorStore::hashIdentity(
    WorldGenerationPreparedProductIdentity const& identity) {
  uint64_t h = 14695981039346656037ull;
  auto mix = [&](uint64_t v) {
    h ^= v;
    h *= 1099511628211ull;
  };
  mix((uint64_t)(uint32_t)identity.sector[0]);
  mix((uint64_t)(uint32_t)identity.sector[1]);
  mix(identity.templateRevision);
  mix(identity.distributionRevision);
  mix(identity.placementEpoch);
  return h;
}

WorldGenerationPreparedPayloadView WorldGenerationPreparedSectorStore::buildPayloadView(
    WorldGenerationPreparedProductId id, WorldGenerationPreparedSectorProduct const& product) {
  WorldGenerationPreparedPayloadView view;
  view.productId = id;
  view.kind = product.kind;
  view.identity = product.identity;
  view.installAuthorized = product.canInstall() || product.liveInstallAuthorized;
  switch (product.kind) {
    case WorldGenerationPreparedProductKind::Empty:
      view.payloadBytes = 0;
      view.contentToken = hashIdentity(product.identity);
      break;
    case WorldGenerationPreparedProductKind::OrderedCandidates:
      view.payloadBytes = product.candidates.size() * sizeof(WorldGenerationPlacementId);
      view.contentToken = hashIdentity(product.identity) ^ (uint64_t)product.candidates.size();
      break;
    case WorldGenerationPreparedProductKind::BaseTilesPrivate:
      if (product.baseTiles) {
        view.payloadBytes = product.baseTiles->retainedBytes;
        view.contentToken = hashIdentity(product.identity) ^ product.baseTiles->ticket.tileRevision
            ^ (product.baseTiles->ticket.templateRevision << 1);
        view.installAuthorized =
            product.baseTiles->installAuthorized || product.liveInstallAuthorized;
      }
      break;
    case WorldGenerationPreparedProductKind::TerrainFields:
      if (product.terrainFields && product.terrainFields->valid()) {
        view.payloadBytes = product.terrainFields->sampleBytes;
        view.contentToken = product.terrainFields->contentToken();
      } else {
        view.payloadBytes = product.opaquePayloadBytes;
        view.contentToken = product.opaqueContentToken ? product.opaqueContentToken
                                                       : hashIdentity(product.identity);
      }
      break;
    case WorldGenerationPreparedProductKind::StepDelta:
      if (product.stepDelta && product.stepDelta->valid()) {
        view.payloadBytes = product.stepDelta->deltaBytes;
        view.contentToken = product.stepDelta->contentToken();
      } else {
        view.payloadBytes = product.opaquePayloadBytes;
        view.contentToken = product.opaqueContentToken ? product.opaqueContentToken
                                                       : hashIdentity(product.identity);
      }
      break;
  }
  return view;
}

List<WorldGenerationMicroDungeonCandidate> WorldGenerationPreparedSectorStore::selectOrderedCandidates(
    WorldGenerationPreparedProductIdentity const& identity,
    uint64_t templateContentToken,
    List<String> const& dungeonCatalog,
    uint64_t selectionSeed,
    size_t maxCandidates) {
  List<WorldGenerationMicroDungeonCandidate> selected;
  if (dungeonCatalog.empty() || maxCandidates == 0)
    return selected;
  uint64_t state = selectionSeed ^ templateContentToken ^ hashIdentity(identity);
  if (!state)
    state = 1;
  size_t catalogSize = dungeonCatalog.size();
  size_t want = min(maxCandidates, catalogSize);
  Set<size_t> used;
  while (selected.size() < want) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    size_t index = (size_t)(state % catalogSize);
    size_t guard = 0;
    while (used.contains(index) && guard < catalogSize) {
      index = (index + 1) % catalogSize;
      ++guard;
    }
    if (used.contains(index))
      break;
    used.add(index);
    WorldGenerationMicroDungeonCandidate candidate;
    candidate.placementId = (WorldGenerationPlacementId)(selected.size() + 1);
    candidate.dungeonName = dungeonCatalog[index];
    candidate.position = {
        identity.sector[0] * 32 + (int)(state & 31),
        identity.sector[1] * 32 + (int)((state >> 5) & 31)};
    candidate.seed = state;
    selected.append(std::move(candidate));
  }
  return selected;
}

bool WorldGenerationPreparedSectorStore::placementEpochStale(
    WorldGenerationPreparedSectorProduct const& product, uint64_t livePlacementEpoch) {
  return product.identity.placementEpoch != livePlacementEpoch;
}

WorldGenerationPreparedSectorProduct WorldGenerationPreparedSectorStore::makeEmpty(
    WorldGenerationPreparedProductIdentity identity) {
  WorldGenerationPreparedSectorProduct product;
  product.identity = std::move(identity);
  product.kind = WorldGenerationPreparedProductKind::Empty;
  return product;
}

WorldGenerationPreparedSectorProduct WorldGenerationPreparedSectorStore::makeOrderedCandidates(
    WorldGenerationPreparedProductIdentity identity,
    List<WorldGenerationMicroDungeonCandidate> candidates) {
  WorldGenerationPreparedSectorProduct product;
  product.identity = std::move(identity);
  product.kind = WorldGenerationPreparedProductKind::OrderedCandidates;
  product.candidates = std::move(candidates);
  return product;
}

WorldGenerationPreparedSectorProduct WorldGenerationPreparedSectorStore::makeBaseTilesPrivate(
    WorldGenerationPreparedProductIdentity identity,
    WorldGenerationBaseTilesIdentity ticket,
    size_t retainedBytes) {
  WorldGenerationPreparedSectorProduct product;
  product.identity = std::move(identity);
  product.kind = WorldGenerationPreparedProductKind::BaseTilesPrivate;
  WorldGenerationPreparedBaseTilesRef ref;
  ref.ticket = std::move(ticket);
  ref.retainedBytes = retainedBytes;
  ref.installAuthorized = false;
  product.baseTiles = std::move(ref);
  return product;
}

WorldGenerationPreparedSectorProduct WorldGenerationPreparedSectorStore::makeTerrainFields(
    WorldGenerationPreparedProductIdentity identity,
    WorldGenerationPreparedTerrainFieldsPayload payload) {
  WorldGenerationPreparedSectorProduct product;
  product.identity = std::move(identity);
  product.kind = WorldGenerationPreparedProductKind::TerrainFields;
  product.opaqueContentToken = payload.contentToken();
  product.opaquePayloadBytes = payload.sampleBytes;
  product.terrainFields = std::move(payload);
  return product;
}

WorldGenerationPreparedSectorProduct WorldGenerationPreparedSectorStore::makeTerrainFields(
    WorldGenerationPreparedProductIdentity identity, uint64_t contentToken, size_t payloadBytes) {
  WorldGenerationPreparedSectorProduct product;
  product.identity = std::move(identity);
  product.kind = WorldGenerationPreparedProductKind::TerrainFields;
  product.opaqueContentToken = contentToken;
  product.opaquePayloadBytes = payloadBytes;
  return product;
}

WorldGenerationPreparedSectorProduct WorldGenerationPreparedSectorStore::makeStepDelta(
    WorldGenerationPreparedProductIdentity identity,
    WorldGenerationPreparedStepDeltaPayload payload) {
  WorldGenerationPreparedSectorProduct product;
  product.identity = std::move(identity);
  product.kind = WorldGenerationPreparedProductKind::StepDelta;
  product.opaqueContentToken = payload.contentToken();
  product.opaquePayloadBytes = payload.deltaBytes;
  product.stepDelta = std::move(payload);
  return product;
}

WorldGenerationPreparedSectorProduct WorldGenerationPreparedSectorStore::makeStepDelta(
    WorldGenerationPreparedProductIdentity identity, uint64_t contentToken, size_t payloadBytes) {
  WorldGenerationPreparedSectorProduct product;
  product.identity = std::move(identity);
  product.kind = WorldGenerationPreparedProductKind::StepDelta;
  product.opaqueContentToken = contentToken;
  product.opaquePayloadBytes = payloadBytes;
  return product;
}

WorldGenerationPreparedProductId WorldGenerationPreparedSectorStore::put(
    WorldGenerationPreparedSectorProduct product) {
  auto id = m_nextId++;
  m_products[id] = std::move(product);
  return id;
}

Maybe<WorldGenerationPreparedSectorProduct> WorldGenerationPreparedSectorStore::get(
    WorldGenerationPreparedProductId id) const {
  auto it = m_products.find(id);
  if (it == m_products.end())
    return {};
  return it->second;
}

bool WorldGenerationPreparedSectorStore::contains(WorldGenerationPreparedProductId id) const {
  return m_products.contains(id);
}

bool WorldGenerationPreparedSectorStore::erase(WorldGenerationPreparedProductId id) {
  return m_products.remove(id);
}

size_t WorldGenerationPreparedSectorStore::size() const {
  return m_products.size();
}

WorldGenerationPreparedProductId WorldGenerationPreparedSectorStore::shareOrPut(
    WorldGenerationPreparedSectorProduct product) {
  for (auto const& entry : m_products) {
    if (entry.second.kind == product.kind && entry.second.identity == product.identity)
      return entry.first;
  }
  return put(std::move(product));
}

size_t WorldGenerationPreparedSectorStore::invalidateStale(
    WorldGenerationPreparedProductIdentity const& live) {
  List<WorldGenerationPreparedProductId> stale;
  for (auto const& entry : m_products) {
    if (entry.second.identity.sector != live.sector)
      continue;
    if (!entry.second.matches(live))
      stale.append(entry.first);
  }
  for (auto id : stale)
    m_products.remove(id);
  discardStagedForSector(live.sector);
  return stale.size();
}

Maybe<WorldGenerationPreparedPayloadView> WorldGenerationPreparedSectorStore::payloadView(
    WorldGenerationPreparedProductId id) const {
  auto it = m_products.find(id);
  if (it == m_products.end())
    return {};
  return buildPayloadView(id, it->second);
}

WorldGenerationPreparedWorldStoragePath WorldGenerationPreparedSectorStore::worldStoragePath(
    uint64_t worldEpoch, WorldGenerationPreparedProductId id) const {
  WorldGenerationPreparedWorldStoragePath path;
  path.worldEpoch = worldEpoch;
  path.productId = id;
  auto it = m_products.find(id);
  if (it != m_products.end()) {
    path.sector = it->second.identity.sector;
    path.kind = it->second.kind;
  }
  return path;
}

WorldGenerationPreparedHandoff WorldGenerationPreparedSectorStore::probeHandoff(uint64_t worldEpoch,
    WorldGenerationPreparedProductId id, WorldGenerationPreparedProductIdentity const& liveIdentity) const {
  WorldGenerationPreparedHandoff handoff;
  handoff.path = worldStoragePath(worldEpoch, id);
  auto it = m_products.find(id);
  if (it == m_products.end()) {
    handoff.outcome = WorldGenerationPreparedHandoffOutcome::MissingProduct;
    return handoff;
  }
  handoff.payload = buildPayloadView(id, it->second);
  if (!it->second.matches(liveIdentity)) {
    handoff.outcome = WorldGenerationPreparedHandoffOutcome::StaleIdentity;
    return handoff;
  }
  if (it->second.kind == WorldGenerationPreparedProductKind::BaseTilesPrivate
      && !it->second.canInstall()) {
    handoff.outcome = WorldGenerationPreparedHandoffOutcome::NotAuthorized;
    return handoff;
  }
  if (it->second.kind == WorldGenerationPreparedProductKind::TerrainFields) {
    if (!(it->second.terrainFields && it->second.terrainFields->valid())
        && it->second.opaquePayloadBytes == 0) {
      handoff.outcome = WorldGenerationPreparedHandoffOutcome::EmptyPayload;
      return handoff;
    }
  }
  if (it->second.kind == WorldGenerationPreparedProductKind::StepDelta) {
    if (!(it->second.stepDelta && it->second.stepDelta->valid())
        && it->second.opaquePayloadBytes == 0) {
      handoff.outcome = WorldGenerationPreparedHandoffOutcome::EmptyPayload;
      return handoff;
    }
  }
  if (it->second.kind != WorldGenerationPreparedProductKind::Empty
      && it->second.kind != WorldGenerationPreparedProductKind::OrderedCandidates
      && it->second.kind != WorldGenerationPreparedProductKind::TerrainFields
      && it->second.kind != WorldGenerationPreparedProductKind::StepDelta
      && it->second.kind != WorldGenerationPreparedProductKind::BaseTilesPrivate
      && handoff.payload.payloadBytes == 0) {
    handoff.outcome = WorldGenerationPreparedHandoffOutcome::EmptyPayload;
    return handoff;
  }
  // Empty proof and ordered candidates are Ready without WorldStorage writes.
  // BaseTilesPrivate Ready only when installAuthorized (via authorizeBaseTilesInstall).
  // Terrain/Delta Ready with typed or opaque payload. Probe/stage never write.
  handoff.outcome = WorldGenerationPreparedHandoffOutcome::Ready;
  handoff.writesWorldStorage = false;
  return handoff;
}

bool WorldGenerationPreparedSectorStore::authorizeBaseTilesInstall(WorldGenerationPreparedProductId id) {
  auto it = m_products.find(id);
  if (it == m_products.end())
    return false;
  if (it->second.kind != WorldGenerationPreparedProductKind::BaseTilesPrivate)
    return false;
  if (!it->second.baseTiles || !it->second.baseTiles->ticket.valid())
    return false;
  it->second.baseTiles->installAuthorized = true;
  it->second.liveInstallAuthorized = true;
  return true;
}

bool WorldGenerationPreparedSectorStore::authorizeLiveInstall(WorldGenerationPreparedProductId id) {
  auto it = m_products.find(id);
  if (it == m_products.end())
    return false;
  if (it->second.kind == WorldGenerationPreparedProductKind::Empty)
    return false;
  if (it->second.kind == WorldGenerationPreparedProductKind::BaseTilesPrivate)
    return authorizeBaseTilesInstall(id);
  it->second.liveInstallAuthorized = true;
  return true;
}

WorldGenerationPreparedHandoff WorldGenerationPreparedSectorStore::stageHandoff(uint64_t worldEpoch,
    WorldGenerationPreparedProductId id, WorldGenerationPreparedProductIdentity const& liveIdentity) {
  auto handoff = probeHandoff(worldEpoch, id, liveIdentity);
  if (handoff.outcome != WorldGenerationPreparedHandoffOutcome::Ready)
    return handoff;

  WorldGenerationPreparedStagedEntry entry;
  entry.path = handoff.path;
  entry.productId = id;
  entry.state = WorldGenerationPreparedStageState::Staged;
  entry.payload = handoff.payload;
  entry.writesWorldStorage = false;
  m_staged[handoff.path] = entry;
  handoff.writesWorldStorage = false;
  return handoff;
}

Maybe<WorldGenerationPreparedStagedEntry> WorldGenerationPreparedSectorStore::staged(
    WorldGenerationPreparedWorldStoragePath const& path) const {
  auto it = m_staged.find(path);
  if (it == m_staged.end())
    return {};
  return it->second;
}

WorldGenerationPreparedHandoff WorldGenerationPreparedSectorStore::revalidateStaged(
    WorldGenerationPreparedWorldStoragePath const& path,
    WorldGenerationPreparedProductIdentity const& liveIdentity) {
  WorldGenerationPreparedHandoff handoff;
  handoff.path = path;
  auto stagedIt = m_staged.find(path);
  if (stagedIt == m_staged.end()) {
    handoff.outcome = WorldGenerationPreparedHandoffOutcome::MissingProduct;
    return handoff;
  }
  auto productId = stagedIt->second.productId;
  handoff = probeHandoff(path.worldEpoch, productId, liveIdentity);
  handoff.path = path;
  if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::Ready) {
    stagedIt->second.state = WorldGenerationPreparedStageState::Revalidated;
    stagedIt->second.payload = handoff.payload;
    stagedIt->second.writesWorldStorage = false;
  } else {
    stagedIt->second.state = WorldGenerationPreparedStageState::Discarded;
    stagedIt->second.writesWorldStorage = false;
  }
  handoff.writesWorldStorage = false;
  return handoff;
}

bool WorldGenerationPreparedSectorStore::discardStaged(
    WorldGenerationPreparedWorldStoragePath const& path) {
  auto it = m_staged.find(path);
  if (it == m_staged.end())
    return false;
  it->second.state = WorldGenerationPreparedStageState::Discarded;
  it->second.writesWorldStorage = false;
  m_staged.remove(path);
  return true;
}

size_t WorldGenerationPreparedSectorStore::discardStagedForSector(Vec2I const& sector) {
  List<WorldGenerationPreparedWorldStoragePath> victims;
  for (auto const& entry : m_staged) {
    if (entry.first.sector == sector)
      victims.append(entry.first);
  }
  for (auto const& path : victims)
    m_staged.remove(path);
  return victims.size();
}

size_t WorldGenerationPreparedSectorStore::stagedCount() const {
  return m_staged.size();
}

}
