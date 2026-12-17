#pragma once

#include <functional>

#include "StarJson.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarMemory.hpp"

namespace Star {

STAR_CLASS(Widget);

// Extra 4 — stable agent UI + Desktop MCP bridge.
// ID scheme (H4 inventory): title.state.* · title.pane.* · world.pane.* ·
// title.pane.<id>.widget.<path> · world.pane.<id>.widget.<path> · action.*
// DenseUint32 OFF.
namespace AgentUi {

String const BridgeDirName = "agent-ui";
String const RequestFileName = "request.json";
String const ResponseFileName = "response.json";
String const InboxDirName = "inbox"; // F8 queue: inbox/<id>.json
String const OutboxDirName = "outbox"; // F8: outbox/<id>.json (+ legacy response.json)
String const EventsFileName = "events.jsonl"; // focus/click/value log (toggle default OFF)
String const InputEventsFileName = "input-events.jsonl"; // OT-382 physical/agent input log (default OFF)

struct WidgetInfo {
  String id;
  String type;
  bool visible = false;
  bool interactive = false;
  Maybe<String> text;
};

String paneId(String const& context, String const& paneName);
String widgetId(String const& context, String const& paneName, String const& widgetPath);
bool idMatchesFilter(String const& id, Maybe<String> const& filter);

void collectWidgets(Widget* root, String const& context, String const& paneName,
    List<WidgetInfo>& out, Maybe<String> const& filter = {});
// Prefix form for options.child.* / world.transient.* (ids: <prefix>.widget.<path>).
void collectWidgetsPrefixed(Widget* root, String const& idPrefix, List<WidgetInfo>& out,
    Maybe<String> const& filter = {});
// G2: H4 widget.type.* discovery catalog (ui.list context=widgets).
void appendWidgetTypeCatalog(JsonArray& items, Maybe<String> const& filter = {});

WidgetPtr findByPath(Widget* root, String const& dottedPath);
// Optional eventId: when event log enabled, successful ops append focus/click/value lines.
// action: click|rightClick|middleClick|shiftClick · args.index/slot for ItemGrid · args.shift bool.
bool invokeWidget(Widget* root, String const& dottedPath, Maybe<String> const& eventId = {},
    Maybe<String> const& action = {}, Json const& args = JsonObject{});
bool setWidgetText(Widget* root, String const& dottedPath, String const& text, Maybe<String> const& eventId = {});
bool focusWidget(Widget* root, String const& dottedPath, Maybe<String> const& eventId = {});
bool setWidgetValue(Widget* root, String const& dottedPath, Json const& value, Maybe<String> const& eventId = {});
bool setListSelected(Widget* root, String const& dottedPath, size_t index, Maybe<String> const& eventId = {});

// UI event log on bridge (events.jsonl). Toggle habilitável; default OFF.
bool eventLogEnabled();
void setEventLogEnabled(bool enabled);
// G8: Widgets.cpp registers native focus/click → events.jsonl when enabled.
void setEventLogNativeHookRegistrar(void (*registrar)(bool enabled));
void bindEventLogBridge(String const& bridgeDir);
String eventLogPath();
void clearEventLog();
void logUiEvent(String const& kind, String const& id, Json const& fields = JsonObject{});
Json handleEventsRequest(Json const& params);

// OT-382: input event log on bridge (input-events.jsonl). Mirror ui.events; default OFF.
// ¬double-log UI focus/click (those stay in events.jsonl).
bool inputEventLogEnabled();
void setInputEventLogEnabled(bool enabled);
void bindInputEventLogBridge(String const& bridgeDir);
String inputEventLogPath();
void clearInputEventLog();
void logInputEvent(String const& kind, Json const& fields = JsonObject{});
Json handleInputEventsRequest(Json const& params);

// OT-382 OSD (Game Bar soft): Off | Compact | Debug. Default Off.
enum class InputOsdMode : uint8_t { Off = 0, Compact = 1, Debug = 2 };
InputOsdMode inputOsdMode();
void setInputOsdMode(InputOsdMode mode);
char const* inputOsdModeLabel(InputOsdMode mode);
InputOsdMode parseInputOsdMode(String const& s);

struct ParsedId {
  String context;
  String kind;
  String name;
  Maybe<String> widgetPath;
};
Maybe<ParsedId> parseId(String const& id);

String bridgeDirectory(String const& storageDirectory);
// Prefer oldest inbox/*.json; fall back to legacy request.json (F8).
Maybe<Json> takeRequest(String const& bridgeDir);
// Writes response.json and, when response.id is set, outbox/<id>.json (F8).
void writeResponse(String const& bridgeDir, Json const& response);

Json handleRequest(Json const& request, function<Json(String const& method, Json const& params)> const& hostHandle);
Json okResult(Json id, Json result);
Json errorResult(Json id, String const& error, Maybe<String> hint = {});

} // namespace AgentUi

}
