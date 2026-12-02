#pragma once

#include "StarWorldRegionOpsM75.hpp"
#include "StarWorldRegionPersistedConfig.hpp"

namespace Star {

// R2 m100 (barra ACEITA): aceitação cloud-safe via FakePeerTransport.
// In-process duplex between two peers — not OS sockets / live multiplayer.
// Residual §2 peer-sync: PersistedConfig ByteArray via FakePeer (no sockets).
// Auto-claim 100% when checklist green. Sem WorldStorage / mouse.

enum class WorldRegionOpsM100Result : uint8_t {
  Ok = 0,
  PeerPartitioned,
  SyncLagging,
  Conflict,
  Stale,
  AdoptionRefused,
  Invalid
};

enum class WorldRegionOpsAdoptionVerdict : uint8_t {
  Adopt = 0,
  Refuse
};

struct WorldRegionOpsAdoptionDecision {
  WorldRegionOpsAdoptionVerdict verdict = WorldRegionOpsAdoptionVerdict::Refuse;
  size_t costScore = 0;
  size_t costCeiling = 0;
  char const* reason = "";
};

struct WorldRegionFakePeerEnvelope {
  uint64_t fromPeer = 0;
  uint64_t toPeer = 0;
  uint64_t logicalStep = 0;
  WorldRegionCrossIntentId intentId;
  WorldRegionEntityId entity;
  Vec2U sourceRegion;
  Vec2U destinationRegion;
  WorldRegionShadowEntityType entityType = WorldRegionShadowEntityType::PlayerLike;
  bool isHandoff = false;
  bool isBarrierSync = false;
  bool isAck = false;
  bool isFail = false;
  bool isConfigSync = false;
  Maybe<ByteArray> configPayload;
};

// In-process multi-peer channel (N≥2). No sockets, bind, or OS network.
// Residual §2 G3 m25: Map peer→inbox; connect(a,b) remains 2-peer convenience.
class WorldRegionFakePeerTransport {
public:
  void connect(uint64_t peerA, uint64_t peerB);
  void connectPeers(List<uint64_t> peerIds);
  void partition();
  void heal();
  bool partitioned() const;
  size_t peerCount() const;
  bool hasPeer(uint64_t peerId) const;

  bool send(WorldRegionFakePeerEnvelope envelope);
  Maybe<WorldRegionFakePeerEnvelope> recv(uint64_t peerId);
  size_t pendingFor(uint64_t peerId) const;
  size_t sentCount() const;
  size_t droppedCount() const;

  static bool exposesOsSockets();

private:
  bool m_partitioned = false;
  bool m_connected = false;
  Map<uint64_t, List<WorldRegionFakePeerEnvelope>> m_inboxes;
  size_t m_sent = 0;
  size_t m_dropped = 0;
};

class WorldRegionOpsM100Peer {
public:
  WorldRegionOpsM100Peer(uint64_t peerId, uint64_t worldEpoch, WorldRegionPartition partition,
      WorldRegionRuntimeCoordinator& runtime);

  uint64_t peerId() const;
  uint64_t localClock() const;
  void tickClock();
  WorldRegionOpsM75& ops();
  WorldRegionOpsM75 const& ops() const;

  WorldRegionOpsM100Result publishCrossOpToPeer(WorldRegionFakePeerTransport& transport, uint64_t remotePeer,
      uint64_t logicalStep, Vec2U const& sourceRegion, List<Vec2U> targetRegions, List<Vec2U> footprintSectors,
      WorldRegionCrossIntentKind kind, Maybe<ByteArray> contentToken, Maybe<WorldRegionCrossIntentId>& outId);

  WorldRegionOpsM100Result publishHandoffToPeer(WorldRegionFakePeerTransport& transport, uint64_t remotePeer,
      uint64_t logicalStep, WorldRegionEntityId const& entity, Vec2U const& destinationRegion,
      WorldRegionShadowEntityType type, Maybe<WorldRegionEntityHandoffId>& outId);

  // Residual §2 G2: ship PersistedConfig serialize() bytes peer→peer.
  // Empty payload → Invalid. Partition drops (same as other envelopes).
  WorldRegionOpsM100Result publishPersistedConfigToPeer(WorldRegionFakePeerTransport& transport, uint64_t remotePeer,
      uint64_t logicalStep, ByteArray configBytes);

  WorldRegionOpsM100Result drainTransport(WorldRegionFakePeerTransport& transport);
  WorldRegionOpsM100Result syncBarrier(WorldRegionFakePeerTransport& transport, uint64_t remotePeer, uint64_t step);

  Maybe<WorldRegionEntityOwner> remoteOwner(WorldRegionEntityId const& entity) const;
  WorldRegionPersistedConfigShadow& persistedConfig();
  WorldRegionPersistedConfigShadow const& persistedConfig() const;

private:
  uint64_t m_peerId = 0;
  uint64_t m_localClock = 0;
  WorldRegionOpsM75 m_ops;
  Map<WorldRegionEntityId, WorldRegionEntityOwner> m_remoteIndex;
  WorldRegionPersistedConfigShadow m_persistedConfig;
};

class WorldRegionOpsM100 {
public:
  WorldRegionOpsM100(uint64_t epochA, uint64_t epochB, WorldRegionPartition partition,
      WorldRegionRuntimeCoordinator& runtimeA, WorldRegionRuntimeCoordinator& runtimeB);

  WorldRegionFakePeerTransport& transport();
  WorldRegionOpsM100Peer& peerA();
  WorldRegionOpsM100Peer& peerB();

  WorldRegionOpsAdoptionDecision evaluateAdoption(size_t costScore, size_t costCeiling) const;
  static bool exposesLiveNetworkApi();

private:
  WorldRegionFakePeerTransport m_transport;
  WorldRegionOpsM100Peer m_peerA;
  WorldRegionOpsM100Peer m_peerB;
};

}
