#include "StarWireProcessor.hpp"
#include "StarWorldStorage.hpp"
#include "StarEntityMap.hpp"
#include "StarWireEntity.hpp"
#include "StarLogging.hpp"
#include "StarExplorationProfile.hpp"
#include "StarSectorWireLedger.hpp"
#include "StarSectorWirePhase.hpp"
#include "StarSectorWirePeer.hpp"
#include "StarSectorWireBorder.hpp"
#include "StarWorldGeometry.hpp"
#include "StarRoot.hpp"
#include "StarSet.hpp"

namespace Star {

namespace {

bool wiringPhaseConfigFlag(char const* key, bool defaultValue) {
  try {
    auto threading = Root::singleton().configuration()->get("worldThreading", JsonObject());
    return threading.getBool(key, defaultValue);
  } catch (StarException const&) {
    return defaultValue;
  }
}

SectorPresence presenceFromStorage(WorldStoragePtr const& storage, WorldStorage::Sector sector) {
  auto level = storage->sectorLoadLevel(sector);
  if (level == SectorLoadLevel::None)
    return SectorPresence::None;
  if (level == SectorLoadLevel::Tiles)
    return SectorPresence::Tiles;
  // Entities / Loaded but generation incomplete → not Active for wiring.
  if (!storage->sectorActive(sector))
    return SectorPresence::EntitiesIncomplete;
  return SectorPresence::Active;
}

// W-wp-2b: WirePeerFill adapter over working-set index + border decide().
// Peers filled on the WT shadow path are NOT sector ownership — fill only
// enables etapa 6 id reads on-path; live migration needs sector-owner Fase A/B
// (W-driver), not only this shadow in WireProcessor::process.
class ShadowWirePeerFill : public WirePeerFill {
public:
  ShadowWirePeerFill(HashSet<SectorIndex> batchSectors,
      HashMap<Vec2I, List<List<WireConnection>>> outputsByTile,
      EntityMap const* entities)
    : m_batchSectors(std::move(batchSectors)), m_outputsByTile(std::move(outputsByTile)), m_entities(entities) {}

  void fill(SectorWirePublish& publish, List<PhaseInput> const& nodes) override {
    List<PeerEntityRef> refs;
    for (auto const& n : nodes) {
      PeerEntityRef r;
      r.entityId = n.entityId;
      r.tile = n.tile;
      r.sector = n.sector;
      refs.append(r);
    }
    HashSet<SectorIndex> loadedRemoteSectors;
    if (m_entities) {
      auto noteRemote = [&](Vec2I const& tile) {
        for (auto const& entity : m_entities->atTile<WireEntity>(tile)) {
          PeerEntityRef r;
          r.entityId = entity->entityId();
          r.tile = tile;
          r.sector = sectorIndexForTile(tile);
          refs.append(r);
          if (!m_batchSectors.contains(r.sector))
            loadedRemoteSectors.add(r.sector);
        }
      };
      for (auto const& n : nodes) {
        for (auto const& row : n.inputsByNode) {
          for (auto const& conn : row)
            noteRemote(conn.entityLocation);
        }
        if (auto const* outs = m_outputsByTile.ptr(n.tile)) {
          for (auto const& row : *outs) {
            for (auto const& conn : row)
              noteRemote(conn.entityLocation);
          }
        }
      }
    }
    PeerIndex index = indexEntities(refs);

    BorderFn border = [&](SectorIndex s) {
      SectorPresenceView view;
      view.sector = s;
      view.presence = peerPresenceForDiscovery(m_batchSectors.contains(s), loadedRemoteSectors.contains(s));
      view.timeToLive = 0;
      return decide(view, false);
    };

    for (auto const& n : nodes) {
      PeerFillInput in;
      in.localTile = n.tile;
      in.localSector = n.sector;
      in.inputsByNode = n.inputsByNode;
      if (auto const* outs = m_outputsByTile.ptr(n.tile))
        in.outputsByNode = *outs;

      PeerFillOutput filled = Star::fill(in, index, border);
      publish.inputPeers[n.tile] = publishConnections(filled.inputPeers);
      publish.outputPeers[n.tile] = publishConnections(filled.outputPeers);
    }
  }

private:
  static List<WirePeerSlot> publishConnections(List<List<WirePeerSlot>> const& byNode) {
    List<WirePeerSlot> flat;
    for (size_t node = 0; node < byNode.size(); ++node) {
      auto const& row = byNode[node];
      if (row.empty()) {
        WirePeerSlot empty;
        empty.localNode = (uint16_t)node;
        flat.append(empty);
        continue;
      }
      for (auto slot : row) {
        slot.localNode = (uint16_t)node;
        flat.append(slot);
      }
    }
    return flat;
  }

  HashSet<SectorIndex> m_batchSectors;
  HashMap<Vec2I, List<List<WireConnection>>> m_outputsByTile;
  EntityMap const* m_entities = nullptr;
};

} // namespace


WireProcessor::WireProcessor(WorldStoragePtr worldStorage) {
  m_worldStorage = worldStorage;
}

void WireProcessor::process() {
  processExcluding(HashSet<EntityId>{});
}

void WireProcessor::processExcluding(HashSet<EntityId> const& excludeIds) {
  auto profile = m_worldStorage->explorationProfile();
  ExplorationProfile::Scope timing(profile, "wiring.process");
  // First, populate all the working entities that are already live
  m_worldStorage->entityMap()->forAllEntities([&](EntityPtr const& entity) {
    if (auto wireEntity = as<WireEntity>(entity.get())) {
      if (!excludeIds.empty() && excludeIds.contains(wireEntity->entityId()))
        return;
      populateWorking(wireEntity);
    }
  });
  // W-ws-4: residual empty after excluding sectorOwned → no evaluate / loadNetwork.
  if (m_workingWireEntities.empty())
    return;

  // Same-thread bridge: photograph live sectorOwned peers that residual wires
  // still reference. Without this, readInputConnection returns false and
  // loadNetwork treats the peer as missing → removeNodeConnection (breaks ITD /
  // Container residual edges into owner-owned producers).
  if (!excludeIds.empty()) {
    List<Vec2I> seedTiles = m_workingWireEntities.keys();
    auto photographExcludedPeer = [&](Vec2I const& remoteTile) {
      if (m_workingWireEntities.contains(remoteTile))
        return;
      for (auto const& entity : m_worldStorage->entityMap()->atTile<WireEntity>(remoteTile)) {
        if (!excludeIds.contains(entity->entityId()))
          break;
        populateWorking(entity.get());
        if (auto wes = m_workingWireEntities.ptr(remoteTile))
          wes->networkLoaded = true;
        break;
      }
    };
    for (auto const& tile : seedTiles) {
      auto* we = m_workingWireEntities.get(tile).wireEntity;
      if (!we)
        continue;
      size_t inCount = we->nodeCount(WireDirection::Input);
      for (size_t i = 0; i < inCount; ++i) {
        for (auto const& c : we->connectionsForNode({WireDirection::Input, i}))
          photographExcludedPeer(c.entityLocation);
      }
      size_t outCount = we->nodeCount(WireDirection::Output);
      for (size_t i = 0; i < outCount; ++i) {
        for (auto const& c : we->connectionsForNode({WireDirection::Output, i}))
          photographExcludedPeer(c.entityLocation);
      }
    }
  }

  // W-wp-3: wiringPhaseApply (default false) skips loadNetwork and consults
  // border decide() instead. Off path = legacy loadNetwork (Cap KEEP).
  bool const phaseApply = wiringPhaseConfigFlag("wiringPhaseApply", wiringPhaseApplyDefault());
  bool const borderInterest =
      wiringPhaseConfigFlag("wiringBorderInterest", WiringBorderInterestDefault);
  List<WireInterest> wireTickets;

  if (!phaseApply) {
    // Legacy: scan the network of each entity in the working set.  This may, as
    // a side effect, load further unconnected wire entities. Because our policy
    // is to try as hard as possible to make sure that the entire wire entity
    // network to be loaded at once or not at all, we need to make sure that each
    // new disconnected entity also has its network loaded and so on.  Thus, if
    // the working entities size changes during scanning, simply scan the whole
    // thing again until the size stops changing.
    while (true) {
      size_t oldWorkingSize = m_workingWireEntities.size();
      for (auto const& p : m_workingWireEntities.keys()) {
        if (!m_workingWireEntities.get(p).networkLoaded)
          loadNetwork(p, excludeIds);
      }
      if (m_workingWireEntities.size() == oldWorkingSize)
        break;
    }
  } else {
    ExplorationProfile::Scope borderScope(profile, "wiring.borderDecide");
    // Photograph presence once; do not loadSector / removeNodeConnection / TTL copy.
    for (auto const& key : m_workingWireEntities.keys())
      m_workingWireEntities.get(key).networkLoaded = true;

    HashSet<SectorIndex> ticketSeen;
    auto considerRemote = [&](Vec2I const& remoteTile) {
      auto sectorMaybe = m_worldStorage->sectorForPosition(remoteTile);
      SectorPresenceView view;
      if (!sectorMaybe) {
        view.sector = sectorIndexForTile(remoteTile);
        view.presence = SectorPresence::None;
        view.timeToLive = 0;
      } else {
        view.sector = SectorIndex{(int32_t)(*sectorMaybe)[0], (int32_t)(*sectorMaybe)[1]};
        view.presence = presenceFromStorage(m_worldStorage, *sectorMaybe);
        if (auto ttl = m_worldStorage->sectorTimeToLive(*sectorMaybe))
          view.timeToLive = (uint64_t)(*ttl);
        else
          view.timeToLive = 0;
      }
      auto decision = decide(view, borderInterest);
      if (decision.ticket && ticketSeen.add(view.sector)) {
        // Ask for the TTL ceiling; noteWireInterest (W-st) clamps with its
        // private randomizedSectorTTL() — WireProcessor must not call that.
        if (auto interest = wireInterestFrom(decision, view, UINT64_MAX))
          wireTickets.append(*interest);
      }
    };

    for (auto const& p : m_workingWireEntities) {
      auto* we = p.second.wireEntity;
      if (!we)
        continue;
      size_t inCount = we->nodeCount(WireDirection::Input);
      for (size_t i = 0; i < inCount; ++i) {
        for (auto const& c : we->connectionsForNode({WireDirection::Input, i}))
          considerRemote(c.entityLocation);
      }
      size_t outCount = we->nodeCount(WireDirection::Output);
      for (size_t i = 0; i < outCount; ++i) {
        for (auto const& c : we->connectionsForNode({WireDirection::Output, i}))
          considerRemote(c.entityLocation);
      }
    }
  }

  if (profile) {
    profile->count("wiring.entitiesEvaluatedTotal", m_workingWireEntities.size());
    profile->maximum("wiring.entitiesEvaluatedMax", m_workingWireEntities.size());
  }
  {
    ExplorationProfile::Scope evaluation(profile, "wiring.evaluate");
    for (auto const& p : m_workingWireEntities) {
      // Snapshot-only peers (sectorOwned) already ran owner Fase A/B this step.
      if (!excludeIds.empty() && p.second.wireEntity
          && excludeIds.contains(p.second.wireEntity->entityId()))
        continue;
      p.second.wireEntity->evaluate(this);
    }
  }

  // W-wp-1: ledger sombra — observe the stable working set after evaluate.
  // Pure build; discard the result. Off-path bools unchanged (no mutate).
  {
    WorldGeometry geometry(m_worldStorage->tileArray()->size());
    List<LedgerNodeView> nodes;
    for (auto const& p : m_workingWireEntities) {
      auto* we = p.second.wireEntity;
      if (!we)
        continue;
      LedgerNodeView view;
      view.entityId = (int64_t)we->entityId();
      view.tile = p.first;
      size_t inputCount = we->nodeCount(WireDirection::Input);
      for (size_t i = 0; i < inputCount; ++i) {
        for (auto const& c : we->connectionsForNode({WireDirection::Input, i}))
          view.inputs.append(c);
      }
      size_t outputCount = we->nodeCount(WireDirection::Output);
      for (size_t i = 0; i < outputCount; ++i) {
        for (auto const& c : we->connectionsForNode({WireDirection::Output, i}))
          view.outputs.append(c);
      }
      nodes.append(std::move(view));
    }

    auto ledger = buildSectorWireLedger(geometry, nodes, 0);
    if (profile) {
      profile->count("wiring.borderEdges", ledger.borderEdges);
      profile->count("wiring.borderPairs", ledger.borderPairs);
    }
  }

  // W-wp-2: Fase A/B sombra — runPhase on the same stable working set; compare only.
  // Flag wiringPhaseShadow default false → this block is a no-op (off path identical).
  // wiringPhaseApply stays default false; apply/replace-evaluate is not armed here.
  // W-wp-2b: when shadow is on, pass ShadowWirePeerFill (not null).
  if (wiringPhaseConfigFlag("wiringPhaseShadow", wiringPhaseShadowDefault())) {
    ExplorationProfile::Scope shadowScope(profile, "wiring.phaseShadow");
    List<PhaseInput> phaseNodes;
    HashSet<SectorIndex> batchSectors;
    HashMap<Vec2I, List<List<WireConnection>>> outputsByTile;
    for (auto const& p : m_workingWireEntities) {
      auto* we = p.second.wireEntity;
      if (!we)
        continue;
      PhaseInput pin;
      pin.entityId = (int64_t)we->entityId();
      pin.tile = p.first;
      pin.sector = sectorIndexForTile(p.first);
      batchSectors.add(pin.sector);

      size_t inputCount = we->nodeCount(WireDirection::Input);
      for (size_t i = 0; i < inputCount; ++i) {
        pin.previousInputs.append(we->nodeState({WireDirection::Input, i}));
        pin.inputsByNode.append(we->connectionsForNode({WireDirection::Input, i}));
      }

      // Prefer the Phase-A copy already taken in populateWorking.
      for (bool level : p.second.outputStates)
        pin.currentOutputs.append(level);

      List<List<WireConnection>> outByNode;
      size_t outputCount = we->nodeCount(WireDirection::Output);
      for (size_t i = 0; i < outputCount; ++i)
        outByNode.append(we->connectionsForNode({WireDirection::Output, i}));
      outputsByTile[p.first] = std::move(outByNode);

      phaseNodes.append(std::move(pin));
    }

    SectorWirePublish previous;
    PhaseBorderFn border = [&](SectorIndex s) { return batchSectors.contains(s); };
    ShadowWirePeerFill peerFill(batchSectors, std::move(outputsByTile), m_worldStorage->entityMap().get());
    auto phase = runPhase(std::move(phaseNodes), previous, border, &peerFill);
    if (profile) {
      profile->count("wiring.phaseShadow.changes", phase.changes.size());
      profile->count("wiring.phaseShadow.duplicateTile", phase.duplicateTile);
    }
    // Shadow: do not apply InputChange / do not call onInputNodeChange.
  }

  // W-wp-3: apply border interest tickets via W-st (no setSectorTimeToLive here).
  if (!wireTickets.empty()) {
    ExplorationProfile::Scope interestScope(profile, "wiring.noteWireInterest");
    for (auto const& interest : wireTickets)
      m_worldStorage->noteWireInterest(interest);
    if (profile)
      profile->count("wiring.interestTickets", wireTickets.size());
  }

  m_workingWireEntities.clear();
}

bool WireProcessor::readInputConnection(WireConnection const& connection) {
  if (auto wes = m_workingWireEntities.ptr(connection.entityLocation))
    return wes->outputStates.get(connection.nodeIndex);
  return false;
}

void WireProcessor::populateWorking(WireEntity* wireEntity) {
  auto p = m_workingWireEntities.insert(wireEntity->tilePosition(), WireEntityState{nullptr, {}, false});
  if (!p.second) {
    if (p.first->second.wireEntity != wireEntity)
      Logger::debug("Multiple wire entities share tile position: {}", wireEntity->position());
    return;
  }
  auto& wes = p.first->second;
  wes.wireEntity = wireEntity;
  size_t outputNodeCount = wes.wireEntity->nodeCount(WireDirection::Output);
  wes.outputStates.resize(outputNodeCount);
  for (size_t i = 0; i < outputNodeCount; ++i)
    wes.outputStates[i] = wes.wireEntity->nodeState({WireDirection::Output, i});
}

void WireProcessor::loadNetwork(Vec2I tilePosition, HashSet<EntityId> const& excludeIds) {
  auto profile = m_worldStorage->explorationProfile();
  ExplorationProfile::Scope timing(profile, "wiring.loadNetwork");
  HashSet<WorldStorage::Sector> networkSectors;
  Maybe<float> highestTtl;
  size_t newlyLoaded = 0;

  // Recursively load a given WireEntity at the given position.  Returns true
  // if that wire entity was found.
  // TODO: This is depth first recursive, because that is the simplest thing,
  // but if this causes issues with recursion depth it can be changed.
  function<bool(Vec2I)> doLoad;
  doLoad = [&](Vec2I const& pos) {
    auto sector = m_worldStorage->sectorForPosition(pos);
    if (!sector)
      return false;

    if (m_worldStorage->sectorLoadLevel(*sector) == SectorLoadLevel::Loaded) {
      auto ttl = *m_worldStorage->sectorTimeToLive(*sector);
      if (highestTtl)
        highestTtl = max(*highestTtl, ttl);
      else
        highestTtl = ttl;
    } else {
      m_worldStorage->loadSector(*sector);
      if (m_worldStorage->sectorLoadLevel(*sector) != SectorLoadLevel::Loaded)
        return false;
      ++newlyLoaded;
      m_worldStorage->entityMap()->forEachEntity(RectF(*m_worldStorage->regionForSector(*sector)), [&](EntityPtr const& entity) {
          if (auto wireEntity = as<WireEntity>(entity.get()))
            populateWorking(wireEntity);
        });
    }

    auto wes = m_workingWireEntities.ptr(pos);
    if (!wes) {
      // Sector already Loaded: excluded sectorOwned peers were skipped in the
      // processExcluding seed, so ptr is null even though the entity is live.
      // Photograph and keep the edge instead of removeNodeConnection.
      for (auto const& entity : m_worldStorage->entityMap()->atTile<WireEntity>(pos)) {
        populateWorking(entity.get());
        wes = m_workingWireEntities.ptr(pos);
        if (!wes)
          return false;
        if (!excludeIds.empty() && excludeIds.contains(entity->entityId())) {
          wes->networkLoaded = true;
          return true;
        }
        break;
      }
      if (!wes)
        return false;
    }
    if (wes->networkLoaded)
      return true;

    // Owner-owned peers: snapshot only — do not walk their graph from WT residual.
    if (!excludeIds.empty() && wes->wireEntity
        && excludeIds.contains(wes->wireEntity->entityId())) {
      wes->networkLoaded = true;
      return true;
    }

    wes->networkLoaded = true;
    networkSectors.add(*sector);

    // Recursively descend into all the inbound and outbound nodes, and if we
    // ever cannot load the wire entity for a connection, go ahead and remove
    // the connection.
    size_t inboundNodeCount = wes->wireEntity->nodeCount(WireDirection::Input);
    for (size_t i = 0; i < inboundNodeCount; ++i) {
      for (auto const& connection : wes->wireEntity->connectionsForNode({WireDirection::Input, i})) {
        if (!doLoad(connection.entityLocation))
          wes->wireEntity->removeNodeConnection({WireDirection::Input, i}, connection);
      }
    }
    size_t outboundNodeCount = wes->wireEntity->nodeCount(WireDirection::Output);
    for (size_t i = 0; i < outboundNodeCount; ++i) {
      for (auto const& connection : wes->wireEntity->connectionsForNode({WireDirection::Output, i})) {
        if (!doLoad(connection.entityLocation))
          wes->wireEntity->removeNodeConnection({WireDirection::Output, i}, connection);
      }
    }
    return true;
  };

  doLoad(tilePosition);

  if (profile) {
    profile->count("wiring.networks");
    profile->count("wiring.networkSectorsTotal", networkSectors.size());
    profile->maximum("wiring.networkSectorsMax", networkSectors.size());
    profile->count("wiring.newlyLoadedSectors", newlyLoaded);
  }

  // Set the sector ttl for the entire network to be equal to the highest
  // entry, so that the entire network either lives or dies together, but
  // without artificially extending the lifetime of the network.
  if (highestTtl) {
    for (auto const& sector : networkSectors)
      m_worldStorage->setSectorTimeToLive(sector, *highestTtl);
  }
}

}
