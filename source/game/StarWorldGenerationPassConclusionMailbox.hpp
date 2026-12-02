#pragma once

#include "StarMaybe.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>

namespace Star {

// H0/DAG-04 m75: pass-local conclusion mailbox with same-pass reaction.
// Not H1 ExecutiveMailbox, WorldThread OS, WorldStorage sector mailbox, or
// live publish. Virtual ticks only when driven by PassHarness.
struct WorldGenerationPassConclusionMessage {
  static constexpr unsigned ModelVersion = 1;
  unsigned sectorKey = 0;
  uint64_t resultToken = 0;
  uint64_t workerFinishedTick = 0;
  uint64_t firstObservedTick = 0;
  bool success = false;
};

class WorldGenerationPassConclusionMailbox {
public:
  static constexpr unsigned ModelVersion = 1;
  explicit WorldGenerationPassConclusionMailbox(size_t capacity = 8) : m_capacity(capacity == 0 ? 1 : capacity) {}

  size_t capacity() const { return m_capacity; }
  size_t size() const { return m_queue.size(); }
  bool empty() const { return m_queue.empty(); }
  unsigned reactionCount() const { return m_reactions; }

  bool post(WorldGenerationPassConclusionMessage message) {
    if (m_queue.size() >= m_capacity)
      return false;
    m_queue.push_back(message);
    return true;
  }

  Maybe<WorldGenerationPassConclusionMessage> consume() {
    if (m_queue.empty())
      return {};
    auto message = m_queue.front();
    m_queue.pop_front();
    return message;
  }

  // Minimal same-pass reaction: observe a successful conclusion. Returns true
  // when a reaction was recorded (success messages only).
  bool react(WorldGenerationPassConclusionMessage const& message) {
    if (!message.success)
      return false;
    ++m_reactions;
    return true;
  }

  // Drain pending conclusions and react to each. Returns reaction count added.
  unsigned drainAndReact() {
    unsigned added = 0;
    while (auto message = consume()) {
      if (react(*message))
        ++added;
    }
    return added;
  }

private:
  size_t m_capacity = 8;
  std::deque<WorldGenerationPassConclusionMessage> m_queue;
  unsigned m_reactions = 0;
};

}
