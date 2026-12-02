#pragma once

#include "StarList.hpp"
#include "StarRandom.hpp"
#include "StarWorldGenerationTmxStaticProduct.hpp"

#include <cstdint>
#include <optional>
#include <utility>

namespace Star {

// MD-03 BindingPlan: shadow path records owner-precomputed selections without
// RNG; FromSeed path derives selections from RandomSource(bindingSeed) in
// canonical request order (DenseUint32 OFF · no dungeon facade writes).
enum class WorldGenerationTmxBindingKind : uint8_t {
  RandomBrush = 0,
  NpcBrush = 1,
  ConnectorPick = 2
};

struct WorldGenerationTmxBindingChoice {
  WorldGenerationTmxBindingKind kind = WorldGenerationTmxBindingKind::RandomBrush;
  Vec2I position;
  uint64_t sequence = 0;
  uint64_t choiceId = 0;
  String label;

  bool operator==(WorldGenerationTmxBindingChoice const& other) const {
    return kind == other.kind
        && position == other.position
        && sequence == other.sequence
        && choiceId == other.choiceId
        && label == other.label;
  }
};

struct WorldGenerationTmxBindingPlanIdentity {
  static constexpr unsigned ModelVersion = 1;
  static constexpr unsigned ProductVersion = 1;
  WorldGenerationTmxStaticIdentity staticIdentity;
  uint64_t bindingSeed = 0;
  unsigned productVersion = ProductVersion;

  bool valid() const {
    return productVersion == ProductVersion
        && staticIdentity.valid()
        && bindingSeed != 0;
  }

  bool operator==(WorldGenerationTmxBindingPlanIdentity const& other) const {
    return staticIdentity == other.staticIdentity
        && bindingSeed == other.bindingSeed
        && productVersion == other.productVersion;
  }

  bool matches(WorldGenerationTmxBindingPlanIdentity const& expectation) const {
    return valid() && expectation.valid() && *this == expectation;
  }
};

struct WorldGenerationTmxBindingRequest {
  WorldGenerationTmxBindingKind kind = WorldGenerationTmxBindingKind::RandomBrush;
  Vec2I position;
  String label;
  // optionCount always required. selectedIndex is owner-precomputed for the
  // shadow planner only; FromSeed ignores selectedIndex (optionCount-only).
  uint32_t optionCount = 0;
  uint32_t selectedIndex = 0;
};

inline List<WorldGenerationTmxBindingChoice> planWorldGenerationTmxBindingChoices(
    List<WorldGenerationTmxBindingRequest> const& requests) {
  List<WorldGenerationTmxBindingChoice> choices;
  uint64_t sequence = 0;
  for (auto const& request : requests) {
    if (request.optionCount == 0 || request.selectedIndex >= request.optionCount)
      continue;
    ++sequence;
    WorldGenerationTmxBindingChoice choice;
    choice.kind = request.kind;
    choice.position = request.position;
    choice.sequence = sequence;
    choice.choiceId = ((uint64_t)request.kind << 32) | request.selectedIndex;
    choice.label = request.label;
    choices.append(std::move(choice));
  }
  return choices;
}

inline List<WorldGenerationTmxBindingChoice> planWorldGenerationTmxBindingChoicesFromSeed(
    List<WorldGenerationTmxBindingRequest> const& requests,
    uint64_t bindingSeed) {
  // Canonicalize so inverted prep order yields the same draws (FACADE-EQ).
  List<WorldGenerationTmxBindingRequest> ordered = requests;
  ordered.sort([](WorldGenerationTmxBindingRequest const& a, WorldGenerationTmxBindingRequest const& b) {
    if (a.position[0] != b.position[0])
      return a.position[0] < b.position[0];
    if (a.position[1] != b.position[1])
      return a.position[1] < b.position[1];
    if (a.kind != b.kind)
      return (uint8_t)a.kind < (uint8_t)b.kind;
    return a.label < b.label;
  });

  RandomSource rng(bindingSeed);
  List<WorldGenerationTmxBindingChoice> choices;
  uint64_t sequence = 0;
  for (auto const& request : ordered) {
    if (request.optionCount == 0)
      continue;
    uint32_t selected = (uint32_t)rng.randUInt(request.optionCount - 1);
    ++sequence;
    WorldGenerationTmxBindingChoice choice;
    choice.kind = request.kind;
    choice.position = request.position;
    choice.sequence = sequence;
    choice.choiceId = ((uint64_t)request.kind << 32) | selected;
    choice.label = request.label;
    choices.append(std::move(choice));
  }
  return choices;
}

// Private binding plan. tryConsume revalidates only; never spawns NPCs/objects.
class WorldGenerationTmxBindingPlan {
public:
  static std::optional<WorldGenerationTmxBindingPlan> tryPlan(
      WorldGenerationTmxBindingPlanIdentity identity,
      WorldGenerationTmxStaticProduct const& staticProduct,
      List<WorldGenerationTmxBindingRequest> const& requests) {
    if (!identity.valid() || !staticProduct.active())
      return std::nullopt;
    if (!staticProduct.matches(identity.staticIdentity))
      return std::nullopt;
    auto choices = planWorldGenerationTmxBindingChoices(requests);
    return WorldGenerationTmxBindingPlan(std::move(identity), std::move(choices));
  }

  static std::optional<WorldGenerationTmxBindingPlan> tryPlanFromSeed(
      WorldGenerationTmxBindingPlanIdentity identity,
      WorldGenerationTmxStaticProduct const& staticProduct,
      List<WorldGenerationTmxBindingRequest> const& requests) {
    if (!identity.valid() || !staticProduct.active())
      return std::nullopt;
    if (!staticProduct.matches(identity.staticIdentity))
      return std::nullopt;
    auto choices = planWorldGenerationTmxBindingChoicesFromSeed(requests, identity.bindingSeed);
    return WorldGenerationTmxBindingPlan(std::move(identity), std::move(choices));
  }

  WorldGenerationTmxBindingPlanIdentity const& identity() const { return m_identity; }
  List<WorldGenerationTmxBindingChoice> const& choices() const { return m_choices; }
  bool active() const { return m_active; }

  bool matches(WorldGenerationTmxBindingPlanIdentity const& expectation) const {
    return active() && m_identity.matches(expectation);
  }

  bool tryConsume(WorldGenerationTmxBindingPlanIdentity const& liveExpectation) {
    if (!active() || !m_identity.matches(liveExpectation))
      return false;
    return true;
  }

  void discard() {
    m_active = false;
    m_choices.clear();
    m_identity = {};
  }

private:
  WorldGenerationTmxBindingPlan(WorldGenerationTmxBindingPlanIdentity identity,
      List<WorldGenerationTmxBindingChoice> choices)
    : m_identity(std::move(identity)), m_choices(std::move(choices)), m_active(true) {}

  WorldGenerationTmxBindingPlanIdentity m_identity;
  List<WorldGenerationTmxBindingChoice> m_choices;
  bool m_active = false;
};

}
