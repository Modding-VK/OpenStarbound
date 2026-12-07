#pragma once

#include "StarInventoryTypes.hpp"
#include "StarMainInterfaceTypes.hpp"

namespace Star {

STAR_CLASS(MainInterface);
STAR_CLASS(UniverseClient);
STAR_CLASS(Player);
STAR_CLASS(Item);
STAR_CLASS(ItemSlotWidget);
STAR_CLASS(ImageWidget);

STAR_CLASS(ActionBar);

class ActionBar : public Pane {
public:
  ActionBar(MainInterfacePaneManager* paneManager, PlayerPtr player);

  PanePtr createTooltip(Vec2I const& screenPosition) override;
  bool sendEvent(InputEvent const& event) override;

  void update(float dt) override;

  Maybe<String> cursorOverride(Vec2I const& screenPosition) override;

  // Extra 4 — agent-stable ActionBar (no mouse coords).
  // G19: select / swap group / deselect / cycle.
  void agentSwapGroup();
  bool agentSelectCustom(uint8_t index);
  bool agentSelectEssential(uint8_t index);
  void agentDeselect();
  // Advances CustomBarIndex by ±1 (pmod N). Same-frame coalesces so pad+MCP
  // cannot double-step (LIVE period-3 / every-other-slot).
  bool agentCycle(int delta);
  // G20: link swap-slot → custom bar / clear unlink (no Inventory pane gate).
  bool agentLink(uint8_t index, bool primary = true);
  bool agentClear(uint8_t index, bool primary = true);

private:
  struct CustomBarEntry {
    ItemSlotWidgetPtr left;
    ItemSlotWidgetPtr right;
    ImageWidgetPtr leftOverlay;
    ImageWidgetPtr rightOverlay;
  };

  void customBarClick(uint8_t index, bool primary);
  void customBarClickRight(uint8_t index, bool primary);
  void essentialBarClick(uint8_t index);
  void swapCustomBar();

  MainInterfacePaneManager* m_paneManager;
  PlayerPtr m_player;
  Json m_config;

  Vec2I m_actionBarSelectOffset;
  StringList m_switchSounds;

  List<CustomBarEntry> m_customBarWidgets;
  ImageWidgetPtr m_customSelectedWidget;

  List<ItemSlotWidgetPtr> m_essentialBarWidgets;
  ImageWidgetPtr m_essentialSelectedWidget;

  SelectedActionBarLocation m_emptyHandsPreviousActionBarLocation;
  Maybe<pair<CustomBarIndex, bool>> m_customBarHover;
  // Cleared in update(); set after the first agentCycle in a frame.
  bool m_cycleConsumedThisFrame = false;
};

}
