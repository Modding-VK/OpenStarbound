#pragma once

#include <cmath>
#include <cstddef>

namespace Star {

// One player sample for sector queue order. Position and velocity are in tiles.
struct SectorPlayerFocus {
  float x = 0;
  float y = 0;
  float vx = 0;
  float vy = 0;
};

struct SectorQueueScore {
  float distance = 0;
  // 1 when the sector lies ahead of the closest player's movement, else 0.
  int ahead = 0;
};

inline float sectorCenterCoordinate(unsigned sectorIndex, float sectorSize) {
  return (static_cast<float>(sectorIndex) + 0.5f) * sectorSize;
}

// Closest player wins. A still player contributes distance only. The sector
// under that player has the smallest distance. A sector ahead of movement
// ranks before a sector behind at the same distance. No Minecraft radius is
// part of this score.
inline float wrappedDelta(float delta, float worldWidth) {
  if (worldWidth <= 0.0f)
    return delta;
  float const half = worldWidth * 0.5f;
  while (delta > half)
    delta -= worldWidth;
  while (delta < -half)
    delta += worldWidth;
  return delta;
}

inline SectorQueueScore sectorQueueScore(
    float centerX, float centerY, SectorPlayerFocus const* players, std::size_t playerCount,
    float worldWidth = 0.0f) {
  SectorQueueScore score;
  if (!players || playerCount == 0) {
    score.distance = 0;
    return score;
  }
  // Release builds use -ffast-math. Infinity is undefined under that flag, so
  // the closest player is tracked explicitly instead of starting from infinity.
  bool haveClosest = false;
  SectorPlayerFocus const* closest = nullptr;
  float closestDx = 0;
  float closestDy = 0;
  for (std::size_t i = 0; i < playerCount; ++i) {
    float const dx = wrappedDelta(centerX - players[i].x, worldWidth);
    float const dy = centerY - players[i].y;
    float const distance = std::sqrt(dx * dx + dy * dy);
    if (!haveClosest || distance < score.distance) {
      haveClosest = true;
      score.distance = distance;
      closest = &players[i];
      closestDx = dx;
      closestDy = dy;
    }
  }
  if (closest) {
    float const speed = std::sqrt(closest->vx * closest->vx + closest->vy * closest->vy);
    if (speed > 0.0f && (closestDx * closest->vx + closestDy * closest->vy) > 0.0f)
      score.ahead = 1;
  }
  return score;
}

// True when left should be served before right.
inline bool sectorServesPlayerFirst(SectorQueueScore const& left, SectorQueueScore const& right) {
  if (left.distance != right.distance)
    return left.distance < right.distance;
  return left.ahead > right.ahead;
}

}
