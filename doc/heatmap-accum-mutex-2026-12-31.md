# Mutex dos acumuladores do mapa de calor

**Data:** 31/12/2026. **Branch:** `cursor/heatmap-accum-mutex-4d5a`. **Base:** `cursor/integration-sector-runtime-7342` em `4d5163d30aec4063de8daaf94e0ea85ef84f808b`. **Commit da correção:** `2ee7d9449322c6e85de236884de75ea93131b07d`. Sem merge. Sem Build Windows.

## Objetivo

Corrigir a corrida dos acumuladores do mapa de calor: `accumCpu`, `accumQueue`, `accumState` e `accumPhase` eram `std::map` escritos pelas threads do mundo e dos donos, lidos e limpos em `publishViewport`, e limpos em `clear()` / `setEnabled(false)` na thread do cliente, sem o mesmo mutex. `snapshotMutex` cobria só `publishedSnapshot`.

`setEnabled(false)` e o encerramento do cliente, que passam por `clear()`, deixam de limpar esses mapas enquanto outra thread os escreve. Não existe `SectorHeatMapExtra::shutdown`; o fecho chega a `setEnabled(false)`.

## Alteração

Um mutex, `heatMapMutex`, cobre as notas, a publicação, o `clear`, `latest` e `latestPhaseSeconds`. `clearAccumulators()` só corre com esse mutex. Depois de o tomar, cada nota e a publicação voltam a ler a flag: uma nota que passou o primeiro `enabled()` não escreve depois de o desligar ter limpo os mapas. O `clear` também põe os contadores a zero dentro do mutex, para uma nota em curso não deixar a contagem por cima do reset.

`accumWorldLoad` e `accumWorldSamples` entram no mesmo mutex, porque a publicação lê-os e o `clear` zera-os.

Arquivos: `source/game/StarSectorHeatMapExtra.hpp`, `source/game/StarSectorHeatMapExtra.cpp`, `source/test/sector_heat_map_extra_test.cpp`, este relatório.

## Compatibilidade

A API pública do extra não muda. Mods, saves, protocolo e Lua não mudam. Com a flag desligada, as notas e a publicação continuam no-op e o estado fica limpo. O caminho de CPU não muda. O mutex é de processo: as notas de vários mundos no mesmo processo serializam entre si, como já partilhavam os mesmos mapas.

## Evidência

Disco em `/` a 39% antes e depois da compilação. Alvo `sector_heat_map_extra_tests`, preset `linux-release`, GCC, `STAR_USE_JEMALLOC=OFF`.

- Build normal do commit `2ee7d9449322c6e85de236884de75ea93131b07d`: 8 testes `SectorHeatMapExtraTest.*` passaram, incluindo `ClearConcurrentWithNotes`. Esse teste correu mais cinco vezes e passou.
- O mesmo alvo, no mesmo commit, recompilado com `-fsanitize=thread`: os 8 testes passaram; `ClearConcurrentWithNotes` passou mais oito vezes. O ThreadSanitizer não reportou corrida nessa corrida.

`ClearConcurrentWithNotes` só verifica que `clear`, `setEnabled` e as notas concorrentes regressam. Não é, por si, uma prova de ausência de corridas. O ThreadSanitizer cobre esta execução do teste, não todas as intercalações nem o jogo.

Não houve ASan, LSan, UBSan, Valgrind nem análise estática. Não se afirma ausência de fugas.

Não houve jogo, Tracy nem GitHub Actions. A revisão independente fica para depois desta PR.

## Limites

- A flag `enabled` continua a ser lida fora do mutex no primeiro teste de cada nota; a releitura sob o mutex impede a escrita depois do `clear`.
- `trySample`, `view`, `dock` e `gridN` não tocam nos mapas.
- O teste concorrente não chama `latest` nem `latestPhaseSeconds` a partir de outra thread; essas leituras usam o mesmo mutex.
