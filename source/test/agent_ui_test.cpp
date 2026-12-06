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

  auto child = AgentUi::parseId("options.child.GraphicsMenu");
  ASSERT_TRUE(child);
  EXPECT_EQ(child->context, "options");
  EXPECT_EQ(child->kind, "child");
  EXPECT_EQ(child->name, "GraphicsMenu");
  EXPECT_FALSE(child->widgetPath);

  auto childWidget = AgentUi::parseId("options.child.GraphicsMenu.widget.apply");
  ASSERT_TRUE(childWidget);
  EXPECT_EQ(childWidget->name, "GraphicsMenu");
  ASSERT_TRUE(childWidget->widgetPath);
  EXPECT_EQ(*childWidget->widgetPath, "apply");

  auto transient = AgentUi::parseId("world.transient.MerchantPane");
  ASSERT_TRUE(transient);
  EXPECT_EQ(transient->kind, "transient");
  EXPECT_EQ(transient->name, "MerchantPane");

  auto scriptPane = AgentUi::parseId("world.transient.ScriptPane.42.widget.close");
  ASSERT_TRUE(scriptPane);
  EXPECT_EQ(scriptPane->name, "ScriptPane.42");
  ASSERT_TRUE(scriptPane->widgetPath);
  EXPECT_EQ(*scriptPane->widgetPath, "close");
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
  EXPECT_TRUE(File::isFile(File::relativeTo(File::relativeTo(bridge, AgentUi::OutboxDirName), "42.json")));

  File::removeDirectoryRecursive(dir);
}

TEST(AgentUiTest, InboxQueuePreferredOverLegacy) {
  String dir = File::temporaryDirectory();
  String bridge = AgentUi::bridgeDirectory(dir);
  String inbox = File::relativeTo(bridge, AgentUi::InboxDirName);
  File::makeDirectoryRecursive(inbox);

  Json legacy = JsonObject{{"id", "legacy"}, {"method", "ui.list"}, {"params", JsonObject{}}};
  Json queued = JsonObject{{"id", "queued"}, {"method", "ui.invoke"}, {"params", JsonObject{{"id", "x"}}}};
  File::writeFile(legacy.printJson(0, true), File::relativeTo(bridge, AgentUi::RequestFileName));
  File::writeFile(queued.printJson(0, true), File::relativeTo(inbox, "a-queued.json"));

  auto taken = AgentUi::takeRequest(bridge);
  ASSERT_TRUE(taken);
  EXPECT_EQ(taken->getString("id"), "queued");
  EXPECT_TRUE(File::isFile(File::relativeTo(bridge, AgentUi::RequestFileName)));

  auto taken2 = AgentUi::takeRequest(bridge);
  ASSERT_TRUE(taken2);
  EXPECT_EQ(taken2->getString("id"), "legacy");

  File::removeDirectoryRecursive(dir);
}

TEST(AgentUiTest, MissingMethodErrors) {
  auto response = AgentUi::handleRequest(JsonObject{{"id", 1}}, [](String const&, Json const&) {
    return JsonObject{};
  });
  EXPECT_FALSE(response.getBool("ok"));
  EXPECT_EQ(response.getString("error"), "missing_method");
}

TEST(AgentUiTest, WidgetTypeCatalogG2) {
  JsonArray items;
  AgentUi::appendWidgetTypeCatalog(items, {});
  EXPECT_GE(items.size(), 15u);
  bool sawButton = false;
  bool sawItemGrid = false;
  bool sawTabSet = false;
  for (auto const& it : items) {
    String id = it.getString("id");
    EXPECT_TRUE(id.beginsWith("widget.type."));
    EXPECT_EQ(it.getString("type"), "widgetType");
    if (id == "widget.type.ButtonWidget")
      sawButton = true;
    if (id == "widget.type.ItemGridWidget")
      sawItemGrid = true;
    if (id == "widget.type.TabSetWidget")
      sawTabSet = true;
  }
  EXPECT_TRUE(sawButton);
  EXPECT_TRUE(sawItemGrid);
  EXPECT_TRUE(sawTabSet);

  JsonArray filtered;
  AgentUi::appendWidgetTypeCatalog(filtered, String("ItemSlot"));
  EXPECT_EQ(filtered.size(), 1u);
  EXPECT_EQ(filtered.get(0).getString("id"), "widget.type.ItemSlotWidget");
}

TEST(AgentUiTest, EventLogToggleDefaultOff) {
  String dir = File::temporaryDirectory();
  String bridge = AgentUi::bridgeDirectory(dir);
  File::makeDirectoryRecursive(bridge);
  AgentUi::bindEventLogBridge(bridge);
  AgentUi::setEventLogEnabled(false);
  AgentUi::clearEventLog();

  EXPECT_FALSE(AgentUi::eventLogEnabled());
  auto status = AgentUi::handleEventsRequest(JsonObject{{"action", "status"}});
  EXPECT_TRUE(status.getBool("ok"));
  EXPECT_FALSE(status.get("result").getBool("enabled"));
  EXPECT_FALSE(status.get("result").getBool("default"));

  AgentUi::logUiEvent("click", "title.pane.demo.widget.btn");
  EXPECT_FALSE(File::isFile(File::relativeTo(bridge, AgentUi::EventsFileName)));

  auto en = AgentUi::handleEventsRequest(JsonObject{{"action", "enable"}});
  EXPECT_TRUE(en.getBool("ok"));
  EXPECT_TRUE(AgentUi::eventLogEnabled());

  AgentUi::logUiEvent("focus", "title.pane.demo.widget.input");
  AgentUi::logUiEvent("click", "title.pane.demo.widget.btn");
  AgentUi::logUiEvent("value", "title.pane.demo.widget.slider", JsonObject{{"value", 3}});
  EXPECT_TRUE(File::isFile(File::relativeTo(bridge, AgentUi::EventsFileName)));

  auto tail = AgentUi::handleEventsRequest(JsonObject{{"action", "tail"}, {"limit", 10}});
  EXPECT_TRUE(tail.getBool("ok"));
  EXPECT_EQ(tail.get("result").getArray("events").size(), 3u);
  EXPECT_EQ(tail.get("result").getArray("events").get(0).getString("kind"), "focus");
  EXPECT_EQ(tail.get("result").getArray("events").get(1).getString("kind"), "click");
  EXPECT_EQ(tail.get("result").getArray("events").get(2).getString("kind"), "value");

  AgentUi::handleEventsRequest(JsonObject{{"action", "disable"}});
  EXPECT_FALSE(AgentUi::eventLogEnabled());
  AgentUi::clearEventLog();
  File::removeDirectoryRecursive(dir);
}

TEST(AgentUiTest, InputEventLogToggleDefaultOff) {
  // OT-382: input.events mirror of ui.events · default OFF · separate jsonl.
  String dir = File::temporaryDirectory();
  String bridge = AgentUi::bridgeDirectory(dir);
  File::makeDirectoryRecursive(bridge);
  AgentUi::bindInputEventLogBridge(bridge);
  AgentUi::setInputEventLogEnabled(false);
  AgentUi::clearInputEventLog();
  AgentUi::setInputOsdMode(AgentUi::InputOsdMode::Off);

  EXPECT_FALSE(AgentUi::inputEventLogEnabled());
  auto status = AgentUi::handleInputEventsRequest(JsonObject{{"action", "status"}});
  EXPECT_TRUE(status.getBool("ok"));
  EXPECT_FALSE(status.get("result").getBool("enabled"));
  EXPECT_FALSE(status.get("result").getBool("default"));
  EXPECT_STREQ(AgentUi::inputOsdModeLabel(AgentUi::inputOsdMode()), "off");

  AgentUi::logInputEvent("key", JsonObject{{"action", String("CameraShift")}, {"down", true}, {"source", String("native")}});
  EXPECT_FALSE(File::isFile(File::relativeTo(bridge, AgentUi::InputEventsFileName)));

  auto en = AgentUi::handleInputEventsRequest(JsonObject{{"action", "enable"}});
  EXPECT_TRUE(en.getBool("ok"));
  EXPECT_TRUE(AgentUi::inputEventLogEnabled());

  AgentUi::logInputEvent("key", JsonObject{{"action", String("CameraShift")}, {"down", true}, {"source", String("native")}});
  AgentUi::logInputEvent("arm", JsonObject{{"arm", String("move")}, {"mode", String("Dir")}, {"dir", String("right")},
      {"ticks", 12}, {"source", String("agent")}});
  EXPECT_TRUE(File::isFile(File::relativeTo(bridge, AgentUi::InputEventsFileName)));

  auto tail = AgentUi::handleInputEventsRequest(JsonObject{{"action", "tail"}, {"limit", 10}});
  EXPECT_TRUE(tail.getBool("ok"));
  EXPECT_EQ(tail.get("result").getArray("events").size(), 2u);
  EXPECT_EQ(tail.get("result").getArray("events").get(0).getString("kind"), "key");
  EXPECT_EQ(tail.get("result").getArray("events").get(1).getString("kind"), "arm");

  AgentUi::setInputOsdMode(AgentUi::InputOsdMode::Compact);
  EXPECT_STREQ(AgentUi::inputOsdModeLabel(AgentUi::inputOsdMode()), "compact");
  AgentUi::setInputOsdMode(AgentUi::InputOsdMode::Off);

  AgentUi::handleInputEventsRequest(JsonObject{{"action", "disable"}});
  EXPECT_FALSE(AgentUi::inputEventLogEnabled());
  AgentUi::clearInputEventLog();
  File::removeDirectoryRecursive(dir);
}
