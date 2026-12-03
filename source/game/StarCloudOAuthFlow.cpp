#include "StarCloudOAuthFlow.hpp"

#include "StarCloudOAuthClients.hpp"
#include "StarCloudOAuthPkce.hpp"
#include "StarEncode.hpp"
#include "StarException.hpp"
#include "StarFile.hpp"
#include "StarHttpClient.hpp"
#include "StarJson.hpp"
#include "StarLogging.hpp"
#include "StarRandom.hpp"

#include <functional>

namespace Star {

namespace {
  struct PendingAuth {
    CloudOAuthProvider provider = CloudOAuthProvider::None;
    String clientId;
    String tenant;
    String redirectUri;
    String codeVerifier;
    String state;
  };

  PendingAuth& pending() {
    static PendingAuth p;
    return p;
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

  try {
    openUrl(url);
  } catch (std::exception const& e) {
    cancelPending();
    Logger::warn("OpenStarbound Sync Cloud OAuth: openUrl failed: {}", outputException(e, false));
    return String("Could not open system browser");
  }

  Logger::info("OpenStarbound Sync Cloud OAuth: browser auth started for {}",
      cloudOAuthProviderId(provider));
  return {};
}

Maybe<String> CloudOAuthFlow::poll(String const& searchDirectory, Maybe<String>& outLabel) {
  outLabel = {};
  if (!isPending())
    return {};

  String drop = authCodeDropPath(searchDirectory);
  if (!File::isFile(drop))
    return {};

  String code;
  String state;
  String providerId;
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
    return String("OAuth callback file invalid");
  }

  try {
    File::remove(drop);
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud OAuth: failed to remove authcode drop: {}",
        outputException(e, false));
  }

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
  // Clear verifier from memory before any further work.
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
