# WT reestrutura · W0/W1 (=P0) instrumentação

**Branch:** `cursor/wt-reestrutura-p0-instr-bbcc`  
**Quando:** 2026-12-06 · ¬tipFIRE · DenseUint32 OFF · ¬CreateAgent  
**Planos:** agent-store `docs/plano-worldthread-reestrutura.md` · `docs/plano-entity-update-setorial.md` P0

## W0 — Baseline congelada (tip `@7e233858`)

Fonte: `pie4-perf-snapshot.json` (Arrowspear idle, pizza PASS).

| Grandeza | Valor |
| --- | ---: |
| Budget (`ServerGlobalTimestep`) | ≈16,7 ms |
| Busy médio | ≈14,2 ms |
| Idle médio | ≈4,4 ms |
| Objects (janela) | ≈52% · ≈9,7 ms do busy |
| Gen queue / overdue | 0 / 0 |
| Peak busy | ≈311 ms |
| Meta R1 | 2× carga no **mesmo** wall-time · ¬R2 |

## W1 / P0 — O que este tip entrega

| Item | Estado |
| --- | --- |
| (a) Tracy `Object script` / `Object update` | Já instrumentado no tip; captura Desktop = método PASS |
| (b) Top-N slow Objects nome+id | **Novo:** snapshot + HUD + `perf.snapshot` |
| (c) Mapa objectName→type/scripts | Desktop: cruzar `slowObjects[].name` com `entities.query` / assets |
| (d) Checklist puro vs world-touching | Tabela abaixo (M2–M7) |

### API

- `/debug` + `/debug perf` → top offender no texto do painel.  
- MCP `perf.snapshot` com `include:["overlay"]` e overlay já ativo → campos:
  - `slowObjectUpdates`, `slowNpcUpdates`
  - `slowObjects[]`: `{entityId,name,maxMilliseconds,totalMilliseconds,hits}`

Rollback: desligar `/debug perf` (sem top-N clocks extras além do detalhado já existente).

## Checklist classificação (PASS P0)

| Classe | Critério | Próximo |
| --- | --- | --- |
| M2 low-touch | Sem `World*` mutável / sem wire; custo P0 baixo–médio | Candidato P4 |
| M3 farmable/container local | Stage/age local; spawn via intenção | P5 |
| M4 NPC path-dominated | Path A* | P1 |
| M5 NPC Lua gated | Callbacks fora do update | P6 |
| M6 monster/vehicle/stagehand | Contrato por tipo | P8 |
| M7 FU/ISN power | Rede cross-sector | P7 (¬P4) |

**Puro vs world-touching:** puro = update local (anim/light/timer) sem query/spawn/wire; world-touching = qualquer API mundo mutável ou remoto.

## Critério PASS (W0/W1)

| # | Critério | Como |
| ---: | --- | --- |
| 1 | Build + `world_performance_slow_object_test` | CI / local game_tests |
| 2 | LIVE: `slowObjects` nomeia ≥1 offender sob `/debug perf` na base Arrowspear **ou** documenta zero slow se janela limpa | Desktop A3 |
| 3 | Relatório top offenders + classe M2–M7 (mesmo que provisório) | Stamp Desktop |
| 4 | Idle FPS ¬regressão grosseira vs `@7e233858` com HUD off | Desktop |
| 5 | DenseUint32 OFF · ¬tip-final | Processo |

## Fora deste tip

Ownership entity, sim-owners, GPU entity, tipFIRE, CreateAgent.
