#pragma once

namespace Star {

class Widget;
class PaneManager;

// Non-owning gamepad focus. The caller must drop the slot before any read or
// dereference if the widget is no longer among the widgets that are still alive.
// Comparison uses pointer identity against that live set and does not touch the
// stored widget.
template <typename Range>
inline void dropGamepadFocusIfReleased(Widget*& focus, Range const& live) {
  if (!focus)
    return;
  for (Widget* widget : live) {
    if (widget == focus)
      return;
  }
  focus = nullptr;
}

// Same drop, and returns the slot navigation is allowed to use afterwards.
template <typename Range>
inline Widget* gamepadFocusForNavigation(Widget*& focus, Range const& live) {
  dropGamepadFocusIfReleased(focus, live);
  return focus;
}

}
