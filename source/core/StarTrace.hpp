#pragma once

// Diagnostic zones are absent from normal builds, including their arguments.
// With Tracy ON, ZoneScopedN always names the ScopedZone ___tracy_scoped_zone,
// so multiple STAR_TRACE_ZONE calls in one function would redeclare that
// identifier. ZoneNamedN + __LINE__ keeps nested/sibling zones legal (TD-01 L5
// path; TD-03 Linux diagnostic CI).
#ifdef STAR_ENABLE_TRACY
#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>
#define STAR_TRACE_CONCAT_INNER(a, b) a##b
#define STAR_TRACE_CONCAT(a, b) STAR_TRACE_CONCAT_INNER(a, b)
#define STAR_TRACE_ZONE(name) \
  ZoneNamedN(STAR_TRACE_CONCAT(___star_tracy_zone_, __LINE__), name, true)
#define STAR_TRACE_FRAME(name) FrameMarkNamed(name)
// OT-489: manual begin/end so WT fence waits can sit as siblings of
// "WorldServer entities" (F5 r_entities) instead of nested children.
#define STAR_TRACE_ZONE_BEGIN(ctx, name) TracyCZoneN(ctx, name, true)
#define STAR_TRACE_ZONE_END(ctx) TracyCZoneEnd(ctx)
#else
#define STAR_TRACE_ZONE(name) ((void)0)
#define STAR_TRACE_FRAME(name) ((void)0)
#define STAR_TRACE_ZONE_BEGIN(ctx, name) ((void)0)
#define STAR_TRACE_ZONE_END(ctx) ((void)0)
#endif
