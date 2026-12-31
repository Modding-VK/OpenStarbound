#include "StarTitleScreen.hpp"
#include "StarEncode.hpp"
#include "StarGuiReader.hpp"
#include "StarRoot.hpp"
#include "StarJsonExtra.hpp"
#include "StarPlayer.hpp"
#include "StarGuiContext.hpp"
#include "StarPaneManager.hpp"
#include "StarButtonWidget.hpp"
#include "StarListWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarItemSlotWidget.hpp"
#include "StarGamepadExtra.hpp"
#include "StarGamepadFocusWidgets.hpp"
#include "StarInputEvent.hpp"
#include "StarCharSelection.hpp"
#include "StarCharCreation.hpp"
#include "StarTextBoxWidget.hpp"
#include "StarCanvasWidget.hpp"
#include "StarWidgetLuaBindings.hpp"
#include "StarOptionsMenu.hpp"
#include "StarModsMenu.hpp"
#include "StarAssets.hpp"
#include "StarCelestialDatabase.hpp"
#include "StarEnvironmentPainter.hpp"
#include "StarAgentUi.hpp"
#include "StarBiMap.hpp"
#include "StarSet.hpp"

namespace Star {

TitleScreen::TitleScreen(PlayerStoragePtr playerStorage, MixerPtr mixer, UniverseClientPtr client)
  : m_playerStorage(playerStorage), m_client(std::move(client)), m_skipMultiPlayerConnection(false), m_mixer(mixer) {
  m_titleState = TitleState::Quit;

  auto assets = Root::singleton().assets();

  m_guiContext = GuiContext::singletonPtr();

  m_celestialDatabase = make_shared<CelestialMasterDatabase>();
  auto randomWorld = m_celestialDatabase->findRandomWorld(10, 50, [this](CelestialCoordinate const& coordinate) {
      return is<TerrestrialWorldParameters>(m_celestialDatabase->parameters(coordinate)->visitableParameters());
    }).take();

  if (auto name = m_celestialDatabase->name(randomWorld))
    Logger::info("Title world is {} @ CelestialWorld:{}", Text::stripEscapeCodes(*name), randomWorld);

  Logger::info("[TitleScreen] creating sky backdrop");
  SkyParameters skyParameters(randomWorld, m_celestialDatabase);
  m_skyBackdrop = make_shared<Sky>(skyParameters, true);

  Logger::info("[TitleScreen] loading music description");
  m_musicTrack = make_shared<AmbientNoisesDescription>(assets->json("/interface/windowconfig/title.config:music").toObject(), "/");

  Logger::info("[TitleScreen] initializing main menu");
  initMainMenu();
  Logger::info("[TitleScreen] initializing character selection");
  initCharSelectionMenu();
  Logger::info("[TitleScreen] initializing character creation");
  initCharCreationMenu();
  Logger::info("[TitleScreen] initializing multiplayer menus");
  initMultiPlayerMenu();
  Logger::info("[TitleScreen] initializing mods menu");
  initModsMenu();

  resetState();
  Logger::info("[TitleScreen] ready");
}

void TitleScreen::renderInit(RendererPtr renderer) {
  m_renderer = std::move(renderer);
  m_environmentPainter = make_shared<EnvironmentPainter>(m_renderer);
}

void TitleScreen::render() {
  auto assets = Root::singleton().assets();

  float pixelRatio = m_guiContext->interfaceScale();
  Vec2F screenSize = Vec2F(m_guiContext->windowSize());
  auto skyRenderData = m_skyBackdrop->renderData();

  float pixelRatioBasis = screenSize[1] / 1080.0f;
  float starAndDebrisRatio = lerp(0.0625f, pixelRatioBasis * 2.0f, pixelRatio);
  float orbiterAndPlanetRatio = lerp(0.125f, pixelRatioBasis * 3.0f, pixelRatio);

  m_environmentPainter->renderStars(starAndDebrisRatio, screenSize, skyRenderData);
  m_environmentPainter->renderDebrisFields(starAndDebrisRatio, screenSize, skyRenderData);
  m_environmentPainter->renderBackOrbiters(orbiterAndPlanetRatio, screenSize, skyRenderData);
  m_environmentPainter->renderPlanetHorizon(orbiterAndPlanetRatio, screenSize, skyRenderData);
  m_environmentPainter->renderSky(screenSize, skyRenderData);
  m_environmentPainter->renderFrontOrbiters(orbiterAndPlanetRatio, screenSize, skyRenderData);

  m_renderer->flush();

  auto skyBackdropDarken = jsonToColor(assets->json("/interface/windowconfig/title.config:skyBackdropDarken"));
  m_renderer->render(renderFlatRect(RectF(0, 0, windowWidth(), windowHeight()), skyBackdropDarken.toRgba(), 0.0f));

  m_renderer->flush();

  if (auto canvas = m_backgroundMenu->findChild("canvas")) {
    canvas->setPosition(Vec2I());
    canvas->setSize(Vec2I(m_guiContext->windowInterfaceSize()));
  }
  m_scriptComponent->invoke("render", JsonObject{{"interfaceScale", interfaceScale()}
  });

  m_renderer->flush();
  m_backgroundMenu->render(RectI(Vec2I(), Vec2I(m_guiContext->windowInterfaceSize())));
  m_paneManager.render();
  renderCursor();

  m_renderer->flush();
}

namespace {
bool titleFocusable(Widget* widget) {
  if (!widget || !widget->active() || !widget->visibility() || widget->mouseTransparent())
    return false;
  if (widget->size()[0] <= 0 || widget->size()[1] <= 0)
    return false;
  return (bool)as<ButtonWidget>(widget) || (bool)as<ItemSlotWidget>(widget);
}

void collectTitleFocusables(Widget* root, List<Widget*>& out) {
  if (!root || !root->active() || !root->visibility())
    return;
  if (titleFocusable(root))
    out.append(root);
  for (size_t i = 0; i < root->numChildren(); ++i)
    collectTitleFocusables(root->getChildNum(i).get(), out);
}

void collectTitleFocusablesAcrossTitlePanes(PaneManager& panes, List<Widget*>& out) {
  Set<Widget*> seen;
  for (auto const& pane : panes.getAllPanes()) {
    if (!pane || !pane->active() || !pane->visibility())
      continue;
    List<Widget*> local;
    collectTitleFocusables(pane.get(), local);
    for (auto* w : local) {
      if (seen.add(w))
        out.append(w);
    }
  }
}

size_t resolveTitleFocusIndex(List<Widget*> const& widgets, Widget* focus) {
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

void clearTitleFocusVisual(Widget* widget) {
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

void applyTitleFocus(Widget*& focusSlot, Widget* next, List<Widget*> const& live) {
  // Drop before clearTitleFocusVisual: the previous widget may already be gone.
  dropGamepadFocusIfReleased(focusSlot, live);
  if (focusSlot && focusSlot != next)
    clearTitleFocusVisual(focusSlot);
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

bool TitleScreen::handleInputEvent(InputEvent const& event) {
  if (auto mouseMove = event.ptr<MouseMoveEvent>())
    m_cursorScreenPos = Vec2I(mouseMove->mousePosition);

  // Extra 5: keyboard Extra menu nav on title (arrows / Tab / Enter).
  // Single path with ClientApp pad binds — only when Extra ON and pad path inactive.
  if (auto keyDown = event.ptr<KeyDownEvent>()) {
    bool textCapture = textInputActive();
    bool keyboardExtraNav = GamepadExtra::enabled() && !GamepadExtra::active();
    if (!textCapture && keyboardExtraNav) {
      Key key = keyDown->key;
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
    if (GuiContext::singleton().actions(event).contains(InterfaceAction::TitleBack)) {
      back();
      gamepadClearHudFocus();
      return true;
    }
  }

  return m_paneManager.sendInputEvent(event);
}

bool TitleScreen::gamepadNavigateButtons(Vec2F direction) {
  auto top = m_paneManager.topPane({PaneLayer::Hud, PaneLayer::ModalWindow, PaneLayer::Window});
  if (!top)
    return false;

  List<Widget*> focusables;
  collectTitleFocusablesAcrossTitlePanes(m_paneManager, focusables);
  if (focusables.empty())
    return false;

  gamepadFocusForNavigation(m_gamepadFocusWidget, focusables);
  size_t current = resolveTitleFocusIndex(focusables, m_gamepadFocusWidget);
  List<Vec2F> centers;
  centers.reserve(focusables.size());
  for (auto* w : focusables)
    centers.append(Vec2F(w->screenBoundRect().center()));

  size_t next = current;
  if (auto picked = GamepadExtra::pickNeighborButton(centers, current, direction))
    next = *picked;

  applyTitleFocus(m_gamepadFocusWidget, focusables[next], focusables);
  return true;
}

bool TitleScreen::menuCycleFocus(int delta) {
  if (delta == 0)
    return false;
  auto top = m_paneManager.topPane({PaneLayer::Hud, PaneLayer::ModalWindow, PaneLayer::Window});
  if (!top)
    return false;

  List<Widget*> focusables;
  collectTitleFocusablesAcrossTitlePanes(m_paneManager, focusables);
  if (focusables.empty())
    return false;

  gamepadFocusForNavigation(m_gamepadFocusWidget, focusables);
  size_t current = resolveTitleFocusIndex(focusables, m_gamepadFocusWidget);
  int n = (int)focusables.size();
  int next = ((int)current + delta) % n;
  if (next < 0)
    next += n;
  applyTitleFocus(m_gamepadFocusWidget, focusables[(size_t)next], focusables);
  return true;
}

bool TitleScreen::gamepadPointerLeftClick(Vec2F windowPos) {
  // OT-400+: pad confirm = real MouseButton Down+Up (≠ ButtonWidget::activate).
  GamepadExtra::noteSoftPointerActivity();
  bool hit = m_paneManager.sendInputEvent(MouseButtonDownEvent{MouseButton::Left, windowPos});
  m_paneManager.sendInputEvent(MouseButtonUpEvent{MouseButton::Left, windowPos});
  return hit;
}

bool TitleScreen::gamepadConfirmFocusedButton() {
  if (!m_gamepadFocusWidget) {
    if (!gamepadNavigateButtons(Vec2F(0, -1)))
      return false;
  }
  auto top = m_paneManager.topPane({PaneLayer::Hud, PaneLayer::ModalWindow, PaneLayer::Window});
  if (!top || !m_gamepadFocusWidget)
    return false;

  List<Widget*> focusables;
  collectTitleFocusablesAcrossTitlePanes(m_paneManager, focusables);
  gamepadFocusForNavigation(m_gamepadFocusWidget, focusables);
  if (!m_gamepadFocusWidget || !focusables.contains(m_gamepadFocusWidget)) {
    m_gamepadFocusWidget = nullptr;
    return false;
  }

  Vec2F center = Vec2F(m_gamepadFocusWidget->screenBoundRect().center()) * interfaceScale();
  bool clicked = gamepadPointerLeftClick(center);
  // Save, delete, and character plates can rebuild the focused button.
  dropGamepadFocusUnlessInPanes(m_gamepadFocusWidget, m_paneManager);
  return clicked;
}

void TitleScreen::gamepadClearHudFocus() {
  dropGamepadFocusUnlessInPanes(m_gamepadFocusWidget, m_paneManager);
  clearTitleFocusVisual(m_gamepadFocusWidget);
  m_gamepadFocusWidget = nullptr;
}

void TitleScreen::gamepadBack() {
  back();
  gamepadClearHudFocus();
}

void TitleScreen::update(float dt) {
  dropGamepadFocusUnlessInPanes(m_gamepadFocusWidget, m_paneManager);
  m_cursor.update(dt);

  for (auto p : m_rightAnchoredButtons)
    p.first->setPosition(Vec2I(m_guiContext->windowWidth() / m_guiContext->interfaceScale(), 0) + p.second);
  m_mainMenu->determineSizeFromChildren();
  m_backgroundMenu->determineSizeFromChildren();

  m_skyBackdrop->update(dt);
  m_environmentPainter->update(dt);

  m_backgroundMenu->update(dt);
  m_paneManager.update(dt);

  m_scriptComponent->update(dt);
  if (!finishedState()) {
    if (auto audioSample = m_musicTrackManager.updateAmbient(m_musicTrack, m_skyBackdrop->isDayTime())) {
      m_currentMusicTrack = audioSample;
      audioSample->setMixerGroup(MixerGroup::Music);
      audioSample->setLoops(0);
      m_mixer->play(audioSample);
    }
  }
}

bool TitleScreen::textInputActive() const {
  return m_paneManager.keyboardCapturedForTextInput();
}

TitleScreen::TitlePaneManager* TitleScreen::paneManager() {
  return &m_paneManager;
}

TitleState TitleScreen::currentState() const {
  return m_titleState;
}

bool TitleScreen::finishedState() const {
  switch (m_titleState) {
    case TitleState::StartSinglePlayer:
    case TitleState::StartMultiPlayer:
    case TitleState::Quit:
      return true;
    default:
      return false;
  }
}

void TitleScreen::resetState() {
  switchState(TitleState::Main);
  if (m_currentMusicTrack)
    m_currentMusicTrack->setVolume(1.0f, 4.0f);
}

void TitleScreen::goToMultiPlayerSelectCharacter(bool skipConnection) {
  m_skipMultiPlayerConnection = skipConnection;
  switchState(TitleState::MultiPlayerSelectCharacter);
}

void TitleScreen::stopMusic() {
  if (m_currentMusicTrack)
    m_currentMusicTrack->stop(8.0f);
}

PlayerPtr TitleScreen::currentlySelectedPlayer() const {
  return m_mainAppPlayer;
}

String TitleScreen::multiPlayerAddress() const {
  return m_connectionAddress;
}

void TitleScreen::setMultiPlayerAddress(String address) {
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("address")->setText(address);
  m_connectionAddress = std::move(address);
}

String TitleScreen::multiPlayerPort() const {
  return m_connectionPort;
}

void TitleScreen::setMultiPlayerPort(String port) {
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("port")->setText(port);
  m_connectionPort = std::move(port);
}

String TitleScreen::multiPlayerAccount() const {
  return m_account;
}

void TitleScreen::setMultiPlayerAccount(String account) {
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("account")->setText(account);
  m_account = std::move(account);
}

String TitleScreen::multiPlayerPassword() const {
  return m_password;
}

void TitleScreen::setMultiPlayerPassword(String password) {
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("password")->setText(password);
  m_password = std::move(password);
}

bool TitleScreen::multiPlayerForceLegacy() const {
  return m_forceLegacy;
}

void TitleScreen::setMultiPlayerForceLegacy(bool const& forceLegacy) {
  m_multiPlayerMenu->fetchChild<ButtonWidget>("legacyCheckbox")->setChecked(forceLegacy);
  m_forceLegacy = forceLegacy;
}

void TitleScreen::initMainMenu() {
  m_mainMenu = make_shared<Pane>();
  auto backMenu = make_shared<Pane>();

  auto assets = Root::singleton().assets();
  auto config = assets->json("/interface/windowconfig/title.config");

  StringMap<WidgetCallbackFunc> buttonCallbacks;
  buttonCallbacks["singleplayer"] = [=](Widget*) { switchState(TitleState::SinglePlayerSelectCharacter); };
  buttonCallbacks["multiplayer"] = [=](Widget*) { switchState(TitleState::MultiPlayerSelectCharacter); };
  buttonCallbacks["options"] = [=](Widget*) { switchState(TitleState::Options); };
  buttonCallbacks["quit"] = [=](Widget*) { switchState(TitleState::Quit); };
  buttonCallbacks["back"] = [=](Widget*) { back(); };
  buttonCallbacks["mods"] = [=](Widget*) { switchState(TitleState::Mods); };

  for (auto buttonConfig : config.getArray("mainMenuButtons")) {
    String key = buttonConfig.getString("key");
    String image = buttonConfig.getString("button");
    String imageHover = buttonConfig.getString("hover");
    Vec2I offset = jsonToVec2I(buttonConfig.get("offset"));
    WidgetCallbackFunc callback = buttonCallbacks.get(key);
    bool rightAnchored = buttonConfig.getBool("rightAnchored", false);

    auto button = make_shared<ButtonWidget>(callback, image, imageHover, "", "");
    button->setPosition(offset);

    if (rightAnchored)
      m_rightAnchoredButtons.append({button, offset});

    if (key == "back")
      backMenu->addChild(key, button);
    else
      m_mainMenu->addChild(key, button);
  }

  m_mainMenu->setAnchor(PaneAnchor::BottomLeft);
  m_mainMenu->lockPosition();

  backMenu->determineSizeFromChildren();
  backMenu->setAnchor(PaneAnchor::BottomLeft);
  backMenu->lockPosition();
  
  m_backgroundMenu = make_shared<Pane>();
  m_backgroundMenu->setAnchor(PaneAnchor::BottomLeft);
  m_backgroundMenu->lockPosition();
  m_backgroundMenu->addChild("canvas", make_shared<CanvasWidget>());
  m_backgroundMenu->show();

  m_paneManager.registerPane("mainMenu", PaneLayer::Hud, m_mainMenu);
  m_paneManager.registerPane("backMenu", PaneLayer::Hud, backMenu);

  m_scriptComponent = make_shared<ScriptComponent>();
  m_scriptComponent->setLuaRoot(make_shared<LuaRoot>());
  m_scriptComponent->addCallbacks("background", LuaBindings::makeWidgetCallbacks(m_backgroundMenu.get()));
  m_scriptComponent->addCallbacks("widget", LuaBindings::makeWidgetCallbacks(m_mainMenu.get()));
  m_scriptComponent->setScripts(jsonToStringList(config.getArray("scripts", JsonArray())));
  m_scriptComponent->init();
}

void TitleScreen::initCharSelectionMenu() {
  auto deleteDialog = make_shared<Pane>();

  GuiReader reader;

  reader.registerCallback("delete", [=](Widget*) { deleteDialog->dismiss(); });
  reader.registerCallback("cancel", [=](Widget*) { deleteDialog->dismiss(); });

  reader.construct(Root::singleton().assets()->json("/interface/windowconfig/deletedialog.config"), deleteDialog.get());

  auto charSelectionMenu = make_shared<CharSelectionPane>(m_playerStorage, [=]() {
      if (m_titleState == TitleState::SinglePlayerSelectCharacter)
        switchState(TitleState::SinglePlayerCreateCharacter);
      else if (m_titleState == TitleState::MultiPlayerSelectCharacter)
        switchState(TitleState::MultiPlayerCreateCharacter);
    }, [=](PlayerPtr mainPlayer) {
      m_mainAppPlayer = mainPlayer;
      m_playerStorage->moveToFront(m_mainAppPlayer->uuid());
      if (m_titleState == TitleState::SinglePlayerSelectCharacter) {
        switchState(TitleState::StartSinglePlayer);
        } else if (m_titleState == TitleState::MultiPlayerSelectCharacter) {
          if (m_skipMultiPlayerConnection)
            switchState(TitleState::StartMultiPlayer);
          else
            switchState(TitleState::MultiPlayerConnect);
        }
    }, [=](Uuid playerUuid) {
      auto deleteDialog = m_paneManager.registeredPane("deleteDialog");
      deleteDialog->fetchChild<ButtonWidget>("delete")->setCallback([=](Widget*) {
        m_playerStorage->deletePlayer(playerUuid);
        deleteDialog->dismiss();
      });
      m_paneManager.displayRegisteredPane("deleteDialog");
    });
  charSelectionMenu->setAnchor(PaneAnchor::Center);
  charSelectionMenu->lockPosition();

  charSelectionMenu->setPlatesWillRebuildCallback([this, charSelectionMenu]() {
      // updateCharacterPlates recreates the trash button and releases the old one.
      if (gamepadFocusInside(charSelectionMenu.get(), m_gamepadFocusWidget)) {
        clearTitleFocusVisual(m_gamepadFocusWidget);
        m_gamepadFocusWidget = nullptr;
      }
    });
  m_paneManager.registerPane("deleteDialog", PaneLayer::ModalWindow, deleteDialog, [=](PanePtr const&) {
      charSelectionMenu->updateCharacterPlates();
    });
  m_paneManager.registerPane("charSelectionMenu", PaneLayer::Hud, charSelectionMenu);
}

void TitleScreen::initCharCreationMenu() {
  auto charCreationMenu = make_shared<CharCreationPane>([=](PlayerPtr newPlayer) {
    if (newPlayer) {
      m_mainAppPlayer = newPlayer;
      m_playerStorage->savePlayer(m_mainAppPlayer);
      m_playerStorage->moveToFront(m_mainAppPlayer->uuid());
    }
    back();
  });
  charCreationMenu->setAnchor(PaneAnchor::Center);
  charCreationMenu->lockPosition();

  m_paneManager.registerPane("charCreationMenu", PaneLayer::Hud, charCreationMenu);
}


void TitleScreen::populateServerList(ListWidgetPtr list){
  if (!m_serverList.isNull()) {
    // clear() releases the list items, including a focused delete button.
    if (gamepadFocusInside(list.get(), m_gamepadFocusWidget)) {
      clearTitleFocusVisual(m_gamepadFocusWidget);
      m_gamepadFocusWidget = nullptr;
    }
    list->clear();
    for (auto const& server : m_serverList.iterateArray()) {
      auto listItem = list->addItem();
      listItem->fetchChild<LabelWidget>("address")->setText(server.getString("address"));
      listItem->fetchChild<LabelWidget>("account")->setText(server.get("account", "").toString());
      listItem->setData(server);
    }
  }
};

void TitleScreen::initMultiPlayerMenu() {
  m_multiPlayerMenu = make_shared<Pane>();
  m_serverSelectPane = make_shared<Pane>();

  GuiReader readerConnect;
  GuiReader readerServer;

  m_serverList = Root::singleton().configuration()->get("serverList");
  if (!m_serverList.isType(Json::Type::Array))
    m_serverList = JsonArray();

  auto assets = Root::singleton().assets();

  readerServer.registerCallback("saveServer", [=](Widget*) {
    Json serverData = JsonObject{
      {"address", multiPlayerAddress()},
      {"account", multiPlayerAccount()},
      {"port", multiPlayerPort()},
      //{"password", multiPlayerPassword()},
      {"forceLegacy", multiPlayerForceLegacy()}
    };

    auto serverList = m_serverSelectPane->fetchChild<ListWidget>("serverSelectArea.serverList");
    if (auto const pos = serverList->selectedItem(); pos != NPos) { // Edit existing
      m_serverList = m_serverList.set(pos, serverData);
    } else { // Save new
      m_serverList = m_serverList.insert(0, serverData);
    }

    populateServerList(serverList);
    Root::singleton().configuration()->set("serverList", m_serverList);
  });

  readerServer.construct(assets->json("/interface/windowconfig/serverselect.config"), m_serverSelectPane.get());



  auto serverList = m_serverSelectPane->fetchChild<ListWidget>("serverSelectArea.serverList");
  
  serverList->registerMemberCallback("delete", [=](Widget*) {
    if (auto const pos = serverList->selectedItem(); pos != NPos) {
      m_serverList = m_serverList.eraseIndex(pos);
    }
    populateServerList(serverList);
    Root::singleton().configuration()->set("serverList", m_serverList);
  });

  serverList->setCallback([=](Widget*) {
    if (auto selectedItem = serverList->selectedWidget()) {
      if (selectedItem->findChild<ButtonWidget>("delete")->isHovered())
        return;
      auto& data = selectedItem->data();
      setMultiPlayerAddress(data.getString("address", ""));
      setMultiPlayerPort(data.getString("port", ""));
      setMultiPlayerAccount(data.getString("account", ""));
      setMultiPlayerPassword(data.getString("password", ""));
      setMultiPlayerForceLegacy(data.getBool("forceLegacy", false));

    if (auto passwordWidget = m_multiPlayerMenu->fetchChild("password"))
      passwordWidget->focus();
    }
  });

  readerConnect.registerCallback("address", [=](Widget* obj) {
      m_connectionAddress = convert<TextBoxWidget>(obj)->getText().trim();
      m_serverSelectPane->fetchChild<ButtonWidget>("save")->setVisibility(multiPlayerAddress().length() > 0);
    });

  readerConnect.registerCallback("port", [=](Widget* obj) {
      m_connectionPort = convert<TextBoxWidget>(obj)->getText().trim();
    });

  readerConnect.registerCallback("account", [=](Widget* obj) {
      m_account = convert<TextBoxWidget>(obj)->getText().trim();
    });

  readerConnect.registerCallback("password", [=](Widget* obj) {
      m_password = convert<TextBoxWidget>(obj)->getText().trim();
    });
  
  readerConnect.registerCallback("legacyCheckbox", [=](Widget* obj) {
      m_forceLegacy = convert<ButtonWidget>(obj)->isChecked();
    });

  readerConnect.registerCallback("connect", [=](Widget*) {
    switchState(TitleState::StartMultiPlayer);
    });


  readerConnect.construct(assets->json("/interface/windowconfig/multiplayer.config"), m_multiPlayerMenu.get());

  populateServerList(serverList);

  m_paneManager.registerPane("multiplayerMenu", PaneLayer::Hud, m_multiPlayerMenu);
  m_paneManager.registerPane("serverSelect", PaneLayer::Hud, m_serverSelectPane, [=](PanePtr const&) {
    serverList->clearSelected();
  });
}

void TitleScreen::initOptionsMenu(UniverseClientPtr client) {
  if (m_optionsMenu)
    return;

  Logger::info("[TitleScreen] creating options menu on demand");
  m_optionsMenu = make_shared<OptionsMenu>(&m_paneManager, client);
  m_optionsMenu->setAnchor(PaneAnchor::Center);
  m_optionsMenu->lockPosition();

  m_paneManager.registerPane("optionsMenu", PaneLayer::Hud, m_optionsMenu, [this](PanePtr const&) {
      back();
    });
}

void TitleScreen::initModsMenu() {
  auto modsMenu = make_shared<ModsMenu>();
  modsMenu->setAnchor(PaneAnchor::Center);
  modsMenu->lockPosition();

  m_paneManager.registerPane("modsMenu", PaneLayer::Hud, modsMenu, [this](PanePtr const&) {
      back();
    });
}

void TitleScreen::switchState(TitleState titleState) {
  if (m_titleState == titleState)
    return;

  gamepadClearHudFocus();
  m_paneManager.dismissAllPanes();
  m_titleState = titleState;

  // Clear the 'skip multi player connection' flag if we leave the multi player
  // menus
  if (m_titleState < TitleState::MultiPlayerSelectCharacter || m_titleState > TitleState::MultiPlayerConnect)
    m_skipMultiPlayerConnection = false;

  if (titleState == TitleState::Main) {
    m_paneManager.displayRegisteredPane("mainMenu");
  } else {
    m_paneManager.displayRegisteredPane("backMenu");

    if (titleState == TitleState::Options) {
      initOptionsMenu(m_client);
      m_paneManager.displayRegisteredPane("optionsMenu");
    } if (titleState == TitleState::Mods) {
      m_paneManager.displayRegisteredPane("modsMenu");
    } else if (titleState == TitleState::SinglePlayerSelectCharacter) {
      m_paneManager.displayRegisteredPane("charSelectionMenu");
    } else if (titleState == TitleState::SinglePlayerCreateCharacter) {
      m_paneManager.displayRegisteredPane("charCreationMenu");
    } else if (titleState == TitleState::MultiPlayerSelectCharacter) {
      m_paneManager.displayRegisteredPane("charSelectionMenu");
    } else if (titleState == TitleState::MultiPlayerCreateCharacter) {
      m_paneManager.displayRegisteredPane("charCreationMenu");
    } else if (titleState == TitleState::MultiPlayerConnect) {
      m_paneManager.displayRegisteredPane("multiplayerMenu");
      m_paneManager.displayRegisteredPane("serverSelect");
      if (auto addressWidget = m_multiPlayerMenu->fetchChild("address"))
        addressWidget->focus();
    }
  }

  if (titleState == TitleState::Quit)
    m_musicTrackManager.cancelAll();
}

void TitleScreen::back() {
  if (m_titleState == TitleState::Options)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::Mods)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::SinglePlayerSelectCharacter)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::SinglePlayerCreateCharacter)
    switchState(TitleState::SinglePlayerSelectCharacter);
  else if (m_titleState == TitleState::MultiPlayerSelectCharacter)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::MultiPlayerCreateCharacter)
    switchState(TitleState::MultiPlayerSelectCharacter);
  else if (m_titleState == TitleState::MultiPlayerConnect)
    switchState(TitleState::MultiPlayerSelectCharacter);
}

void TitleScreen::renderCursor() {
  auto assets = Root::singleton().assets();

  Vec2I cursorPos = m_cursorScreenPos;
  Vec2I cursorSize = m_cursor.size();
  Vec2I cursorOffset = m_cursor.offset();
  float cursorScale = m_cursor.scale(interfaceScale());
  Drawable cursorDrawable = m_cursor.drawable();

  cursorPos[0] -= cursorOffset[0] * cursorScale;
  cursorPos[1] -= (cursorSize[1] - cursorOffset[1]) * cursorScale;

  // OT-400: soft pointer while hardwareCursor ON + recent trackpad/mouse use.
  bool hardwareCursorOn =
      Root::singleton().configuration()->get("hardwareCursor").optBool().value(true);
  if (GamepadExtra::softPointerActive(hardwareCursorOn)) {
    m_guiContext->applicationController()->setCursorVisible(false);
    m_guiContext->drawDrawable(cursorDrawable, Vec2F(cursorPos), cursorScale);
  } else if (!m_guiContext->trySetCursor(cursorDrawable, cursorOffset, cursorScale)) {
    m_guiContext->drawDrawable(cursorDrawable, Vec2F(cursorPos), cursorScale);
  }
}

float TitleScreen::interfaceScale() const {
  return m_guiContext->interfaceScale();
}

unsigned TitleScreen::windowHeight() const {
  return m_guiContext->windowHeight();
}

unsigned TitleScreen::windowWidth() const {
  return m_guiContext->windowWidth();
}

namespace {

EnumMap<TitleState> const TitleStateNames{
  {TitleState::Main, "Main"},
  {TitleState::Options, "Options"},
  {TitleState::Mods, "Mods"},
  {TitleState::SinglePlayerSelectCharacter, "SinglePlayerSelectCharacter"},
  {TitleState::SinglePlayerCreateCharacter, "SinglePlayerCreateCharacter"},
  {TitleState::MultiPlayerSelectCharacter, "MultiPlayerSelectCharacter"},
  {TitleState::MultiPlayerCreateCharacter, "MultiPlayerCreateCharacter"},
  {TitleState::MultiPlayerConnect, "MultiPlayerConnect"},
  {TitleState::StartSinglePlayer, "StartSinglePlayer"},
  {TitleState::StartMultiPlayer, "StartMultiPlayer"},
  {TitleState::Quit, "Quit"}
};

} // namespace

String TitleScreen::agentUiScreenId() const {
  return "title";
}

Json TitleScreen::agentUiList(Maybe<String> context, Maybe<String> filter) const {
  String ctx = context.value("title");
  if (!ctx.empty() && !ctx.equalsIgnoreCase("title") && !ctx.equalsIgnoreCase("all")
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

  // G2: widget.type.* catalog (primary for context=widgets; also on title/all)
  AgentUi::appendWidgetTypeCatalog(items, filter);
  if (widgetsOnly) {
    // Still emit live widget instances from registered panes for discovery
    auto* panes = const_cast<TitleScreen*>(this)->paneManager();
    for (auto const& paneId : panes->registeredPaneIds()) {
      if (auto pane = panes->maybeRegisteredPane(paneId))
        AgentUi::collectWidgets(pane.get(), "title", paneId, widgets, filter);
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
        {"titleState", TitleStateNames.getRight(m_titleState)},
        {"items", items},
        {"widgets", widgetJson}};
  }

  // H4: title.state.<TitleState>
  for (auto const& stateName : TitleStateNames.rightValues())
    addItem(strf("title.state.{}", stateName), "state", "TitleScreen::switchState");
  addItem(strf("title.state.{}", TitleStateNames.getRight(m_titleState)), "stateCurrent", "current TitleState");

  // Convenience actions (smoke without mouse)
  addItem("action.title.back", "action", "TitleScreen::back");
  addItem("action.char.plate.1", "action", "CharSelect plate 1");
  addItem("action.char.plate.2", "action", "CharSelect plate 2");
  addItem("action.char.plate.3", "action", "CharSelect plate 3");
  addItem("action.char.plate.4", "action", "CharSelect plate 4");
  addItem("action.char.selectByName", "action", "args.name substring");
  addItem("action.char.search", "action", "args.text search filter");
  addItem("action.char.create", "action", "createCharButton");
  // G12 CharSelect deepen (title ↔ world parity)
  addItem("action.char.page.up", "action", "CharSelectionPane::agentShiftPage(-1)");
  addItem("action.char.page.down", "action", "CharSelectionPane::agentShiftPage(+1)");
  addItem("action.char.clearSearch", "action", "CharSelectionPane::agentClearSearch");
  addItem("action.char.list", "action", "visible plate names + scroll offset");
  addItem("action.charcreate.randomize", "action", "CharCreationPane::randomize");
  addItem("action.charcreate.randomizeName", "action", "CharCreationPane::randomizeName");
  addItem("action.charcreate.save", "action", "widget saveChar");
  addItem("action.charcreate.cancel", "action", "widget cancel");
  // G5 curated CharCreate
  addItem("action.charcreate.state", "action", "current species/gender/spinners");
  addItem("action.charcreate.species", "action", "args.index|name → set species");
  addItem("action.charcreate.gender", "action", "args.index → set gender");
  addItem("action.charcreate.mode", "action", "args.index → set mode");
  addItem("action.charcreate.spinner", "action", "args.name + up|down|delta");
  addItem("action.charcreate.spinner.mainSkinColor", "action", "skin color spinner");
  addItem("action.charcreate.spinner.hairStyle", "action", "hair style spinner");
  addItem("action.charcreate.spinner.shirt", "action", "shirt spinner");
  addItem("action.charcreate.spinner.pants", "action", "pants spinner");
  addItem("action.charcreate.spinner.alty", "action", "alty spinner");
  addItem("action.charcreate.spinner.heady", "action", "heady spinner");
  addItem("action.charcreate.spinner.shirtColor", "action", "shirt color spinner");
  addItem("action.charcreate.spinner.pantsColor", "action", "pants color spinner");
  addItem("action.charcreate.spinner.personality", "action", "personality spinner");
  if (auto createPane = as<CharCreationPane>(const_cast<TitleScreen*>(this)->paneManager()->maybeRegisteredPane("charCreationMenu"))) {
    size_t i = 0;
    for (auto const& sp : createPane->agentSpeciesList()) {
      addItem(strf("action.charcreate.species.{}", sp), "action", strf("set species index {}", i));
      ++i;
    }
  }
  addItem("action.multiplayer.connect", "action", "MP connect button");
  addItem("action.multiplayer.setAddress", "action", "args.text → setMultiPlayerAddress");
  addItem("action.multiplayer.setPort", "action", "args.text");
  addItem("action.multiplayer.setAccount", "action", "args.text");
  addItem("action.multiplayer.setPassword", "action", "args.text");

  auto addOptionsChild = [&](String const& name, String const& detail) {
    String id = strf("options.child.{}", name);
    String status = "closed";
    if (m_optionsMenu && m_optionsMenu->agentChildDisplayed(name))
      status = "open";
    addItem(id, "options", strf("{} · {}", detail, status));
  };
  addOptionsChild("GraphicsMenu", "OptionsMenu::displayGraphics");
  addOptionsChild("KeybindingsMenu", "OptionsMenu::displayControls");
  addOptionsChild("VoiceSettingsMenu", "OptionsMenu::displayVoiceSettings");
  addOptionsChild("BindingsMenu", "OptionsMenu::displayModBindings");
  addOptionsChild("ExplorationProfilingMenu", "OptionsMenu::displayDiagnostics");
  addOptionsChild("ExtrasMenu", "OptionsMenu::displayExtras");
  addOptionsChild("ShadersMenu", "GraphicsMenu::displayShaders");

  auto* panes = const_cast<TitleScreen*>(this)->paneManager();
  for (auto const& paneId : panes->registeredPaneIds()) {
    addItem(AgentUi::paneId("title", paneId), "pane",
        panes->registeredPaneIsDisplayed(paneId) ? "displayed" : "hidden");
    if (auto pane = panes->maybeRegisteredPane(paneId))
      AgentUi::collectWidgets(pane.get(), "title", paneId, widgets, filter);
  }

  // Live options children widget trees when open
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
      {"context", "title"},
      {"titleState", TitleStateNames.getRight(m_titleState)},
      {"items", items},
      {"widgets", widgetJson}};
}

Json TitleScreen::agentUiInvoke(String const& id, Maybe<String> action, Json const& args) {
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

  // Legacy / convenience action.* aliases
  if (t.equalsIgnoreCase("action.title.back") || (t.equalsIgnoreCase("title.state.back"))) {
    back();
    return ok("back");
  }
  if (t.beginsWith("action.title.") || t.beginsWith("title.state.")) {
    String stateName = t.beginsWith("title.state.") ? t.substr(String("title.state.").size())
                                                    : t.substr(String("action.title.").size());
    if (stateName.equalsIgnoreCase("singleplayer"))
      stateName = "SinglePlayerSelectCharacter";
    else if (stateName.equalsIgnoreCase("multiplayer"))
      stateName = "MultiPlayerSelectCharacter";
    else if (stateName.equalsIgnoreCase("main"))
      stateName = "Main";
    else if (stateName.equalsIgnoreCase("options"))
      stateName = "Options";
    else if (stateName.equalsIgnoreCase("mods"))
      stateName = "Mods";
    else if (stateName.equalsIgnoreCase("quit"))
      stateName = "Quit";

    if (!act.empty() && !act.equalsIgnoreCase("switchState") && !act.equalsIgnoreCase("click")
        && !act.equalsIgnoreCase("invoke")) {
      // allow default
    }
    try {
      switchState(TitleStateNames.getLeft(stateName));
      return ok(strf("switchState:{}", stateName));
    } catch (...) {
      return fail("unknown_title_state");
    }
  }

  auto charPane = as<CharSelectionPane>(m_paneManager.maybeRegisteredPane("charSelectionMenu"));

  if (t.equalsIgnoreCase("action.char.create")
      || t.equalsIgnoreCase("title.pane.charSelectionMenu.widget.createCharButton")) {
    if (!charPane)
      return fail("charselect_unavailable");
    if (!AgentUi::invokeWidget(charPane.get(), "createCharButton", t))
      return fail("create_button_missing");
    return ok("create");
  }

  if (t.equalsIgnoreCase("action.char.selectByName") || t.beginsWith("action.char.selectByName:")) {
    String name = args.optString("name").value("");
    if (name.empty() && t.contains(":"))
      name = t.split(":", 1).get(1);
    if (!charPane)
      return fail("charselect_unavailable");
    if (!charPane->selectCharacterByName(name))
      return fail("character_not_found");
    return ok(strf("selected:{}", name));
  }
  if (t.equalsIgnoreCase("action.char.search") || t.beginsWith("action.char.search:")) {
    String q = args.optString("text").value("");
    if (q.empty() && t.contains(":"))
      q = t.split(":", 1).get(1);
    if (!charPane)
      return fail("charselect_unavailable");
    charPane->setSearchFilter(q);
    return ok(strf("search:{}", q));
  }
  if (t.equalsIgnoreCase("action.char.clearSearch")) {
    if (!charPane)
      return fail("charselect_unavailable");
    charPane->agentClearSearch();
    return ok("clearSearch");
  }
  if (t.equalsIgnoreCase("action.char.page.up") || t.equalsIgnoreCase("action.char.pageUp")
      || t.equalsIgnoreCase("action.char.shift.up")) {
    if (!charPane)
      return fail("charselect_unavailable");
    charPane->agentShiftPage(-1);
    return ok(strf("page_up:{}", charPane->agentScrollOffset()));
  }
  if (t.equalsIgnoreCase("action.char.page.down") || t.equalsIgnoreCase("action.char.pageDown")
      || t.equalsIgnoreCase("action.char.shift.down")) {
    if (!charPane)
      return fail("charselect_unavailable");
    int delta = 1;
    if (args.contains("delta"))
      delta = args.getInt("delta");
    charPane->agentShiftPage(delta);
    return ok(strf("page_down:{}", charPane->agentScrollOffset()));
  }
  if (t.equalsIgnoreCase("action.char.list")) {
    if (!charPane)
      return fail("charselect_unavailable");
    JsonArray names;
    for (auto const& n : charPane->visibleCharacterNames())
      names.append(n);
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"id", t}, {"action", act}, {"detail", "char_list"}, {"scroll", charPane->agentScrollOffset()},
                {"names", names}}}};
  }
  for (unsigned plate = 1; plate <= 4; ++plate) {
    String plateAction = strf("action.char.plate.{}", plate);
    String plateWidget = strf("title.pane.charSelectionMenu.widget.charSelector{}", plate);
    if (t.equalsIgnoreCase(plateAction) || t.equalsIgnoreCase(plateWidget)) {
      if (!charPane)
        return fail("charselect_unavailable");
      if (!charPane->selectCharacterPlate(plate))
        return fail("bad_plate");
      AgentUi::logUiEvent("click", t);
      return ok(strf("plate:{}", plate));
    }
  }

  auto createPane = as<CharCreationPane>(m_paneManager.maybeRegisteredPane("charCreationMenu"));
  if (t.equalsIgnoreCase("action.charcreate.randomize") || t.equalsIgnoreCase("action.char.randomize")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    createPane->randomize();
    return ok("randomize");
  }
  if (t.equalsIgnoreCase("action.charcreate.randomizeName") || t.equalsIgnoreCase("action.char.randomizeName")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    createPane->randomizeName();
    return ok("randomizeName");
  }
  if (t.equalsIgnoreCase("action.charcreate.save") || t.equalsIgnoreCase("action.char.save")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    if (!AgentUi::invokeWidget(createPane.get(), "saveChar", t))
      return fail("save_button_missing");
    return ok("save");
  }
  if (t.equalsIgnoreCase("action.charcreate.cancel")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    if (!AgentUi::invokeWidget(createPane.get(), "cancel", t))
      return fail("cancel_button_missing");
    return ok("cancel");
  }

  // G5 curated CharCreate — species / gender / mode / spinners / state
  if (t.equalsIgnoreCase("action.charcreate.state") || t.equalsIgnoreCase("action.charcreate.status")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    return JsonObject{{"ok", true}, {"result", createPane->agentState()}};
  }
  if (t.equalsIgnoreCase("action.charcreate.species") || t.beginsWith("action.charcreate.species.")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    if (t.beginsWith("action.charcreate.species.") && t != "action.charcreate.species.") {
      String name = t.substr(String("action.charcreate.species.").size());
      if (!createPane->agentSetSpeciesByName(name))
        return fail("species_not_found");
      return ok(strf("species:{}", name));
    }
    if (args.contains("name") || args.contains("species")) {
      String name = args.optString("name").value(args.optString("species").value(""));
      if (!createPane->agentSetSpeciesByName(name))
        return fail("species_not_found");
      return ok(strf("species:{}", name));
    }
    size_t idx = (size_t)args.getUInt("index", args.getUInt("value", 0));
    if (!createPane->agentSetSpecies(idx))
      return fail("species_index_oob");
    return ok(strf("speciesIndex:{}", idx));
  }
  if (t.equalsIgnoreCase("action.charcreate.gender")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    size_t idx = (size_t)args.getUInt("index", args.getUInt("value", 0));
    if (!createPane->agentSetGender(idx))
      return fail("gender_failed");
    return ok(strf("genderIndex:{}", idx));
  }
  if (t.equalsIgnoreCase("action.charcreate.mode")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    size_t idx = (size_t)args.getUInt("index", args.getUInt("value", 0));
    if (!createPane->agentSetMode(idx))
      return fail("mode_failed");
    return ok(strf("modeIndex:{}", idx));
  }
  if (t.equalsIgnoreCase("action.charcreate.spinner") || t.beginsWith("action.charcreate.spinner.")) {
    if (!createPane)
      return fail("charcreate_unavailable");
    String spinner = args.optString("name").value(args.optString("spinner").value(""));
    if (spinner.empty() && t.beginsWith("action.charcreate.spinner."))
      spinner = t.substr(String("action.charcreate.spinner.").size());
    if (spinner.empty())
      return fail("missing_spinner_name");
    int dir = 1;
    if (act.equalsIgnoreCase("down") || act.equalsIgnoreCase("-") || act.equalsIgnoreCase("prev"))
      dir = -1;
    else if (act.equalsIgnoreCase("up") || act.equalsIgnoreCase("+") || act.equalsIgnoreCase("next"))
      dir = 1;
    if (args.contains("delta"))
      dir = (int)args.getInt("delta");
    else if (args.contains("direction")) {
      String d = args.getString("direction");
      if (d.equalsIgnoreCase("down") || d.equalsIgnoreCase("-"))
        dir = -1;
    }
    if (!createPane->agentSpinner(spinner, dir))
      return fail("unknown_spinner");
    return ok(strf("spinner:{}:{}", spinner, dir > 0 ? "up" : "down"));
  }

  if (t.equalsIgnoreCase("action.multiplayer.setAddress")) {
    String v = args.optString("text").value(args.optString("value").value(""));
    setMultiPlayerAddress(v);
    AgentUi::logUiEvent("value", t, JsonObject{{"value", v}});
    return ok("setAddress");
  }
  if (t.equalsIgnoreCase("action.multiplayer.setPort")) {
    String v = args.optString("text").value(args.optString("value").value(""));
    setMultiPlayerPort(v);
    AgentUi::logUiEvent("value", t, JsonObject{{"value", v}});
    return ok("setPort");
  }
  if (t.equalsIgnoreCase("action.multiplayer.setAccount")) {
    String v = args.optString("text").value(args.optString("value").value(""));
    setMultiPlayerAccount(v);
    AgentUi::logUiEvent("value", t, JsonObject{{"value", v}});
    return ok("setAccount");
  }
  if (t.equalsIgnoreCase("action.multiplayer.setPassword")) {
    String v = args.optString("text").value(args.optString("value").value(""));
    setMultiPlayerPassword(v);
    AgentUi::logUiEvent("value", t, JsonObject{{"value", "***"}});
    return ok("setPassword");
  }
  if (t.equalsIgnoreCase("action.multiplayer.connect")
      || t.equalsIgnoreCase("title.pane.multiplayerMenu.widget.connect")) {
    if (!AgentUi::invokeWidget(m_multiPlayerMenu.get(), "connect", t))
      return fail("connect_button_missing");
    return ok("connect");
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
      if (act.equalsIgnoreCase("setSelected") && (value.isNull()))
        value = args.get("index", Json());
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

  // options.child.*
  if ((parsed->context == "options" && parsed->kind == "child") || t.beginsWith("options.child.")) {
    String childName = (parsed->context == "options" && parsed->kind == "child") ? parsed->name
                                                                                 : t.substr(String("options.child.").size());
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
    if (!m_optionsMenu->agentOpenChild(childName))
      return fail("unknown_options_child");
    return ok(strf("open:{}", childName));
  }

  if (parsed->context == "title" && parsed->kind == "pane") {
    auto pane = m_paneManager.maybeRegisteredPane(parsed->name);
    if (!pane)
      return fail("pane_not_found");

    if (parsed->widgetPath)
      return runWidgetActions(pane.get());

    // Pane-level: display | dismiss | toggle
    if (act.equalsIgnoreCase("display") || act.equalsIgnoreCase("open") || act.equalsIgnoreCase("show")) {
      m_paneManager.displayRegisteredPane(parsed->name);
      return ok("display");
    }
    if (act.equalsIgnoreCase("dismiss") || act.equalsIgnoreCase("close") || act.equalsIgnoreCase("hide")) {
      m_paneManager.dismissRegisteredPane(parsed->name);
      return ok("dismiss");
    }
    if (act.equalsIgnoreCase("toggle")) {
      bool shown = m_paneManager.toggleRegisteredPane(parsed->name);
      return ok(shown ? "open" : "closed");
    }
    // default click on pane = display
    if (act.equalsIgnoreCase("click") || act.equalsIgnoreCase("invoke")) {
      m_paneManager.displayRegisteredPane(parsed->name);
      return ok("display");
    }
    return fail("unsupported_pane_action");
  }

  return fail("unknown_target");
}

}
