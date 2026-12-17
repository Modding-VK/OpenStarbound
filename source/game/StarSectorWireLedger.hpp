#pragma once

#include "StarGameTypes.hpp"
#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarSectorWirePublish.hpp"
#include "StarWiring.hpp"
#include "StarWorldGeometry.hpp"

namespace Star {

// Etapa 1 — ledger sombra. Função pura: observa nós/arestas por setor 32×32.
// Não chama loadSector, não muta conexões, não publica bools (isso é etapa 2).
// SectorIndex canônico: StarSectorWirePublish.hpp (etapa 2). Não redefinir.

struct LedgerEdge {
  SectorIndex local;
  SectorIndex remote; // ignored when remoteAbsent
  bool remoteAbsent = false;
  Vec2I localTile;
  Vec2I remoteTile;
  WireDirection localDirection = WireDirection::Output;
  uint16_t localNode = 0;
  uint16_t remoteNode = 0;
  int64_t localEntityId = 0;
  int64_t remoteEntityId = 0; // 0 se a ponta não está no conjunto observado
};

struct SectorWireLedgerResult {
  uint64_t step = 0;
  HashMap<SectorIndex, List<int64_t>> entityIds;
  HashMap<SectorIndex, List<LedgerEdge>> edges;
  uint32_t entities = 0;
  uint32_t internalEdges = 0; // mesmo setor, uma vez, lado Output
  uint32_t borderEdges = 0;   // entradas por dono (ida e volta contam 2)
  uint32_t borderPairs = 0;   // pares únicos
  uint32_t remoteAbsent = 0;
  uint32_t skipped = 0;
};

struct LedgerNodeView {
  int64_t entityId = 0;
  Vec2I tile;
  List<WireConnection> inputs;
  List<WireConnection> outputs;
};

// Overload com geometria (wrap/bounds). Distinto de sectorIndexForTile(Vec2I) do Publish.
Maybe<SectorIndex> sectorIndexForTile(WorldGeometry const& geometry, Vec2I tile);

// Função pura. geometry por valor. Não recebe WorldStorage* / World*.
SectorWireLedgerResult buildSectorWireLedger(
    WorldGeometry geometry, List<LedgerNodeView> const& nodes, uint64_t step);

}
