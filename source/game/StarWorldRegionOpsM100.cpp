#include "StarWorldRegionOpsM100.hpp"

#include <limits>

namespace Star {

bool WorldRegionFakePeerTransport::exposesOsSockets() {
  return false;
}

void WorldRegionFakePeerTransport::connect(uint64_t peerA, uint64_t peerB) {
  m_peerA = peerA;
  m_peerB = peerB;
  m_connected = true;
  m_partitioned = false;
  m_inboxA.clear();
  m_inboxB.clear();
}

void WorldRegionFakePeerTransport::partition() {
  m_partitioned = true;
}

void WorldRegionFakePeerTransport::heal() {
  m_partitioned = false;
}

bool WorldRegionFakePeerTransport::partitioned() const {
  return m_partitioned;
}

bool WorldRegionFakePeerTransport::send(WorldRegionFakePeerEnvelope envelope) {
  if (!m_connected)
    return false;
  if (m_partitioned) {
    ++m_dropped;
    return false;
  }
  if (envelope.toPeer == m_peerA)
    m_inboxA.append(std::move(envelope));
  else if (envelope.toPeer == m_peerB)
    m_inboxB.append(std::move(envelope));
  else
    return false;
  ++m_sent;
  return true;
}

Maybe<WorldRegionFakePeerEnvelope> WorldRegionFakePeerTransport::recv(uint64_t peerId) {
  List<WorldRegionFakePeerEnvelope>* inbox = nullptr;
  if (peerId == m_peerA)
    inbox = &m_inboxA;
  else if (peerId == m_peerB)
    inbox = &m_inboxB;
  if (!inbox || inbox->empty())
    return {};
  auto envelope = (*inbox)[0];
  inbox->eraseAt(0);
  return envelope;
}

size_t WorldRegionFakePeerTransport::pendingFor(uint64_t peerId) const {
  if (peerId == m_peerA)
    return m_inboxA.size();
  if (peerId == m_peerB)
    return m_inboxB.size();
  return 0;
}

size_t WorldRegionFakePeerTransport::sentCount() const {
  return m_sent;
}

size_t WorldRegionFakePeerTransport::droppedCount() const {
  return m_dropped;
}

WorldRegionOpsM100Peer::WorldRegionOpsM100Peer(uint64_t peerId, uint64_t worldEpoch, WorldRegionPartition partition,
    WorldRegionRuntimeCoordinator& runtime)
  : m_peerId(peerId), m_ops(worldEpoch, std::move(partition), runtime) {}

uint64_t WorldRegionOpsM100Peer::peerId() const {
  return m_peerId;
}

uint64_t WorldRegionOpsM100Peer::localClock() const {
  return m_localClock;
}

void WorldRegionOpsM100Peer::tickClock() {
  if (m_localClock != std::numeric_limits<uint64_t>::max())
    ++m_localClock;
}

WorldRegionOpsM75& WorldRegionOpsM100Peer::ops() {
  return m_ops;
}

WorldRegionOpsM75 const& WorldRegionOpsM100Peer::ops() const {
  return m_ops;
}

WorldRegionOpsM100Result WorldRegionOpsM100Peer::publishCrossOpToPeer(WorldRegionFakePeerTransport& transport,
    uint64_t remotePeer, uint64_t logicalStep, Vec2U const& sourceRegion, List<Vec2U> targetRegions,
    List<Vec2U> footprintSectors, WorldRegionCrossIntentKind kind, Maybe<ByteArray> contentToken,
    Maybe<WorldRegionCrossIntentId>& outId) {
  outId = {};
  auto local = m_ops.runMailboxCrossOp(logicalStep, sourceRegion, targetRegions, footprintSectors, kind,
      std::move(contentToken), outId);
  if (local != WorldRegionOpsM75Result::Ok)
    return local == WorldRegionOpsM75Result::ReserveConflict ? WorldRegionOpsM100Result::Conflict
                                                             : WorldRegionOpsM100Result::Invalid;
  if (!outId)
    return WorldRegionOpsM100Result::Invalid;

  WorldRegionFakePeerEnvelope envelope;
  envelope.fromPeer = m_peerId;
  envelope.toPeer = remotePeer;
  envelope.logicalStep = logicalStep;
  envelope.intentId = *outId;
  envelope.sourceRegion = sourceRegion;
  if (!transport.send(std::move(envelope)))
    return transport.partitioned() ? WorldRegionOpsM100Result::PeerPartitioned : WorldRegionOpsM100Result::Invalid;
  tickClock();
  return WorldRegionOpsM100Result::Ok;
}

WorldRegionOpsM100Result WorldRegionOpsM100Peer::publishHandoffToPeer(WorldRegionFakePeerTransport& transport,
    uint64_t remotePeer, uint64_t logicalStep, WorldRegionEntityId const& entity, Vec2U const& destinationRegion,
    WorldRegionShadowEntityType type, Maybe<WorldRegionEntityHandoffId>& outId) {
  outId = {};
  auto ownerBefore = m_ops.localOps().ops().handoffs().owner(entity);
  if (!ownerBefore)
    return WorldRegionOpsM100Result::Invalid;
  auto local = m_ops.runTypedHandoff(logicalStep, entity, destinationRegion, false, {}, outId);
  if (local != WorldRegionOpsM75Result::Ok)
    return local == WorldRegionOpsM75Result::StaleStep ? WorldRegionOpsM100Result::Stale
                                                      : WorldRegionOpsM100Result::Invalid;
  if (!outId)
    return WorldRegionOpsM100Result::Invalid;

  WorldRegionFakePeerEnvelope envelope;
  envelope.fromPeer = m_peerId;
  envelope.toPeer = remotePeer;
  envelope.logicalStep = logicalStep;
  envelope.entity = entity;
  envelope.sourceRegion = ownerBefore->region;
  envelope.destinationRegion = destinationRegion;
  envelope.entityType = type;
  envelope.isHandoff = true;
  if (!transport.send(std::move(envelope)))
    return transport.partitioned() ? WorldRegionOpsM100Result::PeerPartitioned : WorldRegionOpsM100Result::Invalid;
  tickClock();
  return WorldRegionOpsM100Result::Ok;
}

WorldRegionOpsM100Result WorldRegionOpsM100Peer::publishPersistedConfigToPeer(
    WorldRegionFakePeerTransport& transport, uint64_t remotePeer, uint64_t logicalStep, ByteArray configBytes) {
  if (configBytes.empty())
    return WorldRegionOpsM100Result::Invalid;
  WorldRegionFakePeerEnvelope envelope;
  envelope.fromPeer = m_peerId;
  envelope.toPeer = remotePeer;
  envelope.logicalStep = logicalStep;
  envelope.isConfigSync = true;
  envelope.configPayload = std::move(configBytes);
  if (!transport.send(std::move(envelope)))
    return transport.partitioned() ? WorldRegionOpsM100Result::PeerPartitioned : WorldRegionOpsM100Result::Invalid;
  tickClock();
  return WorldRegionOpsM100Result::Ok;
}

WorldRegionOpsM100Result WorldRegionOpsM100Peer::drainTransport(WorldRegionFakePeerTransport& transport) {
  size_t handled = 0;
  while (auto envelope = transport.recv(m_peerId)) {
    ++handled;
    if (envelope->isBarrierSync) {
      if (envelope->logicalStep > m_localClock)
        m_localClock = envelope->logicalStep;
      WorldRegionFakePeerEnvelope ack;
      ack.fromPeer = m_peerId;
      ack.toPeer = envelope->fromPeer;
      ack.logicalStep = m_localClock;
      ack.isBarrierSync = true;
      ack.isAck = true;
      if (!transport.send(std::move(ack)) && transport.partitioned())
        return WorldRegionOpsM100Result::PeerPartitioned;
      continue;
    }
    if (envelope->isConfigSync) {
      if (!envelope->configPayload || envelope->configPayload->empty())
        return WorldRegionOpsM100Result::Invalid;
      auto loaded = m_persistedConfig.loadSerialized(*envelope->configPayload);
      if (loaded != WorldRegionPersistedConfigResult::Ok)
        return WorldRegionOpsM100Result::Invalid;
      continue;
    }
    if (envelope->isHandoff) {
      m_remoteIndex.set(envelope->entity, {envelope->entity, envelope->destinationRegion, 1});
      continue;
    }
    if (envelope->isFail) {
      Maybe<WorldRegionFailureRecord> failure;
      m_ops.runRecoveryWithJournal(envelope->logicalStep, envelope->sourceRegion, {}, failure);
      continue;
    }
    // Cross-op announce: destination records remote intent id presence (shadow index).
    WorldRegionFakePeerEnvelope ack;
    ack.fromPeer = m_peerId;
    ack.toPeer = envelope->fromPeer;
    ack.logicalStep = envelope->logicalStep;
    ack.intentId = envelope->intentId;
    ack.isAck = true;
    if (!transport.send(std::move(ack)) && transport.partitioned())
      return WorldRegionOpsM100Result::PeerPartitioned;
  }
  return handled ? WorldRegionOpsM100Result::Ok : WorldRegionOpsM100Result::Ok;
}

Maybe<WorldRegionEntityOwner> WorldRegionOpsM100Peer::remoteOwner(WorldRegionEntityId const& entity) const {
  return m_remoteIndex.maybe(entity);
}

WorldRegionPersistedConfigShadow& WorldRegionOpsM100Peer::persistedConfig() {
  return m_persistedConfig;
}

WorldRegionPersistedConfigShadow const& WorldRegionOpsM100Peer::persistedConfig() const {
  return m_persistedConfig;
}

WorldRegionOpsM100Result WorldRegionOpsM100Peer::syncBarrier(WorldRegionFakePeerTransport& transport,
    uint64_t remotePeer, uint64_t step) {
  if (step < m_localClock)
    return WorldRegionOpsM100Result::Stale;
  WorldRegionFakePeerEnvelope sync;
  sync.fromPeer = m_peerId;
  sync.toPeer = remotePeer;
  sync.logicalStep = step;
  sync.isBarrierSync = true;
  if (!transport.send(std::move(sync)))
    return transport.partitioned() ? WorldRegionOpsM100Result::PeerPartitioned : WorldRegionOpsM100Result::Invalid;
  // Drain remote ack
  auto drain = drainTransport(transport);
  if (drain == WorldRegionOpsM100Result::PeerPartitioned)
    return drain;
  m_localClock = step;
  return WorldRegionOpsM100Result::Ok;
}

WorldRegionOpsM100::WorldRegionOpsM100(uint64_t epochA, uint64_t epochB, WorldRegionPartition partition,
    WorldRegionRuntimeCoordinator& runtimeA, WorldRegionRuntimeCoordinator& runtimeB)
  : m_peerA(1, epochA, partition, runtimeA), m_peerB(2, epochB, partition, runtimeB) {
  m_transport.connect(1, 2);
}

WorldRegionFakePeerTransport& WorldRegionOpsM100::transport() {
  return m_transport;
}

WorldRegionOpsM100Peer& WorldRegionOpsM100::peerA() {
  return m_peerA;
}

WorldRegionOpsM100Peer& WorldRegionOpsM100::peerB() {
  return m_peerB;
}

WorldRegionOpsAdoptionDecision WorldRegionOpsM100::evaluateAdoption(size_t costScore, size_t costCeiling) const {
  WorldRegionOpsAdoptionDecision decision;
  decision.costScore = costScore;
  decision.costCeiling = costCeiling;
  if (costScore > costCeiling) {
    decision.verdict = WorldRegionOpsAdoptionVerdict::Refuse;
    decision.reason = "costScore exceeds cloud-safe ceiling";
    return decision;
  }
  decision.verdict = WorldRegionOpsAdoptionVerdict::Adopt;
  decision.reason = "acceptance pack within cost bounds; FakePeer only";
  return decision;
}

bool WorldRegionOpsM100::exposesLiveNetworkApi() {
  return false;
}

}
