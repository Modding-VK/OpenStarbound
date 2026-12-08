#pragma once

#include "StarSectorCall.hpp"
#include "StarJson.hpp"
#include "StarList.hpp"

#include <functional>

namespace Star {

struct BatchItem {
  uint64_t componentId = 0;
  SectorCall call;
};

struct SectorBatch {
  SectorIndex target;
  int32_t targetRegionX = 0;
  int32_t targetRegionY = 0;
  List<BatchItem> items;
};

struct CallReply {
  uint64_t step = 0;
  int64_t sourceId = 0;
  int64_t targetId = 0;
  Json value;
  bool dropped = false;
};

struct BatchResult {
  List<CallReply> replies;
  List<int64_t> dirtyOutputs;
  uint32_t applied = 0;
  uint32_t dropped = 0;
  uint32_t scheduleCalls = 0;
};

struct OutboxDump {
  int32_t sourceRegionX = 0;
  int32_t sourceRegionY = 0;
  List<BatchItem> items;
};

struct HandlerOutcome {
  Json value;
  bool dirtiedOutput = false;
  bool requestedSchedule = false;
};

using PresenceFn = std::function<SectorPresence(SectorIndex)>;
using HandlerFn = std::function<HandlerOutcome(SectorCall const&)>;

BatchResult apply(List<OutboxDump> dumps, PresenceFn presence, HandlerFn handler);

// Off-mode dispatch never calls apply.
inline BatchResult dispatchBatch(bool regionalSimOff, List<OutboxDump> dumps, PresenceFn presence, HandlerFn handler) {
  if (regionalSimOff)
    return {};
  return apply(std::move(dumps), std::move(presence), std::move(handler));
}

}
