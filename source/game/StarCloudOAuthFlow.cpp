#include "StarCloudOAuthFlow.hpp"

#include "StarCloudOAuthClients.hpp"
#include "StarCloudOAuthPkce.hpp"
#include "StarEncode.hpp"
#include "StarException.hpp"
#include "StarFile.hpp"
#include "StarHostAddress.hpp"
#include "StarHttpClient.hpp"
#include "StarJson.hpp"
#include "StarLogging.hpp"
#include "StarMap.hpp"
#include "StarRandom.hpp"
#include "StarTcp.hpp"
#include "StarThread.hpp"

#include <cctype>
#include <functional>
#include <memory>

namespace Star {

namespace {
  constexpr uint16_t LoopbackPort = 8765;
  constexpr char const* LoopbackPath = "/opensb/oauth";

  struct PendingAuth {
    CloudOAuthProvider provider = CloudOAuthProvider::None;
    String clientId;
    String tenant;
    String redirectUri;
    String codeVerifier;
    String state;
  };

  struct LoopbackState {
    Mutex mutex;
    Maybe<String> code;
    Maybe<String> state;
    Maybe<String> error;
    std::unique_ptr<TcpServer> server;
  };

  PendingAuth& pending() {
    static PendingAuth p;
    return p;
  }

  LoopbackState& loopback() {
    static LoopbackState s;
    return s;
  }

  String urlDecodeComponent(String const& in) {
    String out;
    auto utf8 = in.utf8();
    for (size_t i = 0; i < utf8.size(); ++i) {
      char c = utf8[i];
      if (c == '+') {
        out.append(" ");
      } else if (c == '%' && i + 2 < utf8.size()
          && std::isxdigit((unsigned char)utf8[i + 1])
          && std::isxdigit((unsigned char)utf8[i + 2])) {
        auto hexVal = [](char h) -> int {
          if (h >= '0' && h <= '9')
            return h - '0';
          if (h >= 'a' && h <= 'f')
            return 10 + (h - 'a');
          if (h >= 'A' && h <= 'F')
            return 10 + (h - 'A');
          return 0;
        };
        char decoded = (char)((hexVal(utf8[i + 1]) << 4) | hexVal(utf8[i + 2]));
        out.append(String(1, decoded));
        i += 2;
      } else {
        out.append(String(1, c));
      }
    }
    return out;
  }

  Map<String, String> parseQuery(String const& query) {
    Map<String, String> out;
    if (query.empty())
      return out;
    for (auto const& part : query.split("&")) {
      if (part.empty())
        continue;
      auto eq = part.find("=");
      if (eq == NPos)
        out[urlDecodeComponent(part)] = "";
      else
        out[urlDecodeComponent(part.substr(0, eq))] = urlDecodeComponent(part.substr(eq + 1));
    }
    return out;
  }

  void sendLoopbackResponse(TcpSocketPtr const& conn, int status, String const& body) {
    if (!conn)
      return;
    String reason = status == 200 ? "OK" : (status == 404 ? "Not Found" : "Bad Request");
    String payload = String("HTTP/1.1 ") + toString(status) + " " + reason + "\r\n"
        + "Content-Type: text/html; charset=utf-8\r\n"
        + "Connection: close\r\n"
        + "Content-Length: " + toString(body.utf8Size()) + "\r\n"
        + "\r\n" + body;
    try {
      conn->setTimeout(2000);
      auto bytes = payload.utf8();
      size_t sent = 0;
      while (sent < bytes.size())
        sent += conn->send(bytes.data() + sent, bytes.size() - sent);
    } catch (...) {
    }
  }

  void handleLoopbackConnection(TcpSocketPtr conn) {
    if (!conn)
      return;
    try {
      conn->setTimeout(2000);
      String req;
      char buf[1024];
      while (req.utf8Size() < 8192 && !req.contains("\r\n\r\n")) {
        size_t n = conn->receive(buf, sizeof(buf));
        if (n == 0)
          break;
        req.append(String(buf, n));
      }

      auto firstLineEnd = req.find("\r\n");
      String requestLine = firstLineEnd == NPos ? req : req.substr(0, firstLineEnd);
      auto parts = requestLine.split(" ");
      if (parts.size() < 2 || parts[0] != "GET") {
        sendLoopbackResponse(conn, 400, "<html><body><p>Bad request.</p></body></html>");
        return;
      }

      String target = parts[1];
      String path = target;
      String query;
      auto qpos = target.find("?");
      if (qpos != NPos) {
        path = target.substr(0, qpos);
        query = target.substr(qpos + 1);
      }
      if (path != LoopbackPath) {
        sendLoopbackResponse(conn, 404, "<html><body><p>Not found.</p></body></html>");
        return;
      }

      auto params = parseQuery(query);
      {
        MutexLocker lock(loopback().mutex);
        if (auto err = params.maybe("error"))
          loopback().error = *err;
        if (auto code = params.maybe("code"))
          loopback().code = *code;
        if (auto state = params.maybe("state"))
          loopback().state = *state;
      }

      // Never echo code/state into the page body.
      sendLoopbackResponse(conn, 200,
          "<html><body><p>OpenStarbound Sync Cloud sign-in complete. You can close this window.</p></body></html>");
    } catch (...) {
    }
  }

  void stopLoopbackListener() {
    std::unique_ptr<TcpServer> dying;
    {
      MutexLocker lock(loopback().mutex);
      dying = std::move(loopback().server);
      loopback().code = {};
      loopback().state = {};
      loopback().error = {};
    }
    if (dying) {
      try {
        dying->stop();
      } catch (...) {
      }
      dying.reset();
    }
  }

  Maybe<String> startLoopbackListener() {
    stopLoopbackListener();
    try {
      HostAddressWithPort addr(HostAddress::localhost(NetworkMode::IPv4), LoopbackPort);
      auto server = std::make_unique<TcpServer>(addr);
      server->setAcceptCallback([](TcpSocketPtr socket) {
        handleLoopbackConnection(std::move(socket));
      }, 50);
      {
        MutexLocker lock(loopback().mutex);
        loopback().server = std::move(server);
        loopback().code = {};
        loopback().state = {};
        loopback().error = {};
      }
      Logger::info("OpenStarbound Sync Cloud OAuth: loopback listening on 127.0.0.1:{}", LoopbackPort);
      return {};
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: loopback bind failed: {}",
          outputException(e, false));
      return String("Loopback bind failed on 127.0.0.1:8765 — use authcode drop fallback");
    }
  }

  // true = memory had a result (codeOut/stateOut or errorOut filled). false = still waiting.
  bool takeMemoryCapture(String& codeOut, String& stateOut, Maybe<String>& errorOut) {
    MutexLocker lock(loopback().mutex);
    errorOut = {};
    if (loopback().error) {
      errorOut = *loopback().error;
      loopback().error = {};
      loopback().code = {};
      loopback().state = {};
      return true;
    }
    if (!loopback().code)
      return false;
    codeOut = *loopback().code;
    stateOut = loopback().state ? *loopback().state : String();
    loopback().code = {};
    loopback().state = {};
    return true;
  }

  Maybe<String> exchangeGoogle(PendingAuth const& p, String const& code, String& accessOut, String& refreshOut) {
    HttpRequest req;
    req.method = "POST";
    req.url = "https://oauth2.googleapis.com/token";
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    req.body = String("client_id=") + cloudOAuthUrlEncode(p.clientId)
        + "&code=" + cloudOAuthUrlEncode(code)
        + "&code_verifier=" + cloudOAuthUrlEncode(p.codeVerifier)
        + "&redirect_uri=" + cloudOAuthUrlEncode(p.redirectUri)
        + "&grant_type=authorization_code";
    HttpResponse resp = HttpClient::requestAsync(req).get();
    if (!resp.error.empty() || resp.statusCode < 200 || resp.statusCode >= 300) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: Google token exchange HTTP {}", resp.statusCode);
      return String("Google auth token exchange failed");
    }
    try {
      Json json = Json::parseJson(resp.body);
      accessOut = json.getString("access_token", "");
      refreshOut = json.getString("refresh_token", "");
      if (accessOut.empty())
        return String("Google auth missing access token");
      return {};
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: Google token JSON parse failed: {}",
          outputException(e, false));
      return String("Google auth token parse failed");
    }
  }

  Maybe<String> exchangeOneDrive(PendingAuth const& p, String const& code, String& accessOut, String& refreshOut) {
    String tenant = p.tenant.empty() ? String("consumers") : p.tenant;
    HttpRequest req;
    req.method = "POST";
    req.url = String("https://login.microsoftonline.com/") + tenant + "/oauth2/v2.0/token";
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    // TR-9 — single offline_access; E8-P0-2c adds Files.ReadWrite in same string.
    req.body = String("client_id=") + cloudOAuthUrlEncode(p.clientId)
        + "&scope=" + cloudOAuthUrlEncode(cloudOAuthOneDriveScopeString(true))
        + "&code=" + cloudOAuthUrlEncode(code)
        + "&redirect_uri=" + cloudOAuthUrlEncode(p.redirectUri)
        + "&grant_type=authorization_code"
        + "&code_verifier=" + cloudOAuthUrlEncode(p.codeVerifier);
    HttpResponse resp = HttpClient::requestAsync(req).get();
    if (!resp.error.empty() || resp.statusCode < 200 || resp.statusCode >= 300) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: OneDrive token exchange HTTP {}", resp.statusCode);
      return String("OneDrive auth token exchange failed");
    }
    try {
      Json json = Json::parseJson(resp.body);
      accessOut = json.getString("access_token", "");
      refreshOut = json.getString("refresh_token", "");
      if (accessOut.empty())
        return String("OneDrive auth missing access token");
      return {};
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: OneDrive token JSON parse failed: {}",
          outputException(e, false));
      return String("OneDrive auth token parse failed");
    }
  }

  Maybe<String> refreshGoogle(String const& clientId, String const& refresh,
      String& accessOut, String& refreshOut) {
    HttpRequest req;
    req.method = "POST";
    req.url = "https://oauth2.googleapis.com/token";
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    req.body = String("client_id=") + cloudOAuthUrlEncode(clientId)
        + "&refresh_token=" + cloudOAuthUrlEncode(refresh)
        + "&grant_type=refresh_token";
    HttpResponse resp = HttpClient::requestAsync(req).get();
    if (!resp.error.empty() || resp.statusCode < 200 || resp.statusCode >= 300) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: Google silent refresh HTTP {}", resp.statusCode);
      return String("Google silent refresh failed — re-auth");
    }
    try {
      Json json = Json::parseJson(resp.body);
      accessOut = json.getString("access_token", "");
      refreshOut = json.getString("refresh_token", "");
      if (accessOut.empty())
        return String("Google silent refresh missing access token");
      return {};
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: Google refresh JSON parse failed: {}",
          outputException(e, false));
      return String("Google silent refresh parse failed");
    }
  }

  Maybe<String> refreshOneDrive(String const& clientId, String const& tenant, String const& refresh,
      String& accessOut, String& refreshOut) {
    String t = tenant.empty() ? String("consumers") : tenant;
    HttpRequest req;
    req.method = "POST";
    req.url = String("https://login.microsoftonline.com/") + t + "/oauth2/v2.0/token";
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    req.body = String("client_id=") + cloudOAuthUrlEncode(clientId)
        + "&scope=" + cloudOAuthUrlEncode(cloudOAuthOneDriveScopeString(true))
        + "&refresh_token=" + cloudOAuthUrlEncode(refresh)
        + "&grant_type=refresh_token";
    HttpResponse resp = HttpClient::requestAsync(req).get();
    if (!resp.error.empty() || resp.statusCode < 200 || resp.statusCode >= 300) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: OneDrive silent refresh HTTP {}", resp.statusCode);
      return String("OneDrive silent refresh failed — re-auth");
    }
    try {
      Json json = Json::parseJson(resp.body);
      accessOut = json.getString("access_token", "");
      refreshOut = json.getString("refresh_token", "");
      if (accessOut.empty())
        return String("OneDrive silent refresh missing access token");
      return {};
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: OneDrive refresh JSON parse failed: {}",
          outputException(e, false));
      return String("OneDrive silent refresh parse failed");
    }
  }

  String labelFromGoogle(String const& accessToken) {
    HttpRequest req;
    req.method = "GET";
    req.url = "https://openidconnect.googleapis.com/v1/userinfo";
    req.headers["Authorization"] = String("Bearer ") + accessToken;
    HttpResponse resp = HttpClient::requestAsync(req).get();
    if (resp.statusCode < 200 || resp.statusCode >= 300)
      return "Google Drive (account)";
    try {
      Json json = Json::parseJson(resp.body);
      String email = json.getString("email", "");
      if (!email.empty())
        return email;
      String name = json.getString("name", "");
      if (!name.empty())
        return name;
    } catch (...) {
    }
    return "Google Drive (account)";
  }

  String labelFromOneDrive(String const& accessToken) {
    HttpRequest req;
    req.method = "GET";
    req.url = "https://graph.microsoft.com/v1.0/me";
    req.headers["Authorization"] = String("Bearer ") + accessToken;
    HttpResponse resp = HttpClient::requestAsync(req).get();
    if (resp.statusCode < 200 || resp.statusCode >= 300)
      return "OneDrive (account)";
    try {
      Json json = Json::parseJson(resp.body);
      String mail = json.getString("mail", "");
      if (mail.empty())
        mail = json.getString("userPrincipalName", "");
      if (!mail.empty())
        return mail;
      String name = json.getString("displayName", "");
      if (!name.empty())
        return name;
    } catch (...) {
    }
    return "OneDrive (account)";
  }

  void revokeGoogleBestEffort(String const& token) {
    HttpRequest req;
    req.method = "POST";
    req.url = String("https://oauth2.googleapis.com/revoke?token=") + cloudOAuthUrlEncode(token);
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    try {
      HttpClient::requestAsync(req).get();
    } catch (...) {
    }
  }
}

String CloudOAuthFlow::authCodeDropFileName() {
  return "opensb-oauth-authcode.json";
}

String CloudOAuthFlow::authCodeDropPath(String const& searchDirectory) {
  return File::relativeTo(searchDirectory, authCodeDropFileName());
}

bool CloudOAuthFlow::isPending() {
  return pending().provider != CloudOAuthProvider::None;
}

CloudOAuthProvider CloudOAuthFlow::pendingProvider() {
  return pending().provider;
}

void CloudOAuthFlow::cancelPending() {
  stopLoopbackListener();
  pending() = PendingAuth{};
  Logger::info("OpenStarbound Sync Cloud OAuth: pending PKCE flow cancelled");
}

Maybe<String> CloudOAuthFlow::begin(String const& searchDirectory, CloudOAuthProvider provider,
    std::function<void(String const& url)> openUrl) {
  if (provider == CloudOAuthProvider::None)
    return String("No OAuth provider");
  auto cfg = CloudOAuthClients::tryLoad(searchDirectory, provider);
  if (!cfg)
    return String("OAuth client ID missing — add opensb-oauth-clients.json (see doc)");

  // Ensure any prior listener is down before arming a new pending PKCE.
  stopLoopbackListener();

  auto pkce = cloudOAuthGeneratePkce();
  String state = base64Encode(Random::randBytes(16), true);
  String redirect = cloudOAuthDefaultRedirectUri();
  String url;
  if (provider == CloudOAuthProvider::GoogleDrive)
    url = cloudOAuthGoogleAuthUrl(cfg->clientId, redirect, state, pkce.challenge);
  else
    url = cloudOAuthOneDriveAuthUrl(cfg->clientId, cfg->tenant, redirect, state, pkce.challenge);

  PendingAuth p;
  p.provider = provider;
  p.clientId = cfg->clientId;
  p.tenant = cfg->tenant;
  p.redirectUri = redirect;
  p.codeVerifier = pkce.verifier;
  p.state = state;
  pending() = std::move(p);

  Maybe<String> bindErr = startLoopbackListener();

  try {
    openUrl(url);
  } catch (std::exception const& e) {
    cancelPending();
    Logger::warn("OpenStarbound Sync Cloud OAuth: openUrl failed: {}", outputException(e, false));
    return String("Could not open system browser");
  }

  Logger::info("OpenStarbound Sync Cloud OAuth: browser auth started for {}",
      cloudOAuthProviderId(provider));
  // Bind fail leaves pending + drop fallback usable (Extras still polls).
  if (bindErr)
    return bindErr;
  return {};
}

Maybe<String> CloudOAuthFlow::poll(String const& searchDirectory, Maybe<String>& outLabel) {
  outLabel = {};
  if (!isPending())
    return {};

  String code;
  String state;
  String providerId;
  bool haveCode = false;

  // 1) Memory capture from in-process loopback (primary).
  Maybe<String> memError;
  if (takeMemoryCapture(code, state, memError)) {
    if (memError) {
      cancelPending();
      return String("OAuth loopback error: ") + *memError;
    }
    haveCode = true;
  }

  // 2) Drop-file fallback (opensb-oauth-authcode.json).
  if (!haveCode) {
    String drop = authCodeDropPath(searchDirectory);
    if (!File::isFile(drop))
      return {};

    try {
      Json json = Json::parseJson(File::readFileString(drop));
      code = json.getString("code", "");
      state = json.getString("state", "");
      providerId = json.getString("provider", "");
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: authcode drop parse failed: {}",
          outputException(e, false));
      try {
        File::remove(drop);
      } catch (...) {
      }
      cancelPending();
      return String("OAuth callback file invalid");
    }

    try {
      File::remove(drop);
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: failed to remove authcode drop: {}",
          outputException(e, false));
    }
    haveCode = true;
  }

  if (!haveCode)
    return {};

  auto& p = pending();
  if (!providerId.empty() && providerId != cloudOAuthProviderId(p.provider)) {
    cancelPending();
    return String("OAuth callback provider mismatch");
  }
  if (!state.empty() && state != p.state) {
    cancelPending();
    return String("OAuth callback state mismatch");
  }
  if (code.empty()) {
    cancelPending();
    return String("OAuth callback missing code");
  }

  String access;
  String refresh;
  Maybe<String> err;
  if (p.provider == CloudOAuthProvider::GoogleDrive)
    err = exchangeGoogle(p, code, access, refresh);
  else
    err = exchangeOneDrive(p, code, access, refresh);

  CloudOAuthProvider doneProvider = p.provider;
  // Clear verifier + stop listener before any further work.
  cancelPending();

  if (err)
    return err;

  if (!refresh.empty())
    CloudOAuthTokens::setRefresh(searchDirectory, doneProvider, refresh);
  else
    Logger::info("OpenStarbound Sync Cloud OAuth: token response had no refresh (access-only)");

  if (doneProvider == CloudOAuthProvider::GoogleDrive)
    outLabel = labelFromGoogle(access);
  else
    outLabel = labelFromOneDrive(access);

  Logger::info("OpenStarbound Sync Cloud OAuth: auth completed for {}",
      cloudOAuthProviderId(doneProvider));
  return {};
}

Maybe<String> CloudOAuthFlow::silentRefresh(String const& searchDirectory, CloudOAuthProvider provider,
    Maybe<String>& outLabel) {
  outLabel = {};
  String access;
  if (auto err = accessToken(searchDirectory, provider, access))
    return err;

  if (provider == CloudOAuthProvider::GoogleDrive)
    outLabel = labelFromGoogle(access);
  else
    outLabel = labelFromOneDrive(access);

  access = "";
  Logger::info("OpenStarbound Sync Cloud OAuth: silent refresh ok for {}",
      cloudOAuthProviderId(provider));
  return {};
}

Maybe<String> CloudOAuthFlow::accessToken(String const& searchDirectory, CloudOAuthProvider provider,
    String& outAccess) {
  outAccess = "";
  if (provider == CloudOAuthProvider::None)
    return String("No OAuth provider");

  auto refresh = CloudOAuthTokens::tryGetRefresh(searchDirectory, provider);
  if (!refresh)
    return String("No stored refresh — sign in");

  auto cfg = CloudOAuthClients::tryLoad(searchDirectory, provider);
  if (!cfg)
    return String("OAuth client ID missing — add opensb-oauth-clients.json (see doc)");

  String access;
  String newRefresh;
  Maybe<String> err;
  if (provider == CloudOAuthProvider::GoogleDrive)
    err = refreshGoogle(cfg->clientId, *refresh, access, newRefresh);
  else
    err = refreshOneDrive(cfg->clientId, cfg->tenant, *refresh, access, newRefresh);

  if (err)
    return err;

  if (!newRefresh.empty())
    CloudOAuthTokens::setRefresh(searchDirectory, provider, newRefresh);

  outAccess = std::move(access);
  return {};
}

void CloudOAuthFlow::revokeAndClear(String const& searchDirectory, CloudOAuthProvider provider) {
  if (provider == CloudOAuthProvider::None)
    return;
  if (isPending() && pendingProvider() == provider)
    cancelPending();

  auto refresh = CloudOAuthTokens::tryGetRefresh(searchDirectory, provider);
  if (refresh && provider == CloudOAuthProvider::GoogleDrive)
    revokeGoogleBestEffort(*refresh);
  // OneDrive / Entra: local slot delete is the P0-2b revoke surface (no public
  // refresh-revoke without extra Graph consent). Peer slots stay untouched.

  CloudOAuthTokens::clearSlot(searchDirectory, provider);
  Logger::info("OpenStarbound Sync Cloud OAuth: cleared slot for {}",
      cloudOAuthProviderId(provider));
}

}
