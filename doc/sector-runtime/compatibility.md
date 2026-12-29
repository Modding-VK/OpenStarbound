# Compatibilidade, invariantes e fronteiras de adoção

[Índice](README.md) · [Validação](validation-and-telemetry.md) · [Roadmap](roadmap.md)

## Propósito

Permitir ganhos de hardware sem alterar silenciosamente mundos, mods,
scripts, rede ou persistência. Compatibilidade é uma condição de publicação
de cada entrega. Um caminho novo pode ser rápido e continuar inelegível por
alterar resultados ou tornar estado parcial observável.

## Invariantes de bloqueio

| Domínio | Invariante |
| --- | --- |
| Estado vivo | Uma dona autoritativa por unidade/instante; worker não publica por conta própria |
| Identidade | Epoch, encarnação e sequência impedem aceitar outputs de outro ocupante |
| Tiles | Edição real após snapshot não pode ser sobrescrita por output antigo |
| RNG | Fluxos e ordem de escolhas preservados no perfil de equivalência |
| Estruturas | Mesma seleção, tentativas, conflitos e integridade de footprint |
| Promises | Cumprimento único após efeito confirmado; cancelamento/erro explícitos |
| Entidades | Uma autoridade e no máximo um update aplicável por passo |
| Lua | Callback síncrono não vira operação atrasada sem contrato explícito |
| Persistência | Save descreve estado confirmado e recuperável |
| Rede | Primeiro pacote e deltas respeitam a ordem/formato suportados |
| Hardware | CPU completa disponível; GPU diferente não muda o planeta |
| Geometria | Setor físico 32×32, wrap e bordas mantidos |

## MOD-01 — Classificar operações por efeito

Inventariar cada leitor/escritor e inicializador em terreno, assets, objetos,
Lua, líquidos, fios, índices, RNG e comandos externos. Classificar como kernel
puro, preparação que exige dependências resolvidas, callback autoritativo ou
efeito multirregião. Consulta que pode invocar script não é pura por nome.

Workers de cálculo e kernels GPU recebem valores imutáveis. Não lhes entregar
`WorldServer`, VM Lua, banco mutável ou facade viva. O sistema de assets tem
suas próprias threads e scripts de patch; reutilizar sua API auditada não
autoriza executar esses scripts num worker de geração arbitrário.

Recorte auditado em H0: o
[bundle de distribuições enfileiradas](../sector-runtime-h0-distribution-bundles-2026-11-09.md)
compartilha valores somente const; o sampler/Perlin não mantém cache mutável.
O template continua privado por worker e a fila/promises permanecem na dona.
Preserva uma cópia inicial porque a normalização do hash set pode afetar a
escolha estática. Sampler real e ordem foram comparados sem assets; isso não
aprova todos os variants, callbacks ou equivalência com mods/multiplayer.

O [recorte seguinte](../sector-runtime-h0-planning-storage-2026-11-09.md) demonstra
que normalização de hash com wrap pode não ser idempotente: suprimir cópias
durante realocação muda escolhas. A reutilização de scratch mantém storage
fresco quando há MicroDungeonNames; compartilhar o nome escolhido acontece
somente depois da seleção. Não remover cópias ou filtrar candidatos antes do
sort sem comparador explícito de ordem/IDs/seleção. A auditoria segue parcial.

O [recorte de payloads](../sector-runtime-h0-candidate-payloads-2026-11-09.md)
mantém factories prvalue, crescimento e comparator legados; a contagem nativa
de cópias/moves e a seleção com colisões foram confrontadas com o vetor anterior.
Sizing lê campos públicos sem Root/Json traversal; opacidade não filtra itens.
Essa prova local não substitui comparação de mundo/mods, nem autoriza escrita
concorrente, eliminação de cópias ou ampliação de admissão.

O [recorte dos temporários](../sector-runtime-h0-temporary-storage-2026-11-09.md)
preserva a cópia por valor dos cinco containers de entrada. A cópia privada é
movida para o parâmetro do mesmo validador sem nova cópia de elementos; APIs,
predicados e consultas de WorldTemplate não mudaram. O tracker deve sobreviver
a seus escopos locais; operações não podem reter referências transferidas.
Replay nativo e testes de falha/lifetime não aprovam todo o streaming com mods.

O [recorte dos containers](../sector-runtime-h0-container-storage-2026-11-09.md)
adiciona apenas consultas const de capacidade/quantidade. Não troca campos,
allocators, representação std::map, construtores/cópias, ordem de hash,
seleção ou serialização de produção. Os pares dos fatores não são tratados
como o tamanho total dos nós. Testes verificam consulta sem hash/alocação/
mudança de ordem e bytes do mapa de fatores preservados; não são validação
completa de save, mods ou multiplayer. Json/overhead de nós permanecem excluídos,
sem autorizar eliminação de cópias ou maior admissão.

O [recorte do Json](../sector-runtime-h0-json-storage-2026-11-09.md) usa o
mesmo objeto imutável, sem reserializar, copiar chaves ou trocar representação/
allocator/ordem. Medição parcial não registra bytes dependentes do limite para
um owner compartilhado; recusa/omissão não filtra o input. Identidade, ordem
e bytes DataStream foram confrontados em fixtures nativos, incluindo capturas
concorrentes; não substituem save/reload, mods ou multiplayer reais. Json dos
variants e overhead dos nós permanecem fora, sem aprovar concorrência adicional.

O [recorte de Json enfileirado](../sector-runtime-h0-variant-json-2026-11-09.md)
enumera referências dos campos, sem usar allItems/toJson, copiar BiomeItem/
Perlin ou alterar seleção. A cópia existente conserva owners Json; o mesmo
acompanhamento segue o bundle, sem rescan/serialização no freeze. Retirada da
fila não encerra lifetime de worker. Sampler nativo/colisões e seleção ponderada
foram confrontados; isso não aprova mundo/mods/save/multiplayer completos.
Só cobre os variants enfileirados; Json ambiental/privado e nós permanecem
exclusões explícitas. Não há nova concorrência autoritativa.

O [recorte do envelope](../sector-runtime-h0-memory-envelope-2026-11-09.md)
somente classifica o snapshot do ledger e acrescenta métricas. A política de
pressão é owner-local e isolada, sem consumidor de admissão ou callbacks de
mundo. Não cancela, evicta, bloqueia drenagem ou libera buffers em uso. Conselho
não é reserva atômica nem permissão para alterar o mundo; sua integração futura
exige escopo, progresso e os gates de equivalência. O
[contrato](../sector-runtime-memory-envelope.md) mantém explícitas essas exclusões.

O [backend atômico opt-in](../sector-runtime-h0-atomic-memory-2026-11-09.md)
conserva o construtor anterior do singleton desligado. Sob configuração tipada,
uma única trava protege checagem/cobrança e fachadas não duplicam a cota.
Demanda acompanha tokens/allocators; não é promoção automática de prioridade.
Runtime legado usa a demanda padrão, mantendo cópias/crescimento e formatos
persistidos. Recusa de allocator é exceção, não resultado vazio; integração
futura precisa de contrato de jobs, retry/progresso e gates de equivalência.

A [reserva composta de BaseTiles](../sector-runtime-h0-composite-memory-2026-11-09.md)
antecipa cobrança do array e parcela inicial do template, sem novo limite ou
classificação dinâmica. Mesmo input/output in place, mesma cópia de tiles e
publicação serial; sem cópias extras de elementos para diagnóstico. O cache
consome tokens e isola ledger/demanda. O planejador mantém o caminho anterior.
Previsões enfileiradas mudam os saldos observados, não o formato persistido.
Progresso em hard foi testado com produtor limitado, não com todo heap real;
assets/mods/saves/multiplayer e retry de crescimento variável seguem gates abertos.

O [protocolo de saída variável](../sector-runtime-h0-variable-memory-2026-11-09.md)
é restrito a produtores puros controlados, sem consumidor real. Não reexecutar
Lua, callbacks ou mutações do mundo por capturar bad_alloc: erro físico segue
erro, previsão insuficiente precisa de descritor explícito, unwind e fence física.
A API anterior de batch mantém o optional; só a resposta detalhada é nova.
MOD-01/VAL-02 precisam delimitar produtor versionado e comparar outputs antes
de replay real. Sem novas configs/defaults, alteração de formatos ou ganho alegado.

O [recorte de capacidade/subkernel](../sector-runtime-h0-capacity-kernel-2026-11-09.md)
mantém pressão desligada e retry sem consumidor real. Modelo 2 elimina a revisão
manual interna; não é chave Lua/config nem mudança persistida. O kernel escalar
de líquido é usado em BaseTiles na mesma posição, com materiais já resolvidos;
Keep não atribui e preserva o líquido anterior. Compara todos os campos de
LiquidStore à lógica anterior; não altera simulação de líquidos ou oceanos.
Isso não prova equivalência de todo tile/setor, assets/mods/saves/multiplayer
ou segurança de replay do produtor completo; esses gates continuam abertos.

O [ticket/comparador BaseTiles](../sector-runtime-h0-base-tiles-identity-2026-11-09.md)
leva task/revisões/geometria/versões no resultado, sem remover guards do mundo
vivo. [Contrato](../sector-runtime-base-tiles-contract.md): ticket por admissão,
não conteúdo/contexto profundo; não usar como autorização ou cache key. Comparador
diagnóstico cobre campos inicializados, inclusive dano privado, com modos de cache
explícitos e sem mudar o objeto. Constructor/reset de dano movidos sem alterar
corpos; codecs e layout de TileDamageStatus permanecem iguais. biomeTransition
herdado não inicializado/copiado foi registrado, não atribuído a crashes, e corrigido
em 28/12/2026 ([terraformação](../terraform-with-preview-2026-12-28.md)). Assets/mods/saves/multiplayer e replay completo continuam não validados.

O [adaptador de inputs BaseTiles](../sector-runtime-h0-base-tile-inputs-2026-11-09.md)
conserva writes/consultas foreground→background→líquido e o estado parcial antes
de cada exceção. NoModId ainda consulta suporte e hue, mesmo para ar; mod não
suportado conserva mod/hue anteriores. Bioma de ambiente não substitui o block
biome. Camadas já existentes não fazem novas consultas. Não há replay de tile
parcial, antecipação de consultas, mudança de RNG/save/API Lua ou publicação.
O resolver real continua dependente de template/assets; NoAssets não valida
mods instalados, saves ou multiplayer. MOD-01 permanece parcial.

O [replay de observações](../sector-runtime-h0-base-tile-observations-2026-11-09.md)
é diagnóstico e não chama resolver vivo: só aceita registro completo, versões,
sequência/argumentos/faixas e input/estado relevante originais antes de escrever.
Captura mantém falhas originais e marca registro incompleto; não guarda exceção
para repeti-la. Guard não é hash de tile inteiro, geração de assets, selo de
integridade ou autoridade de commit; campos intocados passam intactos. API fora
do produtor normal, sem novo default, codec, RNG, cópia ou replay de tarefa.
Fechar revisão/assets/cobertura antes de qualquer fallback ou consumidor real.

O [catálogo de consultas](../sector-runtime-h0-base-tile-lookup-context-2026-11-09.md)
aplica só após cobertura integral e scope equivalente; miss não escreve e permite
escolher o legado intacto, inclusive sua exceção/estado parcial. Conflitos de
resposta por chave invalidam o builder, mas amostras consistentes não certificam
resolver arbitrário puro. Catálogo não é guard de snapshot original ou autorização de
retry; ownership/revisões vivos permanecem gates. Fora do produtor normal, sem
mudança de cópia/RNG/Lua/save e sem validação integrada de mods/multiplayer.

O [binding modelo 1/scope 2](../sector-runtime-h0-lookup-source-generations-2026-11-09.md)
usa clocks reais de Root/Assets e versões das definições de materiais. Mantém
ordem dos resets/listeners e não reconstrói o banco por hotReload. Durante mudança
ou falha não emite vínculo válido; a retirada no encerramento não mantém Root vivo.
Refused garante ausência de writes; Stale após aplicação exige descartar saída
privada, não fallback/retry nesse buffer. Applied ainda exige revalidação pelo
dono. Metadata não sincroniza conteúdos nem monitora todo disco/cache; lifecycle
e locks legados continuam necessários. Sem execução integrada de reload/assets.

Os [leitores reais](../sector-runtime-h0-real-lookup-readers-2026-11-10.md)
confirmam o contrato legado: NoMod pode receber hue não zero e dispensa lookup
do material; supportsMod não exige presença de um mod real no banco de mods.
Preservar exceções reais e writes anteriores à falha em foreground/background.
Corpos e campos das classes preservados; headers antigos continuam fachadas
com os mesmos includes transitivos. Objetos de fixture não equivalem a mundos/
bancos completos. Testes sem assets do jogo não certificam mods, saves ou multiplayer.

O [lifecycle real de Assets](../sector-runtime-h0-assets-lifecycle-2026-11-10.md)
com fixtures confirma: hotReload direto invalida binding, não reconstrói bancos
nem reescaneia arquivos novos; clearCache pode renovar conteúdo sem avanço de
versão. Não equiparar metadata a conteúdo congelado ou mudar essa semântica
legada. A parada agora publica stop e acorda ambas as condições sob o mutex,
com nova checagem antes da espera; fill vazio deixa de chamar memset com null.
Não alterou schemas, conteúdo/RNG ou callbacks dos mods naquela etapa.
O [alvo opt-in de Root](../sector-runtime-h0-root-lifecycle-2026-11-10.md) agora
exercita construção/manutenção/factory, reload/hotReload/loadMods e listeners
reais. HotReload conserva o banco; reload reconstrói; loadMods(false) conserva
as fontes até reload. Falha de listener mantém o vínculo indisponível até
recuperação explícita. Overrides são arquivos mínimos, não scripts/pacotes
representativos de mods. A matriz real de mods/saves/multiplayer continua aberta.

O overflow da seed automática foi corrigido tornando sua multiplicação unsigned
modular. Geradores de seed fixa, sequência/entropia explícitas e consumo da seed
default preservam os casos de referência; não é licença para alterar seleção,
seeds persistidas ou ordem de RNG. Cinco corpos de cleanup foram movidos sem
alteração de algoritmo/locks. Não há lease de leitura ou publicação paralela nova.

O [recorte de blockInfo](../sector-runtime-h0-block-info-kernel-2026-11-10.md)
preserva consultas e falhas lazy, ordem de floats e primeiro match de subblocos/
minérios, inclusive quando uma lista posterior é inválida mas não alcançada.
Não remove o acesso hoje não utilizado a Root/Assets em customTerrainWeighting:
essa remoção exige decidir/testar lifecycle e falhas, não apenas observar que
a variável não participa da matemática. Nenhum novo snapshot, RNG, formato,
publicação paralela ou compartilhamento de cache de seletores foi introduzido.

O [contexto de custom terrain](../sector-runtime-h0-custom-terrain-context-2026-11-10.md)
copia geometria/polígonos/bounds/blend na captura, sem Root ou RNG. O adapter
normal conserva a consulta a Assets antes da matemática e seu handle vivo
durante o cálculo; a captura não é usada automaticamente. Três mutadores foram
relocados com corpos idênticos, conservando clear do cache e incremento de
revisão. Não normalizar parâmetros/bounds nem usar templateRevision isolada
como identidade entre mundos ou autorização de commit. CPU-01 permanece parcial.

Os [inputs estáticos compostos](../sector-runtime-h0-block-info-static-inputs-2026-11-10.md)
mantêm getFloat lazy no leitor sobre Json imutável retido: missing/null e fallback
originais, tipos/root inválidos falhando somente quando consultados. Não filtrar
config para acomodar limite de medição; schema válido e medição completa são
coisas distintas. Composição de config/custom terrain é privada e fora dos jobs.
Naquela entrega, adapter normal e WorldTemplate.cpp permaneceram byte-idênticos à base.

O [catálogo EffectBoundary](../sector-runtime-h0-effect-boundary-2026-11-27.md)
classifica em código PureKernel/PreparedDependency/AuthoritativeCallback para o
recorte H0 (BaseTiles, sombra, candidatos, Perlin, defaults auditados, Assets/
Root, fila/handoff). PureKernel não invoca script nem muta o mundo vivo;
callbacks autoritativos exigem thread dona; MultiRegionEffect fica fora do
catálogo H0. `readsUninitializedDefault` registra horizonClouds/
baseHeight/Perlin Uninitialized sem normalizar constructors. A
[expansão](../sector-runtime-h0-effect-boundary-expand-2026-11-27.md) e o
[fecho razoável](../sector-runtime-h0-effect-boundary-complete-2026-11-27.md)
cobrem Memory/Lookup/Tasks/Json/Planning/Selector/Terrestrial/RNG/MD/Sampling.
O [recorte profundo](../sector-runtime-h0-effect-boundary-deep-2026-11-27.md)
adiciona enforcement por papel (Worker recusa AuthoritativeCallback e
PreparedDependency owner/script/live) e
`reconstructPureInputs()` no composto admitido (PODs de seletor + identidade
BaseTiles, sem RNG/Assets). ~76 entradas. Não amarra ainda todos os call sites
de produção nem autoriza workers Lua.

O [ensaio seguinte de amostragem real](../sector-runtime-h0-real-sector-sampling-2026-11-10.md)
reloca 23 corpos herdados sem alteração, incluindo construtores/consulta normal
e LRU. Testa exceções e cache reais: hit após retirar Root não consulta Assets,
miss preserva a falha herdada; hotReload não troca a config retida pelo template.
Sem mudança de RNG, ordem de floats, seleção, formato ou default. Constant/
FlatSurface e layout reais sobre metadata controlada produzem arrays completos,
mas não aprovam planeta/mods/save/multiplayer. Perlin/caches mutáveis e defaults
baseHeight/regionLiquids seguem auditoria, além de horizonClouds.
Cada leitor usa grafo privado; const não autoriza compartilhar os demais caches.

## MOD-02 — Equivalência e versionamento

Primeiro recorte (27/11/2026):
[`compareWorldGenerationEquivalence`](../source/game/StarWorldGenerationEquivalenceVersion.hpp)
exige épocas compatíveis e rejeita normalização silenciosa;
[fundações H5](../sector-runtime-h5-scale-foundations-2026-11-27.md).

Definir inputs que produzem um output: seed, template/layout, geração de
assets, distribuição, versão do algoritmo, ordem de comandos e estado vivo
relevante. Uma cache é válida apenas sob essa identidade.

Comparar tiles, líquidos, proteção, colisão, entidades, IDs, inventários,
promises e metadata. Para entidades/IDs com diferenças permitidas, documentar
normalização exata do comparador; não mascarar divergência de conteúdo como
ruído. Alteração de matemática GPU ou seed que mude mundo exige decisão de
versão de geração separada, fora do perfil equivalente.

## MOD-03 — Perfis de execução e fallback

Primeiro recorte (27/11/2026):
[`bindWorldGenerationExecutionProfile`](../source/game/StarWorldGenerationExecutionProfile.hpp)
mapeia `legacy`/`adaptive`/`aggressive`/`dynamic` sem renomeá-los;
[fundações H5](../sector-runtime-h5-scale-foundations-2026-11-27.md).

| Perfil conceitual | Uso |
| --- | --- |
| Legado com preparação acelerada | Mods existentes mantêm efeitos síncronos; kernels privados podem ganhar velocidade após prova de equivalência |
| Regional experimental | Somente subsistemas e conteúdo com capacidades auditadas podem ter donos regionais |
| Regional ampliado | Mais APIs/subsistemas após handoff, transações, save e multiplayer aprovados |

O ganho de CPU/RAM/GPU na preparação não exige reescrever todos os mods.
Já a simulação regional concorrente de callbacks antigos não tem equivalência
automática. Conteúdo desconhecido precisa de fallback por contrato antes da
ativação do modo regional; nunca por uma lista de nomes de mods supostamente
seguros. FU e roteadores síncronos continuam no caminho compatível até auditoria
das operações que compartilham estado.

Não decidir fallback depois de publicar metade de uma operação. Retorno de
modo requer fronteira de checkpoint/reload. Fallback de um kernel numérico
antes do commit é diferente de migrar um mundo regional parcialmente ativo.

## MOD-04 — Integração de subsistemas e plataformas

Primeiro recorte (27/11/2026):
[`worldGenerationPlatformSupport`](../source/game/StarWorldGenerationPlatformMatrix.hpp)
marca Clang como adiado e GPU compute como opcional com fallback CPU;
[fundações H5](../sector-runtime-h5-scale-foundations-2026-11-27.md).

Transferência de entidades, fios, líquidos, clima, quests e scripts globais
tem protocolos próprios. Handoff de NPCs existentes não retoma o plano
suspenso de externalização de IA. No modo central inicial, esses efeitos
continuam sob o contrato atual.

Manter builds normais e diagnósticas distinguíveis. GPU compute é opcional;
driver/contexto ausente preserva CPU. Windows, Linux GCC/ARM e macOS seguem
no escopo; Linux Clang permanece adiado. Uma dependência futura exige origem,
versão, licença e integridade conforme a
[política do projeto](../dependency-sources.md).

## Melhoria esperada e aceitação

O objetivo é permitir adoção incremental com regressões localizáveis e caminho
compatível preservado. Uma entrega termina apenas quando seu teste de efeitos,
erro e recuperação estiver documentado, além do benchmark de velocidade.

Revisão independente é necessária para mudanças de alto impacto antes de
integração a `main`. O resultado deve informar limites conhecidos: aprovação
de um kernel não aprova todo o runtime regional. Ver a matriz de
[validação](validation-and-telemetry.md).
