#include "StarLogicalGenerationMetrics.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <utility>

namespace Star {

namespace {
std::atomic<bool> metricsEnabled{false};
std::mutex metricsMutex;
bool logicalWindow = false;
size_t logicalThreads = 0;
size_t generatingThreads = 0;
size_t peakGeneratingThreads = 0;
size_t maxQueueDepth = 0;
double oldestQueueAgeSeconds = 0;
uint64_t sectorsAdvanced = 0;
uint64_t sectorsCompleted = 0;
double neighborWaitSeconds = 0;
uint64_t neighborWaitSamples = 0;
double commitSeconds = 0;
uint64_t commitSamples = 0;
double sectorSeconds = 0;
uint64_t sectorSamples = 0;
std::array<double, static_cast<size_t>(LogicalGenerationStage::Count)> stageSeconds{};
std::array<uint64_t, static_cast<size_t>(LogicalGenerationStage::Count)> stageSamples{};
std::map<std::pair<int, int>, double> firstSeen;
std::map<std::pair<int, int>, double> neighborWaitStart;
std::map<std::pair<unsigned, unsigned>, LogicalGenerationThreadQueue> threadQueues;

void clearWindowLocked() {
  logicalThreads = 0;
  peakGeneratingThreads = generatingThreads;
  maxQueueDepth = 0;
  oldestQueueAgeSeconds = 0;
  sectorsAdvanced = 0;
  sectorsCompleted = 0;
  neighborWaitSeconds = 0;
  neighborWaitSamples = 0;
  commitSeconds = 0;
  commitSamples = 0;
  sectorSeconds = 0;
  sectorSamples = 0;
  stageSeconds = {};
  stageSamples = {};
}

void clearAllLocked() {
  generatingThreads = 0;
  clearWindowLocked();
  firstSeen.clear();
  neighborWaitStart.clear();
  threadQueues.clear();
  logicalWindow = false;
}
}

LogicalGenerationStage logicalGenerationStageForLevel(uint8_t generationLevel) {
  if (generationLevel <= 1)
    return LogicalGenerationStage::BaseTiles;
  if (generationLevel == 2)
    return LogicalGenerationStage::MicroDungeons;
  if (generationLevel == 3)
    return LogicalGenerationStage::CaveLiquid;
  return LogicalGenerationStage::Finalize;
}

bool LogicalGenerationMetrics::enabled() {
  return metricsEnabled.load(std::memory_order_relaxed);
}

void LogicalGenerationMetrics::setEnabled(bool enabled) {
  std::lock_guard<std::mutex> lock(metricsMutex);
  metricsEnabled.store(enabled, std::memory_order_relaxed);
  if (!enabled)
    clearAllLocked();
}

void LogicalGenerationMetrics::setLogicalWindow(bool enabled) {
  if (!metricsEnabled.load(std::memory_order_relaxed))
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  logicalWindow = enabled;
}

void LogicalGenerationMetrics::noteLogicalThreads(size_t count) {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  logicalThreads = std::max(logicalThreads, count);
}

void LogicalGenerationMetrics::noteQueueDepth(size_t depth) {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  maxQueueDepth = std::max(maxQueueDepth, depth);
}

void LogicalGenerationMetrics::noteThreadQueue(unsigned regionX, unsigned regionY, size_t depth, double oldestAgeSeconds) {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  auto& row = threadQueues[{regionX, regionY}];
  row.regionX = regionX;
  row.regionY = regionY;
  row.depth = depth;
  row.oldestAgeMilliseconds = std::max(0.0, oldestAgeSeconds) * 1000.0;
  maxQueueDepth = std::max(maxQueueDepth, depth);
}

void LogicalGenerationMetrics::noteQueue(int sectorX, int sectorY, bool incomplete, double nowSeconds) {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  auto key = std::make_pair(sectorX, sectorY);
  if (!incomplete) {
    firstSeen.erase(key);
    neighborWaitStart.erase(key);
    return;
  }
  auto inserted = firstSeen.emplace(key, nowSeconds);
  double age = std::max(0.0, nowSeconds - inserted.first->second);
  oldestQueueAgeSeconds = std::max(oldestQueueAgeSeconds, age);
}

double LogicalGenerationMetrics::queuedSectorAge(int sectorX, int sectorY, double nowSeconds) {
  if (!enabled())
    return 0;
  std::lock_guard<std::mutex> lock(metricsMutex);
  auto found = firstSeen.find(std::make_pair(sectorX, sectorY));
  if (found == firstSeen.end())
    return 0;
  return std::max(0.0, nowSeconds - found->second);
}

void LogicalGenerationMetrics::beginGenerate() {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  ++generatingThreads;
  peakGeneratingThreads = std::max(peakGeneratingThreads, generatingThreads);
}

void LogicalGenerationMetrics::endGenerate() {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  if (generatingThreads)
    --generatingThreads;
}

void LogicalGenerationMetrics::noteStage(LogicalGenerationStage stage, double seconds) {
  if (!enabled() || seconds < 0)
    return;
  auto index = static_cast<size_t>(stage);
  if (index >= stageSeconds.size())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  stageSeconds[index] += seconds;
  ++stageSamples[index];
}

void LogicalGenerationMetrics::noteSectorCompute(double seconds) {
  if (!enabled() || seconds < 0)
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  sectorSeconds += seconds;
  ++sectorSamples;
}

void LogicalGenerationMetrics::noteNeighborBlocked(int sectorX, int sectorY, double nowSeconds) {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  neighborWaitStart.emplace(std::make_pair(sectorX, sectorY), nowSeconds);
}

void LogicalGenerationMetrics::noteNeighborReady(int sectorX, int sectorY, double nowSeconds) {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  auto key = std::make_pair(sectorX, sectorY);
  auto found = neighborWaitStart.find(key);
  if (found == neighborWaitStart.end())
    return;
  neighborWaitSeconds += std::max(0.0, nowSeconds - found->second);
  ++neighborWaitSamples;
  neighborWaitStart.erase(found);
}

void LogicalGenerationMetrics::noteCommit(double seconds) {
  if (!enabled() || seconds < 0)
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  commitSeconds += seconds;
  ++commitSamples;
}

void LogicalGenerationMetrics::noteAdvanced() {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  ++sectorsAdvanced;
}

void LogicalGenerationMetrics::noteCompleted() {
  if (!enabled())
    return;
  std::lock_guard<std::mutex> lock(metricsMutex);
  ++sectorsCompleted;
}

LogicalGenerationMetricsSnapshot LogicalGenerationMetrics::takeSnapshot(double windowSeconds) {
  LogicalGenerationMetricsSnapshot snapshot;
  snapshot.enabled = enabled();
  if (!snapshot.enabled)
    return snapshot;

  std::lock_guard<std::mutex> lock(metricsMutex);
  snapshot.logicalWindow = logicalWindow;
  snapshot.windowSeconds = windowSeconds;
  snapshot.sectorsAdvanced = sectorsAdvanced;
  snapshot.sectorsCompleted = sectorsCompleted;
  snapshot.completedPerSecond = windowSeconds > 0 ? sectorsCompleted / windowSeconds : 0;
  snapshot.logicalThreads = logicalThreads;
  snapshot.peakGeneratingThreads = peakGeneratingThreads;
  snapshot.maxQueueDepth = maxQueueDepth;
  snapshot.oldestQueueAgeMilliseconds = oldestQueueAgeSeconds * 1000.0;
  snapshot.neighborWaitMilliseconds = neighborWaitSeconds * 1000.0;
  snapshot.neighborWaitSamples = neighborWaitSamples;
  snapshot.commitMilliseconds = commitSeconds * 1000.0;
  snapshot.commitSamples = commitSamples;
  snapshot.sectorMilliseconds = sectorSeconds * 1000.0;
  snapshot.sectorSamples = sectorSamples;
  for (size_t i = 0; i < snapshot.stageMilliseconds.size(); ++i) {
    snapshot.stageMilliseconds[i] = stageSeconds[i] * 1000.0;
    snapshot.stageSamples[i] = stageSamples[i];
  }
  snapshot.threadQueues.reserve(threadQueues.size());
  for (auto const& entry : threadQueues)
    snapshot.threadQueues.push_back(entry.second);
  clearWindowLocked();
  return snapshot;
}

}
