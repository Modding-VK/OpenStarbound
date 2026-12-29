#include "StarStateFile.hpp"
#include "StarDataStreamDevices.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"
#include "StarRoot.hpp"
#include "StarThread.hpp"
#include "StarTime.hpp"
#include "StarVersioningDatabase.hpp"

namespace Star {

namespace {

  unsigned const ReadAttempts = 3;
  unsigned const RetryMilliseconds = 250;

  VersionedJson parseVersionedJson(ByteArray bytes) {
    DataStreamBuffer ds(std::move(bytes));
    if (ds.readBytes(VersionedJson::MagicStringSize) != ByteArray(VersionedJson::Magic, VersionedJson::MagicStringSize))
      throw IOException(strf("Wrong magic bytes at start of versioned json file, expected '{}'", VersionedJson::Magic));
    auto versionedJson = ds.read<VersionedJson>();
    VersionedJson::readSubVersioning(ds, versionedJson);
    return versionedJson;
  }

}

StateFileException::StateFileException(String message)
  : StarException("StateFileException", message.utf8()), m_message(std::move(message)) {}

String const& StateFileException::message() const {
  return m_message;
}

StateFileStatus readStateFile(String const& file, String const& identifier, function<void(Json const&)> load) {
  if (!File::isFile(file))
    return StateFileStatus::Missing;

  // Reading everything first tells the two cases apart, because damaged content
  // is reported with the same exceptions as a file that cannot be read.
  ByteArray bytes;
  try {
    bytes = File::readFile(file);
  } catch (std::exception const& e) {
    Logger::error("Could not read {} : {}", file, outputException(e, false));
    return StateFileStatus::Inaccessible;
  }

  try {
    load(Root::singleton().versioningDatabase()->loadVersionedJson(parseVersionedJson(std::move(bytes)), identifier));
    return StateFileStatus::Loaded;
  } catch (std::exception const& e) {
    Logger::error("Could not load the content of {} : {}", file, outputException(e, false));
    return StateFileStatus::Damaged;
  }
}

StateFileStatus loadStateFile(String const& file, String const& identifier, function<void(Json const&)> load) {
  StateFileStatus status = StateFileStatus::Missing;
  for (unsigned attempt = 1; attempt <= ReadAttempts; ++attempt) {
    if (attempt > 1)
      Thread::sleep(RetryMilliseconds);
    status = readStateFile(file, identifier, load);
    if (status == StateFileStatus::Missing || status == StateFileStatus::Loaded)
      return status;
  }

  if (status == StateFileStatus::Inaccessible)
    throw StateFileException(inaccessibleStateFileMessage(file));

  String keptAs = strf("{}.{}.fail", file, Time::millisecondsSinceEpoch());
  try {
    File::rename(file, keptAs);
  } catch (std::exception const& e) {
    Logger::error("Could not rename damaged file {} : {}", file, outputException(e, false));
    throw StateFileException(strf("The file {} is damaged and could not be set aside. Close any program that may be using it and try again.", File::baseName(file)));
  }
  Logger::error("Damaged file {} was kept as {}", file, keptAs);
  return StateFileStatus::Damaged;
}

String inaccessibleStateFileMessage(String const& file) {
  return strf("The file {} could not be opened. Nothing in it was lost. Close any program that may be using it and try again.", File::baseName(file));
}

}
