#pragma once

#include "StarConfig.hpp"
#include "StarString.hpp"
#include "StarDesktopService.hpp"

namespace Star {

STAR_CLASS(SystemDesktopService);

class SystemDesktopService final : public DesktopService {
public:
  void openUrl(String const& url) override;
};

}
