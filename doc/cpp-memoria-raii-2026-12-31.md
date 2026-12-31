# Correções de memória C++ na ponta da integração

**Data:** 31/12/2026. **Branch:** `cursor/cpp-memoria-raii-ebca`, a partir de `4d5163d30aec4063de8daaf94e0ea85ef84f808b` (`cursor/integration-sector-runtime-7342`). Sem merge. Sem Build Windows. Sem disparo de GitHub Actions.

Pedido: corrigir sítios lidos em `cpp-memoria-dez-11-20.md` e `cpp-memoria-dez-21-31.md`. A regra seguida é a de segurança de memória C++: RAII, posse clara e segurança a exceções. Este texto não afirma ausência de fugas.

## Numeração

O pedido cita o problema 2 do relatório de 11 a 20, e os problemas 2, 6, 9 e 11 do relatório de 21 a 31, com esta descrição: guarda da zona Tracy, handle do Windows, semente de líquido, ponteiro ou referência Lua depois de soltar o mutex, e teste de `commitTemplate` e `lent`.

No relatório de 21 a 31, o problema 9 é `WorldTile::biomeTransition`, lido sem defeito aberto nessa ponta. O ponteiro Lua está no problema 11. O teste de `commitTemplate` e `lent` está no problema 12. A correção segue a descrição do pedido.

## Objetivo

Fechar estes caminhos na ponta `4d5163d3`:

- a zona Tracy `"WorldServer entities"` fica aberta se uma exceção sair do bloco;
- o `HANDLE` de `moveFile` em `StarFile_windows.cpp` não tem guarda se uma alocação posterior lançar;
- `int(100 / seedDensity)` pode sair do intervalo de `int`, e uma densidade acima de 100 pode dar passo zero;
- `debugInfo`, `stringPtr` e `stringView` devolviam referência ou ponteiro para o estado Lua depois de o mutex ser solto;
- o commit de MicroDungeons e de Finalize desreferenciava `commitTemplate` e `lent` sem teste.

## Alterações

### Zona Tracy

`WorldServer::update` abre a zona e passa a guardar um objeto local cujo destrutor chama `closeWsEntitiesZone`. O fecho é idempotente. As esperas da cerca continuam a fechar e a reabrir a zona à mão, para a barreira ficar irmã de `"WorldServer entities"`. Se uma exceção sair do bloco, o destrutor fecha a zona quando ela ainda está aberta.

### Handle do Windows

`WinHandle` fica no espaço anónimo de `StarFile_windows.cpp`. Não se copia. O destrutor chama `CloseHandle` quando o valor não é `INVALID_HANDLE_VALUE`. `moveFile` usa esse objeto no caminho de `ERROR_ACCESS_DENIED`. `stringToUtf16(target)` continua a alocar depois de `CreateFileW`. Se essa alocação lançar, o destrutor fecha o handle.

Este ficheiro não foi compilado nesta máquina Linux.

### Semente de líquido

`worldGenerationCaveLiquidSeedFrequency` calcula o espaçamento em `double`. Densidade nula, negativa ou NaN devolve 0, e o ciclo não corre. Espaçamento abaixo de 1 devolve passo 1. Espaçamento igual ou acima de `INT_MAX` devolve `INT_MAX`. Os três ciclos de produção, e o plano em `StarWorldGenerationCaveLiquidPlan.hpp`, usam esta função.

Densidade 25 continua a dar passo 4. Densidade acima de 100 passa a passo 1, em vez de passo 0. Esse é o efeito de geração observável. Mods que dependam de densidade acima de 100 com o ciclo antigo, que não avançava, passam a ver sementes em cada tile do setor.

O passo `INT_MAX` evita a conversão fora do intervalo. A soma `y += frequency` ainda pode transbordar `int` se a coordenada estiver perto de `INT_MAX`. Esse limite fica registado. Os mundos normais não usam essas coordenadas.

### Lua

`debugInfo` devolve `LuaDebugInfo` por valor. Os campos de texto são `String` copiados com o mutex tomado. `m_debugInfo` deixa de existir.

`stringPtr` e `stringView` devolvem `String` copiada com o mutex tomado.

`LuaString::ptr` e `LuaString::view` copiam os bytes para um `shared_ptr<String const>` próprio, com o mutex recursivo do motor. O ponteiro e a vista apontam para essa cópia. Permanecem válidos enquanto esse `LuaString`, ou uma cópia que partilhe o cache, existir. A cópia é um instantâneo: uma alteração posterior da mesma string no estado Lua não atualiza o cache já preenchido. Os usos lidos leem os bytes durante a chamada.

`LuaEngine::~LuaEngine` continua a chamar `lua_close`. O cache não substitui essa posse.

### `commitTemplate` e `lent`

Em MicroDungeons, planos não vazios só são retirados do mapa depois de `commitTemplate`, `lent`, `lent.value()` e o ponteiro do template terem valor. Se faltar algum, a função devolve falso e os planos ficam no mapa, para uma nova tentativa os voltar a ver. Planos vazios continuam a ser sucesso e são retirados.

Em Finalize, um mundo que não é dungeon flutuante devolve falso antes de `loadSector` se o template faltar. O dungeon flutuante continua sem exigir esse template.

Devolver falso deixa o setor no nível de geração anterior, como o caminho de commit já fazia quando o commit falhava.

## Compatibilidade

- Saves e protocolo multiplayer: sem mudança de formato.
- Mods: a API Lua de `LuaString::ptr` continua a devolver `char const*`. O tempo de vida passa a ser o do `LuaString` e do seu cache, não o do estado Lua depois de soltar o mutex. `debugInfo` muda o tipo de retorno; nesta árvore só o teste novo o chama.
- Geração: densidade de semente acima de 100 muda o conjunto de sementes, como descrito acima.
- Windows: o caminho de renomeação mantém a mesma sequência de chamadas. A diferença é o fecho do handle na saída por exceção.
- Tracy: o nome da zona e a ordem das esperas da cerca mantêm-se. A build usada aqui tem Tracy desligado, por isso o caminho com a macro real não foi compilado.
- Fallback de CPU: estes sítios não abrem escrita paralela no mundo vivo.

## Evidência

Disco em `/` antes e durante as builds: 22%. A compilação foi permitida. O disco não foi aumentado.

Build normal: `/tmp/osb-noclip-build`, `RelWithDebInfo`, `STAR_ENABLE_TRACY=OFF`, `STAR_BUILD_GUI=OFF`, código em `/agent/repos/OpenStarbound/source`. Alvos: `core_tests`, `world_generation_contract_tests`, `game_tests`. A ligação terminou com código 0. `game_tests` compilou `StarWorldServer.cpp` e `StarWorldGeneration.cpp` nesta configuração sem Tracy.

Build com sanitizers: `/tmp/osb-cpp-memoria-san`, `RelWithDebInfo`, `BUILD_TESTING=ON`, Tracy desligado. `CMAKE_CXX_FLAGS` e `CMAKE_C_FLAGS` contêm `-fsanitize=address,undefined -fno-omit-frame-pointer`. `CMAKE_EXE_LINKER_FLAGS` contém `-fsanitize=address,undefined`. O comando de compilação de `StarLua.cpp` e de `StarWorldGeneration.cpp` inclui essas flags. `core_tests` liga `libasan.so.8` e `libubsan.so.1`. `nm` contou 37 símbolos `__asan_` e 16 `__ubsan_` em `core_tests`, e 39 e 16 em `world_generation_contract_tests`.

Testes na build normal, código 0:

- `core_tests`: 240 testes, incluindo `LuaTest.StringBytesSurviveAfterTheEngineMutexIsReleased` e `LuaTest.DebugInfoIsCopiedOutOfTheEngine`.
- `WorldGenerationCaveLiquidPlanTest.*`: 8 testes, incluindo `SeedFrequencyStaysInsideIntAndNeverUsesZeroStep`.

Testes com `ASAN_OPTIONS=detect_leaks=1` e UBSan:

- `LuaTest.*` na alteração: os 29 testes passaram. LeakSanitizer terminou com código 1: 21686 bytes em 246 alocações, todas classificadas como fuga indireta. As pilhas vistas estão na alocação do estado Lua e em `LuaEngine::create`. Os nomes dos dois testes novos não aparecem nessas pilhas.
- `LuaTest.*` na ponta `4d5163d3`, sem esta alteração, no mesmo diretório de sanitizers: 21958 bytes em 246 alocações. A contagem de alocações é a mesma. Os bytes diferem. Isto não prova ausência de fugas na alteração.
- `core_tests` completo na alteração, com `UBSAN_OPTIONS=halt_on_error=0`: os 240 testes passaram. LeakSanitizer repetiu 21686 bytes em 246 alocações. UBSan registou três avisos fora dos ficheiros desta alteração: `StarByteArray.hpp` linha 141, ponteiro nulo em `memcpy`, e `btree_test.cpp` linha 570, overflow de `int`.
- `WorldGenerationCaveLiquidPlanTest.*` com sanitizers: 8 testes passaram, código 0, sem relatório de LeakSanitizer.

Logs fora do Git, recolhidos em 31/12/2026:

| Ficheiro | Bytes | SHA-256 |
| --- | ---: | --- |
| `/tmp/lua-tests.log` | 2576 | `7c0e80f7a5051769ed7e6952dbd597a56bd46197fc9f723cc69595ee763561df` |
| `/tmp/cave-tests.log` | 1802 | `d6536a896cc1ecb865383b113c857ca3dd8485f42c9c8e434a59cbd4e397c947` |
| `/tmp/core-tests.log` | 916399 | `acd36e7cb15acfee230ebc03c88c72a266cb042ab957a02fb84d2b58bd1dc188` |
| `/tmp/san-lua-tests.log` | 415812 | `086291865c6f05a39c739a414856284160d8b7cc27e9c891df42b2c32f99f1be` |
| `/tmp/san-lua-baseline.log` | 415552 | `02dcb6cb0eacd8742e52e7c77498d11193e10f315075352d7d40f26565701d7d` |
| `/tmp/san-cave-tests.log` | 1805 | `1e10c2107993dd884d8e8e1b06577b17c3191d737c396816563f5d87042c5938` |
| `/tmp/san-core-tests-continue.log` | 1386279 | `de142d336dae1e8ae9b6f10d4e5520816bc90ef8e60c72d71095f68884e3223f` |

Não houve Valgrind nem análise estática além da leitura do código. Não houve execução do jogo. Não houve compilação Windows. Não houve build com Tracy ligado. O commit das alterações fica no fim desta branch; este relatório não fixa o SHA antes do commit.

## O que não foi validado

- O fecho do handle do Windows em execução.
- A zona Tracy numa build com `STAR_ENABLE_TRACY`.
- O commit lógico com `commitTemplate` ausente, em execução. A guarda foi lida no código.
- Equivalência de geração com mods, mundo salvo e multiplayer.
- As fugas indiretas do estado Lua, que já aparecem na ponta sem esta alteração.

## Próximo passo

Revisão independente, por alguém diferente do autor, antes de qualquer merge na integração. Esta branch não deve ser fundida em `main`. O merge na integração, se for pedido, fica para essa revisão.
