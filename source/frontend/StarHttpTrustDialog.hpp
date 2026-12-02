#pragma once

#include "StarPane.hpp"

namespace Star {

STAR_CLASS(HttpTrustDialog);

enum class HttpTrustReply {
  Allow,
  Deny
};

class HttpTrustDialog final : public Pane {
public:
  HttpTrustDialog();

  ~HttpTrustDialog() override = default;

  void displayRequest(String const& domain, function<void(HttpTrustReply, bool)> callback);

  void dismissed() override;

  // Extra4 G10 — Agent UI allow/deny without mouse (optional remember for Allow)
  bool agentAccept(Maybe<bool> remember = {});
  bool agentDeny();

private:
  void reply(HttpTrustReply replyType, Maybe<bool> rememberOverride = {});

  String m_domain;
  bool m_confirmed;
  function<void(HttpTrustReply, bool)> m_callback;
};

}

