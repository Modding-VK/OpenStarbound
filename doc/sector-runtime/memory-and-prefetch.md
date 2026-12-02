# RAM, produtos residentes e antecipação da rota

[Índice](README.md) · [CPU](cpu-and-stages.md) · [IO](io-persistence-network.md)

## Propósito e ganho esperado

Usar memória disponível para que o próximo setor e seus auxiliares já tenham
produtos calculados quando forem necessários. Evitar recomputação, decode
repetido e descarte de resultados úteis. A antecipação cresce com recursos
livres e probabilidade de consumo, mantendo limite processual verificável.

## RAM-01 — Reserva e contabilização de bytes

Reservar antes de alocar/copiar. Contabilizar inputs, outputs, campos,
templates privados, estruturas compiladas, staging e buffers transitórios.
Referência compartilhada deve contar bytes únicos, além do overhead de
índices/consumidores. Os contadores atuais de arrays são rasos e não representam
todo o custo de memória do motor.

Manter orçamento por processo e cotas por classe/mundo; vários mundos não
podem multiplicar silenciosamente um limite pensado para um só. Resultados
prontos preservam sua reserva até consumo/descarte e GPUs preservam buffers
até a conclusão física, mesmo após cancelamento lógico.

RAM e VRAM têm contabilidade separada em GPU dedicada. Em memória unificada,
os buffers GPU também ocupam o orçamento do sistema. Não contar o mesmo
buffer duas vezes nem presumir que VRAM anunciada esteja toda livre.

Primeiro recorte de H0 implementado: `WorldGenerationTaskPreparation` reserva
chave/bytes antes das cópias de BaseTiles/halo e desfaz uma preparação ainda
não submetida no retorno antecipado ou exceção. O registro da pendência é
alocado antes do dispatch; o handoff preserva a reserva normal até o drain.
O produto quantidade × tamanho é verificado contra overflow, sem alterar
os limites de tarefas/bytes existentes. Ver
[relatório e escopo](../sector-runtime-h0-memory-admission-2026-11-09.md).

O [recorte processual seguinte](../sector-runtime-h0-process-memory-2026-11-09.md)
adiciona um ledger compartilhado para as reservas de arrays privados, ligado
ao lifetime dos dados e não apenas à tarefa. Referências ao mesmo wrapper
contam uma vez; fechar o mundo não esquece buffers retidos pelo worker ou pela
promise. A publicação de BaseTiles transfere o array ao mundo vivo e encerra
sua classificação privada quando o último wrapper termina.

O ledger runtime é observacional, sem novo teto global; cotas locais continuam
iguais. O teto finito da API é usado apenas em testes isolados. Isso não mede
RSS e não conclui o orçamento processual de RAM-01.

O [terceiro recorte](../sector-runtime-h0-retained-estimates-2026-11-09.md), em
`803d4cf7`, acrescenta um modelo **v1** de estimativas, separado dos arrays.
Templates Json imutáveis são deduplicados por shared ownership entre handles
rastreados; metadados e planos variáveis acompanham seus donos. Essa coleta
exige profiling regional; não altera admissão nem mede todo o heap. O relatório
detalha fórmulas, limites e custo diagnóstico ainda sem benchmark.

O [quarto recorte](../sector-runtime-h0-worker-cache-2026-11-09.md), `739067b1`,
acompanha o template privado/LRU por worker até a saída da thread, sem depender
do profiling para a cobrança básica. Soma objeto e storage solicitado do
BlockAllocator (blocos, buckets e metadados de pool), atualizado no fim do job,
não todo o grafo decodificado ou o pico durante rehash. Não muda cotas/política
de cache; o custo adicional ainda precisa de benchmark.

O [recorte dos buffers variáveis](../sector-runtime-h0-output-buffers-2026-11-09.md),
`34c76ea3`, reserva cada pedido dos vetores de candidatos/planos antes de alocar,
incluindo sobreposição em realocação e retenção até o último consumidor físico.
Funciona sem profiling e nos dois caminhos. Pré-reserva dos descritores e
consumo por handle da promise removem realocações de saída e cópia no commit.
O modelo de estimativas passa a 2 para não cobrar novamente a capacidade do
buffer; heaps internos de elementos continuam parcialmente fora.

O [recorte dos inputs compartilhados](../sector-runtime-h0-distribution-bundles-2026-11-09.md),
`887149c0`, mantém uma cópia snapshot-equivalente por pedido enfileirado,
compartilhada const nas capturas seguintes. Original adotado e backing conhecido
Perlin/vetores/nomes rastreados sem profiling; pedidos do objeto/control block
e vetor do bundle reservados antes de alocar. Modelo geral de estimativas 3;
não é limite superior dos heaps profundos nem medição de ganho no jogo.

O [recorte de saída/temporários](../sector-runtime-h0-planning-storage-2026-11-09.md),
`cad311d1`, compartilha uma string imutável por nome distinto na invocação.
O índice temporário e objetos usam allocator rastreado; backing de String é
estimado/reconciliado uma vez por dono, mesmo sem profiling. Modelo geral 4.
Scratch só conserva capacidade sem inputs MicroDungeonNames, pois cópias
durante crescimento podem alterar escolhas. Não é cache global ou teto hard.

O [recorte dos payloads](../sector-runtime-h0-candidate-payloads-2026-11-09.md),
`25cecf95`, estima backing conhecido antes da factory/crescimento dos candidatos
e o retém até destruir o container. Reconciliado por elemento, crescimento e
sort, sem pré-reserva/cópia extra de elementos. Amplia strings/listas públicas
dos seis variants; Json e privados permanecem opacos. Modelos geral 5,
distribuições 2 e payloads 1. É estimativa, não orçamento hard completo.

O [recorte de temporários](../sector-runtime-h0-temporary-storage-2026-11-09.md),
`c4d7ddb3`, acompanha cinco listas potenciais por entrada, sua cópia de validação
e scratch com quatro posições e um registro agregado por job. Originais são
adotados após construir; previsão de saída/cópia vem antes da cópia. Release
segue destruição física, inclusive capacidade retida após clear e transferência
para o parâmetro/saída. Modelos geral 6/temporários 1; não é teto profundo hard.

O [recorte dos containers](../sector-runtime-h0-container-storage-2026-11-09.md),
`730e36ba`, usa capacidade × sizeof(Bucket) para nomes, incluindo vazios,
sentinela, hash e padding; substitui a antiga parcela size × sizeof(String).
Grass/bush/ambas as árvores incluem pares ocupados dos fatores de dano,
não overhead dos nós std::map/malloc. Consultas const O(1), sem novo allocator,
layout, cópia ou alocação. Modelos geral 7/distribuições 3/payloads 2/temporários 2;
nomes de saída/buffers/cache de worker mantêm modelo próprio 1. Json continua
opaco e não há novo teto ou admissão. Sizing adicional precisa de benchmark.

O [recorte do Json](../sector-runtime-h0-json-storage-2026-11-09.md), `45db2402`,
inclui vetor completo de buckets e capacidade UTF-8 das chaves de JsonObject,
com cobrança canônica por owner. Objetos cujas chaves não cabem no limite
diagnóstico são explicitamente omitidos, sem alterar o input ou registrar
tamanho parcial conflitante. Modelos geral 8/Json 2; demais versões próprias
mantidas. Continua restrito a handles de templates/profiling, não Json interno
dos BiomeItem; nós/allocator e teto processual permanecem abertos.

O [recorte de Json enfileirado](../sector-runtime-h0-variant-json-2026-11-09.md),
`49a12fbf`, enumera Json dos seis variants nas duas listas físicas sem copiar
itens. Floresta com limite único e deduplicação por owner compartilhada com
templates; o mesmo handle acompanha entrada original, bundle e consumidores
até o último uso. Freeze não refaz scan e preserva a cópia existente. Sem raízes
de heap não aloca tracker vazio; coleta continua diagnóstica. Modelos geral 9,
Json 2 e Json enfileirado 1; outras fórmulas/versões próprias mantidas.

O [recorte do envelope](../sector-runtime-h0-memory-envelope-2026-11-09.md),
`ada755bf`/`0915af25`, consolida as 14 classes em payloads de arrays, requests de allocator
e estimativas, com verificação de somas/recursos e qualidade separada de
completude. O [contrato de cobertura/exclusões e pressão](../sector-runtime-memory-envelope.md)
é a referência para delimitar um orçamento futuro. Modelo de pressão isolado
com histerese protege headroom urgente nas recomendações; não é chamado pela
admissão do jogo. Só a amostragem do envelope está integrada ao profiling.
Envelope modelo 1, fórmulas/limites anteriores mantidos, RAM-01 parcial.

O [recorte de admissão atômica](../sector-runtime-h0-atomic-memory-2026-11-09.md),
`4b5aed18`, integra política ao ledger opt-in sob o mesmo mutex da cobrança.
reserve/Json novo/delta positivo e requests de allocator preservam demanda e
headroom; reuso/shrink/liberação não fingem crescimento. Fachadas compartilham
estado, não cotas independentes. Singleton do jogo continua desligado, sem
limites/defaults novos. Admissão modelo 1; aquele recorte antecede a reserva composta.

O [recorte composto](../sector-runtime-h0-composite-memory-2026-11-09.md), `dd59f3b4`,
admite todas as parcelas do batch ou nenhuma sob o mesmo mutex. Primeiro produtor:
BaseTiles declara Visible (demanda padrão anterior), array input/output in place
cobrado uma vez e sizeof(WorldTemplate) inicial antes do dispatch. Cache consome
o token ou devolve previsão no hit, mantendo entrada antiga no overlap. Ledger/
demanda entram na identidade do cache. Crescimento interno continua estimado;
metadados, Json e planejador não migrados. Pressão padrão desligada; RAM-01 parcial.

O [recorte variável](../sector-runtime-h0-variable-memory-2026-11-09.md), `8b68ab6a`,
acrescenta status atômico ao batch e protocolo limitado de retry owner-thread
para produtores puros. Abandona previsão insuficiente antes de alocar saída maior;
weak fences exigem liberação de todos os tokens físicos anteriores. Deferred
exige novo evento útil do owner, não cada poll; Impossible/Invalid e limite de
tentativas são terminais. A política não espera no worker nem cria eventos.
Fixture com dois workers/resultados retidos progride e confere bytes; não prova
progresso do jogo. Retry/allocator de crédito ainda não ligados aos produtores
reais. Ledger/demanda fixos; exceções não viram saída vazia ou retry automático.

O [recorte de capacidade](../sector-runtime-h0-capacity-kernel-2026-11-09.md), `8e190742`,
substitui o evento manual por revisão release/shrink do próprio ledger, capturada
atomicamente em Deferred. Retry modelo 2 consulta esse sinal no próximo poll,
sem callbacks/wakeup e sem ignorar fences físicas. Sinal é capacidade declarada,
inclusive estimativas, não RAM/RSS livre. Saturação deixa de suprimir consultas,
sem wrap. Ainda não existe consumidor de retry no jogo, provider ou limite novo.
O subkernel escalar de líquido real prepara a fronteira de equivalência;
identidade/contexto completo e demanda real seguem pendentes.

O [ticket/comparador BaseTiles](../sector-runtime-h0-base-tiles-identity-2026-11-09.md),
`f7785963`, mantém o array físico e as revisões como guards vivos, além da identidade
por admissão. Não usa hash/cópia do payload no hot path. O Pending/resultado/capture
carrega mais metadata; sizeof(PendingBaseTiles) reflete isso na estimativa existente.
Comparator diagnóstico cobre campos inicializados, não força registro de bytes
ou teto novo. [Contrato](../sector-runtime-base-tiles-contract.md): ticket não
é contexto profundo/cache key; Keep conserva a dependência do líquido anterior.

Os [inputs escalares BaseTiles](../sector-runtime-h0-base-tile-inputs-2026-11-09.md)
são valores locais sem heap; resolver é referência emprestada, não novo snapshot
ou cache. Não acrescentam classe/estimativa de payload, scan, reserva ou teto.
Ticket/produto/líquido seguem modelo 1; retry 2 e envelope/admissão 1 inalterados.
Contexto profundo e demanda real continuam pendentes.

As [observações diagnósticas](../sector-runtime-h0-base-tile-observations-2026-11-09.md)
já congelam retornos, não o contexto profundo. Storage fixo de 176 bytes/tile
nesta ABI: 176 KiB por setor cheio, excluindo origem/output/containers. Nenhum
registro é alocado/retido pelo produtor normal e nenhum byte é adicionado
implicitamente ao ledger. Não adotar fita residente como cache; futura integração
precisa reservar seu escopo antes de alocar.
O [catálogo compartilhado](../sector-runtime-h0-base-tile-lookup-context-2026-11-09.md)
usa oito bytes por chave única e backing fixo explícito: Context<32> tem 328 bytes
totais nesta ABI com scope 2 (320 no scope 1), 256 reservados de entradas, 48 ativos no cenário de seis chaves.
Não retém fita por tile e não aloca internamente. Não confundir bytes ativos com
reserva; futura admissão inclui objeto/donos e não recobra backing por leitor.
Fora do produtor normal, sem nova classe/fórmula/limite no ledger.
O [binding de fontes](../sector-runtime-h0-lookup-source-generations-2026-11-09.md)
liga relógios reais e handles fortes: 72 bytes de binding/64 de clock nesta ABI,
não incluindo control blocks ou as fontes inteiras retidas. Root tem shared clock,
Assets clock embutido e materiais versão escalar. Invalidar não libera fisicamente
fontes/caches/threads enquanto houver handles. Globals continuam fora do ledger
privado; futura admissão precisa escopo/donos completos, sem recobrança por leitor.
Os [leitores reais](../sector-runtime-h0-real-lookup-readers-2026-11-10.md)
já foram comparados com metadata controlada, sem ativar catálogo. Context<32>
continua 328 bytes; o cenário real de cinco chaves usa 40 bytes ativos, não
substitui a reserva de 256 bytes ou inclui as fontes retidas. Extração de headers/
leitores não altera campos/ownership. Próximo: lifecycle integrado de Root/assets
e contexto completo antes de sombra com bytes. Fixtures não medem heaps reais.
O [lifecycle de Assets](../sector-runtime-h0-assets-lifecycle-2026-11-10.md)
usa Assets real com arquivos de fixture e verifica que binding inválido conserva
o objeto até soltar o último handle. Workers reais encerram sem perder wakeup;
isso não é cancelamento de geração ou cobertura do heap global. Nenhuma nova
classe, fórmula ou cota. Root e o contexto completo continuam pendentes.

O [recorte de Root real](../sector-runtime-h0-root-lifecycle-2026-11-10.md)
confirma na factory e no parser de materiais a retenção de bancos antigos após
reload, sua liberação no último handle e retire no encerramento de Root.
Alvo opt-in com arquivos mínimos; não censo de heaps globais/Root::fullyLoad.
O [kernel de blockInfo](../sector-runtime-h0-block-info-kernel-2026-11-10.md)
separa cálculo e consultas sem fita residente por tile, std::function ou nova
classe/cota do ledger. O adapter é não proprietário e depende do template atual
do worker; não representa memória profunda congelada. Seletores ainda possuem
caches mutáveis exclusivos. Próximo: capturar inputs de custom terrain/config,
validar adapter/layout real e contabilizar o escopo privado antes da sombra.
Não ampliar cotas ou compartilhar seletores por serem const.

O [contexto de custom terrain](../sector-runtime-h0-custom-terrain-context-2026-11-10.md)
possui cópias profundas de polígonos/bounds e geometria/parâmetros por valor,
sem manter o template vivo. É move-only, com interface de leitura; o capture
reserva a lista uma vez, não por consulta. **Fora dos jobs normais e do ledger**:
não amplia nenhuma das 14 classes/cotas nem afirma teto de heap. Antes de usá-lo
em tarefas reais, admitir e contabilizar lista, vértices e lifetime até término
físico, compondo identidade/revalidação do contexto completo. Não copiar por
bloco ou interpretar ausência de owner retido como memória já contabilizada.

Os [inputs estáticos compostos](../sector-runtime-h0-block-info-static-inputs-2026-11-10.md)
retêm a **raiz Json inteira**, inclusive campos não usados, junto de custom
terrain. Medição opt-in usa captureWorldGenerationJson/modelo Json v2 existente:
mesmo backing é cobrado uma vez entre capturas rastreadas, e os tokens duram
até a última captura. Owners ordinários não rastreados continuam fora do escopo.
Visita limitada/recusa conserva dados e marca cobertura incompleta, nunca trunca
inputs. Wrapper/vetor de tokens/control blocks e heap dos polígonos não entram
nesse modelo; medição completa não equivale a admissão do contexto ou schema
válido. Nenhuma classe/cota nova ou adoção nos jobs normais.

O [ensaio de amostragem real/BaseTiles](../sector-runtime-h0-real-sector-sampling-2026-11-10.md)
executa construtor normal, layout/seletores simples/LRU e materiais parseados,
com arrays 32×32 completamente inicializados. Grafos montados por leitor no
teste não representam captura/admissão profunda de layout/biomas/seletores;
arrays diagnósticos usam ownership local, não são produtos admitidos no executor.
Não muda modelo/classe/cota ou integra os inputs capturados aos jobs.
Fechar noises/caches privados, cobertura/overlap e admissão antes de aumentar
paralelismo. RAM-01 permanece 25%, não censo de heap completo.

### Inventário de ownership e cobertura atual

| Produto/recurso | Dono e término da retenção | Contabilidade atual |
| --- | --- | --- |
| Array BaseTiles privado | wrapper capturado pelo worker e devolvido na promise; até descarte/publicação e último wrapper | reserva processual de `sizeof(Array)`, única por grupo |
| Halo do planejador | wrapper do snapshot, incluindo capturas da closure; não é parte da lista de planos | quantidade de arrays × `sizeof(Array)`; grupo único |
| Arrays autoritativos após publicação | `WorldStorage`/`TileSectorArray`, até unload | fora do ledger privado; não foram liberados fisicamente ao publicar |
| Template serializado | `TemplateStoreCache` e handles capturados nos jobs, até último tracker | Json v2: objeto + buckets completos + texto das chaves, arrays/strings com fórmulas anteriores; owner único entre handles rastreados; profiling regional; objeto truncado omitido explicitamente |
| Template privado/cache do worker | previsão enfileirada de BaseTiles, depois entrada de `WorldGenerationWorkerCache` thread-local até substituição/saída da thread e último uso | sizeof(WorldTemplate) antes do dispatch BaseTiles; token consumido sem recobrança ou liberado no hit; objeto + LRU observados nas fronteiras; layout/biomas/seletores fora |
| Revisões/referências no snapshot e pendências | snapshot assíncrono e registros pendentes, cada metadado com seu lifetime | representações/capacidades públicas com profiling regional; bundle compartilhado não é repetido por referência |
| Input de distribuição ainda não capturado | pedido enfileirado, até primeiro freeze ou retirada | estimativa do original já construído, incluindo container; não é reserva anterior à construção pelo chamador |
| Json dos variants enfileirados | handle da entrada original transferido ao bundle; até último consumidor físico | floresta diagnóstica na classe 2, owner único inclusive com templates; campos grass/bush/árvores/ObjectPool, sem cobrança duplicada em classes 9/12/13; Json ambiental/privado fora |
| Bundle imutável de distribuição enfileirada | fila, snapshots e worker; até último consumidor físico | pedidos do objeto/control block/vetor reservados antes de alocar; backing conhecido único estimado/reconciliado, sem profiling; modelo 7 inclui Perlin/vetores/strings públicas, buckets completos dos nomes e pares de fatores, não Json/overhead dos nós |
| Vetor intermediário de candidatos | planejamento síncrono/assíncrono, até retorno/unwind | pedido de buffer com header/padding, reservado antes de alocar; realocação mantém os dois buffers cobrados |
| Backing conhecido de candidatos/temporário da factory | token agregado no container; elementos destruídos antes do token | classe 12 estimada antes da factory/crescimento e reconciliada; modelo 7 inclui buckets completos de nomes e pares de fatores; Json/overhead dos nós excluídos; independe do profiling e não é teto profundo hard |
| Vetor de descritores de planos | local síncrono ou payload da promise, até último handle físico | reserva fixa por pedido de buffer; pré-reserva pelo número elegível; sem cópia no consumo |
| Nomes de saída compartilhados | handles const dos descritores; até último consumidor físico | fórmula de v4 mantida no modelo 9: backing de String estimado antes da cópia/reconciliado; objeto/control block reservado pelo allocator; não repetido por plano, SSO pode superestimar |
| Índice de nomes | local ao planejamento; destruído ao retornar | nodes/buckets reservados antes do raw allocator; keys apontam para strings possuídas, sem cópia da chave textual |
| Metadata do resultado assíncrono | token do resultado e referências retidas | fórmula de v4 mantida no modelo 9: objeto preparado após construir, com profiling regional; nomes e capacidade dos descritores cobrados separadamente |
| Listas potenciais ambientais/enfileiradas | escopos distintos locais ao ponto/colocação; destruição antes de liberar parcela | classe 13: capacidades e backing conhecido adotados após construção/população; não mede pico anterior à adoção |
| Cópia de validação | escopo privado e parâmetro movido do validador, dentro da operação | classe 13: previsão antes da cópia, uma cópia de elementos preservada; saída prevista cobre ponte de transferência |
| Scratch de itens válidos | escopo Output local ao planejamento; elementos limpos após captura, buffer no fim do job | classe 13 estimada: capacidade permanece cobrada após clear; inputs micro conservam crescimento/cópias legados; Json/privados e raw allocator ainda não são reserva hard |
| Buckets de MicroDungeonNames | set de cada valor original/cópia, até destruição; clear retém seu vetor | capacidade física × sizeof(Bucket), incluindo vazios/sentinela/padding, mais capacidades UTF-8 separadas; não soma String inline novamente; não inclui overhead do allocator |
| Fatores TileDamage de grass/bush/árvores | mapa privado de cada valor, até destruição | pares ocupados chave/valor incluídos; nós red-black/malloc e Json continuam opacos; consulta não troca std::map ou allocator |
| Decode de tiles salvos | caminhos específicos de `WorldStorage` | fora deste recorte |
| Tokens, control blocks e allocator | ledger/wrappers/containers | overhead geral fora; entram requests da LRU, buffers e control blocks de bundles/nomes alocados com allocator rastreado, não demais control blocks externos |

RAM-01 permanece aberto para o orçamento processual completo e os produtos
restantes. Não ampliar admissão com base apenas nesta contabilidade parcial.
SSO pode superestimar; Json, nós/allocator e containers não cobertos podem subestimar.
`complete` cobre travessia/aritmética do modelo, não o heap completo. O scan é
limitado a 32.768 valores; input inteiro é preservado ao truncar a estimativa.
Json v2 não cobra o objeto cujas chaves não cabem no allowance; contadores
expõem essa omissão. O limite de valores não garante teto em milissegundos:
iteradores de hash não vazio também podem percorrer slots vazios.
Json comum/assets/cache privado podem reter backing após o último tracker;
saldo zero não prova liberação física global. Também faltam custos transitórios
dos heaps internos dos elementos e cobertura profunda independente do profiling.
O cache privado pode persistir após mundo/inputs antigos saírem; sua contagem
não desaparece junto com os trackers de Json. Atualização após job não é reserva
antes de crescer. A falha de inserção do vetor do pool foi
[reproduzida/corrigida](../sector-runtime-h0-allocator-exception-2026-11-09.md)
em `1bd348e6`: seleção só é publicada após o vetor possuir o bloco, com retry
e contabilidade preservados. Injeção de exceção não conclui ensaios de pressão
real. As reservas anteriores ao crescimento agora cobrem os buffers, não todo
o heap de seus elementos. O bundle de distribuições também reserva seus
pedidos; a parcela aninhada continua estimada e pode omitir Json/nós/allocator.
`opaqueItems` explicita essa lacuna mesmo quando `complete` é verdadeiro.
O acompanhamento Json opcional do bundle usa `jsonAccounting()->complete`,
separado do estimateComplete dos campos conhecidos; opacidade dos variants
não foi removida. A floresta retém handles, não cópias profundas, e seu overhead
diagnóstico ainda é excluído. Consolidar envelope/exclusões/pressão para o
escopo antes de ampliar admissão; não exigir cada heap para H1 em sombra.
O envelope consolidado expõe essas fronteiras, não remove as exclusões. Próximo:
comparação do catálogo com os leitores do motor, cobertura/misses e reload/
hotReload com fontes antigas retidas antes de sombra por setor/cache com admissão/
bytes. Scope 2/binding já usam clocks reais, não são lease ou commit automático.
Inputs escalares, adaptador, observações e comparador já foram entregues,
não o contexto profundo; não antecipar consultas ou alterar cópias/RNG. Auditar
biomeTransition antes de normalizar snapshots e
ampliar pureza/demanda real com MOD-01/VAL-02 antes de replay. O protocolo de
saída variável continua validado em jobs controlados, não no produtor completo.
Batch de BaseTiles já evita admissão parcial do array/parcela inicial do template,
mas não garante seu crescimento completo nem progresso de todo DAG. A pressão
opt-in não foi ativada no jogo. Não há teto RSS ou orçamento finito
padrão; controlador processual/fairness e pressão externa ainda faltam.

## RAM-02 — Camadas de cache e invalidação

| Camada | Chave mínima conceitual | Evento que invalida |
| --- | --- | --- |
| Template privado | mundo/revisão/contexto | mudança de layout/parâmetros/geração |
| Campo puro | seed, coordenadas, versão do kernel e inputs | mudança de qualquer input descrito |
| Candidatos/vazio | revisão do template e das colocações | nova distribuição/colocação relevante |
| Decode salvo | storage epoch, ticket, versão dos bytes | write/unload/recarga posterior incompatível |
| Estrutura estática | geração de assets e formato intermediário | reload de assets ou compilador incompatível |
| Resultado de snapshot vivo | encarnação e read set completo | edição semântica, unload ou conflito |

Uma cache não amplia a validade de um resultado. Conservar o output só é útil
se sua identidade e seus inputs puderem ser verificados. Cache de terreno
puro não pode substituir um setor salvo modificado pelo jogador.

H2 em 50% sombra (`cursor/h2-products-prefetch-9f77`):
`WorldGenerationProductRevisionCache` admite entradas por kind/setor/revisões/
`worldId`, invalida por template/tile/asset, evicta sob capacidade, recusa
placeholders de 0 bytes e retém payloads opacos com `contentToken`
(`insertPayload`). Ver
[relatório inicial](../sector-runtime-h2-product-revision-cache-2026-11-27.md),
[retenção/prefetch/lote/IO](../sector-runtime-h2-resident-prefetch-batch-io-2026-11-27.md)
e [50% além da sombra](../sector-runtime-h2-prefetch-cache-50-2026-11-28.md).
`PreparedSector` amarra identidade/handle/`tryPreparePayload`/`tryShare` à
cache. Install WorldStorage vivo permanece 75%.

## RAM-03 — Política de retenção

Reter trabalho de maior benefício esperado: interesse visível, auxiliares
compartilhados, rota próxima, custo de recomputar e histórico de reutilização.
Sob pressão, reduzir primeiro especulação distante e resultados baratos.
LRU isolada pode expulsar uma dependência crítica; combinar recência com
demanda e referências ativas, sem tornar toda entrada permanentemente pinada.

Limites soft/hard e histerese evitam oscilações. Estimar pressão externa com
memória própria reclamável em conta: ocupar uma cache não deve disparar o
esvaziamento da mesma cache numa sequência infinita. Expiração de cache e
TTL de setor ativo são mecanismos distintos.

50% sombra: demanda/benefício, soft drain só de `Speculative`, hard eviction
ordenada, histerese até `resumeBytes`, fairness entre `worldId` acima da
quota justa e `applyExternalPressure` (teto externo sem medir RSS). RSS real
do processo permanece 75%.

## RAM-04 — Prefetch previsto e cobertura de dependências

Usar posição, velocidade, direção, destino conhecido e wrap. A faixa prevista
inclui os auxiliares das etapas, não só o retângulo visível imediato. Crescer
horizonte quando CPU/RAM/GPU estiverem livres e os resultados forem úteis;
encolher ao mudar de direção, teleportar ou acumular stale.

Reservar uma parcela configurável para antecipação enquanto houver backlog
visível, preservando a prioridade do setor urgente e a justiça entre jogadores.
Só preparar dados privados: não ativar scripts, entidades ou threads regionais
adicionais por manter um produto residente.

O prefetch atual de `WorldStorage`, que efetivamente carrega Tiles, conserva
seu lifecycle. A futura cache privada deve usar um estado distinto de carga;
misturar ambos alteraria TTL, callbacks e número de regiões carregadas.

50% sombra: `planWorldGenerationPrefetch` +
`staleWorldGenerationPrefetchSectors` / `dropStalePrefetchFromCache` /
`seedPrefetchPayloads` encolhem horizonte em mudança de rota e semeiam
payloads especulativos. Não carrega Tiles nem altera `WorldStorage` (75%).

## RAM-05 — Cancelamento e reaproveitamento

Retirar um consumidor não descarta um produto usado por outro pedido.
Cancelar um job invalidado sem reciclar buffers ainda em uso. Quando só muda
a prioridade, conservar o resultado válido e repriorizar o consumo. Quando
muda o input, recomputar ou revalidar apenas pelo contrato da camada.

Definir política de limpeza no fechamento de mundo e processo. Contextos
privados por worker precisam de teto e métricas de reconstrução para evitar
reter todos os mundos já visitados indefinidamente.

50% sombra: `acquireConsumer`/`releaseConsumer`, `closeWorld` e
`flushProcess`; entradas com consumidores ativos sobrevivem a
eviction/invalidação/clear parcial. Teardown acoplado ao WorldServer = 75%.

## Interfaces, métricas e aceitação

O [grafo](dependency-scheduler.md) fornece consumidores/prioridade; o governador
[CPU-05](cpu-and-stages.md) atribui capacidade; IO/GPU retornam produtos pelo
mesmo protocolo de resultado versionado.

Medir bytes únicos residentes e em voo, pico, falhas de reserva, hits úteis,
misses, expulsões, idade, taxa de consumo do prefetch e tempo economizado.
O volume cumulativo de snapshots não é pico de RAM. Medir também custo de
cópia e pressão de banda/cache: RAM abundante não elimina esse custo.

Aceitação: ganho em revisita/antecipação, limites respeitados sob vários mundos,
nenhum output stale publicado e ausência de crescimento persistente após
cancelamento/unload. Testar pouca memória, muita memória, GPU integrada,
mudança de rota e reload de assets. Ver [validação](validation-and-telemetry.md).
