#include "StarDesktopService_pc.hpp"

#include "StarDesktopUrlDispatch.hpp"
#include "StarException.hpp"

namespace Star {

void SystemDesktopService::openUrl(String const& url) {
  if (!desktopOpenSystemUrl(url))
    throw StarException("Could not open system browser");
}

}
