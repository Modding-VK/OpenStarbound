#pragma once

namespace Star {

template <typename T>
inline bool wgHasValue(T const& v) {
  return static_cast<bool>(v);
}

template <typename T>
inline bool wgIsNothing(T const& v) {
  return !static_cast<bool>(v);
}

}
