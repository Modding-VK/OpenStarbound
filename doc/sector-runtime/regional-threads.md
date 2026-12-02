# Threads dedicadas e propriedade regional

[Índice](README.md) · [WorldThread](worldthread.md) · [Compatibilidade](compatibility.md)

## Propósito e decisão de unidade

Permitir progresso autoritativo simultâneo dentro do mesmo mundo, distribuindo
estado entre donos exclusivos. A unidade vigente é a **região lógica 2×2**:
até quatro setores físicos 32×32, com uma thread dedicada do sistema operacional.
Uma região não troca sua simulação com outra dentro de uma pool. Jobs de
terreno, decode e GPU continuam em executores auxiliares.

Essa regra consolida a decisão no início do
[plano regional anterior](../world-region-rework-advanced-concept.md).
As passagens que ainda descreviam até quatro threads para uma região foram
alinhadas a essa decisão na documentação; a formulação antiga fica no Git.

## Estado real

`WorldRegionPartition` define a geometria. O coordenador observa metadados e
revalida turnos em sombra. Em 27/11/2026,
[`WorldRegionOwnerRegistry`](../sector-runtime-r1-region-owner-identity-2026-11-27.md)
acrescenta identidade e lifecycle de dona (admit/release/drain) sem thread OS
nem publicação autoritativa. Em seguida,
[`WorldRegionBorderLedger`](../sector-runtime-r1-border-runtime-2026-11-27.md) e
[`WorldRegionRuntimeCoordinator`](../sector-runtime-r1-border-runtime-2026-11-27.md)
cobrem o primeiro recorte de bordas confirmadas (REG-02) e coordenação central
sem publicação de simulação (WT-05).
[`WorldRegionLocalStateLedger`](../sector-runtime-r1-local-checkpoint-2026-11-27.md)
e
[`WorldRegionCheckpointBarrier`](../sector-runtime-r1-local-checkpoint-2026-11-27.md)
registram inventário de autoridade local e a barreira de passo comum (IO-03).
Em seguida,
[`WorldRegionBorderOutline`](../sector-runtime-r1-border-outline-epoch-2026-11-27.md)
e `retireAll` cobrem contorno geométrico/parcial e aposentadoria simulada de
epoch, ainda sem thread OS.
[`WorldRegionAuthoritativeOwnerLedger`](../sector-runtime-r1-authoritative-owner-2026-11-27.md)
promove donas Active a autoridade exclusiva de escrita por identidade-valor.
[`WorldRegionOwnerThreadStubLedger`](../sector-runtime-r1-thread-stub-cpu-2026-11-27.md)
sobe um OS thread real de CPU (sem WorldServer/Lua).
[`WorldRegionOwnerLocalShadowLedger`](../sector-runtime-r1-local-shadow-owner-2026-11-28.md)
avança além do stub: a thread dona aplica mailbox exclusiva de kinds/borda/
checkpoint em sombra local. O tip
[m75 gtest](../sector-runtime-r1-m75-gtest-2026-11-28.md) acrescenta payloads
opacos, dual-mode legado/regional, FakeJournal e suite `WorldRegionM75Test`
com **CLAIM 75%** sombra local cloud-safe (CI NoAssets PASS). Os previews não
executam simulação ou instalação no WorldServer vivo (gate 100%). A WorldThread
central ainda é a dona do mundo no runtime atual.

## REG-01 — Lifecycle e identidade da dona

A primeira carga efetiva de um setor para Tiles/Entities dá origem à thread
de sua região; o unload do último membro encerra a thread após drain. Apenas
enfileirar um setor não cria uma dona. O preview atual instala tiles antes do
callback; a transferência autoritativa futura precisará de fronteira explícita
antes de conceder acesso local.

Manter epoch de mundo, geração da região e referência à dona. Endereço de
objeto/thread não é identidade. Falha de criação deve impedir a ativação do
modo regional afetado e preservar recuperação por uma fronteira consistente.
Não alterar interesse, TTL ou `keepAlive` para caber num limite de threads.

Dados preparados em RAM não são carga ativa de `WorldStorage`; o prefetch
privado não deve criar artificialmente milhares de donos de simulação.

## REG-02 — Estado local e visões de borda

Inventariar tiles, líquidos, colisão, entidades ancoradas, fios, dano e Lua
local que cada dona possui. Consultas externas usam snapshots confirmados,
com idade e revisão. Região ausente é indisponível, não terreno vazio.
Regiões parciais e wrap horizontal usam `WorldGeometry` canônica.

Durante um turno, somente a dona escreve seu estado. Uma área visual ou
metaboundbox atravessando a fronteira não concede escrita à região vizinha.
Índices globais e referências de entidades têm contrato próprio de publicação.

## REG-03 — Tempo e operações entre regiões

Primeiro alvo: passo lógico comum, entradas sequenciadas e publicação
confirmada na fronteira do passo. Cada thread executa no máximo um turno
local aplicável, produzindo intenções remotas versionadas. Conclusão mais
rápida não decide a ordem de conflito.

Primeiro recorte em sombra (`WorldRegionCrossOpShadow`, branch
`cursor/r2-regional-ops-9f77`): intenções versionadas, reserva exclusiva do
footprint em ordem lexicográfica, Conflict sem hold parcial e
commit/rejeição/timeout. Não concede dona autoritativa nem remove a barreira
de passo. Ver [relatório](../sector-runtime-r2-cross-op-shadow-2026-11-27.md).

Além da sombra: `WorldRegionAuthoritativeOps` exige
`WorldRegionAuthoritativeOwner` (R1) em origem/alvos antes de propor. Harness
Active sozinho é recusado. Ver
[ops autoritativas](../sector-runtime-r2-authoritative-ops-2026-11-27.md).

Marco 50% local (`WorldRegionOpsLocalShadow`): propose→reserve→commit só com
workers LocalShadow Running e barreira de passo compartilhada (IO-03) antes do
commit. Sem rede/multiplayer vivo. Ver
[ops local-shadow](../sector-runtime-r2-ops-local-shadow-2026-11-28.md).

Marco 75% local (**CLAIM**): `WorldRegionOpsM75` /
`WorldRegionShadowCrossMailbox` (enqueue/ACK/reserveOrdered/tokens). Ver
[m75 claim](../sector-runtime-r2-m75-claim-2026-11-28.md).

Operações multirregião reservam footprint completo numa ordem estável, sem
Lua segurando locks de outros donos e sem espera circular entre threads.
Definir commit/rejeição, timeout e recuperação. Fios, líquidos e roteadores
não são independentes só porque têm âncoras em regiões diferentes.

Passos realmente independentes / mailbox viva entre processos são entrega 100%,
condicionada a protocolo de relógio, mensagens, clientes e checkpoint. Remover
a barreira global antes disso cria leituras de futuros incompatíveis.

## REG-04 — Transferência de entidades

Uma entidade tem `(EntityId, incarnation, ownerGeneration)` e no máximo uma
dona autoritativa por passo. Origem prepara transferência, destino valida e
o commit atualiza dono/índice/rede conjuntamente. Mensagens antigas são
rejeitadas; idempotência impede update, item ou dano duplicado.

Primeiro recorte em sombra (`WorldRegionEntityHandoffShadow`): seed exclusivo,
um Prepared por entidade, commit com checagem de geração, rejeição e
idempotência por passo. Sem índice/rede vivos. Ver
[relatório](../sector-runtime-r2-entity-handoff-shadow-2026-11-27.md).

Além da sombra: prepare via `WorldRegionAuthoritativeOps` exige origem e
destino Authoritative.

Marco 50% local: handoff prepare→commit entre duas donas LocalShadow com
índice de dono sombra apenas (sem peers/sockets). Ver
[ops local-shadow](../sector-runtime-r2-ops-local-shadow-2026-11-28.md).

Marco 75% (**CLAIM**): `WorldRegionShadowEntityIndex` (tipos + crossIntent gate).

Manter a autoridade atual de jogadores, entidades master do cliente,
monstros, veículos e stagehands conforme o tipo. Projeções de leitura não
executam IA. Essa tarefa não retoma externalização de NPCs, que segue suspensa.

## REG-05 — Falha, checkpoint e custo de escala

Uma falha invalida saídas ainda não confirmadas e interrompe o passo afetado.
Retorno ao legado exige checkpoint consistente ou novo carregamento. Não
reaproveitar uma região parcialmente publicada como se tivesse sido revertida.

Primeiro recorte em sombra (`WorldRegionRecoveryShadow`): unconfirmed → fail
(invalida e mantém marca parcial) → checkpoint consistente ou `reloadLegacy`.
Sem métricas de custo de threads. Ver
[relatório](../sector-runtime-r2-recovery-shadow-2026-11-27.md).

Além da sombra: `noteUnconfirmed` via gate exige região Authoritative.

Marco 50% local: fail invalida unconfirmed; checkpoint consistente de peers;
`WorldRegionOpsLocalCostSnapshot` cobre shadows/reservas/barrier waits sem
save `.world` real. Ver
[ops local-shadow](../sector-runtime-r2-ops-local-shadow-2026-11-28.md).

Marco 75% (**CLAIM**): recovery FakeJournal + scale harness + legacy opt-out.

Medir pilhas, memória por thread, criação/join, latência de acordar, threads
simultaneamente prontas, custo da barreira, mensagens e regiões lentas sob
carga viva (100%). Threads sem trabalho aguardam condição. Muitas threads
dedicadas não significam muitos núcleos disponíveis; orçamento dos jobs
auxiliares considera a simulação.

Se o custo das threads for inviável, manter o modo regional desligado naquele
cenário até uma decisão documentada. Trocar por pool de simulação ou alterar
regras de carga é uma mudança de arquitetura separada.

## Melhoria esperada e aceitação

Espera-se sobreposição de updates locais independentes e menor concentração
na thread central. Bases que compartilham muitas redes ou callbacks globais
podem continuar serializadas; isso precisa aparecer nas métricas.

Aceitação: exclusão de dona, zero update duplicado, equivalência nas bordas,
handoff rastreável, saves consistentes, multiplayer, falha recuperável e ganho
líquido incluindo overhead. Dependências: [compatibilidade](compatibility.md),
[persistência](io-persistence-network.md), [scheduler](dependency-scheduler.md)
e matriz de [validação](validation-and-telemetry.md). A sequência regional fica
separada de H0–H5 no [roadmap](roadmap.md).
