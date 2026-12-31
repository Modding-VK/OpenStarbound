#include "gtest/gtest.h"

#include "StarGamepadFocus.hpp"

#include <vector>

using namespace Star;

namespace {

// Pointer identities only. The navigation helper must not dereference them.
Widget* releasedWidget() {
  return reinterpret_cast<Widget*>(static_cast<uintptr_t>(0x1000));
}

Widget* survivingWidget() {
  return reinterpret_cast<Widget*>(static_cast<uintptr_t>(0x2000));
}

}

TEST(GamepadFocusReleaseTest, NavigationDropsFocusAfterRelease) {
  Widget* released = releasedWidget();
  Widget* survivor = survivingWidget();
  std::vector<Widget*> liveAfterRelease{survivor};

  Widget* focus = released;
  Widget* used = gamepadFocusForNavigation(focus, liveAfterRelease);

  // The old navigation path kept `released` and then called through it.
  EXPECT_EQ(focus, nullptr);
  EXPECT_EQ(used, nullptr);
}

TEST(GamepadFocusReleaseTest, ServerListRebuildDropsReleasedDeleteButton) {
  Widget* deleteButton = releasedWidget();
  Widget* rebuiltButton = survivingWidget();
  std::vector<Widget*> liveAfterServerListRebuild{rebuiltButton};

  Widget* focus = deleteButton;
  EXPECT_EQ(gamepadFocusForNavigation(focus, liveAfterServerListRebuild), nullptr);
  EXPECT_EQ(focus, nullptr);
}

TEST(GamepadFocusReleaseTest, CharacterDeleteRebuildDropsReleasedTrashButton) {
  Widget* trashButton = releasedWidget();
  Widget* rebuiltTrash = survivingWidget();
  std::vector<Widget*> liveAfterPlateRebuild{rebuiltTrash};

  Widget* focus = trashButton;
  EXPECT_EQ(gamepadFocusForNavigation(focus, liveAfterPlateRebuild), nullptr);
  EXPECT_EQ(focus, nullptr);
}

TEST(GamepadFocusReleaseTest, NavigationKeepsFocusThatIsStillLive) {
  Widget* liveButton = survivingWidget();
  std::vector<Widget*> live{liveButton};

  Widget* focus = liveButton;
  EXPECT_EQ(gamepadFocusForNavigation(focus, live), liveButton);
  EXPECT_EQ(focus, liveButton);
}
