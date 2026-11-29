# R2 residual §2 m25 — FakePeer transport N=3 (G3 fatia)

Data: 29/11/2026 UTC. Branch `cursor/r2-fakepeer-n3-0a11`

[Progressão](sector-runtime/progress.md) · residual §2 ·
[peer-sync G2](sector-runtime-r2-persist-peer-sync-m25-2026-11-29.md)

## Critérios (C1–C4)

| ID | Critério |
| --- | --- |
| C1 | `connectPeers(List)` ≥2; `connect(a,b)` delega; `peerCount`/`hasPeer` |
| C2 | N=3: A→B / A→C cross-op + B→C config sync in-process |
| C3 | Partition dropa; `toPeer` desconhecido → fail (não inventa) |
| C4 | Sem sockets; duplex `WorldRegionOpsM100` 2-peer regressão OK |

Filtro: `WorldRegionOpsM100Test.G3_M25_*`  

Fora: pack OpsM100 N-ário, partition por aresta, sockets/Desktop.

Validação cloud: `g++ -std=c++17 -fsyntax-only` TUs OK.
