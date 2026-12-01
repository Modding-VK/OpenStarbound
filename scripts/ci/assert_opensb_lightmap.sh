#!/bin/sh -e
# Post-pack assert: opensb.pak must register shared texture lightMap
# (Desktop black-terrain MISS when pak omits textures.lightMap).
# Usage: assert_opensb_lightmap.sh <asset_unpacker> <opensb.pak>

if [ "$#" -ne 2 ]; then
  echo "usage: $0 <asset_unpacker> <opensb.pak>" >&2
  exit 2
fi

UNPACKER=$1
PAK=$2

if [ ! -x "$UNPACKER" ] && [ ! -f "$UNPACKER" ]; then
  echo "::error::assert_opensb_lightmap: unpacker missing: $UNPACKER" >&2
  exit 1
fi
if [ ! -f "$PAK" ]; then
  echo "::error::assert_opensb_lightmap: pak missing: $PAK" >&2
  exit 1
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

"$UNPACKER" "$PAK" "$TMP/out" >/dev/null
CFG="$TMP/out/rendering/opengl.config"
if [ ! -f "$CFG" ]; then
  echo "::error::assert_opensb_lightmap: $PAK missing /rendering/opengl.config" >&2
  exit 1
fi
# STRICT: quoted JSON keys only (no jq). Order: textures → lightMap.
if ! grep -Fq '"textures"' "$CFG"; then
  echo "::error::assert_opensb_lightmap: $PAK /rendering/opengl.config missing textures block" >&2
  exit 1
fi
if ! grep -Fq '"lightMap"' "$CFG"; then
  echo "::error::assert_opensb_lightmap: $PAK /rendering/opengl.config missing textures.lightMap key" >&2
  exit 1
fi

echo "assert_opensb_lightmap: OK ($PAK)"
