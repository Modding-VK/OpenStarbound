# Dirty late-output re-pass (OT-502 Opção A) · 16/12/2026

**Branch:** `cursor/wiring-late-output-repass-8e8b`  
**Base:** `cursor/integration-sector-runtime-7342` @ `67c53c5f`  
**v1:** **A puro** (sem predicado message-driven D). Avaliação: store `internal/wiring-late-output-A-vs-D.md`.

## Objetivo

Fechar o gap de ~1× `wiringUpdate` quando um Object sector-owned escreve `setOutputNodeLevel` **depois** da Fase A/B do dono no mesmo tick (ex.: `railsensor` + `railRiderPresent` do tram).

## Alteração

1. Após o commit dos priors da Fase A/B (`wiringOwnerPhaseAB` + `wiringUpdate`), abre-se uma janela de marcação (`beginLateOutputMarking`).
2. `setOutputNodeLevel` / `setAllOutputNodes` marcam o `entityId` se o valor mudou e o id está em `sectorOwnedSkip`.
3. Antes de `processExcluding`, se o dirty set não está vazio, re-corre `runPhase` por **região 2×2** que contém dirty ids (todos os sector-owned WireEntities dessa região).
4. `previousInputs` = estado de input **atual** (já pós Fase B cedo) → sem double-fire em edges inalterados.
5. `writeNodeLevel` / merge publish **sobrepõem** `m_wiringNodeReadPrior` / `m_wiringWirePublishPrior` — `#331` `seedNodeReadFromPrior` intacto.

## Compatibilidade

- Modo off / sem `wiringOwnerPhaseAB`: marcação não abre; comportamento legado.
- Residual `processExcluding` inalterado.
- Sem símbolos `fu_` / `isn_`.
- Admissão BindingId inalterada; railsensor permanece sector-owned.

## Evidência

NoAssets: `SectorLateOutputTest.*` (`sector_late_output_tests`).  
Validação viva (railsensor/Terramart/ITD/switch) fica para plate tipFIRE após merge — fora deste PR.
