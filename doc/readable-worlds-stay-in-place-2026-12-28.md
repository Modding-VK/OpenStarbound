# Mundos legíveis ficam no sítio

Data: 28/12/2026. Branch `cursor/keep-readable-worlds-bbcc`, sobre o #372
(`b11defdf`) e o #375 (`185f2472`). Continua
[Gravação de mundos à prova de interrupções](crash-safe-world-commits-2026-12-28.md)
e [Naves e mundos que não abrem](unreadable-ship-recovery-2026-12-28.md).

## Problema

O servidor tratava qualquer erro ao abrir um planeta como dano: mudava o nome do
ficheiro para `.fail` e criava um planeta novo. Bastava um antivírus ou a cópia na
nuvem ter o ficheiro aberto nesse instante, uma leitura falhada ou o disco cheio.
Um mundo de instância temporário era recriado por cima do antigo, sem cópia.

A revisão do #375 encontrou ainda três casos na base de dados:

1. Abrir um mundo passou a exigir uma escrita no disco. Se ela falhasse, um
   planeta legível ia para `.fail`.
2. Depois de uma gravação falhada, o Linux pode descartar os dados e dar a
   seguinte como boa. Abrir o mundo só confirmava a raiz, sem a escrever de novo.
   Uma falha de energia mais tarde podia danificá-lo.
3. Se desfazer alterações falhasse a meio, a base ficava aberta com uma raiz lida
   em parte, e fechá-la podia gravar a partir daí.

## Regra

Um mundo só é substituído quando o ficheiro se lê e o conteúdo não serve. Se o
próprio ficheiro não abre, não se lê ou não se escreve, fica onde está.

| Ficheiro | Tentativas | Conteúdo danificado | Ficheiro inacessível |
| --- | --- | --- | --- |
| Planeta e instância persistente | 3 | `.fail` e mundo novo, como antes | Fica igual; a viagem falha |
| Instância temporária | 3 | Recriada, como antes | Fica igual; a viagem falha |
| Nave e mundo personalizado, no cliente | 3 | `.fail`, como no #372 | Fica igual; a entrada é cancelada, ou o mundo não é gravado nessa sessão |
| Nave, no servidor | 2 | Guarda a antiga e cria a nova, como no #372 | Sem ficheiros temporários, não substitui; o dono é desligado |
| `universe.chunks` | 1 | O servidor não arranca; se for de outro formato, `.fail` e novo. Como antes | O servidor não arranca, como antes |

Há 250 ms entre tentativas. Depois de uma viagem falhada, o servidor volta a
tentar o planeta na mesma sessão, quando limpa os mundos que falharam.

`universe.chunks` só é posto de lado quando se lê e o cabeçalho é de outro formato.
Uma escrita falhada ao abrir já não o impede de abrir.

## Como se distingue

O tipo da exceção não chega: dano e falha do disco usam os mesmos tipos. O mundo
é aberto através de um ficheiro que regista se o sistema recusou alguma operação.
Uma leitura ou escrita que devolve menos bytes do que o pedido, sem o ficheiro
ter acabado, também conta como falha do ficheiro. No Unix, `fread` e `fwrite`
repetem `EINTR`, como `pread` e `pwrite`. Conteúdo danificado também pode
provocar uma escrita impossível, por isso, depois da última falha, uma leitura
simples decide. Ler para lá do fim conta como dano, porque o ficheiro está
incompleto.

## Base de dados

- `open()` escreve de novo a raiz em uso e confirma-a. Se falhar, avisa no log e
  abre na mesma. O commit seguinte volta a tentar antes de escrever blocos.
- `rollback()` fecha a base se falhar.
- Os blocos que só a outra raiz usa ficam livres depois de a atual ser confirmada.
  Antes ficavam perdidos.
- O destrutor regista o erro em vez de terminar o processo. Sem isto, um mundo que
  passou a abrir com o disco cheio terminava o jogo ao fechar. São as mesmas linhas
  do #377, tal como o fecho explícito em `applyWorldChunksUpdate`.

Sem mudança de formato, protocolo, API Lua ou configuração.

## Validação

Windows, MSVC, só com os ficheiros envolvidos:

- `btree_database_crash_test.cpp` e `btree_database_test.cpp`: 16 de 16. Sem a
  correção falham 4 dos 5 testes novos. O quinto, leitura falhada ao abrir, já
  passava na base de dados; o erro estava em quem a chama.
- `world_file_open_test.cpp`, novo: 10 de 10, com ficheiros bloqueados pelo
  sistema. Com a regra antiga falham os 5 que tratam de ficheiros inacessíveis.
  `WorldStorage` foi substituído por uma versão mínima sobre a mesma base de dados.
- Simulação de cortes e falhas, com a base de dados deste ramo: 1,8 milhões de
  pontos, 0 mundos danificados.

Linux, gcc, `linux-release` sem GUI, `-O3 -ffast-math`: `core_tests` 228 de 228
e `client_world_chunks_tests` 32 de 32, incluindo leitura curta, `EINTR` e mundo
danificado que continua a poder ser substituído. A interceção de `read` e
`write` nos testes só identifica o ficheiro armado e não usa estado C++ por
construir. As chamadas em `UniverseServer` não têm teste automático. O jogo não
foi aberto. Windows e macOS não foram recompilados neste passo.

## O que continua

- Um planeta que se lê mas falha ao iniciar por outra razão, como um mod em falta
  ou um erro de script, continua a ir para `.fail`.
- Um setor avariado do disco dá erro em cada viagem, em vez de um planeta novo.
- `.system`, `universe.dat`, `tempworlds.index`, `.clientcontext` e
  `universeclient.dat` continuam a ser renomeados com qualquer erro.
