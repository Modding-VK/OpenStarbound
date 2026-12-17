#include "StarAgentUi.hpp"
#include "StarButtonWidget.hpp"
#include "StarTextBoxWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarPane.hpp"
#include "StarListWidget.hpp"
#include "StarSliderBar.hpp"
#include "StarLargeCharPlateWidget.hpp"
#include "StarImageWidget.hpp"
#include "StarCanvasWidget.hpp"
#include "StarScrollArea.hpp"
#include "StarItemSlotWidget.hpp"
#include "StarItemGridWidget.hpp"
#include "StarItem.hpp"
#include "StarGuiContext.hpp"
#include "StarLexicalCast.hpp"
#include "StarTabSet.hpp"
#include "StarStackWidget.hpp"
#include "StarProgressWidget.hpp"
#include "StarPortraitWidget.hpp"
#include "StarFuelWidget.hpp"
#include "StarFlowLayout.hpp"
#include "StarVerticalLayout.hpp"
#include "StarImageStretchWidget.hpp"
#include "StarLayout.hpp"
#include "StarWidget.hpp"

namespace Star {
namespace AgentUi {

namespace {

// G8: when ui.events enabled, native Widget::focus / Button setPressed→callback → events.jsonl
void agentUiNativeEventHook(char const* kind, Widget* widget) {
  if (!kind || !widget || !eventLogEnabled())
    return;
  String id = widget->fullName();
  if (id.empty())
    id = widget->name();
  if (id.empty())
    id = "widget";
  logUiEvent(String(kind), id, JsonObject{{"source", "native"}});
}

void agentUiNativeHookRegistrar(bool enabled) {
  Widget::setUiNativeEventHook(enabled ? &agentUiNativeEventHook : nullptr);
}

struct AgentUiNativeHookInit {
  AgentUiNativeHookInit() { setEventLogNativeHookRegistrar(&agentUiNativeHookRegistrar); }
};
AgentUiNativeHookInit const g_agentUiNativeHookInit;

String widgetTypeName(Widget* widget) {
  if (as<ItemGridWidget>(widget))
    return "itemGrid";
  if (as<ItemSlotWidget>(widget))
    return "itemSlot";
  if (as<LargeCharPlateWidget>(widget))
    return "largeCharPlate";
  if (as<TabSetWidget>(widget))
    return "tabSet";
  if (as<StackWidget>(widget))
    return "stack";
  if (as<ProgressWidget>(widget))
    return "progress";
  if (as<PortraitWidget>(widget))
    return "portrait";
  if (as<FuelWidget>(widget))
    return "fuel";
  if (as<FlowLayout>(widget))
    return "flowLayout";
  if (as<VerticalLayout>(widget))
    return "verticalLayout";
  if (as<Layout>(widget))
    return "layout";
  if (as<ButtonWidget>(widget))
    return "button";
  if (as<TextBoxWidget>(widget))
    return "textbox";
  if (as<LabelWidget>(widget))
    return "label";
  if (as<ListWidget>(widget))
    return "list";
  if (as<SliderBarWidget>(widget))
    return "slider";
  if (as<CanvasWidget>(widget))
    return "canvas";
  if (as<ScrollArea>(widget))
    return "scrollArea";
  if (as<ImageStretchWidget>(widget))
    return "imageStretch";
  if (as<ImageWidget>(widget))
    return "image";
  if (as<Pane>(widget))
    return "pane";
  return "widget";
}

Maybe<String> widgetText(Widget* widget) {
  if (auto button = as<ButtonWidget>(widget)) {
    if (!button->getText().empty())
      return button->getText();
  }
  if (auto box = as<TextBoxWidget>(widget))
    return box->getText();
  if (auto label = as<LabelWidget>(widget))
    return label->text();
  if (auto slot = as<ItemSlotWidget>(widget)) {
    if (auto item = slot->item())
      return item->friendlyName();
  }
  if (auto grid = as<ItemGridWidget>(widget)) {
    return String(strf("slots:{}", grid->effectiveSize()));
  }
  if (auto list = as<ListWidget>(widget)) {
    return String(strf("items:{}", list->listSize()));
  }
  if (auto tabs = as<TabSetWidget>(widget)) {
    return String(strf("tab:{}/{}", tabs->selectedTab(), tabs->tabCount()));
  }
  if (auto scroll = as<ScrollArea>(widget)) {
    auto off = scroll->scrollOffset();
    return String(strf("scroll:{},{}", off[0], off[1]));
  }
  if (auto stack = as<StackWidget>(widget)) {
    auto page = stack->currentPage();
    if (page.isLeft())
      return String(strf("page:{}/{}", page.left(), stack->numChildren()));
    if (page.isRight())
      return String(strf("page:{}/{}", page.right(), stack->numChildren()));
    return String(strf("page:?/{}", stack->numChildren()));
  }
  // Prefer first non-empty label under a list item / composite
  for (size_t i = 0; i < widget->numChildren(); ++i) {
    if (auto label = as<LabelWidget>(widget->getChildNum(i).get())) {
      if (!label->text().empty())
        return label->text();
    }
  }
  return {};
}

Maybe<String> listItemText(Widget* item) {
  if (!item)
    return {};
  if (auto t = widgetText(item))
    return t;
  // Deep-ish: one more level of labels (common listTemplate)
  for (size_t i = 0; i < item->numChildren(); ++i) {
    auto child = item->getChildNum(i);
    if (!child)
      continue;
    if (auto label = as<LabelWidget>(child.get())) {
      if (!label->text().empty())
        return label->text();
    }
    for (size_t j = 0; j < child->numChildren(); ++j) {
      if (auto label = as<LabelWidget>(child->getChildNum(j).get())) {
        if (!label->text().empty())
          return label->text();
      }
    }
  }
  return {};
}

enum class ItemClickKind { Primary, Right, Middle };

ItemClickKind parseItemClickKind(Maybe<String> const& action) {
  if (!action)
    return ItemClickKind::Primary;
  String a = action->toLower();
  if (a == "right" || a == "rightclick" || a == "rclick")
    return ItemClickKind::Right;
  if (a == "middle" || a == "middleclick" || a == "mclick")
    return ItemClickKind::Middle;
  // click / activate / shiftClick / left → primary
  return ItemClickKind::Primary;
}

bool fireItemSlot(ItemSlotWidget* slot, ItemClickKind kind) {
  if (!slot)
    return false;
  if (kind == ItemClickKind::Right)
    return slot->fireRight();
  if (kind == ItemClickKind::Middle)
    return slot->fireMiddle();
  return slot->firePrimary();
}

bool fireItemGrid(ItemGridWidget* grid, size_t index, ItemClickKind kind) {
  if (!grid)
    return false;
  if (kind == ItemClickKind::Right)
    return grid->fireRightAt(index);
  if (kind == ItemClickKind::Middle)
    return grid->fireMiddleAt(index);
  return grid->firePrimaryAt(index);
}

Maybe<size_t> parseUintToken(String const& token) {
  try {
    return lexicalCast<size_t>(token);
  } catch (...) {
    return {};
  }
}

void collectRecursive(Widget* widget, String const& context, String const& paneName, String const& relPath,
    List<WidgetInfo>& out, Maybe<String> const& filter) {
  if (!widget)
    return;

  if (!relPath.empty()) {
    WidgetInfo info;
    info.id = widgetId(context, paneName, relPath);
    info.type = widgetTypeName(widget);
    info.visible = widget->visibility();
    info.interactive = widget->interactive() && widget->active();
    info.text = widgetText(widget);
    if (idMatchesFilter(info.id, filter))
      out.append(std::move(info));
  } else {
    WidgetInfo info;
    info.id = paneId(context, paneName);
    info.type = "pane";
    info.visible = widget->visibility();
    info.interactive = false;
    if (idMatchesFilter(info.id, filter))
      out.append(std::move(info));
  }

  // G6: ListWidget emits stable ….<list>.N index ids (skip opaque random child names)
  if (auto list = as<ListWidget>(widget)) {
    for (size_t i = 0; i < list->listSize(); ++i) {
      auto item = list->itemAt(i);
      if (!item)
        continue;
      String itemRel = relPath.empty() ? toString(i) : relPath + "." + toString(i);
      WidgetInfo info;
      info.id = widgetId(context, paneName, itemRel);
      info.type = "listItem";
      info.visible = item->visibility();
      info.interactive = item->active();
      info.text = listItemText(item.get());
      if (idMatchesFilter(info.id, filter))
        out.append(std::move(info));
      // Descend into item children without re-emitting the item root
      for (size_t c = 0; c < item->numChildren(); ++c) {
        auto child = item->getChildNum(c);
        if (!child)
          continue;
        collectRecursive(child.get(), context, paneName, itemRel + "." + child->name(), out, filter);
      }
    }
    return;
  }

  for (size_t i = 0; i < widget->numChildren(); ++i) {
    auto child = widget->getChildNum(i);
    if (!child)
      continue;
    String childRel = relPath.empty() ? child->name() : relPath + "." + child->name();
    collectRecursive(child.get(), context, paneName, childRel, out, filter);
  }
}

void collectPrefixedRecursive(Widget* widget, String const& idPrefix, String const& relPath,
    List<WidgetInfo>& out, Maybe<String> const& filter) {
  if (!widget)
    return;
  if (!relPath.empty()) {
    WidgetInfo info;
    info.id = strf("{}.widget.{}", idPrefix, relPath);
    info.type = widgetTypeName(widget);
    info.visible = widget->visibility();
    info.interactive = widget->interactive() && widget->active();
    info.text = widgetText(widget);
    if (idMatchesFilter(info.id, filter))
      out.append(std::move(info));
  }

  if (auto list = as<ListWidget>(widget)) {
    for (size_t i = 0; i < list->listSize(); ++i) {
      auto item = list->itemAt(i);
      if (!item)
        continue;
      String itemRel = relPath.empty() ? toString(i) : relPath + "." + toString(i);
      WidgetInfo info;
      info.id = strf("{}.widget.{}", idPrefix, itemRel);
      info.type = "listItem";
      info.visible = item->visibility();
      info.interactive = item->active();
      info.text = listItemText(item.get());
      if (idMatchesFilter(info.id, filter))
        out.append(std::move(info));
      for (size_t c = 0; c < item->numChildren(); ++c) {
        auto child = item->getChildNum(c);
        if (!child)
          continue;
        collectPrefixedRecursive(child.get(), idPrefix, itemRel + "." + child->name(), out, filter);
      }
    }
    return;
  }

  for (size_t i = 0; i < widget->numChildren(); ++i) {
    auto child = widget->getChildNum(i);
    if (!child)
      continue;
    String childRel = relPath.empty() ? child->name() : relPath + "." + child->name();
    collectPrefixedRecursive(child.get(), idPrefix, childRel, out, filter);
  }
}

} // namespace

void collectWidgets(Widget* root, String const& context, String const& paneName, List<WidgetInfo>& out,
    Maybe<String> const& filter) {
  if (!root)
    return;
  collectRecursive(root, context, paneName, "", out, filter);
}

void collectWidgetsPrefixed(Widget* root, String const& idPrefix, List<WidgetInfo>& out,
    Maybe<String> const& filter) {
  if (!root || idPrefix.empty())
    return;
  collectPrefixedRecursive(root, idPrefix, "", out, filter);
}

WidgetPtr findByPath(Widget* root, String const& dottedPath) {
  if (!root || dottedPath.empty())
    return {};
  WidgetPtr current;
  Widget* cursor = root;
  for (auto const& part : dottedPath.split(".")) {
    if (part.empty())
      continue;
    // G6: numeric segment under ListWidget → itemAt(index)
    if (auto list = as<ListWidget>(cursor)) {
      if (auto idx = parseUintToken(part)) {
        current = list->itemAt(*idx);
        if (!current)
          return {};
        cursor = current.get();
        continue;
      }
    }
    current = cursor->fetchChild(part);
    if (!current)
      return {};
    cursor = current.get();
  }
  return current;
}

bool invokeWidget(Widget* root, String const& dottedPath, Maybe<String> const& eventId,
    Maybe<String> const& action, Json const& args) {
  // Agent-sourced ops already log via logUiEvent — suppress G8 native hook reentrancy.
  Widget::SuppressUiNativeEventHook suppressNative;
  auto widget = findByPath(root, dottedPath);
  if (!widget)
    return false;

  ItemClickKind kind = parseItemClickKind(action);
  bool wantShift = args.getBool("shift", false);
  if (action && action->equalsIgnoreCase("shiftClick"))
    wantShift = true;

  String buttonName = kind == ItemClickKind::Right ? "right" : kind == ItemClickKind::Middle ? "middle" : "left";

  auto& guiCtx = GuiContext::singleton();
  bool prevShift = guiCtx.shiftHeld();
  if (wantShift)
    guiCtx.setShiftHeld(true);

  bool ok = false;
  JsonObject eventFields;

  // G1 ItemGrid: path to grid (+ args.index/slot) or child path "grid.N"
  if (auto grid = as<ItemGridWidget>(widget.get())) {
    size_t index = 0;
    if (args.contains("index"))
      index = (size_t)args.getUInt("index");
    else if (args.contains("slot"))
      index = (size_t)args.getUInt("slot");
    // else index 0 — grid-relative (matches child names "0","1",…)
    ok = fireItemGrid(grid, index, kind);
    eventFields = JsonObject{{"item", "grid"}, {"index", index}, {"shift", wantShift}, {"button", buttonName}};
  } else if (auto slot = as<ItemSlotWidget>(widget.get())) {
    // Child of ItemGrid named "N" → fire parent grid at N (grid owns inventory callbacks)
    if (auto parentGrid = as<ItemGridWidget>(slot->parent())) {
      auto idx = parseUintToken(slot->name());
      if (idx) {
        ok = fireItemGrid(parentGrid, *idx, kind);
        eventFields =
            JsonObject{{"item", "gridSlot"}, {"index", *idx}, {"shift", wantShift}, {"button", buttonName}};
      }
    } else {
      ok = fireItemSlot(slot, kind);
      eventFields = JsonObject{{"item", "slot"}, {"shift", wantShift}, {"button", buttonName}};
    }
  } else if (auto list = as<ListWidget>(widget.get())) {
    // Clicking the list itself: optional args.index, else no-op unless selected
    size_t index = (size_t)args.getUInt("index", args.getUInt("slot", list->selectedItem() == NPos ? 0 : list->selectedItem()));
    if (index < list->listSize()) {
      list->setSelected(index);
      ok = true;
      eventFields = JsonObject{{"item", "list"}, {"index", index}};
    }
  } else if (auto tabs = as<TabSetWidget>(widget.get())) {
    // G13: select tab by index / next / prev without mouse
    String a = action.value("select").toLower();
    size_t index = tabs->selectedTab();
    if (args.contains("index") || args.contains("tab") || args.contains("value")) {
      index = (size_t)args.getUInt("index", args.getUInt("tab", args.getUInt("value", 0)));
    } else if (a == "next" || a == "right") {
      index = tabs->selectedTab() + 1;
    } else if (a == "prev" || a == "previous" || a == "left") {
      index = tabs->selectedTab() == 0 ? 0 : tabs->selectedTab() - 1;
    } else if (a == "click" || a == "activate" || a == "select" || a == "set" || a == "setselected") {
      index = (size_t)args.getUInt("index", args.getUInt("tab", tabs->selectedTab()));
    }
    if (index < tabs->tabCount()) {
      tabs->tabSelect(index);
      ok = true;
      eventFields = JsonObject{{"item", "tabSet"}, {"index", index}};
    }
  } else if (auto scroll = as<ScrollArea>(widget.get())) {
    // G13: scrollAreaBy without mouse — args.dx/dy or directional action
    String a = action.value("scroll").toLower();
    int step = args.getInt("delta", args.getInt("step", 40));
    int dx = args.getInt("dx", args.getInt("x", 0));
    int dy = args.getInt("dy", args.getInt("y", 0));
    if (dx == 0 && dy == 0) {
      if (a == "up" || a == "scrollup")
        dy = step;
      else if (a == "down" || a == "scrolldown")
        dy = -step;
      else if (a == "left" || a == "scrollleft")
        dx = -step;
      else if (a == "right" || a == "scrollright")
        dx = step;
      else if (a == "pageup")
        dy = std::max(1, scroll->areaSize()[1]);
      else if (a == "pagedown")
        dy = -std::max(1, scroll->areaSize()[1]);
      else if (args.contains("offset") && args.get("offset").isType(Json::Type::Object)) {
        auto o = args.get("offset");
        Vec2I want{(int)o.getInt("x", 0), (int)o.getInt("y", 0)};
        auto cur = scroll->scrollOffset();
        dx = want[0] - cur[0];
        dy = want[1] - cur[1];
      } else {
        // default click/scroll → small down step for discovery
        dy = -step;
      }
    }
    scroll->scrollAreaBy({dx, dy});
    ok = true;
    auto off = scroll->scrollOffset();
    eventFields = JsonObject{{"item", "scrollArea"}, {"dx", dx}, {"dy", dy}, {"scrollX", off[0]}, {"scrollY", off[1]}};
  } else if (auto stack = as<StackWidget>(widget.get())) {
    // G15: StackWidget::showPage by index / name / next / prev without mouse
    String a = action.value("select").toLower();
    size_t pageCount = stack->numChildren();
    auto current = stack->currentPage();
    size_t index = 0;
    if (current.isLeft())
      index = current.left();
    else if (current.isRight()) {
      for (size_t i = 0; i < pageCount; ++i) {
        auto child = stack->getChildNum(i);
        if (child && child->name() == current.right()) {
          index = i;
          break;
        }
      }
    }

    Maybe<String> byName;
    if (args.contains("name") && args.get("name").isType(Json::Type::String))
      byName = args.getString("name");
    else if (args.contains("page") && args.get("page").isType(Json::Type::String))
      byName = args.getString("page");
    else if (a == "name" && args.contains("value") && args.get("value").isType(Json::Type::String))
      byName = args.getString("value");

    if (byName) {
      if (stack->fetchChild(*byName)) {
        stack->showPage(*byName);
        ok = true;
        eventFields = JsonObject{{"item", "stack"}, {"name", *byName}};
      }
    } else {
      if (args.contains("index") || args.contains("page") || args.contains("value")) {
        index = (size_t)args.getUInt("index", args.getUInt("page", args.getUInt("value", 0)));
      } else if (a == "next" || a == "right") {
        index = index + 1;
      } else if (a == "prev" || a == "previous" || a == "left") {
        index = index == 0 ? 0 : index - 1;
      } else if (a == "click" || a == "activate" || a == "select" || a == "set" || a == "setselected"
          || a == "show" || a == "showpage") {
        index = (size_t)args.getUInt("index", args.getUInt("page", index));
      }
      if (index < pageCount) {
        stack->showPage(index);
        ok = true;
        eventFields = JsonObject{{"item", "stack"}, {"index", index}};
      }
    }
  } else if (auto button = as<ButtonWidget>(widget.get())) {
    // LargeCharPlateWidget is a ButtonWidget — activate covers plates.
    button->activate();
    ok = true;
  } else if (widget->parent()) {
    // G6: click on list item widget → select index on parent ListWidget
    if (auto parentList = as<ListWidget>(widget->parent())) {
      size_t pos = parentList->itemPosition(widget);
      if (pos != NPos) {
        parentList->setSelected(pos);
        ok = true;
        eventFields = JsonObject{{"item", "listItem"}, {"index", pos}};
      }
    }
  }

  guiCtx.setShiftHeld(prevShift);

  if (ok && eventId)
    logUiEvent("click", *eventId, eventFields);
  return ok;
}

bool setWidgetText(Widget* root, String const& dottedPath, String const& text, Maybe<String> const& eventId) {
  auto widget = findByPath(root, dottedPath);
  if (!widget)
    return false;
  if (auto box = as<TextBoxWidget>(widget.get())) {
    box->setText(text, true, true);
    if (eventId)
      logUiEvent("value", *eventId, JsonObject{{"value", text}});
    return true;
  }
  return false;
}

bool focusWidget(Widget* root, String const& dottedPath, Maybe<String> const& eventId) {
  Widget::SuppressUiNativeEventHook suppressNative;
  auto widget = findByPath(root, dottedPath);
  if (!widget || !widget->visibility())
    return false;
  widget->focus();
  if (eventId)
    logUiEvent("focus", *eventId);
  return true;
}

bool setWidgetValue(Widget* root, String const& dottedPath, Json const& value, Maybe<String> const& eventId) {
  Widget::SuppressUiNativeEventHook suppressNative;
  auto widget = findByPath(root, dottedPath);
  if (!widget)
    return false;
  if (auto slider = as<SliderBarWidget>(widget.get())) {
    if (value.isType(Json::Type::Int) || value.isType(Json::Type::Float)) {
      slider->setVal((int)value.toDouble(), true);
      if (eventId)
        logUiEvent("value", *eventId, JsonObject{{"value", value}});
      return true;
    }
    return false;
  }
  if (auto button = as<ButtonWidget>(widget.get())) {
    if (value.isType(Json::Type::Bool)) {
      bool want = value.toBool();
      if (button->isCheckable()) {
        if (button->isChecked() != want)
          button->activate();
        bool ok = button->isChecked() == want;
        if (ok && eventId)
          logUiEvent("value", *eventId, JsonObject{{"value", want}});
        return ok;
      }
      if (want)
        button->activate();
      if (eventId)
        logUiEvent("click", *eventId, JsonObject{{"value", want}});
      return true;
    }
  }
  if (auto list = as<ListWidget>(widget.get())) {
    if (value.isType(Json::Type::Int) || value.isType(Json::Type::Float)) {
      size_t idx = (size_t)value.toUInt();
      if (idx >= list->listSize())
        return false;
      list->setSelected(idx);
      if (eventId)
        logUiEvent("value", *eventId, JsonObject{{"value", value}});
      return true;
    }
  }
  // G13 TabSet select by index
  if (auto tabs = as<TabSetWidget>(widget.get())) {
    if (value.isType(Json::Type::Int) || value.isType(Json::Type::Float)) {
      size_t idx = (size_t)value.toUInt();
      if (idx >= tabs->tabCount())
        return false;
      tabs->tabSelect(idx);
      if (eventId)
        logUiEvent("value", *eventId, JsonObject{{"value", value}});
      return true;
    }
  }
  // G13 ScrollArea absolute offset {x,y} or relative {dx,dy}
  if (auto scroll = as<ScrollArea>(widget.get())) {
    if (value.isType(Json::Type::Object)) {
      int dx = 0;
      int dy = 0;
      if (value.contains("dx") || value.contains("dy")) {
        dx = (int)value.getInt("dx", 0);
        dy = (int)value.getInt("dy", 0);
      } else {
        Vec2I want{(int)value.getInt("x", 0), (int)value.getInt("y", 0)};
        auto cur = scroll->scrollOffset();
        dx = want[0] - cur[0];
        dy = want[1] - cur[1];
      }
      scroll->scrollAreaBy({dx, dy});
      if (eventId) {
        auto off = scroll->scrollOffset();
        logUiEvent("value", *eventId, JsonObject{{"scrollX", off[0]}, {"scrollY", off[1]}});
      }
      return true;
    }
  }
  // G15 StackWidget showPage by index or name
  if (auto stack = as<StackWidget>(widget.get())) {
    if (value.isType(Json::Type::Int) || value.isType(Json::Type::Float)) {
      size_t idx = (size_t)value.toUInt();
      if (idx >= stack->numChildren())
        return false;
      stack->showPage(idx);
      if (eventId)
        logUiEvent("value", *eventId, JsonObject{{"value", value}});
      return true;
    }
    if (value.isType(Json::Type::String)) {
      String name = value.toString();
      if (!stack->fetchChild(name))
        return false;
      stack->showPage(name);
      if (eventId)
        logUiEvent("value", *eventId, JsonObject{{"value", name}});
      return true;
    }
  }
  return false;
}

bool setListSelected(Widget* root, String const& dottedPath, size_t index, Maybe<String> const& eventId) {
  auto widget = findByPath(root, dottedPath);
  if (!widget)
    return false;
  if (auto list = as<ListWidget>(widget.get())) {
    if (index >= list->listSize())
      return false;
    list->setSelected(index);
    if (eventId)
      logUiEvent("value", *eventId, JsonObject{{"value", index}});
    return true;
  }
  return false;
}

} // namespace AgentUi
}
