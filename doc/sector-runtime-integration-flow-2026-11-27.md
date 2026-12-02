# Fluxo de integração multi-frente

Data: 27/11/2026 UTC. Coordenador: Cloud Agent neste ambiente.

## Branch de integração

`cursor/integration-sector-runtime-7342` — criada a partir de `Experimental`
(`e55c008f`). **Não** é `main`. Recebe os merges das frentes após revisão.

## Frentes → integração

Abrir/atualizar PRs com **base** = `cursor/integration-sector-runtime-7342`
e **head** = a branch da frente. Links de compare (abrir PR no GitHub):

| Frente | Head | Compare |
| --- | --- | --- |
| H0 | `cursor/h0-foundations-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h0-foundations-9f77?expand=1) |
| H1 | `cursor/h1-graph-cpu-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h1-graph-cpu-9f77?expand=1) |
| H2 | `cursor/h2-products-prefetch-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h2-products-prefetch-9f77?expand=1) |
| H3 | `cursor/h3-kernels-publication-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h3-kernels-publication-9f77?expand=1) |
| H4 | `cursor/h4-gpu-shadow-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h4-gpu-shadow-9f77?expand=1) |
| H5 | `cursor/h5-hardware-scale-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h5-hardware-scale-9f77?expand=1) |
| R1 | `cursor/r1-regional-owners-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/r1-regional-owners-9f77?expand=1) |
| R2 | `cursor/r2-regional-ops-9f77` | [compare](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/r2-regional-ops-9f77?expand=1) |

Este ambiente **não conseguiu** criar os PRs via API (`createPullRequest`
403 / ManagePullRequest preso ao repo temporário). Push de branches funciona;
abrir o PR uma vez pelos links acima desbloqueia o fluxo.

## Ordem sugerida de merge na integração

1. H0  
2. H1  
3. H2  
4. H4 (protótipo; sem publicação)  
5. R1  
6. R2 (após R1)  
7. H5 por último (depende de maturidade anterior)  
8. H3 quando houver commits  

Todos atualizam `doc/sector-runtime/progress.md` / checklist / roadmap →
**conflito documental quase certo**; reconciliar o painel numa passagem só na
integração.

## Política de revisão (coordenador)

A cada ciclo:

1. `git fetch` das `cursor/*-9f77` e da integração  
2. Revisar diff `integration...head` (compatibilidade, publicação, RNG/cópias)  
3. Registrar veredito abaixo  
4. Não mergear em `main`; não disparar Actions sem pedido  

## Revisão inicial (27/11/2026)

### H0 — aprovar com ressalvas

+ Continua harness sombra/VAL-02; sem publicação.  
+ Handoffs concorrentes alinhados ao programa.  
− Touches massivos em `world_generation_real_block_info_test.cpp` + `progress.md`.  
**Veredito:** OK para integrar **primeiro**, após rebase na integração.

### H1 — aprovar com ressalvas (após H0)

+ Código novo isolado (`ExecutiveShadow`/`Priority`); testes próprios.  
+ Fora do caminho vivo.  
− Atualiza progresso/roadmap; gates H0 ainda abertos no programa.  
**Veredito:** merge na integração **depois de H0**.

### H2 — aguardar H1 na integração

+ Header/cache isolado + teste.  
− Prematuro sem identidade H1 estabilizada na mesma linha.  
**Veredito:** hold até H1 mergeado na integração.

### H4 — hold documentado

+ Backend CPU de referência; sem publicação GPU.  
− Concorrência com H1/H2 em docs; publicação GPU bloqueada pelo roadmap.  
**Veredito:** pode ficar aberto; merge só como protótipo após H0/H1.

### H5 — hold

+ Fundações isoláveis e testes.  
− Cedo demais no roadmap; conflito documental alto.  
**Veredito:** não integrar ainda.

### R1 — hold relativo a H0/H1

+ Harness regional sombra.  
− Não autoritativo; docs conflitantes.  
**Veredito:** após H0 (e preferencialmente H1) na integração.

### R2 — hold até R1

+ REG-03..05 em sombra.  
− Depende de R1.  
**Veredito:** depois de R1.

### H3

Sem commits à frente da base.

## Revisão 27/11/2026 01:30 UTC

Base integração: `5388ed72`. PRs GitHub com base na integração: **nenhum**.

| Frente | Ahead | Novos desde revisão inicial | Veredito |
| --- | ---: | --- | --- |
| H0 | 6 | +2: setores adjacentes `{0,1}` e `{1,1}` lifecycle/assets | Mantém: **integrar primeiro** (rebase) |
| H1 | 5 | +3: cancel/mailbox/scheduler, WT-02 `runPass`, PreparedSector + governor sombra | Mantém: **após H0** |
| H2 | 2 | +1: milestones H2 + identidade PreparedSector | Mantém: **hold até H1** na integração |
| H3 | 0 | — | Sem trabalho |
| H4 | 2 | (sem novos) | Hold / protótipo após H0/H1 |
| H5 | 3 | (sem novos) | Hold |
| R1 | 3 | (sem novos) | Após H0(/H1) |
| R2 | 3 | (sem novos) | Após R1 |

Conflito documental (`progress.md`/checklist/roadmap) permanece o principal risco
de merge. Nenhuma frente editada por este coordenador; sem Actions; sem merge
em `main`.

## Revisão 27/11/2026 01:33 UTC (agente de integração)

Bases: Experimental `e55c008f` · integração `ef4f2d45` (+2 docs de fluxo vs Exp).
PRs com base na integração: **ainda nenhum** (403).

### Ahead vs Experimental / integração

| Frente | vs Exp | vs Int | Risco |
| --- | ---: | ---: | --- |
| H0 | 6 | 6 | Docs + harness RealBlockInfo (só H0 no `.cpp`) |
| H1 | 5 | 5 | Docs + CMake; **colide código** com H2/H5 |
| H2 | 2 | 2 | Docs + CMake; **PreparedSector** vs H1 |
| H3 | 0 | 0 | Vazia |
| H4 | 2 | 2 | Docs + CMake; compute isolado |
| H5 | 3 | 3 | Docs + CMake; **ResourceGovernor** vs H1 |
| R1 | 3 | 3 | Docs + CMake; region.* isolado vs R2 código |
| R2 | 3 | 3 | Docs + CMake; após R1 |

### Sobreposições (path tocado por ≥2 frentes)

**7 frentes:** `README.md`, `doc/regional-runtime-execution-checklist.md`,
`doc/sector-runtime/progress.md`  
**6:** `roadmap.md`, `source/game/CMakeLists.txt`, `source/test/CMakeLists.txt`  
**Código crítico:**
- `StarWorldGenerationPreparedSector.hpp` (+ teste) — **H1 ∩ H2**
- `StarWorldGenerationResourceGovernor.hpp` (+ teste) — **H1 ∩ H5**

Demais overlaps: `cpu-and-stages.md` (H1/H2/H5), `gpu-compute.md` (H4/H5),
`regional-threads.md` (R1/R2), `worldthread.md` (H1/H2).

### Vereditos / ordem

1. **H0** — merge primeiro (rebase na integração; reconciliar só docs).  
2. **H1** — depois; ao integrar, **escolher/unificar** PreparedSector e ResourceGovernor.  
3. **H2** — só após H1; resolver fork de PreparedSector.  
4. **H4** — protótipo OK após H0/H1 (CMake/docs).  
5. **R1 → R2** — após H0(/H1); código regional sem colisão entre si além de docs/CMake.  
6. **H5** — por último; unificar ResourceGovernor com H1.  
7. **H3** — aguardar commits.

Compares (base = integração):
- [H0](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h0-foundations-9f77?expand=1)
- [H1](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h1-graph-cpu-9f77?expand=1)
- [H2](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h2-products-prefetch-9f77?expand=1)
- [H4](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h4-gpu-shadow-9f77?expand=1)
- [H5](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h5-hardware-scale-9f77?expand=1)
- [R1](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/r1-regional-owners-9f77?expand=1)
- [R2](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/r2-regional-ops-9f77?expand=1)

## Merges já na integração (até tip `a0823338`)

- H0 base `d6a6419a` → `d87516d0`; H0-delta `7b1bbbbc` → `4e2e0bdd`; H0 VAL-02 completo `54f69cd2` → `a0823338`
- H1 `7ed91dec` → `b43fc767` (PreparedSector/ResourceGovernor canônicos = H1)
- H2 `b9572592` → `55c38c27` (PreparedSector = H1; H2-only cache/prefetch/batch)
- Experimental `e55c008f`; INT ahead 35, behind 0. PRs base=integração: **nenhum**

## Revisão sync 27/11/2026 ~02:00 UTC

Bases: Exp `e55c008f` · INT `a0823338`. Frentes **não** editadas. Sem Actions / sem `main`.
Política: Project define caminhos; Integrador mergeia tips `ready-for-integration`
(H0-delta/H3 quando marcar; ordem H4→R1→R2).

| Frente | Tip origin | vs Exp | vs INT | Conflitos (merge-tree) | phase (store) | Nota |
| --- | --- | ---: | ---: | ---: | --- | --- |
| H0 | `8206aa7d` | 20 | **5** | 4 — checklist, progress, CMake×2 | standby | MOD-01 EffectBoundary (+5 vs `54f69cd2`); **não** ready-for-integration |
| H1 | `7ed91dec` | 7 | 0 | 0 (ancestral) | standby | Já integrado |
| H2 | `b9572592` | 2 | 0 | 0 (ancestral) | standby | Já integrado |
| H3 | `4d84944e` | 8 | **8** | 11 — docs H3 + CMake×2 | active | CPU-04..WT-04 sombra; aguardar ready |
| H4 | `80825c7c` | 2 | 2 | 9 — README/docs/CMake | standby | Próximo na ordem quando ready |
| H5 | `cfd1aa5e` | 3 | 3 | 16 — docs/CMake + **ResourceGovernor** add/add | blocked(h4) | Hold; unificar governor = H1 |
| R1 | origin `94acf8eb` | 3 | 3 | 8 — README/docs/CMake | standby | Store head `bfd2c23a` **local não pushed** (token inválido) |
| R2 | `dd9e3b58` | 3 | 3 | 9 — README/docs/CMake | ready-for-integration | Fila após H4→R1 |

### Vereditos deste ciclo

- **Sem merge agora:** nenhum tip novo em `ready-for-integration` na ordem aplicável.
- H0 delta MOD-01 (`8206aa7d`): candidata quando marcar ready; conflitos só docs/CMake.
- H3: trabalho novo relevante (+8); merge quando `ready-for-integration`.
- H4→R1→R2: H4/R1 standby; R2 ready mas fora de ordem. R1 tip efetiva na origem = `94acf8eb` até push de `bfd2c23a`.
- H5: hold (ResourceGovernor vs H1).

Compares: [H0](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h0-foundations-9f77?expand=1) · [H3](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h3-kernels-publication-9f77?expand=1) · [H4](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/h4-gpu-shadow-9f77?expand=1) · [R1](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/r1-regional-owners-9f77?expand=1) · [R2](https://github.com/Modding-VK/OpenStarbound/compare/cursor/integration-sector-runtime-7342...cursor/r2-regional-ops-9f77?expand=1)

## Revisão sync 27/11/2026 ~02:30 UTC

Bases: Exp `e55c008f` · INT `486be7d4`. Frentes **não** editadas. Sem Actions / sem `main`.
PRs com base na integração: **nenhum**.

| Frente | Tip **remoto** | vs Exp | vs INT | Conflitos | phase (store) | Delta vs sync 02:00 |
| --- | --- | ---: | ---: | ---: | --- | --- |
| H0 | `8206aa7d` | 20 | 5 | 4 docs/CMake | standby | remoto igual; store local `c124f899` **não pushed** (401) |
| H1 | `7ed91dec` | 7 | 0 | 0 | standby | sem mudança (já na INT) |
| H2 | `b9572592` | 2 | 0 | 0 | standby | sem mudança (já na INT) |
| H3 | `db3753a8` | 9 | **9** | 11 docs/CMake | local-ready | +1 remoto (IO-02); store local `b3b7deee` ahead 3 **não pushed** (401) |
| H4 | `80825c7c` | 2 | 2 | 9 | standby | sem mudança |
| H5 | `cfd1aa5e` | 3 | 3 | 16 (+ResourceGovernor) | blocked | sem mudança |
| R1 | `94acf8eb` | 3 | 3 | 8 | standby | remoto igual; store local `bfd2c23a` **não pushed** (401) |
| R2 | `dd9e3b58` | 3 | 3 | 9 | ready-for-integration | espera ordem H4→R1 |

### Commits locais não pushed (Project / 401)

| Frente | SHA local | Relação ao remoto |
| --- | --- | --- |
| H0 | `c124f899` | além de `8206aa7d` (não visível neste clone) |
| H3 | `b3b7deee` | ahead 3 de `db3753a8` (IO-03..05 sombra no store) |
| R1 | `bfd2c23a` | ahead 1 de `94acf8eb` |

Integrador **não** pode mergear tips locais até o push; `local-ready` ≠ `ready-for-integration`.

### Vereditos

- Sem merge neste ciclo.
- H3 remoto avançou (IO-02 em `db3753a8`); tip completa H3 25% ainda presa no push.
- Fila inalterada: H0-delta/`ready` quando tip remota + phase; H3 quando tip remota + ready; depois H4→R1→R2.

## Revisão sync 27/11/2026 ~03:00 UTC

Bases: Exp `e55c008f` · INT **`34c11ed7`** (H0+H1+H2+H3 mergeados). Frentes não editadas.
PRs com base na integração: **nenhum**. Sem Actions / sem `main`.

| Frente | Tip remoto | vs INT | Conflitos | phase (store) |
| --- | --- | ---: | ---: | --- |
| H0 | `c124f899` | 0 | 0 | ready-for-integration (já ancestral) |
| H1 | `7ed91dec` | 0 | 0 | active (já ancestral) |
| H2 | `b9572592` | 0 | 0 | standby (já ancestral) |
| H3 | `b3b7deee` | 0 | 0 | ready-for-integration (já ancestral) |
| H4 | `80825c7c` | **+2** | 10 — README/docs/CMake | standby |
| H5 | `cfd1aa5e` | **+3** | 16 — docs/CMake + ResourceGovernor add/add | blocked(h4) |
| R1 | `bfd2c23a` | **+4** | 9 — README/docs/CMake | standby (tip pushed) |
| R2 | `dd9e3b58` | **+3** | 9 — README/docs/CMake | ready-for-integration (espera H4→R1) |

### Vereditos

- Sem merge neste ciclo (nada novo em ordem com `ready-for-integration` aplicável).
- Próximo quando ready: **H4** → R1 → R2; H5 por último (ResourceGovernor = H1).
- H3 commits: já integrados em `34c11ed7` (CPU-04..IO-05 sombra).

## Revisão sync 27/11/2026 ~03:30 UTC

Bases: Exp `e55c008f` · INT **`e856104b`** (CI `d835751d` + trigger só INT `79e7092c` + esta revisão).
Frentes **não** editadas. Sem dispatch manual de `build.yml` / sem `main`.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; sombra esgotada / espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL; GPU-01…04 CPU-first) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~03:00

- INT avançou só com CI: `d835751d` (`.github/workflows/ci-integration.yml`; `build.yml` intacto).
- Nenhuma frente ganhou tip nova vs o sync anterior (H4/H5 tips estáveis; H0–H3/R1/R2 já ancestrais).
- H3: sem commits novos; tip `3bdf1927` permanece integrada.

### Vereditos

- **Sem merge neste ciclo:** H4 ainda `standby` (hold GL); H5 blocked até API GPU sombra; demais tips já na INT.
- Próximo candidato quando Project/H4 marcar ready: **H4** (`80825c7c`, +2, conflitos ~docs/CMake) → depois só deltas novos.
- Sem comentários em PR (fila vazia).

## Revisão sync 27/11/2026 ~04:00 UTC

Bases: Exp `0efebf99` · INT **`d07dc87b`** · default `main` **`bf7f4638`**.
Frentes **não** editadas. Sem dispatch de Actions / sem merge em `main` neste ciclo.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~03:30

- Tips das frentes **inalteradas** (H3 sem commits novos).
- CI discovery: workflow registado na default via [PR #2](https://github.com/Modding-VK/OpenStarbound/pull/2) → `main` `bf7f4638` (API `CI Integration` active); PR #1 em Experimental permanece.
- Branches temporárias dos PRs CI removidas no remoto; INT não tocada por isso.

### Vereditos

- **Sem merge de frentes:** H4 continua hold GL; H5 blocked; restantes já ancestrais da INT.
- Próximo quando ready: **H4** `80825c7c`. Sem comentários em PR (fila vazia).

## Revisão sync 27/11/2026 ~04:30 UTC

Bases: Exp `0efebf99` · INT **`ac805ffd`**. Frentes **não** editadas.
Neste ciclo de revisão: sem merge em `main`; sem `workflow_dispatch` manual; sem editar frentes.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~04:00

- Tips das frentes **inalteradas** (H3 sem commits novos).
- INT avançou por CI/correções (não por merge de frente): PreparedSector dedupe `1bb1f03b`; Windows NoAssets/fast-math+NamePool `ac805ffd`.
- Ahead frentes vs INT: inalterado (H4 +2 / H5 +3).

### Vereditos

- **Sem merge de frentes** neste ciclo (H4 hold GL; H5 blocked).
- Próximo quando ready: **H4** `80825c7c`. Sem comentários em PR (fila vazia).

## Revisão sync 27/11/2026 ~05:00 UTC

Bases: Exp `0efebf99` · INT **`232c389c`**. Frentes **não** editadas.
Neste ciclo: sem merge em `main`; sem `workflow_dispatch` manual; sem editar frentes.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~04:30

- Tips das frentes **inalteradas** (H3 sem commits novos).
- INT tip `232c389c` (= revisão 04:30 + ancestral dos fixes CI). Ahead frentes inalterado.
- Build Windows na tip `232c389c`: **success** (run 45940701449). CI Integration Linux ainda in_progress no watch.

### Vereditos

- **Sem merge de frentes** (H4 hold GL; H5 blocked).
- Próximo quando ready: **H4** `80825c7c`. Sem comentários em PR (fila vazia).

## Revisão sync 27/11/2026 ~05:30 UTC

Bases: Exp `0efebf99` · INT **`706d385e`**. Frentes **não** editadas.
Neste ciclo: sem merge em `main`; sem `workflow_dispatch` manual; sem editar frentes.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~05:00

- Tips das frentes **inalteradas** (H3 sem commits novos).
- INT tip canônica `706d385e` = StarMemory jemalloc guard (`16c468f5`) + CI `-DSTAR_USE_JEMALLOC=OFF` (`706d385e`).
- Ahead frentes inalterado (H4 +2 / H5 +3).

### Vereditos

- **Sem merge de frentes** (H4 hold GL; H5 blocked).
- Próximo quando ready: **H4** `80825c7c`. Sem comentários em PR (fila vazia).


## Revisão sync 27/11/2026 ~06:25 UTC

Bases: Exp `0efebf99` · INT **`89ada4ee`**. Frentes **não** editadas.
Neste ciclo: sem merge em `main`; sem merge H4/H5; flow-doc push liberado após gates verdes.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~05:30

- Tips das frentes **inalteradas** (H3 sem commits novos).
- INT avançou por CI: tip `89ada4ee` = fix NoAssets signed-zero sob `-ffast-math` (`EmptyObjectPreservesCallerFallbacks`); jemalloc OFF + StarMemory já na tip anterior.
- CI #9 (`4a4d5283`) falhou só no signed-zero fallback float ABI (não jemalloc). Build #80 + CI #11 **success** em `89ada4ee`.
- Revisão 06:00 ficou só no store enquanto gates rodavam (política anti-cancel).

### Vereditos

- **Sem merge de frentes** (H4 hold GL; H5 blocked).
- Gates tip: Build #80 success · CI Integration #11 success.
- Próximo quando ready: **H4** `80825c7c`. Sem comentários em PR (fila vazia).

## Revisão sync 27/11/2026 ~07:00 UTC

Bases: Exp `0efebf99` · INT **`372a0127`**. Frentes **não** editadas.
Neste ciclo: sem merge em `main`; sem `workflow_dispatch` manual; sem editar frentes.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~06:25

- Tips das frentes **inalteradas** (H3 sem commits novos).
- INT tip `372a0127` (revisão 06:25); gates tip: Build #81 + CI #12 **success**.
- Conflitos preliminares merge-tree vs INT (hold, sem merge): H4 ~docs+`CMakeLists.txt`; H5 ~docs (`progress`/`roadmap`/`compatibility`/…).

### Vereditos

- **Sem merge de frentes** (H4 hold GL; H5 blocked).
- Próximo quando ready: **H4** `80825c7c` (resolver conflitos doc/CMake no merge). Sem comentários em PR (fila vazia).

## Revisão sync 27/11/2026 ~08:00 UTC

Bases: Exp `0efebf99` · INT **`d98a173b`**. Frentes **não** editadas.
Neste ciclo: sem merge em `main`; sem `workflow_dispatch` manual; sem editar frentes.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~07:00

- Tips das frentes **inalteradas** (H3 sem commits novos).
- INT tip `d98a173b` permanece; gates Build #82 + CI #13 **success**.
- Sync 07:30 foi store-only (sem delta de frentes).

### Vereditos

- **Sem merge de frentes** (H4 hold GL; H5 blocked).
- Próximo quando ready: **H4** `80825c7c`. Sem comentários em PR (fila vazia).

## Revisão sync 27/11/2026 ~09:00 UTC

Bases: Exp `0efebf99` · INT **`0161e3f8`**. Frentes **não** editadas.
Neste ciclo: sem merge em `main`; sem editar frentes; sem merge H4/H5.
PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs Exp | vs INT | Ancestral INT | phase (store) |
| --- | --- | ---: | ---: | --- | --- |
| H0 | `c124f899` | 21 | 0 | sim | ready-for-integration (já na INT) |
| H1 | `4d014af2` | 8 | 0 | sim | standby (já na INT) |
| H2 | `b1162b5d` | 3 | 0 | sim | ready-for-integration (já na INT) |
| H3 | `3bdf1927` | 19 | 0 | sim | ready-for-integration (já na INT; espera live-publish) |
| H4 | `80825c7c` | 2 | **+2** | não | standby (hold GL) |
| H5 | `cfd1aa5e` | 3 | **+3** | não | blocked(h4) |
| R1 | `6947bbb9` | 7 | 0 | sim | standby (já na INT) |
| R2 | `f86b4d17` | 4 | 0 | sim | ready-for-integration (já na INT) |

### Delta vs sync ~08:00

- Tips das frentes **inalteradas** (H3 sem commits novos).
- Tip INT `0161e3f8` gates: Build #83 + CI #14 **success** (linux-release ~29m legítimo).
- Sync 08:30 foi store-only enquanto CI #14 ainda compilava.

### Vereditos

- **Sem merge de frentes** (H4 hold GL; H5 blocked).
- Próximo quando ready: **H4** `80825c7c`. Sem comentários em PR (fila vazia).

## Revisão pós-gates 27/11/2026 ~18:15 UTC

INT tip base: **`8155297f`** (PR#3 `ci-sector-runtime.yml`). Frentes **não**
editadas; **sem** merge de frentes H*/R*; **sem** `build.yml`.

### Estado integrado

| Item | Valor |
| --- | --- |
| Stack na INT | H0+H1+H2+H3+H4+H5+R1+R2 |
| Tip material (jogo) | `33628d9b` — merge H5; **Build #86 SUCCESS** (instalador) |
| Tip YAML | `8155297f` — merge PR#3 |
| CI Integration #20 | **SUCCESS** (`46043261908`) |
| CI Sector Runtime #2 | **SUCCESS** (`46043262209`; Smoke RTX skipped) |
| Programa | **25,5%** (tip YAML não cria marco) |
| Smoke jogo | **Hold** até base/instalador local do usuário |

### Frentes vs INT (`8155297f`) — ahead=0

H0 `c124f899` · H1 `4d014af2` · H2 `b1162b5d` · H3 `3bdf1927` ·
H4 `c44b1a38` · H5 `a2ec01f0` · R1 `6947bbb9` · R2 `f86b4d17`.

### Política Build / merge

- Tip material = código/assets do jogo. `.github/workflows/*` e flow-doc **não**
  disparam `build.yml`. Build #86 @ `33628d9b` permanece instalador.
- Watch: CI Integration + CI Sector Runtime.
- **Não mergear frentes** até ahead>0.
- **PR #4** (`cursor/ci-sector-runtime-rtx-docs-4d5a`): documenta placeholders
  smoke RTX (Desktop-Vinicius ≠ GHA runner). Merge na INT **só após CI do PR
  verde**; tip `8155297f` já verde autoriza o merge quando o CI do #4 terminar.

### Vereditos

- Hold frentes. Hold smoke local. Sem `build.yml`.
- PR #4: aguardar CI → merge YAML docs.

## Revisão sync 27/11/2026 ~19:00 UTC

Bases: INT **`7e4a5baa`**. Frentes **não** editadas; **sem** merge em `main`;
**sem** disparo de Actions neste ciclo. PRs GitHub com base na integração:
**nenhum**.

| Frente | Tip remoto | vs INT | Ancestral INT |
| --- | --- | ---: | --- |
| H0 | `c124f899` | 0 | sim |
| H1 | `4d014af2` | 0 | sim |
| H2 | `b1162b5d` | 0 | sim |
| H3 | `3bdf1927` | 0 | sim |
| H4 | `2bbbda52` | 0 | sim |
| H5 | `a2ec01f0` | 0 | sim |
| R1 | `da79144b` | 0 | sim |
| R2 | `f86b4d17` | 0 | sim |

### Delta desde sync ~18:15

- H4 mergeado na INT até `2bbbda52` (Gt/Geu/Xnor + cancelAll + verdict names;
  36/36) e fatias anteriores (Lt…/AbsDiff…).
- R1 `da79144b` (ThreadStub Windows CI wait harden) mergeado; conteúdo já
  presente na INT.
- Tip INT atual: `7e4a5baa`. Build `46053000345` @ `6cf7cd4b` ainda
  **in_progress** (intacto); política: 1 Build na tip final após terminal.
- Frentes **ahead=0**; H3 sem commits novos.

### Vereditos

- **Hold frentes** (nada ahead). Sem conflito/bloqueio de merge.
- Sem comentários em PR (fila vazia). Sem `build.yml` neste ciclo docs.

## Revisão sync 27/11/2026 ~19:30 UTC

Bases: INT **`a5f91c9b`**. Frentes **não** editadas; **sem** merge em `main`;
**sem** disparo de Actions neste ciclo. PRs GitHub com base na integração:
**nenhum**.

| Frente | Tip remoto | vs INT | Ancestral INT |
| --- | --- | ---: | --- |
| H0 | `c124f899` | 0 | sim |
| H1 | `4d014af2` | 0 | sim |
| H2 | `b1162b5d` | 0 | sim |
| H3 | `3bdf1927` | 0 | sim |
| H4 | `b3e61151` | 0 | sim |
| H5 | `a2ec01f0` | 0 | sim |
| R1 | `da79144b` | 0 | sim |
| R2 | `f86b4d17` | 0 | sim |

### Delta desde sync ~19:00

- H4 mergeado continuamente na INT até `b3e61151` (Neg/Abs/RolBytes +
  fingerprintStagingSnapshot; 54/54) e fatias anteriores (BitSet…/Sext…/Ilog2…).
- R1 ThreadStub wait harden validado: Build `46055210354` @ `deb9c018`
  **SUCCESS**, `WorldRegionThreadStubTest` **PASSED**.
- Tip INT atual: `a5f91c9b`. Build `46057059059` @ tip **in_progress**.
- Frentes **ahead=0**; H3 sem commits novos.
- Política H4: asset-free / **não hold**; merge lotes quando pedirem; smoke hold.

### Vereditos

- **Hold frentes** (nada ahead). Sem conflito/bloqueio.
- H4 continua (próximo lote quando H4 entregar). Sem comentários em PR.
- Sem `build.yml` neste ciclo docs (Build tip já em voo).

## Sync ~20:00 UTC

- Tip INT pós-merge H4 `32414ed0`: `0e08cc90` (flow doc + merge `ffe2b640`).
- Ahead h*/r* = 0; sem conflito/bloqueio. Branch remota H3 ausente (não bloqueio).
- Build `46059053926` @ `6350308f` **SUCCESS** (Windows). Disparado 1 Build
  `46060790428` @ tip `0e08cc90`.

## Revisão sync 27/11/2026 ~20:00 UTC

Bases: INT **`0e08cc90`**. Frentes **não** editadas; **sem** merge em `main`;
**sem** disparo de Actions neste ciclo de revisão (Build tip já disparado
após terminal do `460590`). PRs GitHub com base na integração: **nenhum**.

| Frente | Tip remoto | vs INT | Ancestral INT |
| --- | --- | ---: | --- |
| H0 | `c124f899` | 0 | sim |
| H1 | `4d014af2` | 0 | sim |
| H2 | `b1162b5d` | 0 | sim |
| H3 | _(remote ausente)_ | — | — |
| H4 | `32414ed0` | 0 | sim |
| H5 | `a2ec01f0` | 0 | sim |
| R1 | `da79144b` | 0 | sim |
| R2 | `f86b4d17` | 0 | sim |

### Delta desde sync ~19:30

- H4 mergeado até `32414ed0` (SmearMsb/ByteOr/ByteAnd + listReady; 72/72) e
  fatias SmearLsb…/ClearLsb…/Isolate…/Dup16…/RevNibbles…/SwapHalves….
- Build `46059053926` @ `6350308f` **SUCCESS**; 1 Build `46060790428` @ tip.
- Frentes **ahead=0**; H3 remote branch ausente (não bloqueio de merge).
- Política H4: asset-free / **não hold**; merge lotes quando pedirem.

### Vereditos

- **Hold frentes** (nada ahead). Sem conflito/bloqueio.
- H4 continua. Sem comentários em PR.
- Sem `build.yml` neste ciclo docs (Build tip já em voo).

## Revisão sync 27/11/2026 ~20:30 UTC

Bases: INT **`ba8e7be5`**. Frentes **não** editadas; **sem** merge em `main`;
**sem** disparo de Actions neste ciclo de revisão. PRs GitHub com base na
integração: **nenhum**.

| Frente | Tip remoto | vs INT | Ancestral INT |
| --- | --- | ---: | --- |
| H0 | `c124f899` | 0 | sim |
| H1 | `4d014af2` | 0 | sim |
| H2 | `b1162b5d` | 0 | sim |
| H3 | _(remote ausente)_ | — | — |
| H4 | `2b185c3c` | 0 | sim |
| H5 | `a2ec01f0` | 0 | sim |
| R1 | `da79144b` | 0 | sim |
| R2 | `f86b4d17` | 0 | sim |

### Delta desde sync ~20:00

- H4 mergeado até `2b185c3c` (SwapAdjacent/Rol/RorNibbles + anyCancelled; 86/86)
  e fatias Extract/Insert/BroadcastNibble…/NibbleSum…/NibbleXor…/Interleave…/
  Compress…/KeepBits….
- Build `46060790428` @ `0e08cc90` **PASS** (ThreadStub PASS); Build
  `46062954171` @ `bf7aab20` **in_progress** — 1 Build tip final após terminal.
- Frentes **ahead=0**; H3 remote ausente (não bloqueio).
- Política H4: asset-free / **não hold**.

### Vereditos

- **Hold frentes** (nada ahead). Sem conflito/bloqueio.
- H4 continua. Sem comentários em PR.
- Sem `build.yml` neste ciclo docs (Build tip já em voo).

## Revisão 2026-11-27T21:02Z
- INT tip pré-merge: `eeb70ccd`; pós-merge H4 `0eb034a9` → tip nova (este commit).
- Ahead vs INT pré-merge: H0/H1/H2/H3/H5/R1/R2 = 0; H4 = 3 (`0eb034a9` HalfDiv/Mod/CeilDiv + countFailedOpenKernels).
- Build `46067036173` @ `2d4b047f` in_progress — intacto; 1 Build tip final após terminal; sem spam.
- Conflito só `progress.md` (padrão 4 blocos); reconciliado. Sem PRs abertos para INT nesta checagem.
- H3 remoto presente (`3bdf1927`) ahead=0.

## Revisão 2026-11-27T21:05Z
- Merge H4 `e9aadc63` (HalfIsDivisible/HalfGcd/HalfSelect + anyFailedOpenKernels; 112/112).
- Build `46067036173` @ `2d4b047f` intacto; 1 Build tip final após terminal; sem spam.
- Conflito só `progress.md`; reconciliado.

## Revisão 2026-11-27T21:07Z
- Merge H4 `ca61eb1f` (HalfLcm/HalfCoprime/HalfAlignUp + listCancelledOpenKernels; 114/114).
- Build `46067036173` @ `2d4b047f` intacto; 1 Build tip final após terminal; sem spam.
- Conflito só `progress.md`; reconciliado.

## Revisão 2026-11-27T21:10Z
- Merge H4 `66536948` (HalfAlignDown/HalfRotl/HalfRotr + countCancelledOpenKernels; 116/116).
- Build `46067036173` @ `2d4b047f` intacto; 1 Build tip final após terminal; sem spam.
- Conflito só `progress.md`; reconciliado.

## Revisão 2026-11-27T21:12Z
- Merge H4 `3f16abd3` (HalfPopcount/HalfClz/HalfCtz + anyCancelledOpenKernels; 118/118).
- Build `46067036173` @ `2d4b047f` intacto; 1 Build tip final após terminal; sem spam.
- Conflito só `progress.md`; reconciliado.

## Revisão 2026-11-27T21:14Z
- Merge H4 `987e6fca` (HalfParity/HalfBitReverse/HalfBswap + listPendingOpenKernels; 120/120).
- Build `46067036173` @ `2d4b047f` intacto; 1 Build tip final após terminal; sem spam.
- Conflito só `progress.md`; reconciliado.

## Revisão 2026-11-27T21:16Z
- Merge H4 `160170aa` (HalfNot/HalfNeg/HalfAbs + countPendingOpenKernels; 122/122).
- Build `46067036173` @ `2d4b047f` intacto; 1 Build tip final após terminal; sem spam.
- Conflito só `progress.md`; reconciliado.

## Revisão 2026-11-27T21:18Z
- Merge H4 `1a7570cd` (HalfSignMask/HalfIsZero/HalfIsNonzero + anyPendingOpenKernels; 124/124).
- Build `46067036173` @ `2d4b047f` SUCCESS; 1 Build tip final autorizado após este merge.
- Conflito só `progress.md`; reconciliado.

## Revisão 2026-11-27T21:30Z (FREEZE)
- INT tip `41aa2c64` (H4 `1a7570cd` 124/124 absorvido). Ahead h0–h5/r1/r2 = 0; H3 `3bdf1927` ahead=0.
- FREEZE user: STOP merges H4 e novos Build; sem próximas frentes até liberar pós in-game.
- Build em voo único: `46069374906` @ tip (acompanhar; sem spam). Build `460670` SUCCESS (ThreadStub PASS).
- Sem PRs abertos com base na INT nesta checagem. Sem merge; sem dispatch.

## Revisão 2026-11-27T22:00Z (FREEZE)
- INT tip `ef1c6ead`. Ahead h0–h5/r1/r2/H3 = 0. Sem PRs abertos na base INT.
- FREEZE mantido: STOP merges H4 e novos Build; sem frentes até liberar pós in-game.
- Build `46069374906` SUCCESS @ `41aa2c64` (ThreadStub PASS). CI tip docs verdes. Sem dispatch.

## Revisão 2026-11-27T22:20Z
- FREEZE levantado. Merge H4 `653b865f` (HalfClo/HalfCto/HalfIsPow2 + listPendingOpenTicketsByKernel; 126/126) — tip material.
- Policy B: 1 Build na tip material após push; sem spam.

## Revisão 2026-11-27T22:22Z
- Merge H4 `c5620193` (HalfIlog2/HalfNextPow2/HalfMaskLow + pendingOpenTicketsByKernel; 128/128).
- Build `46075958751` @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:24Z
- Merge H4 `8b1b9591` (HalfMaskHigh/HalfBitTest/HalfIsolateLsb + anyPendingOpenTicketsByKernel; 130/130).
- Build `46075958751` @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:26Z
- Merge H4 `a4792b8f` (HalfIsolateMsb/HalfClearLsb/HalfLsbMask + discardPendingOpenTicketsByKernel; 132/132).
- Build `46075958751` @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:28Z
- Merge H4 `d4798e06` (HalfGrayEncode/HalfGrayDecode/HalfSmearLsb + countPendingOpenTickets; 134/134).
- Build `46075958751` @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:31Z
- Sync: H4 ahead absorvido `8e48af1c` (136/136). H5 ahead=1 `24bdb5e6` (só anotar). Desktop bootstrap: não apareceu.
- Build `46075958751` @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:31Z (front-review)
- INT tip `d8ce2438` (H4 `8e48af1c` 136/136). Ahead: H0–H4/R1/R2/H3=0; H5=`24bdb5e6` ahead=1 (scale metrics bridge — só anotar, sem ready).
- Build `46075958751` in_progress @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam/dispatch nesta revisão.
- Sem PRs abertos na base INT. Desktop bootstrap: ausente. Sem merge main; sem editar frentes.

## Revisão 2026-11-27T22:34Z
- Merge H4 `3289c13d` (HalfKeepEvenBits/HalfSwapAdjacentBits/HalfCompressOddBits + listReadyOpenTickets; 138/138).
- Build `46075958751` @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:35Z
- Merge H4 `90e2138c` (HalfCompressEvenBits/HalfExpandLow8ToOdd/Even + countReadyOpenTickets; 140/140).
- Build `46075958751` @ `a4a84b28` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:37Z
- Merge H4 `3bdb3ffe` (HalfInterleaveBytes/HalfDeinterleaveBytes/HalfSwapBytes + anyReadyOpenTickets; 142/142).
- Build `46075958751` @ `a4a84b28` SUCCESS; 1 Build tip final disparado após merge; sem spam.

## Revisão 2026-11-27T22:39Z
- Merge H4 `b94ca245` (HalfNibbleXor/Or/And + discardReadyOpenTickets; 144/144).
- Build `46077733827` @ `b862351c` intacto; 1 Build tip final material após terminal; sem spam.
- H5 Instalaveis `96ab005a` ainda ahead (docs/scripts) — merge separado; sem Build se só script/doc.

## Revisão 2026-11-27T22:44Z
- Merge H4 `3ebdf921` (HalfNibbleSum/Max/Min + discardFailedOpenTickets; 146/146).
- Build `46077733827` @ `b862351c` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T22:45Z
- Merge H4 `9e93aa31` (HalfSwapAdjacentNibbles/Rol/Ror + discardCancelledOpenTickets; 148/148).
- Build `46077733827` @ `b862351c` intacto; 1 Build tip final após terminal; sem spam.

## Política H4 lote — 2026-11-27T22:43Z
- Não mergear H4 tip-a-tip.
- Agrupar 2–3 tips ready (ou janela ~15–20 min) num único merge `--no-ff`.
- 1 Build tip material só após Build em voo terminal; sem spam.
- Catch-up: se houver fila atrasada, merge só o tip H4 mais novo ready; depois esperar lote.
- Estado: INT `43869cf3` absorveu `9e93aa31` (148/148); h4 ahead=0; Build `46077733827` intacto @b862351c.

## Preferência CI paths — 2026-11-27T22:47Z
- User: filtrar **CI Integration** e **CI Sector Runtime** para NÃO rodar em tip só-docs.
- Implementado: `paths` allowlist em `ci-integration.yml` + `ci-sector-runtime.yml`
  (`source/`, `assets/`, `cmake/`, `toolchains/`, `triplets/`, `scripts/`, próprio YAML).
- Ignora tip só `doc/`, progress, flow-doc, `*.md`.
- Build continua material-only (manual); sem spam Build neste tip YAML.
- `workflow_dispatch` permanece sem filtro de paths.

## Revisão 2026-11-27T23:00Z — lote H4 ≥15min
- Merge H4 tip `828a45d2` (agrupa 3 tips: discardTerminal/discardPending/anyPending; 154/154).
- H5: Desktop probe PASS @ `62fba03a` (44/44); `da430a98` sem probe Desktop → corte em `62fba03a`.
- Build `46079365811` intacto; 1 Build tip final após terminal; sem spam.

## Sync 2026-11-27T23:00Z
- Frentes: h0–h4/r1/r2 ahead=0; h5 ahead restante = `da430a98` (sem probe Desktop).
- Merge lote: H4 `828a45d2` + H5 até `62fba03a` (Desktop 44/44).
- Build `46079365811` @ `46a2da76` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T23:02Z — H5 Desktop probe catch-up
- Correção: Desktop validou `da430a98` 46/46 e `ffce0834` 48/48.
- Merge H5 tip `ffce0834` (inclui profile advice) na INT.
- Build `46079365811` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-27T23:04Z — H5 f1bddd2b + standby
- Merge H5 `f1bddd2b` (Desktop 49/49 evidence fingerprint).
- H5 em standby depois deste tip.
- Build `46079365811` intacto; 1 Build tip final após terminal; sem spam.

## Front review 2026-11-27T23:04Z
- INT tip: `7d8d0101` (H5 `f1bddd2b` 49/49 + H4 lote `828a45d2`; H5 standby).
- Ahead vs INT: h0–h3/h5/r1/r2 = 0; **H4 ahead=3** tip `929e0147` (HalfBroadcastNibbleAt/Replace/Reverse + listFailedOpenTickets).
- H4 janela ~4 min desde `dbc19fa6` — **hold** (<15 min; sem tip-a-tip).
- H3: sem commits novos.
- PRs abertos base INT: nenhum.
- Build `46079365811` @ `46a2da76` in_progress (intacto); 1 Build tip final após terminal.
- Sem merge main; sem Actions dispatch neste review.

## Revisão 2026-11-27T23:15Z — lote H4 ≥15min
- Merge H4 tip `81a04ab6` (168/168; agrupa 7 tips desde `929e0147`).
- Build `46081346603` @ `edec53e1` intacto; 1 Build tip final após terminal; sem spam.

## Sync 2026-11-27T23:31Z
- Merge H4 tip `5e2e848b` (186/186; inclui `68f8cb3a`+; janela ≥15 min desde `9df5c3e7`).
- Build `46081346603` SUCCESS @ `edec53e1` → 1 Build tip final; sem spam.
- H5 standby; frentes restantes ahead=0 pós-merge H4 (salvo novos).

## Front review 2026-11-27T23:32Z
- INT tip: `9aca17c8` (H4 lote `5e2e848b` 186/186; H5 standby).
- Ahead: h0–h3/h5/r1/r2=0; **H4 ahead=3** tip `a132e680` (HalfLsbMask/KeepOdd/Even + countOpenTickets).
- H4 janela ~0 min desde `9aca17c8` — **hold** (<15 min).
- H3: sem commits novos. PRs base INT: nenhum.
- Build `46083012409` @ `9aca17c8` in_progress. Sem Actions neste review; sem merge main.

## Revisão 2026-11-27T23:47Z — lote H4 74c52528
- Merge H4 tip `74c52528` (200/200; inclui `4c9e20e1`+).
- Build `46083012409` intacto; 1 Build tip final após terminal; sem spam.

## Sync 2026-11-28T00:03Z
- Merge H4 tip `e641c669` (212/212; janela ≥15 min desde `66fe2851`).
- Build `46084669866` intacto; 1 Build tip final após terminal; sem spam.

## Front review / hold 2026-11-28T00:04Z
- INT tip: `d3aa8d4f` (H4 lote `e641c669` 212/212).
- H4 ahead=3 tip `67c54617` (`67c54617`+) — **hold** até janela 15 min desde merge `d3aa8d4f`.
- H3/H5/r*: ahead=0. PRs base INT: nenhum.
- Sem merge tip-a-tip; sem Actions neste tick.

## Revisão 2026-11-28T00:17Z — lote H4 4f3e2990
- Merge H4 tip `4f3e2990` (228/228; inclui `f869d7dd`/`d995cbab`+).
- Build `46086470698` intacto; 1 Build tip final após terminal; sem spam.

## Revisão 2026-11-28T00:30Z — lote H4 d3423fa4
- Merge H4 tip `d3423fa4` (240/240; inclui `a0dc7492`+).
- Build `46088031631` intacto; 1 Build tip final após terminal; sem spam.

## Sync 2026-11-28T00:30Z
- Tip `39af9549` pós-merge H4 `d3423fa4`; ahead h*/r*=0 (H3 remote ausente).
- Build `46088031631` intacto; sem dispatch extra.

## Revisão multi-frente 2026-11-28T00:31:00Z
- INT tip `e437b04b` (material H4 `d3423fa4`/`39af9549`, 240/240).
- Ahead vs INT: h0/h1/h2/h3(`kernels-publication`)/h4/h5/r1/r2 = 0.
- H3 remote: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` (sem tip novo).
- PRs abertos com base na INT: nenhum.
- Sem merge `main`; sem dispatch Actions nesta revisão.

## Revisão 2026-11-28T00:44Z — lote H4 f3fa4e4a
- Merge H4 tip `f3fa4e4a` (252/252; inclui `76edca18`+).
- Build `46088031631` SUCCESS; 1 Build tip final; sem spam.


## Política user 2026-11-28T00:53:00Z — merge H4/H5 (timer + idle antecipado)
1. **Timer 15–20 min CONTINUA:** ao vencer, merge o lote de tips ready mesmo se frentes ainda estiverem ativas.
2. **Idle antecipado:** se **todas** as frentes de desenvolvimento ficarem idle **antes** do timer, merge imediato (não espera o ciclo).
3. **Nunca tip-a-tip.** Após merge: 1 Build tip final se Build anterior terminal; Build em voo intacto; sem spam.

## Revisão 2026-11-28T00:56Z — lote H4 6e6860aa (idle antecipado)
- Merge H4 tip `6e6860aa` (264/264) — cláusula 2 (todas frentes idle).
- Build `46089533286` intacto in_progress; hold 1 Build tip final; sem spam.

## Sync 2026-11-28T01:00Z
- Tip `1921eb91` (H4 `6e6860aa` 264/264 material).
- Ahead: h0–h3/h5/r1–r2=0; H4 `d5750c50` ahead=3 (hold — H4 ativa / janela <15min).
- Build `46089533286` in_progress @`52fdd2c7`; tip final pendente; sem dispatch.

## Revisão 2026-11-28T01:01Z — lote H4 8a28de68 (idle antecipado)
- Merge H4 tip `8a28de68` (268/268) — cláusula 2.
- Build `46089533286` intacto in_progress; hold 1 Build tip final; sem spam.

## Revisão 2026-11-28T01:09Z — lote H4 07d36f45 (idle antecipado)
- Merge H4 tip `07d36f45` (274/274) — cláusula 2.
- Build `46091149638` intacto in_progress; hold 1 Build tip final; sem spam.

## Revisão 2026-11-28T01:16Z — lote H4 b98768cf (idle antecipado)
- Merge H4 tip `b98768cf` (280/280) — cláusula 2.
- Build `46091149638` intacto in_progress; hold 1 Build tip final; sem spam.

## Revisão 2026-11-28T01:23Z — lote H4 e4f89cf7 (idle antecipado)
- Merge H4 tip `e4f89cf7` (286/286) — cláusula 2.
- Build `46092595525` intacto in_progress; hold 1 Build tip final; sem spam.

## Sync 2026-11-28T01:30Z
- Tip `e4ff2cff` (H4 `e4f89cf7` 286/286 material).
- Ahead: h0–h3/h5/r1–r2=0; H4 `ac03782a` ahead=6 (hold).
- Build `46092595525` in_progress @`65d2969a`; tip final pendente após terminal; sem dispatch.

## Revisão multi-frente 2026-11-28T01:31:00Z
- INT tip `9d355236` (material H4 `e4f89cf7`/`e4ff2cff`, 286/286).
- Ahead vs INT: h0/h1/h2/h3/h5/r1/r2=0; **H4 `acd1be1a` ahead=9** (CeilPow2…Gcd/Lcm + Stamp/Breadth/Register) — hold (janela/early-idle).
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Build `46092595525` in_progress; tip final pendente; sem Actions nesta revisão.

## Revisão 2026-11-28T01:31Z — lote H4 acd1be1a (idle antecipado)
- Merge H4 tip `acd1be1a` (292/292) — cláusula 2.
- Build `46092595525` intacto in_progress; hold 1 Build tip final; sem spam.

## Revisão 2026-11-28T01:39Z — lote H4 93588277 (idle antecipado)
- Merge H4 tip `93588277` (298/298) — cláusula 2.
- Build `46092595525` SUCCESS; 1 Build tip final; sem spam.
- Limpeza Actions: 250 runs apagados (pass1 228 + pass2 22); Build tip final preservado.

## Revisão 2026-11-28T01:48Z — lote H4 ebb7fe61 (idle antecipado)
- Merge H4 HEAD `ebb7fe61` (304/304; tip final; não `02c86d66`).
- Build `46094212518` intacto in_progress; hold 1 Build tip final; sem spam.

## Revisão 2026-11-28T01:54Z — lote H4 2796b301 (idle antecipado)
- Merge H4 tip `2796b301` (310/310) — cláusula 2.
- Build `46095423615` intacto in_progress; hold 1 Build tip final; sem spam.

## Revisão multi-frente 2026-11-28T02:00Z
- INT tip `a89ad754` (material H4 `2796b301`, 310/310).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo; `h3-tmx-shadow-9f77` remote ausente.
- PRs abertos com base na INT: nenhum.
- Build `46095423615` in_progress @`e07fcdbc`; tip final pendente após terminal; sem Actions nesta revisão.

## Política user 2026-11-28T02:02Z — H4 material 50% (GL/terreno)
- DenseUint32 nibble/helpers (`rejectedDuplicates*`, Half* nibble kernels, catálogo uint16) = **micro-lote**: NÃO mergear mesmo com ahead>0 / idle / timer.
- Próximos tips H4 elegíveis: **material rumo a 50%** — GL/terreno/bioma, WorldThread, multi-driver, ganho medido (GPU-03 seguinte / GPU-02 WorldThread).
- Idle/timer 3 cláusulas CONTINUAM, mas só para tips **reais/materiais** (H4 filtrado acima; H5 inalterado).
- Build tip final: só após tip material absorvido + Build anterior terminal; sem spam.

## Revisão 2026-11-28T02:14Z — H4 material 84378eb7 (idle antecipado)
- Merge H4 HEAD `84378eb7` (GlOwnerThread + FenceHarness + deferred pumpFences + terrain sketch; 318/318) — cláusula 2.
- Tip material 50% em progresso (sem claim). DenseUint32 micro absorvido sob tip material.
- Build `46096658167` intacto in_progress; hold 1 Build tip final; sem spam.

## Sync 2026-11-28T03:00Z
- Tip `132c2868` ALL GREEN. Ahead: h0–h3/h5/r1–r2=0; H4 `c624921b` ahead=2 material (Desktop GL probe em curso).

## Revisão 2026-11-28T03:00Z — H4 material m50 c624921b (idle/janela)
- Merge H4 HEAD `c624921b` (Terrain/Biome GL shaders + Desktop V probe prep) — cláusulas 1+2.
- Sem claim 50% até evidência Desktop. 1 Build tip final (tip anterior green). Sem spam.

## Revisão 2026-11-28T03:13Z — H4 material m50 889294ad (idle antecipado)
- Merge H4 HEAD `889294ad` (GL-ON fixes + gain/multi-driver evidence) — cláusula 2.
- Sem claim 50%. Build `46100835323` intacto in_progress; hold tip final; sem spam.

## Fix 2026-11-28T03:20Z — CI Sector Runtime compile
- CI Sector Runtime `46101849175` FAIL: `WorldGenerationComputeShadowVerdict::equal` → `Equal` no probe.
- Fix na INT (não editar frentes). Sem spam Build; tip final `461022` intacto.

## Revisão 2026-11-28T03:27Z — H4 material 85ab73ba (idle antecipado)
- Merge H4 HEAD `85ab73ba` (terrain GPU gain pipeline + Equal align) — cláusula 2.
- Sem claim 50%. Build `46102201604` intacto; hold tip final → HEAD após terminal; sem spam.

## Revisão 2026-11-28T03:32Z — H4 docs 8418c5f6 (idle; sem Build spam)
- Merge H4 HEAD `8418c5f6` (multi-driver path docs; code base `85ab73ba`) — cláusula 2.
- Tip docs-only: sem dispatch Build. Build `46102201604` intacto; tip final pós-terminal no HEAD.
- Desktop `gpu_faster=1` NVIDIA; 50% sem claim até 2º vendor.

## Revisão 2026-11-28T04:00Z — front-review (idle)
- INT tip `f6ada125` (H4 docs `8418c5f6` + code `85ab73ba`; tip-final Build `46103478918` SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: CI Integration `46103007335` SUCCESS @`509aaed0`; CI Sector Runtime `46103007331` SUCCESS; Build tip-final SUCCESS @`f6ada125`.
- Desktop `gpu_faster=1` NVIDIA; H4 50% sem claim (2º vendor aberto). Sem Actions nesta revisão.

## Sync 2026-11-28T04:00Z
- Tip material/docs base `f6ada125`; flow-review tip `14c13d19`. Tip-final Build `46103478918` SUCCESS @`f6ada125`.
- Ahead h0–h5/r1/r2=0. H4 idle awaiting 2º vendor (50% sem claim). Sem spam.

## Revisão 2026-11-28T04:30Z — front-review (idle)
- INT tip `77866090` (flow/sync docs sobre tip-final base `f6ada125`).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46103478918` SUCCESS @`f6ada125`; CI Int/SR SUCCESS @`509aaed0`.
- H4 idle awaiting 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Sync 2026-11-28T04:30Z
- Tip INT `27c0cdaa` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 idle awaiting 2º vendor (50% sem claim). Sem spam.

## Revisão 2026-11-28T05:00Z — front-review (idle)
- INT tip `a0b46987` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46103478918` SUCCESS @`f6ada125`; CI Int/SR SUCCESS @`509aaed0`.
- H4 idle awaiting 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Sync 2026-11-28T05:00Z
- Tip INT `94c84730` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 idle awaiting 2º vendor (50% sem claim). Sem spam.

## Sync 2026-11-28T05:30Z
- Tip INT `2a25b386` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 idle awaiting 2º vendor (50% sem claim). Sem spam.

## Revisão 2026-11-28T05:30Z — front-review (idle)
- INT tip `8ed52ea4` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46103478918` SUCCESS @`f6ada125`; CI Int/SR SUCCESS @`509aaed0`.
- H4 idle awaiting 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Sync 2026-11-28T06:00Z
- Tip INT `60136f2c` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 idle awaiting 2º vendor (50% sem claim). Sem spam.

## Revisão 2026-11-28T06:00Z — front-review (idle)
- INT tip `3d061290` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46103478918` SUCCESS @`f6ada125`; CI Int/SR SUCCESS @`509aaed0`.
- H4 idle awaiting 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Revisão 2026-11-28T06:30Z — front-review (idle)
- INT tip `90f74277` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46103478918` SUCCESS @`f6ada125`; CI Int/SR SUCCESS @`509aaed0`.
- H4 idle awaiting 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Sync 2026-11-28T06:30Z
- Tip INT `9bf2f4a7` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 idle awaiting 2º vendor (50% sem claim). Sem spam.

## Revisão 2026-11-28T07:00Z — front-review (idle)
- INT tip `866e91d7` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46103478918` SUCCESS @`f6ada125`; CI Int/SR SUCCESS @`509aaed0`.
- H4 idle awaiting 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Sync 2026-11-28T07:00Z
- Tip INT `4a650bc1` (flow/docs; tip-final base `f6ada125` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 idle awaiting 2º vendor (50% sem claim). Sem spam.

## Merge 2026-11-28T07:15Z — H4 WorldThread runtime (material)
- Merge `--no-ff` H4 `76ab0fa2` (WorldThread compute runtime pump) em INT.
- Material: GPU-02 WorldThread / WorldServerThread pump; 320/320 cloud-safe.
- Ahead pós-merge: h0–h5/r1/r2=0 (H4 absorvido).
- 50%: sem claim (2º vendor estacionado).
- Tip-final Build: 1× após prior `46103478918` SUCCESS @`f6ada125`.

## Merge 2026-11-28T07:17Z — H5 WorldThread scale adapter
- Merge `--no-ff` H5 `dc05af64` em INT (idle; tip ready).
- Build tip-final `46120464804` em voo @`191cb6e4` → hold; 1× HEAD pós-terminal.
- Ahead pós-merge: h0–h5/r1/r2=0. 50% sem claim.

## Merge 2026-11-28T07:23Z — H4 publish gate + dual-context prep (material)
- Merge `--no-ff` H4 `f7440265` em INT (idle).
- Material: PublishGate stage-only + GlDevice dual-context stubs; 323/323.
- Build tip-final `46120464804` em voo @`191cb6e4` → hold; 1× HEAD pós-terminal.
- Ahead pós-merge: h0–h5/r1/r2=0. 50% sem claim.

## Merge 2026-11-28T07:28Z — H4 prep admission→staged (material)
- Merge `--no-ff` H4 `d746256c` em INT (idle).
- Material: Admission Terrain/Biome → staged publish; 324/324.
- Build tip-final `46120464804` em voo @`191cb6e4` → hold; 1× HEAD pós-terminal.
- Ahead pós-merge: h0–h5/r1/r2=0. 50% sem claim.

## Revisão 2026-11-28T07:30Z — front-review (idle)
- INT tip `d5983159` (H4 admission→staged `d746256c` + H5/H4 WorldThread stack).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46120464804` in_progress @`191cb6e4` (hold; 1× HEAD pós-terminal);
  CI Int/SR in_progress @`d5983159`.
- H4 m50: 2º vendor estacionado; 50% sem claim. Sem Actions nesta revisão.

## Sync 2026-11-28T07:30Z
- Tip INT `457b0815` (flow/docs; material base `d5983159` H4 admission→staged).
- Ahead h0–h5/r1/r2=0. H4/H5 ativos (tips absorvidos; frentes em trabalho).
- Build `46120464804` in_progress @`191cb6e4` (Upload Artifacts); hold tip-final → 1× HEAD pós-terminal.
- 50% sem claim. Sem spam.

## Merge 2026-11-28T07:34Z — H4 dual-context Desktop harness (material)
- Merge `--no-ff` H4 `35f196c6` em INT (idle).
- Material: dual-context WorldThread Desktop harness; Desktop GL-ON PASS pendente.
- Build tip-final `46120464804` em voo @`191cb6e4` → hold; 1× HEAD pós-terminal.
- Ahead pós-merge: h0–h5/r1/r2=0. 50% sem claim.

## Merge 2026-11-28T07:35Z — H5 WorldThreadScale wiring
- Confirmado ahead H5=2 (`1fc652c5` + merge INT); H4 ahead=0.
- Merge `--no-ff` H5 `1fc652c5` em INT (idle).
- Build tip-final `46121869802` em voo @`462e2cbc` → hold; 1× HEAD pós-terminal.
- Ahead pós-merge: h0–h5/r1/r2=0. 50% sem claim.

## Merge 2026-11-28T07:44Z — H4 live publish limited + NVIDIA ledger (material)
- Merge `--no-ff` H4 `7a4d7140` em INT (idle).
- Material: limited live publish sink + criteria ledger; dual_context PASS consumido.
- Build tip-final `46121869802` em voo @`462e2cbc` → hold; 1× HEAD pós-terminal.
- Ahead pós-merge: h0–h5/r1/r2=0. 50% sem claim.

## Merge 2026-11-28T07:47Z — H4 WorldStorage standby (docs-only)
- Merge `--no-ff` H4 `3fd20f75` em INT.
- Docs-only: WorldStorage adopt not cloud-safe; H4 standby 2º vendor.
- Sem Build (tip ≠ material). Build tip-final `46121869802` intacto em voo.
- Ahead pós-merge: h0–h5/r1/r2=0. 50% sem claim.

## Sync 2026-11-28T08:00Z
- Tip INT `9683d377` (H4 docs WorldStorage standby + material stack H5/H4).
- Ahead h0–h5/r1/r2=0. H4 standby 2º vendor (50% sem claim).
- Build tip-final `46123319091` in_progress @`9683d377` (Run CMake). Sem spam.

## Revisão 2026-11-28T08:00Z — front-review (idle)
- INT tip `569306b8` (flow Sync 08:00; tip-final base `9683d377`).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46123319091` in_progress @`9683d377`; CI SR SUCCESS @`8a38889f`.
- H4 standby 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Revisão 2026-11-28T08:30Z — front-review (idle)
- INT tip `0cbaf9c8` (flow/docs; tip-final base `9683d377` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46123319091` SUCCESS @`9683d377`; CI Int/SR SUCCESS @`8a38889f`.
- H4 standby 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Sync 2026-11-28T08:30Z
- Tip INT `1318868f` (flow/docs; tip-final base `9683d377` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 standby 2º vendor (50% sem claim). Sem spam.

## Sync 2026-11-28T09:00Z
- Tip INT `c07fa194` (flow/docs; tip-final base `9683d377` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 standby 2º vendor (50% sem claim). Sem spam.

## Revisão 2026-11-28T09:00Z — front-review (idle)
- INT tip `f0516941` (flow Sync 09:00; tip-final base `9683d377` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46123319091` SUCCESS @`9683d377`; CI Int/SR SUCCESS @`8a38889f`.
- H4 standby 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Revisão 2026-11-28T09:30Z — front-review (idle)
- INT tip `a0f1e2f8` (flow/docs; tip-final base `9683d377` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46123319091` SUCCESS @`9683d377`; CI Int/SR SUCCESS @`8a38889f`.
- H4 standby 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Sync 2026-11-28T09:30Z
- Tip INT `3d867881` (flow/docs; tip-final base `9683d377` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 standby 2º vendor (50% sem claim). Sem spam.

## Sync 2026-11-28T10:00Z
- Tip INT `82b5bcc7` (flow/docs; tip-final base `9683d377` Build SUCCESS).
- Ahead h0–h5/r1/r2=0. H4 standby 2º vendor (50% sem claim). Sem spam.

## Revisão 2026-11-28T10:00Z — front-review (idle)
- INT tip `e53074bc` (flow Sync 10:00; tip-final base `9683d377` Build SUCCESS).
- Ahead vs INT: h0/h1/h2/h3/h4/h5/r1/r2=0.
- H3: `cursor/h3-kernels-publication-9f77` @ `3bdf1927` sem tip novo.
- PRs abertos com base na INT: nenhum.
- Gates: Build tip-final `46123319091` SUCCESS @`9683d377`; CI Int/SR SUCCESS @`8a38889f`.
- H4 standby 2º vendor (50% sem claim). Sem Actions nesta revisão.

## Política 2026-11-28T10:00Z — anti-loop docs (material)
- Sync / Front-review com ahead h*/r*=0 e tip-final Build SUCCESS: **não** push tip só-docs.
- Atualizar só `store/integration.md` local nesses ticks.
- Push docs no INT somente se houver mudança material de política ou merge de código.

## Revisão 2026-11-28T20:02Z — front-review (material absorvido; tip-final HOLD)
- INT tip `fe593d31` (H3 m75 #16/`028d5d99` + #17/`b38eae7f`; H1 m75 `50b281eb`; H0 VAL-02 #18/`19549be3`; governor fix `154d7192`).
- Ahead vs INT: h1/h2/h3/h4/r1/r2=0; h0=1 (só merge GH `c6f10101` de #18 — conteúdo `19549be3` já in); **h5=3 HOLD**.
- H3: `cursor/h3-kernels-publication-9f77` @ `b38eae7f` (m75 + MD-D/IO-D/E; claim75=false) — absorvido.
- PRs abertos com base na INT: nenhum. (PR #8 H1 e #6 H2 baseiam `main`, tips já in INT.)
- Gates: tip-final `46183824393` **in_progress** @`59c0e90a` (H3 m75); HEAD avançou → sem 2º Build até terminal → 1 Build @HEAD final. `461826` failure (governor braces) corrigido em `154d7192`.
- H5: **HOLD** (claim/liberation pending). Sem Actions disparadas nesta revisão. Sem spam tips-docs.

## Revisão 2026-11-28T21:33Z — front-review (claims m75 absorvidos; idle material)

- INT tip `5b638106` — programa **62,8%** (123/196). Tip-final Build `46188551978` SUCCESS @`09dbcfe3`.
- Claims docs-only absorvidos (sem Build): H4 `e6a5992b`, H2 `2eaf6047`, H1 `e34469be`, R1 `4a61dce7`, H5 `a63726f1` (+ lote H3 `528785b6` / R2 `72fdbbab` anteriores).
- Ahead vs INT (SHAs tip; conteúdo claim já in INT): H0=1 tree-vazio; H1/H2/H5/R1=1 docs; H4=2 docs; H3=3 (claim+micro expects); R2=1 tip **stale** `d11acd42` (não merge — INT `09dbcfe3` superior).
- Material seguro pendente: **0**. Conflitos worktree: **0**. PRs base INT abertos: **nenhum**.
- H3: `cursor/h3-kernels-publication-9f77` @ `528785b6` — claim75 absorvido; source bridge/unload idêntico; residual test expect não urgente.
- H4/H5: m75 Desktop §6 / gaps PASS @`09dbcfe3`; GPU-01…05 **75%**. HOLD off. Sem Actions nesta revisão.


## Revisão 2026-11-28T22:06Z — front-review (lote m100 absorvido; tip-final in_progress)

- INT tip `506b9996` — programa **67,9%** (133/196); aceitação integral **8/49** (H4×4 + GPU-05 + R2×3).
- Lote material absorvido cirurgicamente (não tip-a-tip): H1 `65411a23`, H2 `ac2f67bd`, H3 `ebda0002` (branch `cursor/h3-m100-kernels-cb55`), H4 `7fb1a55c`, H5 `46db51bb`, R1 `44d2cfbc`, R2 OpsM100 `05a6d83b`/`264ef719`, H0 docs CLAIM50 `724c038b`.
- Ahead vs INT (história tip; **conteúdo source já in** — blobs chave SAME): H1/H2/H5/R1=2; H3=1; H4=3; R2=3. Wholesale merge **não** — tips atrás de INT.
- R2: tip inclui `d11acd42` OpsM75 regressivo → **não merge** OpsM75; só OpsM100 absorvido.
- Marcos: H4 **100%**; R2 **100%**; GPU-05 **100%**; H0 VAL-01/02 **50%**; H1/H2/H3/R1 **75%** (claim100=false até CI).
- PRs base INT: #25 H3 m100, #27 R2 CLAIM100, #28 R1 m100 — veredito: **conteúdo absorvido em `506b9996`**; pode fechar após tip-final/CI. #29 H0 base `h0-foundations`. #8/#26 base `main` (fora do fluxo INT).
- Gates: tip-final Build `46194873647` **in_progress** @`506b9996` (windows=true, 1× ciclo); CI Sector Runtime `46194862756` **in_progress**. Sem Actions disparadas nesta revisão.
- `cursor/h3-kernels-9f77` remote MISSING; H3 ativa = `cursor/h3-m100-kernels-cb55`.

## Revisão 2026-11-28T23:00Z — front-review (H5 m50 absorvido; tip-final in_progress)

- INT tip `77f97c80` — programa **93,9%** (184/196). H0–H4/R1/R2/GPU-05 claim100; H5 VAL/MOD **50%**.
- Material: H5 tip `be3521c0` absorvido (VAL-03/04/05+MOD-02/03/04 →50%; `WorldGenerationH5M50ContractsTest`). Source tip↔INT diff vazio.
- Ahead vs INT (história tip; conteúdo já in salvo drift CMake): H0=1; H1/H2/H3=3; H4/H5/R1=4; R2=3. **Sem lote material novo** — tip-a-tip proibido.
- H3: `cursor/h3-kernels-publication-9f77` @ `528785b6` — sem tip novo; claim100 já no painel INT.
- H5 m75: **liberado** pós-absorb m50 confirmado.
- PRs base INT: #25 H3 m100 kernels, #27 R2 CLAIM100, #28 R1 m100 (CONFLICTING), #30 H3 CLAIM100 — veredito: **conteúdo absorvido**; pode fechar (não merge wholesale).
- R2: tip ainda carrega `d11acd42` OpsM75 stale → **não merge** OpsM75.
- Gates: tip-final Build `46199484228` **in_progress** @`77f97c80` (windows=true, 1× ciclo). Sem Actions disparadas nesta revisão.

## Revisão 2026-11-28T23:30Z — front-review (painel 100%; tip-final m75+m100 in_progress)

- INT tip `7a5baf20` — programa **100%** (196/196) painel cloud-safe. H0–H5/R1/R2 claim100.
- Material H5 absorvido: m50 `be3521c0`→`77f97c80`, m75 `ddac6c68`→`39f6112d`, m100 `0aa45b03`→`ae52e22b`; ctest register H5M* `7a5baf20`.
- Ahead vs INT (história tip; conteúdo source já in salvo drift CMake): H0=1; H1/H2/H3=3; H4/R1=4; H5=8; R2=3. **Sem lote material novo** — tip-a-tip proibido.
- H3: `cursor/h3-kernels-publication-9f77` @ `528785b6` — sem tip novo.
- R2: `d11acd42` OpsM75 stale → **não merge**.
- PRs base INT abertos: **nenhum**.
- Gates: tip-final m50 `46199484228` SUCCESS (OT-61 fechado); tip-final m75+m100 `46201244058` @`7a5baf20` **in_progress** (H5M75/H5M100 + OT-62/63). Sem Actions nesta revisão.

## Revisão 2026-11-29T00:04Z — front-review (residual m25 absorvido; tip-final HOLD)

- INT tip **`4cea165c`** — painel cloud-safe **196/196** intacto; eixo residual §2 em andamento.
- Lote residual absorvido (cirúrgico, sem tip-final): H2 STR-D `cf0b38f1`→`0e0485ad`; H4 GPU live m25 `a2dd8634`→`503c1d96`; R2 persist-config `18ef692b`→`f74a6b31`; R1 BR-01 `265216a2`→`4cea165c`.
- Ahead vs INT (história tip; conteúdo residual já in): H0=1 (sem STR-A/B/C ainda); H1=3; H2=4; H3=3; H4=5; H5=8; R1=4; R2=3. **Sem lote material novo** além do já absorvido.
- H0: tip streaming-real STR-A/B/C **ainda esperado** → tip-final **HOLD**.
- H3: `cursor/h3-kernels-publication-9f77` @ `528785b6` — sem tip novo.
- R2 `*-9f77`: `d11acd42` OpsM75 stale → **não merge**; tip persist m25 já in INT via PR#36.
- PRs base INT: #36/#37 **CLOSED** após absorb; #35 H2 base `main` CLOSED. Abertos base INT: **nenhum**.
- Gates: tip-final cloud-safe `46201244058` SUCCESS; tip-final residual **HOLD** (sem Actions nesta revisão).

## Revisão 2026-11-29T00:30Z — front-review (H0 STR + lote residual; tip-final in_progress)

- INT HEAD **`67d0144b`**; tip-final base **`8d12292d`**. Painel cloud-safe **196/196** intacto.
- Lote residual absorvido desde 00:04: H3 Clang `bf5740e9`→`9aaed5ec`; H5 MOD-02 `7a6dc982`→`a6c82775`; H1 FakeStorage `76fe87b0`→`4bb932c4`; R1 BR-02/03 `e5e3f451`/`d7dad6e8`→`490ba9e3`/`83e9b687`; **H0 STR-A/B/C** `f1eedef3`→`8d12292d`; R2 persist m50 `ec44050e`→`67d0144b` (pós tip-final HEAD).
- Ahead vs INT (história `*-9f77`; conteúdo já in): H0=1; H1=3; H2=4; H3=3; H4=5; H5=10; R1=4; R2=3. **Sem lote material novo**.
- H3: `cursor/h3-kernels-publication-9f77` @ `528785b6` — sem tip novo (Clang tip via branch dedicada, já in INT).
- R2: `d11acd42` OpsM75 stale → **não merge**.
- PRs base INT abertos: **nenhum** (#38–#43 fechados/absorvidos).
- Gates: tip-final residual Build **`46205308556`** **in_progress** @`8d12292d` (windows=true). Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T00:45Z — tip-final R2 m50 SUCCESS; Clang in_progress

- INT HEAD **`2059decd`** (claim H0 streaming-real m25 docs `44430724`); tip-final material base **`76749573`**.
- Tip-final Build **`46206868117`** → **SUCCESS** @`76749573` (cobre R2 persist-config m50 `67d0144b` + flow).
- Tip-final anterior residual STR **`46205308556`** SUCCESS @`8d12292d`.
- CI Linux Clang **`46207046143`** @`76749573` — **in_progress** (opt-in; não tip-final).
- PRs base INT: claim #45 absorvido; abertos **nenhum**. Sem Actions novas nesta revisão.

## Revisão 2026-11-29T01:00Z — front-review (lote Decode/STR-D2; tip-final + Clang)

- INT HEAD **`5873fa51`** (H1 DecodePromotion glue). Painel cloud-safe **196/196**.
- Lote pós-`76749573` absorvido: R2 peer-sync · H5 VAL-STR · R1 Snapshot↔installedSectors · H4 GPU live claim docs · H1 Terrain · H0 STR-D2 `835a00a3` · H1 Decode glue `5873fa51`.
- Ahead vs INT (história `*-9f77`; conteúdo já in): H0=1; H1=3; H2=4; H3=3; H4=6; H5=14; R1=4; R2=3. **Sem lote material novo**.
- H3: `cursor/h3-kernels-publication-9f77` @ `528785b6` — sem tip novo; CI Clang C6 **`46207046143` SUCCESS**; claim `clang_ci_m25` **aguardar tip**.
- R2: `d11acd42` OpsM75 stale → **não merge**.
- PRs base INT abertos: **nenhum**.
- Gates: tip-final **`46208350888`** **in_progress** @`835a00a3`; re-tip-final @`5873fa51` **HOLD** até SUCCESS. Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T01:10Z — re-tip-final Decode+clang claim

- Tip-final **`46208350888` SUCCESS** @`835a00a3`.
- INT HEAD **`4f9984f6`** (H1 DecodePromotion glue + H3 clang_ci_m25 claim docs).
- Re-tip-final Build **`46209874328`** **queued** @`4f9984f6` (windows=true).
- PRs base INT: #51 absorvido; abertos **nenhum**.

## Revisão 2026-11-29T01:30Z — front-review (L14/BR-05 lote; tip-final in_progress)

- INT HEAD **`73bb3b16`**. Painel cloud-safe **196/196**.
- Lote pós-`4f9984f6` absorvido: R2 FakePeer N=3 · R1 interest→LoadShadow · BR-05-H FakeWST · H4 L14 feeder pump.
- Ahead vs INT (história `*-9f77`; conteúdo já in): H0=1; H1=3; H2=4; H3=3; H4=7; H5=15; R1=4; R2=3. **Sem lote material novo**.
- H3: `528785b6` — sem tip novo; claim clang_ci_m25 já in INT.
- R2: `d11acd42` OpsM75 stale → **não merge**.
- PRs base INT abertos: **nenhum**.
- Gates: tip-final **`46211175165`** **in_progress** @`73bb3b16`. Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T02:00Z — front-review + tip-final SUCCESS

- INT HEAD **`22017b7e`** (flow); tip-final material **`73bb3b16`**.
- Tip-final Build **`46211175165` SUCCESS** @`73bb3b16` (L14 + BR-05 + G3/P3).
- Ahead vs INT (história `*-9f77`; conteúdo já in): H0=1; H1=3; H2=4; H3=3; H4=7; H5=15; R1=4; R2=3. **Sem lote material novo**.
- H3: `528785b6` — sem tip novo.
- R2: `d11acd42` OpsM75 stale → **não merge**.
- PRs base INT abertos: **nenhum**.
- Gates: tip-final residual lote SUCCESS. Sem Actions disparadas nesta revisão. Sem retarget Programs / DenseUint32.

## Revisão 2026-11-29T02:30Z — front-review (L7-D tip-final in_progress)

- INT HEAD **`a0a2fd29`** (H4 L7-D Equal→stage→live install). Painel cloud-safe **196/196**.
- Ahead vs INT (história `*-9f77`; L7-D conteúdo já in): H0=1; H1=3; H2=4; H3=3; H4=8; H5=16; R1=4; R2=3. **Sem lote material novo**.
- H3: `528785b6` — sem tip novo.
- R2: `d11acd42` OpsM75 stale → **não merge**.
- PRs base INT abertos: **nenhum**.
- Gates: tip-final **`46215173342`** **in_progress** @`a0a2fd29` (Win Run CMake). Desktop L7-D sample HOLD até SUCCESS. Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T03:30Z — front-review (lote H3/R2; tip-final + Desktop FAIL)

- INT HEAD **`cc3e8619`** (#60 LiveDeferred sandbox + #61 V3 probe). Painel cloud-safe **196/196**.
- Tip-final **`46221306988`** **in_progress** @`cc3e8619`. Tip-final anterior `46220070200` SUCCESS @`64a77b7b`.
- Desktop BR-05 re-GO **FAIL** JsonException → R1 tip fix aguardado.
- Ahead vs INT (história `*-9f77`): H0=1; H1=3; H2=4; H3=3; H4=8; H5=22; R1=4; R2=3. **Sem lote material novo** além fila R1 fix.
- PRs base INT abertos: **nenhum**.
- Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T04:00Z — front-review (bool-null absorb; tip-final in_progress)

- INT HEAD **`af659805`** (R1 #62 BR-05 bool-from-null). Painel cloud-safe **196/196**.
- Tip-final anterior `46221306988` SUCCESS @`cc3e8619`. Tip-final corrente **`46222722982`** **in_progress** @`af659805`.
- Ahead vs INT (história `*-9f77`; conteúdo tipável já in): H0=1; H1=3; H2=4; H3=`h3-kernels-publication-9f77`=3; H4=8; H5=22; R1=4; R2=3. **Sem lote material novo**.
- H3: tip `528785b6` — sem tip novo (claims históricos).
- H5: tip `7a941d4e` — sync INT standby docs; sem tip material novo.
- R2: `d11acd42` OpsM75 stale → **não merge**.
- PRs base INT abertos: **nenhum** (#62 closed-after-int-absorb).
- Gates: tip-final bool-null em curso → Desktop re-GO BR-05 no SUCCESS. Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T04:30Z — front-review (#63/#66 in; tip-final #63 in flight)

- INT HEAD **`8dd45fdb`** (#63 LuaRoot bool + #66 V1 harness crash). Painel cloud-safe **196/196**.
- Tip-final **`46224389058`** **in_progress** @`2abe8fef` (#63). Pós-SUCCESS → 1 tip-final @`8dd45fdb` → Desktop re-GO.
- Ahead vs INT (história `*-9f77`; sem lote material novo tipável nas frentes canônicas): H0=1; H1=3; H2=4; H3=3; H4=8; H5=22; R1=4; R2=3.
- H3: tip `528785b6` — sem tip novo na `*-9f77`; PR #65 OS-WS **HOLD** (CI green) até pós Desktop re-GO @`8dd45fdb`.
- PRs base INT abertos: **#64** H1 G-LIVE + **#65** H3 OS-WS — veredito **HOLD** (lote pós re-GO).
- R2: `d11acd42` OpsM75 stale → **não merge**.
- Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T05:00Z — front-review (tip-final #66 SUCCESS; Desktop re-GO)

- INT HEAD **`8087fd32`** (#63+#66 + flow). Painel cloud-safe **196/196**.
- Tip-final **`46225765710` SUCCESS** @`8087fd32`. All-DevOnly **`15295509108`**. Desktop re-GO BR-05 **em curso**.
- Ahead vs INT (história `*-9f77`; sem lote material novo nas canônicas): H0=1; H1=3; H2=4; H3=3; H4=8; H5=22; R1=4; R2=3.
- PRs base INT: **#64** + **#65** — veredito **HOLD** até sample Desktop consumir artifact; depois lote → 1 tip-final.
- H3: `528785b6` — sem tip novo na `*-9f77`; OS-WS via #65 HOLD.
- R2: `d11acd42` stale → **não merge**.
- Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T05:05Z — sync (lote #64/#65 tip-final; H4 M50-D HOLD)

- INT HEAD **`542d4e2f`** (#64 G-LIVE + #65 OS-WS). Painel cloud-safe **196/196**.
- Tip-final **`46227375973`** **in_progress** @`542d4e2f` (Run CMake).
- H4 tip **`a7075092`** M50-D H5-A — **HOLD** até tip-final SUCCESS → absorb → 1 tip-final.
- Ahead vs INT: H0=1; H1=3; H2=4; H3=3; H4=9 (`a7075092`); H5=22; R1=4; R2=3. Sem outro lote material tipável além H4 HOLD.
- Conflitos wholesale `*-9f77`→INT irrelevantes (INT cherry-pick). H5/H0 clean.
- PRs base INT abertos: **nenhum** (#64/#65 closed-after-int-absorb).
- Sem Actions nesta revisão.

## Revisão 2026-11-29T05:30Z — front-review (H4 M50-D tip-final; H1 T3 HOLD)

- INT HEAD **`7e8f5d4d`** (H4 M50-D H5-A log lines OT-119). Painel cloud-safe **196/196**.
- Tip-final **`46228811830`** **in_progress** @`7e8f5d4d` (Run CMake) → Desktop M50-D no SUCCESS.
- Tip-final anterior `46227375973` SUCCESS @`542d4e2f` — Desktop H3 **PASS**; H1 sample em curso/seguinte.
- Ahead vs INT (história): H0=1; H1=3; H2=4; H3=3; H4=9 (tip `a7075092` conteúdo já in); H5=22; R1=4; R2=3.
- H1 T3 G-LIVE CLI: tip em curso — **HOLD absorb** até tip-final SUCCESS; depois lote → 1 tip-final.
- PRs base INT abertos: **nenhum**.
- R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T06:00Z — front-review (G2 FAIL; #68 OOB fix HOLD CI)

- INT HEAD **`82d3b3e7`** (#67 G-LIVE T3 probe). Tip-final `46230119746` SUCCESS · All-DevOnly `15297594045`.
- Desktop G2 **FAIL** `RefusedApplyFailed` (sector OOB `{2,3}` vs scratch 64×64). RCA store H1.
- PR base INT **#68** `afe0c9e0` — veredito **HOLD** até CI green → absorb → 1 tip-final → Desktop G2 re-sample.
- Ahead vs INT (história): H0=1; H1=3; H2=4; H3=3; H4=9; H5=22; R1=4; R2=3. Sem outro lote material.
- R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T06:30Z — front-review (G2 PASS; H1 G-LIVE claimed; idle)

- INT HEAD **`b9fe89fd`** (#68 OOB apply bounds). Tip-final `46232141872` SUCCESS · All-DevOnly `15298352929`.
- Desktop G2 **PASS pleno**. H1 G-LIVE **claimed**. Ciclo Build **fechado**.
- Ahead vs INT (história `*-9f77`; sem lote material novo tipável): H0=1; H1=3; H2=4; H3=3; H4=9; H5=22; R1=4; R2=3.
- PRs base INT abertos: **nenhum**.
- Watch tips materiais; sem tip só-docs; sem Build sem lote. R2 `d11acd42` stale → **não merge**.
- Sem Actions nesta revisão.

## Revisão 2026-11-29T07:00Z — front-review (H4 L5 tip-final in_progress)

- INT HEAD **`488fdc2d`** (#69 L5 ServerTileMaterialize→LiveInstall). Painel cloud-safe **196/196**.
- Tip-final **`46235666098`** **in_progress** @`488fdc2d` (Run CMake). All-DevOnly pending.
- Ahead vs INT (história; sem lote material novo): H0=1; H1=3; H2=4; H3=3; H4=9; H5=22; R1=4; R2=3.
- PRs base INT abertos: **nenhum**.
- Sem tip só-docs; sem 2º Build. R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T07:30Z — front-review (L5 tip-final SUCCESS; lote #70+#71 HOLD)

- INT HEAD **`92962210`** (flow); tip-final material L5 **`488fdc2d`** / run `46235666098` SUCCESS · All-DevOnly `15300507022` · Desktop GO L5.
- PRs base INT: **#70** H0 ST-B/C `ac08e0cb` (CI SUCCESS) + **#71** H5 TD-01 `3f55120f` (CI IN_PROGRESS) — veredito **HOLD lote** até #71 green → absorb → 1 tip-final.
- Ahead vs INT (história): H0=1; H1=3; H2=4; H3=3; H4=9; H5=22; R1=4; R2=3.
- Sem Build intermediário. R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T08:00Z — front-review (lote #70+#71 tip-final SUCCESS; idle)

- INT HEAD **`2a642589`** (#70 H0 ST-B/C + #71 H5 TD-01). Tip-final **`46239317279`** SUCCESS · All-DevOnly **`15301358466`** · Installer `15301932101` · Desktop GO Instalaveis-`2a642589`.
- PRs #70/#71 **closed-after-int-absorb**. PRs base INT abertos: **nenhum**.
- Ahead vs INT (história `*-9f77`; conteúdo tipável já absorvido / claim-docs): H0=1; H1=3; H2=4; H3=`h3-kernels-publication-9f77` tip `528785b6` ahead=3 (claims/CI-fix); H4=9; H5=22; R1=4; R2=3.
- Sem lote material novo. Sem tip só-docs; sem Build. R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T08:30Z — front-review (TD-02 tip-final SUCCESS; idle)

- INT HEAD **`10bec7fa`** (#72 H5 TD-02 diag cite ↔ DeliveryMetrics). Tip-final **`46241895712`** SUCCESS · All-DevOnly **`15302771107`** · Installer `15302493971` · Desktop GO Instalaveis-`10bec7fa`.
- PR #72 **closed-after-int-absorb**. PRs base INT abertos: **nenhum**.
- Ahead vs INT (história; tipável já absorvido / claim-docs): H0=1; H1=3; H2=4; H3=`528785b6` ahead=3; H4=9; H5=22; R1=4; R2=3.
- Sem lote material novo. Sem tip só-docs; sem Build. R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Nota 2026-11-29T08:37Z — ciclo TD-02 fechado; política H5 TD-03

- Tip-final **`46241895712`** @`10bec7fa` SUCCESS · All-DevOnly `15302771107` · Desktop expand **OK**. Ciclo **fechado** — sem Build extra.
- **GO H5 TD-03** (Linux Tracy diag CI). Quando PR material chegar: absorb em lote conforme política.
- Tip-final Windows (`build.yml` windows=true) **somente** se o delta mudar instalador/artefato Windows; se o tip for só workflow/Linux CI → absorb **sem** tip-final Windows.
- PRs base INT: nenhum. Idle até tip TD-03. Sem Actions nesta nota.

## Revisão 2026-11-29T09:00Z — front-review (#73 TD-03 HOLD CI)

- INT HEAD **`a2b0bf50`** (nota política TD-03). Tip-final material anterior `46241895712` @`10bec7fa` SUCCESS · Desktop expand OK.
- PR base INT **#73** H5 TD-03 `bfea6606` (tip `dad9ca7f`) — veredito **HOLD** até Linux Tracy verde (GL-compute já SUCCESS). Depois absorb **sem** tip-final Windows.
- Ahead vs INT (história): H0=1; H1=3; H2=4; H3=3; H4=9; H5=22; R1=4; R2=3.
- Sem tip só-docs; sem Build. R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T09:30Z — front-review (#73 TD-03 fix HOLD CI)

- INT HEAD **`7c924a73`**. Material tip-final anterior @`10bec7fa` SUCCESS.
- PR **#73** HEAD **`6642bb37`** (fix ZoneNamedN/`__LINE__` pós FAIL ScopedZone). Linux Tracy `46245997416` **IN_PROGRESS**; Sector `46245997429` + GL-compute **SUCCESS**.
- Veredito **HOLD** → absorb sem tip-final Windows quando Tracy verde.
- Ahead vs INT: H0=1; H1=3; H2=4; H3=3; H4=9; H5=22; R1=4; R2=3 (já absorvido/claim).
- Sem Build. R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T10:00Z — front-review (#73 Tracy HOLD; tipável=none)

- INT HEAD **`8f897b37`**. Material tip-final @`10bec7fa` SUCCESS · Desktop expand OK.
- PR **#73** HEAD **`563d1644`** — Linux Tracy `46248856874` **IN_PROGRESS**; GL SUCCESS. Veredito **HOLD** → absorb sem tip-final Windows.
- Ahead vs INT: H0=1; H1=3; H2=4; H3=3; H4=9; H5=22; R1=4; R2=3 (já absorvido/claim). ST-E **PENDING_PIN**; tipável=**none**.
- Sem Build. R2 `d11acd42` stale → **não merge**. Sem Actions nesta revisão.

## Revisão 2026-11-29T18:00Z — front-review / sync horário (#80 Tip C HOLD Tracy)

- INT HEAD **`28dcffe0`** (P2; #77+#78+#79 in). Tip-final L5-WS `46286681716` SUCCESS · Desktop adopt OK · L5-WS A…E PASS · H4 residual claimed.
- PR base INT **#80** Tip C `8f50dcf5` — Win `46289246053` **SUCCESS**; Linux Tracy `46289246047` **IN_PROGRESS** (step8 Configure/Build desde 17:23:19Z). Veredito **HOLD** → absorb → 1 tip-final `windows=true tracy=true` (TD-05 ciclo2).
- Ahead vs INT: H0=1 (empty); H1/H2/H3/H4/R1/R2=0 (=INT); H5=22 docs/sync; Tip C=1 material (2 test files). Cross-edit progress/checklist: **none**.
- Tipável residual: só #80 (HOLD CI). Sem tip só-docs. Sem tip-final até absorb. Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T18:30Z — front-review (tip-final ciclo2 Tracy in flight)

- INT HEAD **`a044b02d`** (absorb #80 Tip C). Tip-final **`46293164751`** **in_progress** (`windows=true tracy=true`) — Create Installer pós Upload Tracy client/server.
- PRs base INT abertos: **nenhum** (#80 MERGED). Tipável residual: **none** (H5 docs-only IGNORAR).
- Ahead: H0=1 empty; H1/H4/R1 behind 3 (=pré tip-final docs/absorb); H2/H3/R2/TipC=`a044b02d`; H5=22 docs.
- Sem tip só-docs; sem 2º Build; sem Actions disparadas nesta revisão. SUCCESS tip-final → GO Desktop Tracy adopt.

## Revisão 2026-11-29T19:00Z — front-review (#81 G1 Win green; Tracy in flight)

- INT HEAD **`6eb676bd`** (docs); material pin tip-final **`a044b02d`**. Tip-final Tracy `46293164751` SUCCESS · Desktop adopt+sample technical PASS (Z1=0 boot-only).
- PR **#81** H0 G1 `@4eef84e8` — Win Sector **SUCCESS**; Linux Tracy **IN_PROGRESS**. Veredito **pre-arm absorb** no Tracy green → depois **GO H1 push G2**. Sem tip-final auto.
- H5 ahead=22 docs-only IGNORAR. Cross-edit progress: none tipável. Tracy Client packaging gap probes anotado (próximo tip-final tracy).
- Sem Actions disparadas nesta revisão.

## Revisão 2026-11-29T23:00Z — front-review (Tip D COMPLETE; tip-final 1× in flight)

- INT HEAD **`0fa8714f`** (Tip D2 absorb; P_final tip-final). Tip D lote D0#85+D1#86+D2#87 **COMPLETE**.
- Tip-final **`46320575918`** **in_progress** @`0fa8714f` (`windows=true tracy=true`) — step 8 `Run CMake with Tracy`. **Sem 2º Build.**
- PRs base INT abertos: **nenhum**.
- Ahead vs INT (`*-9f77`): H0=1 empty/orphan; H1=0 behind15; H2/R1/R2=**synced** `0fa8714f`; H3 behind3; H4 behind6; H5=22 docs-claim **IGNORAR**. Tipável material src: **none**.
- Conflitos merge-tree vs INT: **todos 0**. Sem tip só-docs absorb. R2 `d11acd42` stale → **não merge**. Sem Actions disparadas nesta revisão.
- Pós-green tip-final → GO Desktop adopt + V1–V7.
