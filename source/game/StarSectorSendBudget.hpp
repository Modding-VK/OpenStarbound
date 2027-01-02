#pragma once

#include "StarList.hpp"
#include "StarMaybe.hpp"

#include <algorithm>

namespace Star {

// Ready sectors one client may receive in one server update. The default is
// the four physical sectors of one logical region. It is a sector count, not
// a percentage of an older send rate.
inline unsigned sectorSendBudgetPerClient(Maybe<uint64_t> configured) {
  if (configured && *configured > 0)
    return static_cast<unsigned>(std::min<uint64_t>(*configured, 64));
  return 4;
}

// Bytes of sector tile packets one client may receive in one server update.
// The default leaves room for the four sectors of the sector budget. A
// configured value is capped so one client cannot take the whole update.
inline size_t sectorSendByteBudgetPerClient(Maybe<uint64_t> configured) {
  if (configured && *configured > 0)
    return static_cast<size_t>(std::min<uint64_t>(*configured, 4u * 1024u * 1024u));
  return 1024u * 1024u;
}

// Chooses ready sectors to send now. An inactive sector stays pending and
// does not consume the budget. The caller continues; it does not wait for
// that sector to finish. Sectors past the budget stay pending for a later
// update.
template <typename Sector, typename Active>
List<Sector> selectReadySectorsToSend(List<Sector> pending, Active active, unsigned budget) {
  std::sort(pending.begin(), pending.end());
  List<Sector> selected;
  for (auto const& sector : pending) {
    if (!active(sector))
      continue;
    if (selected.size() >= budget)
      break;
    selected.append(sector);
  }
  return selected;
}

}
