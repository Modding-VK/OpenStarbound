#pragma once

#include "StarWiring.hpp"

namespace Star {

// Permanent destroy of a WireEntity must clear reciprocal connections on peers.
// Legacy cleanup lived in WireProcessor::loadNetwork (doLoad fail → removeNodeConnection).
// Sector-owned networks under wiringOwnerPhaseAB use processExcluding, so that path
// never runs for admitted Objects — leaving orphan logical + visual wires (WirePane
// draws from the surviving peer's connection list even when the remote tile is empty).
//
// Call only on andDie=true. Unload/despawn (!andDie) must keep peer links so the
// entity can return with the same wiring.
template <typename WireLike, typename AtTileFn>
void disconnectWirePeersOnDestroy(WireLike* dying, AtTileFn&& atTile) {
  if (!dying)
    return;

  Vec2I const tilePos = dying->tilePosition();
  auto clearDirection = [&](WireDirection direction) {
    size_t const count = dying->nodeCount(direction);
    for (size_t i = 0; i < count; ++i) {
      WireNode const node{direction, i};
      for (auto const& connection : dying->connectionsForNode(node)) {
        // atTile returns List<shared_ptr<...>>; tests may pass List of raw pointers.
        for (auto const& peerHandle : atTile(connection.entityLocation)) {
          if (!peerHandle)
            continue;
          WireLike* peer = &*peerHandle;
          if (peer == dying)
            continue;
          peer->removeNodeConnection({otherWireDirection(direction), connection.nodeIndex},
              WireConnection{tilePos, i});
        }
      }
    }
  };

  clearDirection(WireDirection::Input);
  clearDirection(WireDirection::Output);
}

}
