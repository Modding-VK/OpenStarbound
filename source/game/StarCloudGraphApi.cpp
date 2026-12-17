#include "StarCloudGraphApi.hpp"

#include "StarCloudOAuthPkce.hpp"
#include "StarException.hpp"
#include "StarHttpClient.hpp"
#include "StarJson.hpp"
#include "StarLogging.hpp"

namespace Star {

namespace {

Maybe<String> graphHttpError(HttpResponse const& resp, String const& op) {
  if (!resp.error.empty() || resp.statusCode < 200 || resp.statusCode >= 300) {
    Logger::warn("OpenStarbound Sync Cloud Graph API: {} HTTP {}", op, resp.statusCode);
    if (resp.statusCode == 401 || resp.statusCode == 403)
      return String("OneDrive API needs files re-auth (Files.ReadWrite)");
    return String("OneDrive API ") + op + " failed";
  }
  return {};
}

}

Maybe<String> CloudGraphApi::ensureFolder(String const& accessToken, String const& folderName,
    CloudRemoteFolderMeta& outMeta) {
  outMeta = {};
  if (accessToken.empty())
    return String("OneDrive API missing access");
  if (folderName.empty())
    return String("OneDrive folder name empty");

  // Look under root children for an existing folder by name (Files.ReadWrite, ¬approot).
  HttpRequest listReq;
  listReq.method = "GET";
  listReq.url = String("https://graph.microsoft.com/v1.0/me/drive/root/children")
      + "?$select=id,name,webUrl,folder"
      + "&$filter=" + cloudOAuthUrlEncode(String("name eq '") + folderName + "'");
  listReq.headers["Authorization"] = String("Bearer ") + accessToken;
  HttpResponse listResp = HttpClient::requestAsync(listReq).get();
  // Some Graph tenants reject $filter on children — fall back to unfiltered scan.
  if (listResp.statusCode >= 200 && listResp.statusCode < 300) {
    try {
      Json json = Json::parseJson(listResp.body);
      for (auto const& item : json.getArray("value", JsonArray{})) {
        if (item.getString("name", "") == folderName && item.contains("folder")) {
          outMeta.folderId = item.getString("id", "");
          outMeta.name = folderName;
          outMeta.webUrl = item.getString("webUrl", "");
          if (!outMeta.folderId.empty()) {
            Logger::info("OpenStarbound Sync Cloud Graph API: linked existing folder");
            return {};
          }
        }
      }
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud Graph API: list parse failed: {}",
          outputException(e, false));
    }
  } else if (listResp.statusCode != 400) {
    if (auto err = graphHttpError(listResp, "list"))
      return err;
  }

  HttpRequest createReq;
  createReq.method = "POST";
  createReq.url = "https://graph.microsoft.com/v1.0/me/drive/root/children";
  createReq.headers["Authorization"] = String("Bearer ") + accessToken;
  createReq.headers["Content-Type"] = "application/json";
  JsonObject body{
    {"name", folderName},
    {"folder", JsonObject{}},
    {"@microsoft.graph.conflictBehavior", "fail"}
  };
  createReq.body = Json(body).printJson(0);
  HttpResponse createResp = HttpClient::requestAsync(createReq).get();
  // 409 conflict → re-list without filter.
  if (createResp.statusCode == 409) {
    HttpRequest relist;
    relist.method = "GET";
    relist.url = "https://graph.microsoft.com/v1.0/me/drive/root/children?$select=id,name,webUrl,folder";
    relist.headers["Authorization"] = String("Bearer ") + accessToken;
    HttpResponse relistResp = HttpClient::requestAsync(relist).get();
    if (auto err = graphHttpError(relistResp, "relist"))
      return err;
    try {
      Json json = Json::parseJson(relistResp.body);
      for (auto const& item : json.getArray("value", JsonArray{})) {
        if (item.getString("name", "") == folderName && item.contains("folder")) {
          outMeta.folderId = item.getString("id", "");
          outMeta.name = folderName;
          outMeta.webUrl = item.getString("webUrl", "");
          if (!outMeta.folderId.empty())
            return {};
        }
      }
    } catch (...) {
    }
    return String("OneDrive API folder conflict unresolved");
  }
  if (auto err = graphHttpError(createResp, "create"))
    return err;

  try {
    Json json = Json::parseJson(createResp.body);
    outMeta.folderId = json.getString("id", "");
    outMeta.name = json.getString("name", folderName);
    outMeta.webUrl = json.getString("webUrl", "");
    if (outMeta.folderId.empty())
      return String("OneDrive API create missing item id");
    Logger::info("OpenStarbound Sync Cloud Graph API: created folder");
    return {};
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud Graph API: create parse failed: {}",
        outputException(e, false));
    return String("OneDrive API create parse failed");
  }
}

Maybe<String> CloudGraphApi::uploadProbe(String const& accessToken, String const& folderItemId,
    String const& fileName, String const& contents) {
  if (accessToken.empty() || folderItemId.empty() || fileName.empty())
    return String("OneDrive API uploadProbe bad args");

  HttpRequest req;
  req.method = "PUT";
  req.url = String("https://graph.microsoft.com/v1.0/me/drive/items/")
      + cloudOAuthUrlEncode(folderItemId) + ":/" + cloudOAuthUrlEncode(fileName) + ":/content";
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  req.headers["Content-Type"] = "text/plain";
  req.body = contents;
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = graphHttpError(resp, "uploadProbe"))
    return err;
  Logger::info("OpenStarbound Sync Cloud Graph API: probe uploaded");
  return {};
}

Maybe<String> CloudGraphApi::downloadFile(String const& accessToken, String const& itemId,
    String& outBody) {
  outBody = "";
  if (accessToken.empty() || itemId.empty())
    return String("OneDrive API download bad args");
  HttpRequest req;
  req.method = "GET";
  req.url = String("https://graph.microsoft.com/v1.0/me/drive/items/")
      + cloudOAuthUrlEncode(itemId) + "/content";
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = graphHttpError(resp, "download"))
    return err;
  outBody = resp.body;
  return {};
}

Maybe<String> CloudGraphApi::listChildren(String const& accessToken, String const& folderItemId,
    List<CloudRemoteChild>& outChildren) {
  outChildren.clear();
  if (accessToken.empty() || folderItemId.empty())
    return String("OneDrive API listChildren bad args");

  HttpRequest req;
  req.method = "GET";
  req.url = String("https://graph.microsoft.com/v1.0/me/drive/items/")
      + cloudOAuthUrlEncode(folderItemId) + "/children?$select=id,name,folder,file";
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = graphHttpError(resp, "listChildren"))
    return err;

  try {
    Json json = Json::parseJson(resp.body);
    for (auto const& item : json.getArray("value", JsonArray{})) {
      CloudRemoteChild child;
      child.id = item.getString("id", "");
      child.name = item.getString("name", "");
      child.isFolder = item.contains("folder");
      if (!child.id.empty() && !child.name.empty())
        outChildren.append(std::move(child));
    }
    return {};
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud Graph API: listChildren parse failed: {}",
        outputException(e, false));
    return String("OneDrive API listChildren parse failed");
  }
}

Maybe<String> CloudGraphApi::ensureChildFolder(String const& accessToken, String const& parentItemId,
    String const& folderName, String& outFolderId) {
  outFolderId = "";
  if (accessToken.empty() || parentItemId.empty() || folderName.empty())
    return String("OneDrive API ensureChildFolder bad args");

  List<CloudRemoteChild> children;
  if (auto err = listChildren(accessToken, parentItemId, children))
    return err;
  for (auto const& c : children) {
    if (c.isFolder && c.name == folderName) {
      outFolderId = c.id;
      return {};
    }
  }

  HttpRequest createReq;
  createReq.method = "POST";
  createReq.url = String("https://graph.microsoft.com/v1.0/me/drive/items/")
      + cloudOAuthUrlEncode(parentItemId) + "/children";
  createReq.headers["Authorization"] = String("Bearer ") + accessToken;
  createReq.headers["Content-Type"] = "application/json";
  JsonObject body{
    {"name", folderName},
    {"folder", JsonObject{}},
    {"@microsoft.graph.conflictBehavior", "replace"}
  };
  createReq.body = Json(body).printJson(0);
  HttpResponse createResp = HttpClient::requestAsync(createReq).get();
  if (auto err = graphHttpError(createResp, "ensureChildFolder"))
    return err;
  try {
    Json json = Json::parseJson(createResp.body);
    outFolderId = json.getString("id", "");
    if (outFolderId.empty())
      return String("OneDrive API ensureChildFolder missing id");
    return {};
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud Graph API: ensureChildFolder parse failed: {}",
        outputException(e, false));
    return String("OneDrive API ensureChildFolder parse failed");
  }
}

Maybe<String> CloudGraphApi::uploadFile(String const& accessToken, String const& folderItemId,
    String const& fileName, ByteArray const& contents) {
  if (accessToken.empty() || folderItemId.empty() || fileName.empty())
    return String("OneDrive API uploadFile bad args");

  HttpRequest req;
  req.method = "PUT";
  req.url = String("https://graph.microsoft.com/v1.0/me/drive/items/")
      + cloudOAuthUrlEncode(folderItemId) + ":/" + cloudOAuthUrlEncode(fileName) + ":/content";
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  req.headers["Content-Type"] = "application/octet-stream";
  req.body = String(contents.ptr(), contents.size());
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = graphHttpError(resp, "uploadFile"))
    return err;
  return {};
}

}
