# Janela de late-output por mundo

**Data:** 29/12/2026. **Branch:** `cursor/wiring-world-local-state-86a5`, a partir do tip `92accff09e47a38fcc070134887f76707f100683` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: residual da revisão da PR #385, item dos globais de wiring. `wiringOwnerPhaseAB` vem ligado por padrão.

## Objetivo

Cada mundo do processo passa a usar o próprio estado da janela de marcação de late-output. Os ponteiros de processo `s_sectorOwnedSkip` e `s_dirty` deixam de existir. Um mundo não lê nem escreve o conjunto de ids ou o dirty set do tick de outro mundo.

O comportamento de um único mundo permanece o mesmo: a janela abre depois do commit da Fase A/B quando `wiringOwnerPhaseAB` e `wiringUpdate` estão ativos; `setOutputNodeLevel` e `setAllOutputNodes` marcam o id só se ele estiver no `sectorOwnedSkip` desse mundo; a janela fecha nos mesmos dois pontos do tick, antes de `processExcluding` / `process`.

## Causa

Em `StarSectorLateOutput.cpp`, `s_lateOutputMarkingActive`, `s_sectorOwnedSkip` e `s_dirty` eram estado de processo. `WorldServer::update` apontava esses ponteiros para `sectorOwnedSkip` e `lateOutputDirty`, locais do tick daquele mundo. `StarObject` chamava `noteLateOutputChange` sem identificar o mundo. Cada `WorldServer` corre na própria thread, e o cliente pode viver no mesmo processo. Dois ticks simultâneos partilhavam os ponteiros: um `end` de um mundo anulava a janela do outro, e uma nota podia escrever no `HashSet` local de outro tick, inclusive depois de esse local ter sido destruído.

No tip lido, `s_sectorOwnedSkip` e `s_dirty` estão só em `StarSectorLateOutput.cpp`. `StarSectorObjectTick.cpp` não declara esses ponteiros. Os globais desse arquivo são flags de configuração (`s_wiringOwnerPhaseABEnabled` e as outras portas de wiring), o slot de teste `s_wiringRegionStepHandoff`, o contador `s_wiringResidualDeniedTotal` e a captura `thread_local` de BindingId. A captura já é por thread. As flags são booleanos de processo, não ponteiros para locais do tick. O handoff vivo já está em `WorldServer::m_regionStepHandoff`. Esta correção não altera `StarSectorObjectTick.cpp`.

No mesmo tip, `lateOutputDirty` é preenchido durante a janela, e o re-passe posterior percorre as regiões de todo o `sectorOwnedSkip`. O conjunto dirty não decide esse re-passe. A corrida dos ponteiros continua a existir porque `note` escreve no `HashSet` apontado.

## Alteração

- `LateOutputMarking` guarda a janela. Cada `WorldServer` tem o seu `m_lateOutputMarking`.
- `World::noteLateOutputChange` é no-op no cliente. `WorldServer` encaminha a nota para a janela desse mundo.
- `Object` chama `worldPtr()->noteLateOutputChange`.
- `LateOutputMarkingScope` fecha a janela se `WorldServer::update` sair por exceção, antes de os locais do tick serem destruídos. O fecho normal continua nos mesmos sítios.

Arquivos: `StarSectorLateOutput.{hpp,cpp}`, `StarWorld.hpp`, `StarWorldServer.{hpp,cpp}`, `StarObject.cpp`, `source/test/sector_late_output_test.cpp`.

## Compatibilidade

Mods, saves, protocolo multiplayer e a API Lua de `setOutputNodeLevel` / `setAllOutputNodes` não mudam. `wiringOwnerPhaseAB` continua ligado por padrão. O caminho com a flag desligada não abre a janela, como antes. O fallback de CPU não muda: não há caminho GPU nesta marcação.

Com um só mundo servidor, a sequência de abrir, marcar e fechar é a mesma. Com vários mundos no mesmo processo, cada nota vai para o mundo dono do objeto. Um objeto de cliente deixa de poder marcar a janela de um servidor, porque o mundo cliente ignora a nota.

## Evidência e limites

Leitura do código no tip `92accff09e47a38fcc070134887f76707f100683`. Compilação local só de sintaxe, g++ `-std=c++17 -fsyntax-only`, em `StarSectorLateOutput.cpp`, `StarObject.cpp`, `StarWorldServer.cpp`, `sector_late_output_test.cpp` e nos cabeçalhos `StarWorld.hpp` / `StarWorldServer.hpp`. Os avisos de sinal em `StarObject.cpp` já existiam. Não houve build completa, teste, jogo, Tracy nem GitHub Actions.

O teste atualizado descreve duas janelas independentes e o fecho pelo scope. Não foi executado.

Limites que ficam:

- `lateOutputDirty` continua sem ser lido pelo re-passe atual do `WorldServer`. Esta correção não muda essa política.
- As flags de wiring em `StarSectorObjectTick.cpp` continuam globais de processo. Não são os ponteiros desta correção.
- `s_wiringBindingCapture` continua `thread_local`. Dois mundos na mesma thread, se isso voltar a acontecer, partilhariam essa captura.
- A revisão independente e o CI da integração ficam para depois desta PR. Sem merge.
