#include "StarCloudOAuthClients.hpp"

#include "StarException.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarLogging.hpp"

namespace Star {

String CloudOAuthClients::clientsFileName() {
  return "opensb-oauth-clients.json";
}

String CloudOAuthClients::clientsPath(String const& searchDirectory) {
  return File::relativeTo(searchDirectory, clientsFileName());
}

Maybe<CloudOAuthClientConfig> CloudOAuthClients::tryLoad(String const& searchDirectory, CloudOAuthProvider provider) {
  String key = cloudOAuthProviderId(provider);
  if (key.empty())
    return {};

  String path = clientsPath(searchDirectory);
  if (!File::isFile(path))
    return {};

  try {
    Json json = Json::parseJson(File::readFileString(path));
    if (!json.contains(key))
      return {};
    Json entry = json.get(key);
    CloudOAuthClientConfig cfg;
    cfg.clientId = entry.getString("clientId", "");
    cfg.tenant = entry.getString("tenant", "consumers");
    if (cfg.clientId.empty())
      return {};
    // Never log clientId values — path only.
    Logger::info("OpenStarbound Sync Cloud OAuth: loaded public client entry for {}", key);
    return cfg;
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud OAuth: failed to read clients file {}: {}",
        path, outputException(e, false));
    return {};
  }
}

}
