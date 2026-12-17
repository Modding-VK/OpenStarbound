#pragma once

#include "StarByteArray.hpp"
#include "StarCloudDriveApi.hpp" // CloudRemoteFolderMeta · CloudRemoteChild
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 P0-2c — Microsoft Graph OneDrive under Files.ReadWrite (AC-7).
// ¬approot / AppFolder primary. Access tokens never logged.
class CloudGraphApi {
public:
  // Ensure a user-visible folder under the OneDrive root (create if missing).
  static Maybe<String> ensureFolder(String const& accessToken, String const& folderName,
      CloudRemoteFolderMeta& outMeta);

  // Upload a small probe file into the folder (driveItem id).
  static Maybe<String> uploadProbe(String const& accessToken, String const& folderItemId,
      String const& fileName, String const& contents);

  static Maybe<String> downloadFile(String const& accessToken, String const& itemId,
      String& outBody);

  // E8-SCI — list direct children of folder item id.
  static Maybe<String> listChildren(String const& accessToken, String const& folderItemId,
      List<CloudRemoteChild>& outChildren);

  static Maybe<String> ensureChildFolder(String const& accessToken, String const& parentItemId,
      String const& folderName, String& outFolderId);

  static Maybe<String> uploadFile(String const& accessToken, String const& folderItemId,
      String const& fileName, ByteArray const& contents);
};

}
