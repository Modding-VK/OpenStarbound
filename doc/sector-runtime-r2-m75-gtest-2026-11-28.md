# R2 m75 gtest gaps (sombra local, sem live network) — tip material sem claim

Data: 28/11/2026 UTC. Branch `cursor/r2-regional-ops-9f77`.

[Ops local-shadow 50%](sector-runtime-r2-ops-local-shadow-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Estado: implementação sob barra ACEITA — claim em
[m75 claim](sector-runtime-r2-m75-claim-2026-11-28.md)

Barra Project: proposta m75 R2 ACEITA (sombra local cloud-safe, sem live network).
Checklist §7 verde → claim 75% auto (preferência Project).

## Entrega deste tip

| Área | API / teste |
| --- | --- |
| REG-03 | `WorldRegionShadowCrossMailbox` enqueue/ACK/reserveOrdered/tokens/turn; R03-A/B/D/F/G/H |
| REG-04 | `WorldRegionShadowEntityIndex` tipos + requireCrossIntent; R04-A/F/H |
| REG-05 | recovery `FakeJournal` crash/commit; scale harness; legacy opt-out; R05-E/G/H |
| Transversal | T2/T6 drain rejects; R1x-C dual-mode consumo |
| Import R1 | FakeJournal + Runtime/LocalShadow m75 (dual-mode/metrics) |

Filtro gtest: `WorldRegionOpsM75Test.*`  
API: `WorldRegionOpsM75`

## Validação

- Compilação isolada `g++ -fsyntax-only` / `-c` dos TUs + suite m75 OK no cloud.
- CTest completo via CI/vcpkg.

## Explicitamente não claim

`milestone_pct` permanece **50** até Project liberar após checklist verde.
Sem live network / sockets / WorldServer / WorldStorage / MP vivo.
