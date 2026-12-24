#pragma once

#include "StarInventory.hpp"
#include "StarInteractionTypes.hpp"
#include "StarItemDescriptor.hpp"
#include "StarGameTypes.hpp"
#include "StarInterfaceCursor.hpp"
#include "StarMainInterfaceTypes.hpp"
#include "StarWarping.hpp"
#include "StarWorldPerformance.hpp"
#include "StarSectorHeatMapExtra.hpp"
#include "StarWorkerPool.hpp"

#include <array>
#include <vector>

namespace Star {

STAR_CLASS(UniverseClient);
STAR_CLASS(WorldPainter);
STAR_CLASS(Item);
STAR_CLASS(Chat);
STAR_CLASS(ClientCommandProcessor);
STAR_CLASS(OptionsMenu);
STAR_CLASS(WirePane);
STAR_CLASS(ActionBar);
STAR_CLASS(TeamBar);
STAR_CLASS(StatusPane);
STAR_CLASS(ContainerPane);
STAR_CLASS(CraftingPane);
STAR_CLASS(MerchantPane);
STAR_CLASS(CodexInterface);
STAR_CLASS(SongbookInterface);
STAR_CLASS(QuestLogInterface);
STAR_CLASS(AiInterface);
STAR_CLASS(PopupInterface);
STAR_CLASS(ConfirmationDialog);
STAR_CLASS(JoinRequestDialog);
STAR_CLASS(TeleportDialog);
STAR_CLASS(LabelWidget);
STAR_CLASS(Cinematic);
STAR_CLASS(NameplatePainter);
STAR_CLASS(QuestIndicatorPainter);
STAR_CLASS(RadioMessagePopup);
STAR_CLASS(Quest);
STAR_CLASS(QuestTrackerPane);
STAR_CLASS(ContainerInteractor);
STAR_CLASS(ScriptPane);
STAR_CLASS(ChatBubbleManager);
STAR_CLASS(CanvasWidget);
STAR_CLASS(ButtonWidget);

STAR_STRUCT(GuiMessage);
STAR_CLASS(MainInterface);

struct GuiMessage {
  GuiMessage();
  GuiMessage(String const& message, float cooldown, float spring = 0);

  String message;
  float cooldown;
  float springState;
};

struct PerformancePieTriangle {
  Vec2F center;
  Vec2F first;
  Vec2F second;
  Vec4B color;
};

struct PerformanceBar {
  RectF rect;
  Vec4B color;
};

struct PerformanceOverlayCache {
  double capturedAt = -1;
  String worldId;
  float windowWidth = 0;
  float windowHeight = 0;
  List<PerformancePieTriangle> pie;
  List<PerformanceBar> bars;
  std::array<String, WorldPerformanceCategoryCount> labels;
  String tickText;
  String slowText;
  String queueText;
  String queuePeakText;
  String generationRateText;
  String generationQueueText;
  String generationStageText;
  String generationWaitText;
  List<String> generationThreadTexts;
};

class MainInterface {
public:
  enum RunningState {
    Running,
    ReturnToTitle
  };

  MainInterface(UniverseClientPtr client, WorldPainterPtr painter, CinematicPtr cinematicOverlay);

  ~MainInterface();

  RunningState currentState() const;

  MainInterfacePaneManager* paneManager();

  bool escapeDialogOpen() const;

  void openCraftingWindow(Json const& config, EntityId sourceEntityId = NullEntityId);
  void openMerchantWindow(Json const& config, EntityId sourceEntityId = NullEntityId);
  void togglePlainCraftingWindow();

  bool windowsOpen() const;

  MerchantPanePtr activeMerchantPane() const;
  ContainerPanePtr activeContainerPane() const;
  ContainerInteractorPtr containerInteractor() const;
  CraftingPanePtr activeCraftingPane() const;
  bool dismissMerchantPane();
  bool dismissContainerPane();
  bool dismissCraftingPane();
  void openPlainCraftingWindow();
  bool ensurePlainCraftingOpen();

  // Return true if this event was consumed or should be handled elsewhere.
  bool handleInputEvent(InputEvent const& event);
  // Return true if mouse / keyboard events are currently locked here
  bool inputFocus() const;
  // Return true when menu/pane context should receive directional pad navigation.
  bool menuNavigationContext() const;
  // If input is focused, should MainInterface also accept text input events?
  bool textInputActive() const;
  void handleInteractAction(InteractAction interactAction);

  void preUpdate(float dt);
  // Handles incoming client messages, aims main player, etc.
  void update(float dt);

  // Render things e.g. quest indicators that should be drawn in the world
  // behind interface e.g. chat bubbles
  void renderInWorldElements();
  void render();

  Vec2F cursorWorldPosition() const;
  Vec2F cursorScreenPosition() const;
  void setCursorScreenPosition(Vec2F const& cursorPos, bool warpMouseCursor);
  // OT-351: explicit on-screen bolinha while HybridDeck stick aims (≠ OS cursor only).
  void setStickBolinhaScreenPos(Maybe<Vec2F> screenPos);
  Maybe<Vec2F> stickBolinhaScreenPos() const;
  // OT-382: optional Game Bar OSD lines (empty = Off / no draw).
  void setInputOsdLines(StringList lines);
  void setControllerLookActive(bool active);
  void setVirtualKeyboardOpen(bool open);

  bool isDebugDisplayed();

  void doChat(String const& chat, bool addToHistory);

  void queueMessage(String const& message, Maybe<float> cooldown, float spring);
  void queueMessage(String const& message);

  void queueItemPickupText(ItemPtr const& item);
  void queueJoinRequest(pair<String, RpcPromiseKeeper<P2PJoinRequestReply>> request);

  bool fixedCamera() const;
  bool hudVisible() const;
  void setHudVisible(bool visible = true);

  void warpToOrbitedWorld(bool deploy = false);
  void warpToOwnShip();
  void warpTo(WarpAction const& warpAction);

  CanvasWidgetPtr fetchCanvas(String const& canvasName, bool ignoreInterfaceScale = false);

  ClientCommandProcessorPtr commandProcessor() const;

  // Extra 4 — agent UI surface (H4 IDs: world.pane.* / .widget.* / sectors actions).
  Json agentUiList(Maybe<String> context = {}, Maybe<String> filter = {}) const;
  Json agentUiInvoke(String const& id, Maybe<String> action = {}, Json const& args = JsonObject{});
  String agentUiScreenId() const;

  // Extra 5 — Window/Modal open (inventory, options, escape, etc.).
  bool gamepadMenusOpen() const;
  // Directional focus among ButtonWidgets + ItemSlotWidgets on the top Window/Modal.
  // Used by gamepad (D-pad/stick) and keyboard (arrows). Caller gates pad.
  bool gamepadNavigateButtons(Vec2F direction);
  // Tab / Shift+Tab: cycle focus by focusable list order (delta +1 / -1).
  bool menuCycleFocus(int delta);
  bool gamepadConfirmFocusedButton();
  // Extra5: synthesize real LMB Down+Up at window pointer (UI treats as mouse click).
  bool gamepadPointerLeftClick(Vec2F windowPos);
  // Esc / GuiClose / Back: dismiss top Window/Modal, else toggle escape dialog.
  bool gamepadCloseOrEscape();
  // Clear Extra focus/highlight (pad unplug or preference OFF).
  void gamepadClearHudFocus();
  // Toggle chat input (play; DPadDown default). Returns true if handled.
  bool gamepadToggleChat();
  // H-SWAP: LB+RB chord → custom bar group++ (≡ KBM X / InterfaceChangeBarGroup).
  void gamepadSwapCustomBar();
  // OT-404: LB/RB solo → cycle custom bar halves contiguously (skip essentials).
  void gamepadCycleActionBar(int delta);

  struct ScriptPaneInfo {
    ScriptPanePtr scriptPane;
    Json config;
    EntityId sourceEntityId;
    bool visible;
    Vec2I position;
  };

  void takeScriptPanes(List<ScriptPaneInfo>& out);
  void reviveScriptPanes(List<ScriptPaneInfo>& panes);
  void displayDefaultPanes();
private:
  PanePtr createEscapeDialog();
  void initHttpTrustDialog();

  float interfaceScale() const;
  unsigned windowHeight() const;
  unsigned windowWidth() const;
  Vec2F mainBarPosition() const;

  void renderBreath();
  void renderMessages();
  void renderMonsterHealthBar();
  void renderSpecialDamageBar();
  void renderMainBar();
  void renderWindows();
  void renderDebug();
  void renderPerformance();
  void renderThreads();
  void renderSectorHeatMap();

  void updateCursor();
  void updateChatVirtualKeyboardOffset();
  void renderCursor();

  bool overButton(PolyI const& buttonPoly, Vec2F const& mousePos) const;
  bool overHeatMapButton(RectF const& rect, Vec2F const& mousePos) const;
  // Extra1 P2: invert pointer → grid cell using last renderSectorHeatMap geometry.
  Maybe<Vec2I> heatMapCellAt(Vec2F const& mousePos) const;

  bool overlayClick(Vec2F const& mousePos, MouseButton mouseButton);

  void displayScriptPane(ScriptPanePtr& scriptPane, EntityId sourceEntity);

  GuiContext* m_guiContext{nullptr};
  MainInterfaceConfigConstPtr m_config;
  InterfaceCursor m_cursor;

  RunningState m_state{Running};

  UniverseClientPtr m_client;
  WorldPainterPtr m_worldPainter;
  CinematicPtr m_cinematicOverlay;

  MainInterfacePaneManager m_paneManager;

  QuestLogInterfacePtr m_questLogInterface;

  InventoryPanePtr m_inventoryWindow;
  CraftingPanePtr m_plainCraftingWindow;
  CraftingPanePtr m_craftingWindow;
  MerchantPanePtr m_merchantWindow;
  CodexInterfacePtr m_codexInterface;
  OptionsMenuPtr m_optionsMenu;
  ContainerPanePtr m_containerPane;
  PopupInterfacePtr m_popupInterface;
  ConfirmationDialogPtr m_confirmationDialog;
  JoinRequestDialogPtr m_joinRequestDialog;
  TeleportDialogPtr m_teleportDialog;
  QuestTrackerPanePtr m_questTracker;
  ScriptPanePtr m_mmUpgrade;
  ScriptPanePtr m_collections;
  Map<EntityId, PanePtr> m_interactionScriptPanes;

  StringMap<CanvasWidgetPtr> m_canvases;

  ChatPtr m_chat;
  ClientCommandProcessorPtr m_clientCommandProcessor;
  RadioMessagePopupPtr m_radioMessagePopup;
  WirePanePtr m_wireInterface;

  ActionBarPtr m_actionBar;
  bool m_controllerLookActive = false;
  bool m_virtualKeyboardOpen = false;
  bool m_chatRaisedForVirtualKeyboard = false;
  bool m_chatBasePositionInitialized = false;
  Vec2I m_chatBasePosition{};
  Vec2F m_cursorScreenPos{};
  Vec2I m_cursorScreenIPos{};
  Maybe<Vec2F> m_stickBolinhaScreenPos;
  StringList m_inputOsdLines;
  ItemSlotWidgetPtr m_cursorItem;
  Maybe<String> m_cursorTooltip;

  // Extra 5 — weak focus for gamepad/keyboard menu navigation (Button or ItemSlot).
  Widget* m_gamepadFocusWidget = nullptr;

  LabelWidgetPtr m_planetText;
  GameTimer m_planetNameTimer;

  GameTimer m_debugSpatialClearTimer;
  GameTimer m_debugMapClearTimer;
  double m_performanceNextRead = 0;
  RectF m_debugTextRect{RectF::null()};
  Maybe<WorldPerformanceSnapshot> m_performanceSnapshot;
  PerformanceOverlayCache m_performanceCache;
  double m_threadPanelNextRead = 0;
  double m_threadPanelLastRead = 0;
  std::vector<WorkerPool::Snapshot> m_threadSnapshots;
  std::vector<float> m_threadUtilization;
  std::vector<RegionOwnerThreadSnapshot> m_regionOwnerSnapshots;
  std::vector<float> m_regionOwnerUtilization;
  RectF m_heatMapCpuButton{RectF::null()};
  RectF m_heatMapQueueButton{RectF::null()};
  // Extra1 P2 hover: geometry cached each render for heatMapCellAt / readout.
  size_t m_heatMapGridN = 0;
  float m_heatMapGridLeft = 0;
  float m_heatMapContentTop = 0;
  float m_heatMapCellW = 0;
  float m_heatMapCellH = 0;
  float m_heatMapCellGap = 0;
  Maybe<Vec2I> m_heatMapHoverCell;

  NameplatePainterPtr m_nameplatePainter;
  QuestIndicatorPainterPtr m_questIndicatorPainter;
  ChatBubbleManagerPtr m_chatBubbleManager;

  bool m_disableHud = false;

  String m_lastCommand;

  LinkedList<GuiMessagePtr> m_messages;
  HashMap<ItemDescriptor, std::pair<size_t, GuiMessagePtr>> m_itemDropMessages;
  unsigned m_messageOverflow{};
  GuiMessagePtr m_overflowMessage;

  List<pair<String, RpcPromiseKeeper<P2PJoinRequestReply>>> m_queuedJoinRequests;

  EntityId m_lastMouseoverTarget{NullEntityId};
  GameTimer m_stickyTargetingTimer;
  int m_portraitScale{};

  HashMap<EntityId, float> m_specialDamageBars;

  ContainerInteractorPtr m_containerInteractor;
};

}
