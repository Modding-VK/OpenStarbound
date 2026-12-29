# Naves e mundos que não abrem

Data: 28/12/2026. Branch `cursor/keep-unreadable-ship-4d5a`, sobre o #370
(`41869979`). Continua
[Atualização vazia apagava a nave](client-world-chunks-empty-update-2026-12-28.md).

## Problema

Uma nave ou um mundo personalizado que não abria era substituído sem ficar uma
cópia:

- **Servidor.** Se a nave não abrisse, mesmo por um erro passageiro, era criada
  uma nova. As entradas da antiga eram apagadas no ficheiro do cliente. A revisão
  do #370 mediu 169 entradas a passar para 1.
- **Cliente, nave.** `loadShipData` apagava o `.shipworld` com qualquer erro de
  leitura.
- **Cliente, mundo personalizado.** Um ficheiro ilegível era tratado como se não
  existisse. Se o servidor criasse o mundo de novo, gravava-o por cima.

As cópias `.bak` não chegam: são 3 por omissão e rodam em cada entrada no jogo.

## Correção

| Onde | Antes de desistir | Depois | Se nem isso for possível |
| --- | --- | --- | --- |
| Servidor, nave | 2 tentativas | Guarda a nave antiga e cria a nova | Não cria a nova; o dono é desligado e o ficheiro dele fica igual |
| Cliente, nave | 3 tentativas | Muda o nome do ficheiro | Cancela a entrada e explica porquê |
| Cliente, mundo personalizado | 3 tentativas | Muda o nome do ficheiro | Não grava esse mundo nesta sessão e avisa |

Desde [Mundos legíveis ficam no sítio](readable-worlds-stay-in-place-2026-12-28.md),
o cliente só muda o nome quando o conteúdo está danificado. Um ficheiro bloqueado
por outro programa fica igual e aplica-se a última coluna.

Há 250 ms entre tentativas. No servidor, um mundo personalizado que não abre já
dava erro sem substituir nada, por isso não mudou.

O nome é `<ficheiro>.<milissegundos>.fail`, o formato que o jogo já usava para
outros ficheiros. A cópia do servidor fica na pasta do universo, com o UUID do
jogador. É escrita à parte, relida e só depois recebe o nome final.

O jogador vê no chat o nome do ficheiro guardado. Não há interface nova.

### Limite

No máximo 5 cópias por ficheiro. A mais antiga e a mais recente nunca são
apagadas. Das outras sai primeiro a menor, porque uma nave acabada de recriar é
menor do que uma já usada. No servidor, a mesma nave não é guardada duas vezes.

"A mais antiga" é a primeira que falhou. O código não sabe avaliar se uma nave
está em boas condições.

### Falhas repetidas por causa de um mod

- **A entidade falha ao iniciar.** Isso acontece quando o setor carrega, com a
  nave já aberta. O dono é desligado em cada sessão, mas nada é substituído e não
  é criada nenhuma cópia. O ficheiro do cliente fica igual.
- **A nave não abre, e a nova também falha.** Nada chega ao cliente. A sessão
  seguinte traz a mesma nave, e a cópia existente é reutilizada.
- **A nave não abre, e a nova abre.** Fica a cópia da antiga. Se as novas também
  falharem mais tarde, a primeira continua guardada.

### Recuperar uma nave

Com o jogo fechado, copiar o ficheiro `.fail` para a pasta dos personagens com o
nome `<personagem>.shipworld`. O personagem usa o mesmo nome no seu ficheiro
`.player`. Uma cópia feita no servidor abre assim que a causa desaparecer. Uma
feita no cliente era ilegível e pode estar danificada.

## Quem mais toca nestes ficheiros

Conferido no código:

- `PlayerStorage` só carrega ficheiros `.player`.
- A rotação `.bak` só escreve em `backup/`.
- A sincronização na nuvem só trata `.player` e `universe.dat`, por isso não leva
  as cópias.
- O servidor só apaga `.tempworld` sem registo.
- `clearPlayerFiles` e `clearUniverseFiles`, desligados por omissão, apagam tudo,
  incluindo as cópias.
- Apagar um personagem não apaga as cópias dele.

## Compactação falhada

Fechar a base também a compacta. Depois de uma falha, `WorldStorage` desfazia as
alterações e fechava a base. Se a escrita voltasse a falhar na compactação, a
base ficava marcada como aberta e a leitura seguinte vinha incompleta: com
setores reais, 157 de 169 entradas, e o cliente apagava 12.

Agora, depois de uma falha, a base é desfeita e fechada sem escrever nada. A
leitura é recusada, como no #370.

O destrutor de `WorldStorage` também podia lançar uma exceção com o disco cheio,
o que termina o processo. Agora regista o erro e fecha a base. O que não foi
gravado perde-se, como antes.

## Compatibilidade

Sem mudança de formato, protocolo, API Lua ou configuração. O aviso do servidor é
uma mensagem de chat normal e funciona com clientes antigos.

A proteção do cliente depende da versão do cliente, e a do servidor da versão do
servidor. Num servidor remoto, a cópia fica no servidor e o jogador tem de a
pedir ao administrador. Cada UUID pode ocupar até 5 naves em disco.

## Validação

- `client_world_chunks_tests`: 20 testes, 13 novos, com `WorldStorage` e ficheiros
  reais e sem assets do jogo. 20 repetições sem falha.
- Alterando uma parte de cada vez, falham os testes esperados: sem cópia no
  servidor, sem segunda tentativa, cliente a apagar, cliente sem nova tentativa,
  limite a apagar a mais antiga, e sem limite.
- Com o código anterior, o teste da compactação lê em vez de recusar, e o do
  destrutor termina o processo.
- Teste da revisão do #370 com limite de ficheiro do sistema, só local: sem
  espaço para a cópia, o ficheiro fica com 169 entradas; com espaço, a cópia tem
  169.
- Caso exato de 12 em 169, com setores, só local: a leitura passou a ser recusada.
- `BTreeDatabaseTest`: 2 de 2.
- Compilação isolada em gcc, com compressão substituída por cópia direta. O build
  completo e o Windows ficam para o CI.

Sem cobertura automática: as chamadas em `UniverseClient`, `UniverseServer` e
`PlayerStorage`, o aviso no chat, um ficheiro bloqueado de verdade no Windows e o
jogo aberto.

## Risco que continua

Uma compactação normal encolhe o ficheiro antes de gravar os blocos movidos. Uma
falha nesse intervalo pode danificar um mundo gravado em disco. Uma gravação
normal interrompida a meio tem o mesmo efeito. As duas situações já existiam,
foram depois reproduzidas e são corrigidas à parte, em
`crash-safe-world-commits-2026-12-28.md`.

## Próximo passo

Revisão independente. Depois, no Windows, bloquear um `.shipworld` com outro
programa e confirmar o aviso e a entrada cancelada.
