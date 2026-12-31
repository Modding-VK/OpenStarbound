#include "StarMainInterface.hpp"
#include "StarJsonExtra.hpp"
#include "StarLogging.hpp"
#include "StarLexicalCast.hpp"
#include "StarContainerInterface.hpp"
#include "StarCraftingInterface.hpp"
#include "StarMerchantInterface.hpp"
#include "StarRoot.hpp"
#include "StarUniverseClient.hpp"
#include "StarCodexInterface.hpp"
#include "StarSongbookInterface.hpp"
#include "StarQuestInterface.hpp"
#include "StarQuestManager.hpp"
#include "StarPopupInterface.hpp"
#include "StarConfirmationDialog.hpp"
#include "StarHttpTrustDialog.hpp"
#include "StarJoinRequestDialog.hpp"
#include "StarImageMetadataDatabase.hpp"
#include "StarGuiReader.hpp"
#include "StarPaneManager.hpp"
#include "StarClientCommandProcessor.hpp"
#include "StarChat.hpp"
#include "StarOptionsMenu.hpp"
#include "StarActionBar.hpp"
#include "StarWireInterface.hpp"
#include "StarTeamBar.hpp"
#include "StarStatusPane.hpp"
#include "StarCanvasWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarItemSlotWidget.hpp"
#include "StarButtonWidget.hpp"
#include "StarGamepadExtra.hpp"
#include "StarGamepadFocusWidgets.hpp"
#include "StarConsistentStorage.hpp"
#include "StarConfiguration.hpp"
#include "StarPlayer.hpp"
#include "StarPlayerLog.hpp"
#include "StarMonster.hpp"
#include "StarItemDrop.hpp"
#include "StarAssets.hpp"
#include "StarPlayerInventory.hpp"
#include "StarCelestialDatabase.hpp"
#include "StarItem.hpp"
#include "StarAiInterface.hpp"
#include "StarDrawable.hpp"
#include "StarFireableItem.hpp"
#include "StarClientContext.hpp"
#include "StarTime.hpp"
#include "StarToolUserEntity.hpp"
#include "StarTeleportDialog.hpp"
#include "StarCinematic.hpp"
#include "StarNameplatePainter.hpp"
#include "StarQuestIndicatorPainter.hpp"
#include "StarScriptPane.hpp"
#include "StarContainerEntity.hpp"
#include "StarWarpTargetEntity.hpp"
#include "StarPlayerUniverseMap.hpp"
#include "StarWorldTemplate.hpp"
#include "StarRadioMessagePopup.hpp"
#include "StarAiTypes.hpp"
#include "StarActiveItem.hpp"
#include "StarInspectionTool.hpp"
#include "StarQuestTracker.hpp"
#include "StarContainerInteractor.hpp"
#include "StarChatBubbleManager.hpp"
#include "StarNpc.hpp"
#include "StarCharSelection.hpp"
#include "StarClientContext.hpp"
#include "StarAgentUi.hpp"

#include <cmath>

namespace Star {

GuiMessage::GuiMessage() : message(), cooldown(), springState() {}

GuiMessage::GuiMessage(String const& message, float cooldown, float spring)
  : message(message), cooldown(cooldown), springState(spring) {}

MainInterface::MainInterface(UniverseClientPtr client, WorldPainterPtr painter, CinematicPtr cinematicOverlay)
  : m_guiContext(GuiContext::singletonPtr())
  , m_config(MainInterfaceConfig::loadFromAssets())
  , m_client(std::move(client))
  , m_worldPainter(std::move(painter))
  , m_cinematicOverlay(std::move(cinematicOverlay))
  , m_containerInteractor(make_shared<ContainerInteractor>())
{
  GuiReader itemSlotReader;
  m_cursorItem = convert<ItemSlotWidget>(itemSlotReader.makeSingle("cursorItemSlot", m_config->cursorItemSlot));

  m_planetNameTimer = GameTimer(m_config->planetNameTime);

  m_debugSpatialClearTimer = GameTimer(m_config->debugSpatialClearTime);
  m_debugMapClearTimer = GameTimer(m_config->debugMapClearTime);

  m_stickyTargetingTimer = GameTimer(m_config->monsterHealthBarTime);

  m_inventoryWindow = make_shared<InventoryPane>(this, m_client->mainPlayer(), m_containerInteractor);
  m_paneManager.registerPane(MainInterfacePanes::Inventory, PaneLayer::Window, m_inventoryWindow, [this](PanePtr const&) {
      if (auto player = m_client->mainPlayer())
          player->clearSwap();
      if (m_containerPane) {
        m_containerPane->dismiss();
        m_containerPane = {};
        m_containerInteractor->closeContainer();
      }
      for (EntityId id : m_interactionScriptPanes.keys()) {
        if (m_paneManager.isDisplayed(m_interactionScriptPanes[id]) && as<ScriptPane>(m_interactionScriptPanes[id])->openWithInventory())
          m_interactionScriptPanes[id]->dismiss();
      }
    });

  m_overflowMessage = make_shared<GuiMessage>("", 0);

  m_plainCraftingWindow = make_shared<CraftingPane>(m_client->worldClient(), m_client->mainPlayer(), JsonObject{{"filter", JsonArray{"plain"}}}, m_client->mainPlayer()->entityId());
  m_paneManager.registerPane(MainInterfacePanes::CraftingPlain, PaneLayer::Window, m_plainCraftingWindow);

  m_paneManager.registerPane(MainInterfacePanes::EscapeDialog, PaneLayer::ModalWindow, createEscapeDialog());

  auto songbookInterface = make_shared<SongbookInterface>(m_client->mainPlayer());
  m_paneManager.registerPane(MainInterfacePanes::Songbook, PaneLayer::Window, songbookInterface);

  m_questLogInterface = make_shared<QuestLogInterface>(m_client->questManager(), m_client->mainPlayer(), m_cinematicOverlay, m_client);
  m_paneManager.registerPane(MainInterfacePanes::QuestLog, PaneLayer::Window, m_questLogInterface);

  auto aiInterface = make_shared<AiInterface>(m_client, m_cinematicOverlay, &m_paneManager);
  m_paneManager.registerPane(MainInterfacePanes::Ai, PaneLayer::Window, aiInterface);

  m_codexInterface = make_shared<CodexInterface>(m_client->mainPlayer());
  m_paneManager.registerPane(MainInterfacePanes::Codex, PaneLayer::Window, m_codexInterface);

  m_optionsMenu = make_shared<OptionsMenu>(&m_paneManager,m_client);
  m_paneManager.registerPane(MainInterfacePanes::Options, PaneLayer::ModalWindow, m_optionsMenu);

  m_popupInterface = make_shared<PopupInterface>();
  m_paneManager.registerPane(MainInterfacePanes::Popup, PaneLayer::Window, m_popupInterface);

  m_confirmationDialog = make_shared<ConfirmationDialog>();
  m_paneManager.registerPane(MainInterfacePanes::Confirmation, PaneLayer::ModalWindow, m_confirmationDialog);

  initHttpTrustDialog();

  m_joinRequestDialog = make_shared<JoinRequestDialog>(m_client);
  m_paneManager.registerPane(MainInterfacePanes::JoinRequest, PaneLayer::ModalWindow, m_joinRequestDialog);

  m_actionBar = make_shared<ActionBar>(&m_paneManager, m_client->mainPlayer());
  m_paneManager.registerPane(MainInterfacePanes::ActionBar, PaneLayer::Hud, m_actionBar);

  m_questTracker = make_shared<QuestTrackerPane>();
  m_paneManager.registerPane(MainInterfacePanes::QuestTracker, PaneLayer::Hud, m_questTracker);

  m_mmUpgrade = make_shared<ScriptPane>(m_client, Root::singleton().assets()->json("/interface.config:mainBar.mmUpgrade").getString("scriptPane", "/interface/scripted/mmupgrade/mmupgradegui.config"));
  m_paneManager.registerPane(MainInterfacePanes::MmUpgrade, PaneLayer::Window, m_mmUpgrade);

  m_collections = make_shared<ScriptPane>(m_client, Root::singleton().assets()->json("/interface.config:mainBar.collections").getString("scriptPane", "/interface/scripted/collections/collectionsgui.config"));
  m_paneManager.registerPane(MainInterfacePanes::Collections, PaneLayer::Window, m_collections);

  m_chat = make_shared<Chat>(m_client, Root::singleton().assets()->json("/interface/chat/chat.config"));
  m_paneManager.registerPane(MainInterfacePanes::Chat, PaneLayer::Hud, m_chat);
  m_clientCommandProcessor = make_shared<ClientCommandProcessor>(m_client, m_cinematicOverlay, &m_paneManager, m_config->macroCommands);
  // Extra 4: agent UI handlers for /ui + Desktop MCP bridge (H4 IDs).
  m_clientCommandProcessor->setAgentUiHandlers(
      [this](Maybe<String> context, Maybe<String> filter) { return agentUiList(context, filter); },
      [this](String const& id, Maybe<String> action, Json const& args) { return agentUiInvoke(id, action, args); });
  // Extra 3: Tab autocomplete for `/` commands filtered by local admin privilege.
  // Extra 7: gated by Options → Extras `opensbChatCommandAutocomplete` (OFF = zero AC).
  m_chat->setCommandAutocomplete(
      [this](String const& text, size_t& cycle, StringList& matchedOut, size_t& selectedOut, bool reverse) {
        return m_clientCommandProcessor->autocompleteCommand(text, cycle, &matchedOut, &selectedOut, reverse);
      });

  m_radioMessagePopup = make_shared<RadioMessagePopup>();
  m_paneManager.registerPane(MainInterfacePanes::RadioMessagePopup, PaneLayer::Hud, m_radioMessagePopup);

  m_wireInterface = make_shared<WirePane>(m_client->worldClient(), m_client->mainPlayer(), m_worldPainter);
  m_paneManager.registerPane(MainInterfacePanes::WireInterface, PaneLayer::World, m_wireInterface);
  m_client->mainPlayer()->setWireConnector(m_wireInterface.get());

  auto teamBar = make_shared<TeamBar>(this, m_client);
  m_paneManager.registerPane(MainInterfacePanes::TeamBar, PaneLayer::Hud, teamBar);

  auto statusPane = make_shared<StatusPane>(&m_paneManager, m_client);
  m_paneManager.registerPane(MainInterfacePanes::StatusPane, PaneLayer::Hud, statusPane);

  auto planetName = make_shared<Pane>();
  m_planetText = make_shared<LabelWidget>();
  m_planetText->setTextStyle(m_config->planetNameTextStyle);
  m_planetText->setAnchor(HorizontalAnchor::HMidAnchor, VerticalAnchor::VMidAnchor);
  planetName->disableScissoring();
  planetName->setPosition(m_config->planetNameOffset);
  planetName->setAnchor(PaneAnchor::Center);
  planetName->addChild("planetText", m_planetText);
  m_paneManager.registerPane(MainInterfacePanes::PlanetText, PaneLayer::Hud, planetName);

  auto charSelectionMenu = make_shared<CharSelectionPane>(m_client->playerStorage(), [=]() {},
    [=](PlayerPtr mainPlayer) {
      m_client->switchPlayer(mainPlayer->uuid());
      auto configuration = Root::singleton().configuration();
      if (configuration->get("characterSwapMovesToFront", false).toBool())
        m_client->playerStorage()->moveToFront(mainPlayer->uuid());
      if (configuration->get("characterSwapDismisses", false).toBool())
        m_paneManager.dismissRegisteredPane(MainInterfacePanes::CharacterSwap);
    }, [=](Uuid) {});
  charSelectionMenu->setReadOnly(true);
  charSelectionMenu->setAnchor(PaneAnchor::Center);
  charSelectionMenu->unlockPosition();
  auto backgrounds = charSelectionMenu->getBG();
  backgrounds.header = std::move(backgrounds.body);
  charSelectionMenu->setBG(backgrounds);
  charSelectionMenu->findChild("toggleDismissLabel")->setVisibility(true);
  auto toggleDismiss = charSelectionMenu->findChild<ButtonWidget>("toggleDismissCheckbox");
  auto configuration = Root::singleton().configuration();
  toggleDismiss->setChecked(configuration->get("characterSwapDismisses", false).toBool());
  toggleDismiss->setVisibility(true);

  m_paneManager.registerPane(MainInterfacePanes::CharacterSwap, PaneLayer::Window, charSelectionMenu);

  m_nameplatePainter = make_shared<NameplatePainter>();
  m_questIndicatorPainter = make_shared<QuestIndicatorPainter>(m_client);
  m_chatBubbleManager = make_shared<ChatBubbleManager>();
}

MainInterface::~MainInterface() {
  m_paneManager.dismissAllPanes();
}

MainInterface::RunningState MainInterface::currentState() const {
  return m_state;
}

MainInterfacePaneManager* MainInterface::paneManager() {
  return &m_paneManager;
}

bool MainInterface::escapeDialogOpen() const {
  return m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::EscapeDialog) || m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Options);
}

void MainInterface::openCraftingWindow(Json const& config, EntityId sourceEntityId) {
  if (m_craftingWindow && m_paneManager.isDisplayed(m_craftingWindow)) {
    m_paneManager.dismissPane(m_craftingWindow);
    if (sourceEntityId != NullEntityId && m_craftingWindow->sourceEntityId() == sourceEntityId) {
      if (gamepadFocusInside(m_craftingWindow.get(), m_gamepadFocusWidget))
        m_gamepadFocusWidget = nullptr;
      m_craftingWindow.reset();
      return;
    }
  }

  m_craftingWindow = make_shared<CraftingPane>(m_client->worldClient(), m_client->mainPlayer(), config, sourceEntityId);
  m_paneManager.displayPane(PaneLayer::Window, m_craftingWindow, [this](PanePtr const&) {
    if (auto player = m_client->mainPlayer())
      player->clearSwap();
    });
}

void MainInterface::openMerchantWindow(Json const& config, EntityId sourceEntityId) {
  if (m_merchantWindow && m_paneManager.isDisplayed(m_merchantWindow)) {
    m_paneManager.dismissPane(m_merchantWindow);
    if (sourceEntityId != NullEntityId && m_merchantWindow->sourceEntityId() == sourceEntityId) {
      if (gamepadFocusInside(m_merchantWindow.get(), m_gamepadFocusWidget))
        m_gamepadFocusWidget = nullptr;
      m_merchantWindow.reset();
      return;
    }
  }

  bool openWithInventory = config.getBool("openWithInventory", true);
  bool closeWithInventory = config.getBool("closeWithInventory", !m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Inventory));
  m_merchantWindow = make_shared<MerchantPane>(m_client->worldClient(), m_client->mainPlayer(), config, sourceEntityId);
  m_paneManager.displayPane(PaneLayer::Window, m_merchantWindow, [this, closeWithInventory](PanePtr const&) {
    if (closeWithInventory)
      m_paneManager.dismissRegisteredPane(MainInterfacePanes::Inventory);
   });
  if (openWithInventory)
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Inventory);

  m_paneManager.bringPaneAdjacent(m_paneManager.registeredPane(MainInterfacePanes::Inventory),
    m_merchantWindow, Root::singleton().assets()->json("/interface.config:bringAdjacentWindowGap").toFloat());
}

void MainInterface::togglePlainCraftingWindow() {
  m_paneManager.toggleRegisteredPane(MainInterfacePanes::CraftingPlain);

  if (m_craftingWindow && m_craftingWindow->isDisplayed()
      && m_craftingWindow != m_paneManager.registeredPane(MainInterfacePanes::CraftingPlain))
    m_paneManager.dismissPane(m_craftingWindow);

  m_craftingWindow = m_plainCraftingWindow;
}

void MainInterface::openPlainCraftingWindow() {
  if (m_craftingWindow && m_craftingWindow->isDisplayed()
      && m_craftingWindow != m_paneManager.registeredPane(MainInterfacePanes::CraftingPlain))
    m_paneManager.dismissPane(m_craftingWindow);

  m_craftingWindow = m_plainCraftingWindow;
  m_paneManager.displayRegisteredPane(MainInterfacePanes::CraftingPlain);
}

bool MainInterface::windowsOpen() const {
  return (bool)m_paneManager.topPane({PaneLayer::Window});
}

bool MainInterface::gamepadMenusOpen() const {
  return (bool)m_paneManager.topPane({PaneLayer::Window, PaneLayer::ModalWindow});
}

namespace {
bool isMenuFocusable(Widget* widget) {
  if (!widget || !widget->active() || !widget->visibility() || widget->mouseTransparent())
    return false;
  if (widget->size()[0] <= 0 || widget->size()[1] <= 0)
    return false;
  return (bool)as<ButtonWidget>(widget) || (bool)as<ItemSlotWidget>(widget);
}

void collectFocusables(Widget* root, List<Widget*>& out) {
  if (!root || !root->active() || !root->visibility())
    return;
  if (isMenuFocusable(root))
    out.append(root);
  for (size_t i = 0; i < root->numChildren(); ++i)
    collectFocusables(root->getChildNum(i).get(), out);
}

size_t resolveMenuFocusIndex(List<Widget*> const& widgets, Widget* focus) {
  size_t current = NPos;
  for (size_t i = 0; i < widgets.size(); ++i) {
    if (widgets[i] == focus) {
      current = i;
      break;
    }
  }
  if (current == NPos) {
    for (size_t i = 0; i < widgets.size(); ++i) {
      if (auto button = as<ButtonWidget>(widgets[i])) {
        if (button->isHovered() || button->isHighlighted() || button->hasFocus()) {
          current = i;
          break;
        }
      } else if (widgets[i]->hasFocus()) {
        current = i;
        break;
      }
    }
    if (current == NPos)
      current = 0;
  }
  return current;
}

void clearMenuFocusVisual(Widget* widget) {
  if (!widget)
    return;
  if (auto button = as<ButtonWidget>(widget)) {
    button->mouseOut();
    button->setHighlighted(false);
    button->blur();
  } else if (auto slot = as<ItemSlotWidget>(widget)) {
    slot->setHighlightEnabled(false);
    slot->blur();
  } else {
    widget->blur();
  }
}

void applyMenuFocus(Widget*& focusSlot, Widget* next, List<Widget*> const& live) {
  // Drop before clearMenuFocusVisual: the previous widget may already be gone.
  dropGamepadFocusIfReleased(focusSlot, live);
  if (focusSlot && focusSlot != next)
    clearMenuFocusVisual(focusSlot);
  focusSlot = next;
  if (auto button = as<ButtonWidget>(next)) {
    button->focus();
    button->setHighlighted(true);
    button->mouseOver();
  } else if (auto slot = as<ItemSlotWidget>(next)) {
    slot->focus();
    slot->setHighlightEnabled(true);
  } else {
    next->focus();
  }
}

}

bool MainInterface::gamepadNavigateButtons(Vec2F direction) {
  // Shared by gamepad and keyboard arrows — no device gate here.
  auto top = m_paneManager.topPane({PaneLayer::Window, PaneLayer::ModalWindow});
  if (!top)
    return false;

  List<Widget*> focusables;
  collectFocusables(top.get(), focusables);
  if (focusables.empty())
    return false;

  gamepadFocusForNavigation(m_gamepadFocusWidget, focusables);
  size_t current = resolveMenuFocusIndex(focusables, m_gamepadFocusWidget);

  List<Vec2F> centers;
  centers.reserve(focusables.size());
  for (auto* w : focusables) {
    auto rect = w->screenBoundRect();
    centers.append(Vec2F(rect.center()));
  }

  size_t next = current;
  if (auto picked = GamepadExtra::pickNeighborButton(centers, current, direction))
    next = *picked;

  applyMenuFocus(m_gamepadFocusWidget, focusables[next], focusables);
  return true;
}

bool MainInterface::menuCycleFocus(int delta) {
  if (delta == 0)
    return false;
  auto top = m_paneManager.topPane({PaneLayer::Window, PaneLayer::ModalWindow});
  if (!top)
    return false;

  List<Widget*> focusables;
  collectFocusables(top.get(), focusables);
  if (focusables.empty())
    return false;

  gamepadFocusForNavigation(m_gamepadFocusWidget, focusables);
  size_t current = resolveMenuFocusIndex(focusables, m_gamepadFocusWidget);
  int n = (int)focusables.size();
  int next = ((int)current + delta) % n;
  if (next < 0)
    next += n;
  applyMenuFocus(m_gamepadFocusWidget, focusables[(size_t)next], focusables);
  return true;
}

bool MainInterface::gamepadPointerLeftClick(Vec2F windowPos) {
  // OT-400+: pad confirm / virtual cursor click = real MouseButton Down+Up (≠ activate()/trigger bind).
  GamepadExtra::noteSoftPointerActivity();
  bool hit = m_paneManager.sendInputEvent(MouseButtonDownEvent{MouseButton::Left, windowPos});
  m_paneManager.sendInputEvent(MouseButtonUpEvent{MouseButton::Left, windowPos});
  if (hit)
    return true;
  return overlayClick(windowPos, MouseButton::Left);
}

bool MainInterface::gamepadConfirmFocusedButton() {
  if (!gamepadMenusOpen())
    return false;
  if (!m_gamepadFocusWidget) {
    // Seed focus then confirm.
    if (!gamepadNavigateButtons(Vec2F(0, -1)))
      return false;
  }
  // Ensure the focused widget still belongs to the top pane.
  auto top = m_paneManager.topPane({PaneLayer::Window, PaneLayer::ModalWindow});
  if (!top || !m_gamepadFocusWidget)
    return false;
  List<Widget*> focusables;
  collectFocusables(top.get(), focusables);
  gamepadFocusForNavigation(m_gamepadFocusWidget, focusables);
  if (!m_gamepadFocusWidget || !focusables.contains(m_gamepadFocusWidget)) {
    m_gamepadFocusWidget = nullptr;
    return false;
  }
  Vec2F center = Vec2F(m_gamepadFocusWidget->screenBoundRect().center()) * interfaceScale();
  bool clicked = gamepadPointerLeftClick(center);
  // The click can dismiss and release the focused widget.
  dropGamepadFocusUnlessInPanes(m_gamepadFocusWidget, m_paneManager);
  return clicked;
}

bool MainInterface::gamepadCloseOrEscape() {
  // Clear while the pane is still displayed. Dismiss can release the widget.
  gamepadClearHudFocus();
  if (auto top = m_paneManager.topPane({PaneLayer::Window, PaneLayer::ModalWindow})) {
    m_paneManager.dismissPane(top);
    return true;
  }
  m_paneManager.toggleRegisteredPane(MainInterfacePanes::EscapeDialog);
  return true;
}

void MainInterface::gamepadClearHudFocus() {
  dropGamepadFocusUnlessInPanes(m_gamepadFocusWidget, m_paneManager);
  clearMenuFocusVisual(m_gamepadFocusWidget);
  m_gamepadFocusWidget = nullptr;
}

bool MainInterface::gamepadToggleChat() {
  if (m_chat->hasFocus()) {
    m_chat->stopChat();
    return true;
  }
  m_chat->startChat();
  return true;
}

MerchantPanePtr MainInterface::activeMerchantPane() const {
  if (m_paneManager.isDisplayed(m_merchantWindow))
    return m_merchantWindow;
  else
    return {};
}

ContainerPanePtr MainInterface::activeContainerPane() const {
  if (m_containerPane && m_paneManager.isDisplayed(m_containerPane))
    return m_containerPane;
  return {};
}

ContainerInteractorPtr MainInterface::containerInteractor() const {
  return m_containerInteractor;
}

bool MainInterface::dismissMerchantPane() {
  if (!m_merchantWindow || !m_paneManager.isDisplayed(m_merchantWindow))
    return false;
  m_paneManager.dismissPane(m_merchantWindow);
  return true;
}

bool MainInterface::dismissContainerPane() {
  if (!m_containerPane || !m_paneManager.isDisplayed(m_containerPane))
    return false;
  m_paneManager.dismissPane(m_containerPane);
  return true;
}

CraftingPanePtr MainInterface::activeCraftingPane() const {
  if (m_craftingWindow && m_paneManager.isDisplayed(m_craftingWindow))
    return m_craftingWindow;
  if (m_plainCraftingWindow
      && (m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::CraftingPlain)
          || m_paneManager.isDisplayed(m_plainCraftingWindow)))
    return m_plainCraftingWindow;
  return {};
}

bool MainInterface::dismissCraftingPane() {
  // Keep-both: dismiss station pane and registered CraftingPlain independently.
  bool closed = false;
  if (m_craftingWindow && m_craftingWindow != m_plainCraftingWindow
      && m_paneManager.isDisplayed(m_craftingWindow)) {
    m_paneManager.dismissPane(m_craftingWindow);
    closed = true;
  }
  if (m_plainCraftingWindow && m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::CraftingPlain)) {
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::CraftingPlain);
    closed = true;
  } else if (m_plainCraftingWindow && m_paneManager.isDisplayed(m_plainCraftingWindow)) {
    m_paneManager.dismissPane(m_plainCraftingWindow);
    closed = true;
  }
  return closed;
}

bool MainInterface::ensurePlainCraftingOpen() {
  if (m_craftingWindow && m_craftingWindow != m_plainCraftingWindow
      && m_paneManager.isDisplayed(m_craftingWindow))
    m_paneManager.dismissPane(m_craftingWindow);

  if (!m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::CraftingPlain))
    m_paneManager.displayRegisteredPane(MainInterfacePanes::CraftingPlain);

  m_craftingWindow = m_plainCraftingWindow;
  return m_plainCraftingWindow && m_paneManager.isDisplayed(m_plainCraftingWindow);
}

bool MainInterface::handleInputEvent(InputEvent const& event) {
  auto player = m_client->mainPlayer();
  auto inv = player->inventory();
  auto& root = Root::singleton();

  if (auto mouseMove = event.ptr<MouseMoveEvent>())
    m_cursorScreenIPos = Vec2I::round(m_cursorScreenPos = mouseMove->mousePosition);

  // Extra 5: keyboard Extra menu nav (arrows / Tab / Enter) before panes eat keys.
  // Single path: only when Extra preference ON and pad Extra path is inactive
  // (avoid double-step with gamepad.binds D-pad; suppress Steam pad→key when Off).
  // Esc / GuiClose still runs whenever menus are open (OT-285).
  if (auto keyDown = event.ptr<KeyDownEvent>()) {
    bool textCapture = m_chat->hasFocus() || (bool)m_paneManager.keyboardCapturedWidget()
        || textInputActive();
    if (!textCapture && gamepadMenusOpen()) {
      Key key = keyDown->key;
      bool keyboardExtraNav = GamepadExtra::enabled() && !GamepadExtra::active();
      if (keyboardExtraNav) {
        if (key == Key::Up) {
          gamepadNavigateButtons(Vec2F(0, 1));
          return true;
        }
        if (key == Key::Down) {
          gamepadNavigateButtons(Vec2F(0, -1));
          return true;
        }
        if (key == Key::Left) {
          gamepadNavigateButtons(Vec2F(-1, 0));
          return true;
        }
        if (key == Key::Right) {
          gamepadNavigateButtons(Vec2F(1, 0));
          return true;
        }
        if (key == Key::Tab) {
          bool shift = (keyDown->mods & KeyMod::LShift) != KeyMod::NoMod
              || (keyDown->mods & KeyMod::RShift) != KeyMod::NoMod
              || m_guiContext->shiftHeld();
          menuCycleFocus(shift ? -1 : 1);
          return true;
        }
        if (key == Key::Return || key == Key::KeypadEnter) {
          gamepadConfirmFocusedButton();
          return true;
        }
      }
      if (key == Key::Escape
          || m_guiContext->actions(event).contains(InterfaceAction::GuiClose)) {
        gamepadCloseOrEscape();
        return true;
      }
    }
  }

  if (m_paneManager.sendInputEvent(event)) {
    if (!event.is<MouseButtonUpEvent>() && !event.is<KeyUpEvent>())
      return true;
  }

  if (event.is<KeyDownEvent>()) {
    if (m_chat->hasFocus()) {
      if (m_guiContext->actions(event).contains(InterfaceAction::ChatSendLine)) {
        doChat(m_chat->currentChat(), true);
        m_chat->clearCurrentChat();
        m_chat->stopChat();
        return true;
      }
    } else if (!m_paneManager.keyboardCapturedWidget()) {
      Maybe<InventorySlot> swapSlot;

      for (auto action : m_guiContext->actions(event)) {
        switch (action) {
          default:
            break;
          case InterfaceAction::GuiShifting:
            m_guiContext->setShiftHeld(true);
            break;
          case InterfaceAction::ChatBegin:
            m_chat->startChat();
            break;

          case InterfaceAction::InterfaceHideHud:
            m_disableHud = !m_disableHud;
            m_clientCommandProcessor->setHudVisible(!m_disableHud);
            m_performanceSnapshot = {};
            m_performanceNextRead = 0;
            break;

          case InterfaceAction::InterfaceRepeatCommand:
            if (!m_lastCommand.empty())
              doChat(m_lastCommand, false);
            break;

          case InterfaceAction::InterfaceToggleFullscreen:
            m_optionsMenu->toggleFullscreen();
            break;

          case InterfaceAction::InterfaceReload:
            root.reload();
            root.fullyLoad();
            break;

          case InterfaceAction::ChatBeginCommand:
            m_chat->startCommand();
            break;

          case InterfaceAction::InterfaceEscapeMenu:
            // Prefer dismiss-top / Esc semantics when a Window is already open.
            if (gamepadMenusOpen())
              gamepadCloseOrEscape();
            else
              m_paneManager.toggleRegisteredPane(MainInterfacePanes::EscapeDialog);
            break;

          case InterfaceAction::GuiClose:
            // Esc is also InterfaceEscapeMenu. GuiClose runs first (enum order);
            // only dismiss when a Window/Modal is open — idle Esc must reach
            // EscapeMenu to open pause (OT-285 / Extra5 double-fire).
            if (gamepadMenusOpen())
              gamepadCloseOrEscape();
            break;

          case InterfaceAction::InterfaceInventory:
            m_paneManager.toggleRegisteredPane(MainInterfacePanes::Inventory);
            break;

          case InterfaceAction::InterfaceCodex:
            m_paneManager.toggleRegisteredPane(MainInterfacePanes::Codex);
            break;

          case InterfaceAction::InterfaceQuest:
            m_paneManager.toggleRegisteredPane(MainInterfacePanes::QuestLog);
            break;

          case InterfaceAction::InterfaceCrafting:
            togglePlainCraftingWindow();
            break;
        }
      }
    }

    return false;

  } else if (auto keyUp = event.ptr<KeyUpEvent>()) {
    if (m_guiContext->actionsForKey(keyUp->key).contains(InterfaceAction::GuiShifting))
      m_guiContext->setShiftHeld(false);

    return false;

  } else if (auto mouseDown = event.ptr<MouseButtonDownEvent>()) {
    auto mouseButton = mouseDown->mouseButton;
    if (mouseButton >= MouseButton::Left && mouseButton <= MouseButton::Right
    && overlayClick(mouseDown->mousePosition, mouseDown->mouseButton)) {
      return true;
    } else {
      if (mouseButton == MouseButton::Left)
        player->beginPrimaryFire();
      if (mouseButton == MouseButton::Right)
        player->beginAltFire();
      if (mouseButton == MouseButton::Middle)
        player->beginTrigger();
    }
  } else if (auto mouseUp = event.ptr<MouseButtonUpEvent>()) {
    if (mouseUp->mouseButton == MouseButton::Left)
      player->endPrimaryFire();
    if (mouseUp->mouseButton == MouseButton::Right)
      player->endAltFire();
    if (mouseUp->mouseButton == MouseButton::Middle)
      player->endTrigger();
  }

  bool captured = false;

  for (auto& pair : m_canvases)
    captured |= pair.second->sendEvent(event);

  return captured;
}

bool MainInterface::inputFocus() const {
  return (bool)m_paneManager.keyboardCapturedWidget();
}

bool MainInterface::menuNavigationContext() const {
  return inputFocus() || (bool)m_paneManager.topPane({PaneLayer::ModalWindow, PaneLayer::Window});
}

void MainInterface::gamepadSwapCustomBar() {
  if (!m_client)
    return;
  auto player = m_client->mainPlayer();
  if (!player)
    return;
  auto inventory = player->inventory();
  if (!inventory || inventory->customBarGroups() == 0)
    return;
  inventory->setCustomBarGroup((uint8_t)((inventory->customBarGroup() + 1) % inventory->customBarGroups()));
}

void MainInterface::gamepadCycleActionBar(int delta) {
  if (!m_actionBar || delta == 0)
    return;
  m_actionBar->agentCycle(delta);
}


bool MainInterface::textInputActive() const {
  return m_paneManager.keyboardCapturedForTextInput();
}

void MainInterface::updateChatVirtualKeyboardOffset() {
  if (!m_chatBasePositionInitialized) {
    m_chatBasePosition = m_chat->position();
    m_chatBasePositionInitialized = true;
  }

  if (!m_chatRaisedForVirtualKeyboard && !m_virtualKeyboardOpen && m_chat->position() != m_chatBasePosition)
    m_chatBasePosition = m_chat->position();

  if (m_virtualKeyboardOpen && m_chat->hasFocus()) {
    int interfaceWindowHeight = max<int>(1, (int)round((double)windowHeight() / interfaceScale()));
    int targetY = max(m_chatBasePosition[1], interfaceWindowHeight / 2 - m_chat->size()[1] / 2);
    Vec2I raisedPosition = m_chatBasePosition;
    raisedPosition[1] = targetY;
    if (m_chat->position() != raisedPosition)
      m_chat->setPosition(raisedPosition);
    m_chatRaisedForVirtualKeyboard = true;
  } else if (m_chatRaisedForVirtualKeyboard) {
    m_chat->setPosition(m_chatBasePosition);
    m_chatRaisedForVirtualKeyboard = false;
  }
}

void MainInterface::handleInteractAction(InteractAction interactAction) {
  auto assets = Root::singleton().assets();
  auto world = m_client->worldClient();

  if (interactAction.type == InteractActionType::OpenContainer) {
    // If we're currently displaying this container, close it.
    if (m_containerPane && m_containerInteractor->openContainerId() == interactAction.entityId) {
      m_paneManager.dismissPane(m_containerPane);
      return;
    }

    // If we're currently displaying another container, close it before we open.
    if (m_containerPane)
      m_paneManager.dismissPane(m_containerPane);

    auto containerEntity = world->get<ContainerEntity>(interactAction.entityId);
    if (!containerEntity)
      return;

    m_containerInteractor->openContainer(containerEntity);

    bool closeWithInventory = !m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Inventory);
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Inventory);

    m_containerPane = make_shared<ContainerPane>(world, m_client->mainPlayer(), m_containerInteractor);
    m_paneManager.displayPane(PaneLayer::Window, m_containerPane, [this, closeWithInventory](PanePtr const&) {
      if (closeWithInventory)
        m_paneManager.dismissRegisteredPane(MainInterfacePanes::Inventory);
      else {
        m_containerInteractor->closeContainer();
        if (m_containerPane && gamepadFocusInside(m_containerPane.get(), m_gamepadFocusWidget)) {
          clearMenuFocusVisual(m_gamepadFocusWidget);
          m_gamepadFocusWidget = nullptr;
        }
        m_containerPane = {};
      }
    });

    m_paneManager.bringPaneAdjacent(m_paneManager.registeredPane(MainInterfacePanes::Inventory),
        m_containerPane, Root::singleton().assets()->json("/interface.config:bringAdjacentWindowGap").toFloat());
  } else if (interactAction.type == InteractActionType::SitDown) {
    m_client->mainPlayer()->lounge(interactAction.entityId, interactAction.data.toUInt());
  } else if (interactAction.type == InteractActionType::OpenCraftingInterface) {
    if (interactAction.entityId != NullEntityId && !world->entity(interactAction.entityId))
      return;

    openCraftingWindow(interactAction.data, interactAction.entityId);
  } else if (interactAction.type == InteractActionType::OpenSongbookInterface) {
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Songbook);
  } else if (interactAction.type == InteractActionType::OpenNpcCraftingInterface) {
    if (interactAction.entityId != NullEntityId && !world->entity(interactAction.entityId))
      return;
    // wait, this is literally the exact same as OpenCraftingInterface. what the fuck? lol
    openCraftingWindow(interactAction.data, interactAction.entityId);
  } else if (interactAction.type == InteractActionType::OpenMerchantInterface) {
    if (interactAction.entityId != NullEntityId && !world->entity(interactAction.entityId))
      return;

    openMerchantWindow(interactAction.data, interactAction.entityId);
  } else if (interactAction.type == InteractActionType::OpenAiInterface) {
    as<AiInterface>(m_paneManager.registeredPane(MainInterfacePanes::Ai))->setSourceEntityId(interactAction.entityId);
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Ai);
  } else if (interactAction.type == InteractActionType::OpenTeleportDialog) {
    if (m_teleportDialog)
      m_teleportDialog->dismiss();

    if (!m_client->canTeleport())
      return;

    auto currentLocation = TeleportBookmark();

    auto config = assets->fetchJson(interactAction.data);
    if (config.getBool("canBookmark", false)) {
      if (auto entity = world->entity(interactAction.entityId)) {
        if (auto uniqueEntityId = entity->uniqueId()) {
          auto worldTemplate = m_client->worldClient()->currentTemplate();

          String icon, planetName;
          if (m_client->playerWorld().is<ClientShipWorldId>()) {
            icon = "ship";
            planetName = "Player Ship";
          } else if (m_client->playerWorld().is<CelestialWorldId>()) {
            icon = worldTemplate->worldParameters()->typeName;
            planetName = worldTemplate->worldName();
          } else if (m_client->playerWorld().is<InstanceWorldId>()) {
            icon = worldTemplate->worldParameters()->typeName;
            planetName = worldTemplate->worldName();
          } else if (m_client->playerWorld().is<CustomWorldId>()) {
            icon = worldTemplate->worldParameters()->typeName;
            planetName = worldTemplate->worldName();
          } else if (m_client->playerWorld().is<ClientCustomWorldId>()) {
            icon = worldTemplate->worldParameters()->typeName;
            planetName = worldTemplate->worldName();
          } else {
            icon = "default";
            planetName = "???";
          }

          currentLocation = TeleportBookmark {
            {m_client->playerWorld(), SpawnTargetUniqueEntity(*uniqueEntityId)},
            planetName,
            config.getString("bookmarkName", ""),
            icon
          };

          if (!m_client->mainPlayer()->universeMap()->teleportBookmarks().contains(currentLocation) || !config.getBool("canTeleport", true)) {
            auto editBookmarkDialog = make_shared<EditBookmarkDialog>(m_client->mainPlayer()->universeMap());
            editBookmarkDialog->setBookmark(currentLocation);
            m_paneManager.displayPane(PaneLayer::ModalWindow, editBookmarkDialog);
            return;
          }
        }
      }
    }

    if (config.getBool("canTeleport", true)) {
      m_teleportDialog = make_shared<TeleportDialog>(m_client, &m_paneManager, interactAction.data, interactAction.entityId, currentLocation);
      m_paneManager.displayPane(PaneLayer::ModalWindow, m_teleportDialog);
    }
  } else if (interactAction.type == InteractActionType::ShowPopup) {
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Popup);
    m_popupInterface->displayMessage(interactAction.data.getString("message"), interactAction.data.getString("title", ""), interactAction.data.getString("subtitle", ""), interactAction.data.optString("sound"));
  } else if (interactAction.type == InteractActionType::ScriptPane) {
    auto sourceEntity = interactAction.entityId;
    // dismiss if there's already a scriptpane open for this source entity
    if (sourceEntity != NullEntityId && m_interactionScriptPanes.contains(sourceEntity) && m_paneManager.isDisplayed(m_interactionScriptPanes[sourceEntity]))
      m_paneManager.dismissPane(m_interactionScriptPanes[sourceEntity]);

    ScriptPanePtr scriptPane = make_shared<ScriptPane>(m_client, interactAction.data, sourceEntity);
    displayScriptPane(scriptPane, sourceEntity);

  } else if (interactAction.type == InteractActionType::Message) {
    m_client->mainPlayer()->receiveMessage(connectionForEntity(interactAction.entityId),
        interactAction.data.getString("messageType"), interactAction.data.getArray("messageArgs"));
  }
}

void MainInterface::preUpdate(float) {
  dropGamepadFocusUnlessInPanes(m_gamepadFocusWidget, m_paneManager);

  auto player = m_client->mainPlayer();
  if (!m_client->paused())
    player->aim(cursorWorldPosition());

  Set<PlayerBusyState> busyStates;
  if (m_paneManager.topPane({PaneLayer::Window, PaneLayer::ModalWindow}))
    busyStates.add(PlayerBusyState::Menu);
  if (m_chat->hasFocus())
    busyStates.add(PlayerBusyState::Chatting);
  player->setBusyStates(busyStates);
}

void MainInterface::update(float dt) {
  m_paneManager.update(dt);
  m_cursor.update(dt);
  updateChatVirtualKeyboardOffset();

  m_questLogInterface->pollDialog(&m_paneManager);

  if (!m_paneManager.topPane({PaneLayer::ModalWindow}) && m_codexInterface->showNewCodex())
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Codex);

  auto player = m_client->mainPlayer();
  auto cursorWorldPos = cursorWorldPosition();
  if (player->wireToolInUse()) {
    m_paneManager.displayRegisteredPane(MainInterfacePanes::WireInterface);
    player->setWireConnector(m_wireInterface.get());
  } else {
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::WireInterface);
  }

  // update inventory pane items, to know if item slots changed
  m_inventoryWindow->updateItems();

  // update mouseover target
  EntityId newMouseOverTarget = NullEntityId;
  m_stickyTargetingTimer.tick(dt);
  auto mouseoverEntities = m_client->worldClient()->query<DamageBarEntity>(RectF::withCenter(cursorWorldPos, Vec2F(1, 1)), [=](shared_ptr<DamageBarEntity> const& entity) {
      return entity != player
        && entity->damageBar() == DamageBarType::Default
        && (entity->getTeam().type == TeamType::Enemy || entity->getTeam().type == TeamType::PVP)
        && m_client->worldClient()->lightLevel(entity->position()) > 0;
    });
  sortByComputedValue(mouseoverEntities, [&](DamageBarEntityPtr const& a) {
      return m_client->worldClient()->geometry().diff(a->position(), cursorWorldPos).magnitude();
    });
  if (mouseoverEntities.size() > 0) {
    newMouseOverTarget = mouseoverEntities[0]->entityId();
  } else if (m_lastMouseoverTarget == NullEntityId && player->lastDamagedTarget() != NullEntityId && player->timeSinceLastGaveDamage() < m_stickyTargetingTimer.time / 2) {
    if (auto targetEntity = as<DamageBarEntity>(m_client->worldClient()->entity(player->lastDamagedTarget()))) {
      if (targetEntity->damageBar() == DamageBarType::Default && (targetEntity->getTeam().type == TeamType::Enemy || targetEntity->getTeam().type == TeamType::PVP)) {
        newMouseOverTarget = targetEntity->entityId();
      }
    }
  }
  if (newMouseOverTarget != NullEntityId && newMouseOverTarget != m_lastMouseoverTarget) {
    m_lastMouseoverTarget = newMouseOverTarget;
    m_portraitScale = 0;
    m_stickyTargetingTimer.reset();
  }

  if (m_stickyTargetingTimer.ready())
    m_lastMouseoverTarget = NullEntityId;

  // special damage bar entities
  auto barConfig = Root::singleton().assets()->json("/interface.config:specialDamageBar");
  size_t maxBars = barConfig.getUInt("maxCount",10);

  for (auto it = m_specialDamageBars.begin(); it != m_specialDamageBars.end();) {
    auto& bar = *it;
    auto damageBarEntity = as<DamageBarEntity>(m_client->worldClient()->entity(bar.first));
    if (damageBarEntity && damageBarEntity->damageBar() == DamageBarType::Special) {
      float targetHealth = damageBarEntity->health() / damageBarEntity->maxHealth();
      float fillSpeed = 1.0f / barConfig.getFloat("fillTime");
      if (abs(targetHealth - bar.second) < fillSpeed * dt)
        bar.second = targetHealth;
      else
        bar.second += copysign(1.0f, targetHealth - bar.second) * fillSpeed * dt;

      it++;
    } else {
      it = m_specialDamageBars.erase(it);
    }
  }

  if (m_specialDamageBars.size() < maxBars && m_client->mainPlayer()->inWorld()) {
    List<DamageBarEntityPtr> specialDamageTargets;
    m_client->worldClient()->forAllEntities([&specialDamageTargets](EntityPtr const& entity) {
        if (auto damageBarEntity = as<DamageBarEntity>(entity))
          if (damageBarEntity->damageBar() == DamageBarType::Special)
            specialDamageTargets.append(damageBarEntity);
      });
    sortByComputedValue(specialDamageTargets, [&](DamageBarEntityPtr entity) {
        return m_client->worldClient()->geometry().diff(entity->position(), m_client->mainPlayer()->position());
      });

    for (size_t i = 0; i < specialDamageTargets.size(); i++) {
      auto id = specialDamageTargets[i]->entityId();
      if (!m_specialDamageBars.contains(id)) {
        m_specialDamageBars.add(id,0);
        if (m_specialDamageBars.size() >= maxBars)
          break;
      }
    }
  }

  for (auto const& message : m_client->mainPlayer()->pullQueuedMessages())
    queueMessage(message);

  auto chatHeight = (m_chat->active() && m_chat->visible() > 0.1) ? m_chat->size()[1] : 0;
  m_radioMessagePopup->setChatHeight(chatHeight);
  if (!m_cinematicOverlay || m_cinematicOverlay->completed()) {
    if (m_client->mainPlayer()->interruptRadioMessage())
      m_radioMessagePopup->interrupt();
    if (!m_radioMessagePopup->messageActive()) {
      if (auto radioMessage = m_client->mainPlayer()->pullPendingRadioMessage()) {
        m_radioMessagePopup->setMessage(*radioMessage);
        m_paneManager.displayRegisteredPane(MainInterfacePanes::RadioMessagePopup);
        ChatReceivedMessage message = {
          {MessageContext::RadioMessage},
          ServerConnectionId,
          radioMessage->senderName,
          radioMessage->text,
          Text::stripEscapeCodes(radioMessage->portraitImage.replace("<frame>", "0"))
        };
        m_chat->addMessages({message}, false);
      } else {
        m_paneManager.dismissRegisteredPane(MainInterfacePanes::RadioMessagePopup);
      }
    }

    m_client->mainPlayer()->setInCinematic(false);
  } else {
    m_client->mainPlayer()->setInCinematic(true);
  }

  for (auto const& drop : m_client->mainPlayer()->pullQueuedItemDrops())
    queueItemPickupText(drop);

  m_chat->addMessages(m_client->pullChatMessages());
  for (auto const& result : m_clientCommandProcessor->updatePromises())
    m_chat->addLine(result);

  if (auto worldClient = m_client->worldClient()) {
    if (worldClient->inWorld()) {
      if (auto cinematic = m_client->mainPlayer()->pullPendingCinematic()) {
        if (*cinematic) {
          Json definition;
          try {
            definition = Root::singleton().assets()->fetchJson(cinematic.take());
          } catch (std::exception const& e) {
            Logger::warn("MainInterface: failed to fetch cinematic: {}", e.what());
            definition = Json();
          }
          if (definition.isType(Json::Type::Object)) {
            try {
              m_cinematicOverlay->load(definition);
            } catch (std::exception const& e) {
              Logger::warn("MainInterface: rejected malformed cinematic ({}), stopping overlay", e.what());
              m_cinematicOverlay->stop();
            }
          } else {
            Logger::warn("MainInterface: ignoring non-object cinematic of type {}", (int)definition.type());
            m_cinematicOverlay->stop();
          }
        } else {
          m_cinematicOverlay->stop();
        }
      }
    }
  }

  if (!m_confirmationDialog->isDisplayed()) {
    if (auto confirmation = m_client->mainPlayer()->pullPendingConfirmation()) {
      m_paneManager.displayRegisteredPane(MainInterfacePanes::Confirmation);
      m_confirmationDialog->displayConfirmation(confirmation->first, confirmation->second);
    }
  } else {
    auto confirmationSource = m_confirmationDialog->sourceEntityId();
    if (confirmationSource && !m_client->worldClient()->playerCanReachEntity(*confirmationSource))
      m_confirmationDialog->dismiss();
  }

  if (!m_joinRequestDialog->isDisplayed()) {
    if (auto req = m_queuedJoinRequests.maybeTakeLast()) {
      m_paneManager.displayRegisteredPane(MainInterfacePanes::JoinRequest);
      m_joinRequestDialog->displayRequest(req->first, [req](P2PJoinRequestReply reply) mutable {
          req->second.fulfill(reply);
        });
    }
  }

  for (EntityId id : m_interactionScriptPanes.keys()) {
    if (!m_paneManager.isDisplayed(m_interactionScriptPanes[id])) {
      auto const& scriptPane = m_interactionScriptPanes[id];
      if (gamepadFocusInside(scriptPane.get(), m_gamepadFocusWidget)) {
        clearMenuFocusVisual(m_gamepadFocusWidget);
        m_gamepadFocusWidget = nullptr;
      }
      m_interactionScriptPanes.remove(id);
    }
  }

  if (!m_messages.contains(m_overflowMessage))
    m_messageOverflow = 0;
  unsigned maxMessages = m_messageOverflow == 0 ? m_config->maxMessageCount : m_config->maxMessageCount + 1; // exclude overflow message
  if (m_messages.size() > maxMessages) {
    if (m_messageOverflow == 0) {
      m_messages.prepend(m_overflowMessage);
    }

    m_messageOverflow++;
    m_overflowMessage->message = m_config->overflowMessageText.replace("<count>", toString(m_messageOverflow));
    m_overflowMessage->cooldown = m_config->messageTime;
    if (auto oldest = m_messages.sorted([](GuiMessagePtr a, GuiMessagePtr b) { return a->cooldown < b->cooldown; }).maybeFirst())
      m_overflowMessage->cooldown = oldest.value()->cooldown;

    if (auto bottom = m_messages.filtered([this](GuiMessagePtr m) { return m != m_overflowMessage; }).maybeFirst())
      bottom.value()->cooldown = 0;
  }

  for (auto it = m_messages.begin(); it != m_messages.end();) {
    auto& message = *it;
    message->cooldown -= dt;
    if (message->cooldown < 0)
      it = m_messages.erase(it);
    else
      it++;
  }

  for (auto it = m_itemDropMessages.begin(); it != m_itemDropMessages.end();) {
    auto& message = *it;
    if (message.second.second->cooldown < 0)
      it = m_itemDropMessages.erase(it);
    else
      it++;
  }

  bool playerInWorld = m_client->mainPlayer()->inWorld();
  if (m_cinematicOverlay->completed()) {
    if (m_planetNameTimer.tick(dt)) {
      m_paneManager.dismissRegisteredPane(MainInterfacePanes::PlanetText);
    } else {
      if (playerInWorld) {
        String worldName;
        if (auto worldTemplate = m_client->worldClient()->currentTemplate())
          worldName = worldTemplate->worldName();

        if (!worldName.empty()) {
          m_planetText->parent()->setPosition(m_config->planetNameOffset * (2.f / interfaceScale()));
          m_planetText->setText(strf(m_config->planetNameFormatString.utf8Ptr(), worldName));
          m_paneManager.displayRegisteredPane(MainInterfacePanes::PlanetText);
        }
      }

      Color textColor = Color::White; // probably need to make this jsonable
      float fadeTimer = m_planetNameTimer.timer;
      if (fadeTimer < m_config->planetNameFadeTime)
        textColor.setAlphaF(fadeTimer / m_config->planetNameFadeTime);

      m_planetText->setColor(textColor);
    }
  } else if (!playerInWorld) {
    m_planetNameTimer.reset();
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::PlanetText);
  }

  for (auto& containerResult : m_containerInteractor->pullContainerResults()) {
    if (!m_containerPane || !m_containerPane->giveContainerResult(containerResult)) {
      if (!m_inventoryWindow->giveContainerResult(containerResult)) {
        for (auto item : containerResult) {
          if (m_containerInteractor->containerOpen())
            m_containerInteractor->addToContainer(m_client->mainPlayer()->pickupItems(item));
          else
            m_client->mainPlayer()->giveItem(item);
        }
      }
    }
  }

  if (auto currentQuest = m_client->questManager()->currentQuest()) {
    m_paneManager.displayRegisteredPane(MainInterfacePanes::QuestTracker);
    m_questTracker->setQuest(*currentQuest);
  } else {
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::QuestTracker);
  }

  updateCursor();

  m_nameplatePainter->update(dt, m_client->worldClient(), m_worldPainter->camera(), m_client->worldClient()->interactiveHighlightMode());
  m_questIndicatorPainter->update(dt, m_client->worldClient(), m_worldPainter->camera());

  m_chatBubbleManager->setCamera(m_worldPainter->camera());
  if (auto worldClient = m_client->worldClient()) {
    auto chatActions = worldClient->pullPendingChatActions();

    for (auto& action : chatActions) {
      if (action.is<PortraitChatAction>()) {
        PortraitChatAction& portraitAction = action.get<PortraitChatAction>();

        String name;
        if (auto npc = as<Npc>(worldClient->entity(portraitAction.entity)))
          name = npc->name();

        ChatReceivedMessage message = {
          {MessageContext::World},
          ServerConnectionId,
          Text::stripEscapeCodes(name),
          Text::stripEscapeCodes(portraitAction.text),
          Text::stripEscapeCodes(portraitAction.portrait.replace("<frame>", "0"))};
        m_chat->addMessages({message}, false);
      } else if (action.is<SayChatAction>()) {
        SayChatAction& sayAction = action.get<SayChatAction>();

        if (sayAction.config) {
          if (auto message = sayAction.config.opt("message"))
            m_chat->addMessages({ChatReceivedMessage(*message)}, sayAction.config.getBool("showPane", false));
        }
      }
    }

    m_chatBubbleManager->addChatActions(chatActions);
    m_chatBubbleManager->update(dt, worldClient);
  }

  if (auto container = m_client->worldClient()->get<ContainerEntity>(m_containerInteractor->openContainerId())) {
    if (!m_client->worldClient()->playerCanReachEntity(container->entityId())
        || !container->isInteractive())
      m_containerInteractor->closeContainer();
  }

  for (auto& pair : m_canvases) {
    pair.second->setPosition(Vec2I());
    if (pair.second->ignoreInterfaceScale())
      pair.second->setSize(Vec2I(m_guiContext->windowSize()));
    else
      pair.second->setSize(Vec2I(m_guiContext->windowInterfaceSize()));
    pair.second->update(dt);
  }
}

void MainInterface::renderInWorldElements() {
  if (m_disableHud)
    return;

  m_guiContext->clearTextStyle();
  m_questIndicatorPainter->render();
  m_nameplatePainter->render();
  m_chatBubbleManager->render();
}

void MainInterface::render() {
  if (m_disableHud)
    return;

  m_guiContext->clearTextStyle();
  renderBreath();
  renderMessages();
  renderMonsterHealthBar();
  renderSpecialDamageBar();
  renderMainBar();

  // Extra 8 U1: non-modal "Saving..." at lower-left during consistent world→player flush.
  bool showSaveIndicator = Root::singleton().configuration()->get("opensbShowSaveIndicator").optBool().value(true);
  if (showSaveIndicator && ConsistentStorage::savingIndicatorActive()) {
    m_guiContext->setFontSize(8, interfaceScale());
    m_guiContext->setFontColor(Vec4B(220, 220, 180, 255));
    // renderText scales by interfaceScale — pass interface-space coords.
    m_guiContext->renderText(ConsistentStorage::savingIndicatorText(),
        {Vec2F(8, 12), HorizontalAnchor::LeftAnchor, VerticalAnchor::BottomAnchor});
  }

  // OT-382: compact/debug input OSD (Game Bar soft) — top-left, ¬blocks ACEITA_MIN.
  if (!m_inputOsdLines.empty()) {
    m_guiContext->setFontSize(8, interfaceScale());
    m_guiContext->setFontColor(Vec4B(180, 255, 200, 230));
    float y = (float)m_guiContext->windowSize()[1] / interfaceScale() - 14.0f;
    for (auto const& line : m_inputOsdLines) {
      m_guiContext->renderInterfaceText(line, {Vec2F(8, y), HorizontalAnchor::LeftAnchor, VerticalAnchor::TopAnchor});
      y -= 12.0f;
    }
  }

  RectI screenRect = RectI::withSize(Vec2I(), Vec2I(m_guiContext->windowSize()));
  for (auto& pair : m_canvases)
    pair.second->render(screenRect);

  renderWindows();
  // OT-475: /debug world-thread pie+HUD must sit above panes/tooltips/canvases in overlap.
  // Draw after windows; keep cursor above for pointing.
  renderDebug();
  renderCursor();
}

Vec2F MainInterface::cursorWorldPosition() const {
  return m_worldPainter->camera().screenToWorld(m_cursorScreenPos);
}

Vec2F MainInterface::cursorScreenPosition() const {
  return m_cursorScreenPos;
}

void MainInterface::setCursorScreenPosition(Vec2F const& cursorPos, bool warpMouseCursor) {
  auto clamped = cursorPos.piecewiseClamp(Vec2F(), Vec2F(m_guiContext->windowSize()) - Vec2F(1, 1));
  m_cursorScreenPos = clamped;
  m_cursorScreenIPos = Vec2I::round(clamped);
  if (warpMouseCursor)
    m_guiContext->applicationController()->setCursorPosition(m_cursorScreenIPos);
}

void MainInterface::setStickBolinhaScreenPos(Maybe<Vec2F> screenPos) {
  if (!screenPos) {
    m_stickBolinhaScreenPos = {};
    return;
  }
  m_stickBolinhaScreenPos = screenPos->piecewiseClamp(Vec2F(), Vec2F(m_guiContext->windowSize()) - Vec2F(1, 1));
}

Maybe<Vec2F> MainInterface::stickBolinhaScreenPos() const {
  return m_stickBolinhaScreenPos;
}

void MainInterface::setInputOsdLines(StringList lines) {
  m_inputOsdLines = std::move(lines);
}

void MainInterface::setControllerLookActive(bool active) {
  m_controllerLookActive = active;
}

void MainInterface::setVirtualKeyboardOpen(bool open) {
  m_virtualKeyboardOpen = open;
}

bool MainInterface::isDebugDisplayed() {
  return m_clientCommandProcessor->debugDisplayEnabled()
      || m_clientCommandProcessor->threadPanelEnabled()
      || m_clientCommandProcessor->sectorHeatMapEnabled();
}

void MainInterface::doChat(String const& chat, bool addToHistory) {
  if (chat.empty())
    return;

  if (chat.beginsWith("/")) {
    m_lastCommand = chat;

    for (auto const& result : m_clientCommandProcessor->handleCommand(chat, true))
      m_chat->addLine(result);
  } else {
    m_client->sendChat(chat, m_chat->sendMode());
  }

  if (addToHistory)
    m_chat->addHistory(chat);
}

void MainInterface::queueMessage(String const& message, Maybe<float> cooldown, float spring) {
  auto guiMessage = make_shared<GuiMessage>(message, cooldown.value(m_config->messageTime), spring);
  m_messages.append(guiMessage);
}

void MainInterface::queueMessage(String const& message) {
  queueMessage(message, m_config->messageTime, 0.0f);
}

void MainInterface::queueJoinRequest(pair<String, RpcPromiseKeeper<P2PJoinRequestReply>> request)
{
  m_queuedJoinRequests.push_back(request);
}

void MainInterface::queueItemPickupText(ItemPtr const& item) {
  auto descriptor = item->descriptor();
  if (m_itemDropMessages.contains(descriptor.singular())) {
    auto countMessPair = m_itemDropMessages.get(descriptor.singular());
    auto newCount = item->count() + countMessPair.first;
    auto message = countMessPair.second;
    message->message = strf("{} - {}", item->friendlyName(), newCount);
    message->cooldown = m_config->messageTime;
    m_itemDropMessages[descriptor.singular()] = {newCount, message};
  } else {
    auto message = make_shared<GuiMessage>(strf("{} - {}", item->friendlyName(), item->count()), m_config->messageTime);
    m_messages.append(message);
    m_itemDropMessages[descriptor.singular()] = {item->count(), message};
  }
}

bool MainInterface::fixedCamera() const {
  return m_clientCommandProcessor->fixedCameraEnabled();
}

bool MainInterface::hudVisible() const {
  return !m_disableHud;
}

void MainInterface::setHudVisible(bool visible) {
  m_disableHud = !visible;
  m_clientCommandProcessor->setHudVisible(visible);
  m_performanceSnapshot = {};
  m_performanceNextRead = 0;
}

void MainInterface::warpToOrbitedWorld(bool deploy) {
  if (m_client->canBeamDown(deploy)) {
    if (deploy)
      m_client->warpPlayer(WarpAlias::OrbitedWorld, true, "deploy", true);
    else
      m_client->warpPlayer(WarpAlias::OrbitedWorld, true, "beam");
    return;
  }
  m_guiContext->playAudio("/sfx/interface/clickon_error.ogg");
}

void MainInterface::warpToOwnShip() {
  if (m_client->canBeamUp()) {
    warpTo(WarpAlias::OwnShip);
  } else {
    m_guiContext->playAudio("/sfx/interface/clickon_error.ogg");
  }
}

void MainInterface::warpTo(WarpAction const& warpAction) {
  if (m_client->beamUpRule() == BeamUpRule::AnywhereWithWarning) {
    if (m_confirmationDialog->isDisplayed())
      m_confirmationDialog->dismiss();

    m_paneManager.displayRegisteredPane(MainInterfacePanes::Confirmation);
    m_confirmationDialog->displayConfirmation("/interface/windowconfig/beamupconfirmation.config", [this, warpAction] (Widget*) {
        m_client->warpPlayer(warpAction, true, "beam");
      }, [](Widget*) {});
  } else {
    m_client->warpPlayer(warpAction, true, "beam");
  }
}

CanvasWidgetPtr MainInterface::fetchCanvas(String const& canvasName, bool ignoreInterfaceScale) {
  CanvasWidgetPtr canvas;

  if (auto canvasPtr = m_canvases.ptr(canvasName))
    canvas = *canvasPtr;
  else {
    m_canvases.emplace(canvasName, canvas = make_shared<CanvasWidget>());
    canvas->setPosition(Vec2I());
    if (ignoreInterfaceScale)
      canvas->setSize(Vec2I(m_guiContext->windowSize()));
    else
      canvas->setSize(Vec2I(m_guiContext->windowInterfaceSize()));
  }

  canvas->setIgnoreInterfaceScale(ignoreInterfaceScale);
  return canvas;
}

ClientCommandProcessorPtr MainInterface::commandProcessor() const {
  return m_clientCommandProcessor;
}

// For when the player swaps characters. We need to completely reload ScriptPanes,
// because a lot of ScriptPanes do not expect the character to suddenly change and may break or spill data over.
void MainInterface::takeScriptPanes(List<ScriptPaneInfo>& out) {
  m_paneManager.dismissWhere([&](PanePtr const& pane) {
    if (auto scriptPane = as<ScriptPane>(pane)) {
      if (scriptPane->isDismissed())
        return false;
      auto sourceEntityId = scriptPane->sourceEntityId();
      if (gamepadFocusInside(scriptPane.get(), m_gamepadFocusWidget)) {
        clearMenuFocusVisual(m_gamepadFocusWidget);
        m_gamepadFocusWidget = nullptr;
      }
      m_interactionScriptPanes.remove(sourceEntityId);
      auto& info = out.emplaceAppend();
      info.scriptPane = scriptPane;
      info.config = scriptPane->rawConfig();
      info.sourceEntityId = sourceEntityId;
      info.visible = scriptPane->visibility();
      info.position = scriptPane->relativePosition();

      return true;
    }
    return false;
  });
}

void MainInterface::reviveScriptPanes(List<ScriptPaneInfo>& panes) {
  for (auto& info : panes) { // this is evil and stupid
    info.scriptPane->~ScriptPane();
    new(info.scriptPane.get()) ScriptPane(m_client, info.config, info.sourceEntityId);
    info.scriptPane->setVisibility(info.visible);
    displayScriptPane(info.scriptPane, info.sourceEntityId);
    info.scriptPane->setPosition(info.position);
  }
}

void MainInterface::displayDefaultPanes() {
  m_paneManager.displayRegisteredPane(MainInterfacePanes::ActionBar);
  m_paneManager.displayRegisteredPane(MainInterfacePanes::Chat);
  m_paneManager.displayRegisteredPane(MainInterfacePanes::TeamBar);
  m_paneManager.displayRegisteredPane(MainInterfacePanes::StatusPane);
}

PanePtr MainInterface::createEscapeDialog() {
  auto assets = Root::singleton().assets();

  auto escapeDialog = make_shared<Pane>();
  auto escapeDialogPtr = escapeDialog.get();

  GuiReader escapeDialogReader;
  escapeDialogReader.registerCallback("returnToGame", [escapeDialogPtr](Widget*) {
      escapeDialogPtr->dismiss();
    });
  escapeDialogReader.registerCallback("showOptions", [escapeDialogPtr, this](Widget*) {
      escapeDialogPtr->dismiss();
      m_paneManager.displayRegisteredPane(MainInterfacePanes::Options);
    });
  escapeDialogReader.registerCallback("saveAndQuit", [escapeDialogPtr, this](Widget*) {
      m_state = ReturnToTitle;
      escapeDialogPtr->dismiss();
    });

  escapeDialogReader.construct(assets->json("/interface.config:escapeDialog"), escapeDialogPtr);
  escapeDialog->fetchChild<LabelWidget>("lblversion")->setText(strf("OpenStarbound - {} ({})", StarVersionString, StarArchitectureString));
  return escapeDialog;
}

float MainInterface::interfaceScale() const {
  return m_guiContext->interfaceScale();
}

unsigned MainInterface::windowHeight() const {
  return m_guiContext->windowHeight();
}

unsigned MainInterface::windowWidth() const {
  return m_guiContext->windowWidth();
}

Vec2F MainInterface::mainBarPosition() const {
  return Vec2F(windowWidth(), windowHeight()) - Vec2F(m_config->mainBarSize) * interfaceScale();
}

void MainInterface::renderBreath() {
  auto assets = Root::singleton().assets();
  auto imgMetadata = Root::singleton().imageMetadataDatabase();

  Vec2I breathBarSize = Vec2I(m_guiContext->textureSize("/interface/breath/empty.png")) * interfaceScale();
  Vec2I breathOffset = jsonToVec2I(assets->json("/interface.config:breathPos"));

  Vec2F breathBackgroundCenterPos(windowWidth() * 0.5f + breathOffset[0] * interfaceScale(), windowHeight() - breathOffset[1] * interfaceScale());
  Vec2F breathBarPos = breathBackgroundCenterPos + Vec2F(jsonToVec2I(assets->json("/interface.config:breathBarPos")) * interfaceScale());

  float breath = m_client->mainPlayer()->breath();
  float breathMax = m_client->mainPlayer()->maxBreath();

  size_t blocks = round((10 * breath) / breathMax);

  if (blocks < 10) {
    String breathPath = "/interface/breath/breath.png";
    m_guiContext->drawQuad(breathPath, RectF::withCenter(breathBackgroundCenterPos, Vec2F(imgMetadata->imageSize(breathPath)) * interfaceScale()));
    for (size_t i = 0; i < 10; i++) {
      if (i >= blocks) {
        if (blocks == 0 && Time::monotonicMilliseconds() % 500 > 250)
          m_guiContext->drawQuad("/interface/breath/warning.png", breathBarPos + Vec2F(breathBarSize[0] * i, 0), interfaceScale());
        else
          m_guiContext->drawQuad("/interface/breath/empty.png", breathBarPos + Vec2F(breathBarSize[0] * i, 0), interfaceScale());
      } else {
        m_guiContext->drawQuad("/interface/breath/breathbar.png", breathBarPos + Vec2F(breathBarSize[0] * i, 0), interfaceScale());
      }
    }
  }
}

void MainInterface::renderMessages() {
  if (m_messages.empty())
    return;

  Vec2F totalOffset = {};
  auto imgMetadata = Root::singleton().imageMetadataDatabase();
  unsigned bottomOffset = Root::singleton().configuration()->getPath("inventory.bottomActionBar").optBool().value(false) ? 32 : 0;
  for (auto& message : m_messages) {
    Vec2F hiddenOffset = Vec2F(m_config->messageHiddenOffset);
    Vec2F activeOffset = Vec2F(m_config->messageActiveOffset);
    if (bottomOffset) {
      activeOffset[1] += bottomOffset;
      bottomOffset = 0;
    }
    Vec2F messageOffset = lerp(message->springState, Vec2F(), activeOffset - hiddenOffset);
    totalOffset += messageOffset;
    messageOffset = totalOffset + hiddenOffset;

    Vec2F backgroundCenterPos = Vec2F(windowWidth() * 0.5f + messageOffset[0] * interfaceScale(), messageOffset[1] * interfaceScale());

    Vec2F backgroundTextCenterPos = backgroundCenterPos + Vec2F(m_config->messageTextContainerOffset) * interfaceScale();
    Vec2F messageTextOffset = backgroundTextCenterPos + Vec2F(m_config->messageTextOffset) * interfaceScale();

    if (message->cooldown > m_config->messageHideTime)
      message->springState = (message->springState * m_config->messageWindowSpring + 1.0f) / (m_config->messageWindowSpring + 1.0f);
    else
      message->springState = (message->springState * m_config->messageWindowSpring) / (m_config->messageWindowSpring + 1.0f);

    m_guiContext->drawQuad(m_config->messageTextContainer,
        RectF::withCenter(backgroundTextCenterPos, Vec2F(imgMetadata->imageSize(m_config->messageTextContainer)) * interfaceScale()));

    m_guiContext->setTextStyle(m_config->textStyle);
    m_guiContext->renderText(message->message, {messageTextOffset, HorizontalAnchor::HMidAnchor, VerticalAnchor::VMidAnchor});
  }
}

void MainInterface::renderMonsterHealthBar() {
  auto assets = Root::singleton().assets();
  auto imgMetadata = Root::singleton().imageMetadataDatabase();
  if (m_lastMouseoverTarget != NullEntityId && !m_stickyTargetingTimer.ready()) {
    auto world = m_client->worldClient();

    auto entity = world->entity(m_lastMouseoverTarget);
    auto showDamageEntity = as<DamageBarEntity>(entity);

    if (!showDamageEntity) {
      m_lastMouseoverTarget = NullEntityId;
      return;
    }

    Vec2F backgroundCenterPos = Vec2F(windowWidth() / 2.0f, windowHeight());

    auto container = assets->json("/interface.config:monsterHealth.container").toString();
    auto offset = jsonToVec2F(assets->json("/interface.config:monsterHealth.offset")) * interfaceScale();
    m_guiContext->drawQuad(container, RectF::withCenter(backgroundCenterPos + offset, Vec2F(imgMetadata->imageSize(container) * interfaceScale())));

    auto nameTextOffset = jsonToVec2F(assets->json("/interface.config:monsterHealth.nameTextOffset")) * interfaceScale();
    m_guiContext->setTextStyle(m_config->textStyle);
    m_guiContext->renderText(showDamageEntity->name(), backgroundCenterPos + nameTextOffset);

    auto empty = assets->json("/interface.config:monsterHealth.progressEmpty").toString();
    auto filled = assets->json("/interface.config:monsterHealth.progressFilled").toString();
    auto progressBarOffset = jsonToVec2F(assets->json("/interface.config:monsterHealth.progressBarOffset")) * interfaceScale();
    auto chunks = assets->json("/interface.config:monsterHealth.progressChunks").toInt();
    int blocks = round(showDamageEntity->health() / showDamageEntity->maxHealth() * chunks);
    Vec2F barPos = backgroundCenterPos + progressBarOffset;
    Vec2F barItemOffset = Vec2F(imgMetadata->imageSize(filled)) * interfaceScale();
    barItemOffset[1] = 0;

    m_guiContext->drawQuad(empty, RectF::withSize(backgroundCenterPos + barPos, Vec2F(imgMetadata->imageSize(empty)) * interfaceScale()));

    for (int i = 0; i < blocks; i++)
      m_guiContext->drawQuad(filled, barPos + barItemOffset * i, interfaceScale());

    auto portraitOffset = jsonToVec2F(assets->json("/interface.config:monsterHealth.portraitOffset")) * interfaceScale();
    auto portraitScale = assets->json("/interface.config:monsterHealth.portraitScale").toFloat() * interfaceScale();

    auto portraitScissorRect = jsonToRectF(assets->json("/interface.config:monsterHealth.portraitScissorRect")).scaled(interfaceScale());
    auto rect = portraitScissorRect.translated(backgroundCenterPos + portraitOffset);
    m_guiContext->setInterfaceScissorRect(RectI(RectF(rect).scaled(1.0f / interfaceScale())));
    auto portraitMaxSize = jsonToVec2I(assets->json("/interface.config:monsterHealth.portraitMaxSize"));
    List<Drawable> portrait = showDamageEntity->portrait(PortraitMode::Full);

    auto bounds = Drawable::boundBoxAll(portrait, true);
    if (m_portraitScale == 0)
      m_portraitScale = max<int>(1, ceil(max(bounds.size().x() / portraitMaxSize.x(), bounds.size().y() / portraitMaxSize.y())));
    Drawable::translateAll(portrait, {-bounds.xMin() - (bounds.width() * 0.5f), -bounds.yMin() }); // crop out whitespace, align bottom center
    Drawable::scaleAll(portrait, 1.0f / m_portraitScale);

    for (auto drawable : portrait)
      m_guiContext->drawDrawable(std::move(drawable), backgroundCenterPos + portraitOffset, portraitScale);

    m_guiContext->resetInterfaceScissorRect();
  }
}

void MainInterface::renderSpecialDamageBar() {
  // NOTE: num and i including EVERYTHING will leave empty spaces for nonexistent entities in the list. Shouldn't persist for more than a frame.
  size_t num = m_specialDamageBars.size();
  if (num == 0) return;

  auto assets = Root::singleton().assets();
  auto imgMetadata = Root::singleton().imageMetadataDatabase();

  auto barConfig = assets->json("/interface.config:specialDamageBar");

  // hSpacing should be equivalent to the width of the full bar, plus a bit of spacing
  float hSpacing = barConfig.getFloat("multibarSpacing",jsonToVec2F(barConfig.get("backgroundOffset")).x()*-2.0f) * interfaceScale();

  size_t i = 0;
  float totalWidth = hSpacing*num;
  float maxWidth = std::min(totalWidth,windowWidth()-(barConfig.getFloat("multibarScreenEdgeOffset",20.0f)*interfaceScale()));
  float hScale = maxWidth/totalWidth;//1.0f/num;

  float allOffset = -hSpacing*0.5f*(num-1);
  float center = windowWidth()/2.0f;

  auto background = barConfig.getString("background");
  auto backgroundOffset = jsonToVec2F(barConfig.get("backgroundOffset")) * interfaceScale();
  backgroundOffset.setX(backgroundOffset.x()*hScale);

  auto backgroundImageSize = Vec2F(imgMetadata->imageSize(background)) * interfaceScale();
  backgroundImageSize.setX(backgroundImageSize.x()*hScale);

  auto fill = barConfig.getString("fill");
  auto fillOffset = jsonToVec2F(barConfig.get("fillOffset")) * interfaceScale();
  fillOffset.setX(fillOffset.x()*hScale);

  auto nameOffset = jsonToVec2F(barConfig.get("nameOffset")) * interfaceScale();
  nameOffset.setX(nameOffset.x()*hScale);

  for (auto& bar : m_specialDamageBars) {
      if (auto target = as<DamageBarEntity>(m_client->worldClient()->entity(bar.first))) {

        Vec2F bottomCenter = Vec2F(center + (allOffset + hSpacing*i)*hScale, 0);

        auto screenPos = RectF::withSize(bottomCenter + backgroundOffset, backgroundImageSize);
        m_guiContext->drawQuad(background, screenPos);

        Vec2F size = Vec2F(barConfig.getInt("fillWidth") * bar.second, imgMetadata->imageSize(fill).y());
        size.setX(size.x()*hScale);

        m_guiContext->drawQuad(fill, RectF::withSize(bottomCenter + fillOffset, size * interfaceScale()));

        m_guiContext->setFontColor(jsonToColor(barConfig.get("nameColor")).toRgba());
        m_guiContext->setFontSize(barConfig.getUInt("nameSize"));
        if (auto style = barConfig.get("nameStyle"))
          m_guiContext->setTextStyle(style);
        m_guiContext->renderText(target->name(), TextPositioning(bottomCenter + nameOffset, HorizontalAnchor::HMidAnchor, VerticalAnchor::BottomAnchor));
        m_guiContext->clearTextStyle();
    }
    i++;
  }
}

void MainInterface::renderMainBar() {
  Vec2F barPos = mainBarPosition();

  m_cursorTooltip = {};

  auto assets = Root::singleton().assets();

  Vec2F inventoryButtonPos = barPos + Vec2F(m_config->mainBarInventoryButtonOffset) * interfaceScale();
  if (m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Inventory)) {
    if (overButton(m_config->mainBarInventoryButtonPoly, m_cursorScreenPos)) {
      m_guiContext->drawQuad(m_config->inventoryImageOpenHover, Vec2F(inventoryButtonPos), interfaceScale());
      m_cursorTooltip = assets->json("/interface.config:cursorTooltip.inventoryText").toString();
    } else {
      m_guiContext->drawQuad(m_config->inventoryImageOpen, Vec2F(inventoryButtonPos), interfaceScale());
    }
  } else if (overButton(m_config->mainBarInventoryButtonPoly, m_cursorScreenPos)) {
    if (m_inventoryWindow->containsNewItems())
      m_guiContext->drawQuad(m_config->inventoryImageGlowHover, Vec2F(inventoryButtonPos), interfaceScale());
    else
      m_guiContext->drawQuad(m_config->inventoryImageHover, Vec2F(inventoryButtonPos), interfaceScale());
    m_cursorTooltip = assets->json("/interface.config:cursorTooltip.inventoryText").toString();
  } else {
    if (m_inventoryWindow->containsNewItems())
      m_guiContext->drawQuad(m_config->inventoryImageGlow, Vec2F(inventoryButtonPos), interfaceScale());
    else
      m_guiContext->drawQuad(m_config->inventoryImage, Vec2F(inventoryButtonPos), interfaceScale());
  }

  auto drawStateButton = [this](MainInterfacePanes paneType, Vec2F pos, PolyI poly,
      String image, String hoverImage, String openImage, String hoverOpenImage, String toolTip) {
    if (m_paneManager.registeredPaneIsDisplayed(paneType)) {
      if (overButton(poly, m_cursorScreenPos)) {
        m_guiContext->drawQuad(hoverOpenImage, pos, interfaceScale());
        m_cursorTooltip = toolTip;
      } else {
        m_guiContext->drawQuad(openImage, pos, interfaceScale());
      }
    } else if (overButton(poly, m_cursorScreenPos)) {
      m_guiContext->drawQuad(hoverImage, pos, interfaceScale());
      m_cursorTooltip = toolTip;
    } else {
      m_guiContext->drawQuad(image, pos, interfaceScale());
    }
  };

  Vec2F craftButtonPos = barPos + Vec2F(m_config->mainBarCraftButtonOffset) * interfaceScale();
  drawStateButton(MainInterfacePanes::CraftingPlain,
      craftButtonPos,
      m_config->mainBarCraftButtonPoly,
      m_config->craftImage,
      m_config->craftImageHover,
      m_config->craftImageOpen,
      m_config->craftImageOpenHover,
      assets->json("/interface.config:cursorTooltip.craftingText").toString());

  Vec2F codexButtonPos = barPos + Vec2F(m_config->mainBarCodexButtonOffset) * interfaceScale();
  drawStateButton(MainInterfacePanes::Codex,
      codexButtonPos,
      m_config->mainBarCodexButtonPoly,
      m_config->codexImage,
      m_config->codexImageHover,
      m_config->codexImageOpen,
      m_config->codexImageHoverOpen,
      assets->json("/interface.config:cursorTooltip.codexText").toString());

  Vec2F mmUpgradeButtonPos = barPos + Vec2F(m_config->mainBarMmUpgradeButtonOffset) * interfaceScale();
  if (m_client->mainPlayer()->inventory()->essentialItem(EssentialItem::BeamAxe)) {
    drawStateButton(MainInterfacePanes::MmUpgrade,
        mmUpgradeButtonPos,
        m_config->mainBarMmUpgradeButtonPoly,
        m_config->mmUpgradeImage,
        m_config->mmUpgradeImageHover,
        m_config->mmUpgradeImageOpen,
        m_config->mmUpgradeImageHoverOpen,
        assets->json("/interface.config:cursorTooltip.mmUpgradeText").toString());
  } else {
    drawStateButton(MainInterfacePanes::MmUpgrade,
        mmUpgradeButtonPos,
        m_config->mainBarMmUpgradeButtonPoly,
        m_config->mmUpgradeImageDisabled,
        m_config->mmUpgradeImageDisabled,
        m_config->mmUpgradeImageDisabled,
        m_config->mmUpgradeImageDisabled,
        assets->json("/interface.config:cursorTooltip.disabledText").toString());
  }

  Vec2F collectionsButtonPos = barPos + Vec2F(m_config->mainBarCollectionsButtonOffset) * interfaceScale();
  drawStateButton(MainInterfacePanes::Collections,
    collectionsButtonPos,
    m_config->mainBarCollectionsButtonPoly,
    m_config->collectionsImage,
    m_config->collectionsImageHover,
    m_config->collectionsImageOpen,
    m_config->collectionsImageHoverOpen,
    assets->json("/interface.config:cursorTooltip.collectionsText").toString());

  // when the player can't deploy or beam, show the deploy button disabled
  // when the player can beam up they can't deploy down, show beaming up button in deploy button's place
  // when the player can only deploy, only show deploy button
  // when the player can deploy or beam down, show both buttons

  Vec2F deployButtonPos(Vec2F(barPos) + Vec2F(m_config->mainBarDeployButtonOffset) * interfaceScale());
  if (m_client->canBeamUp()) {
    if (overButton(m_config->mainBarDeployButtonPoly, m_cursorScreenPos)) {
      m_guiContext->drawQuad(m_config->beamUpImageHover, deployButtonPos, interfaceScale());
      m_cursorTooltip = assets->json("/interface.config:cursorTooltip.beamUpText").toString();
    } else {
      m_guiContext->drawQuad(m_config->beamUpImage, deployButtonPos, interfaceScale());
    }
  } else if (m_client->canBeamDown(true)) {
    if (overButton(m_config->mainBarDeployButtonPoly, m_cursorScreenPos)) {
      m_guiContext->drawQuad(m_config->deployImageHover, deployButtonPos, interfaceScale());
      m_cursorTooltip = assets->json("/interface.config:cursorTooltip.deployText").toString();
    } else {
      m_guiContext->drawQuad(m_config->deployImage, deployButtonPos, interfaceScale());
    }
  } else {
    m_guiContext->drawQuad(m_config->deployImageDisabled, deployButtonPos, interfaceScale());
  }

  Vec2F beamButtonPos(Vec2F(barPos) + Vec2F(m_config->mainBarBeamButtonOffset) * interfaceScale());
  if (m_client->canBeamDown()) {
    if (overButton(m_config->mainBarBeamButtonPoly, m_cursorScreenPos)) {
      m_guiContext->drawQuad(m_config->beamDownImageHover, beamButtonPos, interfaceScale());
      m_cursorTooltip = assets->json("/interface.config:cursorTooltip.beamDownText").toString();
    } else {
      m_guiContext->drawQuad(m_config->beamDownImage, beamButtonPos, interfaceScale());
    }
  }

  Vec2F questLogButtonPos = barPos + Vec2F(m_config->mainBarQuestLogButtonOffset) * interfaceScale();
  drawStateButton(MainInterfacePanes::QuestLog,
      questLogButtonPos,
      m_config->mainBarQuestLogButtonPoly,
      m_config->questLogImage,
      m_config->questLogImageHover,
      m_config->questLogImageOpen,
      m_config->questLogImageHoverOpen,
      assets->json("/interface.config:cursorTooltip.questsText").toString());
}

void MainInterface::renderWindows() {
  m_paneManager.render();
}

void MainInterface::renderDebug() {
  if (!isDebugDisplayed()) {
    m_performanceSnapshot = {};
    m_performanceNextRead = 0;
    SpatialLogger::clear();
    m_debugTextRect = RectF::null();
    LogMap::clear();
    SpatialLogger::setObserved(false);
    return;
  }
  SpatialLogger::setObserved(true);

  // Prepare LogMap + performance sample first; draw HUD overlays *after*
  // SpatialLogger so /sectors grid (and other world/screen debug strokes)
  // cannot cover World thread time / threads / heatmap panels.
  bool drawDebugHud = m_clientCommandProcessor->debugHudEnabled()
      && m_clientCommandProcessor->debugDisplayEnabled()
      && !m_clientCommandProcessor->threadPanelEnabled();

  List<String> formatted;
  float debugVerticalShift = 0.0f;
  if (drawDebugHud) {
    m_guiContext->setTextStyle(m_config->debugTextStyle);
    m_guiContext->setLineSpacing(0.5f);

    bool clearMap = m_debugMapClearTimer.wrapTick();
    auto logMapValues = LogMap::getValues();
    if (clearMap)
      LogMap::clear();

    formatted.reserve(logMapValues.size());

    int counter = 0;
    for (auto const& pair : logMapValues) {
      TextPositioning positioning = { Vec2F(m_config->debugOffset[0], windowHeight() - m_config->debugOffset[1] - m_config->textStyle.fontSize * interfaceScale() * counter++) };
      String& text = formatted.emplace_back(strf("{}^lightgray;:^green,set; {}", pair.first, pair.second));
      m_debugTextRect.combine(m_guiContext->determineTextSize(text, positioning).padded(m_config->debugBackgroundPad));
    }

    // Center the measured block, including font bounds and background padding.
    debugVerticalShift = m_debugTextRect.isNull() ? 0.0f
        : windowHeight() / 2.0f - m_debugTextRect.center()[1];
    if (!m_debugTextRect.isNull())
      m_debugTextRect.translate(Vec2F(0, debugVerticalShift));

    auto worldId = printWorldId(m_client->clientContext()->playerWorldId());
    if (m_performanceSnapshot && m_performanceSnapshot->worldId != worldId) {
      m_performanceSnapshot = {};
      m_performanceNextRead = 0;
    }
    double now = Time::monotonicTime();
    if (now >= m_performanceNextRead) {
      m_performanceNextRead = now + 0.25;
      m_performanceSnapshot = WorldPerformanceOverlay::latest(worldId);
    }
  } else {
    m_performanceSnapshot = {};
    m_performanceNextRead = 0;
  }

  auto const& camera = m_worldPainter->camera();

  bool clearSpatial = m_debugSpatialClearTimer.wrapTick();

  for (auto const& line : SpatialLogger::getLines("world", clearSpatial)) {
    Vec2F begin = camera.worldToScreen(line.begin);
    Vec2F end = camera.worldGeometry().diff(line.end, line.begin) * camera.pixelRatio() * TilePixels + begin;
    m_guiContext->drawLine(begin, end, line.color, 1);
  }

  for (auto const& line : SpatialLogger::getLines("screen", clearSpatial))
    m_guiContext->drawLine(Vec2F(line.begin), Vec2F(line.end), line.color, 1);

  for (auto const& point : SpatialLogger::getPoints("world", clearSpatial)) {
    auto position = camera.worldToScreen(point.position);
    m_guiContext->drawLine(position + Vec2F(-2, -2), position + Vec2F(-2, 2), point.color, 1);
    m_guiContext->drawLine(position + Vec2F(-2, 2), position + Vec2F(2, 2), point.color, 1);
    m_guiContext->drawLine(position + Vec2F(2, 2), position + Vec2F(2, -2), point.color, 1);
    m_guiContext->drawLine(position + Vec2F(2, -2), position + Vec2F(-2, -2), point.color, 1);
  }

  for (auto const& point : SpatialLogger::getPoints("screen", clearSpatial)) {
    auto position = point.position;
    m_guiContext->drawLine(position + Vec2F(-2, -2), position + Vec2F(-2, 2), point.color, 1);
    m_guiContext->drawLine(position + Vec2F(-2, 2), position + Vec2F(2, 2), point.color, 1);
    m_guiContext->drawLine(position + Vec2F(2, 2), position + Vec2F(2, -2), point.color, 1);
    m_guiContext->drawLine(position + Vec2F(2, -2), position + Vec2F(-2, -2), point.color, 1);
  }

  m_guiContext->setTextStyle(m_config->debugTextStyle);

  for (auto const& logText : SpatialLogger::getText("world", clearSpatial)) {
    m_guiContext->setFontColor(logText.color);
    m_guiContext->renderText(logText.text.utf8Ptr(), camera.worldToScreen(logText.position));
  }

  for (auto const& logText : SpatialLogger::getText("screen", clearSpatial)) {
    m_guiContext->setFontColor(logText.color);
    m_guiContext->renderText(logText.text.utf8Ptr(), logText.position);
  }
  m_guiContext->clearTextStyle();

  // HUD overlays above SpatialLogger (sector grid + other debug strokes).
  if (drawDebugHud) {
    m_guiContext->setTextStyle(m_config->debugTextStyle);
    m_guiContext->setLineSpacing(0.5f);
    if (!m_debugTextRect.isNull()) {
      RenderQuad& quad = m_guiContext->renderer()->immediatePrimitives()
        .emplace_back(std::in_place_type_t<RenderQuad>(), m_debugTextRect, m_config->debugBackgroundColor.toRgba(), 0.0f).get<RenderQuad>();

      quad.b.color[3] = quad.c.color[3] = 0;
    }
    m_debugTextRect = RectF::null();

    for (size_t index = 0; index != formatted.size(); ++index) {
      TextPositioning positioning = { Vec2F(m_config->debugOffset[0], windowHeight() - m_config->debugOffset[1] - m_config->textStyle.fontSize * interfaceScale() * index + debugVerticalShift) };
      m_guiContext->renderText(formatted[index], positioning);
    }
    renderPerformance();
  }

  if (m_clientCommandProcessor->threadPanelEnabled())
    renderThreads();

  if (m_clientCommandProcessor->sectorHeatMapEnabled())
    renderSectorHeatMap();
}

void MainInterface::renderPerformance() {
  // Soft-cite: WorldPerformanceOverlay pie (Generation slice + queuedSectors).
  // Focus ORDER: shift left + widen so Gen queue / tick bars are not clipped.
  // DenseUint32 OFF. Compact + honest labels — queue ≠ "loading entities".
  // sector-perf-parity: optional region-owner busy lines below WT pie (stubs Npc…).
  auto regionOwners = m_performanceSnapshot
      ? RegionOwnerThreadOverlay::latest(m_performanceSnapshot->worldId)
      : std::vector<RegionOwnerThreadSnapshot>{};
  float width = min(560.0f, max(1.0f, windowWidth() - 96.0f));
  size_t generationThreadRows = 0;
  if (m_performanceSnapshot)
    generationThreadRows = min<size_t>(m_performanceSnapshot->generationMetrics.threadQueues.size(), 3);
  float panelHeight = 300.0f + 80.0f + generationThreadRows * 16.0f
      + (regionOwners.empty() ? 0.0f : 16.0f + min<size_t>(regionOwners.size(), 4) * 16.0f);
  float left = max(16.0f, windowWidth() - width - 72.0f);
  float right = left + width;
  float top = min(panelHeight + 16.0f, windowHeight() - 10.0f);
  m_guiContext->drawQuad(RectF::withSize(Vec2F(left, top - panelHeight), Vec2F(width, panelHeight)),
      Vec4B{12, 18, 28, 205});
  m_guiContext->setTextStyle(m_config->debugTextStyle);
  m_guiContext->setFontColor(Vec4B{235, 240, 245, 255});
  m_guiContext->renderText("World thread time (local)", TextPositioning{Vec2F(left + 10, top - 18)});

  if (!m_performanceSnapshot) {
    m_guiContext->renderText("Waiting for local world sample...",
        TextPositioning{Vec2F(left + 10, top - 42)});
    return;
  }

  auto const& sample = *m_performanceSnapshot;
  // Title rename only for slice names: Generation = stage wall time, not entity load.
  static std::array<char const*, WorldPerformanceCategoryCount> const names{{
    "NPCs", "Objects", "Other entities", "World scripts",
    "Sector gen", "Storage", "Other", "Idle"
  }};
  static std::array<Vec4B, WorldPerformanceCategoryCount> const colors{{
    Vec4B{241, 113, 96, 255}, Vec4B{244, 174, 73, 255},
    Vec4B{220, 212, 89, 255}, Vec4B{181, 112, 226, 255},
    Vec4B{100, 180, 247, 255}, Vec4B{75, 202, 186, 255},
    Vec4B{166, 177, 192, 255}, Vec4B{80, 88, 103, 255}
  }};
  auto& cache = m_performanceCache;
  if (cache.capturedAt != sample.capturedAt || cache.worldId != sample.worldId
      || cache.windowWidth != windowWidth() || cache.windowHeight != windowHeight()) {
    cache = {};
    cache.capturedAt = sample.capturedAt;
    cache.worldId = sample.worldId;
    cache.windowWidth = windowWidth();
    cache.windowHeight = windowHeight();
    double total = sample.busySeconds + sample.idleSeconds;
    Vec2F center(left + 58.0f, top - 88.0f);
    double angle = -1.5707963267948966;
    for (size_t category = 0; category < WorldPerformanceCategoryCount; ++category) {
      double fraction = total > 0 ? sample.seconds[category] / total : 0;
      double end = angle + fraction * 6.283185307179586;
      int segments = max(1, (int)std::ceil(fraction * 64));
      for (int segment = 0; segment < segments && fraction > 0; ++segment) {
        double a = angle + (end - angle) * segment / segments;
        double b = angle + (end - angle) * (segment + 1) / segments;
        Vec2F first(center[0] + 46.0f * std::cos(a), center[1] + 46.0f * std::sin(a));
        Vec2F second(center[0] + 46.0f * std::cos(b), center[1] + 46.0f * std::sin(b));
        cache.pie.append({center, first, second, colors[category]});
      }
      angle = end;
      // Omit near-zero slices from the legend to avoid a false "many loading" clutter.
      cache.labels[category] = fraction >= 0.005
          ? strf("{} {:4.1f}%", names[category], fraction * 100.0)
          : String();
    }
    cache.tickText = strf("Ticks: {} / {} over {:.1f} ms; peak {:.1f} ms",
        sample.overBudgetTicks, sample.ticks, ServerGlobalTimestep * 1000.0, sample.maximumTickMilliseconds);
    if (sample.detailed) {
      String topName;
      double topTotal = 0;
      for (auto const& entry : sample.slowObjects) {
        if (entry.entityId != NullEntityId && entry.totalMilliseconds > topTotal) {
          topTotal = entry.totalMilliseconds;
          topName = entry.name.empty() ? strf("#{}", entry.entityId) : entry.name;
        }
      }
      cache.slowText = topName.empty()
          ? strf("Slow updates: {} NPCs, {} objects", sample.slowNpcUpdates, sample.slowObjectUpdates)
          : strf("Slow updates: {} NPCs, {} objects; top {}",
                sample.slowNpcUpdates, sample.slowObjectUpdates, topName);
    } else {
      cache.slowText = String("Slow updates: use /debug perf to measure");
    }
    // Queue depth is gen/prefetch backlog — not entity count / "loading".
    cache.queueText = strf("Gen queue: {}  |  overdue>100ms: {}  |  oldest {:.0f} ms",
        sample.queuedSectors, sample.overdueSectors, sample.oldestQueuedMilliseconds);
    cache.queuePeakText = strf("Peak gen queue: {}  |  late completes: {}  |  max wait {:.0f} ms",
        sample.peakQueuedSectors, sample.lateCompletedSectors, sample.maximumQueuedMilliseconds);
    auto const& generation = sample.generationMetrics;
    cache.generationRateText = strf("Gen metrics: window {}  threads {}  peak generating {}  advanced {}  done {}  {:.2f}/s",
        generation.logicalWindow ? "on" : "off", generation.logicalThreads, generation.peakGeneratingThreads,
        generation.sectorsAdvanced, generation.sectorsCompleted, generation.completedPerSecond);
    cache.generationQueueText = strf("Gen threads queue: max depth {}  oldest {:.0f} ms  listed {}",
        generation.maxQueueDepth, generation.oldestQueueAgeMilliseconds, generation.threadQueues.size());
    auto stageAverage = [&](size_t index) {
      return generation.stageSamples[index] ? generation.stageMilliseconds[index] / generation.stageSamples[index] : 0.0;
    };
    cache.generationStageText = strf("Stage ms: base {:.1f}  micro {:.1f}  cave {:.1f}  finalize {:.1f}  sector {:.1f}",
        stageAverage(0), stageAverage(1), stageAverage(2), stageAverage(3),
        generation.sectorSamples ? generation.sectorMilliseconds / generation.sectorSamples : 0.0);
    cache.generationWaitText = strf("Neighbor wait {:.1f} ms / {}  commit {:.1f} ms / {}",
        generation.neighborWaitSamples ? generation.neighborWaitMilliseconds / generation.neighborWaitSamples : 0.0,
        generation.neighborWaitSamples,
        generation.commitSamples ? generation.commitMilliseconds / generation.commitSamples : 0.0,
        generation.commitSamples);
    cache.generationThreadTexts.clear();
    size_t shownThreads = min<size_t>(generation.threadQueues.size(), 3);
    for (size_t i = 0; i < shownThreads; ++i) {
      auto const& row = generation.threadQueues[i];
      cache.generationThreadTexts.append(strf("Thread {},{}  depth {}  oldest {:.0f} ms",
          row.regionX, row.regionY, row.depth, row.oldestAgeMilliseconds));
    }
    float baseline = top - panelHeight + 12.0f;
    float chartHeight = 44.0f;
    float budgetMilliseconds = ServerGlobalTimestep * 1000.0f;
    size_t count = min<uint64_t>(sample.ticks, WorldPerformanceTickHistory);
    for (size_t i = 0; i < count; ++i) {
      size_t index = (sample.ticks - count + i) % WorldPerformanceTickHistory;
      float milliseconds = sample.tickBusyMilliseconds[index];
      float barHeight = min(chartHeight, milliseconds / (budgetMilliseconds * 2.0f) * chartHeight);
      float x = left + 10.0f + i * ((width - 20.0f) / WorldPerformanceTickHistory);
      cache.bars.append({RectF::withSize(Vec2F(x, baseline),
          Vec2F((width - 20.0f) / WorldPerformanceTickHistory - 1.0f, barHeight)),
          milliseconds > budgetMilliseconds ? Vec4B{241, 113, 96, 255} : Vec4B{75, 202, 186, 255}});
    }
  }

  for (auto const& triangle : cache.pie)
    m_guiContext->renderer()->immediatePrimitives().emplace_back(
        std::in_place_type_t<RenderTriangle>(), triangle.center, triangle.first, triangle.second,
        triangle.color, 0.0f);
  size_t labelRow = 0;
  for (size_t category = 0; category < WorldPerformanceCategoryCount; ++category) {
    if (cache.labels[category].empty())
      continue;
    m_guiContext->setFontColor(colors[category]);
    m_guiContext->renderText(cache.labels[category],
        TextPositioning{Vec2F(left + 118.0f, top - 42.0f - labelRow * 16.0f)});
    ++labelRow;
  }

  m_guiContext->setFontColor(Vec4B{235, 240, 245, 255});
  m_guiContext->renderText(cache.tickText, TextPositioning{Vec2F(left + 10, top - 176)});
  m_guiContext->renderText(cache.slowText, TextPositioning{Vec2F(left + 10, top - 192)});
  m_guiContext->renderText(cache.queueText, TextPositioning{Vec2F(left + 10, top - 208)});
  m_guiContext->renderText(cache.queuePeakText, TextPositioning{Vec2F(left + 10, top - 224)});
  m_guiContext->renderText(cache.generationRateText, TextPositioning{Vec2F(left + 10, top - 240)});
  m_guiContext->renderText(cache.generationQueueText, TextPositioning{Vec2F(left + 10, top - 256)});
  m_guiContext->renderText(cache.generationStageText, TextPositioning{Vec2F(left + 10, top - 272)});
  m_guiContext->renderText(cache.generationWaitText, TextPositioning{Vec2F(left + 10, top - 288)});
  float generationBottom = 304.0f;
  for (size_t i = 0; i < cache.generationThreadTexts.size(); ++i) {
    m_guiContext->renderText(cache.generationThreadTexts[i],
        TextPositioning{Vec2F(left + 10, top - 304.0f - i * 16.0f)});
    generationBottom = 320.0f + i * 16.0f;
  }
  if (!regionOwners.empty()) {
    m_guiContext->renderText(strf("Region owners (opt-in): {} — Npc/Object stubs until sector sim",
            regionOwners.size()),
        TextPositioning{Vec2F(left + 10, top - generationBottom)});
    size_t shown = min<size_t>(regionOwners.size(), 4);
    for (size_t i = 0; i < shown; ++i) {
      auto const& row = regionOwners[i];
      double total = row.busySeconds + row.idleSeconds;
      float busyPct = total > 0 ? (float)(row.busySeconds / total * 100.0) : 0.0f;
      m_guiContext->renderText(
          strf("{}  {}  busy {:.0f}%  ticks {}  cmds {}",
              row.name, row.phase, busyPct, row.tickCount, row.appliedCommands),
          TextPositioning{Vec2F(left + 10, top - generationBottom - 16.0f - i * 16.0f)});
    }
  }
  for (auto const& bar : cache.bars)
    m_guiContext->drawQuad(bar.rect, bar.color);
  m_guiContext->drawLine(Vec2F(left + 10.0f, top - panelHeight + 12.0f + 22.0f),
      Vec2F(right - 10.0f, top - panelHeight + 12.0f + 22.0f), Vec4B{245, 245, 245, 180});
}

void MainInterface::renderThreads() {
  double now = Time::monotonicTime();
  auto worldId = printWorldId(m_client->clientContext()->playerWorldId());
  if (now >= m_threadPanelNextRead) {
    auto previous = std::move(m_threadSnapshots);
    auto previousOwners = std::move(m_regionOwnerSnapshots);
    double elapsed = now - m_threadPanelLastRead;
    m_threadSnapshots = WorkerPool::snapshots();
    m_regionOwnerSnapshots = RegionOwnerThreadOverlay::latest(worldId);
    m_threadUtilization.clear();
    for (auto const& current : m_threadSnapshots) {
      float utilization = 0;
      if (elapsed > 0 && current.workers) {
        for (auto const& old : previous) {
          if (old.name == current.name && current.busyMicroseconds >= old.busyMicroseconds) {
            utilization = clamp((float)((current.busyMicroseconds - old.busyMicroseconds)
                / (elapsed * 1000000.0 * current.workers)), 0.0f, 1.0f);
            break;
          }
        }
      }
      m_threadUtilization.push_back(utilization);
    }
    m_regionOwnerUtilization.clear();
    for (auto const& current : m_regionOwnerSnapshots) {
      float utilization = 0;
      if (elapsed > 0) {
        for (auto const& old : previousOwners) {
          if (old.name == current.name && current.busyMicroseconds >= old.busyMicroseconds) {
            utilization = clamp((float)((current.busyMicroseconds - old.busyMicroseconds)
                / (elapsed * 1000000.0)), 0.0f, 1.0f);
            break;
          }
        }
      }
      m_regionOwnerUtilization.push_back(utilization);
    }
    m_threadPanelLastRead = now;
    m_threadPanelNextRead = now + 0.5;
  }

  // Soft-cite: world-thread bar = row0 "Local world thread". Panel docks
  // RIGHT / mid-Y (was centered); tighter rows for readable density.
  // sector-perf-parity: rows 1..R = RegionLocalShadow owners (when published).
  float width = min(520.0f, max(1.0f, windowWidth() - 32.0f));
  float left = max(0.0f, windowWidth() - width - 16.0f);
  float rowHeight = 64.0f;
  size_t regionCount = m_regionOwnerSnapshots.size();
  size_t total = m_threadSnapshots.size() + 1 + regionCount;
  size_t rowsPerPage = max<size_t>(1, (size_t)max(1.0f, (windowHeight() - 80.0f) / rowHeight));
  size_t pages = (total + rowsPerPage - 1) / rowsPerPage;
  size_t page = m_clientCommandProcessor->threadPanelPage() % pages;
  size_t first = page * rowsPerPage;
  size_t last = min(total, first + rowsPerPage);
  float height = 36.0f + (last - first) * rowHeight;
  float top = (windowHeight() + height) / 2.0f;
  m_guiContext->drawQuad(RectF::withSize(Vec2F(left, top - height), Vec2F(width, height)),
      Vec4B{12, 18, 28, 225});
  m_guiContext->setTextStyle(m_config->debugTextStyle);
  m_guiContext->setFontColor(Vec4B{235, 240, 245, 255});
  m_guiContext->renderText(strf("Threads  |  {}/{}  |  /debug threads next",
      page + 1, pages), TextPositioning{Vec2F(left + 10, top - 20)});

  for (size_t index = first; index < last; ++index) {
    float rowTop = top - 32.0f - (index - first) * rowHeight;
    float graphX = left + 10.0f;
    float graphWidth = min(120.0f, max(48.0f, width * 0.22f));
    float textX = graphX + graphWidth + 12.0f;
    m_guiContext->drawQuad(RectF::withSize(Vec2F(left + 6, rowTop - 58), Vec2F(width - 12, 56)),
        Vec4B{32, 42, 56, 225});
    String title, firstLine, secondLine, thirdLine;
    float busyFraction = 0, queueFraction = 0;
    bool dedicatedBar = false;
    if (index == 0) {
      title = "Local world thread";
      if (auto sample = WorldPerformanceOverlay::latest(worldId)) {
        busyFraction = sample->windowSeconds > 0
            ? clamp((float)(sample->busySeconds / sample->windowSeconds), 0.0f, 1.0f) : 0;
        // Peak==0 with queued==0 → empty bar; peak==0 with queued>0 was misleading.
        queueFraction = sample->peakQueuedSectors > 0
            ? clamp((float)sample->queuedSectors / (float)sample->peakQueuedSectors, 0.0f, 1.0f)
            : (sample->queuedSectors > 0 ? 1.0f : 0.0f);
        firstLine = strf("Busy {:.0f}%  ·  ticks {}  ·  over {}",
            busyFraction * 100, sample->ticks, sample->overBudgetTicks);
        secondLine = strf("Gen queue {}  ·  peak {}  ·  oldest {:.0f} ms",
            sample->queuedSectors, sample->peakQueuedSectors, sample->oldestQueuedMilliseconds);
        thirdLine = strf("Longest tick {:.1f} ms", sample->maximumTickMilliseconds);
      } else {
        firstLine = "Waiting for a local world sample";
        secondLine = "Remote server threads unavailable here";
        thirdLine = "";
      }
    } else if (index <= regionCount) {
      auto const& owner = m_regionOwnerSnapshots[index - 1];
      title = owner.name.replace("^", "_").replace("\n", " ").replace("\r", " ");
      busyFraction = m_regionOwnerUtilization[index - 1];
      dedicatedBar = true;
      firstLine = strf("Busy {:.0f}%  ·  {}", busyFraction * 100, owner.phase);
      secondLine = strf("Ticks {}  ·  cmds {}", owner.tickCount, owner.appliedCommands);
      thirdLine = strf("Busy {:.0f} ms  ·  wait {:.0f} ms",
          owner.busyMicroseconds / 1000.0, owner.waitMicroseconds / 1000.0);
    } else {
      auto const& pool = m_threadSnapshots[index - 1 - regionCount];
      // Pool names can originate in mod-defined script threads; avoid markup
      // and line breaks changing the layout of neighboring cards.
      title = pool.name.replace("^", "_").replace("\n", " ").replace("\r", " ");
      busyFraction = m_threadUtilization[index - 1 - regionCount];
      queueFraction = pool.peakQueued ? (float)pool.queued / pool.peakQueued
          : (pool.queued > 0 ? 1.0f : 0.0f);
      dedicatedBar = pool.dedicated;
      firstLine = pool.dedicated
          ? strf("Work {:.0f}%  ·  dedicated", busyFraction * 100)
          : strf("Busy {:.0f}%  ·  active {}/{}",
              busyFraction * 100, pool.active, pool.workers);
      secondLine = pool.dedicated
          ? strf("Calls {}", pool.submitted)
          : strf("Queued {}  ·  peak {}  ·  submitted {}",
              pool.queued, pool.peakQueued, pool.submitted);
      thirdLine = strf("Done {}  ·  work {:.0f} ms",
          pool.completed, pool.busyMicroseconds / 1000.0);
    }
    size_t maxChars = max<size_t>(12, (size_t)max(12.0f, (width - (textX - left) - 12.0f) / 8.0f));
    auto fit = [maxChars](String value) {
      return value.size() > maxChars ? value.substr(0, maxChars - 3) + "..." : value;
    };
    m_guiContext->setFontColor(Vec4B{235, 240, 245, 255});
    m_guiContext->renderText(fit(title), TextPositioning{Vec2F(textX, rowTop - 10)});
    m_guiContext->renderText(fit(firstLine), TextPositioning{Vec2F(textX, rowTop - 24)});
    m_guiContext->renderText(fit(secondLine), TextPositioning{Vec2F(textX, rowTop - 38)});
    if (!thirdLine.empty())
      m_guiContext->renderText(fit(thirdLine), TextPositioning{Vec2F(textX, rowTop - 52)});
    m_guiContext->renderText("Busy", TextPositioning{Vec2F(graphX, rowTop - 10)});
    m_guiContext->drawQuad(RectF::withSize(Vec2F(graphX, rowTop - 24), Vec2F(graphWidth, 11)),
        Vec4B{75, 85, 100, 255});
    m_guiContext->drawQuad(RectF::withSize(Vec2F(graphX, rowTop - 24),
        Vec2F(graphWidth * busyFraction, 11)), Vec4B{75, 202, 186, 255});
    m_guiContext->renderText(dedicatedBar ? "—" : "Queue",
        TextPositioning{Vec2F(graphX, rowTop - 36)});
    m_guiContext->drawQuad(RectF::withSize(Vec2F(graphX, rowTop - 50), Vec2F(graphWidth, 11)),
        Vec4B{75, 85, 100, 255});
    m_guiContext->drawQuad(RectF::withSize(Vec2F(graphX, rowTop - 50),
        Vec2F(graphWidth * clamp(queueFraction, 0.0f, 1.0f), 11)), Vec4B{244, 174, 73, 255});
  }
}

void MainInterface::renderSectorHeatMap() {
  // Extra 1 S1: world-thread load + CPU-tick sector grid (OFF = zero Extra sampling).
  if (!SectorHeatMapExtra::enabled()) {
    m_heatMapGridN = 0;
    m_heatMapHoverCell.reset();
    return;
  }

  auto heatToColor = [](float t) -> Vec4B {
    t = clamp(t, 0.0f, 1.0f);
    // cold teal → mid amber → hot coral
    float r = 40.0f + t * 200.0f;
    float g = 180.0f - t * 90.0f;
    float b = 200.0f - t * 160.0f;
    return Vec4B{(uint8_t)r, (uint8_t)g, (uint8_t)b, 255};
  };
  // Extra1 P4: Missing vs Unloaded share "no heat" paint but distinct gray cues.
  Vec4B const grayMissing{90, 98, 110, 255};
  Vec4B const grayUnloaded{70, 78, 95, 255};

  // Sectors debug window: dock left/right (Extra 4 agent-stable; default right).
  float width = min(480.0f, max(1.0f, windowWidth() - 32.0f));
  float height = min(280.0f, max(1.0f, windowHeight() - 64.0f));
  float left = SectorHeatMapExtra::dock() == SectorHeatMapDock::Left
      ? 16.0f
      : max(0.0f, windowWidth() - width - 16.0f);
  float top = (windowHeight() + height) / 2.0f;
  m_guiContext->drawQuad(RectF::withSize(Vec2F(left, top - height), Vec2F(width, height)),
      Vec4B{12, 18, 28, 230});

  m_guiContext->setTextStyle(m_config->debugTextStyle);
  m_guiContext->setFontColor(Vec4B{235, 240, 245, 255});
  // Title rename only.
  m_guiContext->renderText("Sectors  |  /debug heatmap",
      TextPositioning{Vec2F(left + 10, top - 20)});

  auto view = SectorHeatMapExtra::view();
  bool cpuSelected = view == SectorHeatMapView::CpuTick;
  m_heatMapCpuButton = RectF::withSize(Vec2F(left + 10, top - 48), Vec2F(78, 20));
  m_heatMapQueueButton = RectF::withSize(Vec2F(left + 94, top - 48), Vec2F(56, 20));
  m_guiContext->drawQuad(m_heatMapCpuButton,
      cpuSelected ? Vec4B{32, 72, 68, 220} : Vec4B{40, 48, 60, 200});
  m_guiContext->drawQuad(m_heatMapQueueButton,
      !cpuSelected ? Vec4B{32, 72, 68, 220} : Vec4B{40, 48, 60, 200});
  m_guiContext->setFontColor(cpuSelected ? Vec4B{75, 202, 186, 255} : Vec4B{166, 177, 192, 255});
  m_guiContext->renderText("CPU", TextPositioning{Vec2F(left + 28, top - 38)});
  m_guiContext->setFontColor(!cpuSelected ? Vec4B{75, 202, 186, 255} : Vec4B{166, 177, 192, 255});
  m_guiContext->renderText("Fila", TextPositioning{Vec2F(left + 106, top - 38)});

  float contentTop = top - 56.0f;
  float contentHeight = height - 80.0f;
  float worldWidth = 56.0f;
  float gap = 8.0f;
  float gridLeft = left + 10.0f + worldWidth + gap;
  float gridWidth = width - (gridLeft - left) - 10.0f;

  auto snap = SectorHeatMapExtra::latest();
  float worldLoad = snap ? clamp(snap->worldThreadLoad, 0.0f, 1.0f) : 0.0f;
  // World-thread bar: track + fill (state = busy fraction of ServerGlobalTimestep).
  RectF worldTrack = RectF::withSize(Vec2F(left + 10.0f, contentTop - contentHeight),
      Vec2F(worldWidth, contentHeight));
  m_guiContext->drawQuad(worldTrack, Vec4B{40, 48, 60, 230});
  float fillH = contentHeight * worldLoad;
  m_guiContext->drawQuad(RectF::withSize(Vec2F(left + 10.0f, contentTop - contentHeight),
      Vec2F(worldWidth, fillH)), heatToColor(worldLoad));
  m_guiContext->setFontColor(Vec4B{235, 240, 245, 255});
  m_guiContext->renderText(strf("WT\n{:.0f}%", worldLoad * 100.0f),
      TextPositioning{Vec2F(left + 18.0f, contentTop - 22.0f)});
  m_guiContext->setFontColor(Vec4B{166, 177, 192, 255});
  m_guiContext->renderText(snap ? "live" : "—",
      TextPositioning{Vec2F(left + 18.0f, contentTop - contentHeight + 14.0f)});

  size_t n = snap && snap->gridN ? snap->gridN : SectorHeatMapExtra::gridN();
  if (n < SectorHeatMapExtra::MinGridN)
    n = SectorHeatMapExtra::MinGridN;
  if (n > SectorHeatMapExtra::MaxGridN)
    n = SectorHeatMapExtra::MaxGridN;
  float cellGap = 1.0f;
  float cellW = (gridWidth - cellGap * (n - 1)) / max<size_t>(n, 1);
  float cellH = (contentHeight - cellGap * (n - 1)) / max<size_t>(n, 1);

  // Extra1 P2: persist grid geometry so hover can invert mouse → (x,y).
  m_heatMapGridN = n;
  m_heatMapGridLeft = gridLeft;
  m_heatMapContentTop = contentTop;
  m_heatMapCellW = cellW;
  m_heatMapCellH = cellH;
  m_heatMapCellGap = cellGap;
  m_heatMapHoverCell = heatMapCellAt(m_cursorScreenPos);

  // Extra1 P3: paint scale = p5–p95 over usable metrics (anti-outlier vs raw min/max).
  std::array<float, SectorHeatMapMaxCells> metricSamples{};
  size_t metricSampleCount = 0;
  size_t cellCount = min(n * n, snap ? snap->cells.size() : n * n);
  if (snap) {
    for (size_t i = 0; i < cellCount; ++i) {
      auto const& cell = snap->cells[i];
      float value = 0;
      bool usable = false;
      if (cpuSelected) {
        if (cell.state == SectorHeatMapCellState::Loaded) {
          value = cell.cpuTick;
          usable = true;
        }
      } else if (cell.queueLoad > 0 || cell.state == SectorHeatMapCellState::Loaded) {
        value = cell.queueLoad;
        usable = cell.queueLoad > 0 || cell.state == SectorHeatMapCellState::Loaded;
      }
      if (!usable || metricSampleCount >= metricSamples.size())
        continue;
      metricSamples[metricSampleCount++] = value;
    }
  }
  auto paintSpan = SectorHeatMapExtra::paintPercentileSpan(
      metricSamples.data(), metricSampleCount);
  float metricLo = paintSpan.lo;
  float metricHi = paintSpan.hi;
  bool haveMetric = paintSpan.have;
  float metricSpan = haveMetric ? max(metricHi - metricLo, 1e-9f) : 1.0f;

  for (size_t y = 0; y < n; ++y) {
    for (size_t x = 0; x < n; ++x) {
      float cx = gridLeft + x * (cellW + cellGap);
      float cy = contentTop - cellH - y * (cellH + cellGap);
      Vec4B color = grayMissing;
      size_t idx = y * n + x;
      if (snap && idx < snap->cells.size()) {
        auto const& cell = snap->cells[idx];
        if (cell.state == SectorHeatMapCellState::Unloaded)
          color = grayUnloaded;
        if (cpuSelected) {
          if (cell.state == SectorHeatMapCellState::Loaded && haveMetric)
            color = heatToColor(clamp((cell.cpuTick - metricLo) / metricSpan, 0.0f, 1.0f));
        } else if (cell.queueLoad > 0 && haveMetric) {
          color = heatToColor(clamp((cell.queueLoad - metricLo) / metricSpan, 0.0f, 1.0f));
        } else if (cell.state == SectorHeatMapCellState::Loaded) {
          color = heatToColor(0.0f);
        }
      }
      RectF cellRect = RectF::withSize(Vec2F(cx, cy), Vec2F(cellW, cellH));
      m_guiContext->drawQuad(cellRect, color);
      if (m_heatMapHoverCell && m_heatMapHoverCell->x() == (int)x && m_heatMapHoverCell->y() == (int)y) {
        // Light inset outline for the hovered cell (hover-only; ¬click).
        m_guiContext->drawQuad(RectF::withSize(Vec2F(cx, cy + cellH - 1.0f), Vec2F(cellW, 1.0f)),
            Vec4B{235, 240, 245, 220});
        m_guiContext->drawQuad(RectF::withSize(Vec2F(cx, cy), Vec2F(cellW, 1.0f)),
            Vec4B{235, 240, 245, 220});
        m_guiContext->drawQuad(RectF::withSize(Vec2F(cx, cy), Vec2F(1.0f, cellH)),
            Vec4B{235, 240, 245, 220});
        m_guiContext->drawQuad(RectF::withSize(Vec2F(cx + cellW - 1.0f, cy), Vec2F(1.0f, cellH)),
            Vec4B{235, 240, 245, 220});
      }
    }
  }

  // Extra1 P2: readout from latest() for hovered cell (CPU vs Fila by current view).
  String hoverLine = "hover: —";
  if (m_heatMapHoverCell && snap) {
    size_t hx = (size_t)m_heatMapHoverCell->x();
    size_t hy = (size_t)m_heatMapHoverCell->y();
    size_t idx = hy * n + hx;
    if (idx < snap->cells.size()) {
      auto const& cell = snap->cells[idx];
      char const* stateName = "Missing";
      if (cell.state == SectorHeatMapCellState::Loaded)
        stateName = "Loaded";
      else if (cell.state == SectorHeatMapCellState::Unloaded)
        stateName = "Unloaded";
      if (cpuSelected) {
        if (cell.state == SectorHeatMapCellState::Loaded)
          hoverLine = strf("hover: sx={} sy={} · {} · cpu={:.4f}", cell.sx, cell.sy, stateName, cell.cpuTick);
        else
          hoverLine = strf("hover: sx={} sy={} · {} · cpu=—", cell.sx, cell.sy, stateName);
      } else {
        hoverLine = strf("hover: sx={} sy={} · {} · fila={:.3f}", cell.sx, cell.sy, stateName, cell.queueLoad);
      }
    }
  } else if (m_heatMapHoverCell && !snap) {
    hoverLine = "hover: —";
  }

  m_guiContext->setFontColor(Vec4B{200, 210, 220, 255});
  m_guiContext->renderText(hoverLine, TextPositioning{Vec2F(left + 10, top - height + 28)});
  m_guiContext->setFontColor(Vec4B{166, 177, 192, 255});
  // Extra1 P4: legend names Missing vs Unloaded (hover still shows stateName).
  m_guiContext->renderText(
      strf("cinza=missing · cinza-escuro=unloaded  ·  {}x{}  ·  CPU/Fila  ·  p5–p95 viewport", n, n),
      TextPositioning{Vec2F(left + 10, top - height + 14)});
}

void MainInterface::updateCursor() {
  Maybe<String> cursorOverride = m_actionBar->cursorOverride(m_cursorScreenIPos);

  if (!cursorOverride) {
    if (auto pane = m_paneManager.getPaneAt(m_cursorScreenIPos / interfaceScale())) {
      cursorOverride = cursorOverride.orMaybe(pane->cursorOverride(m_cursorScreenIPos / interfaceScale()));
    } else {
      auto player = m_client->mainPlayer();
      if (auto anchorState = m_client->mainPlayer()->loungingIn()) {
        if (auto loungeable = m_client->worldClient()->get<LoungeableEntity>(anchorState->entityId)) {
          if (auto loungeAnchor = loungeable->loungeAnchor(anchorState->positionIndex))
            cursorOverride = cursorOverride.orMaybe(loungeAnchor->cursorOverride);
        }
      }
      if (!cursorOverride) {
        for (auto item : {player->primaryHandItem(), player->altHandItem()}) {
          if (auto activeItem = as<ActiveItem>(item)) {
            if (auto cursor = activeItem->cursor()) {
              cursorOverride = cursor;
              break;
            }
          } else if (auto inspectionTool = as<InspectionTool>(item)) {
            cursorOverride = String("/cursors/inspect.cursor");
            break;
          }
        }
      }
    }
  }

  if (cursorOverride)
    m_cursor.setCursor(cursorOverride.take());
  else
    m_cursor.resetCursor();
}

void MainInterface::renderCursor() {
  // if we're currently playing a cinematic, we should not render the mouse.
  if (m_cinematicOverlay && !m_cinematicOverlay->completed())
    return m_guiContext->applicationController()->setCursorVisible(false);

  // OT-351: explicit bolinha at stick screen-edge pos (always drawable — ¬rely on OS cursor).
  if (m_stickBolinhaScreenPos && !inputFocus()) {
    m_guiContext->applicationController()->setCursorVisible(false);
    Vec2F c = *m_stickBolinhaScreenPos;
    float s = max(1.0f, interfaceScale());
    float outer = 10.0f * s;
    float inner = 4.0f * s;
    // Soft outer ring + bright core (readable on dark/light tiles).
    m_guiContext->drawQuad(RectF::withCenter(c, Vec2F(outer * 2.0f, outer * 2.0f)), Vec4B(0, 0, 0, 160));
    m_guiContext->drawQuad(RectF::withCenter(c, Vec2F((outer - s) * 2.0f, (outer - s) * 2.0f)), Vec4B(255, 255, 255, 220));
    m_guiContext->drawQuad(RectF::withCenter(c, Vec2F(inner * 2.0f, inner * 2.0f)), Vec4B(80, 220, 255, 255));
    return;
  }

  if (m_controllerLookActive && !inputFocus())
    return m_guiContext->applicationController()->setCursorVisible(false);

  // Extra 5 H-HIDE: R-stick aim yields cursor until mouse move (GamepadExtra latch).
  if (GamepadExtra::aimCursorHidden())
    return m_guiContext->applicationController()->setCursorVisible(false);

  Vec2I cursorPos = m_cursorScreenIPos;
  Vec2I cursorSize = m_cursor.size();
  Vec2I cursorOffset = m_cursor.offset();
  float cursorScale = m_cursor.scale(interfaceScale());
  Drawable cursorDrawable = m_cursor.drawable();

  cursorPos[0] -= cursorOffset[0] * cursorScale;
  cursorPos[1] -= (cursorSize[1] - cursorOffset[1]) * cursorScale;
  // OT-400: with hardwareCursor ON, soft-draw while recent trackpad/mouse use
  // (OS cursor often invisible on Deck trackpad). Idle → soft off; ¬flip Settings.
  bool hardwareCursorOn =
      Root::singleton().configuration()->get("hardwareCursor").optBool().value(true);
  if (GamepadExtra::softPointerActive(hardwareCursorOn)) {
    m_guiContext->applicationController()->setCursorVisible(false);
    m_guiContext->drawDrawable(cursorDrawable, Vec2F(cursorPos), cursorScale);
  } else if (!m_guiContext->trySetCursor(cursorDrawable, cursorOffset, cursorScale)) {
    // After H-HIDE resume: hardware path must re-show OS cursor (FAIL @8378d53d C6).
    m_guiContext->applicationController()->setCursorVisible(false);
    m_guiContext->drawDrawable(cursorDrawable, Vec2F(cursorPos), cursorScale);
  } else {
    m_guiContext->applicationController()->setCursorVisible(true);
  }

  if (m_cursorTooltip) {
    auto assets = Root::singleton().assets();
    auto imgDb = Root::singleton().imageMetadataDatabase();

    auto config = assets->json("/interface.config:cursorTooltip");
    auto backgroundImage = config.getString("background");
    auto rawCursorOffset = jsonToVec2I(config.get("offset"));

    Vec2I tooltipSize = Vec2I(imgDb->imageSize(backgroundImage)) * interfaceScale();
    Vec2I cursorOffset = (Vec2I{0, -m_cursor.size().y()} + rawCursorOffset) * cursorScale;
    Vec2I tooltipOffset = m_cursorScreenIPos + cursorOffset;
    TextStyle textStyle = config.get("textStyle");
    size_t fontSize = config.get("fontSize").toUInt();
    Vec4B fontColor = jsonToColor(config.get("color")).toRgba();

    m_guiContext->drawQuad(backgroundImage, Vec2F(tooltipOffset) + Vec2F(-tooltipSize.x(), 0), interfaceScale());
    m_guiContext->setTextStyle(textStyle);
    m_guiContext->setFontSize(fontSize);
    m_guiContext->setFontColor(fontColor);
    m_guiContext->renderText(*m_cursorTooltip,
        TextPositioning(Vec2F(tooltipOffset) + Vec2F(-tooltipSize.x(), tooltipSize.y()) / 2,
            HorizontalAnchor::HMidAnchor,
            VerticalAnchor::VMidAnchor));
    m_guiContext->clearTextStyle();
  }

  m_cursorItem->setPosition(Vec2I::round(m_cursorScreenPos / interfaceScale() + Vec2F(m_config->inventoryItemMouseOffset)));

  if (auto swapItem = m_client->mainPlayer()->inventory()->swapSlotItem())
    m_cursorItem->setItem(swapItem);
  else
    m_cursorItem->setItem({});

  m_cursorItem->render(RectI::withSize({}, {(int)windowWidth(), (int)windowHeight()}));
  m_guiContext->resetInterfaceScissorRect();
}

bool MainInterface::overButton(PolyI const& buttonPoly, Vec2F const& mousePos) const {
  Vec2F barPos = mainBarPosition();
  PolyF poly(buttonPoly);
  poly.translate(barPos);
  poly.scale(interfaceScale(), Vec2F(barPos));
  return poly.contains(mousePos);
}

bool MainInterface::overHeatMapButton(RectF const& rect, Vec2F const& mousePos) const {
  return !rect.isNull() && rect.contains(mousePos);
}

Maybe<Vec2I> MainInterface::heatMapCellAt(Vec2F const& mousePos) const {
  if (m_heatMapGridN == 0 || m_heatMapCellW <= 0.0f || m_heatMapCellH <= 0.0f)
    return {};

  size_t n = m_heatMapGridN;
  float strideX = m_heatMapCellW + m_heatMapCellGap;
  float strideY = m_heatMapCellH + m_heatMapCellGap;
  float gridWidth = m_heatMapCellW * n + m_heatMapCellGap * (n > 0 ? n - 1 : 0);
  float gridHeight = m_heatMapCellH * n + m_heatMapCellGap * (n > 0 ? n - 1 : 0);
  RectF gridRect = RectF::withSize(
      Vec2F(m_heatMapGridLeft, m_heatMapContentTop - gridHeight),
      Vec2F(gridWidth, gridHeight));
  if (!gridRect.contains(mousePos))
    return {};

  float localX = mousePos[0] - m_heatMapGridLeft;
  float localY = m_heatMapContentTop - mousePos[1];
  if (localX < 0.0f || localY < 0.0f)
    return {};

  size_t x = (size_t)(localX / strideX);
  size_t y = (size_t)(localY / strideY);
  if (x >= n || y >= n)
    return {};

  float ox = localX - x * strideX;
  float oy = localY - y * strideY;
  if (ox > m_heatMapCellW || oy > m_heatMapCellH)
    return {}; // pointer in cellGap gutter

  return Vec2I{(int)x, (int)y};
}

bool MainInterface::overlayClick(Vec2F const& mousePos, MouseButton) {
  if (m_clientCommandProcessor->sectorHeatMapEnabled()) {
    if (overHeatMapButton(m_heatMapCpuButton, mousePos)) {
      SectorHeatMapExtra::setView(SectorHeatMapView::CpuTick);
      return true;
    }
    if (overHeatMapButton(m_heatMapQueueButton, mousePos)) {
      SectorHeatMapExtra::setView(SectorHeatMapView::Queue);
      return true;
    }
  }

  PolyF mainBarPoly = (PolyF)m_config->mainBarPoly;
  Vec2F barPos = mainBarPosition();
  mainBarPoly.translate(barPos);
  mainBarPoly.scale(interfaceScale(), Vec2F(barPos));

  if (overButton(m_config->mainBarInventoryButtonPoly, mousePos)) {
    m_paneManager.toggleRegisteredPane(MainInterfacePanes::Inventory);
    return true;
  }

  if (overButton(m_config->mainBarCraftButtonPoly, mousePos)) {
    togglePlainCraftingWindow();
    return true;
  }

  if (overButton(m_config->mainBarCodexButtonPoly, mousePos)) {
    m_paneManager.toggleRegisteredPane(MainInterfacePanes::Codex);
    return true;
  }

  if (overButton(m_config->mainBarDeployButtonPoly, mousePos)) {
    if (m_client->canBeamDown(true))
      warpToOrbitedWorld(true);
    else if (m_client->canBeamUp())
      warpToOwnShip();
    return true;
  }

  if (overButton(m_config->mainBarBeamButtonPoly, mousePos)) {
    if (m_client->canBeamDown())
      warpToOrbitedWorld();
    return true;
  }

  if (overButton(m_config->mainBarQuestLogButtonPoly, mousePos)) {
    m_paneManager.toggleRegisteredPane(MainInterfacePanes::QuestLog);
    return true;
  }

  if (overButton(m_config->mainBarMmUpgradeButtonPoly, mousePos)) {
    if (m_client->mainPlayer()->inventory()->essentialItem(EssentialItem::BeamAxe))
      m_paneManager.toggleRegisteredPane(MainInterfacePanes::MmUpgrade);
    return true;
  }

  if (overButton(m_config->mainBarCollectionsButtonPoly, mousePos)) {
    m_paneManager.toggleRegisteredPane(MainInterfacePanes::Collections);
    return true;
  }

  return false;
}

void MainInterface::initHttpTrustDialog() {
  const auto httpTrustDialog = make_shared<HttpTrustDialog>();
  m_paneManager.registerPane(MainInterfacePanes::HttpTrustDialog, PaneLayer::ModalWindow, httpTrustDialog);
}

void MainInterface::displayScriptPane(ScriptPanePtr& scriptPane, EntityId sourceEntity) {
 // keep any number of script panes open with null source entities
  if (sourceEntity != NullEntityId)
    m_interactionScriptPanes[sourceEntity] = scriptPane;

  PaneLayer layer = PaneLayer::Window;
  if (auto layerName = scriptPane->config().optString("paneLayer"))
    layer = PaneLayerNames.getLeft(*layerName);

  if (scriptPane->openWithInventory()) {
    bool closeWithInventory = scriptPane->closeWithInventory();
    m_paneManager.displayPane(layer, scriptPane, [this, closeWithInventory](PanePtr const&) {
      if (closeWithInventory)
        m_paneManager.dismissRegisteredPane(MainInterfacePanes::Inventory);
    });
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Inventory);
    m_paneManager.bringPaneAdjacent(m_paneManager.registeredPane(MainInterfacePanes::Inventory),
        scriptPane, Root::singleton().assets()->json("/interface.config:bringAdjacentWindowGap").toFloat());
  } else {
    m_paneManager.displayPane(layer, scriptPane);
  }
}

String MainInterface::agentUiScreenId() const {
  return "world";
}

Json MainInterface::agentUiList(Maybe<String> context, Maybe<String> filter) const {
  String ctx = context.value("world");
  if (!ctx.empty() && !ctx.equalsIgnoreCase("world") && !ctx.equalsIgnoreCase("all")
      && !ctx.equalsIgnoreCase("widgets") && !ctx.equalsIgnoreCase("options")) {
    return JsonObject{{"screen", agentUiScreenId()}, {"context", ctx}, {"items", JsonArray{}}};
  }

  JsonArray items;
  List<AgentUi::WidgetInfo> widgets;
  bool widgetsOnly = ctx.equalsIgnoreCase("widgets");

  auto addItem = [&](String const& id, String const& type, String const& detail) {
    if (AgentUi::idMatchesFilter(id, filter))
      items.append(JsonObject{{"id", id}, {"type", type}, {"detail", detail}});
  };

  // G2: widget.type.* catalog
  AgentUi::appendWidgetTypeCatalog(items, filter);
  if (widgetsOnly) {
    auto* panes = const_cast<MainInterface*>(this)->paneManager();
    for (auto const& paneName : MainInterfacePanesNames.rightValues()) {
      try {
        auto paneId = MainInterfacePanesNames.getLeft(paneName);
        if (auto pane = m_paneManager.maybeRegisteredPane(paneId))
          AgentUi::collectWidgets(pane.get(), "world", paneName, widgets, filter);
      } catch (...) {
      }
    }
    JsonArray widgetJson;
    for (auto const& w : widgets) {
      JsonObject o{{"id", w.id}, {"type", w.type}, {"visible", w.visible}, {"interactive", w.interactive}};
      if (w.text)
        o["text"] = *w.text;
      widgetJson.append(o);
    }
    return JsonObject{
        {"screen", agentUiScreenId()},
        {"context", "widgets"},
        {"items", items},
        {"widgets", widgetJson}};
  }

  addItem("action.sectors.grid", "action", "Toggle /sectors boundary grid");
  addItem("action.sectors.heatmap", "action", "Toggle sector heat map panel");
  addItem("action.sectors.heatmap.open", "action", "Open sector heat map panel");
  addItem("action.sectors.heatmap.close", "action", "Close sector heat map panel");
  addItem("action.sectors.view.cpu", "action", "Heat map view CPU");
  addItem("action.sectors.view.queue", "action", "Heat map view Fila");
  addItem("action.sectors.dock.right", "action", "Dock sectors panel right");
  addItem("action.sectors.dock.left", "action", "Dock sectors panel left");
  addItem("action.sectors.heatmap.gridn", "action", "Set heat map viewport gridN (args.n)");
  addItem("action.char.plate.1", "action", "CharacterSwap plate 1");
  addItem("action.char.plate.2", "action", "CharacterSwap plate 2");
  addItem("action.char.plate.3", "action", "CharacterSwap plate 3");
  addItem("action.char.plate.4", "action", "CharacterSwap plate 4");
  addItem("action.char.selectByName", "action", "CharacterSwap args.name");
  addItem("action.char.search", "action", "CharacterSwap search filter");
  // G12 CharacterSwap deepen
  String charSwapStatus =
      m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::CharacterSwap) ? "displayed" : "hidden";
  addItem("action.char.open", "action", strf("display CharacterSwap · {}", charSwapStatus));
  addItem("action.char.close", "action", strf("dismiss CharacterSwap · {}", charSwapStatus));
  addItem("action.char.toggle", "action", strf("toggle CharacterSwap · {}", charSwapStatus));
  addItem("action.char.page.up", "action", "CharSelectionPane::agentShiftPage(-1)");
  addItem("action.char.page.down", "action", "CharSelectionPane::agentShiftPage(+1)");
  addItem("action.char.clearSearch", "action", "CharSelectionPane::agentClearSearch");
  addItem("action.char.list", "action", "visible plate names + scroll offset");
  addItem("action.chat.send", "action", "args.text → doChat");
  addItem("action.chat.set", "action", "args.text → Chat::setCurrentChat");

  // G10: Confirmation / JoinRequest / HttpTrust accept·deny (semantic, no mouse)
  auto modalStatus = [&](MainInterfacePanes paneId) -> String {
    try {
      if (!m_paneManager.maybeRegisteredPane(paneId))
        return "unregistered";
      return m_paneManager.registeredPaneIsDisplayed(paneId) ? "displayed" : "hidden";
    } catch (...) {
      return "unavailable";
    }
  };
  String confStatus = modalStatus(MainInterfacePanes::Confirmation);
  String joinStatus = modalStatus(MainInterfacePanes::JoinRequest);
  String httpStatus = modalStatus(MainInterfacePanes::HttpTrustDialog);
  addItem("action.confirmation.accept", "action", strf("ConfirmationDialog::agentAccept · {}", confStatus));
  addItem("action.confirmation.deny", "action", strf("ConfirmationDialog::agentDeny · {}", confStatus));
  addItem("action.join.accept", "action", strf("JoinRequestDialog::agentAccept · {}", joinStatus));
  addItem("action.join.deny", "action", strf("JoinRequestDialog::agentDeny · {}", joinStatus));
  addItem("action.join.ignore", "action", strf("JoinRequestDialog::agentIgnore · {}", joinStatus));
  addItem("action.httptrust.accept", "action", strf("HttpTrustDialog::agentAccept · {} · args.remember", httpStatus));
  addItem("action.httptrust.deny", "action", strf("HttpTrustDialog::agentDeny · {}", httpStatus));

  // G16: RadioMessagePopup interrupt / dismiss without mouse
  String radioStatus = "unavailable";
  if (m_radioMessagePopup) {
    if (m_radioMessagePopup->messageActive())
      radioStatus = "active";
    else if (m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::RadioMessagePopup))
      radioStatus = "displayed";
    else
      radioStatus = "idle";
  }
  addItem("action.radio.interrupt", "action", strf("RadioMessagePopup::interrupt · {}", radioStatus));
  addItem("action.radio.dismiss", "action", strf("dismiss RadioMessagePopup · {}", radioStatus));
  addItem("action.radio.skip", "action", strf("alias interrupt · {}", radioStatus));

  // G11: EscapeDialog semantic actions (resume / options / quit) without mouse
  String escStatus = m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::EscapeDialog) ? "displayed" : "hidden";
  addItem("action.escape.toggle", "action", strf("toggle EscapeDialog · {}", escStatus));
  addItem("action.escape.open", "action", strf("display EscapeDialog · {}", escStatus));
  addItem("action.escape.resume", "action", strf("returnToGame · dismiss · {}", escStatus));
  addItem("action.escape.options", "action", strf("showOptions · dismiss→Options · {}", escStatus));
  addItem("action.escape.quit", "action", strf("saveAndQuit · ReturnToTitle · {}", escStatus));

  // G17: PopupInterface ok / dismiss without mouse (ok+close callbacks both dismiss)
  String popupStatus = "unavailable";
  if (m_popupInterface) {
    popupStatus = m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Popup) ? "displayed" : "hidden";
  }
  addItem("action.popup.ok", "action", strf("PopupInterface ok → dismiss · {}", popupStatus));
  addItem("action.popup.dismiss", "action", strf("PopupInterface dismiss · {}", popupStatus));
  addItem("action.popup.accept", "action", strf("alias ok · {}", popupStatus));

  // G18: Songbook agentPlay (was private play) without mouse
  String songStatus = "unavailable";
  if (auto songPane = m_paneManager.maybeRegisteredPane(MainInterfacePanes::Songbook)) {
    songStatus = m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Songbook) ? "displayed" : "hidden";
  }
  addItem("action.songbook.play", "action", strf("SongbookInterface::agentPlay · {} · args.index|group", songStatus));

  // G19+G20: ActionBar select/swap/cycle + link/clear without mouse
  String barStatus = m_actionBar ? "ready" : "unavailable";
  addItem("action.actionbar.swap", "action", strf("ActionBar::agentSwapGroup · {}", barStatus));
  addItem("action.actionbar.select", "action", strf("ActionBar::agentSelectCustom · {} · args.index", barStatus));
  addItem("action.actionbar.essential", "action", strf("ActionBar::agentSelectEssential · {} · args.index", barStatus));
  addItem("action.actionbar.deselect", "action", strf("ActionBar::agentDeselect · {}", barStatus));
  addItem("action.actionbar.next", "action", strf("ActionBar::agentCycle(+1) · {}", barStatus));
  addItem("action.actionbar.prev", "action", strf("ActionBar::agentCycle(-1) · {}", barStatus));
  addItem("action.actionbar.link", "action", strf("ActionBar::agentLink · {} · args.index · primary", barStatus));
  addItem("action.actionbar.clear", "action", strf("ActionBar::agentClear · {} · args.index · primary", barStatus));

  auto addOptionsChild = [&](String const& name, String const& detail) {
    String status = "closed";
    if (m_optionsMenu && m_optionsMenu->agentChildDisplayed(name))
      status = "open";
    addItem(strf("options.child.{}", name), "options", strf("{} · {}", detail, status));
  };
  addOptionsChild("GraphicsMenu", "OptionsMenu::displayGraphics");
  addOptionsChild("KeybindingsMenu", "OptionsMenu::displayControls");
  addOptionsChild("VoiceSettingsMenu", "OptionsMenu::displayVoiceSettings");
  addOptionsChild("BindingsMenu", "OptionsMenu::displayModBindings");
  addOptionsChild("ExplorationProfilingMenu", "OptionsMenu::displayDiagnostics");
  addOptionsChild("ExtrasMenu", "OptionsMenu::displayExtras");
  addOptionsChild("ShadersMenu", "GraphicsMenu::displayShaders");

  auto addTransient = [&](String const& className, PanePtr const& pane, String const& detail) {
    String id = strf("world.transient.{}", className);
    bool live = (bool)pane;
    bool shown = live && m_paneManager.isDisplayed(pane);
    String status = !live ? "absent" : (shown ? "displayed" : "hidden");
    addItem(id, "transient", strf("{} · {}", detail, status));
    if (shown)
      AgentUi::collectWidgetsPrefixed(pane.get(), id, widgets, filter);
  };
  addTransient("MerchantPane", m_merchantWindow, "interact merchant");
  addTransient("ContainerPane", m_containerPane, "interact container");
  addTransient("CraftingPane", m_craftingWindow, "interact crafting");
  addTransient("TeleportDialog", m_teleportDialog, "teleport dialog");

  // G3: quest modal transients (pollDialog) — always catalog class IDs
  PanePtr liveNewQuest;
  PanePtr liveQuestComplete;
  PanePtr liveQuestFailed;
  for (auto const& pane : const_cast<MainInterface*>(this)->paneManager()->getAllPanes()) {
    if (!pane || !m_paneManager.isDisplayed(pane))
      continue;
    if (as<NewQuestInterface>(pane.get()))
      liveNewQuest = pane;
    else if (as<QuestCompleteInterface>(pane.get()))
      liveQuestComplete = pane;
    else if (as<QuestFailedInterface>(pane.get()))
      liveQuestFailed = pane;
  }
  addTransient("NewQuestInterface", liveNewQuest, "quest offer · accept/decline");
  addTransient("QuestCompleteInterface", liveQuestComplete, "quest complete · close");
  addTransient("QuestFailedInterface", liveQuestFailed, "quest failed · close");

  // Script panes: list each live interaction script UI
  if (m_interactionScriptPanes.size()) {
    for (auto const& pair : m_interactionScriptPanes) {
      auto const& pane = pair.second;
      bool shown = pane && m_paneManager.isDisplayed(pane);
      String id = strf("world.transient.ScriptPane.{}", pair.first);
      addItem(id, "transient", shown ? "displayed" : "hidden");
      if (shown)
        AgentUi::collectWidgetsPrefixed(pane.get(), id, widgets, filter);
    }
  } else {
    addItem("world.transient.ScriptPane", "transient", "script UI · absent");
  }

  // Also catalog remaining displayed non-registered panes (bookmark/team, etc.)
  for (auto const& pane : const_cast<MainInterface*>(this)->paneManager()->getAllPanes()) {
    if (!pane)
      continue;
    bool isRegistered = false;
    for (auto const& paneId : m_paneManager.registeredPaneIds()) {
      if (m_paneManager.maybeRegisteredPane(paneId) == pane) {
        isRegistered = true;
        break;
      }
    }
    if (isRegistered)
      continue;
    if (pane == m_merchantWindow || pane == m_containerPane || pane == m_craftingWindow || pane == m_teleportDialog
        || pane == m_optionsMenu)
      continue;
    if (as<NewQuestInterface>(pane.get()) || as<QuestCompleteInterface>(pane.get())
        || as<QuestFailedInterface>(pane.get()))
      continue;
    bool knownChild = false;
    if (m_optionsMenu) {
      for (auto const& childName : StringList{"GraphicsMenu", "KeybindingsMenu", "VoiceSettingsMenu",
               "BindingsMenu", "ExplorationProfilingMenu", "ExtrasMenu", "ShadersMenu"}) {
        if (pane == m_optionsMenu->agentChildPane(childName)) {
          knownChild = true;
          break;
        }
      }
    }
    if (knownChild)
      continue;
    bool scripted = false;
    for (auto const& pair : m_interactionScriptPanes) {
      if (pair.second == pane) {
        scripted = true;
        break;
      }
    }
    if (scripted)
      continue;
    String name = pane->name();
    if (name.empty())
      name = "Anonymous";
    String id = strf("world.transient.{}", name);
    addItem(id, "transient", "live displayed");
    AgentUi::collectWidgetsPrefixed(pane.get(), id, widgets, filter);
  }

  // H4: all MainInterfacePanesNames (including reserved Cockpit/Tech)
  for (auto const& paneName : MainInterfacePanesNames.rightValues()) {
    bool registered = false;
    bool displayed = false;
    try {
      auto paneId = MainInterfacePanesNames.getLeft(paneName);
      registered = (bool)m_paneManager.maybeRegisteredPane(paneId);
      displayed = registered && m_paneManager.registeredPaneIsDisplayed(paneId);
    } catch (...) {
    }
    String detail = !registered ? "reserved_unregistered" : (displayed ? "displayed" : "hidden");
    addItem(AgentUi::paneId("world", paneName), "pane", detail);
  }

  auto* panes = const_cast<MainInterface*>(this)->paneManager();
  for (auto const& paneId : panes->registeredPaneIds()) {
    if (auto pane = panes->maybeRegisteredPane(paneId)) {
      String paneName = MainInterfacePanesNames.getRight(paneId);
      AgentUi::collectWidgets(pane.get(), "world", paneName, widgets, filter);
    }
  }

  if (m_optionsMenu) {
    for (auto const& childName : StringList{"GraphicsMenu", "KeybindingsMenu", "VoiceSettingsMenu",
             "BindingsMenu", "ExplorationProfilingMenu", "ExtrasMenu", "ShadersMenu"}) {
      if (auto child = m_optionsMenu->agentChildPane(childName)) {
        if (m_optionsMenu->agentChildDisplayed(childName))
          AgentUi::collectWidgetsPrefixed(child.get(), strf("options.child.{}", childName), widgets, filter);
      }
    }
  }

  JsonArray widgetJson;
  for (auto const& w : widgets) {
    JsonObject o{{"id", w.id}, {"type", w.type}, {"visible", w.visible}, {"interactive", w.interactive}};
    if (w.text)
      o["text"] = *w.text;
    widgetJson.append(o);
  }

  return JsonObject{
      {"screen", agentUiScreenId()},
      {"context", "world"},
      {"heatmap", m_clientCommandProcessor->sectorHeatMapEnabled()},
      {"heatmapDock", SectorHeatMapExtra::dock() == SectorHeatMapDock::Left ? "left" : "right"},
      {"heatmapGridN", (int64_t)SectorHeatMapExtra::gridN()},
      {"items", items},
      {"widgets", widgetJson}};
}

Json MainInterface::agentUiInvoke(String const& id, Maybe<String> action, Json const& args) {
  String t = id.trim();
  String act = action.value("").trim();
  if (act.empty())
    act = "click";

  auto fail = [&](String const& err) {
    return JsonObject{{"ok", false}, {"error", err}};
  };
  auto ok = [&](String const& detail) {
    return JsonObject{{"ok", true}, {"result", JsonObject{{"id", t}, {"action", act}, {"detail", detail}}}};
  };

  if (t.empty())
    return fail("empty_id");

  auto paneFromName = [&](String const& name) -> Maybe<MainInterfacePanes> {
    try {
      return MainInterfacePanesNames.getLeft(name);
    } catch (...) {
      return {};
    }
  };

  if (t.equalsIgnoreCase("action.sectors.grid") || t.equalsIgnoreCase("action.sectors.toggleGrid")) {
    auto msg = m_clientCommandProcessor->handleCommand("/sectors");
    return ok(msg.size() ? msg.get(0) : "sectors");
  }
  if (t.equalsIgnoreCase("action.sectors.heatmap") || t.equalsIgnoreCase("action.sectors.heatmap.toggle")) {
    auto msg = m_clientCommandProcessor->handleCommand("/debug heatmap");
    return ok(msg.size() ? msg.get(0) : "heatmap");
  }
  if (t.equalsIgnoreCase("action.sectors.heatmap.open")) {
    if (!m_clientCommandProcessor->sectorHeatMapEnabled())
      m_clientCommandProcessor->handleCommand("/debug heatmap");
    return ok("heatmap_open");
  }
  if (t.equalsIgnoreCase("action.sectors.heatmap.close")) {
    if (m_clientCommandProcessor->sectorHeatMapEnabled())
      m_clientCommandProcessor->handleCommand("/debug heatmap");
    return ok("heatmap_close");
  }
  if (t.equalsIgnoreCase("action.sectors.view.cpu")) {
    m_clientCommandProcessor->handleCommand("/debug heatmap cpu");
    return ok("view_cpu");
  }
  if (t.equalsIgnoreCase("action.sectors.view.queue") || t.equalsIgnoreCase("action.sectors.view.fila")) {
    m_clientCommandProcessor->handleCommand("/debug heatmap queue");
    return ok("view_queue");
  }
  if (t.equalsIgnoreCase("action.sectors.dock.right")) {
    SectorHeatMapExtra::setDock(SectorHeatMapDock::Right);
    return ok("dock_right");
  }
  if (t.equalsIgnoreCase("action.sectors.dock.left")) {
    SectorHeatMapExtra::setDock(SectorHeatMapDock::Left);
    return ok("dock_left");
  }
  if (t.equalsIgnoreCase("action.sectors.heatmap.gridn") || t.equalsIgnoreCase("action.sectors.heatmap.n")) {
    Maybe<int64_t> raw = args.optInt("n");
    if (!raw)
      raw = args.optInt("gridN");
    if (!raw)
      raw = args.optInt("value");
    if (!raw)
      return fail("missing_n");
    if (*raw < 0)
      return fail("invalid_n");
    SectorHeatMapExtra::setGridN(static_cast<size_t>(*raw));
    return ok(strf("gridN={}", SectorHeatMapExtra::gridN()));
  }

  if (t.equalsIgnoreCase("action.chat.send") || t.equalsIgnoreCase("action.chat.say")) {
    String text = args.optString("text").value(args.optString("value").value(""));
    if (text.empty() && m_chat)
      text = m_chat->currentChat();
    if (text.empty())
      return fail("empty_chat");
    doChat(text, true);
    if (m_chat) {
      m_chat->clearCurrentChat();
      m_chat->stopChat();
    }
    return ok("chat_sent");
  }
  if (t.equalsIgnoreCase("action.chat.set")) {
    if (!m_chat)
      return fail("chat_unavailable");
    String text = args.optString("text").value(args.optString("value").value(""));
    m_chat->startChat();
    m_chat->setCurrentChat(text, true);
    return ok("chat_set");
  }

  // G10: Confirmation / JoinRequest / HttpTrust accept·deny without mouse
  auto httpTrustDialog = [&]() -> HttpTrustDialogPtr {
    return m_paneManager.maybeRegisteredPane<HttpTrustDialog>(MainInterfacePanes::HttpTrustDialog);
  };
  auto g10Accept = [&](String const& which) -> Json {
    if (which == "confirmation") {
      if (!m_confirmationDialog || !m_confirmationDialog->agentAccept())
        return fail("confirmation_idle");
      return ok("confirmation_accept");
    }
    if (which == "join") {
      if (!m_joinRequestDialog || !m_joinRequestDialog->agentAccept())
        return fail("join_idle");
      return ok("join_accept");
    }
    if (which == "httptrust") {
      auto dialog = httpTrustDialog();
      if (!dialog)
        return fail("httptrust_unavailable");
      Maybe<bool> remember;
      if (args.contains("remember"))
        remember = args.getBool("remember");
      else if (args.contains("trust"))
        remember = args.getBool("trust");
      if (!dialog->agentAccept(remember))
        return fail("httptrust_idle");
      return ok("httptrust_accept");
    }
    return fail("unknown_g10");
  };
  auto g10Deny = [&](String const& which) -> Json {
    if (which == "confirmation") {
      if (!m_confirmationDialog || !m_confirmationDialog->agentDeny())
        return fail("confirmation_idle");
      return ok("confirmation_deny");
    }
    if (which == "join") {
      if (!m_joinRequestDialog || !m_joinRequestDialog->agentDeny())
        return fail("join_idle");
      return ok("join_deny");
    }
    if (which == "httptrust") {
      auto dialog = httpTrustDialog();
      if (!dialog)
        return fail("httptrust_unavailable");
      if (!dialog->agentDeny())
        return fail("httptrust_idle");
      return ok("httptrust_deny");
    }
    return fail("unknown_g10");
  };

  if (t.equalsIgnoreCase("action.confirmation.accept")
      || (t.equalsIgnoreCase("world.pane.Confirmation")
          && (act.equalsIgnoreCase("accept") || act.equalsIgnoreCase("ok") || act.equalsIgnoreCase("yes"))))
    return g10Accept("confirmation");
  if (t.equalsIgnoreCase("action.confirmation.deny")
      || (t.equalsIgnoreCase("world.pane.Confirmation")
          && (act.equalsIgnoreCase("deny") || act.equalsIgnoreCase("cancel") || act.equalsIgnoreCase("no")
              || act.equalsIgnoreCase("reject"))))
    return g10Deny("confirmation");

  if (t.equalsIgnoreCase("action.join.accept")
      || (t.equalsIgnoreCase("world.pane.JoinRequest")
          && (act.equalsIgnoreCase("accept") || act.equalsIgnoreCase("yes") || act.equalsIgnoreCase("ok"))))
    return g10Accept("join");
  if (t.equalsIgnoreCase("action.join.deny")
      || (t.equalsIgnoreCase("world.pane.JoinRequest")
          && (act.equalsIgnoreCase("deny") || act.equalsIgnoreCase("no") || act.equalsIgnoreCase("reject"))))
    return g10Deny("join");
  if (t.equalsIgnoreCase("action.join.ignore")
      || (t.equalsIgnoreCase("world.pane.JoinRequest") && act.equalsIgnoreCase("ignore"))) {
    if (!m_joinRequestDialog || !m_joinRequestDialog->agentIgnore())
      return fail("join_idle");
    return ok("join_ignore");
  }

  if (t.equalsIgnoreCase("action.httptrust.accept")
      || (t.equalsIgnoreCase("world.pane.HttpTrustDialog")
          && (act.equalsIgnoreCase("accept") || act.equalsIgnoreCase("allow") || act.equalsIgnoreCase("yes")
              || act.equalsIgnoreCase("ok"))))
    return g10Accept("httptrust");
  if (t.equalsIgnoreCase("action.httptrust.deny")
      || (t.equalsIgnoreCase("world.pane.HttpTrustDialog")
          && (act.equalsIgnoreCase("deny") || act.equalsIgnoreCase("no") || act.equalsIgnoreCase("reject")
              || act.equalsIgnoreCase("cancel"))))
    return g10Deny("httptrust");


  // G16: RadioMessagePopup · interrupt (AnimateOut) / dismiss without mouse
  auto isRadioPaneId = [&]() {
    return t.equalsIgnoreCase("world.pane.RadioMessagePopup");
  };
  if (t.equalsIgnoreCase("action.radio.interrupt") || t.equalsIgnoreCase("action.radio.skip")
      || (isRadioPaneId()
          && (act.equalsIgnoreCase("interrupt") || act.equalsIgnoreCase("skip") || act.equalsIgnoreCase("next")))) {
    if (!m_radioMessagePopup)
      return fail("radio_unavailable");
    if (!m_radioMessagePopup->messageActive())
      return fail("radio_idle");
    m_radioMessagePopup->interrupt();
    return ok("radio_interrupt");
  }
  if (t.equalsIgnoreCase("action.radio.dismiss")
      || (isRadioPaneId()
          && (act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("close") || act.equalsIgnoreCase("hide")
              || act.equalsIgnoreCase("cancel")))) {
    if (!m_radioMessagePopup)
      return fail("radio_unavailable");
    if (!m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::RadioMessagePopup)
        && !m_radioMessagePopup->messageActive())
      return fail("radio_idle");
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::RadioMessagePopup);
    return ok("radio_dismiss");
  }

  // G11: EscapeDialog · mirrors returnToGame / showOptions / saveAndQuit
  auto escapeDisplayed = [&]() {
    return m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::EscapeDialog);
  };
  auto isEscapePaneId = [&]() {
    return t.equalsIgnoreCase("world.pane.EscapeDialog");
  };
  if (t.equalsIgnoreCase("action.escape.toggle")
      || (isEscapePaneId() && (act.equalsIgnoreCase("toggle") || act.equalsIgnoreCase("click")))) {
    bool shown = m_paneManager.toggleRegisteredPane(MainInterfacePanes::EscapeDialog);
    return ok(shown ? "escape_open" : "escape_closed");
  }
  if (t.equalsIgnoreCase("action.escape.open")
      || (isEscapePaneId() && (act.equalsIgnoreCase("open") || act.equalsIgnoreCase("display") || act.equalsIgnoreCase("show")))) {
    m_paneManager.displayRegisteredPane(MainInterfacePanes::EscapeDialog);
    return ok("escape_open");
  }
  if (t.equalsIgnoreCase("action.escape.resume") || t.equalsIgnoreCase("action.escape.return")
      || t.equalsIgnoreCase("action.escape.close")
      || (isEscapePaneId()
          && (act.equalsIgnoreCase("resume") || act.equalsIgnoreCase("return") || act.equalsIgnoreCase("returnToGame")
              || act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("close") || act.equalsIgnoreCase("cancel")))) {
    if (!escapeDisplayed())
      return fail("escape_idle");
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::EscapeDialog);
    return ok("escape_resume");
  }
  if (t.equalsIgnoreCase("action.escape.options")
      || (isEscapePaneId() && (act.equalsIgnoreCase("options") || act.equalsIgnoreCase("showOptions")))) {
    if (!escapeDisplayed())
      return fail("escape_idle");
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::EscapeDialog);
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Options);
    return ok("escape_options");
  }
  if (t.equalsIgnoreCase("action.escape.quit") || t.equalsIgnoreCase("action.escape.saveAndQuit")
      || (isEscapePaneId() && (act.equalsIgnoreCase("quit") || act.equalsIgnoreCase("saveAndQuit") || act.equalsIgnoreCase("exit")))) {
    if (!escapeDisplayed())
      return fail("escape_idle");
    m_state = ReturnToTitle;
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::EscapeDialog);
    return ok("escape_quit");
  }

  // G17: PopupInterface · ok/close both dismiss (mirrors pane callbacks)
  auto isPopupPaneId = [&]() {
    return t.equalsIgnoreCase("world.pane.Popup");
  };
  auto popupDisplayed = [&]() {
    return m_popupInterface && m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Popup);
  };
  if (t.equalsIgnoreCase("action.popup.ok") || t.equalsIgnoreCase("action.popup.accept")
      || (isPopupPaneId()
          && (act.equalsIgnoreCase("ok") || act.equalsIgnoreCase("accept") || act.equalsIgnoreCase("yes")
              || act.equalsIgnoreCase("confirm")))) {
    if (!popupDisplayed())
      return fail("popup_idle");
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::Popup);
    return ok("popup_ok");
  }
  if (t.equalsIgnoreCase("action.popup.dismiss")
      || (isPopupPaneId()
          && (act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("close") || act.equalsIgnoreCase("hide")
              || act.equalsIgnoreCase("cancel")))) {
    if (!popupDisplayed())
      return fail("popup_idle");
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::Popup);
    return ok("popup_dismiss");
  }

  // G18: Songbook · agentPlay (mirrors btnPlay → play + dismiss)
  auto isSongbookPaneId = [&]() {
    return t.equalsIgnoreCase("world.pane.Songbook");
  };
  if (t.equalsIgnoreCase("action.songbook.play")
      || (isSongbookPaneId()
          && (act.equalsIgnoreCase("play") || act.equalsIgnoreCase("btnPlay") || act.equalsIgnoreCase("start")))) {
    auto songPane = as<SongbookInterface>(m_paneManager.maybeRegisteredPane(MainInterfacePanes::Songbook));
    if (!songPane)
      return fail("songbook_unavailable");
    if (!m_paneManager.registeredPaneIsDisplayed(MainInterfacePanes::Songbook))
      m_paneManager.displayRegisteredPane(MainInterfacePanes::Songbook);
    Maybe<size_t> index;
    if (args.contains("index") || args.contains("song") || args.contains("slot"))
      index = (size_t)args.getUInt("index", args.getUInt("song", args.getUInt("slot", 0)));
    Maybe<String> group;
    if (args.contains("group") && args.get("group").isType(Json::Type::String))
      group = args.getString("group");
    if (!songPane->agentPlay(index, group))
      return fail("songbook_play_failed");
    return ok("songbook_play");
  }

  // G19+G20: ActionBar · swap/select/cycle + link/clear without mouse
  auto isActionBarPaneId = [&]() {
    return t.equalsIgnoreCase("world.pane.ActionBar");
  };
  auto parseBarPrimary = [&]() -> bool {
    if (args.contains("primary"))
      return args.getBool("primary");
    if (args.contains("side") && args.get("side").isType(Json::Type::String)) {
      String side = args.getString("side").toLower();
      return !(side == "right" || side == "r" || side == "secondary");
    }
    if (act.equalsIgnoreCase("linkRight") || act.equalsIgnoreCase("clearRight")
        || act.equalsIgnoreCase("secondary"))
      return false;
    return true;
  };
  // Acceptance = CustomBarIndex / essential id, never held-item name alone.
  auto okActionBar = [&](String const& detail) {
    Json selected = Json();
    uint8_t group = 0;
    if (m_client && m_client->mainPlayer()) {
      auto inv = m_client->mainPlayer()->inventory();
      selected = jsonFromSelectedActionBarLocation(inv->selectedActionBarLocation());
      group = inv->customBarGroup();
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"id", t}, {"action", act}, {"detail", detail}, {"selected", selected},
                {"customBarGroup", (int)group}}}};
  };
  if (!m_actionBar && (t.beginsWith("action.actionbar.") || isActionBarPaneId()))
    return fail("actionbar_unavailable");
  if (t.equalsIgnoreCase("action.actionbar.swap") || t.equalsIgnoreCase("action.actionbar.swapGroup")
      || (isActionBarPaneId()
          && (act.equalsIgnoreCase("swap") || act.equalsIgnoreCase("swapCustomBar")
              || act.equalsIgnoreCase("swapGroup")))) {
    m_actionBar->agentSwapGroup();
    return okActionBar("actionbar_swap");
  }
  if (t.equalsIgnoreCase("action.actionbar.select") || t.equalsIgnoreCase("action.actionbar.custom")
      || (isActionBarPaneId()
          && (act.equalsIgnoreCase("select") || act.equalsIgnoreCase("custom") || act.equalsIgnoreCase("slot")))) {
    size_t index = (size_t)args.getUInt("index", args.getUInt("slot", args.getUInt("bar", 0)));
    if (!m_actionBar->agentSelectCustom((uint8_t)index))
      return fail("actionbar_bad_index");
    return okActionBar("actionbar_select");
  }
  if (t.equalsIgnoreCase("action.actionbar.essential")
      || (isActionBarPaneId() && act.equalsIgnoreCase("essential"))) {
    size_t index = (size_t)args.getUInt("index", args.getUInt("slot", args.getUInt("essential", 0)));
    if (!m_actionBar->agentSelectEssential((uint8_t)index))
      return fail("actionbar_bad_essential");
    return okActionBar("actionbar_essential");
  }
  if (t.equalsIgnoreCase("action.actionbar.deselect") || t.equalsIgnoreCase("action.actionbar.empty")
      || (isActionBarPaneId()
          && (act.equalsIgnoreCase("deselect") || act.equalsIgnoreCase("empty")
              || act.equalsIgnoreCase("emptyHands")))) {
    m_actionBar->agentDeselect();
    return okActionBar("actionbar_deselect");
  }
  if (t.equalsIgnoreCase("action.actionbar.next")
      || (isActionBarPaneId() && (act.equalsIgnoreCase("next") || act.equalsIgnoreCase("cycleNext")))) {
    if (!m_actionBar->agentCycle(1))
      return fail("actionbar_cycle_failed");
    return okActionBar("actionbar_next");
  }
  if (t.equalsIgnoreCase("action.actionbar.prev") || t.equalsIgnoreCase("action.actionbar.previous")
      || (isActionBarPaneId()
          && (act.equalsIgnoreCase("prev") || act.equalsIgnoreCase("previous")
              || act.equalsIgnoreCase("cyclePrev")))) {
    if (!m_actionBar->agentCycle(-1))
      return fail("actionbar_cycle_failed");
    return okActionBar("actionbar_prev");
  }
  if (t.equalsIgnoreCase("action.actionbar.link")
      || (isActionBarPaneId()
          && (act.equalsIgnoreCase("link") || act.equalsIgnoreCase("linkRight")))) {
    size_t index = (size_t)args.getUInt("index", args.getUInt("slot", args.getUInt("bar", 0)));
    bool primary = parseBarPrimary();
    if (!m_actionBar->agentLink((uint8_t)index, primary))
      return fail("actionbar_link_failed");
    return ok("actionbar_link");
  }
  if (t.equalsIgnoreCase("action.actionbar.clear")
      || (isActionBarPaneId()
          && (act.equalsIgnoreCase("clear") || act.equalsIgnoreCase("unlink")
              || act.equalsIgnoreCase("clearRight")))) {
    size_t index = (size_t)args.getUInt("index", args.getUInt("slot", args.getUInt("bar", 0)));
    bool primary = parseBarPrimary();
    if (!m_actionBar->agentClear((uint8_t)index, primary))
      return fail("actionbar_clear_failed");
    return ok("actionbar_clear");
  }
  // CharacterSwap reuses CharSelectionPane — support plate/name/search in-world

  // CharacterSwap reuses CharSelectionPane — plate/name/search + G12 page/open/list
  if (t.equalsIgnoreCase("action.char.open")
      || (t.equalsIgnoreCase("world.pane.CharacterSwap")
          && (act.equalsIgnoreCase("open") || act.equalsIgnoreCase("display") || act.equalsIgnoreCase("show")))) {
    m_paneManager.displayRegisteredPane(MainInterfacePanes::CharacterSwap);
    return ok("char_open");
  }
  if (t.equalsIgnoreCase("action.char.close")
      || (t.equalsIgnoreCase("world.pane.CharacterSwap")
          && (act.equalsIgnoreCase("close") || act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("hide")))) {
    m_paneManager.dismissRegisteredPane(MainInterfacePanes::CharacterSwap);
    return ok("char_close");
  }
  if (t.equalsIgnoreCase("action.char.toggle")
      || (t.equalsIgnoreCase("world.pane.CharacterSwap") && (act.equalsIgnoreCase("toggle") || act.equalsIgnoreCase("click")))) {
    bool shown = m_paneManager.toggleRegisteredPane(MainInterfacePanes::CharacterSwap);
    return ok(shown ? "char_open" : "char_closed");
  }
  if (t.beginsWith("action.char.") || t.contains("CharacterSwap.widget.charSelector")) {
    auto swapPane = as<CharSelectionPane>(m_paneManager.maybeRegisteredPane(MainInterfacePanes::CharacterSwap));
    if (!swapPane)
      return fail("characterswap_unavailable");
    if (t.equalsIgnoreCase("action.char.selectByName") || t.beginsWith("action.char.selectByName:")) {
      String name = args.optString("name").value("");
      if (name.empty() && t.contains(":"))
        name = t.split(":", 1).get(1);
      if (!swapPane->selectCharacterByName(name))
        return fail("character_not_found");
      return ok(strf("selected:{}", name));
    }
    if (t.equalsIgnoreCase("action.char.search") || t.beginsWith("action.char.search:")) {
      String q = args.optString("text").value("");
      if (q.empty() && t.contains(":"))
        q = t.split(":", 1).get(1);
      swapPane->setSearchFilter(q);
      return ok(strf("search:{}", q));
    }
    if (t.equalsIgnoreCase("action.char.clearSearch")) {
      swapPane->agentClearSearch();
      return ok("clearSearch");
    }
    if (t.equalsIgnoreCase("action.char.page.up") || t.equalsIgnoreCase("action.char.pageUp")
        || t.equalsIgnoreCase("action.char.shift.up")) {
      swapPane->agentShiftPage(-1);
      return ok(strf("page_up:{}", swapPane->agentScrollOffset()));
    }
    if (t.equalsIgnoreCase("action.char.page.down") || t.equalsIgnoreCase("action.char.pageDown")
        || t.equalsIgnoreCase("action.char.shift.down")) {
      int delta = 1;
      if (args.contains("delta"))
        delta = args.getInt("delta");
      swapPane->agentShiftPage(delta);
      return ok(strf("page_down:{}", swapPane->agentScrollOffset()));
    }
    if (t.equalsIgnoreCase("action.char.list")) {
      JsonArray names;
      for (auto const& n : swapPane->visibleCharacterNames())
        names.append(n);
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"id", t}, {"action", act}, {"detail", "char_list"}, {"scroll", swapPane->agentScrollOffset()},
                  {"names", names}}}};
    }
    for (unsigned plate = 1; plate <= 4; ++plate) {
      if (t.equalsIgnoreCase(strf("action.char.plate.{}", plate))
          || t.equalsIgnoreCase(strf("world.pane.CharacterSwap.widget.charSelector{}", plate))) {
        if (!swapPane->selectCharacterPlate(plate))
          return fail("bad_plate");
        return ok(strf("plate:{}", plate));
      }
    }
  }

  auto parsed = AgentUi::parseId(t);
  if (!parsed)
    return fail("bad_id");

  auto runWidgetActions = [&](Widget* root) -> Json {
    if (!root || !parsed->widgetPath)
      return fail("widget_path_missing");
    Maybe<String> eid = t;
    if (act.equalsIgnoreCase("setText") || act.equalsIgnoreCase("set")) {
      String text = args.optString("text").value(args.optString("value").value(""));
      if (!AgentUi::setWidgetText(root, *parsed->widgetPath, text, eid))
        return fail("setText_failed");
      return ok("setText");
    }
    if (act.equalsIgnoreCase("focus")) {
      if (!AgentUi::focusWidget(root, *parsed->widgetPath, eid))
        return fail("focus_failed");
      return ok("focus");
    }
    if (act.equalsIgnoreCase("setVal") || act.equalsIgnoreCase("setValue") || act.equalsIgnoreCase("setSelected")
        || act.equalsIgnoreCase("setChecked")) {
      Json value = args.get("value", args.get("index", args.get("checked", Json())));
      if (value.isNull())
        return fail("missing_value");
      if (!AgentUi::setWidgetValue(root, *parsed->widgetPath, value, eid))
        return fail("setValue_failed");
      return ok("setValue");
    }
    if (!AgentUi::invokeWidget(root, *parsed->widgetPath, eid, act, args))
      return fail("widget_invoke_failed");
    return ok("widget_click");
  };

  auto resolveTransientPane = [&](String const& name) -> PanePtr {
    if (name.equalsIgnoreCase("MerchantPane"))
      return m_merchantWindow;
    if (name.equalsIgnoreCase("ContainerPane"))
      return m_containerPane;
    if (name.equalsIgnoreCase("CraftingPane"))
      return m_craftingWindow;
    if (name.equalsIgnoreCase("TeleportDialog"))
      return m_teleportDialog;
    // G3 quest modals — resolve by class among displayed panes
    if (name.equalsIgnoreCase("NewQuestInterface") || name.equalsIgnoreCase("NewQuest")
        || name.equalsIgnoreCase("QuestOffer")) {
      for (auto const& pane : m_paneManager.getAllPanes()) {
        if (pane && m_paneManager.isDisplayed(pane) && as<NewQuestInterface>(pane.get()))
          return pane;
      }
      return {};
    }
    if (name.equalsIgnoreCase("QuestCompleteInterface") || name.equalsIgnoreCase("QuestComplete")) {
      for (auto const& pane : m_paneManager.getAllPanes()) {
        if (pane && m_paneManager.isDisplayed(pane) && as<QuestCompleteInterface>(pane.get()))
          return pane;
      }
      return {};
    }
    if (name.equalsIgnoreCase("QuestFailedInterface") || name.equalsIgnoreCase("QuestFailed")) {
      for (auto const& pane : m_paneManager.getAllPanes()) {
        if (pane && m_paneManager.isDisplayed(pane) && as<QuestFailedInterface>(pane.get()))
          return pane;
      }
      return {};
    }
    if (name.beginsWith("ScriptPane.")) {
      String idStr = name.substr(String("ScriptPane.").size());
      try {
        EntityId eid = lexicalCast<EntityId>(idStr);
        if (auto p = m_interactionScriptPanes.maybe(eid))
          return *p;
      } catch (...) {
      }
      return {};
    }
    if (name.equalsIgnoreCase("ScriptPane")) {
      for (auto const& pair : m_interactionScriptPanes) {
        if (pair.second && m_paneManager.isDisplayed(pair.second))
          return pair.second;
      }
      return {};
    }
    // Fallback: match displayed pane by widget name
    for (auto const& pane : m_paneManager.getAllPanes()) {
      if (pane && pane->name().equalsIgnoreCase(name))
        return pane;
    }
    return {};
  };

  // options.child.*
  if ((parsed->context == "options" && parsed->kind == "child") || t.beginsWith("options.child.")) {
    String childName = (parsed->context == "options" && parsed->kind == "child") ? parsed->name
                                                                                 : t.substr(String("options.child.").size());
    if (childName.contains(".widget."))
      childName = childName.split(".widget.").get(0);
    if (!m_optionsMenu)
      return fail("options_unavailable");
    if (parsed->widgetPath) {
      auto child = m_optionsMenu->agentChildPane(childName);
      if (!child)
        return fail("options_child_not_found");
      return runWidgetActions(child.get());
    }
    if (act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("close") || act.equalsIgnoreCase("hide")) {
      if (!m_optionsMenu->agentDismissChild(childName))
        return fail("options_child_not_displayed");
      return ok("dismiss");
    }
    // Ensure Options pane is up, then open child
    m_paneManager.displayRegisteredPane(MainInterfacePanes::Options);
    if (!m_optionsMenu->agentOpenChild(childName))
      return fail("unknown_options_child");
    return ok(strf("open:{}", childName));
  }

  // world.transient.*
  if (parsed->context == "world" && parsed->kind == "transient") {
    auto pane = resolveTransientPane(parsed->name);
    if (!pane)
      return fail("transient_not_found");
    if (parsed->widgetPath)
      return runWidgetActions(pane.get());

    // G3 quest typed actions → button callbacks (accept/decline/close)
    bool isQuestTransient = as<NewQuestInterface>(pane.get()) || as<QuestCompleteInterface>(pane.get())
        || as<QuestFailedInterface>(pane.get());
    if (isQuestTransient) {
      Maybe<String> eid = t;
      if (act.equalsIgnoreCase("accept") || act.equalsIgnoreCase("yes") || act.equalsIgnoreCase("ok")) {
        if (!AgentUi::invokeWidget(pane.get(), "btnAccept", eid, String("click")))
          return fail("quest_accept_missing");
        return ok("quest_accept");
      }
      if (act.equalsIgnoreCase("decline") || act.equalsIgnoreCase("no") || act.equalsIgnoreCase("reject")) {
        if (!AgentUi::invokeWidget(pane.get(), "btnDecline", eid, String("click")))
          return fail("quest_decline_missing");
        return ok("quest_decline");
      }
      if (act.equalsIgnoreCase("close") || act.equalsIgnoreCase("cancel") || act.equalsIgnoreCase("dismiss")
          || act.equalsIgnoreCase("hide")) {
        // Prefer titled close control; fall back to dismissPane
        if (AgentUi::invokeWidget(pane.get(), "close", eid, String("click"))
            || AgentUi::invokeWidget(pane.get(), "btnClose", eid, String("click")))
          return ok("quest_close");
        if (!m_paneManager.isDisplayed(pane))
          return fail("transient_not_displayed");
        m_paneManager.dismissPane(pane);
        return ok("dismiss");
      }
    }

    if (act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("close") || act.equalsIgnoreCase("hide")) {
      if (!m_paneManager.isDisplayed(pane))
        return fail("transient_not_displayed");
      m_paneManager.dismissPane(pane);
      return ok("dismiss");
    }
    if (act.equalsIgnoreCase("focus") || act.equalsIgnoreCase("display") || act.equalsIgnoreCase("open")
        || act.equalsIgnoreCase("show") || act.equalsIgnoreCase("click") || act.equalsIgnoreCase("invoke")) {
      if (!m_paneManager.isDisplayed(pane))
        return fail("transient_not_displayed");
      m_paneManager.bringToTop(pane);
      return ok("focus");
    }

    // G-M0 MerchantPane typed actions (prefer thin merchant.*; ui.invoke fallback).
    if (auto merchant = as<MerchantPane>(pane.get())) {
      if (act.equalsIgnoreCase("list") || act.equalsIgnoreCase("items")) {
        size_t limit = (size_t)clamp(args.getInt("limit", 32), (int64_t)1, (int64_t)128);
        return JsonObject{{"ok", true}, {"result", merchant->agentListItems(limit)}};
      }
      if (act.equalsIgnoreCase("buy")) {
        size_t slot = (size_t)max<int64_t>(0, args.getInt("slot", 0));
        int count = (int)max<int64_t>(1, args.getInt("count", 1));
        bool dryRun = args.getBool("dryRun", false);
        return merchant->agentBuy(slot, count, dryRun);
      }
      if (act.equalsIgnoreCase("sell")) {
        int count = (int)max<int64_t>(1, args.getInt("count", 1));
        bool dryRun = args.getBool("dryRun", false);
        return merchant->agentSell(count, dryRun);
      }
    }

    // G-M2 CraftingPane typed actions (prefer thin craft.*; ui.invoke fallback).
    if (auto crafting = as<CraftingPane>(pane.get())) {
      if (act.equalsIgnoreCase("list") || act.equalsIgnoreCase("recipes")) {
        size_t limit = (size_t)clamp(args.getInt("limit", 32), (int64_t)1, (int64_t)128);
        return JsonObject{{"ok", true}, {"result", crafting->agentListRecipes(limit)}};
      }
      if (act.equalsIgnoreCase("craft") || act.equalsIgnoreCase("start") || act.equalsIgnoreCase("make")) {
        size_t recipe = (size_t)max<int64_t>(0, args.getInt("recipe", args.getInt("slot", 0)));
        int count = (int)max<int64_t>(1, args.getInt("count", 1));
        bool dryRun = args.getBool("dryRun", false);
        // Keep-both: instant/make → agentCraft (¬timer); start/craft → agentStartCraft (timed-aware).
        if (act.equalsIgnoreCase("make") || args.getBool("instant", false))
          return crafting->agentCraft(recipe, count, dryRun);
        return crafting->agentStartCraft(recipe, count, dryRun);
      }
    }

    // G-M1 ContainerPane typed actions (prefer thin container.*; ui.invoke fallback).
    if (as<ContainerPane>(pane.get()) && m_containerInteractor) {
      if (act.equalsIgnoreCase("take")) {
        if (!m_containerInteractor->containerOpen())
          return fail("container_not_open");
        size_t slot = (size_t)max<int64_t>(0, args.getInt("slot", 0));
        size_t count = (size_t)max<int64_t>(1, args.getInt("count", 1));
        bool dryRun = args.getBool("dryRun", false);
        auto container = m_containerInteractor->openContainer();
        if (!container)
          return fail("container_not_open");
        if (slot >= container->containerSize())
          return fail("out_of_range");
        if (dryRun) {
          auto items = container->containerItems();
          String name;
          int64_t have = 0;
          if (slot < items.size() && items[slot]) {
            name = items[slot]->name();
            have = (int64_t)items[slot]->count();
          }
          return JsonObject{{"ok", true},
              {"result",
                  JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)count}, {"have", have},
                      {"name", name}, {"dryRun", true}}}};
        }
        m_containerInteractor->takeFromContainerSlot(slot, count);
        return ok("container_take");
      }
      if (act.equalsIgnoreCase("put")) {
        if (!m_containerInteractor->containerOpen())
          return fail("container_not_open");
        size_t slot = (size_t)max<int64_t>(0, args.getInt("slot", 0));
        size_t count = (size_t)max<int64_t>(1, args.getInt("count", 1));
        bool dryRun = args.getBool("dryRun", false);
        auto inv = m_client->mainPlayer()->inventory();
        if (!inv)
          return fail("no_inventory");
        ItemPtr src = inv->swapSlotItem();
        if (!src || src->empty())
          return fail("not_found");
        if (dryRun) {
          return JsonObject{{"ok", true},
              {"result",
                  JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)min(count, (size_t)src->count())},
                      {"name", src->name()}, {"dryRun", true}}}};
        }
        auto toPut = src->take(min(count, (size_t)src->count()));
        if (!src->count())
          inv->setSwapSlotItem({});
        m_containerInteractor->addToContainer(toPut);
        return ok("container_put");
      }
    }

    return fail("unsupported_transient_action");
  }

  if (parsed->context == "world" && parsed->kind == "pane") {
    auto paneId = paneFromName(parsed->name);
    if (!paneId)
      return fail("unknown_pane");
    // F6: Cockpit/Tech stay unregistered while DenseUint32 OFF — typed refuse.
    if (parsed->name.equalsIgnoreCase("Cockpit") || parsed->name.equalsIgnoreCase("Tech")) {
      auto pane = m_paneManager.maybeRegisteredPane(*paneId);
      if (!pane) {
        return JsonObject{{"ok", false}, {"error", "pane_reserved_dense_uint32_off"},
            {"hint", "Cockpit/Tech are reserved_unregistered; DenseUint32 stays OFF"}};
      }
    }
    auto pane = m_paneManager.maybeRegisteredPane(*paneId);
    if (!pane)
      return fail("pane_unregistered");

    if (parsed->widgetPath)
      return runWidgetActions(pane.get());

    if (act.equalsIgnoreCase("display") || act.equalsIgnoreCase("open") || act.equalsIgnoreCase("show")
        || act.equalsIgnoreCase("click") || act.equalsIgnoreCase("invoke")) {
      m_paneManager.displayRegisteredPane(*paneId);
      return ok("display");
    }
    if (act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("close") || act.equalsIgnoreCase("hide")) {
      m_paneManager.dismissRegisteredPane(*paneId);
      return ok("dismiss");
    }
    if (act.equalsIgnoreCase("toggle")) {
      bool shown = m_paneManager.toggleRegisteredPane(*paneId);
      return ok(shown ? "open" : "closed");
    }
    return fail("unsupported_pane_action");
  }

  return fail("unknown_target");
}

}
