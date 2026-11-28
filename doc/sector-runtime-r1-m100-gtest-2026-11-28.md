# R1 m100 gtest gaps (aceitação sombra cloud-safe) — tip material sem claim

Data: 28/11/2026 UTC. Branch `cursor/r1-regional-owners-9f77`.

[CLAIM 75%](sector-runtime-r1-m75-claim-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Estado: implementação sob barra ACEITA — **sem claim 100%**

Barra Project: m100 R1 ACEITA (aceitação sombra cloud-safe; OT-55 liberado).
Claim 100% **auto** só com checklist §8 verde (filtro CI PASS).

## Entrega deste tip

| Área | API / teste |
| --- | --- |
| REG-01 | `WorldRegionFakeStorage` + gate install; remount/stress; `WorldRegionM100Test` R01-A..E |
| REG-02 | full 7 kinds payloads; oráculo equivalência; idempotência token; R02-A..E |
| WT-05 | adoção opt-in; barreira 4 regiões; cost ledger; `clearStepInterrupted`; MOD-01 classify; W05-A..F |
| IO-03 apoio | I03-R1-D remount journal (sem claim IO-03=100%) |

Filtro gtest: `WorldRegionM100Test.*`

## Validação

- Compilação isolada `g++ -c` dos TUs + suite m100 OK no cloud.
- CTest completo via CI/vcpkg NoAssets.

## Explicitamente não claim

`milestone_pct` permanece **75** até CI PASS do filtro.
Sem WorldServer/WorldStorage/MP vivo. Sem R2.
