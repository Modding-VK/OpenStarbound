#pragma once

#include "StarList.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"

namespace Star {

// Extra5 Options — Halo-style DualSense visual map (pure / NoAssets).
// First tip: DualSense only. Label catalog + normalized layout anchors.
class ControllerMapExtra {
public:
  struct DualSenseEntry {
    String id;       // stable key: L1, L2, Create, Touchpad, Triangle, …
    String face;     // face glyph / short name shown next to action
    String action;   // Extra5 HybridDeck default action copy
    Vec2F anchor;    // 0..1 within map canvas (controller hotspot)
    Vec2F label;     // 0..1 label text position
    bool leftColumn; // true = left rail, false = right rail
  };

  // Required Focus labels: L1/L2/R1/R2 · △○✕□ · Create/Options/touchpad.
  static StringList requiredDualSenseIds();
  static List<DualSenseEntry> dualSenseEntries();
  // True when every required id is present exactly once in dualSenseEntries().
  static bool dualSenseCatalogComplete();
};

}
