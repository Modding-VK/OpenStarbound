#pragma once
#include <functional>

#include "StarBaseScriptPane.hpp"
#include "StarChatTypes.hpp"
#include "StarMaybe.hpp"

namespace Star {

STAR_CLASS(UniverseClient);
STAR_CLASS(TextBoxWidget);
STAR_CLASS(LabelWidget);
STAR_CLASS(ButtonWidget);
STAR_CLASS(ImageStretchWidget);
STAR_CLASS(CanvasWidget);
STAR_CLASS(Chat);

class Chat : public BaseScriptPane {
public:
  Chat(UniverseClientPtr client, Json const&);

  void startChat();
  void startCommand();
  bool hasFocus() const override;
  virtual bool sendEvent(InputEvent const& event) override;
  void stopChat();
  virtual void renderImpl() override;
  virtual void hide() override;

  virtual void update(float dt) override;

  void addLine(String const& text, bool showPane = true);
  void addMessages(List<ChatReceivedMessage> const& messages, bool showPane = true);
  void addHistory(String const& chat);
  void clear(size_t count = std::numeric_limits<size_t>::max());

  // Agent Play G-W9 — read-only recent chat log (newest last).
  JsonArray recentTail(size_t limit) const;

  String currentChat() const;
  bool setCurrentChat(String const& chat, bool moveCursor = false);
  void clearCurrentChat();

  ChatSendMode sendMode() const;

  void incrementIndex();
  void decrementIndex();

  float visible() const;

  void scrollUp();
  void scrollDown();
  void scrollBottom();

  // Extra 3: privilege-filtered `/` command Tab-complete. Provider returns
  // replacement text; optional matchedOut/selectedOut feed E3-R1 preview.
  // reverse=true for Shift+Tab (E3-R2).
  void setCommandAutocomplete(function<Maybe<String>(String const& text, size_t& cycle, StringList& matchedOut, size_t& selectedOut, bool reverse)> completer);

  // E3-R1: short match list above the chat input (native chat only).
  void refreshAcPreview(StringList const& matched, size_t selectedIndex);
  void clearAcPreview();

private:
  Maybe<String> tryAutocompleteCommand(StringList& matchedOut, size_t& selectedOut, bool reverse = false);
  void layoutAcPreview();
  struct LogMessage {
    MessageContext::Mode mode;
    String portrait;
    String text;
  };

  void updateBottomButton();

  UniverseClientPtr m_client;
  bool m_scripted;

  TextBoxWidgetPtr m_textBox;
  LabelWidgetPtr m_say;
  ButtonWidgetPtr m_bottomButton;
  ButtonWidgetPtr m_upButton;
  Deque<String> m_chatHistory;
  unsigned m_chatPrevIndex;
  int64_t m_timeChatLastActive;
  float m_chatVisTime;
  float m_fadeRate;
  TextStyle m_chatTextStyle;
  unsigned m_chatHistoryLimit;
  int m_historyOffset;
  String m_chatFormatString;

  CanvasWidgetPtr m_chatLog;
  Vec2I m_chatLogPadding;

  ImageStretchWidgetPtr m_background;
  int m_defaultHeight;
  int m_bodyHeight;
  int m_expandedBodyHeight;
  bool m_expanded;

  void updateSize();

  Vec2I m_portraitTextOffset;
  Vec2I m_portraitImageOffset;
  float m_portraitScale;
  int m_portraitVerticalMargin;
  String m_portraitBackground;

  Map<MessageContext::Mode, String> m_colorCodes;
  Deque<LogMessage> m_receivedMessages;

  Set<MessageContext::Mode> m_modeFilter;
  ChatSendMode m_sendMode;

  function<Maybe<String>(String const& text, size_t& cycle, StringList& matchedOut, size_t& selectedOut, bool reverse)> m_commandAutocomplete;
  size_t m_commandAutocompleteCycle = 0;
  String m_commandAutocompletePrefix; // E3-R9: reset cycle when token changes
  // Held while Tab is cycling: the typed stem, so the next Tab does not
  // treat the token just inserted as a new prefix filter.
  Maybe<String> m_commandAutocompleteQuery;
  Maybe<String> m_commandAutocompleteApplied;

  LabelWidgetPtr m_acPreviewLabel;
  bool m_acPreviewVisible = false;
};

}
