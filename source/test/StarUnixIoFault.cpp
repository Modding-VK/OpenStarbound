#include "StarUnixIoFault.hpp"

#ifdef STAR_TEST_WRAP_IO

#include <errno.h>
#include <fcntl.h>
#include <mutex>
#include <stdarg.h>
#include <string>
#include <sys/types.h>
#include <unistd.h>
#include <unordered_map>

extern "C" {
ssize_t __real_read(int fd, void* buf, size_t count);
ssize_t __real_write(int fd, void const* buf, size_t count);
int __real_open(char const* path, int flags, ...);
int __real_open64(char const* path, int flags, ...);
int __real_close(int fd);
}

namespace {

enum class Fault {
  None,
  InterruptReads,
  InterruptWrites,
  ShortReads,
  ShortWrites
};

std::mutex g_mutex;
std::string g_path;
Fault g_fault = Fault::None;
unsigned g_interruptsLeft = 0;
unsigned g_injected = 0;
std::unordered_map<int, std::string> g_openPaths;

bool pathMatches(std::string const& opened) {
  return !g_path.empty() && opened == g_path;
}

void remember(int fd, char const* path) {
  if (fd < 0 || !path)
    return;
  std::lock_guard<std::mutex> lock(g_mutex);
  g_openPaths[fd] = path;
}

bool fdMatches(int fd) {
  auto it = g_openPaths.find(fd);
  return it != g_openPaths.end() && pathMatches(it->second);
}

int openWithMode(int (*openFn)(char const*, int, ...), char const* path, int flags, va_list args) {
  int fd;
  if (flags & O_CREAT) {
    mode_t mode = va_arg(args, mode_t);
    fd = openFn(path, flags, mode);
  } else {
    fd = openFn(path, flags);
  }
  remember(fd, path);
  return fd;
}

}

namespace Star {
namespace Test {

bool UnixIoFault::available() {
  return true;
}

void UnixIoFault::interruptReads(String const& path, unsigned times) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_path = path.utf8();
  g_fault = Fault::InterruptReads;
  g_interruptsLeft = times;
  g_injected = 0;
}

void UnixIoFault::interruptWrites(String const& path, unsigned times) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_path = path.utf8();
  g_fault = Fault::InterruptWrites;
  g_interruptsLeft = times;
  g_injected = 0;
}

void UnixIoFault::shortenReads(String const& path) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_path = path.utf8();
  g_fault = Fault::ShortReads;
  g_interruptsLeft = 0;
  g_injected = 0;
}

void UnixIoFault::shortenWrites(String const& path) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_path = path.utf8();
  g_fault = Fault::ShortWrites;
  g_interruptsLeft = 0;
  g_injected = 0;
}

unsigned UnixIoFault::injected() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_injected;
}

void UnixIoFault::clear() {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_path.clear();
  g_fault = Fault::None;
  g_interruptsLeft = 0;
}

}
}

extern "C" int __wrap_open(char const* path, int flags, ...) {
  va_list args;
  va_start(args, flags);
  int fd = openWithMode(__real_open, path, flags, args);
  va_end(args);
  return fd;
}

extern "C" int __wrap_open64(char const* path, int flags, ...) {
  va_list args;
  va_start(args, flags);
  int fd = openWithMode(__real_open64, path, flags, args);
  va_end(args);
  return fd;
}

extern "C" int __wrap_close(int fd) {
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_openPaths.erase(fd);
  }
  return __real_close(fd);
}

extern "C" ssize_t __wrap_read(int fd, void* buf, size_t count) {
  bool interrupt = false;
  bool shorten = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (fdMatches(fd)) {
      if (g_fault == Fault::InterruptReads && g_interruptsLeft > 0) {
        --g_interruptsLeft;
        ++g_injected;
        interrupt = true;
      } else if (g_fault == Fault::ShortReads && count > 1) {
        ++g_injected;
        shorten = true;
      }
    }
  }
  if (interrupt) {
    errno = EINTR;
    return -1;
  }
  if (shorten)
    return __real_read(fd, buf, 1);
  return __real_read(fd, buf, count);
}

extern "C" ssize_t __wrap_write(int fd, void const* buf, size_t count) {
  bool interrupt = false;
  bool shorten = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (fdMatches(fd)) {
      if (g_fault == Fault::InterruptWrites && g_interruptsLeft > 0) {
        --g_interruptsLeft;
        ++g_injected;
        interrupt = true;
      } else if (g_fault == Fault::ShortWrites && count > 1) {
        ++g_injected;
        shorten = true;
      }
    }
  }
  if (interrupt) {
    errno = EINTR;
    return -1;
  }
  if (shorten)
    return __real_write(fd, buf, 1);
  return __real_write(fd, buf, count);
}

#endif
