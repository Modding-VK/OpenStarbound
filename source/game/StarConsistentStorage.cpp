#include "StarConsistentStorage.hpp"

namespace Star {

Mutex ConsistentStorage::s_mutex;
bool ConsistentStorage::s_pendingPlayerFlush = false;
bool ConsistentStorage::s_savingIndicator = false;
String ConsistentStorage::s_savingText = "Saving...";

void ConsistentStorage::notifyWorldSynced() {
  MutexLocker locker(s_mutex);
  s_pendingPlayerFlush = true;
}

bool ConsistentStorage::consumePendingPlayerFlush() {
  MutexLocker locker(s_mutex);
  if (!s_pendingPlayerFlush)
    return false;
  s_pendingPlayerFlush = false;
  return true;
}

void ConsistentStorage::beginSavingIndicator() {
  MutexLocker locker(s_mutex);
  s_savingIndicator = true;
}

void ConsistentStorage::endSavingIndicator() {
  MutexLocker locker(s_mutex);
  s_savingIndicator = false;
}

bool ConsistentStorage::savingIndicatorActive() {
  MutexLocker locker(s_mutex);
  return s_savingIndicator;
}

String ConsistentStorage::savingIndicatorText() {
  MutexLocker locker(s_mutex);
  return s_savingText;
}

void ConsistentStorage::setSavingIndicatorText(String text) {
  MutexLocker locker(s_mutex);
  s_savingText = std::move(text);
}

}
