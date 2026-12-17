#include "StarControllerMapExtra.hpp"
#include "StarSet.hpp"

namespace Star {

namespace {
List<ControllerMapExtra::MapEntry> playStationEntries() {
  // DualSense layout (canvas Y: 0 bottom → 1 top).
  List<ControllerMapExtra::MapEntry> entries;
  entries.append({"L2", "L2", "Alt Fire", Vec2F(0.34f, 0.90f), Vec2F(0.02f, 0.92f), true});
  entries.append({"L1", "L1", "Hotbar Prev", Vec2F(0.36f, 0.80f), Vec2F(0.02f, 0.80f), true});
  entries.append({"Create", "Create", "Close / Esc", Vec2F(0.40f, 0.64f), Vec2F(0.02f, 0.64f), true});
  entries.append({"Touchpad", "Touchpad", "Soft Cursor / LMB", Vec2F(0.50f, 0.58f), Vec2F(0.02f, 0.48f), true});
  entries.append({"R2", "R2", "Primary Fire", Vec2F(0.66f, 0.90f), Vec2F(0.98f, 0.92f), false});
  entries.append({"R1", "R1", "Hotbar Next", Vec2F(0.64f, 0.80f), Vec2F(0.98f, 0.80f), false});
  entries.append({"Options", "Options", "Escape Menu", Vec2F(0.60f, 0.64f), Vec2F(0.98f, 0.64f), false});
  entries.append({"FaceNorth", "△", "Inventory", Vec2F(0.70f, 0.58f), Vec2F(0.98f, 0.52f), false});
  entries.append({"FaceEast", "○", "Shift / Crouch", Vec2F(0.74f, 0.48f), Vec2F(0.98f, 0.40f), false});
  entries.append({"FaceSouth", "✕", "Jump / Confirm", Vec2F(0.70f, 0.38f), Vec2F(0.98f, 0.28f), false});
  entries.append({"FaceWest", "□", "Interact", Vec2F(0.66f, 0.48f), Vec2F(0.98f, 0.16f), false});
  return entries;
}

List<ControllerMapExtra::MapEntry> xboxEntries() {
  // Same anchors; Xbox / XInput face + system labels (first-party text glyphs).
  List<ControllerMapExtra::MapEntry> entries;
  entries.append({"L2", "LT", "Alt Fire", Vec2F(0.34f, 0.90f), Vec2F(0.02f, 0.92f), true});
  entries.append({"L1", "LB", "Hotbar Prev", Vec2F(0.36f, 0.80f), Vec2F(0.02f, 0.80f), true});
  entries.append({"Create", "View", "Close / Esc", Vec2F(0.40f, 0.64f), Vec2F(0.02f, 0.64f), true});
  entries.append({"Touchpad", "Share", "Soft Cursor / LMB", Vec2F(0.50f, 0.58f), Vec2F(0.02f, 0.48f), true});
  entries.append({"R2", "RT", "Primary Fire", Vec2F(0.66f, 0.90f), Vec2F(0.98f, 0.92f), false});
  entries.append({"R1", "RB", "Hotbar Next", Vec2F(0.64f, 0.80f), Vec2F(0.98f, 0.80f), false});
  entries.append({"Options", "Menu", "Escape Menu", Vec2F(0.60f, 0.64f), Vec2F(0.98f, 0.64f), false});
  entries.append({"FaceNorth", "Y", "Inventory", Vec2F(0.70f, 0.58f), Vec2F(0.98f, 0.52f), false});
  entries.append({"FaceEast", "B", "Shift / Crouch", Vec2F(0.74f, 0.48f), Vec2F(0.98f, 0.40f), false});
  entries.append({"FaceSouth", "A", "Jump / Confirm", Vec2F(0.70f, 0.38f), Vec2F(0.98f, 0.28f), false});
  entries.append({"FaceWest", "X", "Interact", Vec2F(0.66f, 0.48f), Vec2F(0.98f, 0.16f), false});
  return entries;
}

List<ControllerMapExtra::MapEntry> steamDeckEntries() {
  // Deck residual: Xbox-layout faces + Trackpads as UI pointer (Hybrid B).
  // ¬ISteamInput glyph API — first-party labels only.
  List<ControllerMapExtra::MapEntry> entries;
  entries.append({"L2", "L2", "Alt Fire", Vec2F(0.34f, 0.90f), Vec2F(0.02f, 0.92f), true});
  entries.append({"L1", "L1", "Hotbar Prev", Vec2F(0.36f, 0.80f), Vec2F(0.02f, 0.80f), true});
  entries.append({"Create", "View", "Close / Esc", Vec2F(0.40f, 0.64f), Vec2F(0.02f, 0.64f), true});
  entries.append({"Touchpad", "R-Pad", "Trackpad UI / LMB", Vec2F(0.50f, 0.58f), Vec2F(0.02f, 0.48f), true});
  entries.append({"R2", "R2", "Primary Fire", Vec2F(0.66f, 0.90f), Vec2F(0.98f, 0.92f), false});
  entries.append({"R1", "R1", "Hotbar Next", Vec2F(0.64f, 0.80f), Vec2F(0.98f, 0.80f), false});
  entries.append({"Options", "Menu", "Escape Menu", Vec2F(0.60f, 0.64f), Vec2F(0.98f, 0.64f), false});
  entries.append({"FaceNorth", "Y", "Inventory", Vec2F(0.70f, 0.58f), Vec2F(0.98f, 0.52f), false});
  entries.append({"FaceEast", "B", "Shift / Crouch", Vec2F(0.74f, 0.48f), Vec2F(0.98f, 0.40f), false});
  entries.append({"FaceSouth", "A", "Jump / Confirm", Vec2F(0.70f, 0.38f), Vec2F(0.98f, 0.28f), false});
  entries.append({"FaceWest", "X", "Interact", Vec2F(0.66f, 0.48f), Vec2F(0.98f, 0.16f), false});
  return entries;
}

List<ControllerMapExtra::MapEntry> nintendoEntries() {
  // Nintendo face letters differ by position; keep logical diamond + A/B/X/Y labels.
  List<ControllerMapExtra::MapEntry> entries;
  entries.append({"L2", "ZL", "Alt Fire", Vec2F(0.34f, 0.90f), Vec2F(0.02f, 0.92f), true});
  entries.append({"L1", "L", "Hotbar Prev", Vec2F(0.36f, 0.80f), Vec2F(0.02f, 0.80f), true});
  entries.append({"Create", "-", "Close / Esc", Vec2F(0.40f, 0.64f), Vec2F(0.02f, 0.64f), true});
  entries.append({"Touchpad", "Capture", "Soft Cursor / LMB", Vec2F(0.50f, 0.58f), Vec2F(0.02f, 0.48f), true});
  entries.append({"R2", "ZR", "Primary Fire", Vec2F(0.66f, 0.90f), Vec2F(0.98f, 0.92f), false});
  entries.append({"R1", "R", "Hotbar Next", Vec2F(0.64f, 0.80f), Vec2F(0.98f, 0.80f), false});
  entries.append({"Options", "+", "Escape Menu", Vec2F(0.60f, 0.64f), Vec2F(0.98f, 0.64f), false});
  entries.append({"FaceNorth", "X", "Inventory", Vec2F(0.70f, 0.58f), Vec2F(0.98f, 0.52f), false});
  entries.append({"FaceEast", "A", "Shift / Crouch", Vec2F(0.74f, 0.48f), Vec2F(0.98f, 0.40f), false});
  entries.append({"FaceSouth", "B", "Jump / Confirm", Vec2F(0.70f, 0.38f), Vec2F(0.98f, 0.28f), false});
  entries.append({"FaceWest", "Y", "Interact", Vec2F(0.66f, 0.48f), Vec2F(0.98f, 0.16f), false});
  return entries;
}
}

StringList ControllerMapExtra::requiredLogicalIds() {
  return StringList{
      "L2",
      "L1",
      "Create",
      "Touchpad",
      "Options",
      "R1",
      "R2",
      "FaceNorth",
      "FaceEast",
      "FaceSouth",
      "FaceWest"};
}

StringList ControllerMapExtra::requiredDualSenseIds() {
  // Legacy DualSense id names (Triangle…); mapped via dualSenseEntries().
  return StringList{
      "L2",
      "L1",
      "Create",
      "Touchpad",
      "Options",
      "R1",
      "R2",
      "Triangle",
      "Circle",
      "Cross",
      "Square"};
}

List<ControllerMapExtra::MapEntry> ControllerMapExtra::mapEntries(GamepadConsoleFamily family) {
  auto facing = GamepadExtra::playerFacingFamily(family);
  switch (facing) {
    case GamepadConsoleFamily::PlayStation:
      return playStationEntries();
    case GamepadConsoleFamily::Nintendo:
      return nintendoEntries();
    case GamepadConsoleFamily::Xbox:
      return xboxEntries();
    case GamepadConsoleFamily::Generic:
    case GamepadConsoleFamily::Unknown:
    default:
      return xboxEntries();
  }
}

List<ControllerMapExtra::MapEntry> ControllerMapExtra::steamDeckMapEntries() {
  return steamDeckEntries();
}

String ControllerMapExtra::mapTitle(GamepadConsoleFamily family, bool steamDeckLike) {
  if (steamDeckLike)
    return "Steam Deck";
  auto facing = GamepadExtra::playerFacingFamily(family);
  switch (facing) {
    case GamepadConsoleFamily::PlayStation:
      return "DualSense";
    case GamepadConsoleFamily::Xbox:
      return "Xbox";
    case GamepadConsoleFamily::Nintendo:
      return "Nintendo";
    case GamepadConsoleFamily::Generic:
    default:
      return "Gamepad";
  }
}

String ControllerMapExtra::faceGlyph(GamepadConsoleFamily family, String const& logicalId) {
  for (auto const& e : mapEntries(family)) {
    if (e.id == logicalId)
      return e.face;
  }
  // DualSense legacy id aliases
  if (logicalId == "Triangle")
    return faceGlyph(family, "FaceNorth");
  if (logicalId == "Circle")
    return faceGlyph(family, "FaceEast");
  if (logicalId == "Cross")
    return faceGlyph(family, "FaceSouth");
  if (logicalId == "Square")
    return faceGlyph(family, "FaceWest");
  return {};
}

String ControllerMapExtra::faceOrFallback(GamepadConsoleFamily family, String const& logicalId) {
  auto face = faceGlyph(family, logicalId);
  if (!face.empty())
    return face;
  return logicalId; // P9.7 text fallback
}

bool ControllerMapExtra::catalogComplete(GamepadConsoleFamily family) {
  auto required = requiredLogicalIds();
  HashSet<String> seen;
  for (auto const& e : mapEntries(family)) {
    if (seen.contains(e.id))
      return false;
    seen.add(e.id);
  }
  for (auto const& id : required) {
    if (!seen.contains(id))
      return false;
  }
  return seen.size() == required.size();
}

List<ControllerMapExtra::DualSenseEntry> ControllerMapExtra::dualSenseEntries() {
  // Preserve prior DualSense-facing API with legacy face ids for tests.
  List<DualSenseEntry> entries;
  for (auto e : playStationEntries()) {
    if (e.id == "FaceNorth")
      e.id = "Triangle";
    else if (e.id == "FaceEast")
      e.id = "Circle";
    else if (e.id == "FaceSouth")
      e.id = "Cross";
    else if (e.id == "FaceWest")
      e.id = "Square";
    entries.append(std::move(e));
  }
  return entries;
}

bool ControllerMapExtra::dualSenseCatalogComplete() {
  auto required = requiredDualSenseIds();
  HashSet<String> seen;
  for (auto const& e : dualSenseEntries()) {
    if (seen.contains(e.id))
      return false;
    seen.add(e.id);
  }
  for (auto const& id : required) {
    if (!seen.contains(id))
      return false;
  }
  return seen.size() == required.size();
}

}
