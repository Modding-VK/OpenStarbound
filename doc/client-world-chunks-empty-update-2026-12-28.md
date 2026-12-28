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

## Conteúdo parcial também apaga, e não está corrigido aqui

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

| Gravação anterior com sucesso | O que falha | Entradas na leitura final | Apagadas no cliente |
| --- | --- | ---: | ---: |
| Não | Escrita | 15 | 154 |
| Não | Escrita e aumento do ficheiro | 0 | 169 sem esta correção, 0 com ela |
| Sim | Escrita | 169 | 0 |
| Sim | Escrita e aumento do ficheiro | 155 | 14 |

`ServerClientContext` não consegue distinguir este caso de uma nave recriada,
que também remove entradas. A correção pertence a `WorldStorage`: depois de uma
falha, `readChunks` deve recusar a leitura, e o vazio resultante passa a ser
ignorado por esta correção. Um protótipo que marca a falha nos oito pontos que
desfazem e fecham a base devolveu 0 entradas nos quatro casos. O protótipo não
está no repositório.

Há outro caminho, também não corrigido: se a nave não abrir por um erro
passageiro, o servidor cria uma nave nova e ela substitui a guardada.

## Validação

- `client_world_chunks_tests`, 6 testes. Usam `WorldStorage`, o contexto do
  servidor, o do cliente e ficheiros reais, com falha de escrita injetada.
- Sem a correção falham 4 dos 6. Se o registo repetir, falha o teste do registo.
- 100 repetições sem falha.
- Compilação isolada em gcc, com compressão substituída por cópia direta. O
  build completo e o Windows ficam para o CI.

Sem cobertura: as chamadas em `UniverseServer`, `WorldServerThread::readChunks`
(o teste repete o seu tratamento de erro), a rede real e o jogo aberto.

## Próximo passo

Decidir se a recusa de leitura em `WorldStorage` entra neste PR ou noutro.
