#pragma once

#include "StarPane.hpp"
#include "StarMainInterfaceTypes.hpp"
#include "StarUniverseClient.hpp"

namespace Star {

STAR_CLASS(GraphicsMenu);
STAR_CLASS(ShadersMenu);

class GraphicsMenu : public Pane {
public:
  GraphicsMenu(PaneManager* manager,UniverseClientPtr client);

  void show() override;
  void dismissed() override;

  void toggleFullscreen();

  // Extra 4 Agent UI — shadersMenu() defined in .cpp (ShadersMenu:Pane visible there)
  void displayShaders();
  PanePtr shadersMenu() const;

private:
  static StringList const ConfigKeys;

  void initConfig();
  void syncGui();

  void apply();
  void applyWindowSettings();

  List<Vec2U> m_resList;
  List<float> m_interfaceScaleList;
  List<float> m_zoomList;
  List<float> m_cameraSpeedList;

  JsonObject m_localChanges;
  
  ShadersMenuPtr m_shadersMenu;
  PaneManager* m_paneManager;
};

}
