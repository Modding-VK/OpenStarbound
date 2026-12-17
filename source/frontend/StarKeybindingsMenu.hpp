#pragma once

#include "StarPane.hpp"
#include "StarJson.hpp"

namespace Star {

STAR_CLASS(TabSetWidget);
STAR_CLASS(ListWidget);
STAR_CLASS(BindingsMenu);
STAR_CLASS(CanvasWidget);
STAR_CLASS(KeybindingsMenu);

class KeybindingsMenu : public Pane {
public:
  KeybindingsMenu();

  // We need to handle our own Esc dismissal
  KeyboardCaptureMode keyboardCaptureMode() const override;
  bool sendEvent(InputEvent const& event) override;

  void show() override;
  void dismissed() override;
  void tick(float dt) override;

private:
  void buildListsFromConfig();
  bool activateBinding(Widget* widget);
  void setKeybinding(KeyChord desc);
  void clearActive();
  void exitActiveMode();
  void apply();
  void revert();
  void resetDefaults();

  bool controllerTabSelected() const;
  bool controllerMapTabSelected() const;
  void onTopTabChanged();
  void onPadTabChanged();
  void ensureControllerPane();
  void redrawDualSenseMap(); // family-aware controller Map (glyphs / Steam Deck sheet)
  void snapshotGamepadBinds();
  void restoreGamepadSnapshot();
  void resetGamepadDefaults();
  void handleAccept();
  void handleCancel();
  void handleSetDefault();

  Widget* m_activeKeybinding;

  Map<Widget*, InterfaceAction> m_childToAction;
  TabSetWidgetPtr m_topTabSet;
  TabSetWidgetPtr m_padTabSet;
  TabSetWidgetPtr m_tabSet;
  ListWidgetPtr m_playerList;
  ListWidgetPtr m_toolBarList;
  ListWidgetPtr m_gameList;

  BindingsMenuPtr m_controllerBindings;
  WidgetPtr m_controllerHost;
  CanvasWidgetPtr m_controllerMapCanvas;
  Map<String, Json> m_gamepadBindSnapshot;
  bool m_gamepadSnapshotValid;

  Json m_origConfiguration;

  size_t m_maxBindings;
  KeyMod m_currentMods;
};

}
