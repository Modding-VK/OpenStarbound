# H5 — TD-03 Linux Tracy diagnostic CI (fora-painel)

**Date:** 2026-11-29  
**Branch tip:** `cursor/h5-td03-linux-tracy-diag-ci-d428`  
**Tip material:** `dad9ca7f`  
**Base INT:** `ab18ff09` (pin TD-02 `10bec7fa`) / `cursor/integration-sector-runtime-7342`  
**Scope:** CMake preset `linux-tracy-ci` + workflow `ci-linux-tracy-diag.yml` (Linux gtest with `STAR_ENABLE_TRACY=ON`).  
**OUT:** Tracy on Normal · `build.yml` / `build-tracy.yml` dispatch · Desktop TD-05 · DenseUint32 · tip-só-docs · reopen 196.

## Delivered

| Piece | Default / behavior |
| --- | --- |
| Preset `linux-tracy-ci` | inherits `linux-release`, separate `build/linux-tracy`, `STAR_ENABLE_TRACY=true` |
| Workflow `ci-linux-tracy-diag.yml` | Ubuntu 22.04 configure/build/test; asserts cache `STAR_ENABLE_TRACY` BOOL ON\|TRUE\|1 |
| `StarWorldGenerationH5Td03LinuxTracyDiagCiNoAssets.hpp` | Cite contract: Normal intact, no Build dispatch, no TD-05 |
| gtest `WorldGenerationH5Td03LinuxTracyDiagCiM25Test` | 5 cases: catalog, cite ready, OUT flags, zero tipPrefix, macro compile |

## Policy

- `linux-release` / `windows-release-ci` remain default Tracy **OFF**.  
- PlatformMatrix Normal `tracyAllowed=false`; Diagnostic distinct.  
- Does **not** reopen painel 196/196.  
- H5 does **not** dispatch Build Actions from this tip.

## Validation

- Cloud Normal CI: unchanged (`ci-integration.yml` / `ci-sector-runtime.yml`).  
- Diagnostic gate: filter / suite includes `WorldGenerationH5Td03*` under Tracy ON.  
- `STAR_TRACE_ZONE` uses `ZoneNamedN`+`__LINE__` so multiple zones in one function
  compile under Tracy ON (avoids `ZoneScopedN` `___tracy_scoped_zone` redeclaration).  
- **Do not** open Desktop TD-05.

## Next

Integrator absorb → CI Integration OK. Tip-final Windows **only** if Integrator judges Windows artifact delta (workflow-only → typically **no** tip-final).
