#include "StarGamepadFocusWidgets.hpp"
#include "StarPaneManager.hpp"

namespace Star {

bool gamepadFocusInside(Widget* root, Widget const* focus) {
  if (!root || !focus)
    return false;
  if (root == focus)
    return true;
  for (size_t i = 0; i < root->numChildren(); ++i) {
    if (gamepadFocusInside(root->getChildNum(i).get(), focus))
      return true;
  }
  return false;
}

void collectLiveWidgets(Widget* root, List<Widget*>& out) {
  if (!root)
    return;
  out.append(root);
  for (size_t i = 0; i < root->numChildren(); ++i)
    collectLiveWidgets(root->getChildNum(i).get(), out);
}

void dropGamepadFocusUnlessInPanes(Widget*& focus, PaneManager& panes) {
  if (!focus)
    return;
  List<Widget*> live;
  for (auto const& pane : panes.getAllPanes())
    collectLiveWidgets(pane.get(), live);
  dropGamepadFocusIfReleased(focus, live);
}

}
