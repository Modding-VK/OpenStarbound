#pragma once

#include "StarGamepadFocus.hpp"
#include "StarWidget.hpp"

namespace Star {

class PaneManager;

// True when `focus` is `root` or one of its descendants. Walks `root` only and
// compares pointers, so it does not dereference `focus`.
bool gamepadFocusInside(Widget* root, Widget const* focus);

// Appends `root` and every descendant that is still in the tree.
void collectLiveWidgets(Widget* root, List<Widget*>& out);

// Drops the slot when the widget is not in any pane the manager still displays.
void dropGamepadFocusUnlessInPanes(Widget*& focus, PaneManager& panes);

}
