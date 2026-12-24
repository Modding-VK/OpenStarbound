#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "StarString.hpp"

namespace Star {

// Opt-in generation metrics. Off unless the local /debug hud overlay is on.
// Recording never changes generation order or results.
enum class LogicalGenerationStage : size_t {
  BaseTiles = 0,
  MicroDungeons = 1,
  CaveLiquid = 2,
  Finalize = 3,
  Count = 4
};

// Latest queue of one logical sector thread. Age is the oldest incomplete
// physical sector that thread has seen.
struct LogicalGenerationThreadQueue {
  unsigned regionX = 0;
  unsigned regionY = 0;
  size_t depth = 0;
  double oldestAgeMilliseconds = 0;
};

struct LogicalGenerationMetricsSnapshot {
  bool enabled = false;
  bool logicalWindow = false;
  double windowSeconds = 0;
  uint64_t sectorsAdvanced = 0;
  uint64_t sectorsCompleted = 0;
  double completedPerSecond = 0;
  size_t logicalThreads = 0;
  size_t peakGeneratingThreads = 0;
  size_t maxQueueDepth = 0;
  double oldestQueueAgeMilliseconds = 0;
  double neighborWaitMilliseconds = 0;
  uint64_t neighborWaitSamples = 0;
  double commitMilliseconds = 0;
  uint64_t commitSamples = 0;
  double sectorMilliseconds = 0;
  uint64_t sectorSamples = 0;
  std::array<double, static_cast<size_t>(LogicalGenerationStage::Count)> stageMilliseconds{};
  std::array<uint64_t, static_cast<size_t>(LogicalGenerationStage::Count)> stageSamples{};
  std::vector<LogicalGenerationThreadQueue> threadQueues;
};

class LogicalGenerationMetrics {
public:
  static bool enabled();
  static void setEnabled(bool enabled);
  static void setLogicalWindow(bool logicalWindow);

  static void noteLogicalThreads(size_t count);
  static void noteQueueDepth(size_t depth);
  static void noteThreadQueue(unsigned regionX, unsigned regionY, size_t depth, double oldestAgeSeconds);
  static void noteQueue(int sectorX, int sectorY, bool incomplete, double nowSeconds);
  static double queuedSectorAge(int sectorX, int sectorY, double nowSeconds);
  static void beginGenerate();
  static void endGenerate();
  static void noteStage(LogicalGenerationStage stage, double seconds);
  static void noteSectorCompute(double seconds);
  static void noteNeighborBlocked(int sectorX, int sectorY, double nowSeconds);
  static void noteNeighborReady(int sectorX, int sectorY, double nowSeconds);
  static void noteCommit(double seconds);
  static void noteAdvanced();
  static void noteCompleted();

  // Copies the current window and clears window counters. firstSeen ages stay
  // until the sector completes or metrics are disabled.
  static LogicalGenerationMetricsSnapshot takeSnapshot(double windowSeconds);
};

LogicalGenerationStage logicalGenerationStageForLevel(uint8_t generationLevel);

}
