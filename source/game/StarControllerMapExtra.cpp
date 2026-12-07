#include "StarControllerMapExtra.hpp"
#include "StarSet.hpp"

namespace Star {

StringList ControllerMapExtra::requiredDualSenseIds() {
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

List<ControllerMapExtra::DualSenseEntry> ControllerMapExtra::dualSenseEntries() {
  // Normalized DualSense layout (canvas Y: 0 bottom → 1 top).
  // Left rail: shoulders + Create + touchpad · Right: shoulders + Options + face.
  List<DualSenseEntry> entries;

  entries.append({"L2", "L2", "Alt Fire", Vec2F(0.34f, 0.90f), Vec2F(0.02f, 0.92f), true});
  entries.append({"L1", "L1", "Hotbar Prev", Vec2F(0.36f, 0.80f), Vec2F(0.02f, 0.80f), true});
  entries.append({"Create", "Create", "Close / Esc", Vec2F(0.40f, 0.64f), Vec2F(0.02f, 0.64f), true});
  entries.append({"Touchpad", "Touchpad", "Soft Cursor / LMB", Vec2F(0.50f, 0.58f), Vec2F(0.02f, 0.48f), true});

  entries.append({"R2", "R2", "Primary Fire", Vec2F(0.66f, 0.90f), Vec2F(0.98f, 0.92f), false});
  entries.append({"R1", "R1", "Hotbar Next", Vec2F(0.64f, 0.80f), Vec2F(0.98f, 0.80f), false});
  entries.append({"Options", "Options", "Escape Menu", Vec2F(0.60f, 0.64f), Vec2F(0.98f, 0.64f), false});
  entries.append({"Triangle", "△", "Inventory", Vec2F(0.70f, 0.58f), Vec2F(0.98f, 0.52f), false});
  entries.append({"Circle", "○", "Shift / Crouch", Vec2F(0.74f, 0.48f), Vec2F(0.98f, 0.40f), false});
  entries.append({"Cross", "✕", "Jump / Confirm", Vec2F(0.70f, 0.38f), Vec2F(0.98f, 0.28f), false});
  entries.append({"Square", "□", "Interact", Vec2F(0.66f, 0.48f), Vec2F(0.98f, 0.16f), false});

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
