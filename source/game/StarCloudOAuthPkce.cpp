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

String cloudOAuthGoogleScopeString(bool includeFilesScopes) {
  // TR-8 — single consent set. AC-7 drive.file · ¬restricted drive / AppFolder.
  if (includeFilesScopes)
    return "openid email profile https://www.googleapis.com/auth/drive.file";
  return "openid email profile";
}

String cloudOAuthOneDriveScopeString(bool includeFilesScopes) {
  // TR-9 — exactly one offline_access. AC-7 Files.ReadWrite · ¬Files.ReadWrite.All / approot.
  if (includeFilesScopes)
    return "openid profile email offline_access User.Read Files.ReadWrite";
  return "openid profile email offline_access User.Read";
}

String cloudOAuthGoogleAuthUrl(String const& clientId, String const& redirectUri,
    String const& state, String const& codeChallenge, bool includeFilesScopes) {
  return String("https://accounts.google.com/o/oauth2/v2/auth")
      + "?client_id=" + cloudOAuthUrlEncode(clientId)
      + "&redirect_uri=" + cloudOAuthUrlEncode(redirectUri)
      + "&response_type=code"
      + "&scope=" + cloudOAuthUrlEncode(cloudOAuthGoogleScopeString(includeFilesScopes))
      + "&state=" + cloudOAuthUrlEncode(state)
      + "&code_challenge=" + cloudOAuthUrlEncode(codeChallenge)
      + "&code_challenge_method=S256"
      + "&access_type=offline"
      + "&prompt=consent";
}

String cloudOAuthOneDriveAuthUrl(String const& clientId, String const& tenant,
    String const& redirectUri, String const& state, String const& codeChallenge,
    bool includeFilesScopes) {
  String t = tenant.empty() ? String("consumers") : tenant;
  return String("https://login.microsoftonline.com/") + cloudOAuthUrlEncode(t) + "/oauth2/v2.0/authorize"
      + "?client_id=" + cloudOAuthUrlEncode(clientId)
      + "&response_type=code"
      + "&redirect_uri=" + cloudOAuthUrlEncode(redirectUri)
      + "&response_mode=query"
      + "&scope=" + cloudOAuthUrlEncode(cloudOAuthOneDriveScopeString(includeFilesScopes))
      + "&state=" + cloudOAuthUrlEncode(state)
      + "&code_challenge=" + cloudOAuthUrlEncode(codeChallenge)
      + "&code_challenge_method=S256";
}

}
