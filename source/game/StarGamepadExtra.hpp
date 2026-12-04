#pragma once

namespace Star {

// Minimal Extra-menu bridge for controllerInput on this branch.
// Full HybridDeck Extra 5 lives elsewhere; ExtrasMenu only needs enable persistence.
class GamepadExtra {
public:
  static bool enabled();
  static void setEnabled(bool enabled);
};

}
