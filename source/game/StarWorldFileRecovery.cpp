#include "StarWorldFileRecovery.hpp"
#include "StarBuffer.hpp"
#include "StarFile.hpp"
#include "StarLexicalCast.hpp"
#include "StarLogging.hpp"
#include "StarThread.hpp"
#include "StarTime.hpp"

namespace Star {

namespace {

  unsigned const OpenAttempts = 2;
  unsigned const ReadAttempts = 3;
  unsigned const RetryMilliseconds = 250;

  String const CopySuffix = ".fail";

  struct FailedCopy {
    int64_t time;
    String name;
  };

  List<FailedCopy> listCopies(String const& file) {
    List<FailedCopy> copies;
    String prefix = File::baseName(file) + ".";
    for (auto const& entry : File::dirList(File::dirName(file))) {
      String const& name = entry.first;
      if (entry.second || !name.beginsWith(prefix) || !name.endsWith(CopySuffix)
          || name.size() <= prefix.size() + CopySuffix.size())
        continue;
      String digits = name.substr(prefix.size(), name.size() - prefix.size() - CopySuffix.size());
      if (digits.utf8().find_first_not_of("0123456789") != NPos)
        continue;
      if (auto time = maybeLexicalCast<int64_t>(digits))
        copies.append({*time, name});
    }
    copies.sort([](FailedCopy const& a, FailedCopy const& b) { return a.time < b.time; });
    return copies;
  }

  String copyPath(String const& file, String const& name) {
    return File::relativeTo(File::dirName(file), name);
  }

  // Always later than every existing copy, even if the clock went back.
  String nextCopyName(String const& file, List<FailedCopy> const& copies) {
    int64_t time = Time::millisecondsSinceEpoch();
    if (!copies.empty())
      time = max(time, copies.last().time + 1);
    return strf("{}.{}{}", File::baseName(file), time, CopySuffix);
  }

  // The new copy is already safe here, so an error is only reported.
  void removeExcessCopies(String const& file) {
    try {
      auto copies = listCopies(file);
      while (copies.size() > MaxFailedWorldCopies) {
        size_t smallest = 1;
        StreamOffset smallestSize = File::fileSize(copyPath(file, copies[1].name));
        for (size_t i = 2; i + 1 < copies.size(); ++i) {
          auto size = File::fileSize(copyPath(file, copies[i].name));
          if (size < smallestSize) {
            smallest = i;
            smallestSize = size;
          }
        }
        Logger::info("Removing old world copy {}", copies[smallest].name);
        File::remove(copyPath(file, copies[smallest].name));
        copies.eraseAt(smallest);
      }
    } catch (std::exception const& e) {
      Logger::error("Could not remove old copies of {} : {}", file, outputException(e, false));
    }
  }

  bool holdsChunks(String const& path, WorldChunks const& chunks) {
    try {
      return WorldStorage::getWorldChunksFromFile(path) == chunks;
    } catch (std::exception const&) {
      return false;
    }
  }

  bool isEmptyFile(String const& file) {
    try {
      return File::fileSize(file) == 0;
    } catch (std::exception const&) {
      return false;
    }
  }

}

StringList failedWorldCopies(String const& file) {
  StringList names;
  for (auto const& copy : listCopies(file))
    names.append(copy.name);
  return names;
}

String keepFailedWorldChunks(String const& file, WorldChunks const& chunks) {
  // Only a complete copy may have the final name.
  auto temporary = file + CopySuffix + ".new";
  String name;
  try {
    auto copies = listCopies(file);
    for (auto const& copy : copies) {
      if (holdsChunks(copyPath(file, copy.name), chunks))
        return copy.name;
    }

    name = nextCopyName(file, copies);
    // Built in memory: a database on a full disk throws from its destructor.
    auto bytes = WorldStorage::worldChunksToBytes(chunks);
    {
      auto output = File::open(temporary, IOMode::Write | IOMode::Truncate);
      output->writeFull(bytes.ptr(), bytes.size());
      output->sync();
    }
    if (File::readFile(temporary) != bytes)
      throw IOException("the copy does not match what was written");
    File::rename(temporary, copyPath(file, name));
  } catch (std::exception const& e) {
    try {
      if (File::exists(temporary))
        File::remove(temporary);
    } catch (std::exception const&) {
    }
    throw WorldStorageException(strf("Could not keep a copy of world {}", file), e);
  }

  removeExcessCopies(file);
  return name;
}

Maybe<String> openWorldOrKeepChunks(String const& file, WorldChunks const& chunks, function<void()> open) {
  for (unsigned attempt = 1; attempt <= OpenAttempts; ++attempt) {
    try {
      open();
      return {};
    } catch (std::exception const& e) {
      Logger::error("Could not open world {}, attempt {} of {} : {}", File::baseName(file), attempt, OpenAttempts, outputException(e, false));
    }
    if (attempt < OpenAttempts)
      Thread::sleep(RetryMilliseconds);
  }
  return keepFailedWorldChunks(file, chunks);
}

WorldFileContents loadWorldFileOrKeep(String const& file) {
  for (unsigned attempt = 1; attempt <= ReadAttempts; ++attempt) {
    if (!File::exists(file))
      return {};
    try {
      return {WorldStorage::getWorldChunksFromFile(file), {}};
    } catch (std::exception const& e) {
      Logger::error("Could not read world file {}, attempt {} of {} : {}", file, attempt, ReadAttempts, outputException(e, false));
    }
    if (attempt < ReadAttempts)
      Thread::sleep(RetryMilliseconds);
  }

  // Nothing to keep, and it must not take the place of the oldest copy.
  if (isEmptyFile(file))
    return {};

  try {
    auto name = nextCopyName(file, listCopies(file));
    File::rename(file, copyPath(file, name));
    Logger::error("World file {} could not be read and was kept as {}", file, name);
    removeExcessCopies(file);
    return {{}, name};
  } catch (std::exception const& e) {
    throw WorldStorageException(strf("World file {} can be neither read nor renamed", file), e);
  }
}

}
