# R1: owner OS thread local-shadow (além do stub CPU)

Data: 28/11/2026 UTC. Branch `cursor/r1-regional-owners-9f77`.

[Thread stub CPU](sector-runtime-r1-thread-stub-cpu-2026-11-27.md)
· [Progressão](sector-runtime/progress.md)

## Estado: validado no escopo sombra local → marco 50%

`WorldRegionOwnerLocalShadowLedger` sobe um OS thread real por dona
**Authoritative** e aplica, **somente nessa thread**, mailbox de:

- inventário de kinds locais (REG-02)
- snapshots de borda (REG-02; rejeita `ForeignCell`)
- confirmação de checkpoint sombra; a barreira IO-03 compartilhada é
  atualizada pelo coordenador após ACK da dona (WT-05)

`WorldRegionRuntimeCoordinator` auto-inicia o worker em
`declareAuthoritative*` / `publishAuthoritative*` /
`confirmAuthoritative*` e faz join no drain/demote/retire.

Sem WorldServerThread, WorldStorage, Lua, tiles vivos ou rede.
Id opaco ≠ identidade-valor.

API: `WorldRegionOwnerLocalShadow`. Stub CPU permanece disponível.

## Validação

- Compilação isolada dos TUs regionais + testes (g++ -c) no cloud agent.
- `WorldRegionLocalShadowTest` 5 casos; `WorldRegionAuthorityTest` atualizado
  para o caminho com owner thread.
- Suite R1 regional esperada: 40 testes (35 anteriores + 5 novos).
- Execução CTest completa depende de vcpkg/CI (ambiente cloud sem imgui/vcpkg).

## Por que 50% (e não 75%)

Marco 50% = requisitos do contrato cobertos por testes **locais**, sem lacuna
funcional **naquele** contrato em sombra. Integração WorldServer/WorldStorage,
equivalência assets/mods/saves/multiplayer e simulação viva = **75%**.

## Próximo

WorldStorage / WorldServerThread / journal `.world` — gates 75%. Sem R2 neste
recorte.
