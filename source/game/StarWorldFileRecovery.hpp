#pragma once

#include "StarWorldStorage.hpp"

namespace Star {

// Keeps ships and custom worlds that could not be opened. A world that replaces
// one of them also removes its entries, so the old one has to be kept first.
//
// Copies are named '<file>.<milliseconds since epoch>.fail', next to the file.
// Each file has at most MaxFailedWorldCopies. The oldest copy and the newest
// one are never removed. Of the others, the smallest is removed first, because
// a world that was just rebuilt is smaller than one that has been played.
size_t const MaxFailedWorldCopies = 5;

// Names of the copies kept for this file, oldest first.
StringList failedWorldCopies(String const& file);

// Writes the chunks to a new copy and returns its name. If an equal copy exists
// already, returns that one. Throws if the copy could not be written.
String keepFailedWorldChunks(String const& file, WorldChunks const& chunks);

// Calls open, and calls it again if it fails. If it fails twice, keeps the
// chunks and returns the name of the copy. Throws if they could not be kept, and
// then the caller must not replace the world.
Maybe<String> openWorldOrKeepChunks(String const& file, WorldChunks const& chunks, function<void()> open);

struct WorldFileContents {
  WorldChunks chunks;
  // Set if the file could not be read and was renamed.
  Maybe<String> keptAs;
};

// Reads a world file that may not exist. Another program may have the file
// locked, so tries again before renaming it. Throws if the file can be neither
// read nor renamed, and then the caller must not write to it.
WorldFileContents loadWorldFileOrKeep(String const& file);

}
