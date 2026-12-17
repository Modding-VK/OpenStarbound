# WT reestrutura · W4/P3b — Local World API (gate)

**Branch tippable:** `cursor/wt-p3b-local-world-api-bbcc`  
**Base INT:** `@d11e3aeb` · **¬tipFIRE** · DenseUint32 **OFF** · Cap **KEEP** · ¬CreateAgent  
**Planos:** agent-store `docs/plano-entity-update-setorial.md` §P3b · `docs/plano-worldthread-reestrutura.md` W4

## Objetivo

Contrato C++ (e checklist Lua) para o que um Object/NPC no **sim-owner** pode
ler/escrever **sem** `World*` vivo. Gate duro: **¬P4** (tick off-WT) sem P3b PASS.

## Entrega deste tip

| Artefato | Papel |
| --- | --- |
| `source/game/StarLocalWorldApi.hpp` | Catálogo Allow / Deny / IntentHop · `LocalWorldView` · `FakeLocalWorldView` · `LocalWorldIntentQueue` |
| `source/test/local_world_api_test.cpp` | Suite NoAssets (`world_generation_contract_tests`) |
| Este doc | Checklist + PASS / fora de escopo |

## Classes de binding

| Classe | Significado | Exemplos |
| --- | --- | --- |
| **Allow** | Seguro no sim-owner via snapshot / self / mesma-região | `material`, `liquidAt` (snapshot), `rectCollision`, `gravity`, `entityPosition` (self/same-owner) |
| **IntentHop** | Só como intenção versionada → barreira / WT | `spawn*`, `placeObject`, `entityQuery` remoto, `sendEntityMessage`, `setProperty` |
| **Deny** | Fica na WT / coordenadora (I1–I8 / I7) | `wire`, `liquidAlongLine` (engine vivo), `findPlatformerPath` com `World*`, `loadRegion` |

**Fail-closed:** binding desconhecido → **Deny** (`localWorldClassifyOrDeny`).

## Invariantes

1. `LocalWorldView::HoldsLiveWorldPointer == false` — nenhum adaptador P3b guarda `World*`.
2. Leituras de líquido/tile vêm de **snapshot** capturado na barreira; ¬motor líquido/wire cru.
3. Spawn / wire / query remoto / property write → `LocalWorldIntentQueue` (cap por passo).
4. Path A* usa `PathReadSource` / pool assist (P1), não `world.findPlatformerPath` no owner.
5. Fallback `regionalSim=off` continua com `world.*` legado na WT (I6) — este tip **não** troca bindings vivos.

## Critério PASS (P3b)

| # | Critério | Como |
| ---: | --- | --- |
| 1 | Checklist Allow/Deny/IntentHop revisável no header + este doc | Review |
| 2 | Zero `World*` no caminho `LocalWorldView` / fake | `static_assert` + teste |
| 3 | Suite NoAssets `LocalWorldApiTest.*` verde | `world_generation_contract_tests --gtest_filter=LocalWorldApiTest.*` |
| 4 | Intent queue rejeita Deny e respeita cap | Teste |
| 5 | DenseUint32 OFF · ¬tipFIRE · ¬P4 neste PR | Processo |

## Fora deste tip

- Handoff REG-04 vivo (P3) — pode seguir em paralelo; API não depende de P3 para o contrato.
- Tick Object off-WT / allowlist (P4).
- Bindings Lua vivos apontando para `LocalWorldView` (P4 wiring).
- Protocolo wire/FU (P7) · tipFIRE · CreateAgent.

## Próximo

P4: allowlist P0-driven (`network_router` = M7 → **fora** de P4 inicial) com `regionalSim=on` opt-in e ≥2 sim-owners.
