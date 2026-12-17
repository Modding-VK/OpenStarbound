#pragma once

#include "StarSet.hpp"
#include "StarWiring.hpp"

namespace Star {

STAR_CLASS(WireEntity);
STAR_CLASS(WorldStorage);

STAR_CLASS(WireProcessor);

// Propogates WireEntity signals, and keeps networks of WireEntities alive
// together.
class WireProcessor : public WireCoordinator {
public:
  WireProcessor(WorldStoragePtr worldStorage);

  void process();
  // Harness/residual helper. Empty exclude ≡ process(). Live WorldServer tipFIRE
  // Objects vivo uses process() full (OT-474 H1) so sectorOwned Object tick skip
  // does not starve evaluate/loadNetwork. Cap KEEP packaged = process() only.
  void processExcluding(HashSet<EntityId> const& excludeIds);

  bool readInputConnection(WireConnection const& connection) override;

private:
  struct WireEntityState {
    WireEntity* wireEntity;
    List<bool> outputStates;
    bool networkLoaded;
  };

  // Add the given WireEntity to the working entities set, populating inbound /
  // outbound nodes and states.
  void populateWorking(WireEntity* wireEntity);
  // Scans a wire network, starting at an entity at the given position, while
  // also loading any unloaded entries in the network and marking each entry as
  // now having been 'networkLoaded'.
  // excludeIds: sectorOwned peers already evaluated on the region owner.
  // When a live peer is in excludeIds, photograph its outputs and keep the
  // edge (¬removeNodeConnection) without recursing evaluate into the owner
  // graph — restores the same-thread residual↔owner illusion.
  void loadNetwork(Vec2I tilePosition, HashSet<EntityId> const& excludeIds);

  WorldStoragePtr m_worldStorage;
  StableHashMap<Vec2I, WireEntityState> m_workingWireEntities;
};

}
