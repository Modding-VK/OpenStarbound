#pragma once

#include "StarGamepadExtra.hpp"
#include "StarList.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"

namespace Star {

// Extra5 Options — Halo-style controller visual map + first-party face glyphs.
// Catalogs are pure / NoAssets text glyphs (¬fork PNG atlases · ¬Steam Input API).
class ControllerMapExtra {
public:
  struct MapEntry {
    String id;       // stable logical key: L1, L2, Create/View, Touchpad, FaceNorth, …
    String face;     // face glyph / short name shown next to action
    String action;   // Extra5 HybridDeck default action copy
    Vec2F anchor;    // 0..1 within map canvas (controller hotspot)
    Vec2F label;     // 0..1 label text position
    bool leftColumn; // true = left rail, false = right rail
  };

  // Logical ids shared across families (face = North/East/South/West diamond).
  static StringList requiredLogicalIds();

  // Family-aware catalog (player-facing family; Unknown → Generic).
  static List<MapEntry> mapEntries(GamepadConsoleFamily family);
  // Steam Deck residual sheet (trackpad UI labels) — first-party · ¬ISteamInput.
  static List<MapEntry> steamDeckMapEntries();
  static String mapTitle(GamepadConsoleFamily family, bool steamDeckLike = false);
  static String faceGlyph(GamepadConsoleFamily family, String const& logicalId);
  // Text fallback when face empty (P9.7).
  static String faceOrFallback(GamepadConsoleFamily family, String const& logicalId);
  static bool catalogComplete(GamepadConsoleFamily family);

  // DualSense / PlayStation alias (keeps prior tip API).
  using DualSenseEntry = MapEntry;
  static StringList requiredDualSenseIds();
  static List<DualSenseEntry> dualSenseEntries();
  static bool dualSenseCatalogComplete();
};

}
