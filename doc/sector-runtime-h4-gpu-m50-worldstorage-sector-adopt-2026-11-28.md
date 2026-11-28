# H4 GPU milestone-50 — WorldStorage sector adopt (limited, Desktop)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `a47dca45` (AMD multidriver absorbed)  
**H4 tip:** `5bd21c58`  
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

## Desktop procedure (RTX + Instalaveis)

Auth até **2026-11-29**. Worker: Desktop-V-Pessoal. Tip H4 desta entrega (após
push) ou INT após absorb.

1. Checkout tip H4 com este código; CWD preferencial
   `M:\StarboundTeste\OpenStarbound\Instalaveis` (`sbinit.config` → assets Steam).
2. Build RelWithDebInfo: `world_generation_sector_adopt_probe` +
   `world_generation_contract_tests`.
3. Contract: `--gtest_filter=WorldGenerationComputeTest.SectorAdopt*`
4. Probe (paths from sbinit — assets packed/unpacked + writable storage):

```bat
world_generation_sector_adopt_probe.exe "<assetSource>" "<storageDir>" > h4-m50-sector-adopt-run.txt
```

Expect: `PASS: sector adopt limited (receipt only; tiles not mutated)`  
`tilesMutated=0` · exit 0 · SHA256 privacy-safe no store.

5. Relatório store:
   `internal/h4-desktop-worldstorage-sector-adopt-2026-11-28.md`

## Non-claims

- Not WorldStorage tile adoption / generationLevel advance
- Not 50% (review Project + real tile mapping + renderer share still open)
