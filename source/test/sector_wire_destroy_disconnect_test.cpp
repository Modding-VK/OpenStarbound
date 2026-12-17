#include "gtest/gtest.h"

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarWireDestroyDisconnect.hpp"
#include "StarWiring.hpp"

using namespace Star;

namespace {

// Double for destroy-disconnect only (no WireEntity / WorldServer).
struct FakeWire {
  Vec2I tile;
  List<List<WireConnection>> inputConns;
  List<List<WireConnection>> outputConns;
  unsigned removeNodeConnectionCalls = 0;

  Vec2I tilePosition() const {
    return tile;
  }

  size_t nodeCount(WireDirection dir) const {
    return dir == WireDirection::Input ? inputConns.size() : outputConns.size();
  }

  List<WireConnection> connectionsForNode(WireNode node) const {
    if (node.direction == WireDirection::Input)
      return inputConns.at(node.nodeIndex);
    return outputConns.at(node.nodeIndex);
  }

  void removeNodeConnection(WireNode node, WireConnection const& conn) {
    ++removeNodeConnectionCalls;
    if (node.direction == WireDirection::Input) {
      if (node.nodeIndex < inputConns.size())
        inputConns[node.nodeIndex].remove(conn);
    } else if (node.nodeIndex < outputConns.size()) {
      outputConns[node.nodeIndex].remove(conn);
    }
  }
};

HashMap<Vec2I, FakeWire*> g_tiles;

List<FakeWire*> atTileMap(Vec2I const& tile) {
  List<FakeWire*> out;
  if (auto* p = g_tiles.ptr(tile))
    out.append(*p);
  return out;
}

} // namespace

// ITD(output) → Terramart(input): destroy ITD must clear Terramart's reciprocal link.
TEST(SectorWireDestroyDisconnectTest, DestroyClearsPeerInput) {
  FakeWire itd;
  itd.tile = {10, 20};
  itd.outputConns = {{WireConnection{{11, 20}, 0}}};
  itd.inputConns = {};

  FakeWire terramart;
  terramart.tile = {11, 20};
  terramart.inputConns = {{WireConnection{{10, 20}, 0}}};
  terramart.outputConns = {};

  g_tiles.clear();
  g_tiles[itd.tile] = &itd;
  g_tiles[terramart.tile] = &terramart;

  disconnectWirePeersOnDestroy(&itd, atTileMap);

  EXPECT_EQ(terramart.removeNodeConnectionCalls, 1u);
  EXPECT_TRUE(terramart.inputConns[0].empty());
  // Dying entity's own list is left intact (entity is about to uninit).
  EXPECT_EQ(itd.outputConns[0].size(), 1u);
}

// Bidirectional: input-side destroy clears peer output.
TEST(SectorWireDestroyDisconnectTest, DestroyClearsPeerOutput) {
  FakeWire button;
  button.tile = {5, 5};
  button.outputConns = {{WireConnection{{6, 5}, 0}}};
  button.inputConns = {};

  FakeWire door;
  door.tile = {6, 5};
  door.inputConns = {{WireConnection{{5, 5}, 0}}};
  door.outputConns = {};

  g_tiles.clear();
  g_tiles[button.tile] = &button;
  g_tiles[door.tile] = &door;

  disconnectWirePeersOnDestroy(&door, atTileMap);

  EXPECT_EQ(button.removeNodeConnectionCalls, 1u);
  EXPECT_TRUE(button.outputConns[0].empty());
}

// Missing peer tile is a no-op (same as loadNetwork fail with no surviving peer).
TEST(SectorWireDestroyDisconnectTest, MissingPeerNoOp) {
  FakeWire alone;
  alone.tile = {1, 1};
  alone.outputConns = {{WireConnection{{9, 9}, 0}}};
  alone.inputConns = {};

  g_tiles.clear();
  g_tiles[alone.tile] = &alone;

  disconnectWirePeersOnDestroy(&alone, atTileMap);
  EXPECT_EQ(alone.removeNodeConnectionCalls, 0u);
  EXPECT_EQ(alone.outputConns[0].size(), 1u);
}
