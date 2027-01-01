#pragma once

#include "StarString.hpp"

#ifdef STAR_SYSTEM_WINDOWS
#include "StarString_windows.hpp"
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace Star::Test {

// The file can be renamed or deleted, but nobody else can open it. An antivirus
// or a backup program does this for a short time.
class LockedFile {
public:
#ifdef STAR_SYSTEM_WINDOWS
  explicit LockedFile(String const& file)
    : m_handle(CreateFileW(stringToUtf16(file).get(), GENERIC_READ, FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL)) {}
  ~LockedFile() {
    if (m_handle != INVALID_HANDLE_VALUE)
      CloseHandle(m_handle);
  }
  LockedFile(LockedFile const&) = delete;
  LockedFile& operator=(LockedFile const&) = delete;
  bool active() const {
    return m_handle != INVALID_HANDLE_VALUE;
  }

private:
  HANDLE m_handle = INVALID_HANDLE_VALUE;
#else
  explicit LockedFile(String const& file) : m_file(file) {
    ::chmod(m_file.utf8Ptr(), 0);
  }
  ~LockedFile() {
    ::chmod(m_file.utf8Ptr(), 0600);
  }
  LockedFile(LockedFile const&) = delete;
  LockedFile& operator=(LockedFile const&) = delete;
  // The administrator can always open it.
  bool active() const {
    return ::access(m_file.utf8Ptr(), R_OK) != 0;
  }

private:
  String m_file;
#endif
};

}
