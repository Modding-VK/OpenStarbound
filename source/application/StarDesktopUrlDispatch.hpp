#pragma once

#include "StarString.hpp"

namespace Star {

using DesktopUrlOpenFn = bool (*)(char const* url);

// Hands the complete URL, including every '&', to the opener.
// Does not log, print, or persist the URL.
bool desktopDispatchOpenUrl(String const& url, DesktopUrlOpenFn opener);

// Opens the URL in the system browser with an API that preserves '&'.
// Windows: ShellExecuteW. Other GUI platforms: SDL_OpenURL.
bool desktopOpenSystemUrl(String const& url);

}
