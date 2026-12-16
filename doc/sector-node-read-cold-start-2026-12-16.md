# Cold-start sector-owned input prior · 16/12/2026

**Branch:** `cursor/node-read-cold-start-ca8a`  
**Base:** `cursor/integration-sector-runtime-7342` @ `452e2372` (#333 tip)  
**Âmbito:** leitura `getInputNodeLevel` no tick sector-owned. Sem re-wire ritual, sem mover Objects para a world thread, sem alterar publish de peers / admissão.

## Problema

#331 (`a5da0c3a`) conserva níveis **já publicados** no prior. Residual documentado: tile/nó que **nunca** entrou no prior continua a ler falso (`N8MissingTileStaysFalseAfterSeed`). Objectos wired legados (ex. Terramart `connected:true` com nível local estável) nunca geram `InputChange` → nunca entram no prior → porta Lua fecha no tick → `launchStartTimer` 0. LIVE: chili-reinsert / discriminante FAIL; break+place PASS só com `¬connected`.

## Alteração

- `hasPublishedInput` / `readInputColdStart` em `StarSectorNodeRead`.
- `Object::getInputNodeLevel` (caminho sector-owned) usa `readInputColdStart`: prior publicado ganha; missing → nível local do WireProcessor.
- `readInput` puro inalterado (N8 mantém-se).

## Compatibilidade

Residual e modo off continuam locais. Saves / rede / admissão inalterados. ¬exige re-wire global. Após o primeiro `InputChange`, o prior volta a mandar (#331).

## Evidência

Testes `N9ColdStartMissingUsesLocal`, `N10PublishedPriorWinsOverLocal`. LIVE Terramart wired (¬break) fica para tipFIRE Desktop pós-CI.
