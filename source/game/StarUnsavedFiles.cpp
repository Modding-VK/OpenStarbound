#include "StarUnsavedFiles.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"

namespace Star {

void UnsavedFiles::add(String const& file, ByteArray content) {
  m_files[file] = std::move(content);
}

void UnsavedFiles::forget(String const& file) {
  m_files.remove(file);
}

void UnsavedFiles::save() {
  for (auto const& file : m_files.keys()) {
    try {
      File::overwriteFileWithRename(m_files.get(file), file);
      m_files.remove(file);
      Logger::debug("Saved {}", File::baseName(file));
    } catch (std::exception const& e) {
      Logger::error("Could not save {}, keeping it for the next save: {}", File::baseName(file), outputException(e, false));
    }
  }
}

bool UnsavedFiles::contains(String const& file) const {
  return m_files.contains(file);
}

}
