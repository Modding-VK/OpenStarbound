#include "StarCloudDriveApi.hpp"

#include "StarCloudOAuthPkce.hpp"
#include "StarException.hpp"
#include "StarHttpClient.hpp"
#include "StarJson.hpp"
#include "StarLogging.hpp"

namespace Star {

namespace {

Maybe<String> driveHttpError(HttpResponse const& resp, String const& op) {
  if (!resp.error.empty() || resp.statusCode < 200 || resp.statusCode >= 300) {
    Logger::warn("OpenStarbound Sync Cloud Drive API: {} HTTP {}", op, resp.statusCode);
    if (resp.statusCode == 401 || resp.statusCode == 403)
      return String("Drive API needs files re-auth (drive.file)");
    return String("Drive API ") + op + " failed";
  }
  return {};
}

}

Maybe<String> CloudDriveApi::ensureFolder(String const& accessToken, String const& folderName,
    CloudRemoteFolderMeta& outMeta) {
  outMeta = {};
  if (accessToken.empty())
    return String("Drive API missing access");
  if (folderName.empty())
    return String("Drive folder name empty");

  // Search for an existing user-visible folder by exact name (drive.file scope).
  String q = String("mimeType='application/vnd.google-apps.folder' and name='")
      + folderName.replace("'", "\\'") + "' and trashed=false";
  HttpRequest listReq;
  listReq.method = "GET";
  listReq.url = String("https://www.googleapis.com/drive/v3/files?pageSize=5&fields=files(id,name,webViewLink)")
      + "&q=" + cloudOAuthUrlEncode(q);
  listReq.headers["Authorization"] = String("Bearer ") + accessToken;
  HttpResponse listResp = HttpClient::requestAsync(listReq).get();
  if (auto err = driveHttpError(listResp, "list"))
    return err;

  try {
    Json json = Json::parseJson(listResp.body);
    JsonArray files = json.getArray("files", JsonArray{});
    if (!files.empty()) {
      Json f = files[0];
      outMeta.folderId = f.getString("id", "");
      outMeta.name = f.getString("name", folderName);
      outMeta.webUrl = f.getString("webViewLink", "");
      if (!outMeta.folderId.empty()) {
        Logger::info("OpenStarbound Sync Cloud Drive API: linked existing folder");
        return {};
      }
    }
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud Drive API: list parse failed: {}",
        outputException(e, false));
    return String("Drive API list parse failed");
  }

  // Create folder in the user's visible Drive tree (AC-7 — ¬AppFolder).
  HttpRequest createReq;
  createReq.method = "POST";
  createReq.url = "https://www.googleapis.com/drive/v3/files?fields=id,name,webViewLink";
  createReq.headers["Authorization"] = String("Bearer ") + accessToken;
  createReq.headers["Content-Type"] = "application/json";
  JsonObject body{
    {"name", folderName},
    {"mimeType", "application/vnd.google-apps.folder"}
  };
  createReq.body = Json(body).printJson(0);
  HttpResponse createResp = HttpClient::requestAsync(createReq).get();
  if (auto err = driveHttpError(createResp, "create"))
    return err;

  try {
    Json json = Json::parseJson(createResp.body);
    outMeta.folderId = json.getString("id", "");
    outMeta.name = json.getString("name", folderName);
    outMeta.webUrl = json.getString("webViewLink", "");
    if (outMeta.folderId.empty())
      return String("Drive API create missing folder id");
    Logger::info("OpenStarbound Sync Cloud Drive API: created folder");
    return {};
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud Drive API: create parse failed: {}",
        outputException(e, false));
    return String("Drive API create parse failed");
  }
}

Maybe<String> CloudDriveApi::uploadProbe(String const& accessToken, String const& folderId,
    String const& fileName, String const& contents) {
  if (accessToken.empty() || folderId.empty() || fileName.empty())
    return String("Drive API uploadProbe bad args");

  // multipart upload into the linked folder (visible tree under drive.file).
  String boundary = "opensb_drive_probe";
  String meta = Json(JsonObject{
    {"name", fileName},
    {"parents", JsonArray{folderId}}
  }).printJson(0);

  String body;
  body += "--" + boundary + "\r\n";
  body += "Content-Type: application/json; charset=UTF-8\r\n\r\n";
  body += meta + "\r\n";
  body += "--" + boundary + "\r\n";
  body += "Content-Type: text/plain\r\n\r\n";
  body += contents + "\r\n";
  body += "--" + boundary + "--";

  HttpRequest req;
  req.method = "POST";
  req.url = "https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields=id,name";
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  req.headers["Content-Type"] = String("multipart/related; boundary=") + boundary;
  req.body = body;
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = driveHttpError(resp, "uploadProbe"))
    return err;
  Logger::info("OpenStarbound Sync Cloud Drive API: probe uploaded");
  return {};
}

Maybe<String> CloudDriveApi::downloadFile(String const& accessToken, String const& fileId,
    String& outBody) {
  outBody = "";
  if (accessToken.empty() || fileId.empty())
    return String("Drive API download bad args");
  HttpRequest req;
  req.method = "GET";
  req.url = String("https://www.googleapis.com/drive/v3/files/") + cloudOAuthUrlEncode(fileId)
      + "?alt=media";
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = driveHttpError(resp, "download"))
    return err;
  outBody = resp.body;
  return {};
}

Maybe<String> CloudDriveApi::listChildren(String const& accessToken, String const& folderId,
    List<CloudRemoteChild>& outChildren) {
  outChildren.clear();
  if (accessToken.empty() || folderId.empty())
    return String("Drive API listChildren bad args");

  String q = String("'") + folderId.replace("'", "\\'") + "' in parents and trashed=false";
  HttpRequest req;
  req.method = "GET";
  req.url = String("https://www.googleapis.com/drive/v3/files?pageSize=100")
      + "&fields=files(id,name,mimeType)"
      + "&q=" + cloudOAuthUrlEncode(q);
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = driveHttpError(resp, "listChildren"))
    return err;

  try {
    Json json = Json::parseJson(resp.body);
    for (auto const& f : json.getArray("files", JsonArray{})) {
      CloudRemoteChild child;
      child.id = f.getString("id", "");
      child.name = f.getString("name", "");
      child.isFolder = f.getString("mimeType", "") == "application/vnd.google-apps.folder";
      if (!child.id.empty() && !child.name.empty())
        outChildren.append(std::move(child));
    }
    return {};
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud Drive API: listChildren parse failed: {}",
        outputException(e, false));
    return String("Drive API listChildren parse failed");
  }
}

Maybe<String> CloudDriveApi::ensureChildFolder(String const& accessToken, String const& parentFolderId,
    String const& folderName, String& outFolderId) {
  outFolderId = "";
  if (accessToken.empty() || parentFolderId.empty() || folderName.empty())
    return String("Drive API ensureChildFolder bad args");

  List<CloudRemoteChild> children;
  if (auto err = listChildren(accessToken, parentFolderId, children))
    return err;
  for (auto const& c : children) {
    if (c.isFolder && c.name == folderName) {
      outFolderId = c.id;
      return {};
    }
  }

  HttpRequest createReq;
  createReq.method = "POST";
  createReq.url = "https://www.googleapis.com/drive/v3/files?fields=id,name";
  createReq.headers["Authorization"] = String("Bearer ") + accessToken;
  createReq.headers["Content-Type"] = "application/json";
  JsonObject body{
    {"name", folderName},
    {"mimeType", "application/vnd.google-apps.folder"},
    {"parents", JsonArray{parentFolderId}}
  };
  createReq.body = Json(body).printJson(0);
  HttpResponse createResp = HttpClient::requestAsync(createReq).get();
  if (auto err = driveHttpError(createResp, "ensureChildFolder"))
    return err;
  try {
    Json json = Json::parseJson(createResp.body);
    outFolderId = json.getString("id", "");
    if (outFolderId.empty())
      return String("Drive API ensureChildFolder missing id");
    return {};
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud Drive API: ensureChildFolder parse failed: {}",
        outputException(e, false));
    return String("Drive API ensureChildFolder parse failed");
  }
}

Maybe<String> CloudDriveApi::uploadFile(String const& accessToken, String const& folderId,
    String const& fileName, ByteArray const& contents) {
  if (accessToken.empty() || folderId.empty() || fileName.empty())
    return String("Drive API uploadFile bad args");

  // Replace existing same-name file under folder when present.
  List<CloudRemoteChild> children;
  if (auto err = listChildren(accessToken, folderId, children))
    return err;
  for (auto const& c : children) {
    if (!c.isFolder && c.name == fileName) {
      HttpRequest upd;
      upd.method = "PATCH";
      upd.url = String("https://www.googleapis.com/upload/drive/v3/files/")
          + cloudOAuthUrlEncode(c.id) + "?uploadType=media";
      upd.headers["Authorization"] = String("Bearer ") + accessToken;
      upd.headers["Content-Type"] = "application/octet-stream";
      upd.body = String(contents.ptr(), contents.size());
      HttpResponse resp = HttpClient::requestAsync(upd).get();
      if (auto err = driveHttpError(resp, "uploadFileReplace"))
        return err;
      return {};
    }
  }

  String boundary = "opensb_drive_sci";
  String meta = Json(JsonObject{
    {"name", fileName},
    {"parents", JsonArray{folderId}}
  }).printJson(0);

  String body;
  body += "--" + boundary + "\r\n";
  body += "Content-Type: application/json; charset=UTF-8\r\n\r\n";
  body += meta + "\r\n";
  body += "--" + boundary + "\r\n";
  body += "Content-Type: application/octet-stream\r\n\r\n";
  body += String(contents.ptr(), contents.size());
  body += "\r\n--" + boundary + "--";

  HttpRequest req;
  req.method = "POST";
  req.url = "https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields=id,name";
  req.headers["Authorization"] = String("Bearer ") + accessToken;
  req.headers["Content-Type"] = String("multipart/related; boundary=") + boundary;
  req.body = body;
  HttpResponse resp = HttpClient::requestAsync(req).get();
  if (auto err = driveHttpError(resp, "uploadFile"))
    return err;
  return {};
}

}
