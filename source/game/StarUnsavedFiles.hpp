#pragma once

#include "StarByteArray.hpp"
#include "StarMap.hpp"
#include "StarString.hpp"

namespace Star {

// Files that wait to be written. One that cannot be written, usually because
// the disk is full, stays here with its content until a later try works.
class UnsavedFiles {
public:
  void add(String const& file, ByteArray content);
  // For files that are deleted, so that a later try does not create them again.
  void forget(String const& file);

  // Tries every file, also those of earlier failures. Logs what fails and does
  // not throw, because the callers go on without the file.
  void save();

  bool contains(String const& file) const;

private:
  StringMap<ByteArray> m_files;
};

}
