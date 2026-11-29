# R2 residual §2 m25 — FakePeer PersistedConfig peer-sync (G2)

Data: 29/11/2026 UTC. Branch `cursor/r2-persist-peer-sync-0a11`

[Progressão](sector-runtime/progress.md) · residual §2 (painel 196/196 intacto) ·
[m50 remount](sector-runtime-r2-persist-config-m50-2026-11-29.md)

## Critérios (C1–C4)

| ID | Critério |
| --- | --- |
| C1 | Envelope FakePeer com `isConfigSync` + `Maybe<ByteArray> configPayload` |
| C2 | Peer A `serialize` → `publishPersistedConfigToPeer` → Peer B drain/`loadSerialized`; `held()` equivalente |
| C3 | Partition dropa envelopes de config; heal **não** inventa snapshot |
| C4 | Flags cloud-safe inalteradas (`exposesOsSockets=false`, `WritesWorldStorage=false`, …) |

Filtro: `WorldRegionOpsM100Test.M25_*`  

Validação cloud: `g++ -std=c++17 -fsyntax-only` TUs OK.
