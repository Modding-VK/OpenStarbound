#pragma once

#include "StarJson.hpp"

namespace Star {

// Small files that the server and the client read and rewrite as a whole, such
// as universe.dat. All of them hold one versioned json.

// A state file could not be used and is still where it was. The caller must not
// write to it.
class StateFileException : public StarException {
public:
  explicit StateFileException(String message);

  // Text for the player, without the exception type. Names the file, but not
  // the directory.
  String const& message() const;

private:
  String m_message;
};

enum class StateFileStatus {
  Missing,
  Loaded,
  // The file can be read, but not used.
  Damaged,
  // The file could not be opened or read, so nothing is known about its content.
  Inaccessible
};

// Tries once, does not wait and leaves the file as it is. The load function
// receives the current version of the content. The file is damaged if it throws.
StateFileStatus readStateFile(String const& file, String const& identifier, function<void(Json const&)> load);

// Tries up to three times, with a short wait, so no server lock may be held. The
// load function may be called more than once. A damaged file is renamed to
// '<file>.<milliseconds since epoch>.fail'.
//
// Never returns Inaccessible. Throws StateFileException if the file still cannot
// be read, or if it is damaged and cannot be renamed.
StateFileStatus loadStateFile(String const& file, String const& identifier, function<void(Json const&)> load);

// The player can fix this, so it must be possible to understand it.
String inaccessibleStateFileMessage(String const& file);

}
