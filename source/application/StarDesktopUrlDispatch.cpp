#include "StarDesktopUrlDispatch.hpp"

namespace Star {

bool desktopDispatchOpenUrl(String const& url, DesktopUrlOpenFn opener) {
  if (!opener || url.empty())
    return false;
  // utf8Ptr is the full assembled string; never split on '&'.
  return opener(url.utf8Ptr());
}

}
