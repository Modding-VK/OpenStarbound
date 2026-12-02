#include "StarSectorHeatMapExtra.hpp"

#include <atomic>

namespace Star {

namespace {
std::atomic<bool> heatMapEnabled{false};
std::atomic<uint8_t> heatMapView{static_cast<uint8_t>(SectorHeatMapView::CpuTick)};
std::atomic<uint64_t> heatMapSampleCount{0};
}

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

void SectorHeatMapExtra::clear() {
  heatMapView.store(static_cast<uint8_t>(SectorHeatMapView::CpuTick), std::memory_order_relaxed);
  heatMapSampleCount.store(0, std::memory_order_relaxed);
}

bool SectorHeatMapExtra::trySample() {
  // Gate: OFF = zero Extra sampling. S0 has no metric hooks yet.
  if (!enabled())
    return false;
  return false;
}

uint64_t SectorHeatMapExtra::sampleCount() {
  return heatMapSampleCount.load(std::memory_order_relaxed);
}

}
