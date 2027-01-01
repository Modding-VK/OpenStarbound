# Correções de memória nos testes, problemas 4, 5, 7, 13 e 14

**Data:** 31/12/2026. **Branch:** `cursor/cpp-memoria-testes-ebca`, a partir de `4d5163d30aec4063de8daaf94e0ea85ef84f808b` (`cursor/integration-sector-runtime-7342`). A branch `cursor/cpp-memoria-raii-ebca` não foi alterada. Sem merge. Sem Build Windows. Sem disparo de GitHub Actions.

A leitura de origem é `cpp-memoria-dez-21-31.md`. Estes cinco pontos estavam só em testes. Este texto não afirma ausência de fugas.

## Objetivo

- O teste da janela lógica publicava um `shared_ptr<LogicalCommitTemplate>` cujo ponteiro designava um `Lease`.
- `entity_map_test.cpp` passava a `Entity::init` um `reinterpret_cast<World*>` de um `int`.
- Handles de teste podiam ser copiados e `CloseHandle` podia correr sobre `INVALID_HANDLE_VALUE`.
- `rlimit` e o handler de `SIGXFSZ` não tinham iniciador, e `getrlimit` não era testado.
- Alguns testes desreferenciavam um lease sem testar se estava vazio.

## Alterações

### Problema 4

`LogicalCommitTemplate` passa a estar definido em `StarWorldGeneration.hpp`. O teste deixa de usar o construtor com alias e `reinterpret_cast`. `prepareLogicalCommit` testa o lease, usa o slot e guarda o lease num `HeldCommitLease`, que é um `LogicalCommitTemplate`. `result.commitTemplate` aponta para esse objeto. O lease vive até o resultado ser destruído, como o comentário de `LogicalGenerationResult` pede. `lent` fica vazio: esta fachada não amostra um template de mundo, e o commit do teste ignora o resultado.

### Problema 5

`FakeEntity` passa a inicializar-se com `StubWorld`, uma classe que herda de `World` e implementa os métodos puros. O ponteiro designa um `World`. Os testes do mapa continuam sem chamar esses métodos.

### Problema 7

`LockedFile`, `WriteProtectedFile` e `OtherProgram` apagam a cópia. O handle começa em `INVALID_HANDLE_VALUE`. O destrutor só chama `CloseHandle` quando o handle é válido e, no caso de `OtherProgram`, `close` continua a marcá-lo inválido. `WriteProtectedFile` não chama `LockFileEx` se `CreateFileW` falhou.

Estes caminhos Windows não foram compilados nesta máquina Linux. O caminho Unix de `LockedFile` também deixa de ser copiável.

### Problema 13

`Star::Test::FileSizeLimit` inicia o handler, o `rlimit` e os indicadores. Só repõe o limite se `getrlimit` tiver corrido bem, e só repõe o handler se `signal` não tiver devolvido `SIG_ERR`. Se `getrlimit` falhar, `active()` fica falso e o destrutor não escreve um limite por ler.

A classe local de `file_test.cpp` foi retirada. O teste usa `Star::Test::FileSizeLimit`. `WriteProtectedFile` no Unix usa a mesma classe com limite 0.

### Problema 14

`world_generation_real_block_info_test.cpp` lança se `acquireCompute` devolver um lease vazio, antes de `*lease`. `logical_template_pool_test.cpp` testa o lease antes de `use(*lease)` e antes de `(*lease).get`. `PoolFacade` já testava o lease de compute; o lease de commit passou a ser testado no problema 4.

Para o alvo `world_generation_root_lifecycle_tests` ligar, `CMakeLists.txt` passa a incluir `StarWorldGenerationEffectBoundary.cpp`. Sem esse ficheiro, a ligação falhava com `worldGenerationEffectBoundaryAllows` por resolver. A opção `STAR_BUILD_ROOT_LIFECYCLE_TESTS` continua desligada por padrão.

## Compatibilidade

Só testes, o cabeçalho de geração e a lista de fontes desse alvo de teste. Saves, protocolo e mods não mudam. A produção já construía `LogicalCommitTemplate` com o tipo certo. O jogo não foi executado.

## Evidência

Disco em `/` durante a configuração e as builds: 22% a 24%. A compilação foi permitida. O disco não foi aumentado.

Build normal: `/tmp/osb-noclip-build`, `RelWithDebInfo`, Tracy desligado, `STAR_BUILD_ROOT_LIFECYCLE_TESTS=ON` só nesta árvore de build. Código em `/agent/repos/OpenStarbound/source`.

Testes na build normal, código 0:

- `entity_map_tests`: 4 testes.
- `logical_window_preview_toggle_tests`: 11 testes.
- `FileTest.*` e `FileReplaceTest.*`: 14 testes, incluindo `FileTest.WritePastTheAvailableSpaceStops`.
- `LogicalTemplatePoolTest.*`: 11 testes.
- `WorldFileOpenTest.*`: 12 testes.
- `WorldGenerationRealBlockInfoTest.*`: 136 testes, incluindo `LentTemplatesMatchOneTemplatePerThread`.

Build com sanitizers: `/tmp/osb-cpp-memoria-san`. `CMAKE_CXX_FLAGS` contém `-fsanitize=address,undefined -fno-omit-frame-pointer`. O comando de `entity_map_test.cpp` inclui essas flags. O binário liga `libasan.so.8` e `libubsan.so.1`. `nm` contou 39 símbolos `__asan_` e 16 `__ubsan_` em `entity_map_tests`.

Os mesmos filtros, com `ASAN_OPTIONS=detect_leaks=1`:

- mapa de entidades, ficheiros, pool, abertura de mundo e `LentTemplatesMatchOneTemplatePerThread`: código 0, testes passaram, sem relatório de LeakSanitizer e sem aviso de UBSan nesses logs.
- pré-visualização da janela lógica: os 11 testes passaram. UBSan registou `StarParticle.hpp` linha 11, leitura de um `bool` com valor inválido, durante `PlayerFactory`. Esse ficheiro não faz parte desta alteração. Com `halt_on_error=1` o processo parava nesse aviso. Com `halt_on_error=0` a suite terminou com código 0 e sem relatório de LeakSanitizer.

Não houve Valgrind. Não houve compilação dos ramos `STAR_SYSTEM_WINDOWS`. Commit das alterações: `5d33677ad1014779b3e1ec43320b2333842dec03`.

Logs fora do Git, recolhidos em 31/12/2026:

| Ficheiro | Bytes | SHA-256 |
| --- | ---: | --- |
| `/tmp/entity-map-tests.log` | 1087 | `75a3ad351f289228b4d9aa96e83415017b59d1078fb49705011a1f12dc03dbeb` |
| `/tmp/preview-toggle-tests.log` | 2289 | `a939f342dcc147207bdad2f1ef6bc2c1542a81f10eda4ebcd5a86ed428643de8` |
| `/tmp/file-tests.log` | 2016 | `ff4b556674e38671146f857d18eead01958cfb85f962d4a9b9b5f5e75db44d02` |
| `/tmp/pool-tests.log` | 2134 | `fc0dbadd393ba7c72879b5b18b590c9234c7ea8309d73265a8add8b42db3dee0` |
| `/tmp/world-file-tests.log` | 3236 | `5e07098e546e8c3e3b7cce8ff2114dc63fcd0a7f737a08e56d84dd4ade2ddf16` |
| `/tmp/block-info-tests.log` | 28573 | `3edd6c7d59a23b83ab0a2650e84cd031dc1fa5927de3a6eee9a5dc18f3234426` |
| `/tmp/san-entity.log` | 1087 | `f202d6a59b64a6fa7373b17666590d581c28dae1aa4c5c0bed640bac70807067` |
| `/tmp/san-preview-continue.log` | 16907 | `7d46b8299ecf000a42feaab3b6c8b146f5cb241cf781a5b480dab466bfd255da` |
| `/tmp/san-file.log` | 2018 | `92f3b272e4fac8b3fb9d4dd4c6ebad0bc4968a9001dc16d1db1772c82e92f9cc` |
| `/tmp/san-pool.log` | 2136 | `a03b62471049e717010b2d432f850e51ea63bfbbab65b602edee9f64e03a3436` |
| `/tmp/san-world-file.log` | 3238 | `0e0c44d56fb006382c824e61c0404970ffa4bd44c0c14ef3363cdbed0dd30a80` |
| `/tmp/san-block.log` | 628 | `78d308c0175fb35b8d68193ea8852bab9d2a5ab85ae261e122ca9299c1a8fbb4` |

## O que não foi validado

- Os destrutores Windows de `LockedFile`, `WriteProtectedFile` e `OtherProgram`.
- O jogo, mods e multiplayer.
- O aviso de UBSan em `StarParticle.hpp`.

## Próximo passo

Revisão independente antes de qualquer merge na integração. Esta branch não deve ser fundida em `main`.
