# Atualização vazia apagava a nave e os mundos personalizados

Data: 28/12/2026. Branch `cursor/guard-empty-ship-chunks-4d5a`, sobre a
integração `a93ed84d`. O achado é da revisão independente do #366, é anterior a
ele e não depende do preview da janela lógica.

## Problema

O servidor guarda em `ServerClientContext` a última cópia da nave e dos mundos
personalizados de cada jogador. Cada leitura nova é comparada com essa cópia, e
o cliente recebe a diferença: entradas para gravar e entradas para apagar.

`WorldServerThread::readChunks` devolve um conjunto vazio quando a leitura
falha. A comparação lia isso como "todas as entradas foram removidas", e o
cliente apagava o `.shipworld` inteiro. Na entrada seguinte recebia uma nave
nova. Na revisão do #366, o ficheiro passou de 84 entradas para 0.

## Correção

`updateShipChunks` e `updateCustomWorldChunks` ignoram um conjunto vazio quando
já existe uma cópia com entradas. Isso cobre todas as chamadas em
`StarUniverseServer.cpp`.

- O servidor mantém a cópia anterior, e a nave volta a abrir a partir dela.
- Uma atualização boa que ainda não tinha sido enviada continua na fila.
- O cliente não recebe nada para apagar.
- O erro é registado uma vez por nave ou mundo, até uma leitura voltar a
  funcionar. O registo que `WorldServerThread` já fazia por exceção não mudou.

O que mudou no mundo depois da última leitura boa continua a perder-se.

Sem mudança de formato, protocolo, API Lua ou configuração.

## Casos em que o vazio é legítimo

Nenhum tem entradas anteriores no servidor, por isso todos continuam iguais:

- Jogador novo, ou cliente sem `.shipworld`.
- Mundo personalizado que ainda não existe: o cliente responde sem entradas e o
  servidor cria-o.

Um mundo aberto grava sempre os seus metadados, por isso uma leitura correta
nunca vem vazia. Uma nave que não abre e é recriada chega com conteúdo novo, e
as entradas só da antiga continuam a ser apagadas. Não há no código uma operação
do servidor para apagar um mundo personalizado, nem na API Lua.

## Leitura parcial depois de uma falha

Quando `WorldStorage` falha, desfaz as alterações e fecha a base de dados. Mas
`BTreeDatabase::close` deixa o ficheiro aberto, e as leituras e inserções
seguintes não verificam se a base está fechada. A leitura seguinte pode ter
sucesso com o que restou.

O caso grave é a primeira gravação em disco falhar. A nave é carregada para um
ficheiro temporário sem gravação confirmada, por isso desfazer volta a uma base
sem entradas. A leitura seguinte traz só os metadados e os setores ainda
carregados, e o cliente apaga o resto.

Medido com `WorldStorage` real e falha de escrita injetada, num mundo de 169
entradas. A sequência é gravação falhada, leitura, `unloadAll`, leitura:

| Gravação anterior com sucesso | O que falha | Leitura final antes | Apagadas no cliente antes | Leitura final agora |
| --- | --- | ---: | ---: | ---: |
| Não | Escrita | 15 | 154 | recusada |
| Não | Escrita e aumento do ficheiro | 0 | 169 | recusada |
| Sim | Escrita | 169 | 0 | recusada |
| Sim | Escrita e aumento do ficheiro | 155 | 14 | recusada |

`ServerClientContext` não consegue distinguir este caso de uma nave recriada,
que também remove entradas. Por isso a correção está em
`WorldStorage::readChunks`: recusa a leitura quando a base já foi fechada por uma
falha. `WorldServerThread` transforma a recusa num conjunto vazio, que o contexto
do cliente ignora.

### Recuperação

A base continua recusada até o mundo reabrir, mesmo que o disco recupere e uma
gravação seguinte corra bem. As entradas desfeitas não voltam, por isso aceitar
essa leitura apagaria a nave na mesma.

A recusa não prende o mundo. `WorldServerThread::readChunks` marca o erro, o
servidor para o mundo, e a abertura seguinte parte da última cópia boa. No caso
da nave, o dono é desligado com "Client ship world has errored" e pode voltar a
entrar. O jogador perde o que mudou desde a última leitura boa.

Há uma mudança visível. Se um script engolir a falha, por exemplo numa chamada
`world.loadRegion`, o mundo antes continuava aberto e enviava a leitura parcial.
Agora para na leitura periódica seguinte.

### Quem chama `readChunks`

Todas as chamadas passam por `WorldServerThread::readChunks`, que apanha a
exceção. A recusa acontece antes de tocar na base e não espera por nada.

| Chamada em `StarUniverseServer.cpp` | Depois da recusa |
| --- | --- |
| Encerramento do mundo | Continua e remove o mundo |
| Gravação periódica | Continua com os outros mundos; o mundo para a seguir |
| Saída do jogador e do servidor | Para o mundo e envia a última cópia boa que ainda faltava |
| Abertura da nave ou do mundo personalizado | `start()` limpa o erro; o mundo para na leitura periódica seguinte |
| Melhoria da nave, em `updateShips` | Mantém a cópia anterior; o #366 trata desse ponto |

Isto foi conferido por leitura do código, não com o jogo aberto.

### O que ainda pode passar

Fechar a base também pode falhar, se ela tiver mais de 5% de espaço livre e o
disco recusar a compactação. Nesse caso continua marcada como aberta e a leitura
não é recusada. Só acontece depois de uma gravação boa, por isso apaga apenas o
que foi criado desde então: no teste, 12 de 169. Fechar esta
falha exige mexer nos pontos que desfazem a base, fora de `readChunks`.

Há outro caminho, não corrigido aqui: se a nave não abrir por um erro
passageiro, o servidor cria uma nave nova e ela substitui a guardada.

## Validação

- `client_world_chunks_tests`, 7 testes. Usam `WorldStorage`, o contexto do
  servidor, o do cliente e ficheiros reais.
- Sem a proteção do contexto falham 4 dos 6 primeiros. Sem a recusa em
  `readChunks` falha o sétimo.
- O sétimo abre uma nave de 169 entradas, provoca uma falha antes da primeira
  gravação, confirma a recusa depois de uma gravação boa e reabre a nave com as
  169. A falha vem da ordenação da fila de geração: carregar setores exigiria
  assets do jogo, que os testes `NoAssets` não têm.
- O caso exato de 169 para 15, com setores carregados e escrita recusada, correu
  só localmente: falha sem a recusa e passa com ela.
- 100 repetições sem falha.
- Compilação isolada em gcc, com compressão substituída por cópia direta. O
  build completo e o Windows ficam para o CI.

Sem cobertura: as chamadas em `UniverseServer`, `WorldServerThread::readChunks`
(o teste repete o seu tratamento de erro), a rede real e o jogo aberto.

## Próximo passo

Revisão independente. Depois, decidir como guardar a nave antiga quando ela não
abre.
