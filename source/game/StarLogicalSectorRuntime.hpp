#pragma once

#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarSectorQueuePriority.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace Star {

// One published fact per physical sector. Sector threads coordinate neighbors
// by reading these facts, not by walking another thread's queue.
struct LogicalSectorFact {
  Vec2U sector;
  uint8_t loadLevel = 0;
  uint8_t generationLevel = 0;
  uint64_t revision = 0;
  uint64_t epoch = 0;
};

struct MaybeLogicalFact {
  bool present = false;
  LogicalSectorFact value;
};

class LogicalSectorHost {
public:
  virtual ~LogicalSectorHost() = default;
  virtual List<Vec2U> physicalSectors(Vec2U const& region) = 0;
  virtual List<Vec2U> adjacentPhysicalSectors(Vec2U const& sector) = 0;
  virtual bool advancePhysicalSector(Vec2U const& sector) = 0;
  virtual LogicalSectorFact captureFact(Vec2U const& sector) = 0;
  virtual void renewPhysicalSector(Vec2U const& sector) = 0;
  virtual void servicePhysicalSectorLifetime(Vec2U const& sector, float dt) = 0;
  virtual bool physicalSectorLoaded(Vec2U const& sector) = 0;
  // True when a published pass still has work that the sector facts do not
  // show yet, such as a terraform queue entry on a complete sector.
  virtual bool logicalWorkPending() {
    return false;
  }
  // Logical region that owns this physical sector. Absent when the sector is
  // outside the world. A neighbor whose region is not published must not
  // stall the published edge forever.
  virtual Maybe<Vec2U> logicalRegionForPhysicalSector(Vec2U const& sector) = 0;
  // performanceMode for this pass. The default is the packed legacy profile.
  // Hosts that read configuration return the live value so the next pass can
  // pick up a mode change. sectorWorkers is not part of this path.
  virtual String performanceMode() {
    return "legacy";
  }
  // Cores left for the tick and the client. The default matches
  // reservedSystemWorkers when the configuration does not name another value.
  virtual unsigned reservedSystemWorkers() {
    return 1;
  }
  // Players whose sector and movement direction order this region's queue.
  // Empty keeps the previous order: generation level, then y, then x.
  // The host writes into the caller's list. The region pass does not take
  // ownership of a list returned by value.
  virtual void collectPlayerFocus(List<SectorPlayerFocus>& players) {
    players.clear();
  }
  // Horizontal wrap of the world, in tiles. 0 means the queue does not wrap.
  virtual float worldWidthTiles() {
    return 0;
  }
  // 0 uses the performance budget. A test host that must fill the template
  // pool can raise this above the core reservation.
  virtual size_t regionAdvanceCeilingOverride() {
    return 0;
  }
};

// Owns a pool of region workers capped by the advance ceiling. Published
// regions above that cap share those workers. The world thread only publishes
// the logical set and pauses the workers around the live update. It does not
// choose the next physical sector.
class LogicalSectorRuntime {
public:
  explicit LogicalSectorRuntime(LogicalSectorHost& host);
  ~LogicalSectorRuntime();

  LogicalSectorRuntime(LogicalSectorRuntime const&) = delete;
  LogicalSectorRuntime& operator=(LogicalSectorRuntime const&) = delete;

  void publishLogicalRegions(List<Vec2U> const& regions, uint64_t epoch);
  void pause();
  void resume(float dt);
  void stop();

  size_t threadCount() const;
  List<Vec2U> publishedRegions() const;
  MaybeLogicalFact fact(Vec2U const& sector) const;

  // A published sector can become incomplete without a new publish, for
  // example when terraform is queued. The idle worker waits until this wake.
  void wakeWorkers();

  // First exception from a region thread. Later notes keep that message.
  // The threads stop retrying; the world thread reads this and fails the
  // storage call, matching the classic generation path.
  void noteFailure(String message);
  bool failed() const;
  String failure() const;

  // True on a logical region thread. That thread must not wait in
  // activateSector for a sector it is itself still committing.
  static bool currentThreadIsRegionThread();

  // Test hook: run one scheduling pass on the calling thread for a region.
  void runRegionPass(Vec2U const& region);

  // Deadline milliseconds applied by the last published region pass.
  unsigned lastRegionPassDeadlineMilliseconds() const;

  // Region advances allowed in flight by the last published pass.
  // This is not the region thread count.
  size_t lastRegionAdvanceCeiling() const;

  // Test hook: called by a region thread that drained, after it is marked
  // finished and before it returns. Set before the first publish.
  void setRegionExitHook(std::function<void(Vec2U const&)> hook);

  // Test hook: called with the runtime mutex held by a paused region thread
  // that is about to sleep. Set before the first publish.
  void setPauseWaitHook(std::function<void(Vec2U const&)> hook);

private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

// The runtime keeps a reference to the host. Destroy the runtime first.
inline void destroyLogicalSectorRuntimeBeforeHost(
    std::unique_ptr<LogicalSectorRuntime>& runtime,
    std::unique_ptr<LogicalSectorHost>& host) {
  runtime.reset();
  host.reset();
}

}
