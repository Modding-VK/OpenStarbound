#pragma once

#include "StarPane.hpp"
#include "StarImageProcessing.hpp"
#include "StarHumanoid.hpp"

namespace Star {

class Player;
typedef shared_ptr<Player> PlayerPtr;

STAR_EXCEPTION(CharCreationException, StarException);

STAR_CLASS(CharCreationPane);
class CharCreationPane : public Pane {
public:
  // The callback here is either called with null (when the user hits the
  // cancel button) or the newly created player (when the user hits the save
  // button).
  CharCreationPane(function<void(PlayerPtr)> requestCloseFunc);

  void randomize();
  void randomizeName();

  // Extra4 Agent UI (G5) — curated CharCreate without mouse.
  StringList agentSpeciesList() const;
  Json agentState() const;
  bool agentSetSpecies(size_t index);
  bool agentSetSpeciesByName(String const& name);
  bool agentSetGender(size_t index);
  bool agentSetMode(size_t index);
  // spinner: mainSkinColor|alty|hairStyle|shirt|pants|heady|shirtColor|pantsColor|personality
  // direction: +1 up / -1 down (also accepts "up"/"down" via host)
  bool agentSpinner(String const& spinnerName, int direction);

  virtual void tick(float dt) override;
  virtual bool sendEvent(InputEvent const& event) override;

  virtual PanePtr createTooltip(Vec2I const&) override;

private:
  void nameBoxCallback(Widget* object);

  void changed();

  void createPlayer();

  PlayerPtr m_previewPlayer;

  StringList m_speciesList;

  size_t m_speciesChoice;
  size_t m_genderChoice;
  size_t m_modeChoice;
  size_t m_bodyColor;
  size_t m_alty;
  size_t m_hairChoice;
  size_t m_heady;
  size_t m_shirtChoice;
  size_t m_shirtColor;
  size_t m_pantsChoice;
  size_t m_pantsColor;
  size_t m_personality;
};

}
