#include "StarCloudOAuthPkce.hpp"

#include "StarEncode.hpp"
#include "StarRandom.hpp"
#include "StarSha256.hpp"

#include <cstdio>

namespace Star {

String cloudOAuthUrlEncode(String const& value) {
  String out;
  for (auto c : value.utf8()) {
    unsigned char uc = (unsigned char)c;
    if ((uc >= 'A' && uc <= 'Z') || (uc >= 'a' && uc <= 'z') || (uc >= '0' && uc <= '9')
        || uc == '-' || uc == '_' || uc == '.' || uc == '~') {
      out.append(String(1, (char)uc));
    } else if (uc == ' ') {
      out.append("+");
    } else {
      char buf[8];
      std::snprintf(buf, sizeof(buf), "%%%02X", uc);
      out.append(buf);
    }
  }
  return out;
}

CloudOAuthPkcePair cloudOAuthGeneratePkce() {
  ByteArray raw = Random::randBytes(32);
  String verifier = base64Encode(raw, true);
  ByteArray hash = sha256(verifier);
  String challenge = base64Encode(hash, true);
  return CloudOAuthPkcePair{verifier, challenge};
}

String cloudOAuthDefaultRedirectUri() {
  return "http://127.0.0.1:8765/opensb/oauth";
}

String cloudOAuthGoogleAuthUrl(String const& clientId, String const& redirectUri,
    String const& state, String const& codeChallenge) {
  // TR-8 — identity scopes up front. ¬drive.file in 2b.
  return String("https://accounts.google.com/o/oauth2/v2/auth")
      + "?client_id=" + cloudOAuthUrlEncode(clientId)
      + "&redirect_uri=" + cloudOAuthUrlEncode(redirectUri)
      + "&response_type=code"
      + "&scope=openid%20email%20profile"
      + "&state=" + cloudOAuthUrlEncode(state)
      + "&code_challenge=" + cloudOAuthUrlEncode(codeChallenge)
      + "&code_challenge_method=S256"
      + "&access_type=offline"
      + "&prompt=consent";
}

String cloudOAuthOneDriveAuthUrl(String const& clientId, String const& tenant,
    String const& redirectUri, String const& state, String const& codeChallenge) {
  String t = tenant.empty() ? String("consumers") : tenant;
  // Single offline_access in scope list (TR-9 — do not also force via MSAL extras later).
  return String("https://login.microsoftonline.com/") + cloudOAuthUrlEncode(t) + "/oauth2/v2.0/authorize"
      + "?client_id=" + cloudOAuthUrlEncode(clientId)
      + "&response_type=code"
      + "&redirect_uri=" + cloudOAuthUrlEncode(redirectUri)
      + "&response_mode=query"
      + "&scope=openid%20profile%20email%20offline_access%20User.Read"
      + "&state=" + cloudOAuthUrlEncode(state)
      + "&code_challenge=" + cloudOAuthUrlEncode(codeChallenge)
      + "&code_challenge_method=S256";
}

}
