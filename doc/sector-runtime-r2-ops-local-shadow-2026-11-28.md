# R2: ops local-shadow além do primeiro harness (25→50%)

Data: 28/11/2026 UTC. Branch `cursor/r2-regional-ops-9f77`.
Dep R1: `WorldRegionOwnerLocalShadow` / `WorldRegionRuntimeCoordinator` @ tip 50% INT.

[AuthoritativeOps gate](sector-runtime-r2-authoritative-ops-2026-11-27.md)
· [REG-03 sombra](sector-runtime-r2-cross-op-shadow-2026-11-27.md)
· [Progressão](sector-runtime/progress.md)

## Estado: validado no escopo local-shadow → marco 50%

`WorldRegionOpsLocalShadow` consome a coordenadora R1 e aplica REG-03/04/05
**além** dos ledgers sombra + gate Authoritative:

| Contrato | Comportamento 50% (local) |
| --- | --- |
| REG-03 | propose→reserve→commit só com workers LocalShadow Running; barreira de passo compartilhada (IO-03) antes do commit |
| REG-04 | prepare→commit entre duas donas LocalShadow; índice de dono sombra (sem rede/peers) |
| REG-05 | fail invalida unconfirmed; checkpoint consistente de peers; snapshot de custo local (shadows/reservas/waits) |

Sem multiplayer vivo, sockets, WorldServerThread, WorldStorage ou Lua.

Import mínimo R1 na árvore R2: Border / LocalState / Checkpoint / ThreadStub /
LocalShadow / Runtime (reconciliação no merge INT).

## Validação

- `g++ -fsyntax-only` nos TUs regionais importados + `StarWorldRegionOpsLocalShadow`
  + `world_region_ops_local_shadow_test.cpp` (cloud agent).
- `WorldRegionOpsLocalShadowTest` **6** casos (ausência de shadow, commit sob
  barreira, wait de peer, handoff, recovery, superfície sem MP).
- Suite R2 esperada: 12 regressão REG-03/04/05 + 4 AuthoritativeOps + 6 OpsLocalShadow.
- CTest completo via CI/vcpkg (ambiente cloud sem imgui/vcpkg completo).

## Por que 50% (e não 75%)

Marco 50% = requisitos do contrato cobertos por testes **locais**, sem lacuna
funcional **naquele** contrato em sombra local. Rede/mailbox viva entre
processos, índice/rede de entidades vivos, save `.world` real e custo sob
carga multiplayer = **75%**.

## Progresso

REG-03/04/05 **25→50%**. Frente R2 **25→50%**. Sem claim 75%.
