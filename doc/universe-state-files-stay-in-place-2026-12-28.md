# Ficheiros de estado do universo ficam no sítio

Data: 28/12/2026. Branch `cursor/keep-state-files-bbcc`, sobre o #381
(`9991224f`). Continua
[Mundos legíveis ficam no sítio](readable-worlds-stay-in-place-2026-12-28.md).

## Problema

`universe.dat`, `.system`, `tempworlds.index`, `.clientcontext` e
`universeclient.dat` eram renomeados para `.fail` com qualquer erro de leitura. Um
antivírus ou a cópia na nuvem bastava para o universo recomeçar com outro
identificador, o jogador perder a localização da nave ou os mundos temporários
serem apagados sem cópia.

## Regra

Cada ficheiro é lido até 3 vezes, com 250 ms entre tentativas. Só vai para `.fail`
se for lido e o conteúdo não servir. Se não abre ou não se lê, fica igual e nada é
gravado por cima. A mensagem diz qual é o ficheiro e que nada se perdeu.

| Ficheiro | Inacessível | Danificado |
| --- | --- | --- |
| `universe.dat` | O servidor não arranca | `.fail` e valores iniciais, como antes |
| `tempworlds.index` | O servidor arranca, não apaga mundos temporários e avisa os administradores. Volta a tentar em cada gravação e junta as duas listas | `.fail`; os mundos temporários também vão para `.fail` em vez de serem apagados |
| `.system`, ao entrar | A entrada é recusada | `.fail` e sistema novo, como antes |
| `.system`, em viagem | A nave volta para onde estava, com aviso | `.fail` e sistema novo, como antes |
| `.clientcontext` | A entrada é recusada | `.fail` e dados iniciais, como antes |
| `universeclient.dat` | Joga-se com aviso e o ficheiro não é gravado. Com `consistentClientUuid`, a ligação é recusada | `.fail` e identificador novo, como antes |

## Viagem falhada

- Quem está num mundo fica nele e vê a mensagem do ficheiro.
- Quem não está em nenhum, por ter entrado já num planeta inacessível, vai para a
  nave com a mensagem. Antes ficava sem mundo até sair do jogo.
- Se a nave também falhar, é desligado com a mensagem. Não há nova tentativa.
- O mesmo vale para um ponto de chegada inválido.
- O tamanho de uma instância temporária é lido dentro das 3 tentativas. Antes, um
  bloqueio nesse instante falhava à primeira.

## Locks

As esperas não seguram locks do servidor. Os `.system` são lidos numa thread
própria e a nave só sai do sistema atual quando o novo está pronto.

`acceptConnection` já não espera pelo lock de escrita dos clientes. A thread do
servidor pede o de leitura duas vezes seguidas em alguns sítios, e um escritor à
espera bloqueia o segundo pedido. Os testes novos apanharam esse bloqueio, que já
era possível antes. Um administrador com o mesmo UUID continua a ter prioridade,
mas quem desliga o outro jogador é a thread do servidor.

Sem mudança de formato, protocolo, API Lua ou configuração.

## Validação

Windows, MSVC. O código foi compilado com dois ajustes locais, fora do ramo, em
ficheiros que este PR não altera e que o MSVC recusa.

- `state_file_test.cpp`, novo: 15 testes com um servidor real. Sem a correção
  falham 8, pelo menos um por ficheiro. Os outros 7 protegem o que já funcionava.
- `client_world_chunks_tests` completo: ver o PR para o resultado neste commit.
- Entradas simultâneas: 60 repetições sem bloqueio.
- Cenário sem interface, com os assets do jogo e ficheiros bloqueados pelo sistema:
  planeta, viagem a partir da nave, `.system` em voo e instância temporária. Passa
  com a correção; sem ela, 8 verificações falham.

Só por leitura: o erro no ecrã quando o servidor local não arranca, em
`StarClientApplication.cpp`, e a recusa com `consistentClientUuid`. O jogo não foi
aberto.

## O que continua

- Um ficheiro que se lê mas não carrega, por falta de um mod ou por ser de uma
  versão mais nova, continua a ir para `.fail`.
- O combustível não é devolvido quando a nave volta para trás.
- Se o índice ficar inacessível até o servidor fechar, os mundos temporários
  criados nessa sessão são apagados no arranque seguinte.
- Uma gravação falhada de um `.system` ativo termina a thread desse sistema. O #378
  trata disso.
