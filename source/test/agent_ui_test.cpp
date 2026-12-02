#include "gtest/gtest.h"

#include "StarAgentUi.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"

using namespace Star;

TEST(AgentUiTest, IdSchemeH4) {
  EXPECT_EQ(AgentUi::paneId("title", "charSelectionMenu"), "title.pane.charSelectionMenu");
  EXPECT_EQ(AgentUi::widgetId("title", "charSelectionMenu", "charSelector4"),
      "title.pane.charSelectionMenu.widget.charSelector4");
  EXPECT_EQ(AgentUi::paneId("world", "Inventory"), "world.pane.Inventory");
  EXPECT_EQ(AgentUi::widgetId("world", "Chat", "input"), "world.pane.Chat.widget.input");
}

TEST(AgentUiTest, ParseId) {
  auto state = AgentUi::parseId("title.state.SinglePlayerSelectCharacter");
  ASSERT_TRUE(state);
  EXPECT_EQ(state->context, "title");
  EXPECT_EQ(state->kind, "state");
  EXPECT_EQ(state->name, "SinglePlayerSelectCharacter");
  EXPECT_FALSE(state->widgetPath);

  auto pane = AgentUi::parseId("world.pane.Inventory");
  ASSERT_TRUE(pane);
  EXPECT_EQ(pane->context, "world");
  EXPECT_EQ(pane->kind, "pane");
  EXPECT_EQ(pane->name, "Inventory");
  EXPECT_FALSE(pane->widgetPath);

  auto widget = AgentUi::parseId("title.pane.charSelectionMenu.widget.charSelector4");
  ASSERT_TRUE(widget);
  EXPECT_EQ(widget->context, "title");
  EXPECT_EQ(widget->kind, "pane");
  EXPECT_EQ(widget->name, "charSelectionMenu");
  ASSERT_TRUE(widget->widgetPath);
  EXPECT_EQ(*widget->widgetPath, "charSelector4");

  auto action = AgentUi::parseId("action.sectors.heatmap.open");
  ASSERT_TRUE(action);
  EXPECT_EQ(action->kind, "action");
  EXPECT_EQ(action->name, "sectors.heatmap.open");
}

TEST(AgentUiTest, FilterMatch) {
  EXPECT_TRUE(AgentUi::idMatchesFilter("title.pane.charSelectionMenu", String("char")));
  EXPECT_FALSE(AgentUi::idMatchesFilter("world.pane.Inventory", String("char")));
  EXPECT_TRUE(AgentUi::idMatchesFilter("world.pane.Inventory", {}));
}

TEST(AgentUiTest, HandleRequestAndBridgeRoundTrip) {
  String dir = File::temporaryDirectory();
  String bridge = AgentUi::bridgeDirectory(dir);
  File::makeDirectoryRecursive(bridge);

  Json req = JsonObject{
      {"id", "42"},
      {"method", "ui.list"},
      {"params", JsonObject{{"context", "title"}}}};
  File::writeFile(req.printJson(0, true), File::relativeTo(bridge, AgentUi::RequestFileName));

  auto taken = AgentUi::takeRequest(bridge);
  ASSERT_TRUE(taken);
  EXPECT_FALSE(File::isFile(File::relativeTo(bridge, AgentUi::RequestFileName)));

  auto response = AgentUi::handleRequest(*taken, [](String const& method, Json const& params) {
    EXPECT_EQ(method, "ui.list");
    EXPECT_EQ(params.getString("context"), "title");
    return JsonObject{{"ok", true}, {"result", JsonObject{{"items", JsonArray{}}}}};
  });
  EXPECT_TRUE(response.getBool("ok"));
  EXPECT_EQ(response.get("id"), Json("42"));

  AgentUi::writeResponse(bridge, response);
  EXPECT_TRUE(File::isFile(File::relativeTo(bridge, AgentUi::ResponseFileName)));

  File::removeDirectoryRecursive(dir);
}

TEST(AgentUiTest, MissingMethodErrors) {
  auto response = AgentUi::handleRequest(JsonObject{{"id", 1}}, [](String const&, Json const&) {
    return JsonObject{};
  });
  EXPECT_FALSE(response.getBool("ok"));
  EXPECT_EQ(response.getString("error"), "missing_method");
}
