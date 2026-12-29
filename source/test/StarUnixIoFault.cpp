#include "StarUnixIoFault.hpp"

#ifdef STAR_TEST_WRAP_IO

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern "C" {
ssize_t __real_read(int fd, void* buf, size_t count);
ssize_t __real_write(int fd, void const* buf, size_t count);
}

namespace {

enum Fault {
  None,
  InterruptReads,
  InterruptWrites,
  ShortReads,
  ShortWrites
};

// libc calls can reach these wraps before C++ constructors run. Keep the
// state as plain data so an early open or read cannot touch an unbuilt mutex.
pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;
volatile int g_armed = 0;
Fault g_fault = None;
unsigned g_interruptsLeft = 0;
unsigned g_injected = 0;
char g_path[PATH_MAX];
char g_real[PATH_MAX];

void copyPath(char* dest, char const* source) {
  if (!source) {
    dest[0] = '\0';
    return;
  }
  strncpy(dest, source, PATH_MAX - 1);
  dest[PATH_MAX - 1] = '\0';
}

void arm(Star::String const& path, Fault fault, unsigned interrupts) {
  pthread_mutex_lock(&g_mutex);
  copyPath(g_path, path.utf8Ptr());
  g_real[0] = '\0';
  if (g_path[0] && !realpath(g_path, g_real))
    g_real[0] = '\0';
  g_fault = fault;
  g_interruptsLeft = interrupts;
  g_injected = 0;
  g_armed = 1;
  pthread_mutex_unlock(&g_mutex);
}

bool fdMatches(int fd) {
  char proc[64];
  int written = snprintf(proc, sizeof(proc), "/proc/self/fd/%d", fd);
  if (written <= 0 || (size_t)written >= sizeof(proc))
    return false;

  char target[PATH_MAX];
  ssize_t got = readlink(proc, target, PATH_MAX - 1);
  if (got < 0)
    return false;
  target[got] = '\0';

  char const deleted[] = " (deleted)";
  size_t deletedLength = sizeof(deleted) - 1;
  size_t length = (size_t)got;
  if (length > deletedLength && memcmp(target + length - deletedLength, deleted, deletedLength) == 0)
    target[length - deletedLength] = '\0';

  if (g_real[0] && strcmp(target, g_real) == 0)
    return true;
  return g_path[0] && strcmp(target, g_path) == 0;
}

}

namespace Star {
namespace Test {

bool UnixIoFault::available() {
  return true;
}

void UnixIoFault::interruptReads(String const& path, unsigned times) {
  arm(path, InterruptReads, times);
}

void UnixIoFault::interruptWrites(String const& path, unsigned times) {
  arm(path, InterruptWrites, times);
}

void UnixIoFault::shortenReads(String const& path) {
  arm(path, ShortReads, 0);
}

void UnixIoFault::shortenWrites(String const& path) {
  arm(path, ShortWrites, 0);
}

unsigned UnixIoFault::injected() {
  pthread_mutex_lock(&g_mutex);
  unsigned injected = g_injected;
  pthread_mutex_unlock(&g_mutex);
  return injected;
}

void UnixIoFault::clear() {
  pthread_mutex_lock(&g_mutex);
  g_armed = 0;
  g_path[0] = '\0';
  g_real[0] = '\0';
  g_fault = None;
  g_interruptsLeft = 0;
  pthread_mutex_unlock(&g_mutex);
}

}
}

extern "C" ssize_t __wrap_read(int fd, void* buf, size_t count) {
  bool interrupt = false;
  bool shorten = false;
  if (g_armed) {
    pthread_mutex_lock(&g_mutex);
    if (g_armed && fdMatches(fd)) {
      if (g_fault == InterruptReads && g_interruptsLeft > 0) {
        --g_interruptsLeft;
        ++g_injected;
        interrupt = true;
      } else if (g_fault == ShortReads && count > 1) {
        ++g_injected;
        shorten = true;
      }
    }
    pthread_mutex_unlock(&g_mutex);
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
  if (g_armed) {
    pthread_mutex_lock(&g_mutex);
    if (g_armed && fdMatches(fd)) {
      if (g_fault == InterruptWrites && g_interruptsLeft > 0) {
        --g_interruptsLeft;
        ++g_injected;
        interrupt = true;
      } else if (g_fault == ShortWrites && count > 1) {
        ++g_injected;
        shorten = true;
      }
    }
    pthread_mutex_unlock(&g_mutex);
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
