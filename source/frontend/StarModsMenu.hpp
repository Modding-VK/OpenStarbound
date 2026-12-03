#pragma once

#include "StarPane.hpp"

namespace Star {

STAR_CLASS(LabelWidget);
STAR_CLASS(ButtonWidget);
STAR_CLASS(ListWidget);

class ModsMenu : public Pane {
public:
  ModsMenu();

  void update(float dt) override;

  // G-MOD0: shared display-name policy for MCP mods.list/info (friendlyName→name→basename).
  static String bestModName(JsonObject const& metadata, String const& sourcePath);

private:
  void openLink();
  void openWorkshop();

  StringList m_assetsSources;

  ListWidgetPtr m_modList;
  LabelWidgetPtr m_modName;
  LabelWidgetPtr m_modAuthor;
  LabelWidgetPtr m_modVersion;
  LabelWidgetPtr m_modPath;
  LabelWidgetPtr m_modDescription;

  ButtonWidgetPtr m_linkButton;
  ButtonWidgetPtr m_copyLinkButton;
};

}
