#pragma once

#include "StarFile.hpp"

#ifdef STAR_SYSTEM_FAMILY_UNIX
#include <signal.h>
#include <sys/resource.h>

namespace Star::Test {

// While this exists, no file of the process can grow past a size. Writes fail
// like on a full disk.
class FileSizeLimit {
public:
  explicit FileSizeLimit(rlim_t bytes) {
    auto previous = signal(SIGXFSZ, SIG_IGN);
    if (previous != SIG_ERR) {
      m_oldHandler = previous;
      m_restoreHandler = true;
    }
    if (getrlimit(RLIMIT_FSIZE, &m_oldLimit) != 0)
      return;
    m_restoreLimit = true;
    rlimit limit = m_oldLimit;
    limit.rlim_cur = bytes;
    m_active = setrlimit(RLIMIT_FSIZE, &limit) == 0;
  }
  ~FileSizeLimit() {
    if (m_restoreLimit)
      setrlimit(RLIMIT_FSIZE, &m_oldLimit);
    if (m_restoreHandler)
      signal(SIGXFSZ, m_oldHandler);
  }
  FileSizeLimit(FileSizeLimit const&) = delete;
  FileSizeLimit& operator=(FileSizeLimit const&) = delete;

  bool active() const {
    return m_active;
  }

private:
  void (*m_oldHandler)(int) = SIG_DFL;
  rlimit m_oldLimit{};
  bool m_active = false;
  bool m_restoreLimit = false;
  bool m_restoreHandler = false;
};

}
#endif
