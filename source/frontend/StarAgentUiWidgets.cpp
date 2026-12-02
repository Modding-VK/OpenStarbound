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

namespace Star {
namespace AgentUi {

namespace {

String widgetTypeName(Widget* widget) {
  if (as<LargeCharPlateWidget>(widget))
    return "largeCharPlate";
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
  return {};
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
    current = cursor->fetchChild(part);
    if (!current)
      return {};
    cursor = current.get();
  }
  return current;
}

bool invokeWidget(Widget* root, String const& dottedPath, Maybe<String> const& eventId) {
  auto widget = findByPath(root, dottedPath);
  if (!widget)
    return false;
  // LargeCharPlateWidget is a ButtonWidget — activate covers plates.
  if (auto button = as<ButtonWidget>(widget.get())) {
    button->activate();
    if (eventId)
      logUiEvent("click", *eventId);
    return true;
  }
  return false;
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
  auto widget = findByPath(root, dottedPath);
  if (!widget || !widget->visibility())
    return false;
  widget->focus();
  if (eventId)
    logUiEvent("focus", *eventId);
  return true;
}

bool setWidgetValue(Widget* root, String const& dottedPath, Json const& value, Maybe<String> const& eventId) {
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
