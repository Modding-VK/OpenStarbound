# vcpkg overlay ports

Local overlays registered from `source/vcpkg-configuration.json`.

## libmount

- **Upstream:** `microsoft/vcpkg` port at baseline `d015e31e90838a4c9dfa3eed45979bc70d9357fc`
  (`ports/libmount` 2.41.3#1), including `hide-private-symbols.diff`.
- **Delta:** `portfile.cmake` lists `cdn.kernel.org` and `www.kernel.org` before
  `mirrors.edge.kernel.org` for `util-linux-2.41.3.tar.xz` (same SHA512).
- **Why:** On 2026-12-16 CI Linux Tracy, `mirrors.edge` returned HTTP 404 while
  the CDN URLs returned 200 for that object. Binary cache on PR #332 was empty,
  so install had to download.
