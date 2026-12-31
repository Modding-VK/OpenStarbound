#include "StarSectorHeatMapExtra.hpp"
#include "StarMathCommon.hpp"
#include "StarTime.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace Star {

namespace {

std::atomic<bool> heatMapEnabled{false};
std::atomic<uint8_t> heatMapView{static_cast<uint8_t>(SectorHeatMapView::CpuTick)};
std::atomic<uint8_t> heatMapDock{static_cast<uint8_t>(SectorHeatMapDock::Right)};
std::atomic<size_t> heatMapGridN{SectorHeatMapExtra::StubGridN};
std::atomic<uint64_t> heatMapSampleCount{0};
std::atomic<uint64_t> heatNegativeIgnored{0};

// Notes, publishViewport, clear, latest and setEnabled(false) share heatMapMutex.
// The four maps are not safe for a write concurrent with another write or a clear.
float accumWorldLoad = 0;
uint32_t accumWorldSamples = 0;
std::map<std::pair<int32_t, int32_t>, float> accumCpu;
std::map<std::pair<int32_t, int32_t>, float> accumQueue;
std::map<std::pair<int32_t, int32_t>, SectorHeatMapCellState> accumState;
using PhaseAccum = std::array<float, SectorPhaseKindCount>;
std::map<std::pair<int32_t, int32_t>, PhaseAccum> accumPhase;

std::mutex heatMapMutex;
Maybe<SectorHeatMapSnapshot> publishedSnapshot;

// Caller holds heatMapMutex.
void clearAccumulators() {
  accumWorldLoad = 0;
  accumWorldSamples = 0;
  accumCpu.clear();
  accumQueue.clear();
  accumState.clear();
  accumPhase.clear();
}

// Caller holds heatMapMutex. A note that passed the first enabled() check
// must not write after setEnabled(false) has cleared the maps.
bool enabledLocked() {
  return heatMapEnabled.load(std::memory_order_relaxed);
}

} // namespace

bool SectorHeatMapExtra::enabled() {
  return heatMapEnabled.load(std::memory_order_relaxed);
}

void SectorHeatMapExtra::setEnabled(bool enabled) {
  bool previous = heatMapEnabled.exchange(enabled, std::memory_order_relaxed);
  if (previous == enabled)
    return;
  if (!enabled)
    clear();
}

SectorHeatMapView SectorHeatMapExtra::view() {
  return static_cast<SectorHeatMapView>(heatMapView.load(std::memory_order_relaxed));
}

void SectorHeatMapExtra::setView(SectorHeatMapView view) {
  if (!enabled())
    return;
  heatMapView.store(static_cast<uint8_t>(view), std::memory_order_relaxed);
}

SectorHeatMapDock SectorHeatMapExtra::dock() {
  return static_cast<SectorHeatMapDock>(heatMapDock.load(std::memory_order_relaxed));
}

void SectorHeatMapExtra::setDock(SectorHeatMapDock dock) {
  heatMapDock.store(static_cast<uint8_t>(dock), std::memory_order_relaxed);
}

size_t SectorHeatMapExtra::gridN() {
  return heatMapGridN.load(std::memory_order_relaxed);
}

void SectorHeatMapExtra::setGridN(size_t n) {
  if (n < MinGridN)
    n = MinGridN;
  if (n > MaxGridN)
    n = MaxGridN;
  heatMapGridN.store(n, std::memory_order_relaxed);
}

void SectorHeatMapExtra::clear() {
  std::lock_guard<std::mutex> lock(heatMapMutex);
  heatMapView.store(static_cast<uint8_t>(SectorHeatMapView::CpuTick), std::memory_order_relaxed);
  heatMapDock.store(static_cast<uint8_t>(SectorHeatMapDock::Right), std::memory_order_relaxed);
  heatMapGridN.store(StubGridN, std::memory_order_relaxed);
  heatMapSampleCount.store(0, std::memory_order_relaxed);
  heatNegativeIgnored.store(0, std::memory_order_relaxed);
  clearAccumulators();
  publishedSnapshot.reset();
}

bool SectorHeatMapExtra::trySample() {
  if (!enabled())
    return false;
  return true;
}

uint64_t SectorHeatMapExtra::sampleCount() {
  return heatMapSampleCount.load(std::memory_order_relaxed);
}

void SectorHeatMapExtra::noteWorldThreadLoad(float busyFraction01) {
  if (!enabled())
    return;
  if (busyFraction01 < 0)
    busyFraction01 = 0;
  if (busyFraction01 > 1)
    busyFraction01 = 1;
  std::lock_guard<std::mutex> lock(heatMapMutex);
  if (!enabledLocked())
    return;
  accumWorldLoad += busyFraction01;
  ++accumWorldSamples;
  heatMapSampleCount.fetch_add(1, std::memory_order_relaxed);
}

void SectorHeatMapExtra::noteSectorLoaded(int32_t sx, int32_t sy) {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(heatMapMutex);
  if (!enabledLocked())
    return;
  auto key = std::make_pair(sx, sy);
  auto& state = accumState[key];
  if (state != SectorHeatMapCellState::Loaded)
    state = SectorHeatMapCellState::Loaded;
  heatMapSampleCount.fetch_add(1, std::memory_order_relaxed);
}

void SectorHeatMapExtra::noteSectorCpuTick(int32_t sx, int32_t sy, float seconds) {
  if (!enabled())
    return;
  if (seconds <= 0)
    return;
  std::lock_guard<std::mutex> lock(heatMapMutex);
  if (!enabledLocked())
    return;
  auto key = std::make_pair(sx, sy);
  accumCpu[key] += seconds;
  accumState[key] = SectorHeatMapCellState::Loaded;
  heatMapSampleCount.fetch_add(1, std::memory_order_relaxed);
}

void SectorHeatMapExtra::noteSectorQueueLoad(int32_t sx, int32_t sy, float weight) {
  if (!enabled())
    return;
  if (weight <= 0)
    return;
  std::lock_guard<std::mutex> lock(heatMapMutex);
  if (!enabledLocked())
    return;
  auto key = std::make_pair(sx, sy);
  accumQueue[key] += weight;
  auto& state = accumState[key];
  if (state == SectorHeatMapCellState::Missing)
    state = SectorHeatMapCellState::Unloaded;
  heatMapSampleCount.fetch_add(1, std::memory_order_relaxed);
}

void SectorHeatMapExtra::noteSectorPhase(int32_t sx, int32_t sy, SectorPhaseKind kind, double seconds) {
  if (!enabled())
    return;
  if (seconds < 0) {
    heatNegativeIgnored.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  size_t ki = static_cast<size_t>(kind);
  if (ki >= SectorPhaseKindCount)
    return;
  std::lock_guard<std::mutex> lock(heatMapMutex);
  if (!enabledLocked())
    return;
  auto key = std::make_pair(sx, sy);
  accumPhase[key][ki] += static_cast<float>(seconds);
  heatMapSampleCount.fetch_add(1, std::memory_order_relaxed);
}

uint64_t SectorHeatMapExtra::negativeIgnoredCount() {
  return heatNegativeIgnored.load(std::memory_order_relaxed);
}

void SectorHeatMapExtra::publishViewport(int32_t anchorX, int32_t anchorY) {
  if (!enabled())
    return;

  size_t n = gridN();
  if (n < MinGridN)
    n = MinGridN;
  if (n > MaxGridN)
    n = MaxGridN;
  if (n * n > MaxCells)
    n = StubGridN;

  std::lock_guard<std::mutex> lock(heatMapMutex);
  if (!enabledLocked())
    return;

  SectorHeatMapSnapshot snap;
  snap.worldThreadLoad = accumWorldSamples ? (accumWorldLoad / accumWorldSamples) : 0;
  snap.updatedAt = Time::monotonicTime();
  snap.anchorX = anchorX;
  snap.anchorY = anchorY;
  snap.gridN = n;

  int32_t half = static_cast<int32_t>(n / 2);
  int32_t originX = anchorX - half;
  int32_t originY = anchorY - half;

  for (size_t y = 0; y < n; ++y) {
    for (size_t x = 0; x < n; ++x) {
      size_t idx = y * n + x;
      if (idx >= MaxCells)
        break;
      int32_t sx = originX + static_cast<int32_t>(x);
      int32_t sy = originY + static_cast<int32_t>(y);
      auto& cell = snap.cells[idx];
      cell.sx = sx;
      cell.sy = sy;
      auto key = std::make_pair(sx, sy);
      auto stateIt = accumState.find(key);
      auto cpuIt = accumCpu.find(key);
      auto queueIt = accumQueue.find(key);
      auto phaseIt = accumPhase.find(key);
      cell.cpuTick = cpuIt == accumCpu.end() ? 0.f : cpuIt->second;
      cell.queueLoad = queueIt == accumQueue.end() ? 0.f : queueIt->second;
      if (phaseIt != accumPhase.end())
        cell.phaseSeconds = phaseIt->second;
      else
        cell.phaseSeconds.fill(0.f);
      if (stateIt == accumState.end())
        cell.state = SectorHeatMapCellState::Missing;
      else
        cell.state = stateIt->second;
    }
  }

  publishedSnapshot = snap;
  clearAccumulators();
}

Maybe<SectorHeatMapSnapshot> SectorHeatMapExtra::latest() {
  if (!enabled())
    return {};
  std::lock_guard<std::mutex> lock(heatMapMutex);
  return publishedSnapshot;
}

Maybe<float> SectorHeatMapExtra::latestPhaseSeconds(int32_t sx, int32_t sy, SectorPhaseKind kind) {
  if (!enabled())
    return {};
  size_t ki = static_cast<size_t>(kind);
  if (ki >= SectorPhaseKindCount)
    return {};
  std::lock_guard<std::mutex> lock(heatMapMutex);
  if (!publishedSnapshot)
    return {};
  auto const& snap = *publishedSnapshot;
  for (size_t i = 0; i < snap.gridN * snap.gridN; ++i) {
    auto const& cell = snap.cells[i];
    if (cell.sx == sx && cell.sy == sy)
      return cell.phaseSeconds[ki];
  }
  return {};
}

SectorHeatMapExtra::PaintSpan SectorHeatMapExtra::paintPercentileSpan(
    float const* values, size_t count, float lowPercentile, float highPercentile) {
  PaintSpan span;
  if (!values || count == 0)
    return span;

  std::vector<float> sorted(values, values + count);
  std::sort(sorted.begin(), sorted.end());

  auto atPercentile = [&](float pct) -> float {
    float t = clamp(pct, 0.0f, 100.0f) / 100.0f;
    if (sorted.size() == 1)
      return sorted[0];
    size_t i = (size_t)floor(t * (float)(sorted.size() - 1));
    if (i >= sorted.size())
      i = sorted.size() - 1;
    return sorted[i];
  };

  span.lo = atPercentile(lowPercentile);
  span.hi = atPercentile(highPercentile);
  if (span.hi < span.lo)
    std::swap(span.lo, span.hi);
  span.have = true;
  return span;
}

}
