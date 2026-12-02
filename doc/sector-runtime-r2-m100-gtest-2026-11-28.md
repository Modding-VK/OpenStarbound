# R2 m100 gtest — FakePeer aceitação cloud-safe

Data: 28/11/2026 UTC. Branch `cursor/r2-regional-ops-9f77`.

[Claim 100%](sector-runtime-r2-m100-claim-2026-11-28.md)
· [m75](sector-runtime-r2-m75-claim-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Barra ACEITA (OT-56)

`FakePeerTransport` in-process duplex entre dois peers. Sem sockets/OS,
WorldStorage, WorldServerThread, mouse/GUI. Decisão de adoção
`Adopt`/`Refuse` por teto de custo.

## Entrega

| Área | API / teste |
| --- | --- |
| Transport | `WorldRegionFakePeerTransport` connect/partition/heal/send/recv |
| Peers | `WorldRegionOpsM100Peer` publishCrossOp/Handoff, drain, barrier sync |
| Pack | `WorldRegionOpsM100` + `evaluateAdoption` |
| REG-03 | R03-100-A..D |
| REG-04 | R04-100-A/B/C |
| REG-05 | R05-100-A/B/C |
| T* | T2 sem OS sockets / live network API |

Filtro: `WorldRegionOpsM100Test.*`  
API: `WorldRegionOpsM100`

## Validação

- `g++ -std=c++17 -fsyntax-only` dos TUs `StarWorldRegionOpsM100.cpp` e
  `world_region_ops_m100_test.cpp` OK no cloud.
- CTest completo via CI/vcpkg (`world_generation_contract_WorldRegionOpsM100Test`).
