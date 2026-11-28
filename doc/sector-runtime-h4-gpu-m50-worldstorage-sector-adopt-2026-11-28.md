# H4 GPU milestone-50 — WorldStorage sector adopt (limited, Desktop)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `a47dca45` (AMD multidriver absorbed)  
**H4 tip:** `5bd21c58` · INT absorb `81809c0d`  
**Desktop PASS:** tip `81809c0d` · store `internal/h4-desktop-worldstorage-adopt-2026-11-28.md`  
**Milestone:** **25%** (not claimed)  
**DenseUint32:** refused by adopt kernel allowlist  
**GPU for Desktop:** **RTX** (HDMI APU frágil — não usar AMD nesta corrida)

## Scope (limited)

| Does | Does not |
| --- | --- |
| Opt-in sector **receipt** bound to `WorldStorage` sector coords | Write `ServerTile` / entities / `generateQueue` |
| Terrain/Biome publications only | DenseUint32 |
| `tilesMutated=false` always in this tip | Claim 50% |
| Cloud FakeHost tests | Full BaseTiles semantic mapping |

Semantic gap remains: live sink is uint32 fields ≠ BaseTiles arrays. This tip
records adoption against storage geometry only.

## API

- `WorldGenerationComputeSectorAdopt` + `WorldGenerationComputeSectorAdoptHost`
- `WorldStorageComputeSectorAdoptHost` (Desktop / game)
- Runtime config: `sectorAdoptLimited` (default **false**)
- Probe: `world_generation_sector_adopt_probe <assetSource> <storageDir>`

## Cloud

- Test `SectorAdoptLimitedReceiptWithoutTileMutation` — FakeHost
- Full `WorldGenerationComputeTest.*` on stub build

## Desktop procedure (RTX + Instalaveis) — PASS

Auth ≤ **2026-11-29**. Worker: Desktop-V-Pessoal. Evidência: tip INT
`81809c0d`, SHA256 probe `2F211D84…`, contract `5B6A6583…`.

1. Checkout ≥ `81809c0d` (ou H4 com fixes Desktop absorvidos); CWD
   `M:\StarboundTeste\OpenStarbound\Instalaveis`.
2. Build RelWithDebInfo GL-ON: probe + contract tests.
3. Contract: `--gtest_filter=WorldGenerationComputeTest.SectorAdopt*`
4. Probe — **assetDirectories** scan (`packed.pak` + `opensb.pak`); NÃO passar
   árvore raw como `assetSources` (falha `/preload.config`):

```bat
world_generation_sector_adopt_probe.exe "<assetDirectory>" "<storageDir>" > h4-m50-sector-adopt-run.txt
```

Expect: `PASS: sector adopt limited (receipt only; tiles not mutated)` ·
`tilesMutated=0` · exit 0.

### Fixes absorvidos na H4 (eram locais Desktop)

1. `Sector` cast `(size_t)` — clang `-Wc++11-narrowing` com `(int16_t)`.
2. Probe usa `assetDirectories` em vez de `assetSources` raw.

## Non-claims

- Not WorldStorage tile adoption / generationLevel advance
- Not 50% (review Project + real tile mapping + renderer share still open)
