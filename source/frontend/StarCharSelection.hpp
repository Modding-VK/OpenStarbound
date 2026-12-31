#pragma once

#include "StarPane.hpp"
#include "StarPlayerStorage.hpp"

namespace Star {

STAR_CLASS(PlayerStorage);

class CharSelectionPane : public Pane {
public:
  typedef function<void()> CreateCharCallback;
  typedef function<void(PlayerPtr const&)> SelectCharacterCallback;
  typedef function<void(Uuid)> DeleteCharacterCallback;

  CharSelectionPane(PlayerStoragePtr playerStorage, CreateCharCallback createCallback,
      SelectCharacterCallback selectCallback, DeleteCharacterCallback deleteCallback);

  bool sendEvent(InputEvent const& event) override;
  void show() override;
  void updateCharacterPlates();
  void setPlatesWillRebuildCallback(function<void()> callback);
  void setReadOnly(bool readOnly);

  // Extra 4 — agent-stable CharSelect (no mouse coords).
  void setSearchFilter(String const& search);
  bool selectCharacterPlate(unsigned plateIndex1Based);
  bool selectCharacterByName(String const& nameSubstring);
  StringList visibleCharacterNames() const;

  // Extra4 G12 — page / clearSearch without mouse
  void agentShiftPage(int delta);
  void agentClearSearch();
  unsigned agentScrollOffset() const;

private:
  void shiftCharacters(int movement);
  void selectCharacter(unsigned buttonIndex);

  PlayerStoragePtr m_playerStorage;
  unsigned m_downScroll;
  String m_search;
  List<Uuid> m_filteredList;
  bool m_readOnly = false;

  CreateCharCallback m_createCallback;
  SelectCharacterCallback m_selectCallback;
  DeleteCharacterCallback m_deleteCallback;
  function<void()> m_platesWillRebuildCallback;
};
typedef shared_ptr<CharSelectionPane> CharSelectionPanePtr;
}
