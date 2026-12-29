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
    m_oldHandler = signal(SIGXFSZ, SIG_IGN);
    getrlimit(RLIMIT_FSIZE, &m_oldLimit);
    rlimit limit = m_oldLimit;
    limit.rlim_cur = bytes;
    m_active = setrlimit(RLIMIT_FSIZE, &limit) == 0;
  }
  ~FileSizeLimit() {
    setrlimit(RLIMIT_FSIZE, &m_oldLimit);
    signal(SIGXFSZ, m_oldHandler);
  }
  FileSizeLimit(FileSizeLimit const&) = delete;
  FileSizeLimit& operator=(FileSizeLimit const&) = delete;

  bool active() const {
    return m_active;
  }

private:
  void (*m_oldHandler)(int);
  rlimit m_oldLimit;
  bool m_active;
};

}
#endif
