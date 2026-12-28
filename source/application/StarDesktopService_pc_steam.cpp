#include "StarDesktopService_pc_steam.hpp"

#include "StarDesktopUrlDispatch.hpp"
#include "StarException.hpp"

namespace Star {

SteamDesktopService::SteamDesktopService(PcPlatformServicesStatePtr) {}

void SteamDesktopService::openUrl(String const& url) {
  // Overlay handoff to the system browser can drop query parameters after '&'.
  // Open the complete URL with the system API instead.
  if (!desktopOpenSystemUrl(url))
    throw StarException("Could not open system browser");
}

}
