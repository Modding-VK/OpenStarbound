# Teto de trabalho em voo e prioridade do setor perto do jogador

**Data:** 01/01/2027. **Branch:** `cursor/c2me-teto-prioridade-ebca`, a partir de `cursor/integration-sector-runtime-7342` @ `0c9f08ef`.

[Painel](sector-runtime/progress.md) · [Checklist](regional-runtime-execution-checklist.md) · [Janela lógica](sector-runtime/janela-logica-filas-thread.md)

## Objetivo

Implementar só as etapas 2 e 3 do plano de adequação C2ME: um teto de trabalho em voo para geração e carga, e a prioridade do setor sob o jogador e à frente do movimento. A etapa 1, trabalho do preview desligado fora do tick, fica com outro ramo. Este ramo não a refaz.

Os números do C2ME não entram. O teto 32 do pool e o teto 8 das leases continuam como limites de memória já presentes neste código. Não são uma medição nova e não substituem a reserva de núcleos.

## Configuração observada

Build Linux `linux-release` a partir de `source/`, com `STAR_BUILD_GUI=OFF`. A máquina de teste tem 4 núcleos. `reservedSystemWorkers` fica no valor por omissão, 1. O teto em voo nessa máquina é 3. O jogo não foi aberto. Não há captura Tracy.

## O que mudou

Pool, leases e threads de região ficam contados em separado.

- **Teto em voo.** `logicalSectorInFlightCeiling` é o número de núcleos menos `reservedSystemWorkers` (omissão 1). Com um núcleo, o teto fica 1. Esse teto cobre geração e carga.
- **Pool `WorldSectorGeneration`.** O tamanho sai de `logicalSectorGenerationWorkerCount`. `sectorWorkers` 0 em `legacy` continua 0. Um valor explícito continua a servir para A/B, depois o teto de reserva e o limite 32 aplicam-se. Uma troca de modo ou de contagem redimensiona o pool quando não há trabalho ativo nem em fila.
- **Leases de cálculo.** `legacy` fica em 1. Os outros modos usam o menor entre o teto em voo e 8. Numa máquina de 4 núcleos, com a reserva 1, passam a 3. Numa de 64 núcleos, o limite de memória 8 continua a ser o mais apertado. `WorldGenerator` atualiza o limite quando o modo muda.
- **Threads de região.** Continua uma thread por região publicada, mesmo acima do número de núcleos. O prazo da passagem continua 4, 8 ou 12 ms e não reduz esse número. O que o teto limita é quantas dessas threads avançam um setor ao mesmo tempo. `legacy` deixa um avanço em voo. Os outros modos usam o teto em voo. A leitura do disco do preview corre dentro desse avanço, por isso a carga entra no mesmo teto. Com o preview desligado, a descodificação de setor gravado usa o mesmo pool, já limitado pelo teto. A carga síncrona completa no fio que a pede fica para a etapa 4.

Ordem das filas:

- **Preview desligado.** `generateQueue` serve primeiro o setor mais perto do jogador mais próximo. À mesma distância, o setor à frente do movimento passa à frente do setor atrás. O empate seguinte usa y e depois x.
- **Preview ligado.** A fila da região usa a mesma proximidade e a mesma direção. Depois vem o nível de geração, y e x. Sem amostras de jogador, a ordem antiga mantém-se: nível, y, x. O host escreve as amostras na lista da passagem; a pontuação não parte de infinito, porque o build de release usa `-ffast-math`.
- O setor sob o jogador é o mais perto. Não há raio fixo. A distância horizontal usa o wrap do mundo.

`WorldServer::update` grava a posição e a velocidade dos jogadores antes de gerar ou de publicar a janela.

Os testes do conjunto de templates publicam várias regiões e precisam de as ver a pedir leases ao mesmo tempo. O host desses testes sobe o teto de avanços. O host do mundo continua a usar o orçamento.

As declarações de foco do jogador ficaram depois de `setUpdateProfilingEnabled` e de `noteLogicalWindowInterest`, para o ramo da etapa 1 poder inserir os seus métodos junto de `logicalComputeLeaseLimit`.

## Compatibilidade

`logicalWindowPreview` continua desligado por padrão. Saves, protocolo e o caminho CPU não mudam de formato. `sectorWorkers` continua a nomear o pool do preview desligado. A janela publicada e o halo não mudam.

Não há medição de setores por segundo nesta entrega.

## Validação

Corrido neste ramo, preset `linux-release`, depois da correção do host de teste do pool e da relocalização dos métodos de foco:

- `logical_sector_performance_budget_tests`: 7/7. Inclui a reserva de um núcleo em 4 e em 8 núcleos, o pool explícito 32 cortado para 3 numa máquina de 4 núcleos, e a ordem jogador, movimento, borda.
- `world_generation_contract_tests` com filtro `LogicalWindowRuntimeTest.*:LogicalTemplatePoolTest.*`: 41/41. Inclui a fila da região a servir o setor do jogador e o setor à frente do movimento, e `legacy` a manter um avanço em voo com três regiões publicadas.
- `logical_window_sector_table_tests`: 4/4. Um mundo novo usa as leases do orçamento e segue uma troca de modo.
- `logical_window_preview_toggle_tests`: 13/13.

A primeira corrida do pool falhou em `StopFinishesTheCommitsQueuedBehindTheLiveLock` e `StopReturnsEveryLeaseWhileRegionThreadsWait`. A causa foi o teto `legacy` de um avanço: o host de teste ficava no modo por omissão e as regiões não chegavam juntas ao pool. Com o teto de teste em 64, os dois casos passaram.

Não houve Actions.

## Limitações

- O redimensionamento do pool espera que o pool esteja parado. Um modo novo pode ficar pendente enquanto ainda há geração ou descodificação em curso.
- O teto 8 das leases e o teto 32 do pool continuam limites de memória deste projeto. Não foram remedidos aqui.
- A etapa 1 está no ramo `cursor/c2me-trabalho-fora-tick-7342` @ `90d963b2` e toca `StarWorldGeneration`, `StarWorldServer`, `StarWorldStorage` e o teste da tabela de setores. Uma junção textual de três vias contra esse ramo, com a base `0c9f08ef`, não deixou marcadores de conflito depois da relocalização. A junção semântica fica para a integração. Este ramo não absorve a etapa 1.
- Não houve merge nem alteração de `main`.

## Próximo passo

Rever o PR contra `cursor/integration-sector-runtime-7342`, sem merge. A integração com a etapa 1 fica para depois dessa revisão.
