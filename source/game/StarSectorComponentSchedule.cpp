#include "StarSectorComponentSchedule.hpp"
#include "StarMap.hpp"
#include "StarSet.hpp"

#include <functional>

namespace Star {

namespace {

bool tileFinite(Vec2I const& tile) {
  // Integer tiles are always finite; keep the gate for API symmetry with float positions.
  (void)tile;
  return true;
}

bool nodeKeyLess(SchedNode const& a, SchedNode const& b) {
  if (a.sector.sx != b.sector.sx)
    return a.sector.sx < b.sector.sx;
  if (a.sector.sy != b.sector.sy)
    return a.sector.sy < b.sector.sy;
  if (a.tile[0] != b.tile[0])
    return a.tile[0] < b.tile[0];
  if (a.tile[1] != b.tile[1])
    return a.tile[1] < b.tile[1];
  return a.entityId < b.entityId;
}

bool sameRegion(SchedNode const& a, SchedNode const& b) {
  return a.regionX == b.regionX && a.regionY == b.regionY;
}

struct UnionFind {
  HashMap<int64_t, int64_t> parent;

  int64_t find(int64_t x) {
    auto* p = parent.ptr(x);
    if (!p) {
      parent[x] = x;
      return x;
    }
    if (*p != x)
      *p = find(*p);
    return *p;
  }

  void unite(int64_t a, int64_t b) {
    a = find(a);
    b = find(b);
    if (a != b)
      parent[b] = a;
  }
};

} // namespace

List<ComponentSchedule> schedule(ScheduleInput in) {
  HashMap<int64_t, SchedNode> byId;
  for (auto const& n : in.nodes) {
    if (!tileFinite(n.tile))
      continue;
    byId[n.entityId] = n;
  }

  UnionFind uf;
  for (auto const& p : byId)
    uf.find(p.first);

  // Undirected connectivity from directed edges (ignore direction for components).
  for (auto const& e : in.directedEdges) {
    if (!byId.contains(e.first) || !byId.contains(e.second))
      continue;
    uf.unite(e.first, e.second);
  }

  HashMap<int64_t, List<int64_t>> members;
  for (auto const& p : byId)
    members[uf.find(p.first)].append(p.first);

  // Directed adjacency for back-edge DFS.
  HashMap<int64_t, List<int64_t>> outs;
  for (auto const& e : in.directedEdges) {
    if (!byId.contains(e.first) || !byId.contains(e.second))
      continue;
    outs[e.first].append(e.second);
  }

  List<ComponentSchedule> result;
  List<int64_t> roots = members.keys();
  roots.sort();

  for (int64_t root : roots) {
    auto ids = members[root];
    List<SchedNode> ordered;
    for (int64_t id : ids)
      ordered.append(byId.get(id));
    ordered.sort(nodeKeyLess);

    ComponentSchedule cs;
    cs.componentId = (uint64_t)ordered[0].entityId;
    cs.coordinatorSector = ordered[0].sector;
    for (auto const& n : ordered) {
      if (n.sector < cs.coordinatorSector)
        cs.coordinatorSector = n.sector;
    }

    // DFS in total order for back-edges.
    enum Color : uint8_t { White = 0, Gray = 1, Black = 2 };
    HashMap<int64_t, Color> color;
    for (auto const& n : ordered)
      color[n.entityId] = White;

    HashSet<pair<int64_t, int64_t>> seenEdge;
    List<SchedEdge> edges;

    auto markEdge = [&](int64_t from, int64_t to, bool back) {
      if (seenEdge.contains({from, to}))
        return;
      seenEdge.add({from, to});
      SchedEdge se;
      se.fromId = from;
      se.toId = to;
      se.backEdge = back;
      auto const& a = byId.get(from);
      auto const& b = byId.get(to);
      se.crossRegion = !sameRegion(a, b);
      se.needsReply = !back && !se.crossRegion;
      edges.append(se);
    };

    std::function<void(int64_t)> dfs = [&](int64_t u) {
      color[u] = Gray;
      auto* adj = outs.ptr(u);
      if (adj) {
        // Stable neighbor order by destination key.
        List<int64_t> neigh = *adj;
        neigh.sort([&](int64_t a, int64_t b) {
          return nodeKeyLess(byId.get(a), byId.get(b));
        });
        for (int64_t v : neigh) {
          if (!color.contains(v))
            continue;
          if (color[v] == White) {
            markEdge(u, v, false);
            dfs(v);
          } else if (color[v] == Gray) {
            markEdge(u, v, true);
          } else {
            // Cross/forward to black — still a directed edge, not a back-edge.
            markEdge(u, v, false);
          }
        }
      }
      color[u] = Black;
    };

    for (auto const& n : ordered) {
      if (color[n.entityId] == White)
        dfs(n.entityId);
    }

    // Also record directed edges that DFS might have missed if both ends were already black
    // from another start — markEdge dedupes.
    for (auto const& e : in.directedEdges) {
      if (!byId.contains(e.first) || !byId.contains(e.second))
        continue;
      if (uf.find(e.first) != root)
        continue;
      // If not yet recorded, it was a non-tree edge to black; record as non-back.
      if (!seenEdge.contains(e))
        markEdge(e.first, e.second, false);
    }

    cs.edges = std::move(edges);

    uint32_t budget = in.waveBudget == 0 ? ComponentWaveBudgetDefault : in.waveBudget;
    for (size_t i = 0; i < ordered.size(); ++i) {
      auto const& n = ordered[i];
      bool local = n.regionX == in.localRegionX && n.regionY == in.localRegionY;
      if (i < budget) {
        if (local)
          cs.localTick.append(n.entityId);
        else
          cs.remoteIds.append(n.entityId);
      } else {
        if (local)
          cs.deferred.append(n.entityId);
        else
          cs.remoteDeferred.append(n.entityId);
      }
    }
    cs.nextWiringStep = !cs.deferred.empty();

    HashSet<SectorIndex> costSeen;
    for (auto const& n : ordered) {
      if (n.regionX == in.localRegionX && n.regionY == in.localRegionY) {
        if (!costSeen.contains(n.sector)) {
          costSeen.add(n.sector);
          cs.costSectors.append(n.sector);
        }
      }
    }
    cs.costSectors.sort();

    result.append(std::move(cs));
  }

  // Stable order of components by componentId.
  result.sort([](ComponentSchedule const& a, ComponentSchedule const& b) {
    return a.componentId < b.componentId;
  });
  return result;
}

}
