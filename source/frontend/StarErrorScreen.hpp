#pragma once

#include "StarVector.hpp"
#include "StarString.hpp"
#include "StarInterfaceCursor.hpp"
#include "StarInputEvent.hpp"
#include "StarJson.hpp"
#include "StarMaybe.hpp"

namespace Star {

STAR_CLASS(Pane);
STAR_CLASS(PaneManager);
STAR_CLASS(GuiContext);

STAR_CLASS(ErrorScreen);

class ErrorScreen {
public:
  ErrorScreen();

  // Resets accepted
  void setMessage(String const& message);

  bool accepted();

  void render();

  bool handleInputEvent(InputEvent const& event);
  void update(float dt);

  // Extra 4 Agent UI host (Error state)
  String agentUiScreenId() const { return "error"; }
  Json agentUiList(Maybe<String> context = {}, Maybe<String> filter = {}) const;
  Json agentUiInvoke(String const& id, Maybe<String> action = {}, Json const& args = JsonObject{});

private:
  void renderCursor();

  float interfaceScale() const;
  unsigned windowHeight() const;
  unsigned windowWidth() const;

  GuiContext* m_guiContext;
  PaneManagerPtr m_paneManager;
  PanePtr m_errorPane;

  bool m_accepted;
  Vec2I m_cursorScreenPos;
  InterfaceCursor m_cursor;
};

}
