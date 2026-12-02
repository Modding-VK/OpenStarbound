#pragma once

// Diagnostic zones are absent from normal builds, including their arguments.
// With Tracy ON, ZoneScopedN always names the ScopedZone ___tracy_scoped_zone,
// so multiple STAR_TRACE_ZONE calls in one function would redeclare that
// identifier. ZoneNamedN + __LINE__ keeps nested/sibling zones legal (TD-01 L5
// path; TD-03 Linux diagnostic CI).
#ifdef STAR_ENABLE_TRACY
#include <tracy/Tracy.hpp>
#define STAR_TRACE_CONCAT_INNER(a, b) a##b
#define STAR_TRACE_CONCAT(a, b) STAR_TRACE_CONCAT_INNER(a, b)
#define STAR_TRACE_ZONE(name) \
  ZoneNamedN(STAR_TRACE_CONCAT(___star_tracy_zone_, __LINE__), name, true)
#define STAR_TRACE_FRAME(name) FrameMarkNamed(name)
#else
#define STAR_TRACE_ZONE(name) ((void)0)
#define STAR_TRACE_FRAME(name) ((void)0)
#endif
