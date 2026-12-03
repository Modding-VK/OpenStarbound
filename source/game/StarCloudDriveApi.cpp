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

}
