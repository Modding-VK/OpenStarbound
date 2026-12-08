#include "StarSectorWireLedger.hpp"

#include "StarSet.hpp"

#include <cmath>

namespace Star {

namespace {

struct EndpointKey {
  int32_t sx = 0;
  int32_t sy = 0;
  int32_t tx = 0;
  int32_t ty = 0;
  uint16_t node = 0;

  bool operator==(EndpointKey const& o) const {
    return sx == o.sx && sy == o.sy && tx == o.tx && ty == o.ty && node == o.node;
  }

  bool operator<(EndpointKey const& o) const {
    if (sx != o.sx)
      return sx < o.sx;
    if (sy != o.sy)
      return sy < o.sy;
    if (tx != o.tx)
      return tx < o.tx;
    if (ty != o.ty)
      return ty < o.ty;
    return node < o.node;
  }
};

struct OrderedPairKey {
  EndpointKey a;
  EndpointKey b;

  bool operator==(OrderedPairKey const& o) const {
    return a == o.a && b == o.b;
  }
};

struct OrderedPairKeyHash {
  size_t operator()(OrderedPairKey const& k) const {
    size_t h = 0;
    hashCombine(h, hash<int32_t>()(k.a.sx));
    hashCombine(h, hash<int32_t>()(k.a.sy));
    hashCombine(h, hash<int32_t>()(k.a.tx));
    hashCombine(h, hash<int32_t>()(k.a.ty));
    hashCombine(h, hash<uint16_t>()(k.a.node));
    hashCombine(h, hash<int32_t>()(k.b.sx));
    hashCombine(h, hash<int32_t>()(k.b.sy));
    hashCombine(h, hash<int32_t>()(k.b.tx));
    hashCombine(h, hash<int32_t>()(k.b.ty));
    hashCombine(h, hash<uint16_t>()(k.b.node));
    return h;
  }
};

EndpointKey makeEndpoint(SectorIndex sector, Vec2I tile, uint16_t node) {
  return EndpointKey{sector.sx, sector.sy, tile[0], tile[1], node};
}

OrderedPairKey makeOrderedPair(EndpointKey left, EndpointKey right) {
  if (right < left)
    return OrderedPairKey{right, left};
  return OrderedPairKey{left, right};
}

bool tileFinite(Vec2I tile) {
  float x = (float)tile[0];
  float y = (float)tile[1];
  return std::isfinite(x) && std::isfinite(y);
}

bool tileInGeometry(WorldGeometry const& geometry, Vec2I tile) {
  if (geometry.isNull() || geometry.width() == 0 || geometry.height() == 0)
    return false;
  if (!tileFinite(tile))
    return false;
  if (tile[1] < 0 || (unsigned)tile[1] >= geometry.height())
    return false;
  return true;
}

} // namespace

Maybe<SectorIndex> sectorIndexForTile(WorldGeometry const& geometry, Vec2I tile) {
  if (!tileInGeometry(geometry, tile))
    return {};

  // Same limit as belongsInSector: geometry.limit on the position.
  Vec2F limited = geometry.limit(Vec2F(tile));
  int x = geometry.xwrap((int)std::floor(limited[0]));
  int y = (int)std::floor(limited[1]);
  if (y < 0 || (unsigned)y >= geometry.height())
    return {};

  unsigned ux = (unsigned)x;
  unsigned uy = (unsigned)y;
  int32_t sx = (int32_t)(ux / WorldSectorSize);
  int32_t sy = (int32_t)(uy / WorldSectorSize);

  unsigned sectorsX = (geometry.width() + (unsigned)WorldSectorSize - 1u) / (unsigned)WorldSectorSize;
  unsigned sectorsY = (geometry.height() + (unsigned)WorldSectorSize - 1u) / (unsigned)WorldSectorSize;
  if ((unsigned)sx >= sectorsX || (unsigned)sy >= sectorsY)
    return {};

  return SectorIndex{sx, sy};
}

SectorWireLedgerResult buildSectorWireLedger(
    WorldGeometry geometry, List<LedgerNodeView> const& nodes, uint64_t step) {
  SectorWireLedgerResult out;
  out.step = step;

  HashMap<Vec2I, int64_t> entityAtTile;
  HashSet<OrderedPairKey, OrderedPairKeyHash> internalKeys;
  HashSet<OrderedPairKey, OrderedPairKeyHash> borderPairKeys;

  for (auto const& node : nodes) {
    auto local = sectorIndexForTile(geometry, node.tile);
    if (!local) {
      ++out.skipped;
      continue;
    }
    entityAtTile[node.tile] = node.entityId;
    out.entityIds[*local].append(node.entityId);
    ++out.entities;
  }

  for (auto& p : out.entityIds)
    p.second.sort([](int64_t a, int64_t b) { return a < b; });

  auto remoteEntityIdAt = [&](Vec2I tile) -> int64_t {
    if (auto p = entityAtTile.ptr(tile))
      return *p;
    return 0;
  };

  auto emitBorder = [&](LedgerNodeView const& node, SectorIndex local, WireConnection const& conn,
                        WireDirection localDir, uint16_t localNode) {
    LedgerEdge edge;
    edge.local = local;
    edge.localTile = node.tile;
    edge.remoteTile = conn.entityLocation;
    edge.localDirection = localDir;
    edge.localNode = localNode;
    edge.remoteNode = (uint16_t)conn.nodeIndex;
    edge.localEntityId = node.entityId;
    edge.remoteEntityId = remoteEntityIdAt(conn.entityLocation);

    auto remote = sectorIndexForTile(geometry, conn.entityLocation);
    if (!remote) {
      edge.remoteAbsent = true;
      edge.remote = SectorIndex{0, 0};
      ++out.remoteAbsent;
    } else {
      edge.remoteAbsent = false;
      edge.remote = *remote;
    }

    out.edges[local].append(edge);
    ++out.borderEdges;

    if (remote) {
      auto key = makeOrderedPair(
          makeEndpoint(local, node.tile, localNode),
          makeEndpoint(*remote, conn.entityLocation, (uint16_t)conn.nodeIndex));
      if (borderPairKeys.add(key))
        ++out.borderPairs;
    }
  };

  for (auto const& node : nodes) {
    auto localMaybe = sectorIndexForTile(geometry, node.tile);
    if (!localMaybe)
      continue;
    SectorIndex local = *localMaybe;

    for (size_t i = 0; i < node.outputs.size(); ++i) {
      auto const& conn = node.outputs[i];
      auto remote = sectorIndexForTile(geometry, conn.entityLocation);
      uint16_t localNode = (uint16_t)i;

      if (remote && *remote == local) {
        auto key = makeOrderedPair(
            makeEndpoint(local, node.tile, localNode),
            makeEndpoint(local, conn.entityLocation, (uint16_t)conn.nodeIndex));
        if (internalKeys.add(key))
          ++out.internalEdges;
        continue;
      }

      emitBorder(node, local, conn, WireDirection::Output, localNode);
    }

    for (size_t i = 0; i < node.inputs.size(); ++i) {
      auto const& conn = node.inputs[i];
      auto remote = sectorIndexForTile(geometry, conn.entityLocation);
      if (remote && *remote == local)
        continue;
      emitBorder(node, local, conn, WireDirection::Input, (uint16_t)i);
    }
  }

  return out;
}

}
