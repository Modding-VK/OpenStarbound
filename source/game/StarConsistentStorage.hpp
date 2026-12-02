#pragma once

#include "StarString.hpp"
#include "StarThread.hpp"

namespace Star {

// Extra 8 — common checkpoints: world sync clock drives player flush (anti-dupe).
// WorldServerThread notifies after WorldStorage::sync; UniverseClient consumes and
// savePlayer. Saving indicator is observed by MainInterface (lower-left HUD).
class ConsistentStorage {
public:
  // Called on the world-server thread after a successful periodic world sync.
  static void notifyWorldSynced();

  // Client thread: true once if a world sync requested a player flush.
  static bool consumePendingPlayerFlush();

  static void beginSavingIndicator();
  static void endSavingIndicator();
  static bool savingIndicatorActive();

  // Optional short status for HUD (e.g. "Saving...").
  static String savingIndicatorText();
  static void setSavingIndicatorText(String text);

private:
  static Mutex s_mutex;
  static bool s_pendingPlayerFlush;
  static bool s_savingIndicator;
  static String s_savingText;
};

}
