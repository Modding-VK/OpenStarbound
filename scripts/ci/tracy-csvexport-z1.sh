#!/usr/bin/env bash
# H5 TD-04C: verify .tracy SHA, run tracy-csvexport Z1 filter, emit CSV hashes.
# Artifacts stay out of git (C3). Normal build untouched.
set -euo pipefail

TRACY_BIN="${TRACY_BIN:?TRACY_BIN required}"
CAPTURE="${CAPTURE:?CAPTURE required}"
EXPECT_SHA="${EXPECT_SHA:?EXPECT_SHA required}"
Z1_LITERAL="${Z1_LITERAL:-WG L5 materializeServerTileThenInstallLive}"
OUT_DIR="${OUT_DIR:-$PWD/td04c-csv-out}"

mkdir -p "$OUT_DIR"
test -x "$TRACY_BIN" || test -f "$TRACY_BIN"
test -f "$CAPTURE"

got_sha="$(sha256sum "$CAPTURE" | awk '{print tolower($1)}')"
expect_sha="$(echo "$EXPECT_SHA" | tr 'A-F' 'a-f' | tr -d '[:space:]')"
echo "capture_sha256=$got_sha"
echo "expect_sha256=$expect_sha"
if [[ "$got_sha" != "$expect_sha" ]]; then
  echo "FAIL: capture SHA mismatch (C3)" >&2
  exit 1
fi

agg="$OUT_DIR/agg-Z1.csv"
evt="$OUT_DIR/events-Z1.csv"
"$TRACY_BIN" -f "$Z1_LITERAL" "$CAPTURE" >"$agg"
"$TRACY_BIN" -u -f "$Z1_LITERAL" "$CAPTURE" >"$evt"

agg_sha="$(sha256sum "$agg" | awk '{print $1}')"
evt_sha="$(sha256sum "$evt" | awk '{print $1}')"
# header-aware non-empty data rows
z1_rows="$(awk 'NR>1 && NF{c++} END{print c+0}' "$agg")"

echo "agg_sha256=$agg_sha"
echo "events_sha256=$evt_sha"
echo "Z1_rows=$z1_rows"
echo "z1_literal=$Z1_LITERAL"

if [[ "$z1_rows" -lt 1 ]]; then
  echo "FAIL: Z1_rows < 1" >&2
  exit 1
fi

echo "TD-04C csvexport Z1 PASS"
