# WT reestrutura · W5/P4 kickoff — sim-owners + Object allowlist

**Branch tippable:** `cursor/wt-p4-sim-owners-allowlist-bbcc`  
**Base INT:** `@2762d749` (P3b absorvido) · **¬tipFIRE** · DenseUint32 **OFF** · Cap **KEEP** · ¬CreateAgent  
**Planos:** agent-store `docs/plano-entity-update-setorial.md` §P4 · `docs/plano-worldthread-reestrutura.md` W5  
**Pré-req:** P3b [`wt-p3b-local-world-api.md`](wt-p3b-local-world-api.md) · P0 LIVE `network_router` = **M7 fora**

## Objetivo

Primeiro tip P4: modo `regionalSim`, allowlist de Objects **baratos/seguros**, e
prova NoAssets de **≥2 sim-owners** a tickarem descritores allowlisted via
`LocalWorldApi` (sem `World*`), em paralelo.

## Entrega

| Artefato | Papel |
| --- | --- |
| `source/game/StarRegionalSim.hpp` | `RegionalSimMode` · config JSON · `ObjectSimAllowlist` · router · `SimOwnerObjectTickHarness` |
| `source/test/regional_sim_p4_test.cpp` | NoAssets `RegionalSimP4Test.*` |
| Este doc | PASS / residual / config |

## Config (`worldThreading`)

```json
{
  "regionalSim": "off",
  "objectSimAllowlist": [],
  "regionalSimIntentCap": 64
}
```

| Valor | Comportamento |
| --- | --- |
| `off` (default) | Legado: tudo na WT (I6) — idêntico ao tip pré-P4 |
| `shadow` | Classifica allowlist / métricas; update vivo ainda WT |
| `on` | Descritores allowlisted admitidos aos owners (harness); **Lua Object::update vivo ainda residual WT** até wiring LocalWorldView |

## Allowlist vs denylist

- **Allowlist:** nomes explícitos em `objectSimAllowlist` (P0-driven; ¬“todas as lights”).
- **Hard deny (sempre):** `network_router`, `isn_*`, `fu_*` power/battery/solar/… (M7) — mesmo se listados.
- P0 LIVE offender `network_router` → **¬P4** (fica WT / futuro P7).

## Critério PASS (kickoff)

| # | Critério | Como |
| ---: | --- | --- |
| 1 | Default `off` ≡ path legado | Config + teste OffMode |
| 2 | Hard deny M7 / `network_router` | Teste |
| 3 | ≥2 owners paralelos tickam allowlisted via LocalWorldView | `ParallelOwnersTick…` |
| 4 | Zero `World*` no harness | Só `LocalWorldView` / intents |
| 5 | DenseUint32 OFF · ¬tipFIRE | Processo |

## Residual (próximo tip)

- Bindings Lua `world.*` → `LocalWorldView` no owner.
- Skip `Object::update` na WT para allowlist quando `regionalSim=on`.
- Pizza Objects WT ↓ medida LIVE (A3) após Build.
- P3 REG-04 handoff vivo (tracking) em paralelo se ainda gap.

## One-liner

> P4 kickoff: `regionalSim` + allowlist (¬M7) + ≥2 owners LocalWorldApi parallel · live Lua offload residual · ¬tipFIRE.
