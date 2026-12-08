#pragma once

#include "StarSectorCall.hpp" // includes Publish → SectorIndex + hash (tip / #278)
#include "StarList.hpp"

namespace Star {

uint32_t const ComponentWaveBudgetDefault = 64;

struct SchedNode {
  int64_t entityId = 0;
  SectorIndex sector;
  int32_t regionX = 0;
  int32_t regionY = 0;
  Vec2I tile;
};

struct SchedEdge {
  int64_t fromId = 0;
  int64_t toId = 0;
  bool backEdge = false;
  bool needsReply = false;
  bool crossRegion = false;
};

struct ComponentSchedule {
  uint64_t componentId = 0;
  SectorIndex coordinatorSector;
  List<int64_t> localTick;
  List<int64_t> deferred;
  List<int64_t> remoteIds;
  List<int64_t> remoteDeferred;
  List<SchedEdge> edges;
  bool nextWiringStep = false;
  List<SectorIndex> costSectors;
};

struct ScheduleInput {
  List<SchedNode> nodes;
  List<pair<int64_t, int64_t>> directedEdges;
  uint32_t waveBudget = ComponentWaveBudgetDefault;
  int32_t localRegionX = 0;
  int32_t localRegionY = 0;
};

List<ComponentSchedule> schedule(ScheduleInput in);

}
