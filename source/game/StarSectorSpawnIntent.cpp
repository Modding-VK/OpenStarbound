#include "StarSectorSpawnIntent.hpp"

namespace Star {

bool enqueueSpawnIntent(IntentQueue& q, SectorSpawnIntent intent) {
  uint32_t countForSource = 0;
  for (auto const& it : q.items) {
    if (it.sourceEntityId == intent.sourceEntityId)
      ++countForSource;
  }
  if (countForSource >= q.capPerSource) {
    ++q.rejected;
    return false;
  }
  q.items.append(std::move(intent));
  return true;
}

List<SectorSpawnIntent> drainSpawnIntent(IntentQueue& q) {
  List<SectorSpawnIntent> out = std::move(q.items);
  q.items = {};
  q.rejected = 0;
  return out;
}

}
