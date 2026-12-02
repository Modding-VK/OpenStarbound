# R1 m75 gtest gaps (sombra local) — tip material sem claim

Data: 28/11/2026 UTC. Branch `cursor/r1-regional-owners-9f77`.

[Local-shadow 50%](sector-runtime-r1-local-shadow-owner-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Estado: tip material absorvido — claim em documento separado

Barra Project: proposta m75 R1 ACEITA (sombra local cloud-safe).
CLAIM 75%: ver [sector-runtime-r1-m75-claim-2026-11-28.md](sector-runtime-r1-m75-claim-2026-11-28.md)
após CI PASS `WorldRegionM75Test` @ INT `09dbcfe3`.

## Entrega deste tip

| Área | API / teste |
| --- | --- |
| REG-01 | FakeInterest lifecycle, forceStop, metrics; `WorldRegionM75Test` R01-A..G |
| REG-02 | `putAuthoritativeLocalPayload` + tokens; R02-A..G (concorrência, borda, retire) |
| WT-05 | dual-mode `setRegionalMode`, auxiliary reject, interruptStep, multi-epoch; W05-A..G |
| IO-03 apoio | `WorldRegionFakeJournal` crash/commit/reject; I03-R1_* (sem claim IO-03=75%) |

Filtro gtest: `WorldRegionM75Test.*`

## Validação

- Compilação isolada `g++ -c` dos TUs + suite m75 OK no cloud.
- CTest completo via CI/vcpkg.

## Nota

Este tip era gaps gtest (`411ec5be`). Claim 75% é tip docs separado.
Sem WorldServer/WorldStorage/MP vivo. Sem R2.
