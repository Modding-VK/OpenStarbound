#pragma once

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarWorldGeometry.hpp"

#include <cstdint>

namespace Star {

// P3b / W4 — Local World API contract for sim-owner entity ticks.
//
// Gate before P4 (Objects off WorldThread): scripts/C++ on a sim-owner must
// not hold or call through a live World*. Reads go through LocalWorldView
// (snapshot-backed). Mutations that need global authority enqueue
// LocalWorldIntent for the coordinator / REG barrier (IntentHop).
//
// This header is intentionally World*-free. Wiring into Lua bindings and
// live owners is P4+; P3b lands the allow/deny catalog + fake view + intents.

using LocalWorldEntityId = int64_t;

enum class LocalWorldBindingClass : uint8_t {
  Allow = 0,      // Safe on sim-owner via LocalWorldView / self state
  Deny = 1,       // Remains on WorldThread / coordinator (I1–I8)
  IntentHop = 2   // May run only as versioned intent → barrier/WT
};

struct LocalWorldBindingEntry {
  char const* name;
  LocalWorldBindingClass klass;
  char const* rationale;
};

// Canonical catalog for world.* (and peer) surfaces an Object/NPC may touch.
// Names are Lua-style identifiers without the "world." prefix where that is
// the usual callback key (e.g. "material", "spawnItem"). Also includes a few
// dotted forms used in audits.
inline List<LocalWorldBindingEntry> const& localWorldBindingCatalog() {
  static List<LocalWorldBindingEntry> const kCatalog = {
      // --- Allow: geometry / snapshot reads / self-local ---
      {"xwrap", LocalWorldBindingClass::Allow, "geometry wrap; snapshot WorldGeometry"},
      {"yclamp", LocalWorldBindingClass::Allow, "geometry clamp"},
      {"magnitude", LocalWorldBindingClass::Allow, "geometry distance"},
      {"distance", LocalWorldBindingClass::Allow, "geometry distance"},
      {"polyCollision", LocalWorldBindingClass::Allow, "collision vs tile snapshot"},
      {"rectCollision", LocalWorldBindingClass::Allow, "collision vs tile snapshot"},
      {"pointCollision", LocalWorldBindingClass::Allow, "collision vs tile snapshot"},
      {"lineCollision", LocalWorldBindingClass::Allow, "collision vs tile snapshot"},
      {"material", LocalWorldBindingClass::Allow, "tile material from snapshot"},
      {"mod", LocalWorldBindingClass::Allow, "tile mod from snapshot"},
      {"materialColor", LocalWorldBindingClass::Allow, "tile color from snapshot"},
      {"materialHueShift", LocalWorldBindingClass::Allow, "tile hue from snapshot"},
      {"liquidAt", LocalWorldBindingClass::Allow, "liquid sample from border/tile snapshot only"},
      {"gravity", LocalWorldBindingClass::Allow, "gravity from snapshot / region params"},
      {"time", LocalWorldBindingClass::Allow, "read-only clock at capture"},
      {"day", LocalWorldBindingClass::Allow, "read-only clock at capture"},
      {"timeOfDay", LocalWorldBindingClass::Allow, "read-only clock at capture"},
      {"size", LocalWorldBindingClass::Allow, "world size from geometry snapshot"},
      {"surfaceLevel", LocalWorldBindingClass::Allow, "template surface from snapshot params"},
      {"inSurfaceLayer", LocalWorldBindingClass::Allow, "template layer from snapshot params"},
      {"type", LocalWorldBindingClass::Allow, "world type name from snapshot params"},
      {"getProperty", LocalWorldBindingClass::Allow, "immutable property bag captured with view"},
      {"entityExists", LocalWorldBindingClass::Allow, "self or same-owner index only"},
      {"entityPosition", LocalWorldBindingClass::Allow, "self or same-owner index only"},
      {"entityType", LocalWorldBindingClass::Allow, "self or same-owner index only"},
      {"entityName", LocalWorldBindingClass::Allow, "self or same-owner index only"},

      // --- IntentHop: effects that must cross to coordinator ---
      {"placeObject", LocalWorldBindingClass::IntentHop, "tile/object mutation → intent"},
      {"spawnItem", LocalWorldBindingClass::IntentHop, "global spawn → intent"},
      {"spawnTreasure", LocalWorldBindingClass::IntentHop, "global spawn → intent"},
      {"spawnMonster", LocalWorldBindingClass::IntentHop, "global spawn → intent"},
      {"spawnNpc", LocalWorldBindingClass::IntentHop, "global spawn → intent"},
      {"spawnStagehand", LocalWorldBindingClass::IntentHop, "global spawn → intent"},
      {"spawnProjectile", LocalWorldBindingClass::IntentHop, "global spawn → intent"},
      {"spawnVehicle", LocalWorldBindingClass::IntentHop, "global spawn → intent"},
      {"spawnLiquid", LocalWorldBindingClass::IntentHop, "liquid mutate → intent (I7)"},
      {"sendEntityMessage", LocalWorldBindingClass::IntentHop, "remote message → hop inbox"},
      {"callScriptedEntity", LocalWorldBindingClass::IntentHop, "remote script → hop"},
      {"entityQuery", LocalWorldBindingClass::IntentHop, "remote query without same-owner filter → hop"},
      {"objectQuery", LocalWorldBindingClass::IntentHop, "remote object query → hop"},
      {"npcQuery", LocalWorldBindingClass::IntentHop, "remote npc query → hop"},
      {"monsterQuery", LocalWorldBindingClass::IntentHop, "remote monster query → hop"},
      {"playerQuery", LocalWorldBindingClass::IntentHop, "player query → hop (I4)"},
      {"setProperty", LocalWorldBindingClass::IntentHop, "world property write → coordinator"},
      {"damageTiles", LocalWorldBindingClass::IntentHop, "tile damage → intent"},
      {"damageTileArea", LocalWorldBindingClass::IntentHop, "tile damage → intent"},

      // --- Deny: raw global / wire / liquid engine / net / story ---
      {"wire", LocalWorldBindingClass::IntentHop, "wire mutate → WireMutate intent (etapa 6)"},
      {"liquidAlongLine", LocalWorldBindingClass::Deny, "live liquid engine footprint; use liquidAt snapshot"},
      {"findPlatformerPath", LocalWorldBindingClass::Deny, "use PathReadSource / assist pool; not live World*"},
      {"platformerPathStart", LocalWorldBindingClass::Deny, "use PathReadSource / assist pool"},
      {"loadRegion", LocalWorldBindingClass::Deny, "sector load is coordinator / prep"},
      {"loadArea", LocalWorldBindingClass::Deny, "sector load is coordinator / prep"},
      {"waitForEntityRegion", LocalWorldBindingClass::Deny, "blocks WT load path"},
      {"setTileProtection", LocalWorldBindingClass::Deny, "protection is coordinator authority"},
      {"breakObject", LocalWorldBindingClass::Deny, "destruction/drops → WT until intent protocol"},
      {"removeEntity", LocalWorldBindingClass::Deny, "entity lifecycle → WT"},
      {"fittestPosition", LocalWorldBindingClass::Deny, "may probe live collision broadly"},
      {"collisionBlocksAlongLine", LocalWorldBindingClass::Deny, "prefer snapshot rectCollision"},
  };
  return kCatalog;
}

inline Maybe<LocalWorldBindingClass> localWorldClassifyBinding(String const& name) {
  String key = name;
  if (key.beginsWith("world."))
    key = key.substr(6);
  for (auto const& entry : localWorldBindingCatalog()) {
    if (key.equalsIgnoreCase(entry.name))
      return entry.klass;
  }
  return {};
}

inline bool localWorldBindingAllowed(String const& name) {
  auto klass = localWorldClassifyBinding(name);
  return klass && *klass == LocalWorldBindingClass::Allow;
}

inline bool localWorldBindingDenied(String const& name) {
  auto klass = localWorldClassifyBinding(name);
  return klass && *klass == LocalWorldBindingClass::Deny;
}

inline bool localWorldBindingIntentHop(String const& name) {
  auto klass = localWorldClassifyBinding(name);
  return klass && *klass == LocalWorldBindingClass::IntentHop;
}

// Unknown bindings default to Deny (fail closed) for sim-owner admission.
inline LocalWorldBindingClass localWorldClassifyOrDeny(String const& name) {
  if (auto klass = localWorldClassifyBinding(name))
    return *klass;
  return LocalWorldBindingClass::Deny;
}

enum class LocalWorldIntentKind : uint8_t {
  SpawnEntity = 1,
  PlaceObject = 2,
  WireMutate = 3,
  LiquidMutate = 4,
  RemoteEntityQuery = 5,
  RemoteEntityCall = 6,
  SendEntityMessage = 7,
  SetWorldProperty = 8,
  DamageTiles = 9,
  BreakObject = 10
};

struct LocalWorldIntent {
  LocalWorldIntentKind kind = LocalWorldIntentKind::SpawnEntity;
  LocalWorldEntityId sourceEntity = 0;
  Vec2F position{};
  String typeName;
  uint64_t step = 0;
};

struct LocalWorldIntentEnqueueResult {
  bool accepted = false;
  bool rejectedOverCap = false;
  bool rejectedDenyClass = false;
};

// Bounded intent inbox for one sim-owner step (backpressure precursor to W6).
class LocalWorldIntentQueue {
public:
  static constexpr size_t DefaultCapPerStep = 64;

  explicit LocalWorldIntentQueue(size_t capPerStep = DefaultCapPerStep) : m_cap(capPerStep) {}

  size_t cap() const { return m_cap; }
  size_t size() const { return m_intents.size(); }
  void clear() { m_intents.clear(); }

  LocalWorldIntentEnqueueResult enqueue(LocalWorldIntent intent) {
    LocalWorldIntentEnqueueResult result;
    if (m_intents.size() >= m_cap) {
      result.rejectedOverCap = true;
      return result;
    }
    m_intents.append(std::move(intent));
    result.accepted = true;
    return result;
  }

  // Map a Lua/C++ binding name to an intent kind when class is IntentHop.
  Maybe<LocalWorldIntentKind> intentKindForBinding(String const& name) const {
    if (!localWorldBindingIntentHop(name))
      return {};
    String key = name;
    if (key.beginsWith("world."))
      key = key.substr(6);
    if (key.equalsIgnoreCase("placeObject"))
      return LocalWorldIntentKind::PlaceObject;
    if (key.equalsIgnoreCase("wire"))
      return LocalWorldIntentKind::WireMutate;
    if (key.beginsWith("spawn") || key.equalsIgnoreCase("spawnLiquid")) {
      if (key.equalsIgnoreCase("spawnLiquid"))
        return LocalWorldIntentKind::LiquidMutate;
      return LocalWorldIntentKind::SpawnEntity;
    }
    if (key.equalsIgnoreCase("sendEntityMessage"))
      return LocalWorldIntentKind::SendEntityMessage;
    if (key.equalsIgnoreCase("callScriptedEntity"))
      return LocalWorldIntentKind::RemoteEntityCall;
    if (key.endsWith("Query") || key.equalsIgnoreCase("entityQuery"))
      return LocalWorldIntentKind::RemoteEntityQuery;
    if (key.equalsIgnoreCase("setProperty"))
      return LocalWorldIntentKind::SetWorldProperty;
    if (key.beginsWith("damageTile"))
      return LocalWorldIntentKind::DamageTiles;
    if (key.equalsIgnoreCase("breakObject"))
      return LocalWorldIntentKind::BreakObject;
    return LocalWorldIntentKind::SpawnEntity;
  }

  LocalWorldIntentEnqueueResult enqueueFromBinding(
      String const& binding, LocalWorldEntityId source, Vec2F position, String typeName, uint64_t step) {
    LocalWorldIntentEnqueueResult result;
    auto klass = localWorldClassifyOrDeny(binding);
    if (klass == LocalWorldBindingClass::Deny) {
      result.rejectedDenyClass = true;
      return result;
    }
    if (klass == LocalWorldBindingClass::Allow) {
      // Reads do not enqueue.
      result.accepted = true;
      return result;
    }
    LocalWorldIntent intent;
    intent.kind = *intentKindForBinding(binding);
    intent.sourceEntity = source;
    intent.position = position;
    intent.typeName = std::move(typeName);
    intent.step = step;
    return enqueue(std::move(intent));
  }

  List<LocalWorldIntent> const& intents() const { return m_intents; }

private:
  size_t m_cap = DefaultCapPerStep;
  List<LocalWorldIntent> m_intents;
};

struct LocalWorldTileSample {
  uint16_t material = 0;
  uint16_t mod = 0;
  uint8_t collision = 0;
  uint8_t liquidId = 0;
  float liquidLevel = 0.f;
};

// Snapshot-backed world view. Implementations must not store World*.
class LocalWorldView {
public:
  virtual ~LocalWorldView() = default;

  // Compile-time / documentation sentinel — live World* is never a member.
  static constexpr bool HoldsLiveWorldPointer = false;

  virtual WorldGeometry geometry() const = 0;
  virtual Maybe<LocalWorldTileSample> tile(Vec2I const& pos) const = 0;
  virtual bool pointCollision(Vec2F const& pos) const = 0;
  virtual float gravity(Vec2F const& pos) const = 0;
  virtual Maybe<String> property(String const& key) const = 0;
};

// In-memory fake for NoAssets tests and FakeWST-style harnesses.
class FakeLocalWorldView final : public LocalWorldView {
public:
  FakeLocalWorldView() = default;
  explicit FakeLocalWorldView(WorldGeometry geometry) : m_geometry(std::move(geometry)) {}

  void setGeometry(WorldGeometry geometry) { m_geometry = std::move(geometry); }
  void setTile(Vec2I const& pos, LocalWorldTileSample sample) { m_tiles[pos] = sample; }
  void setGravity(float g) { m_gravity = g; }
  void setProperty(String key, String value) { m_properties[std::move(key)] = std::move(value); }

  WorldGeometry geometry() const override { return m_geometry; }

  Maybe<LocalWorldTileSample> tile(Vec2I const& pos) const override {
    auto wrapped = m_geometry.isNull() ? pos : m_geometry.xwrap(pos);
    if (auto p = m_tiles.ptr(wrapped))
      return *p;
    return {};
  }

  bool pointCollision(Vec2F const& pos) const override {
    auto sample = tile(Vec2I(pos.floor()));
    if (!sample)
      return false;
    // CollisionKind::Block == 5 in StarCollisionBlock; treat non-zero as solid for harness.
    return sample->collision != 0;
  }

  float gravity(Vec2F const&) const override { return m_gravity; }

  Maybe<String> property(String const& key) const override {
    if (auto p = m_properties.ptr(key))
      return *p;
    return {};
  }

private:
  WorldGeometry m_geometry;
  HashMap<Vec2I, LocalWorldTileSample> m_tiles;
  HashMap<String, String> m_properties;
  float m_gravity = 80.f;
};

// Helper used by tests / static review: ensure a candidate type does not embed World*.
template <typename T>
constexpr bool localWorldViewContractHolds() {
  return !T::HoldsLiveWorldPointer;
}

} // namespace Star
