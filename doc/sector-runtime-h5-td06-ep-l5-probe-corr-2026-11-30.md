# H5 — TD-06 ExplorationProfile opt-in on L5 probe (EP ↔ Tracy same-session)

**Date:** 2026-11-30  
**Branch tip:** `cursor/h5-td06-ep-l5-probe-96527c21-d428`  
**Base INT:** `96527c21` (`cursor/integration-sector-runtime-7342`)  
**Scope:** Opt-in `--write-exploration-profile` on
`world_generation_l5_ws_live_install_probe` so Desktop can produce
ExplorationProfile JSONL in the **same CLI session** as Tracy Z1 capture —
zero mouse · Programs untouched · DenseUint32 off.

## Why

Desktop TD-06 D3 inventory @ WORLD `2986e4ec`: EP JSONL **MISS** · DM fixture
**MISS** · only tracy+CSV Z1. The L5 probe never called
`ExplorationProfile::create`. Enter-world / Options Diagnostics need mouse.
This tip is the robust mouse-free D3 path.

## Delivered

| Piece | Behavior |
| --- | --- |
| Flag `--write-exploration-profile` | **Default off** — H4/WA probe semantics unchanged |
| Root `explorationProfiling` | `enabled` + `writeReportsToFiles` when flag set |
| `ExplorationProfile::create("server","l5-ws-probe")` | Attached via `WorldStorage::setExplorationProfile` |
| `ExplorationProfile::Scope` | Around `materializeServerTileThenInstallLive` |
| `report(true)` | Final write at outer boundary; stdout `ep_jsonl_count` |
| Greppable stdout | `ep_enabled=1` · `ep_report_dir=…` · `ep_correlation_not_sole_proof=1` · `ep_jsonl_count=N` |
| JSONL path | `{storageDir}/logs/exploration/**/*.jsonl` |

## Policy / OUT

- Correlation **≠** sole-proof VAL/L5 / DeliveryMetrics.
- Tracy zone lit Z1 unchanged (`WG L5 materializeServerTileThenInstallLive`).
- DenseUint32 remains refused (`--refuse-dense` path intact; install path never enables DenseUint32).
- No Tracy-in-Normal · no tip-final/Build dispatch by H5 · no UI/Options.
- No commit of `.tracy` / CSV / JSONL into git (C3 out-of-git).
- NoAssets correlator digest (TD-02-style) deferred to a follow-up tip if needed.

## Compatibility

| Mode | Expectation |
| --- | --- |
| Without flag | Bit-compatible with prior L5-WS Desktop/WA samples |
| With flag + install path | PASS L5-WS-B **and** `ep_jsonl_count>=1` |
| With flag + refuse-* | Still exercises refuse paths; final EP report still attempted |

## Desktop evidence (post tip-final Tracy bins, Integrator — not H5)

```text
tracy-capture CLI + probe … --create-backup --write-exploration-profile
→ .tracy + CSV Z1 (Z1_rows>=1) + EP JSONL sha + align sessionStart
→ manifesto store out-of-git
```

## Next

Integrator absorb → tip-final Tracy when Desktop bins need refresh → Desktop
ORDER TD-06-D3-PRODUCE → ACEITA TD-06 under D0–D5 (Project).
