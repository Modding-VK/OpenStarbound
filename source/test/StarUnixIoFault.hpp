#pragma once

#include "StarString.hpp"

namespace Star {
namespace Test {

// Interposes Unix read and write in a Linux test binary. While a fault is
// armed, operations on that path can return EINTR or fewer bytes than asked,
// without the file having ended. Other files are left alone. The wraps stay
// usable before C++ constructors run.
class UnixIoFault {
public:
#ifdef STAR_TEST_WRAP_IO
  static bool available();
  // The next reads of this file return EINTR, then succeed.
  static void interruptReads(String const& path, unsigned times);
  // The next writes of this file return EINTR, then succeed.
  static void interruptWrites(String const& path, unsigned times);
  // Every read of this file returns one byte while more was asked.
  static void shortenReads(String const& path);
  // Every write of this file writes one byte while more was asked.
  static void shortenWrites(String const& path);
  static unsigned injected();
  static void clear();
#else
  static bool available() {
    return false;
  }
  static void interruptReads(String const&, unsigned) {}
  static void interruptWrites(String const&, unsigned) {}
  static void shortenReads(String const&) {}
  static void shortenWrites(String const&) {}
  static unsigned injected() {
    return 0;
  }
  static void clear() {}
#endif

  UnixIoFault(UnixIoFault const&) = delete;
  UnixIoFault& operator=(UnixIoFault const&) = delete;

private:
  UnixIoFault() = default;
};

}
}
