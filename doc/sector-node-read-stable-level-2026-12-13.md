# Leitura sector-owned de nível estável · 13/12/2026

**Branch:** `cursor/node-read-stable-level-ec05`  
**Base:** `cursor/integration-sector-runtime-7342` @ `f65d8ae08054a7d694e0ebac5f4487937e73971e`  
**Âmbito:** prior de leitura de nós no tick sector-owned. Sem reversão do runtime de setores. Sem mover Objects para a world thread. Publish de peers e admissão inalterados.

## Problema

A Fase B emite `InputChange` só quando o nível muda (`StarSectorWirePhase.cpp`). O acumulador do passo começava vazio e o commit do `wiringUpdate` substituía `m_wiringNodeReadPrior` por esse acumulador. Um nível verdadeiro estável saía do prior. `readInput` sem tile devolve falso. Um Object sector-owned com o contexto de nós armado lia esse falso em `getInputNodeLevel`.

## Alteração

No início do passo, o acumulador de níveis copia o prior anterior. As mudanças da Fase B sobrepõem esse snapshot. O commit do `wiringUpdate` passa a conservar o último nível conhecido quando o passo não traz mudança. Uma mudança para falso continua a ser escrita no acumulador.

O prior de peers continua a ser substituído pelo publish desse `wiringUpdate`. Passos sem `wiringUpdate` continuam a conservar os dois priors. A admissão por BindingId não mudou.

## Compatibilidade

Scripts sector-owned passam a ver o último nível publicado, incluindo um verdadeiro que não mudou. Residual e modo desligado continuam a ler o estado local. Saves, formato de rede e lista de admissão não mudam. Um tile que nunca entrou no prior continua a ler falso.

## Evidência

Testes `SectorNodeReadTest.N7StableTrueSurvivesUnchangedStep` e `N8MissingTileStaysFalseAfterSeed` em `source/test/sector_node_read_test.cpp`. O alvo CMake `sector_node_read_tests` não foi construído neste host: não há árvore vcpkg nem `build/`. As mesmas fontes de teste, mais `StarSectorNodeRead.cpp`, foram compiladas e executadas localmente. O jogo aberto não foi alterado.
