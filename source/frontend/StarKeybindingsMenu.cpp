#include "StarKeybindingsMenu.hpp"
#include "StarBindingsMenu.hpp"
#include "StarRoot.hpp"
#include "StarAssets.hpp"
#include "StarConfiguration.hpp"
#include "StarGuiReader.hpp"
#include "StarListWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarButtonWidget.hpp"
#include "StarOrderedSet.hpp"
#include "StarJsonExtra.hpp"
#include "StarTabSet.hpp"
#include "StarInput.hpp"
#include "StarCanvasWidget.hpp"
#include "StarControllerMapExtra.hpp"
#include "StarGamepadExtra.hpp"
#include "StarTextPainter.hpp"

namespace Star {

namespace {
Vec4B const kOutlineColor(245, 248, 255, 230);
Vec4B const kCyanColor(90, 210, 255, 255);
Vec4B const kDimCyan(60, 140, 180, 200);

void drawRoundedBody(CanvasWidgetPtr const& canvas, Vec2F c, float bw, float bh) {
  // DualSense-ish body: main plate + lower grips (line art).
  float left = c[0] - bw * 0.5f;
  float right = c[0] + bw * 0.5f;
  float top = c[1] + bh * 0.42f;
  float bottom = c[1] - bh * 0.22f;
  canvas->drawLine(Vec2F(left + 10, top), Vec2F(right - 10, top), kOutlineColor, 1.2f);
  canvas->drawLine(Vec2F(left + 10, top), Vec2F(left, bottom), kOutlineColor, 1.2f);
  canvas->drawLine(Vec2F(right - 10, top), Vec2F(right, bottom), kOutlineColor, 1.2f);
  canvas->drawLine(Vec2F(left, bottom), Vec2F(left + bw * 0.22f, bottom - bh * 0.28f), kOutlineColor, 1.2f);
  canvas->drawLine(Vec2F(right, bottom), Vec2F(right - bw * 0.22f, bottom - bh * 0.28f), kOutlineColor, 1.2f);
  canvas->drawLine(Vec2F(left + bw * 0.22f, bottom - bh * 0.28f), Vec2F(c[0] - 12, bottom - bh * 0.18f), kOutlineColor, 1.2f);
  canvas->drawLine(Vec2F(right - bw * 0.22f, bottom - bh * 0.28f), Vec2F(c[0] + 12, bottom - bh * 0.18f), kOutlineColor, 1.2f);
  canvas->drawLine(Vec2F(c[0] - 12, bottom - bh * 0.18f), Vec2F(c[0] + 12, bottom - bh * 0.18f), kOutlineColor, 1.2f);

  // Touchpad rectangle
  float tpW = bw * 0.34f;
  float tpH = bh * 0.18f;
  Vec2F tp0(c[0] - tpW * 0.5f, c[1] + bh * 0.08f);
  Vec2F tp1(c[0] + tpW * 0.5f, c[1] + bh * 0.08f + tpH);
  canvas->drawLine(Vec2F(tp0[0], tp0[1]), Vec2F(tp1[0], tp0[1]), kOutlineColor, 1.0f);
  canvas->drawLine(Vec2F(tp0[0], tp1[1]), Vec2F(tp1[0], tp1[1]), kOutlineColor, 1.0f);
  canvas->drawLine(Vec2F(tp0[0], tp0[1]), Vec2F(tp0[0], tp1[1]), kOutlineColor, 1.0f);
  canvas->drawLine(Vec2F(tp1[0], tp0[1]), Vec2F(tp1[0], tp1[1]), kOutlineColor, 1.0f);

  // D-pad (left) + face diamond (right) — schematic marks
  float d = 5.0f;
  Vec2F dp(c[0] - bw * 0.22f, c[1] - bh * 0.02f);
  canvas->drawLine(Vec2F(dp[0] - d, dp[1]), Vec2F(dp[0] + d, dp[1]), kOutlineColor, 1.0f);
  canvas->drawLine(Vec2F(dp[0], dp[1] - d), Vec2F(dp[0], dp[1] + d), kOutlineColor, 1.0f);

  Vec2F fb(c[0] + bw * 0.24f, c[1] - bh * 0.02f);
  canvas->drawLine(Vec2F(fb[0], fb[1] + d), Vec2F(fb[0] + d, fb[1]), kOutlineColor, 1.0f);
  canvas->drawLine(Vec2F(fb[0] + d, fb[1]), Vec2F(fb[0], fb[1] - d), kOutlineColor, 1.0f);
  canvas->drawLine(Vec2F(fb[0], fb[1] - d), Vec2F(fb[0] - d, fb[1]), kOutlineColor, 1.0f);
  canvas->drawLine(Vec2F(fb[0] - d, fb[1]), Vec2F(fb[0], fb[1] + d), kOutlineColor, 1.0f);
}
}

KeybindingsMenu::KeybindingsMenu()
  : m_activeKeybinding(nullptr), m_gamepadSnapshotValid(false) {
  GuiReader reader;
  reader.registerCallback("cancel", [&](Widget*) { handleCancel(); });
  reader.registerCallback("accept", [&](Widget*) { handleAccept(); });
  reader.registerCallback("setDefault", [&](Widget*) { handleSetDefault(); });

  auto assets = Root::singleton().assets();

  m_maxBindings = assets->json("/interface/windowconfig/keybindingsmenu.config:maxBindings").toUInt();

  Json paneLayout = assets->json("/interface/windowconfig/keybindingsmenu.config:paneLayout");
  reader.construct(paneLayout, this);

  m_topTabSet = fetchChild<TabSetWidget>("topTabs");
  if (m_topTabSet) {
    m_topTabSet->setCallback([this](Widget*) { onTopTabChanged(); });
    m_padTabSet = fetchChild<TabSetWidget>("topTabs.tabs.controller.padTabs");
    if (m_padTabSet)
      m_padTabSet->setCallback([this](Widget*) { onPadTabChanged(); });
    m_controllerHost = fetchChild<Widget>("topTabs.tabs.controller.padTabs.tabs.binds.controllerHost");
    m_controllerMapCanvas = fetchChild<CanvasWidget>("topTabs.tabs.controller.padTabs.tabs.map.mapCanvas");
    // Legacy E7-K path (Controller without nested padTabs) — keep host discovery alive.
    if (!m_controllerHost)
      m_controllerHost = fetchChild<Widget>("topTabs.tabs.controller.controllerHost");
  }

  auto filterCfg = assets->json("/interface/opensb/bindings/bindings-gamepad.config");
  m_controllerBindings = make_shared<BindingsMenu>(filterCfg);
  if (m_controllerHost) {
    m_controllerHost->addChild("controllerBindings", m_controllerBindings);
    m_controllerBindings->setPosition(Vec2I());
  }

  buildListsFromConfig();
  redrawDualSenseMap();

  m_currentMods = KeyMod::NoMod;
}

KeyboardCaptureMode KeybindingsMenu::keyboardCaptureMode() const {
  if (controllerTabSelected())
    return KeyboardCaptureMode::None;
  return m_activeKeybinding ? KeyboardCaptureMode::KeyEvents : KeyboardCaptureMode::None;
}

bool KeybindingsMenu::sendEvent(InputEvent const& event) {
  if (!m_visible)
    return false;

  // KeyChord capture only on Keyboard tab.
  if (!controllerTabSelected() && m_activeKeybinding) {
    if (m_context->actions(event).contains(InterfaceAction::KeybindingClear)) {
      clearActive();
      return true;
    }

    if (m_context->actions(event).contains(InterfaceAction::KeybindingCancel)) {
      exitActiveMode();
      return true;
    }
  }

  if (!controllerTabSelected() && m_activeKeybinding) {
    // HACK: I need to pass events only to the trash button first.
    if (m_activeKeybinding->parent()->fetchChild<ButtonWidget>("deleteBinding")->sendEvent(event))
      return true;

    if (auto keyUp = event.ptr<KeyUpEvent>()) {
      if (Maybe<KeyMod> modKey = KeyChordMods.maybe(keyUp->key)) {
        m_currentMods &= ~*modKey;
        setKeybinding(KeyChord{keyUp->key, m_currentMods});
        return true;
      }
    } else if (auto keyDown = event.ptr<KeyDownEvent>()) {
      Maybe<KeyMod> modKey = KeyModNames.maybeLeft(KeyNames.getRight(keyDown->key));

      if (modKey) {
        m_currentMods |= *modKey;
        return true;
      } else {
        setKeybinding(KeyChord{keyDown->key, m_currentMods});
        return true;
      }
    }
  }

  if (m_context->actions(event).contains(InterfaceAction::GuiClose)) {
    dismiss();
    return true;
  }

  if (Pane::sendEvent(event))
    return true;

  return false;
}

void KeybindingsMenu::show() {
  m_origConfiguration = Root::singleton().configuration()->get("bindings");
  m_gamepadSnapshotValid = false;
  Pane::show();
  if (controllerTabSelected()) {
    ensureControllerPane();
    snapshotGamepadBinds();
  }
  if (controllerMapTabSelected())
    redrawDualSenseMap();
}

void KeybindingsMenu::dismissed() {
  exitActiveMode();
  if (m_controllerBindings && m_controllerBindings->isDisplayed())
    m_controllerBindings->dismissed();
  m_gamepadSnapshotValid = false;
  Pane::dismissed();
}

void KeybindingsMenu::tick(float dt) {
  Pane::tick(dt);
  if (m_controllerBindings && controllerTabSelected() && m_controllerBindings->isDisplayed())
    m_controllerBindings->tick(dt);
  if (controllerMapTabSelected())
    redrawDualSenseMap();
}

void KeybindingsMenu::buildListsFromConfig() {
  // Prefer nested topTabs path (E7-K); fall back to legacy flat categories.
  String const playerPath = m_topTabSet
      ? "topTabs.tabs.keyboard.categories.tabs.player.scrollArea.keyList"
      : "categories.tabs.player.scrollArea.keyList";
  String const toolbarPath = m_topTabSet
      ? "topTabs.tabs.keyboard.categories.tabs.toolbar.scrollArea.keyList"
      : "categories.tabs.toolbar.scrollArea.keyList";
  String const gamePath = m_topTabSet
      ? "topTabs.tabs.keyboard.categories.tabs.game.scrollArea.keyList"
      : "categories.tabs.game.scrollArea.keyList";

  m_playerList = fetchChild<ListWidget>(playerPath);
  m_toolBarList = fetchChild<ListWidget>(toolbarPath);
  m_gameList = fetchChild<ListWidget>(gamePath);

  m_tabSet = m_topTabSet
      ? fetchChild<TabSetWidget>("topTabs.tabs.keyboard.categories")
      : fetchChild<TabSetWidget>("categories");

  m_childToAction.clear();

  auto doKeybindingsFor = [&](ListWidgetPtr const& list, Json const& keybinds) {
    if (!list)
      return;

    list->clear();

    list->registerMemberCallback("activateBinding", [this](Widget* widget) { activateBinding(widget); });

    list->registerMemberCallback("deleteBinding", [this](Widget*) { clearActive(); });

    auto config = Root::singleton().configuration();
    auto bindings = config->get("bindings");

    for (auto const& keybind : keybinds.iterateArray()) {
      auto newListMember = list->addItem();
      auto actionString = keybind.get("action").toString();
      auto action = InterfaceActionNames.getLeft(actionString);
      List<KeyChord> inputDesc;
      try {
        for (auto const& bindingEntry : bindings.get(actionString).iterateArray())
          inputDesc.append(inputDescriptorFromJson(bindingEntry));
      } catch (StarException const& e) {
        Logger::warn("Could not load keybinding for {}. {}\n", actionString, e.what());
      }

      m_childToAction.insert({newListMember->fetchChild<ButtonWidget>("boundKeys").get(), action});
      newListMember->fetchChild<LabelWidget>("actionName")->setText(keybind.getString("label"));
      newListMember->fetchChild<ButtonWidget>("boundKeys")->setText(StringList(inputDesc.transformed(printInputDescriptor)).join(", "));
      newListMember->fetchChild<ButtonWidget>("deleteBinding")->hide();
    }
  };

  auto assets = Root::singleton().assets();
  doKeybindingsFor(m_playerList, assets->json("/interface/windowconfig/keybindingsmenu.config:keyActions.player"));
  doKeybindingsFor(m_toolBarList, assets->json("/interface/windowconfig/keybindingsmenu.config:keyActions.toolbar"));
  doKeybindingsFor(m_gameList, assets->json("/interface/windowconfig/keybindingsmenu.config:keyActions.game"));
}

bool KeybindingsMenu::activateBinding(Widget* widget) {
  if (controllerTabSelected())
    return false;

  exitActiveMode();

  m_activeKeybinding = widget;
  m_activeKeybinding->parent()->fetchChild<ButtonWidget>("deleteBinding")->show();
  convert<ButtonWidget>(m_activeKeybinding)->setHighlighted(true);

  return false;
}

void KeybindingsMenu::setKeybinding(KeyChord desc) {
  if (!m_activeKeybinding)
    return;

  auto out = inputDescriptorToJson(desc);

  auto config = Root::singleton().configuration();
  auto base = config->get("bindings");

  auto action = m_childToAction.get(m_activeKeybinding);
  auto key = InterfaceActionNames.getRight(action);

  auto bindings = OrderedHashSet<Json>::from(base.get(key).toArray());

  if (bindings.contains(out))
    bindings.clear();

  bindings.add(out);

  if (bindings.size() > m_maxBindings)
    bindings.removeFirst();

  base = base.set(key, JsonArray::from(bindings));

  config->set("bindings", base);

  StringList buttonText;

  for (auto const& entry : base.get(key).iterateArray()) {
    try {
      auto stored = inputDescriptorFromJson(entry);
      buttonText.push_back(printInputDescriptor(stored));
    } catch (StarException const& e) {
      buttonText.push_back("unknown");
    }
  }

  convert<ButtonWidget>(m_activeKeybinding)->setText(buttonText.join(", "));

  apply();
  exitActiveMode();
}

void KeybindingsMenu::clearActive() {
  if (!m_activeKeybinding)
    return;

  auto config = Root::singleton().configuration();
  auto base = config->get("bindings").toObject();

  auto action = m_childToAction.get(m_activeKeybinding);
  auto key = InterfaceActionNames.getRight(action);

  base[key] = JsonArray{};
  config->set("bindings", base);

  convert<ButtonWidget>(m_activeKeybinding)->setText("<Unbound>");

  apply();
  exitActiveMode();
}

void KeybindingsMenu::exitActiveMode() {
  if (!m_activeKeybinding)
    return;

  m_activeKeybinding->parent()->fetchChild<ButtonWidget>("deleteBinding")->hide();
  convert<ButtonWidget>(m_activeKeybinding)->setHighlighted(false);
  m_activeKeybinding = nullptr;
  m_currentMods = KeyMod::NoMod;
}

void KeybindingsMenu::apply() {
  m_context->refreshKeybindings();
}

void KeybindingsMenu::revert() {
  Root::singleton().configuration()->set("bindings", m_origConfiguration);
  apply();

  buildListsFromConfig();
}

void KeybindingsMenu::resetDefaults() {
  auto config = Root::singleton().configuration();
  config->set("bindings", config->getDefault("bindings"));
  apply();

  buildListsFromConfig();
}

bool KeybindingsMenu::controllerTabSelected() const {
  return m_topTabSet && m_topTabSet->selectedTab() == 1;
}

bool KeybindingsMenu::controllerMapTabSelected() const {
  // Map is padTabs index 0 when nested DualSense map is present; else no map page.
  return controllerTabSelected() && m_padTabSet && m_padTabSet->selectedTab() == 0 && m_controllerMapCanvas;
}

void KeybindingsMenu::onTopTabChanged() {
  exitActiveMode();
  if (controllerTabSelected()) {
    ensureControllerPane();
    snapshotGamepadBinds();
  }
  if (controllerMapTabSelected())
    redrawDualSenseMap();
}

void KeybindingsMenu::onPadTabChanged() {
  exitActiveMode();
  if (controllerMapTabSelected())
    redrawDualSenseMap();
  else if (controllerTabSelected())
    ensureControllerPane();
}

void KeybindingsMenu::ensureControllerPane() {
  if (!m_controllerBindings)
    return;
  if (!m_controllerBindings->isDisplayed())
    m_controllerBindings->displayed();
}

void KeybindingsMenu::redrawDualSenseMap() {
  if (!m_controllerMapCanvas)
    return;

  auto sz = m_controllerMapCanvas->size();
  if (sz[0] < 8 || sz[1] < 8)
    return;

  m_controllerMapCanvas->clear();
  Vec2F dim(sz);
  Vec2F center(dim[0] * 0.50f, dim[1] * 0.46f);
  float bodyW = dim[0] * 0.42f;
  float bodyH = dim[1] * 0.62f;
  drawRoundedBody(m_controllerMapCanvas, center, bodyW, bodyH);

  // OT-522 Glyphs: face labels follow OT-332 family; Steam Deck → trackpad sheet.
  auto family = GamepadExtra::primaryDeviceFamily();
  bool steamDeck = GamepadExtra::primaryLooksLikeSteamDeck();
  auto facing = GamepadExtra::playerFacingFamily(family);
  String title = ControllerMapExtra::mapTitle(facing, steamDeck);
  if (GamepadExtra::deviceConnected()) {
    title = strf("{} · {}", title, GamepadExtra::familyLabel(facing));
  } else {
    title = strf("{} · pad off", title);
  }

  m_controllerMapCanvas->drawText(title,
      TextPositioning(Vec2F(dim[0] * 0.5f, dim[1] - 10.f), HorizontalAnchor::HMidAnchor, VerticalAnchor::TopAnchor),
      7, kCyanColor);

  auto entries = steamDeck ? ControllerMapExtra::steamDeckMapEntries()
                           : ControllerMapExtra::mapEntries(facing);
  for (auto const& e : entries) {
    Vec2F anchor(e.anchor[0] * dim[0], e.anchor[1] * dim[1]);
    Vec2F label(e.label[0] * dim[0], e.label[1] * dim[1]);
    // Elbow connector (Halo-style)
    float midX = e.leftColumn ? (label[0] + (anchor[0] - label[0]) * 0.55f) : (label[0] - (label[0] - anchor[0]) * 0.55f);
    m_controllerMapCanvas->drawLine(anchor, Vec2F(midX, anchor[1]), kDimCyan, 1.0f);
    m_controllerMapCanvas->drawLine(Vec2F(midX, anchor[1]), Vec2F(midX, label[1]), kDimCyan, 1.0f);
    m_controllerMapCanvas->drawLine(Vec2F(midX, label[1]), label, kDimCyan, 1.0f);

    String face = e.face.empty() ? ControllerMapExtra::faceOrFallback(facing, e.id) : e.face;
    String text = strf("{}  {}", face, e.action);
    auto hAnchor = e.leftColumn ? HorizontalAnchor::LeftAnchor : HorizontalAnchor::RightAnchor;
    m_controllerMapCanvas->drawText(text,
        TextPositioning(label, hAnchor, VerticalAnchor::VMidAnchor),
        6, kCyanColor);
  }
}

void KeybindingsMenu::snapshotGamepadBinds() {
  m_gamepadBindSnapshot.clear();
  m_gamepadSnapshotValid = false;

  auto assets = Root::singleton().assets();
  Json gamepadAsset = assets->json("/binds/gamepad.binds");
  Json category = gamepadAsset.get("gamepad");
  if (!category.isType(Json::Type::Object))
    return;

  auto& input = Input::singleton();
  for (auto const& pair : category.getObject("binds", JsonObject{})) {
    try {
      m_gamepadBindSnapshot[pair.first] = input.getBinds("gamepad", pair.first);
    } catch (StarException const&) {
      // Bind may be absent until Input::reload — skip.
    }
  }
  m_gamepadSnapshotValid = true;
}

void KeybindingsMenu::restoreGamepadSnapshot() {
  if (!m_gamepadSnapshotValid)
    return;

  auto& input = Input::singleton();
  for (auto const& pair : m_gamepadBindSnapshot) {
    try {
      input.setBinds("gamepad", pair.first, pair.second);
    } catch (StarException const&) {
    }
  }
  if (m_controllerBindings)
    m_controllerBindings->reloadActiveCategory();
}

void KeybindingsMenu::resetGamepadDefaults() {
  auto assets = Root::singleton().assets();
  Json gamepadAsset = assets->json("/binds/gamepad.binds");
  Json category = gamepadAsset.get("gamepad");
  if (!category.isType(Json::Type::Object))
    return;

  auto& input = Input::singleton();
  for (auto const& pair : category.getObject("binds", JsonObject{})) {
    try {
      input.resetBinds("gamepad", pair.first);
    } catch (StarException const&) {
    }
  }
  if (m_controllerBindings)
    m_controllerBindings->reloadActiveCategory();
}

void KeybindingsMenu::handleAccept() {
  if (controllerTabSelected()) {
    // Pad edits are already live via input.setBinds — Accept acknowledges/dismisses.
    dismiss();
    return;
  }
  apply();
  dismiss();
}

void KeybindingsMenu::handleCancel() {
  if (controllerTabSelected()) {
    restoreGamepadSnapshot();
    dismiss();
    return;
  }
  revert();
  dismiss();
}

void KeybindingsMenu::handleSetDefault() {
  if (controllerTabSelected()) {
    resetGamepadDefaults();
    return;
  }
  resetDefaults();
}

}
