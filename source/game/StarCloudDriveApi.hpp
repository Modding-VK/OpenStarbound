#pragma once

#include "StarByteArray.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 P0-2c — Google Drive v3 under drive.file (AC-7). ¬AppFolder / drive.appdata.
// Access tokens are never logged. Folder metadata returned is non-secret only.
struct CloudRemoteFolderMeta {
  String folderId;
  String webUrl;
  String name;
};

// E8-SCI — non-secret child listing for conflict/integrity download.
struct CloudRemoteChild {
  String id;
  String name;
  bool isFolder = false;
};

class CloudDriveApi {
public:
  // Ensure a user-visible folder named `folderName` exists (create if missing).
  // Returns none on success and fills meta; error string on failure (incl. scope).
  static Maybe<String> ensureFolder(String const& accessToken, String const& folderName,
      CloudRemoteFolderMeta& outMeta);

  // Write a tiny probe object under folderId (visible in Drive UI). Returns none on success.
  static Maybe<String> uploadProbe(String const& accessToken, String const& folderId,
      String const& fileName, String const& contents);

  // Download by file id (alt=media). Fills outBody; never logs token.
  static Maybe<String> downloadFile(String const& accessToken, String const& fileId,
      String& outBody);

  // E8-SCI — list direct children of folderId (drive.file).
  static Maybe<String> listChildren(String const& accessToken, String const& folderId,
      List<CloudRemoteChild>& outChildren);

  // E8-SCI — ensure named child folder under parentFolderId.
  static Maybe<String> ensureChildFolder(String const& accessToken, String const& parentFolderId,
      String const& folderName, String& outFolderId);

  // E8-SCI — upload/replace file bytes under folderId (multipart).
  static Maybe<String> uploadFile(String const& accessToken, String const& folderId,
      String const& fileName, ByteArray const& contents);
};

}
