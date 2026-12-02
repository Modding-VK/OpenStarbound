#include "StarAgentUi.hpp"
#include "StarButtonWidget.hpp"
#include "StarTextBoxWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarPane.hpp"

namespace Star {
namespace AgentUi {

namespace {

String widgetTypeName(Widget* widget) {
  if (as<ButtonWidget>(widget))
    return "button";
  if (as<TextBoxWidget>(widget))
    return "textbox";
  if (as<LabelWidget>(widget))
    return "label";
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

} // namespace

void collectWidgets(Widget* root, String const& context, String const& paneName, List<WidgetInfo>& out,
    Maybe<String> const& filter) {
  if (!root)
    return;
  collectRecursive(root, context, paneName, "", out, filter);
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

bool invokeWidget(Widget* root, String const& dottedPath) {
  auto widget = findByPath(root, dottedPath);
  if (!widget)
    return false;
  if (auto button = as<ButtonWidget>(widget.get())) {
    button->activate();
    return true;
  }
  return false;
}

bool setWidgetText(Widget* root, String const& dottedPath, String const& text) {
  auto widget = findByPath(root, dottedPath);
  if (!widget)
    return false;
  if (auto box = as<TextBoxWidget>(widget.get())) {
    box->setText(text, true, true);
    return true;
  }
  return false;
}

bool focusWidget(Widget* root, String const& dottedPath) {
  auto widget = findByPath(root, dottedPath);
  if (!widget || !widget->visibility())
    return false;
  widget->focus();
  return true;
}

} // namespace AgentUi
}
