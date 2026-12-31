#include "StarCharSelection.hpp"
#include "StarGuiReader.hpp"
#include "StarRoot.hpp"
#include "StarLargeCharPlateWidget.hpp"
#include "StarTextBoxWidget.hpp"
#include "StarAssets.hpp"
#include "StarRandom.hpp"
#include "StarInputEvent.hpp"

namespace Star {

CharSelectionPane::CharSelectionPane(PlayerStoragePtr playerStorage,
    CreateCharCallback createCallback,
    SelectCharacterCallback selectCallback,
    DeleteCharacterCallback deleteCallback)
  : m_playerStorage(playerStorage),
    m_downScroll(0),
    m_search(""),
    m_filteredList({}),
    m_createCallback(createCallback),
    m_selectCallback(selectCallback),
    m_deleteCallback(deleteCallback) {
  auto& root = Root::singleton();

  GuiReader guiReader;

  guiReader.registerCallback("playerUpButton", [=](Widget*) { shiftCharacters(-1); });
  guiReader.registerCallback("playerDownButton", [=](Widget*) { shiftCharacters(1); });
  guiReader.registerCallback("charSelector1", [=](Widget*) { selectCharacter(0); });
  guiReader.registerCallback("charSelector2", [=](Widget*) { selectCharacter(1); });
  guiReader.registerCallback("charSelector3", [=](Widget*) { selectCharacter(2); });
  guiReader.registerCallback("charSelector4", [=](Widget*) { selectCharacter(3); });
  guiReader.registerCallback("createCharButton", [=](Widget*) {
    if (m_createCallback)
      m_createCallback();
  });
  guiReader.registerCallback("searchCharacter", [=](Widget* obj) { 
    m_downScroll = 0;
    m_search = convert<TextBoxWidget>(obj)->getText().trim().toLower();
    updateCharacterPlates();
  });
  guiReader.registerCallback("clearSearch", [=](Widget*) {
    fetchChild<TextBoxWidget>("searchCharacter")->setText("");
  });
  guiReader.registerCallback("toggleDismissCheckbox", [=](Widget* widget) {
    auto configuration = Root::singleton().configuration();
    configuration->set("characterSwapDismisses", as<ButtonWidget>(widget)->isChecked());
  });

  guiReader.construct(root.assets()->json("/interface/windowconfig/charselection.config"), this);
}

bool CharSelectionPane::sendEvent(InputEvent const& event) {
  if (m_visible) {
    if (auto mouseWheel = event.ptr<MouseWheelEvent>()) {
      if (inMember(*context()->mousePosition(event))) {
        if (mouseWheel->mouseWheel == MouseWheel::Down)
          shiftCharacters(1);
        else if (mouseWheel->mouseWheel == MouseWheel::Up)
          shiftCharacters(-1);
        return true;
      }
    }
  }
  return Pane::sendEvent(event);
}

void CharSelectionPane::show() {
  Pane::show();

  m_downScroll = 0;
  fetchChild<TextBoxWidget>("searchCharacter")->setText("");
  updateCharacterPlates();
}

void CharSelectionPane::shiftCharacters(int shift) {
  m_downScroll = std::max<int>(std::min<int>(m_downScroll + shift, m_filteredList.size() - 3), 0);
  updateCharacterPlates();
}

void CharSelectionPane::selectCharacter(unsigned buttonIndex) {
  if (m_downScroll + buttonIndex < m_filteredList.size()) {
    auto playerUuid = m_filteredList.get(m_downScroll + buttonIndex);
    auto player = m_playerStorage->loadPlayer(playerUuid);
    if (player->isPermaDead() && !player->isAdmin()) {
      auto sound = Random::randValueFrom(
                       Root::singleton().assets()->json("/interface.config:buttonClickFailSound").toArray(), "")
                       .toString();
      if (!sound.empty())
        context()->playAudio(sound);
    } else if (m_selectCallback) {
      m_selectCallback(player);
    }
  } else if (m_createCallback) {
    m_createCallback();
  }
}

void CharSelectionPane::setPlatesWillRebuildCallback(function<void()> callback) {
  m_platesWillRebuildCallback = std::move(callback);
}

void CharSelectionPane::updateCharacterPlates() {
  // enableDelete releases the previous trash button before the new one exists.
  if (m_platesWillRebuildCallback)
    m_platesWillRebuildCallback();

  auto updatePlayerLine = [this](String name, unsigned scrollPosition) {
    m_filteredList = m_playerStorage->playerUuidListByName(m_search);
    auto charSelector = fetchChild<LargeCharPlateWidget>(name);

    if (m_filteredList.size() > 0 && scrollPosition < m_filteredList.size()) {
      auto playerUuid = m_filteredList.get(scrollPosition);
      if (auto player = m_playerStorage->loadPlayer(playerUuid)) {
        charSelector->show();
        player->humanoid()->setFacingDirection(Direction::Right);
        charSelector->setPlayer(player);
        if (!m_readOnly)
          charSelector->enableDelete([this, playerUuid](Widget*) {
            if (m_deleteCallback)
              m_deleteCallback(playerUuid);
          });
        return;
      }
    }
    charSelector->setPlayer(PlayerPtr());
    charSelector->disableDelete();
    if (m_readOnly)
      charSelector->hide();
  };

  updatePlayerLine("charSelector1", m_downScroll + 0);
  updatePlayerLine("charSelector2", m_downScroll + 1);
  updatePlayerLine("charSelector3", m_downScroll + 2);
  updatePlayerLine("charSelector4", m_downScroll + 3);

  if (m_downScroll > 0)
    fetchChild("playerUpButton")->show();
  else
    fetchChild("playerUpButton")->hide();

  if (m_downScroll < m_filteredList.size() - 3)
    fetchChild("playerDownButton")->show();
  else
    fetchChild("playerDownButton")->hide();
}

void CharSelectionPane::setReadOnly(bool readOnly) {
  findChild("createCharButton")->setVisibility(!(m_readOnly = readOnly));
}

void CharSelectionPane::setSearchFilter(String const& search) {
  m_downScroll = 0;
  m_search = search.trim().toLower();
  if (auto box = fetchChild<TextBoxWidget>("searchCharacter"))
    box->setText(search, false, true);
  updateCharacterPlates();
}

bool CharSelectionPane::selectCharacterPlate(unsigned plateIndex1Based) {
  if (plateIndex1Based < 1 || plateIndex1Based > 4)
    return false;
  selectCharacter(plateIndex1Based - 1);
  return true;
}

bool CharSelectionPane::selectCharacterByName(String const& nameSubstring) {
  String needle = nameSubstring.trim().toLower();
  if (needle.empty())
    return false;

  m_filteredList = m_playerStorage->playerUuidListByName(m_search);
  for (size_t i = 0; i < m_filteredList.size(); ++i) {
    auto player = m_playerStorage->loadPlayer(m_filteredList.get(i));
    if (!player)
      continue;
    if (player->name().toLower().contains(needle)) {
      // Scroll plate window so target is visible, then select by plate slot.
      if (i + 1 <= 3)
        m_downScroll = 0;
      else
        m_downScroll = (unsigned)std::max<int>(0, (int)i - 2);
      updateCharacterPlates();
      unsigned plate = (unsigned)(i - m_downScroll);
      selectCharacter(plate);
      return true;
    }
  }
  return false;
}

StringList CharSelectionPane::visibleCharacterNames() const {
  StringList names;
  for (unsigned plate = 0; plate < 4; ++plate) {
    size_t index = m_downScroll + plate;
    if (index >= m_filteredList.size())
      break;
    if (auto player = m_playerStorage->loadPlayer(m_filteredList.get(index)))
      names.append(player->name());
  }
  return names;
}

void CharSelectionPane::agentShiftPage(int delta) {
  shiftCharacters(delta);
}

void CharSelectionPane::agentClearSearch() {
  setSearchFilter("");
  if (auto box = fetchChild<TextBoxWidget>("searchCharacter"))
    box->setText("", false, true);
}

unsigned CharSelectionPane::agentScrollOffset() const {
  return m_downScroll;
}

}
