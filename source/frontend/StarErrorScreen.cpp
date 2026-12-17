#include "StarErrorScreen.hpp"
#include "StarGuiReader.hpp"
#include "StarRoot.hpp"
#include "StarJsonExtra.hpp"
#include "StarPaneManager.hpp"
#include "StarLabelWidget.hpp"
#include "StarAssets.hpp"
#include "StarGameTypes.hpp"
#include "StarAgentUi.hpp"
#include "StarButtonWidget.hpp"

namespace Star {

ErrorScreen::ErrorScreen() {
  m_paneManager = make_shared<PaneManager>();

  m_accepted = true;

  auto assets = Root::singleton().assets();

  m_guiContext = GuiContext::singletonPtr();

  m_errorPane = make_shared<Pane>();
  GuiReader reader;
  reader.registerCallback("btnOk", [this](Widget*) {
      m_accepted = true;
    });
  reader.construct(assets->json("/interface/windowconfig/error.config:paneLayout"), m_errorPane.get());
}

void ErrorScreen::setMessage(String const& errorMessage) {
  m_errorPane->fetchChild<LabelWidget>("labelError")->setText(errorMessage);
  m_accepted = false;

  if (!m_paneManager->isDisplayed(m_errorPane)) {
    m_paneManager->displayPane(PaneLayer::Window, m_errorPane, [this](PanePtr) {
      m_accepted = true;
    });
  }
}

bool ErrorScreen::accepted() {
  return m_accepted;
}

void ErrorScreen::render() {
  m_paneManager->render();
}

bool ErrorScreen::handleInputEvent(InputEvent const& event) {
  if (auto mouseMove = event.ptr<MouseMoveEvent>())
    m_cursorScreenPos = Vec2I(mouseMove->mousePosition);

  return m_paneManager->sendInputEvent(event);
}

void ErrorScreen::update(float dt) {
  m_paneManager->update(dt);
  m_cursor.update(dt);
}

void ErrorScreen::renderCursor() {
  Vec2I cursorPos = m_cursorScreenPos;
  Vec2I cursorSize = m_cursor.size();
  Vec2I cursorOffset = m_cursor.offset();
  float cursorScale = m_cursor.scale(interfaceScale());
  Drawable cursorDrawable = m_cursor.drawable();

  cursorPos[0] -= cursorOffset[0] * cursorScale;
  cursorPos[1] -= (cursorSize[1] - cursorOffset[1]) * cursorScale;
  if (!m_guiContext->trySetCursor(cursorDrawable, cursorOffset, cursorScale))
    m_guiContext->drawDrawable(cursorDrawable, Vec2F(cursorPos), cursorScale);
}

float ErrorScreen::interfaceScale() const {
  return m_guiContext->interfaceScale();
}

unsigned ErrorScreen::windowHeight() const {
  return m_guiContext->windowHeight();
}

unsigned ErrorScreen::windowWidth() const {
  return m_guiContext->windowWidth();
}

Json ErrorScreen::agentUiList(Maybe<String> context, Maybe<String> filter) const {
  String ctx = context.value("error");
  JsonArray items;
  List<AgentUi::WidgetInfo> widgets;

  auto addItem = [&](String const& id, String const& type, String const& detail) {
    if (AgentUi::idMatchesFilter(id, filter))
      items.append(JsonObject{{"id", id}, {"type", type}, {"detail", detail}});
  };

  addItem("error.pane.error", "pane", m_paneManager->isDisplayed(m_errorPane) ? "displayed" : "hidden");
  addItem("action.error.ok", "action", "btnOk accept → Title");
  addItem("action.error.accept", "action", "alias of action.error.ok");

  if (m_errorPane)
    AgentUi::collectWidgetsPrefixed(m_errorPane.get(), "error.pane.error", widgets, filter);

  JsonArray widgetJson;
  for (auto const& w : widgets) {
    JsonObject o{{"id", w.id}, {"type", w.type}, {"visible", w.visible}, {"interactive", w.interactive}};
    if (w.text)
      o["text"] = *w.text;
    widgetJson.append(o);
  }

  String message;
  if (auto label = m_errorPane ? m_errorPane->fetchChild<LabelWidget>("labelError") : LabelWidgetPtr{})
    message = label->text();

  return JsonObject{
      {"screen", agentUiScreenId()},
      {"context", ctx},
      {"accepted", m_accepted},
      {"message", message},
      {"items", items},
      {"widgets", widgetJson}};
}

Json ErrorScreen::agentUiInvoke(String const& id, Maybe<String> action, Json const& args) {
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

  if (t.equalsIgnoreCase("action.error.ok") || t.equalsIgnoreCase("action.error.accept")
      || t.equalsIgnoreCase("error.pane.error.widget.btnOk")) {
    if (!m_errorPane)
      return fail("error_pane_missing");
    if (!AgentUi::invokeWidget(m_errorPane.get(), "btnOk", String("error.pane.error.widget.btnOk"))) {
      // Fallback: mark accepted directly
      m_accepted = true;
      AgentUi::logUiEvent("click", "action.error.ok");
    }
    return ok("accepted");
  }

  if (t.equalsIgnoreCase("error.pane.error") || t.beginsWith("error.pane.error.")) {
    if (!m_errorPane)
      return fail("error_pane_missing");
    String path = t.equalsIgnoreCase("error.pane.error") ? "" : t.substr(String("error.pane.error.widget.").size());
    if (path.empty())
      return ok("error_pane");
    Maybe<String> eid = t;
    if (act.equalsIgnoreCase("setText") || act.equalsIgnoreCase("set")) {
      String text = args.optString("text").value(args.optString("value").value(""));
      if (!AgentUi::setWidgetText(m_errorPane.get(), path, text, eid))
        return fail("setText_failed");
      return ok("setText");
    }
    if (!AgentUi::invokeWidget(m_errorPane.get(), path, eid, act, args))
      return fail("widget_invoke_failed");
    return ok("widget_click");
  }

  return fail("unknown_target");
}

}
