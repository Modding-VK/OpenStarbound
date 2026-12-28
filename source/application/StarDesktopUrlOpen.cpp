#include "StarDesktopUrlDispatch.hpp"

#ifdef STAR_SYSTEM_WINDOWS
#include "StarString_windows.hpp"
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#else
#include "SDL3/SDL.h"
#endif

namespace Star {

bool desktopOpenSystemUrl(String const& url) {
  return desktopDispatchOpenUrl(url, [](char const* openUrl) -> bool {
#ifdef STAR_SYSTEM_WINDOWS
    auto wide = stringToUtf16(String(openUrl));
    HINSTANCE rc = ShellExecuteW(nullptr, L"open", wide.get(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(rc) > 32;
#else
    return SDL_OpenURL(openUrl);
#endif
  });
}

}
