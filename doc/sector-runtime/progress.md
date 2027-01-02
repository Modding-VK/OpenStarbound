# Progressão do projeto — percentuais e ordem das tarefas

Atualizado em **01/01/2027**. Branch de integração:
`cursor/integration-sector-runtime-7342` (H0+H1+H2+H3+H4+H5+R1+R2; não `main`).
Tip INT: `@7e0cc0ed` (merge do PR #349, janela lógica). Programa painel **100%**
(196/196) inalterado. H0–H5/R1/R2 claim100; tip-final m75+m100 HOLD.
**Janela lógica (fora-painel):** o runtime atrás de `logicalWindowPreview`
entrou na INT pelo PR #349. A opção continua desligada por padrão e, com o
gate desligado, `m_generationQueue` permanece o caminho de geração. Com o
gate ligado, a thread do mundo publica a janela e as sector threads processam
o terreno. Ver [janela lógica](janela-logica-filas-thread.md). Percentual do
painel inalterado. Em 24/12/2026 a entrada no planeta com o gate ligado caiu
em `lua_load` / `luaH_get` porque a thread do mundo e a sector thread usavam
o mesmo `LuaEngine`. A correção serializa esse estado e cobre o tick da
thread do mundo com o live lock; o merge na INT é `eef5b883` (PR #356).
Em 24/12/2026 a janela publicada com o gate ligado parou na borda: o anel
externo esperava fato de região sem thread. A correção deixa a borda avançar
quando o vizinho não está publicado e mantém a espera quando o vizinho
publicado está atrasado; fica em PR contra a INT, sem merge. `sectorWorkers`
permanece o pool auxiliar.
**WT reestrutura (fora-painel):** W0/W1=P0 LIVE PASS_NAMED; P3b absorvido INT
`@2762d749`; **P4 kickoff** tip `cursor/wt-p4-sim-owners-allowlist-bbcc` —
`regionalSim` + allowlist (¬M7) + ≥2 owners LocalWorldApi ·
[doc](wt-p4-sim-owners-allowlist.md) · live Lua offload residual · DenseUint32 OFF ·
¬tipFIRE. Painel 196% inalterado.
Última H4: CLAIM 100% + CI-fix M75CloudChecklist `b5714cc3`.
H4 residual L5 ServerTile→LiveInstall: tip material `e7be5b5b`
(`cursor/h4-l5-servertile-liveinstall-026a`, fora-painel; denominador 196
inalterado) — ver [L5](../sector-runtime-h4-l5-servertile-liveinstall-2026-11-29.md).
Última H5: VAL-03/04/05+MOD-02/03/04 **100%** (`0aa45b03`); GPU-05 100%; H5 **100%**.
H5 residual VAL←STR bridge m25: tip material NoAssets (fora-painel; painel
196 inalterado) — ver [bridge](../sector-runtime-h5-val-str-bridge-m25-cloud-2026-11-29.md).
H5 residual VAL-LIVE bridge m25: tip material NoAssets cites L01 (fora-painel;
`claim_val_live_m25`) — ver [live bridge](../sector-runtime-h5-val-live-bridge-m25-cloud-2026-11-29.md).
H5 residual TD-01 L5 Tracy diag zones cite: tip material `e2257e99` NoAssets
(fora-painel; denominador 196 inalterado) — ver
[TD-01](../sector-runtime-h5-td01-l5-tracy-zones-cite-2026-11-29.md).
H5 residual TD-02 diag cite ↔ DeliveryMetrics L01 bridge: tip material `96367aed`
NoAssets (fora-painel; denominador 196 inalterado) — ver
[TD-02](../sector-runtime-h5-td02-diag-cite-delivery-bridge-2026-11-29.md).
H5 residual TD-03 Linux Tracy diag CI: tip material `dad9ca7f` NoAssets +
preset/workflow (fora-painel; denominador 196 inalterado) — ver
[TD-03](../sector-runtime-h5-td03-linux-tracy-diag-ci-2026-11-29.md).
H5 residual TD-04 tracy-csvexport cite (opção B): tip material `8a051ee5`
NoAssets pin+Z1–Z5 (fora-painel; denominador 196 inalterado) — ver
[TD-04](../sector-runtime-h5-td04-csvexport-cite-2026-11-29.md).
H5 residual TD-06 EP opt-in on L5 probe (same-session EP↔Tracy CSV): tip
material `--write-exploration-profile` (fora-painel; denominador 196
inalterado; DenseUint32 off) — ver
[TD-06](../sector-runtime-h5-td06-ep-l5-probe-corr-2026-11-30.md).
Última H3: CLAIM 100% CPU-04…IO-05; H3 **100%**.
Última R2: CLAIM 100% REG-03/04/05; R2 **100%**.
Última R1: CLAIM 100% tip-final `46197314205` WorldRegionM100 PASS (R01B); claim100=true.
R1-BRIDGE ACEITO: BR-01..03 absorvidos INT; tip m25 BR-05-H FakeWST shadow
(`WorldRegionFakeWorldServerThread`, branch `cursor/br05-fakewst-shadow-harness-bbcc`,
base `2059decd`); BR-05 vivo (.world/WST/MP) permanece Desktop residual.
Denominador 196 intacto.
Última H0: CLAIM 100% m100 adoção fundações (`3fd1d064`); H0 **100%**; claim100=true.
H0 residual streaming-real m25: **claim_streaming_m25=true** (tip `f1eedef3` /
INT `8d12292d` / tip-final `46205308556` / Desktop STR-E/F PASS) — fora do
denominador 196; ver [claim](../sector-runtime-h0-streaming-real-m25-claim-2026-11-29.md).
Última H1: CLAIM 100% (`ed85473b`); H1 **100%**.
Última H2: CLAIM 100% (`50fd2de8`); H2 **100%**.

[Programa principal](README.md) · [Roadmap e dependências](roadmap.md)
· [Relatório H0](../sector-runtime-h0-effect-boundary-deep-2026-11-27.md)
· [H0 VAL-01 route/save](../sector-runtime-h0-val01-route-save-2026-11-28.md)
· [H0 VAL-01 multipass shadow](../sector-runtime-h0-val01-multipass-shadow-2026-11-28.md)
· [H0 VAL-02 shadow+mods](../sector-runtime-h0-val02-planet-shadow-mods-2026-11-28.md)
· [H0 VAL-02 streaming A/B](../sector-runtime-h0-val02-streaming-ab-shadow-2026-11-28.md)
· [H0 CLAIM 50%](../sector-runtime-h0-fifty-pct-claim-2026-11-28.md)
· [H0 CLAIM 75%](../sector-runtime-h0-m75-claim-2026-11-28.md)
· [H0 CLAIM 100%](../sector-runtime-h0-one-hundred-pct-claim-2026-11-28.md)
· [H0 m100 adoção](../sector-runtime-h0-m100-foundations-adoption-2026-11-28.md)
· [R1 CLAIM 100%](../sector-runtime-r1-one-hundred-pct-claim-2026-11-28.md)
· [H5 VAL/MOD m50](../sector-runtime-h5-val-mod-m50-cloud-2026-11-28.md)
· [H5 VAL/MOD m75](../sector-runtime-h5-val-mod-m75-cloud-2026-11-28.md)
· [H5 VAL/MOD m100](../sector-runtime-h5-val-mod-m100-cloud-2026-11-28.md)
· [H5 VAL←STR bridge m25](../sector-runtime-h5-val-str-bridge-m25-cloud-2026-11-29.md)
· [H5 VAL-LIVE bridge m25](../sector-runtime-h5-val-live-bridge-m25-cloud-2026-11-29.md)
· [H5 TD-01 L5 Tracy zones cite](../sector-runtime-h5-td01-l5-tracy-zones-cite-2026-11-29.md)
· [H5 TD-02 diag cite DeliveryMetrics bridge](../sector-runtime-h5-td02-diag-cite-delivery-bridge-2026-11-29.md)
· [H5 TD-03 Linux Tracy diag CI](../sector-runtime-h5-td03-linux-tracy-diag-ci-2026-11-29.md)
· [H5 TD-04 tracy-csvexport cite B](../sector-runtime-h5-td04-csvexport-cite-2026-11-29.md)
· [H0 m75 DAG/RAM/MOD 50%](../sector-runtime-h0-m75-dag-ram-mod-50-2026-11-28.md)
· [H0 m75 wall-clock harness](../sector-runtime-h0-m75-wallclock-harness-2026-11-28.md)
· [H0 MOD-01 call sites](../sector-runtime-h0-mod01-call-sites-2026-11-28.md)
· [Relatório H1](../sector-runtime-h1-prepared-sector-2026-11-27.md)
· [H1 stage/path](../sector-runtime-h1-prepared-stage-path-2026-11-28.md)
· [H1 LivePublishBridge](../sector-runtime-h1-live-publish-bridge-2026-11-28.md)
· [H1 residual 47,5%](../sector-runtime-h1-residual-47-2026-11-28.md)
· [H1 CPU-01 private context](../sector-runtime-h1-cpu01-private-context-2026-11-28.md)
· [H1 m75 criteria](../sector-runtime-h1-m75-criteria-proposal-2026-11-28.md)
· [H1 m75 shadow gaps](../sector-runtime-h1-m75-shadow-gaps-2026-11-28.md)
· [H1 CLAIM 75%](../sector-runtime-h1-m75-claim-2026-11-28.md)
· [H1 CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md)
· [Relatório H2](../sector-runtime-h2-prepared-sector-consume-2026-11-27.md)
· [H2 prefetch/cache 50%](../sector-runtime-h2-prefetch-cache-50-2026-11-28.md)
· [H2 m75 shadow](../sector-runtime-h2-m75-shadow-2026-11-28.md)
· [H2 CLAIM 75%](../sector-runtime-h2-m75-claim-2026-11-28.md)
· [H2 CLAIM 100%](../sector-runtime-h2-m100-claim-2026-11-28.md)
· [Relatório H3](../sector-runtime-h3-tmx-shadow-cache-2026-11-27.md)
· [H3 PublicationLiveShadow](../sector-runtime-h3-publication-live-shadow-2026-11-28.md)
· [H3 m75 gtest](../sector-runtime-h3-m75-gtest-2026-11-28.md)
· [H3 CLAIM 75%](../sector-runtime-h3-m75-claim-2026-11-28.md)
· [H3 CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md)
· [H3 m100 kernels](../sector-runtime-h3-m100-kernels-2026-11-28.md)
· [Path C claim observation H4](../sector-runtime-h4-gpu-m50-path-c-claim-observation-2026-11-28.md)
· [Path C first-wired obs fix H4](../sector-runtime-h4-gpu-m50-path-c-first-wired-obs-fix-2026-11-28.md)
· [ServerTile EnvironmentBiome H4](../sector-runtime-h4-gpu-m50-servertile-environment-biome-2026-11-28.md)
· [BaseTiles EnvironmentBiome channel H4](../sector-runtime-h4-gpu-m50-basetiles-environment-biome-channel-2026-11-28.md)
· [Runtime ServerTile materialize H4](../sector-runtime-h4-gpu-m50-runtime-servertile-materialize-2026-11-28.md)
· [LiveInstall EnvironmentBiome H4](../sector-runtime-h4-gpu-m50-live-install-environment-biome-2026-11-28.md)
· [ServerTile Block+Env semanticComplete H4](../sector-runtime-h4-gpu-m50-servertile-block-env-semantic-complete-2026-11-28.md)
· [Claim H4 50%](../sector-runtime-h4-gpu-m50-fifty-pct-claim-2026-11-28.md)
· [H4 CLAIM 100%](../sector-runtime-h4-gpu-m100-claim-2026-11-28.md)
· [H4 GPU live m25 CLAIM](../sector-runtime-h4-gpu-live-m25-claim-2026-11-29.md)
· [H4 L5 ServerTile→LiveInstall](../sector-runtime-h4-l5-servertile-liveinstall-2026-11-29.md)
· [H4 CLAIM 75%](../sector-runtime-h4-gpu-m75-claim-2026-11-28.md)
· [SelectionQuery H4→H5](../sector-runtime-h4-gpu-m50-selection-query-for-gpu05-2026-11-28.md)
· [m75 criteria proposal H4](../sector-runtime-h4-gpu-m75-criteria-proposal-2026-11-28.md)
· [m75 cloud checklist G01–G04](../sector-runtime-h4-gpu-m75-cloud-checklist-g01-g04-2026-11-28.md)
· [m75 Desktop §6 runbook](../sector-runtime-h4-gpu-m75-desktop-headless-section6-manifest-2026-11-28.md)
· [Relatório H4](../sector-runtime-h4-gpu-m50-renderer-share-activation-opt-in-2026-11-28.md)
· [Independent-review H4](../sector-runtime-h4-gpu-m50-renderer-share-independent-review-2026-11-28.md)
· [Shared-sibling compute H4](../sector-runtime-h4-gpu-m50-gl-share-shared-sibling-compute-2026-11-28.md)
· [Headless handoff H4](../sector-runtime-h4-gpu-m50-gl-share-headless-handoff-2026-11-28.md)
· [WorldThread claim H4](../sector-runtime-h4-gpu-m50-gl-share-worldthread-claim-2026-11-28.md)
· [SHARE_WITH MakeCurrent H4](../sector-runtime-h4-gpu-m50-gl-share-with-makecurrent-sync-2026-11-28.md)
· [GL share donor hook H4](../sector-runtime-h4-gpu-m50-gl-share-donor-hook-2026-11-28.md)
· [Share design H4](../sector-runtime-h4-gpu-m50-renderer-share-activation-design-2026-11-28.md)
· [Activation blocked H4](../sector-runtime-h4-gpu-m50-renderer-share-activation-blocked-2026-11-28.md)
· [ServerTile private H4](../sector-runtime-h4-gpu-m50-servertile-materialize-private-2026-11-28.md)
· [Setores/s H4](../sector-runtime-h4-gpu-m50-sector-throughput-2026-11-28.md)
· [Transport wall-clock H4](../sector-runtime-h4-gpu-m50-transport-wallclock-probe-2026-11-28.md)
· [Live-install gated H4](../sector-runtime-h4-gpu-m50-live-install-gated-2026-11-28.md)
· [GPU-05 transport H4](../sector-runtime-h4-gpu-m50-gpu05-transport-cost-2026-11-28.md)
· [Live-install blocked](../sector-runtime-h4-gpu-m50-live-install-blocked-2026-11-28.md)
· [BaseTiles materialize H4](../sector-runtime-h4-gpu-m50-basetiles-materialize-limited-2026-11-28.md)
· [BaseTiles mapping H4](../sector-runtime-h4-gpu-m50-basetiles-mapping-limited-2026-11-28.md)
· [Share admission H4](../sector-runtime-h4-gpu-m50-renderer-share-admission-2026-11-28.md)
· [Sector-adopt H4](../sector-runtime-h4-gpu-m50-worldstorage-sector-adopt-2026-11-28.md)
· [Multidriver H4](../sector-runtime-h4-gpu-m50-multidriver-path-2026-11-28.md)
· [Ledger H4](../sector-runtime-h4-gpu-m50-criteria-ledger-nvidia-2026-11-28.md)
· [H5 GPU-05 CLAIM 100%](../sector-runtime-h5-gpu05-one-hundred-pct-claim-2026-11-28.md)
· [H5 GPU-05 CLAIM 75%](../sector-runtime-h5-gpu05-seventy-five-pct-claim-2026-11-28.md)
· [Relatório H5](../sector-runtime-h5-worldthread-runtime-wire-2026-11-28.md)
· [Relatório R1](../sector-runtime-r1-thread-stub-cpu-2026-11-27.md)
· [R1 local-shadow owner](../sector-runtime-r1-local-shadow-owner-2026-11-28.md)
· [R1 m75 gtest](../sector-runtime-r1-m75-gtest-2026-11-28.md)
· [R1 CLAIM 75%](../sector-runtime-r1-m75-claim-2026-11-28.md)
· [R1 m100 CI-fix](../sector-runtime-r1-m100-ci-fix-2026-11-28.md)
· [Relatório R2](../sector-runtime-r2-authoritative-ops-2026-11-27.md)
· [R2 ops local-shadow](../sector-runtime-r2-ops-local-shadow-2026-11-28.md)
· [R2 m75 gtest](../sector-runtime-r2-m75-gtest-2026-11-28.md)
· [R2 CLAIM 100%](../sector-runtime-r2-m100-claim-2026-11-28.md)
· [R2 m75 CLAIM 75%](../sector-runtime-r2-m75-claim-2026-11-28.md)
· [Backlog geral](../performance-backlog.md)





Este é o **painel canônico de progressão** do novo programa de geração/runtime
de setores, adotado em 08/11/2026. O roadmap continua definindo contratos,
dependências e aceitação; este documento traduz seu estado em percentuais e
ordem de trabalho. Não é uma estimativa da conclusão de todo o OpenStarbound.

## Resumo atual

| Indicador | Estado |
| --- | --- |
| Frente ativa | Integração `@7e0cc0ed` — H0+H1+H2+H3+H4+H5+R1+R2; janela lógica no código, gate desligado por padrão |
| Progresso de maturidade de H0 | **100%** — 24 marcos verificados de 24 |
| Progresso de maturidade de H1 | **100%** — 40 marcos verificados de 40 (**claim100=true**, cloud-safe) |
| Progresso de maturidade de H2 | **100%** — 24 marcos verificados de 24 |
| Progresso de maturidade de H3 | **100%** — 40 marcos verificados de 40 |
| Progresso de maturidade de H4 | **100%** — 16 marcos verificados de 16 |
| Progresso de maturidade de H5 | **100%** — 28 marcos verificados de 28 |
| Progresso de maturidade de R1 | **100%** — 12 marcos verificados de 12 |
| Progresso de maturidade de R2 | **100%** — 12 marcos verificados de 12 |
| Progresso de maturidade do programa | **100%** — 196 marcos verificados de 196 |
| Contratos com avanço registrado | **49 de 49**; 34 em 100% (H1×10 + H2×6 + H3×10 + H4×4 + GPU-05 + R2×3) |
| Contratos integralmente aceitos | **34 de 49 (69,4%)** no novo programa |
| Última evidência de testes | L7-D Equal→stage→install (`installLiveAfterShadowEqual`); tip-final `46211175165` @`73bb3b16`; Desktop testbed PASS |
| Ganho de setores/s da nova arquitetura | Ainda não demonstrado por benchmark integrado equivalente |
| Smoke / instalador local | Pendente base local do usuário; sem smoke até lá |

**Os 100% do painel cloud-safe não significam release ou jogo 100% vivo.** O runtime anterior
já possui workers, schedulers, IO/decode e previews. O denominador aqui são os
49 contratos completos do rework, incluindo GPU e simulação regional futura.

## Como os percentuais são calculados

Cada contrato possui quatro marcos cumulativos, de mesmo peso administrativo:

| Percentual | Marco exigido para conceder a nota |
| --- | --- |
| 0% | Sem recorte executável/testado registrado para o novo contrato; desenho ou recurso anterior não basta |
| 25% | Primeiro recorte funcional do contrato implementado, testado no escopo declarado e documentado com commit/evidência |
| 50% | Requisitos completos do contrato implementados e cobertos por testes locais; sem lacunas funcionais conhecidas naquele contrato |
| 75% | Integração, equivalência e recuperação aprovadas nos cenários aplicáveis, incluindo assets/mods/saves/multiplayer e builds necessários |
| 100% | Critérios de aceitação satisfeitos, desempenho/ausência de regressão demonstrados quando aplicável, revisão independente e decisão de adoção documentadas |

Planejamento escrito sozinho não recebe 25%. Uma correção parcial com testes
não recebe 50% por aproximação. Preferência Project (28/11/2026): claim de marco **auto-liberado** quando checklist/metas do marco estiverem cumpridas — sem pedir “liberado” ao user (vale 50% e próximos). Não pular marcos ou atribuir casas decimais a
uma tarefa para sugerir precisão inexistente. Reabrir/reduzir a nota se uma
evidência perder validade, registrando a razão no histórico.

Fórmulas:

- **Contrato:** número de marcos consecutivos verificados × 25%.
- **Fase de entrada:** soma das notas dos contratos nela cadastrados ÷ número
  desses contratos.
- **Programa:** soma das notas dos 49 contratos ÷ 49. Hoje: 4900 ÷ 49 = 100%
  arredondado; equivalentemente, 196 ÷ (49 × 4) × 100.

- **Aceitação integral:** contratos em 100% ÷ 49. Hoje: 34/49 ≈ 69,4%.

São percentuais de **maturidade comprovada**, não de horas, esforço, linhas de
código, memória coberta, ocupação de hardware ou aceleração. Os contratos têm
tamanhos diferentes; os pesos iguais tornam a conta auditável, não uma previsão
de prazo. Não há data de conclusão estimada neste painel.

## Ordem das fases

Cada ID aparece uma única vez no catálogo, na sua fase de primeira entrega.
Alguns contratos continuam em fases posteriores: DAG-04 em H1, CPU-02 em H2,
CPU-05 em H5, MOD-01/IO-03 na frente regional. Não contar novamente o mesmo ID.
Por isso, o percentual do agrupamento não substitui os gates do roadmap nem
obriga concluir todo trabalho transversal para iniciar um protótipo em sombra.

| Ordem | Fase de entrada | Contratos | Marcos verificados / total | Progresso | Condição de avanço |
| ---: | --- | ---: | ---: | ---: | --- |
| 1 | H0 — fundações e validação | 6 | 24 / 24 | 100% | Seis contratos em 100% (adoção m100); residual §2 fora |
| 2 | H1 — grafo executivo, CPU e entrega | 10 | 40 / 40 | 100% | 10 contratos em 100% cloud-safe; **claim100=true**; vivo residual fora |
| 3 | H2 — produtos residentes e prefetch | 6 | 24 / 24 | 100% | Seis contratos em 100% cloud-safe; vivo residual fora |
| 4 | H3 — kernels adicionais, estruturas e publicação | 10 | 40 / 40 | 100% | 10 contratos em 100% cloud-safe (m100 kernels); vivo residual fora |
| 5 | H4 — backend GPU e comparação em sombra | 4 | 16 / 16 | 100% | GPU-01…04 a 100% (m100 cloud auto-claim); share default-off |
| 6 | H5 — seleção de hardware e escala | 7 | 28 / 28 | 100% | GPU-05 + VAL-03..MOD-04 em 100% (m100 NoAssets adopt) |
| 7 | R1 — donos regionais e coordenadora | 3 | 12 / 12 | 100% | REG-01/02/WT-05 m100 claim100; vivo residual fora |
| 8 | R2 — operações entre regiões | 3 | 12 / 12 | 100% | REG-03/04/05 FakePeer m100 claim 100%; sockets OS fora |
| — | **Total** | **49** | **196 / 196** | **100%** | Painel cloud-safe; não autoriza release `main` |

Essa é uma ordem de prioridade/dependência, não uma proibição de frentes
paralelas autorizadas pelo roadmap. Setores comuns permanecem prioritários.
O alvo regional é uma thread dedicada por região lógica 2×2 de setores 32×32,
distinta dos workers de preparação; ainda não está implementado como simulação
autoritativa. GPU é opcional, com fallback CPU completo.

## Próximas ações — fila imediata

0. **Integração:** tip INT `@7e0cc0ed` depois do PR #349. Painel 196/196
   inalterado. A janela lógica já está no runtime e `logicalWindowPreview`
   continua desligada por padrão. Esta atualização é só documental; sem Build.
1. **H0: DAG-01/RAM-01 com MOD-01/VAL-02:** catálogo compacto e binding de fontes
   reais, com clock/binding 1 e scope 2, agora comparados aos leitores reais de
   WorldTemplate/MaterialDatabase e corpo independente com metadata controlada.
   [Contrato](../sector-runtime-base-tiles-contract.md): hooks Root/Assets/material,
   strong handles e checagem pré/pós, não read lease ou commit. Refused não escreve;
   Stale posterior descarta output privado. Catálogo fora do produtor normal;
   Root real agora executa construtor/manutenção/factory, parser de materiais,
   reload/hotReload/loadMods e listeners/falhas/recuperação com fontes mínimas,
   em alvo opt-in padrão OFF. Custom terrain Root-free e config Json lazy já
   compõem o primeiro recorte de CPU-01 (25%). Builder terrestre comparado à
   referência pré-snapshot com assets mínimos. Em 26/11/2026,
   [`WorldGenerationRegionSelectorContext`](../sector-runtime-h0-selector-context-2026-11-26.md)
   e em seguida
   [`WorldGenerationCompositeContext`](../sector-runtime-h0-composite-context-2026-11-26.md)
   e
   [`WorldGenerationSectorShadow`](../sector-runtime-h0-sector-shadow-2026-11-26.md)
   compõem seletores/static inputs/identidade BaseTiles e admitem array privado
   por setor com revalidação e descarte sem publicação; auditoria de defaults
   registrada, não corrigida.    Próximo: gates H0 aplicáveis restantes antes de
   H1/mailbox. Não repetir o mesmo recorte
   de Root, não adotar fita por tile, não mudar cópias/RNG nem normalizar
   defaults auditados sem decisão de compatibilidade. Depois demanda real,
   mailbox/DAG, provider, promoção/fairness e pressão externa. A
   [cobertura de memória](../sector-runtime-memory-envelope.md) não é heap completo;
   não ampliar filas/defaults por teste controlado.
2. **VAL-02, próxima entrega e apoio à primeira:** sequência + payload
   BiomeItem + planeta/mods/overlay + streaming A/B NoAssets (scenario/
   transcript/shadow/planet fingerprints); falta mods instalados reais,
   streaming wall-clock setores/s e builder terrestre com assets. Manter
   os controles de colisões de hash como gate de qualquer eliminação de
   cópias. **Sem claim 50%.**
3. **MOD-01:** catálogo + enforcement por papel (Worker recusa Authoritative)
   + reconstruct POD do composto; defaults auditados sinalizados. Call sites
   Json/custom-terrain amarrados; falta produtor BaseTiles completo — não VAL-01.
4. **VAL-01 + validação de DAG-01/DAG-04:** rota/save + multipass applyOrigin/
   route-shadow entregues; falta streaming real com assets/mods e A/B setores/s
   wall-clock. Não pedir apenas outra run sem hipótese e comparador.
5. **H1 nesta branch:** contratos H1 em 50% sombra local; 75%/install vivo só
   via Project/integração. Não publicar no mundo vivo.
   Não pedir apenas outra run sem hipótese e comparador.
5. **H1 nesta branch:** contratos H1 em 50% sombra local; 75%/install vivo só
   via Project/integração. Não publicar no mundo vivo.
   Não pedir apenas outra run sem hipótese e comparador.
5. **H1 nesta branch:** contratos H1 em 50% sombra local; 75%/install vivo só
   via Project/integração. Não publicar no mundo vivo.

RAM-01 não exige contabilizar cada heap do motor antes de qualquer protótipo
H1; exige identificar o escopo coberto, as exclusões e os limites antes da
ampliação correspondente. Esta fila não troca o roadmap por uma prioridade
concorrente.

## Catálogo ordenado das 49 tarefas

Notas mistas 25%/50%/75% (H1/H2/H3/H4/R1/R2 em 75% onde claimed; H0 em 25%; H5 parcial) usam as evidências após o catálogo.
Demais 0% significam **sem marco do novo contrato reconhecido nesta leitura do
roadmap**, não ausência de código relacionado no baseline. Não foi feita nova
auditoria de todas as implementações antigas para conceder crédito retroativo.

| Ordem | Entrada | ID / contrato | Tarefa | Progresso | Próxima entrega ou lacuna principal |
| ---: | --- | --- | --- | ---: | --- |
| 1 | H0 | [DAG-01](dependency-scheduler.md) | Identidades estáveis | 100% | **100% claimed** (adoção m100); profundo/assets §2 fora |
| 2 | H0 | [DAG-04](dependency-scheduler.md) | Conclusões e progresso dentro da passagem | 100% | **100% claimed**; H1 executive OS §2 fora |
| 3 | H0 | [RAM-01](memory-and-prefetch.md) | Reserva e contabilização de bytes | 100% | **100% claimed**; fairness §2 fora |
| 4 | H0 | [VAL-02](validation-and-telemetry.md) | Comparador de outputs e produtores controlados | 100% | **100% claimed**; WorldServer/oceanos §2 fora |
| 5 | H0 | [MOD-01](compatibility.md) | Classificar operações por efeito | 100% | **100% claimed**; produtor completo §2 fora |
| 6 | H0 | [VAL-01](validation-and-telemetry.md) | Benchmark de streaming | 100% | **100% claimed**; publish/multiplayer §2 fora |
| 7 | H1 | [DAG-02](dependency-scheduler.md) | Grafo persistente e demanda compartilhada | 100% | m100 H1M100Shadow PASS; WS vivo residual |
| 8 | H1 | [DAG-03](dependency-scheduler.md) | Prioridade, justiça e distância correta | 100% | m100 H1M100Shadow PASS; WorldServer residual |
| 9 | H1 | [DAG-05](dependency-scheduler.md) | Cancelamento, falha e invalidação | 100% | m100 H1M100Shadow PASS; executor OS residual |
| 10 | H1 | [CPU-01](cpu-and-stages.md) | Contexto privado de cálculo | 100% | m100 H1M100Shadow PASS; WorldTemplate residual |
| 11 | H1 | [CPU-02](cpu-and-stages.md) | Produto PreparedSector | 100% | m100 H1M100Shadow PASS; install vivo residual |
| 12 | H1 | [MD-01](microdungeons-and-tmx.md) | Seleção leve e identidade | 100% | m100 H1M100Shadow PASS; path MD residual |
| 13 | H1 | [CPU-03](cpu-and-stages.md) | Executor processual e granularidade | 100% | m100 H1M100Shadow PASS; pool física residual |
| 14 | H1 | [WT-01](worldthread.md) | Serviço de conclusões e drenagem | 100% | m100 H1M100Shadow PASS; WorldThread residual |
| 15 | H1 | [WT-02](worldthread.md) | Orçamento produtivo e resposta do jogo | 100% | m100 H1M100Shadow PASS; frame vivo residual |
| 16 | H1 | [CPU-05](cpu-and-stages.md) | Governador de recursos e perfis | 100% | m100 H1M100Shadow PASS; pools físicas residual |
| 17 | H2 | [RAM-02](memory-and-prefetch.md) | Camadas de cache e invalidação | 100% | m100 H2M100 PASS; install WorldStorage residual |
| 18 | H2 | [RAM-03](memory-and-prefetch.md) | Política de retenção | 100% | m100 H2M100 PASS; RSS real residual |
| 19 | H2 | [RAM-04](memory-and-prefetch.md) | Prefetch previsto e dependências | 100% | m100 H2M100 PASS; WorldStorage load residual |
| 20 | H2 | [RAM-05](memory-and-prefetch.md) | Cancelamento e reaproveitamento | 100% | m100 H2M100 PASS; teardown WorldServer residual |
| 21 | H2 | [WT-03](worldthread.md) | Entrada síncrona em lote | 100% | m100 H2M100 PASS; WorldThread vivo residual |
| 22 | H2 | [IO-01](io-persistence-network.md) | Pipeline único de leitura e promoção | 100% | m100 H2M100 PASS; SQLite/install residual |
| 23 | H3 | [CPU-04](cpu-and-stages.md) | Extração por etapa | 100% | m100 H3M100Test PASS `46194203073`; vivo residual fora |
| 24 | H3 | [MD-02](microdungeons-and-tmx.md) | Formato intermediário estático TMX | 100% | m100 H3M100Test PASS; TMXMap OS vivo residual |
| 25 | H3 | [MD-03](microdungeons-and-tmx.md) | Ligação e RNG autoritativos | 100% | m100 H3M100Test PASS; facade OS residual |
| 26 | H3 | [MD-04](microdungeons-and-tmx.md) | Comandos, footprint e reserva | 100% | m100 H3M100Test PASS; writer OS residual |
| 27 | H3 | [MD-05](microdungeons-and-tmx.md) | Aplicação mais barata e retomada | 100% | m100 H3M100Test PASS; install OS residual |
| 28 | H3 | [WT-04](worldthread.md) | Publicação mais barata | 100% | m100 H3M100Test PASS; WorldThread OS residual |
| 29 | H3 | [IO-02](io-persistence-network.md) | Serviço de banco e transações | 100% | m100 H3M100Test PASS; SQLite OS residual |
| 30 | H3 | [IO-03](io-persistence-network.md) | Checkpoint e recuperação | 100% | m100 H3M100Test PASS; disco/R1 vivo residual |
| 31 | H3 | [IO-04](io-persistence-network.md) | Unload, drain e retorno ao legado | 100% | m100 H3M100Test PASS; GPU/donas vivo residual |
| 32 | H3 | [IO-05](io-persistence-network.md) | Pacotes e aplicação no cliente | 100% | m100 H3M100Test PASS; rede/cliente vivo residual |
| 33 | H4 | [GPU-01](gpu-compute.md) | Interface e capacidades CPU/GPU | 100% | m100 cloud adoption checklist; DenseUint32 refused |
| 34 | H4 | [GPU-02](gpu-compute.md) | Contexto e buffers em voo | 100% | m100; share default-off adopted; DenseUint32 refused |
| 35 | H4 | [GPU-03](gpu-compute.md) | Kernels e equivalência | 100% | m100 Terrain/Biome exact + regression; DenseUint32 refused |
| 36 | H4 | [GPU-04](gpu-compute.md) | Comparação em sombra | 100% | m100 shadow Equal + independent review |
| 37 | H5 | [GPU-05](gpu-compute.md) | Seleção heterogênea e render | 100% | m100 VAL-05 selection adopt; live GPU publish blocked |
| 38 | H5 | [VAL-03](validation-and-telemetry.md) | Métricas e marcos de entrega | 100% | **100% claimed** m100 NoAssets; Tracy/WorldThread vivo §2 fora |
| 39 | H5 | [VAL-04](validation-and-telemetry.md) | Matriz de cenários | 100% | **100% claimed** m100; streaming real §2 fora |
| 40 | H5 | [VAL-05](validation-and-telemetry.md) | Gates de adoção e relatório | 100% | **100% claimed** m100 adopt; suite viva §2 fora |
| 41 | H5 | [MOD-02](compatibility.md) | Equivalência e versionamento | 100% | **100% claimed** m100; mundo/MP §2 fora |
| 42 | H5 | [MOD-03](compatibility.md) | Perfis de execução e fallback | 100% | **100% claimed** m100; regional persist §2 fora |
| 43 | H5 | [MOD-04](compatibility.md) | Subsistemas e plataformas | 100% | **100% claimed** m100; Clang §2 adiado |
| 44 | R1 | [REG-01](regional-threads.md) | Lifecycle e identidade da dona | 100% | **100% claimed** tip-final M100; WorldServer vivo §2 fora |
| 45 | R1 | [REG-02](regional-threads.md) | Estado local e visões de borda | 100% | **100% claimed**; tiles vivos §2 fora |
| 46 | R1 | [WT-05](worldthread.md) | Coordenadora do runtime regional | 100% | **100% claimed**; WorldServerThread vivo §2 fora |
| 47 | R2 | [REG-03](regional-threads.md) | Tempo e operações entre regiões | 100% | FakePeer duplex + barrier; sockets OS fora |
| 48 | R2 | [REG-04](regional-threads.md) | Transferência de entidades | 100% | FakePeer handoff; sockets OS fora |
| 49 | R2 | [REG-05](regional-threads.md) | Falha, checkpoint e custo de escala | 100% | FakePeer partition/heal + Adopt/Refuse ceiling |

## Evidências das notas atuais

| Contrato | Evidência que sustenta 25% | Por que não recebe 50% ou mais |
| --- | --- | --- |
| DAG-01 | [CLAIM 100%](../sector-runtime-h0-one-hundred-pct-claim-2026-11-28.md) | **100% claimed**; §2 profundo fora |
| DAG-04 | [CLAIM 100%](../sector-runtime-h0-one-hundred-pct-claim-2026-11-28.md) | **100% claimed**; executive OS §2 fora |
| RAM-01 | [CLAIM 100%](../sector-runtime-h0-one-hundred-pct-claim-2026-11-28.md) | **100% claimed**; fairness §2 fora |
| VAL-02 | [CLAIM 100%](../sector-runtime-h0-one-hundred-pct-claim-2026-11-28.md) | **100% claimed**; WorldServer §2 fora |
| MOD-01 | [CLAIM 100%](../sector-runtime-h0-one-hundred-pct-claim-2026-11-28.md) | **100% claimed**; produtor §2 fora |
| VAL-01 | [CLAIM 100%](../sector-runtime-h0-one-hundred-pct-claim-2026-11-28.md) | **100% claimed**; publish §2 fora |
| CPU-01 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; vivo residual fora |
| DAG-02 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; WS vivo residual |
| DAG-03 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; WorldServer residual |
| DAG-05 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; executor OS residual |
| CPU-03 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; pool física residual |
| WT-01 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; WorldThread residual |
| WT-02 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; frame vivo residual |
| CPU-02 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; install vivo residual |
| MD-01 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; path MD residual |
| CPU-05 | [CLAIM 100%](../sector-runtime-h1-m100-claim-2026-11-28.md) | **100% claimed**; pools físicas residual |
| RAM-02 | [CLAIM 100%](../sector-runtime-h2-m100-claim-2026-11-28.md) | **100% claimed**; install WorldStorage residual |
| RAM-03 | [CLAIM 100%](../sector-runtime-h2-m100-claim-2026-11-28.md) | **100% claimed**; RSS residual |
| RAM-04 | [CLAIM 100%](../sector-runtime-h2-m100-claim-2026-11-28.md) | **100% claimed**; WorldStorage load residual |
| RAM-05 | [CLAIM 100%](../sector-runtime-h2-m100-claim-2026-11-28.md) | **100% claimed**; teardown residual |
| WT-03 | [CLAIM 100%](../sector-runtime-h2-m100-claim-2026-11-28.md) | **100% claimed**; WorldThread residual |
| IO-01 | [CLAIM 100%](../sector-runtime-h2-m100-claim-2026-11-28.md) | **100% claimed**; SQLite residual |
| CPU-04 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; vivo residual fora |
| MD-02 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; TMXMap OS residual |
| MD-03 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; facade OS residual |
| MD-04 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; writer OS residual |
| MD-05 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; install OS residual |
| WT-04 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; WorldThread OS residual |
| IO-02 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; SQLite OS residual |
| IO-03 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; disco/R1 residual |
| IO-04 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; GPU/donas residual |
| IO-05 | [CLAIM 100%](../sector-runtime-h3-m100-claim-2026-11-28.md) + H3M100Test | **100% claimed**; rede/cliente residual |
| REG-01 | [m75 claim](../sector-runtime-r1-m75-claim-2026-11-28.md) + LocalShadow | 75% sombra; WorldServer/WorldStorage = 100% |
| REG-02 | [m75 claim](../sector-runtime-r1-m75-claim-2026-11-28.md) + LocalShadow | 75% sombra; tiles vivos = 100% |
| WT-05 | [m75 claim](../sector-runtime-r1-m75-claim-2026-11-28.md) + dual-mode | 75% sombra; WorldServerThread = 100% |
| GPU-01 | [claim 100%](../sector-runtime-h4-gpu-m100-claim-2026-11-28.md) + m100 checklist | **100% claimed**; share default-off; DenseUint32 refused |
| GPU-02 | m100 + share default-off adopted | **100% claimed**; live install gated; DenseUint32 refused |
| GPU-03 | m100 Terrain/Biome + regression | **100% claimed**; liquids/Finalize out |
| GPU-04 | m100 shadow + independent review | **100% claimed**; GUI enter-world out |
| GPU-05 | [claim 100%](../sector-runtime-h5-gpu05-one-hundred-pct-claim-2026-11-28.md) | **100% claimed**; live WorldStorage GPU publish blocked; DenseUint32 refused |
| REG-03 | [m100 claim](../sector-runtime-r2-m100-claim-2026-11-28.md) + FakePeer | **100% claimed**; sockets OS fora |
| REG-04 | [m100 claim](../sector-runtime-r2-m100-claim-2026-11-28.md) + FakePeer | **100% claimed**; sockets OS fora |
| REG-05 | [m100 claim](../sector-runtime-r2-m100-claim-2026-11-28.md) + FakePeer | **100% claimed**; sockets OS fora |
| VAL-03 | [m100](../sector-runtime-h5-val-mod-m100-cloud-2026-11-28.md) | **100% claimed**; Tracy/WorldThread §2 fora |
| VAL-04 | [m100](../sector-runtime-h5-val-mod-m100-cloud-2026-11-28.md) | **100% claimed**; streaming real §2 fora |
| VAL-05 | [m100](../sector-runtime-h5-val-mod-m100-cloud-2026-11-28.md) | **100% claimed**; suite viva §2 fora |
| MOD-02 | [m100](../sector-runtime-h5-val-mod-m100-cloud-2026-11-28.md) | **100% claimed**; mundo/MP §2 fora |
| MOD-03 | [m100](../sector-runtime-h5-val-mod-m100-cloud-2026-11-28.md) | **100% claimed**; persist §2 fora |
| MOD-04 | [m100](../sector-runtime-h5-val-mod-m100-cloud-2026-11-28.md) | **100% claimed**; Clang §2 adiado |
| CPU-05 | [scenario campaign](../sector-runtime-h5-scenario-campaign-2026-11-27.md) governor-from-scale | Sem resize ao vivo de WorkerPool nem orçamento processual ligado |

R1 REG-01/02/WT-05 em 25% harness/owner/stub sombra; donas autoritativas OS reais pendentes.
PreparedSector na integração segue a API H1.

H0–H5/R1/R2 **100%** painel cloud-safe (`0aa45b03` fecha H5 VAL/MOD).
PreparedSector API H1. Residual vivo §2 fora; sem release `main`.

Os números de testes e seus limites provêm dos relatórios das respectivas etapas,
no cenário NoAssets, não de streaming integrado. A criação original do painel
foi documental; os avanços posteriores de runtime estão associados aos commits/
relatórios do histórico. Atualizar este painel não acrescenta uma medição de
desempenho nem muda prioridades do roadmap, defaults, workflows ou adoção.

## Política de atualização e histórico

Após uma entrega material ou mudança de escopo/prioridade, atualizar este
painel junto com roadmap, relatório e checklist. A regra também consta no
[AGENTS.md](../../AGENTS.md).

1. Ler o contrato e o último relatório, confirmar commit/branch e limitações.
2. Só mudar a nota quando o próximo marco cumulativo tiver evidência explícita.
   Uma entrega parcial pode exigir atualização de estado sem alterar o percentual.
3. Registrar próximo passo, dependências, evidência e data. Não marcar 100%
   por build verde, push ou quantidade de testes; Actions seguem manuais.
4. Conferir os 49 IDs únicos, ordem 1–49 sem lacunas, totais por fase e fórmulas.
   Se o roadmap criar/remover contratos, atualizar o denominador e explicar
   a mudança: queda por escopo maior não é regressão de código.
5. Preservar o histórico abaixo e os relatórios anteriores. Não editar notas
   antigas para simular uma série temporal que não foi registrada.

| Data | Base técnica | Movimento | Nota do programa |
| --- | --- | --- | ---: |
| 09/11/2026 | `bcbe56c6` / implementação `cad311d1` | Primeiro levantamento formal: 6 contratos com marco inicial, 43 sem marco novo reconhecido, 0 integralmente aceitos | 3,1% |
| 09/11/2026 | Implementação `25cecf95` | RAM-01: backing conhecido de candidatos/factory e campos públicos dos seis variants; 223 testes/15 grupos. Continua parcial: nenhum marco adicional completo, RAM-01/H0 mantidos em 25% | 3,1% |
| 09/11/2026 | Implementação `c4d7ddb3` | RAM-01: listas potenciais, cópia de validação e scratch com ownership/registro agregado; 246 testes/16 grupos. Cobertura parcial e teto pendente, sem novo marco completo; RAM-01/H0 mantidos em 25% | 3,1% |
| 09/11/2026 | Implementação `730e36ba` | RAM-01: buckets completos de nomes e pares ocupados de fatores de dano; 266 testes/17 grupos. Json/nós e orçamento profundo seguem parciais, sem novo marco completo; RAM-01/H0 mantidos em 25% | 3,1% |
| 09/11/2026 | Implementação `45db2402` | RAM-01: JsonObject com buckets/chaves por owner e omissão limitada sem tamanho conflitante; 294 testes/18 grupos. Coleta diagnóstica, variants/nós e teto pendentes, sem novo marco completo; RAM-01/H0 mantidos em 25% | 3,1% |
| 09/11/2026 | Implementação `49a12fbf` | RAM-01: Json dos variants enfileirados acompanha original/bundle/consumidores sem rescan; 320 testes/19 grupos. Coleta diagnóstica e escopo parcial; consolidar envelope/pressão sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 09/11/2026 | Implementações `ada755bf`/`0915af25` | RAM-01: envelope das 14 classes e modelo isolado de pressão/histerese, preservado em entradas inválidas; 354 testes/20 grupos. Só métricas no runtime, reserva/controlador e progresso pendentes; sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `4b5aed18` | RAM-01: ledger opt-in com check/charge atômicos e demanda em tokens/allocators; 388 testes/21 grupos. Singleton desligado, reserva composta e progresso pendentes; sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `dd59f3b4` | RAM-01: batch e BaseTiles com array/template inicial antes do dispatch; cache sem recobrança e isolado por ledger/demanda. 420 testes/22 grupos; saída variável/progresso real pendentes, pressão desligada. Sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `8b68ab6a` | RAM-01: status atômicos e retry limitado de produtores puros, com fences físicas e dois jobs/resultados retidos. 452 testes/23 grupos; falta integração/eventos/demanda real, pressão desligada. Sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `8e190742` | RAM-01/MOD-01/VAL-02: sinal de capacidade com marker atômico e retry 2, subkernel de líquido real comparado à lógica anterior. 484 testes/25 grupos; identidade/contexto e consumidor completo pendentes, pressão desligada. Sem novo marco completo, H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `f7785963` | H0: ticket BaseTiles no fluxo real e comparador dos campos inicializados de tiles, com guards vivos preservados. 524 testes/26 grupos; contexto profundo/produtor completo pendentes e biomeTransition/default/cópia herdado registrado, não corrigido. Sem novo marco completo, H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `2ea41cf8` | H0: input escalar e adaptador de consultas BaseTiles preservam sequência, NoMod e estado parcial nas exceções. 548 testes/27 grupos; resolver/contexto profundo e replay do produtor completo pendentes. Sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `abfc3834` | H0: observações versionadas/replay protegido, API diagnóstica fora do produtor normal. 575 testes/28 grupos; microcusto separado revelou overhead/176 bytes por tile, próximo contexto compartilhado/compacto com revisão/assets. Sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 09/11/2026 | Implementação `4e5cc6c1` | H0: catálogo selado de respostas únicas/scope, capacidade explícita e preflight sem heap. 601 testes/29 grupos; redução de storage sintética, gerações/lifetime/leitores reais e integração pendentes. Sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 10/11/2026 | Implementação `5413e13a` (testada em 09/11) | H0: clocks reais em Root/Assets, versão de materiais, binding forte e scope 2. 629 testes/31 grupos com fontes controladas; leitores/reload/assets reais e consumidor do catálogo ainda pendentes. Encerramento documental sem novo marco completo, RAM-01/H0 em 25% | 3,1% |
| 10/11/2026 | Implementação `061ce68c` | H0: mesmos leitores de produção comparados a corpo independente/catálogo/fita, com metadata controlada; exceções/NoMod/revisão de layout e 1.024 tiles em quatro workers. 649 testes/32 grupos, 3.300 execuções adicionais; não Root/reload/assets ou streaming integrado. Sem marco adicional, RAM-01/H0 em 25% | 3,1% |
| 10/11/2026 | Implementação `571bb01e` | H0: Assets real com arquivos locais, hotReload/cache/invalidação/retenção e workers; corrige fill vazio de ByteArray e janela de lost-wakeup no stop. 666 testes/34 grupos, 3.640 execuções adicionais; Root real/listeners/streaming ainda pendentes. Nenhum marco completo adicional, RAM-01/H0 em 25% | 3,1% |
| 10/11/2026 | Implementação `7001ae6d` | H0: Root normal/factory/manutenção, materiais carregados, reload/hotReload/loadMods e listeners/falhas/recuperação/retire reais com arquivos mínimos. Corrige seed automática preservando sequências explícitas; 669 casos padrão +13 Root opt-in, 3.960 execuções adicionais, 35+1 grupos. Contexto/streaming pendentes, sem novo marco completo; H0/RAM-01 em 25% | 3,1% |
| 10/11/2026 | Implementação `0871d13c` | H0: kernel blockInfo separado do cache no caminho normal; 28 testes novos, 4.096 inputs em um caso, campos/consultas/falhas contra corpo herdado. 697 padrão +13 Root opt-in, 4.325 execuções adicionais, 36+1 grupos, ASan/UBSan. Adapter/layout real e contexto privado pendentes; sem novo marco ou ganho medido, H0/RAM-01 em 25% | 3,1% |
| 10/11/2026 | Implementação `bfbbf403` | Apoio a H0: primeiro contexto proprietário funcional de CPU-01 (0→25%), custom terrain Root-free com geometria real, cópias profundas e leitura após destruição da origem. 26 testes novos; 723 padrão +13 Root opt-in, 4.845 execuções adicionais, 37+1 grupos. Contexto completo/admissão/jobs/streaming pendentes, sem ganho medido; H0/RAM-01 25%, H1 2,5% | 3,6% |
| 10/11/2026 | Implementação `e076d96a` | Config lazy/custom terrain compostos, Json v2 opcional com ownership/deduplicação e comparação no kernel. 29 novos; 752 padrão +13 Root opt-in, 5.425 execuções adicionais, 38+1 grupos. Layout/seletores controlados; admissão/contexto completo/jobs/streaming pendentes. Sem novo marco ou ganho medido; CPU-01/H0/RAM-01 25% | 3,6% |
| 10/11/2026 | Implementação `b0caadce` | Root/construtor normal, layout/Constant/FlatSurface e LRU reais, arrays BaseTiles 32×32 completos comparados; metadata controlada, sem planeta/streaming. 19 novos opt-in; 752 padrão +32 opcionais, 5.520 execuções adicionais, 40 grupos, ASan/UBSan. Perlin/caches mutáveis, contexto/admissão/jobs pendentes; nenhum novo marco ou ganho medido | 3,6% |
| 10/11/2026 | Investigação de RNG | Manutenção de Root explicava interferência na medição; com Root encerrado, fixture preserva RNG. Parâmetros default do builder real consomem uma seed antes do override. 33 casos opt-in e 30 repetições de RNG aprovados com ASan/UBSan; captura/admissão e equivalência integrada pendentes | 3,6% |
| 10/11/2026 | Factory real em três recortes | Comparação dos seletores, caches de cavernas com eviction/reconstrução e falhas/RNG. 764 padrão +49 opcionais, 42 grupos e 15 repetições adicionais, ASan/UBSan; builder de planeta completo e admissão pendentes | 3,6% |
| 10/11/2026 | Builder real de região | Dez cenários com bioma, patch, líquido, cache, falha e BaseTiles, 764 padrão +59 opcionais, ASan/UBSan. Não são dez contratos concluídos; builder procedural/streaming pendentes | 3,6% |
| 10/11/2026 | Builder terrestre em validação | Dez verificações e dois testes da região contra referência anterior; 764 padrão +71 opcionais, ASan/UBSan. Builder terrestre com assets mínimos, Json/reload, RNG e layouts privados; referência independente do planeta, mods/saves/multiplayer e streaming pendentes | 3,6% |
| 10/11/2026 | Referência terrestre em validação | Builder terrestre comparado ao corpo pré-snapshot em três seeds e falha: layout, tiles e próximo RNG; 764 padrão +73 opcionais, ASan/UBSan. Contexto profundo/admissão, assets/mods representativos e streaming pendentes | 3,6% |
| 26/11/2026 | Contexto de seletores | Identidade por admissão + reserva POD antes do RNG legado; 772 padrão, 8 novos, 10 repetições, ASan/UBSan. Auditoria de defaults registrada; composição com static inputs/BaseTiles e sombra pendentes. Sem novo marco completo; CPU-01/H0/RAM-01 em 25% | 3,6% |
| 26/11/2026 | Contexto composto | Seletores+static inputs+identidade BaseTiles no mesmo ledger; 777 padrão, 5 novos, 10 repetições, ASan/UBSan. Comparação Root/builder e sombra pendentes. Sem novo marco completo; CPU-01/H0/RAM-01 em 25% | 3,6% |
| 26/11/2026 | Composto vs região Root | Parâmetros e amostras get() do composto = buildRegion real; 61 RealBlockInfo, 5 repetições, ASan/UBSan. Terrestre/BaseTiles/sombra pendentes. Sem novo marco completo | 3,6% |
| 26/11/2026 | Composto vs BaseTiles terrestre | staticInputs do composto = blockInfo/BaseTiles 32×32 terrestres; 62 RealBlockInfo, 5 repetições. Sombra pendente. Sem novo marco completo | 3,6% |
| 26/11/2026 | Sombra por setor | Admissão BaseTiles privados do composto, matches/descarte sem publicação; 782 padrão (5 novos), 63 RealBlockInfo, ASan/UBSan. Oceano/setor adjacente e noises pendentes. Sem novo marco completo | 3,6% |
| 26/11/2026 | Sombra oceano/adjacente | Oceano e setor {1,0} via composto+sombra; 65 RealBlockInfo, 5 repetições. Noises privados pendentes. Sem novo marco completo | 3,6% |
| 26/11/2026 | Sombra noises/caches | Árvore Cache/Perlin privada + composto/sombra 32×32; 66 RealBlockInfo, 5 repetições. IslandSurface/concorrência pendentes. Sem novo marco completo | 3,6% |
| 26/11/2026 | Sombras concorrentes | Dois setores no mesmo ledger (contrato+Root terrestre); 783 padrão, 67 RealBlockInfo. IslandSurface/pressão pendentes. Sem novo marco completo | 3,6% |
| 26/11/2026 | IslandSurface+pressão | Island sob composto/sombra + ledger apertado; 784 padrão, 68 RealBlockInfo. Stale de template pendente. Sem novo marco completo | 3,6% |
| 26/11/2026 | Sombra template stale | matches falha após bump de generationRevision; payload até discard; 785 padrão, 69 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Handoff task+sombra | WorkerPool + Tasks Stale/Cancelled sem publicação; 787 padrão, 70 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Handoffs concorrentes | Duas tasks/sombras no mesmo ledger; 788 padrão. Sem novo marco completo | 3,6% |
| 26/11/2026 | Handoffs concorrentes Root | Dois setores terrestres com handoff paralelo; 71 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Sombra vs hotReload | LookupSources stale após hotReload; identidade do produto permanece até discard; 72 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Sombra vs loadMods | loadMods deferido + discard; reload aplica override; 73 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Invalidate no handoff | Task invalidate + Cancelled + discard; 789 padrão. Sem novo marco completo | 3,6% |
| 26/11/2026 | Abandono de preparação | TaskPreparation sem handoff + discard; 790 padrão. Sem novo marco completo | 3,6% |
| 26/11/2026 | Abandono Root terrestre | Preparação abandonada após fill 32×32; 74 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Falha de produtor | fail+throw+Failed+discard; 791 padrão. Sem novo marco completo | 3,6% |
| 26/11/2026 | Falha de produtor Root | Fill terrestre + Failed + discard; 75 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | loadMods+reload sob sombra | Override imediato; produto matches até discard; 76 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Invalidate Root terrestre | Fill + invalidate + Cancelled + discard; 77 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | IslandSurface handoff | Island + task Stale + discard; 78 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Oceano handoff | Oceano + task Stale + discard; 79 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Noise handoff | Cache/Perlin + task Stale + discard; 80 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Ocean invalidate | Oceano + invalidate Cancelled + discard; 81 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Ocean abandon/fail | Oceano + preparation abandon + producer Failed; 83 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Island lifecycle | IslandSurface invalidate/abandon/fail; 86 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Noise lifecycle | Cache/Perlin invalidate/abandon/fail; 89 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Adjacent handoff | Setor {1,0} handoff Stale + invalidate; 91 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Adjacent lifecycle | Setor {1,0} abandon + producer Failed; 93 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Ocean/Island hotReload | Sombra sobrevive hotReload até discard; 95 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Ocean/Island loadMods | Sombra sobrevive loadMods até discard; 97 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Noise assets | Cache/Perlin hotReload + loadMods; 99 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Adjacent assets | Setor {1,0} hotReload + loadMods; 101 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Ocean/Island stale | TemplateRevision bump sob sombra oceano/Island; 103 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Noise/adjacent stale | TemplateRevision bump sob noise e setor {1,0}; 105 RealBlockInfo. Sem novo marco completo | 3,6% |
| 26/11/2026 | Concurrent ocean | Duas sombras oceano no ledger; 106 RealBlockInfo. Sem novo marco completo | 3,6% |
| 27/11/2026 | Integração R2 | Merge `--no-ff` R2 `f86b4d17` em `cursor/integration-sector-runtime-7342`; R2 25%; programa 18,4%→19,9% | 19,9% |
| 27/11/2026 | H3 CPU-04 CaveLiquid plan | Plano/delta privado sem publish; 7 testes NoAssets. CPU-04 0→25%; H3 2,5%; programa 4,1% | 4,1% |
| 27/11/2026 | H3 CPU-04 Finalize normalize | Delta normalização privado + estágio FinalizePlan; 7+7 NoAssets. Sem novo marco (CPU-04 permanece 25%) | 4,1% |
| 27/11/2026 | H3 CPU-04 Finalize intents | Placement intents ordenados sem spawn; 8 Finalize NoAssets. Sem novo marco | 4,1% |
| 27/11/2026 | H3 MD-02 TMX static | Produto intermediário camadas/conectores sem RNG/publish; 6 NoAssets. MD-02 0→25%; H3 5%; programa 4,6% | 4,6% |
| 27/11/2026 | H3 MD-03 TMX binding | Escolhas ordenadas sem facade; 5 NoAssets. MD-03 0→25%; H3 7,5%; programa 5,1% | 5,1% |
| 27/11/2026 | H3 MD-04 structure commands | Footprint/comandos/reservas sombra; 6 NoAssets. MD-04 0→25%; H3 10%; programa 5,6% | 5,6% |
| 27/11/2026 | H3 MD-05 batch staging | Batches ordenados + staging invisível/resume; 6 NoAssets. MD-05 0→25%; H3 12,5%; programa 6,1% | 6,1% |
| 27/11/2026 | H3 WT-04 publication pass | Orçamento de passagem + dirty diferido sombra; 5 NoAssets. WT-04 0→25%; H3 15%; programa 6,6% | 6,6% |
| 27/11/2026 | H3 IO-02 shadow DB | Harness commit/rollback/checkpoint + frontier blob; 7 NoAssets. IO-02 0→25%; H3 17,5%; programa 7,1% | 7,1% |
| 27/11/2026 | H3 IO-03 shadow checkpoint | Unidade lógica + seal/recover/reject; 6 NoAssets. IO-03 0→25%; H3 20%; programa 7,7% | 7,7% |
| 27/11/2026 | H3 IO-04 shadow unload | Unload/drain/keepAlive/handoff bloqueado; 6 NoAssets. IO-04 0→25%; H3 22,5%; programa 8,2% | 8,2% |
| 27/11/2026 | H3 IO-05 shadow packet | Pacotes confirmados + marcos + clocks; 6 NoAssets. IO-05 0→25%; H3 25%; programa 8,7% | 8,7% |
| 27/11/2026 | H3 shadow integration | WT-04 frontier→IO-03→IO-05; 4 NoAssets. Sem novo marco % (contratos seguem 25%) | 8,7% |
| 27/11/2026 | H3 CPU-04 flora/spawn | Grass-mod + spawn intents sombra; 6 NoAssets. Sem novo marco % (CPU-04 25%) | 8,7% |
| 27/11/2026 | H3 CPU-04 replaceBiome | Placeholders→materiais/hues sombra; 6 NoAssets. Sem novo marco % (CPU-04 25%) | 8,7% |
| 27/11/2026 | H3 MD-02 TMX Json decode | Decode Json controlado→produto estático; 6 NoAssets. Sem novo marco % (MD-02 25%) | 8,7% |
| 27/11/2026 | H3 MD-02 TMX codec | gzip/zlib/zstd base64 + flip strip; 9 NoAssets. Sem novo marco % (MD-02 25%) | 8,7% |
| 27/11/2026 | H3 MD-02 TMX Assets-fixture | Store in-memory + tileset refs/hash; NoAssets. Sem novo marco % (MD-02 25%) | 8,7% |
| 27/11/2026 | H3 MD-02 TMX cache/reload | Budget LRU + invalidate/reload epoch; 8 NoAssets. Sem novo marco % (MD-02 25%) | 8,7% |
| 27/11/2026 | Integração H3 delta | Merge `--no-ff` H3 `3bdf1927` (flora/replaceBiome/TMX decode/cache) em INT; H3 permanece 25% | 19,9% |
| 27/11/2026 | GPU-01 interface | `WorldGenerationComputeService` + CPU `DenseUint32Xor`; 6 testes. GPU-01 0→25%; H4 6,3% | 4,1% |
| 27/11/2026 | GPU-02/03/04 CPU-first | Fila/batch/sombra; 14 testes. GPU-02/03/04 0→25%; H4 25% | 5,6% |
| 27/11/2026 | GPU probe harness opt-in | `STAR_ENABLE_WORLDGEN_GL_COMPUTE`, shaders DenseUint32*, checklist Windows/RTX; H4 permanece 25% até PASS local | 5,6% |
| 27/11/2026 | Integração H4 | Merge `--no-ff` H4 `c44b1a38` (probe PASS `c7f6e605` + gtest opt-in) em INT; H4 25%; programa 19,9%→21,9% | 21,9% |
| 27/11/2026 | H5 GPU-05 seletor | `WorldGenerationHardwareSelector` por custo completo + fallback CPU; 7 testes. GPU-05 0→25%; H5 0→3,6%; programa 3,6→4,1% | 4,1% |
| 27/11/2026 | H5 fundações VAL/MOD + CPU-05 | Métricas, cenários, gates, perfis, equivalência, plataformas, governador; 27 testes. H5 25%; H1 5%; programa 4,1→7,7% | 7,7% |
| 27/11/2026 | Integração H5 | Merge `--no-ff` H5 `a2ec01f0` (probe 27/27 @ `254cc22e` + PS1 fix) em INT; tip `33628d9b`; Build #86 + CI #19 SUCCESS; H5 25%; programa 21,9%→25,5% | 25,5% |
| 27/11/2026 | CI Sector Runtime | Merge PR#3 (`ci-sector-runtime.yml`) → tip `8155297f`; CI Integration #20 + CI Sector Runtime #2 SUCCESS; Build #86 @ `33628d9b` permanece instalador; tip YAML ≠ tip material (`build.yml` não disparado); sem smoke até base local; % inalterado | 25,5% |
| 27/11/2026 | GPU-03 And/Or/Mul | Família densa asset-free ampliada (CPU+GL opt-in); 16/16 WorldGenerationComputeTest; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 GPU-03 | Merge `--no-ff` H4 `7754b2ca` em INT; tip material → Build autorizado; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-02/04 failContext+reproducers | recover failContext CPU + shadowEdgeCorpus/Reproducer; 17/17 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 GPU-02/04 | Merge `--no-ff` H4 `6b210ba0` em INT; Build `4741d691` permanece; 1 Build na tip nova após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-04 commit revalidate | fingerprintInput/commit revalidate gate; 18/18 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 GPU-04 revalidate | Merge `--no-ff` H4 `2f140d39` em INT; Build `4741d691` intacto; 1 Build na tip final após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-02 staging/VRAM | stagingSnapshot/peak/VRAM accounting; 19/19 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 GPU-02 staging | Merge `--no-ff` H4 `29a45b8a` em INT; Build `4741d691` intacto; 1 Build tip final após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-02 adoptOwnerThread | Affinity de mutações compute na thread dona; 20/20 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 GPU-02 owner | Merge `--no-ff` H4 `ef0e7f7c` em INT; Build `4741d691` intacto; 1 Build tip final após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Min/Max/Sub | DenseUint32 Min/Max/Sub asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-04 RNG/commitBatch | Approved RNG streams + commitBatch; 23/17→23 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 8c1bf6e6 | Merge `--no-ff` 3 commits H4 (Min/Max/Sub, RNG/commitBatch, docs) em INT; Build `4741d691` intacto; 1 Build tip final após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Shl/Shr | DenseUint32 Shl/Shr asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-04 catalog/shadowBatch | supportedKernels + compareShadowBatch; 26/26 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 2d4d3d21 | Merge `--no-ff` 3 commits H4 em INT; Build `46051218699` @ `312ff214` intacto; 1 Build tip nova após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Rotl/Rotr/Not | DenseUint32 Rotl/Rotr/Not asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 cancel/pollBatch | cancelBatch + pollBatch ticket control; 28/28 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 43c24859 | Merge `--no-ff` 3 commits H4 em INT; Build `46051218699` @ `312ff214` intacto; 1 Build tip final após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Clz/Ctz/Popcount | DenseUint32 Clz/Ctz/Popcount asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 completeBatch/kernelName | completeBatch + kernel name catalog; 30/30 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 ba1f3ab0 | Merge `--no-ff` 3 commits H4 em INT; Build `46051218699` @ `312ff214` intacto; 1 Build tip final após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Eq/Ne/BitReverse | DenseUint32 Eq/Ne/BitReverse asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02/04 fingerprint/opentickets | fingerprintIdentity + listOpenTickets; 32/32 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 ce4ced16 | Merge `--no-ff` 3 commits H4 em INT; Build `46051218699` @ `312ff214` intacto; 1 Build tip final após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Lt/Leu/AbsDiff | DenseUint32 Lt/Leu/AbsDiff asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-01/04 backend/summary | backendName + summarizeShadowReports; 34/34 testes; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 877d3e24 | Merge `--no-ff` 3 commits H4 em INT; Build `312ff214` FAILURE ThreadStub; wait sleep fix R1; programa 25,5% | 25,5% |
| 27/11/2026 | R1 ThreadStub CI flake | Wait loops usam Thread::sleep(1) em vez de yield puro (Windows CI); % inalterado | 25,5% |
| 27/11/2026 | GPU-03 Gt/Geu/Xnor | DenseUint32 Gt/Geu/Xnor asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-01/02 cancelAll/verdicts | cancelAll + poll/shadow/commit verdict names; 36/36; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 2bbbda52 | Merge `--no-ff` 3 commits H4 em INT; Build `460530` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Nand/Nor/MulHi | DenseUint32 Nand/Nor/MulHi asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 ticket helpers | ticketIsOpen + rejectedDuplicates; 38/38; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 32ecbf02 | Merge `--no-ff` 3 commits H4 em INT; Build `460530` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 AndNot/Sat* | DenseUint32 AndNot/SatAdd/SatSub asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-01 cap fingerprint | fingerprintCapabilities + supportedKernelCount; 40/40; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 dd6065c7 | Merge `--no-ff` 3 commits H4 em INT; Build `460530` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 OrNot/Avg/IsPow2 | DenseUint32 OrNot/Avg/IsPow2 asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 drain/peak tickets | drainOpenTickets + peakOpenTickets; 42/42; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 fd7f6ff4 | Merge `--no-ff` 3 commits H4 em INT; Build `460530` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Bswap/Parity/BitTest | DenseUint32 Bswap/Parity/BitTest asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-01 named/backend helpers | runNamedKernel + isBackendSupported; 44/44; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 da285a29 | Merge `--no-ff` 3 commits H4 em INT; Build `460530` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HasZeroByte/NextPow2/MaskLow | DenseUint32 HasZeroByte/NextPow2/MaskLow asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 by-kernel tickets | listOpenTicketsByKernel + countOpenTicketsByKernel; 46/46; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 5c4c3216 | Merge `--no-ff` 3 commits H4 em INT; Build `460552` @deb9c018 intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Ilog2/BroadcastByte/ByteSum | DenseUint32 Ilog2/BroadcastByte/ByteSum asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 cancel-by-kernel | cancelOpenTicketsByKernel; 48/48; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 d95fdcc5 | Merge `--no-ff` 3 commits H4 em INT; Build `460552` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Sext8/Sext16/ExtractByte | DenseUint32 Sext8/Sext16/ExtractByte asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 drain-by-kernel | drainOpenTicketsByKernel; 50/50; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 0d6753e1 | Merge `--no-ff` 3 commits H4 em INT; Build `460552` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 BitSet/BitClear/BitToggle | DenseUint32 BitSet/BitClear/BitToggle asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-01 submitNamed | submitNamed ASCII kernel tickets; 52/52; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 573296c7 | Merge `--no-ff` 3 commits H4 em INT; Build `460552` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Neg/Abs/RolBytes | DenseUint32 Neg/Abs/RolBytes asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 staging fingerprint | fingerprintStagingSnapshot; 54/54; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 b3e61151 | Merge `--no-ff` 3 commits H4; Build `460552` SUCCESS ThreadStub PASS; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 RorBytes/SignMask/IsZero | DenseUint32 RorBytes/SignMask/IsZero asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 complete-by-kernel | completeOpenTicketsByKernel; 56/56; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 a653e2ed | Merge `--no-ff` 3 commits H4 em INT; Build `460570` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 IsNonzero/MaskHigh/SatMul | DenseUint32 IsNonzero/MaskHigh/SatMul asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-04 shadow fingerprint | fingerprintShadowSummary; 58/58; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 e366452d | Merge `--no-ff` 3 commits H4 em INT; Build `460570` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 SwapHalves/Clo/Cto | DenseUint32 SwapHalves/Clo/Cto asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-04 compareShadowNamed | compareShadowNamed ASCII kernels; 60/60; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 74f12e85 | Merge `--no-ff` 3 commits H4 em INT; Build `460570` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 ReverseNibbles/ByteMax/ByteMin | DenseUint32 ReverseNibbles/ByteMax/ByteMin asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 inFlightByKernel | inFlightByKernel pending counts; 62/62; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 907305a5 | Merge `--no-ff` 3 commits H4 em INT; Build `460570` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Dup16/ReverseBitsInBytes | DenseUint32 DupLow16/DupHigh16/ReverseBitsInBytes asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 ready-by-kernel | readyOpenTicketsByKernel; 64/64; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 30b43e50 | Merge `--no-ff` 3 commits H4 em INT; Build `460570` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 IsolateLsb/IsolateMsb/LsbMask | DenseUint32 IsolateLsb/IsolateMsb/LsbMask asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 cancelled-by-kernel | cancelledOpenTicketsByKernel; 66/66; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 0364a4bb | Merge `--no-ff` 3 commits H4 em INT; Build `460590` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 ClearLsb/GrayEncode/GrayDecode | DenseUint32 ClearLsb/GrayEncode/GrayDecode asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 any-by-kernel | anyOpenTicketsByKernel; 68/68; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 6fbec84b | Merge `--no-ff` 3 commits H4 em INT; Build `460590` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 SmearLsb/ClearMsb/ByteXor | DenseUint32 SmearLsb/ClearMsb/ByteXor asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 failed-by-kernel | failedOpenTicketsByKernel; 70/70; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 ff592cff | Merge `--no-ff` 3 commits H4 em INT; Build `460590` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 SmearMsb/ByteOr/ByteAnd | DenseUint32 SmearMsb/ByteOr/ByteAnd asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listReady-by-kernel | listReadyOpenTicketsByKernel; 72/72; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 32414ed0 | Merge `--no-ff` 3 commits H4 em INT; Build `460590` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 KeepOdd/Even/SwapAdj | DenseUint32 KeepOddBits/KeepEvenBits/SwapAdjacentBits asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listFailed-by-kernel | listFailedOpenTicketsByKernel; 74/74; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 6d02562f | Merge `--no-ff` 3 commits H4 em INT; Build `460607` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Compress/ExpandLow16 | DenseUint32 CompressOddBits/CompressEvenBits/ExpandLow16ToOdd asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listCancelled-by-kernel | listCancelledOpenTicketsByKernel; 76/76; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 541751dc | Merge `--no-ff` 3 commits H4 em INT; Build `460607` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 ExpandEven/Interleave | DenseUint32 ExpandLow16ToEven/InterleaveHalves/DeinterleaveHalves asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listInFlight-by-kernel | listInFlightByKernel; 78/78; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 68185068 | Merge `--no-ff` 3 commits H4 em INT; Build `460607` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 NibbleXor/Or/And | DenseUint32 NibbleXor/NibbleOr/NibbleAnd asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyInFlight-by-kernel | anyInFlightByKernel; 80/80; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 229460e4 | Merge `--no-ff` 3 commits H4 em INT; Build `460607` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 NibbleSum/Max/Min | DenseUint32 NibbleSum/NibbleMax/NibbleMin asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyReady-by-kernel | anyReadyOpenTicketsByKernel; 82/82; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 f64b127c | Merge `--no-ff` 3 commits H4 em INT; Build `460607` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 Extract/Insert/BroadcastNibble | DenseUint32 ExtractNibble/InsertNibble/BroadcastNibble asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyFailed-by-kernel | anyFailedOpenTicketsByKernel; 84/84; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 d9bf93c0 | Merge `--no-ff` 3 commits H4 em INT; Build `460607` PASS; Build `460629` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 SwapAdj/Rol/RorNibbles | DenseUint32 SwapAdjacentNibbles/RolNibbles/RorNibbles asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyCancelled-by-kernel | anyCancelledOpenTicketsByKernel; 86/86; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 2b185c3c | Merge `--no-ff` 3 commits H4 em INT; Build `460629` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HasZero/Sext/CountZeroNibbles | DenseUint32 HasZeroNibble/SextNibble/CountZeroNibbles asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardReady-by-kernel | discardReadyOpenTicketsByKernel; 88/88; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 8946524d | Merge `--no-ff` 3 commits H4 em INT; Build `460629` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 PackLow/High/ExpandLowNibbles | DenseUint32 PackLowNibbles/PackHighNibbles/ExpandLowNibbles asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardFailed-by-kernel | discardFailedOpenTicketsByKernel; 90/90; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 464b2dc4 | Merge `--no-ff` 3 commits H4 em INT; Build `460629` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 ExpandHigh/Replace/MaskNibbles | DenseUint32 ExpandHighNibbles/ReplaceNibble/MaskNibbles asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardCancelled-by-kernel | discardCancelledOpenTicketsByKernel; 92/92; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 ccbabd50 | Merge `--no-ff` 3 commits H4 em INT; Build `460629` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 AllEqual/Range/BroadcastAt | DenseUint32 AllNibblesEqual/NibbleRange/BroadcastNibbleAt asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardTerminal-by-kernel | discardTerminalOpenTicketsByKernel; 94/94; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 e3dbcf4e | Merge `--no-ff` 3 commits H4 em INT; Build `460650` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfSum/Max/Min | DenseUint32 HalfSum/HalfMax/HalfMin asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listOpenKernels | listOpenKernels; 96/96; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 d4e11977 | Merge `--no-ff` 3 commits H4 em INT; Build `460650` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfXor/Or/And | DenseUint32 HalfXor/HalfOr/HalfAnd asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 countOpenKernels | countOpenKernels; 98/98; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 5e0a8f71 | Merge `--no-ff` 3 commits H4 em INT; Build `460650` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 BroadcastHalf/HalfEq/HalfRange | DenseUint32 BroadcastHalf/HalfEq/HalfRange asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyOpenKernels | anyOpenKernels; 100/100; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 f1d26097 | Merge `--no-ff` 3 commits H4 em INT; Build `460650` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfLt/Gt/Ne | DenseUint32 HalfLt/HalfGt/HalfNe asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listReadyOpenKernels | listReadyOpenKernels; 102/102; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 452928b9 | Merge `--no-ff` 3 commits H4 em INT; Build `460650` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfLeu/Geu/Avg | DenseUint32 HalfLeu/HalfGeu/HalfAvg asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 countReadyOpenKernels | countReadyOpenKernels; 104/104; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 91dd5d50 | Merge `--no-ff` 3 commits H4 em INT; Build `460650` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 BroadcastHighHalf/HalfSub/HalfMul | DenseUint32 BroadcastHighHalf/HalfSub/HalfMul asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyReadyOpenKernels | anyReadyOpenKernels; 106/106; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 07afb53f | Merge `--no-ff` 3 commits H4 em INT; Build `460650` PASS; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfSatAdd/SatSub/MulHi | DenseUint32 HalfSatAdd/HalfSatSub/HalfMulHi asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listFailedOpenKernels | listFailedOpenKernels; 108/108; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 901a6ad1 | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfDiv/Mod/CeilDiv | DenseUint32 HalfDiv/HalfMod/HalfCeilDiv asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 countFailedOpenKernels | countFailedOpenKernels; 110/110; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 0eb034a9 | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfIsDivisible/Gcd/Select | DenseUint32 HalfIsDivisible/HalfGcd/HalfSelect asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyFailedOpenKernels | anyFailedOpenKernels; 112/112; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 e9aadc63 | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfLcm/Coprime/AlignUp | DenseUint32 HalfLcm/HalfCoprime/HalfAlignUp asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listCancelledOpenKernels | listCancelledOpenKernels; 114/114; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 ca61eb1f | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfAlignDown/Rotl/Rotr | DenseUint32 HalfAlignDown/HalfRotl/HalfRotr asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 countCancelledOpenKernels | countCancelledOpenKernels; 116/116; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 66536948 | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfPopcount/Clz/Ctz | DenseUint32 HalfPopcount/HalfClz/HalfCtz asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyCancelledOpenKernels | anyCancelledOpenKernels; 118/118; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 3f16abd3 | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfParity/BitReverse/Bswap | DenseUint32 HalfParity/HalfBitReverse/HalfBswap asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listPendingOpenKernels | listPendingOpenKernels; 120/120; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 987e6fca | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfNot/Neg/Abs | DenseUint32 HalfNot/HalfNeg/HalfAbs asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 countPendingOpenKernels | countPendingOpenKernels; 122/122; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 160170aa | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfSignMask/IsZero/IsNonzero | DenseUint32 HalfSignMask/HalfIsZero/HalfIsNonzero asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyPendingOpenKernels | anyPendingOpenKernels; 124/124; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 1a7570cd | Merge `--no-ff` 3 commits H4 em INT; Build `460670` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfClo/Cto/IsPow2 | DenseUint32 HalfClo/HalfCto/HalfIsPow2 asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listPendingOpenTicketsByKernel | listPendingOpenTicketsByKernel; 126/126; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 653b865f | Merge `--no-ff` 3 commits H4 em INT; tip material → 1 Build; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfIlog2/NextPow2/MaskLow | DenseUint32 HalfIlog2/HalfNextPow2/HalfMaskLow asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 pendingOpenTicketsByKernel | pendingOpenTicketsByKernel; 128/128; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 c5620193 | Merge `--no-ff` 3 commits H4 em INT; Build `460759` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfMaskHigh/BitTest/IsolateLsb | DenseUint32 HalfMaskHigh/HalfBitTest/HalfIsolateLsb asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyPendingOpenTicketsByKernel | anyPendingOpenTicketsByKernel; 130/130; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 8b1b9591 | Merge `--no-ff` 3 commits H4 em INT; Build `460759` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfIsolateMsb/ClearLsb/LsbMask | DenseUint32 HalfIsolateMsb/HalfClearLsb/HalfLsbMask asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardPendingOpenTicketsByKernel | discardPendingOpenTicketsByKernel; 132/132; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 a4792b8f | Merge `--no-ff` 3 commits H4 em INT; Build `460759` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfGrayEncode/Decode/SmearLsb | DenseUint32 HalfGrayEncode/HalfGrayDecode/HalfSmearLsb asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 countPendingOpenTickets | countPendingOpenTickets; 134/134; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 d4798e06 | Merge `--no-ff` 3 commits H4 em INT; Build `460759` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfClearMsb/SmearMsb/KeepOddBits | DenseUint32 HalfClearMsb/HalfSmearMsb/HalfKeepOddBits asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listPendingOpenTickets | listPendingOpenTickets; 136/136; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 8e48af1c | Merge `--no-ff` 3 commits H4 em INT; Build `460759` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfKeepEven/SwapAdj/CompressOdd | DenseUint32 HalfKeepEvenBits/HalfSwapAdjacentBits/HalfCompressOddBits asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 listReadyOpenTickets | listReadyOpenTickets; 138/138; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 3289c13d | Merge `--no-ff` 3 commits H4 em INT; Build `460759` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfCompressEven/ExpandLow8 | DenseUint32 HalfCompressEvenBits/HalfExpandLow8ToOdd/Even asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 countReadyOpenTickets | countReadyOpenTickets; 140/140; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 90e2138c | Merge `--no-ff` 3 commits H4 em INT; Build `460759` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfInterleave/Deinterleave/SwapBytes | DenseUint32 HalfInterleaveBytes/HalfDeinterleaveBytes/HalfSwapBytes asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 anyReadyOpenTickets | anyReadyOpenTickets; 142/142; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 3bdb3ffe | Merge `--no-ff` 3 commits H4 em INT; Build `460759` SUCCESS; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfNibbleXor/Or/And | DenseUint32 HalfNibbleXor/HalfNibbleOr/HalfNibbleAnd asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardReadyOpenTickets | discardReadyOpenTickets; 144/144; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 b94ca245 | Merge `--no-ff` 3 commits H4 em INT; Build `460777` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | H5 scale metrics bridge | ScaleMetrics + H4 tip kernels; H5 permanece 25% | 25,5% |
| 27/11/2026 | H5 Instalaveis bootstrap | script+doc+gitignore Desktop dump (`96ab005a`) | 25,5% |
| 27/11/2026 | Integração H5 96ab005a | Merge `--no-ff` H5 (bridge+Instalaveis) em INT; Build `460777` intacto; tip material → 1 Build após terminal; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfNibbleSum/Max/Min | DenseUint32 HalfNibbleSum/HalfNibbleMax/HalfNibbleMin asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardFailedOpenTickets | discardFailedOpenTickets; 146/146; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 3ebdf921 | Merge `--no-ff` 3 commits H4 em INT; Build `460777` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfSwapAdjacentNibbles/Rol/Ror | DenseUint32 HalfSwapAdjacentNibbles/HalfRolNibbles/HalfRorNibbles asset-free; H4 permanece 25% | 25,5% |
| 27/11/2026 | GPU-02 discardCancelledOpenTickets | discardCancelledOpenTickets; 148/148; H4 permanece 25% | 25,5% |
| 27/11/2026 | Integração H4 9e93aa31 | Merge `--no-ff` 3 commits H4 em INT; Build `460777` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 HalfHasZeroNibble lote | DenseUint32 HalfHasZeroNibble/CountZero/Broadcast + Sext/Extract/Insert + AllEqual/Range/Mask; H4 25% | 25,5% |
| 27/11/2026 | GPU-02 discardTerminal/Pending/anyPending | discardTerminal + discardPending + anyPendingOpenTickets; 154/154; H4 25% | 25,5% |
| 27/11/2026 | Integração H4 lote 828a45d2 | Merge `--no-ff` lote H4 (3 tips) após janela ≥15 min; Build `460793` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | H5 scale gates + transferMs | AdoptionFromScaleMetrics + calibrated transfer; 36 testes; H5 25% | 25,5% |
| 27/11/2026 | H5 scenario campaign | Campaign recorder + governor-from-scale; 40 testes; H5 25% | 25,5% |
| 27/11/2026 | H5 scale evidence bundle | Integrator review pack; Desktop probe 44/44 @`62fba03a`; H5 25% | 25,5% |
| 27/11/2026 | Integração H5 62fba03a | Merge `--no-ff` H5 até probe tip; `da430a98` retido; Build `460793` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | H5 scale profile advice | recommendProfileFromScaleEvidence opt-in; Desktop 46/46 @`da430a98`; H5 25% | 25,5% |
| 27/11/2026 | H5 Desktop probe attestation | Attestation pack; Desktop 48/48 @`ffce0834`; H5 25% | 25,5% |
| 27/11/2026 | Integração H5 ffce0834 | Merge `--no-ff` da430a98+ffce0834; Build `460793` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | H5 evidence fingerprint | Fingerprint determinístico no evidence pack; Desktop 49/49 @`f1bddd2b`; H5 25% | 25,5% |
| 27/11/2026 | Integração H5 f1bddd2b | Merge `--no-ff`; H5 standby depois; Build `460793` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 nibble lote 929e→81a0 | Broadcast/Widen/Add/Sub/Div/Clamp/And/Or/Xor nibble kernels; H4 25% | 25,5% |
| 27/11/2026 | GPU-02 ticket lote listFailed→listTerminal | list/count/any Failed/Cancelled + listTerminal; 168/168; H4 25% | 25,5% |
| 27/11/2026 | Integração H4 lote 81a04ab6 | Merge `--no-ff` 7 tips H4 após janela ≥15 min; Build `460813` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 nibble lote 18f2→5e2e | Shl/Ror/Abs/cmp/range/popcount/lsb/msb nibble kernels; H4 25% | 25,5% |
| 27/11/2026 | GPU-02 Terminal*/anyOpenTickets | count/list/any Terminal tickets/kernels + anyOpenTickets; 186/186; H4 25% | 25,5% |
| 27/11/2026 | Integração H4 lote 5e2e848b | Merge `--no-ff` 9 tips H4 após janela ≥15 min; Build `460813` SUCCESS → 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 nibble lote a132→74c5 | uint16 catalog + LsbMask/Gray/Clz/Pow2/Rot/Neg nibble; H4 25% | 25,5% |
| 27/11/2026 | GPU-02 RejectedDuplicates | count/any/list/has/remove/fingerprint RejectedDuplicates; 200/200; H4 25% | 25,5% |
| 27/11/2026 | Integração H4 lote 74c52528 | Merge `--no-ff` após janela ≥15 min; Build `460830` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 27/11/2026 | GPU-03 nibble lote c142→e641 | DecWrap/Nand/Xnor/Implies/Fill/GeSat kernels; H4 25% | 25,5% |
| 27/11/2026 | GPU-02 rejectedDuplicates* | empty/fingerprint/has/count/list/any; 212/212; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote e641c669 | Merge `--no-ff` após janela ≥15 min desde `66fe2851`; Build `460846` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 nibble lote 67c5→4f3e | Rotl/Avg/Mid/Range3/Avg3/Blend/SatWeighted kernels; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | clear/size/contains/remove/reset/isEmpty/cardinality/members; 228/228; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote 4f3e2990 | Merge `--no-ff` após janela; Build `460864` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 nibble lote 8f37→d342 | IfNe/ModAdd/FloorDiv/ShlWrap/RotlWrap/Mirror kernels; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | digest/purge/hash/vacant/population/snapshot; 240/240; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote d3423fa4 | Merge `--no-ff` após janela; Build `460880` intacto; 1 Build tip final; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote 403d→f3fa | SubBorrow/Deinterleave/BitExtract/RoundShr/MaxParam/Square; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | includes/length/collection/flush/checksum/present; 252/252; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote f3fa4e4a | Merge `--no-ff` após janela; Build `460880` SUCCESS; 1 Build tip final; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote 92fa→6e68 | Dec/TestBit/AndNot/KeepHighBits kernels; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | inventory/roster/holds/drain; 264/264; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote 6e6860aa | Merge idle antecipado; Build `460895` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote 2772→8a28 | AvgRound/MulLo/AddSat/SubSat/Next/PrevMultiple; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | seal/span; 268/268; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote 8a28de68 | Merge idle antecipado; Build `460895` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote 7c9d→07d3 | MulSat/Step/Gate/PassLt/PassGt/PassLe; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | absent/volume/ledger; 274/274; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote 07d36f45 | Merge idle antecipado; Build `460911` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote bbac→b987 | PassEq/StepEq/Mirror/Scale15; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | mark/void/catalog; 280/280; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote b98768cf | Merge idle antecipado; Build `460911` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote 32bb→e4f8 | SameSign/SignCopy/Isqrt/Pow2Fill/Log2Floor; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | magnitude/owns/sweep; 286/286; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote e4f89cf7 | Merge idle antecipado; Build `460925` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote fe84→acd1 | CeilPow2/Asr/Gcd/Lcm/CoprimeFill; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | stamp/breadth/register; 292/292; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote acd1be1a | Merge idle antecipado; Build `460925` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote aab6→9358 | IsDivisible/BitAndFill/Hamming/IntersectPop/UnionPop; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | sigil/depth/wipe; 298/298; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote 93588277 | Merge idle antecipado; Build `460925` SUCCESS; 1 Build tip final; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote d0a0→ebb7 | DisjointFill/LtPop/AvgBits/MaxPopPick/MinPopPick; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | tally/archive/token; 304/304; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote ebb7fe61 | Merge idle antecipado HEAD H4; Build `460942` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-03 DenseUint32 lote 73db→2796 | PopDelta/PopSubSat/NePopFill/PopMin/PopMax; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 rejectedDuplicates* | roll/scrub/cipher; 310/310; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 lote 2796b301 | Merge idle antecipado; Build `460954` intacto; hold dispatch; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 GlOwner+Fence | Owner-thread affinity + non-blocking fence harness; H4 25% | 25,5% |
| 28/11/2026 | GPU-02 deferred pump + terrain sketch | pumpFences tickets + TerrainField/Biome CPU; 318/318; 50% em progresso | 25,5% |
| 28/11/2026 | Integração H4 material 84378eb7 | Merge idle antecipado; Build `460966` intacto; hold tip final; programa 25,5% | 25,5% |
| 28/11/2026 | GPU m50 Terrain/Biome GL | Shaders + probe harness + Desktop V checklist; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 material c624921b | Merge idle/janela; tip green anterior; 1 Build tip final; programa 25,5% | 25,5% |
| 28/11/2026 | GPU m50 GL-ON + evidence | Testes GL-ON alinhados; timing + driver_evidence; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 material 889294ad | Merge idle antecipado; Build `461008` intacto; hold tip final | 25,5% |
| 28/11/2026 | GPU m50 gain pipeline | dispatchPipeline Max2→ClampU16→BiomeIdBucket; H4 25% | 25,5% |
| 28/11/2026 | Integração H4 material 85ab73ba | Merge idle; Build `461022` intacto; hold tip final @HEAD | 25,5% |
| 28/11/2026 | Desktop gain_pipeline | gpu_faster=1 NVIDIA (ratio~17–23); H4 25% | 25,5% |
| 28/11/2026 | Docs multi-driver path | Tip `8418c5f6` docs-only merge; sem Build spam; 2º vendor aberto | 25,5% |
| 28/11/2026 | GPU-02 m50 WorldThread runtime | `WorldGenerationComputeRuntime` opt-in + pump em `WorldServerThread`; 320/320 cloud-safe; 2º vendor estacionado; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 76ab0fa2 | Merge idle antecipado WorldThread runtime; tip-final Build após prior SUCCESS; programa 25,5% | 25,5% |
| 28/11/2026 | H5 WorldThread scale adapter | Observa pump H4 + custos calibrados; rehearsal ≠ ganho; H5 permanece 25% | 25,5% |
| 28/11/2026 | Integração H5 dc05af64 | Merge idle antecipado; Build `46120464804` em voo hold; 1 tip-final pós-terminal; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 publish/dual-context prep | PublishGate stage-only + GlDevice dual-context stubs; 323/323; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material f7440265 | Merge idle antecipado; Build `46120464804` em voo hold; 1 tip-final pós-terminal; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 prep admission→staged | Admission Terrain/Biome + heuristic backend + stageReady; 324/324; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material d746256c | Merge idle antecipado; Build `46120464804` em voo hold; 1 tip-final pós-terminal; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 dual-context Desktop harness | Probe/GL dual-context WorldThreadHidden; Desktop PASS pendente; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 35f196c6 | Merge idle antecipado; Build `46120464804` SUCCESS; tip-final `46121869802` @HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | H5 WorldThreadScale wiring | Observador H5→ComputeRuntime real; 58/58; H5 permanece 25% | 25,5% |
| 28/11/2026 | Integração H5 1fc652c5 | Merge idle; Build tip-final `46121869802` em voo hold; 1× HEAD pós-terminal; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 live publish limited | Opt-in in-memory sink + NVIDIA criteria ledger; dual_context PASS consumido; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 7a4d7140 | Merge idle antecipado; Build `46121869802` em voo hold; 1 tip-final pós-terminal; programa 25,5% | 25,5% |
| 28/11/2026 | Docs WorldStorage adopt standby | Tip `3fd20f75` docs-only; WorldStorage not cloud-safe; H4 standby 2º vendor; sem Build spam | 25,5% |
| 28/11/2026 | Integração H4 docs 3fd20f75 | Merge docs-only; Build tip-final intacto; sem novo Build; programa 25,5% | 25,5% |
| 28/11/2026 | GPU m50 AMD 2º vendor | AMD iGPU PASS consumido (`e1938529`); NVIDIA+AMD multi-driver; H4 permanece 25%; sem claim 50% | 25,5% |
| 28/11/2026 | Integração H4 docs 965f6321 | Merge docs-only idle; tip-final `46123319091` intacto; sem novo Build; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 sector-adopt limited | Opt-in receipts Terrain/Biome vs storage geometry; Desktop probe; DenseUint32 refused; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 5bd21c58 | Merge batch-window; tip-final Build pós-merge; programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 renderer-share admission | Gate cloud-safe; activation off; Desktop adopt clang/assets; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 9d925b90 | Merge; tip-final Build hold (46150379850 in_progress); programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 activation blocked | RefusedActivationBlocked; blockers donor/sync/review; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 84d8e5a6 | Merge; tip-final Build hold (46150379850 in_progress); programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 BaseTiles mapping limited | Overlay Terrain/Biome naming only; refuse install/DenseUint32; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material fd8fe4fd | Merge; tip-final Build hold (46151461774 in_progress); programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 BaseTiles materialize limited | Private BlockBiome BiomeIndex 32x32; refuse live install; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 7db250dc | Merge; tip-final Build hold (46151461774 in_progress); programa 25,5% | 25,5% |
| 28/11/2026 | GPU-05 m50 transport cost | Estimated/measured upload/dispatch/readback na admissão; H4/H5 25% | 25,5% |
| 28/11/2026 | Docs live-install blocked | WorldStorage live BaseTiles install unsafe; tip-final hold; sem claim 50% | 25,5% |
| 28/11/2026 | Integração H4 material ee862478 | Merge; tip-final Build hold (46151461774 in_progress); programa 25,5% | 25,5% |
| 28/11/2026 | GPU-02 m50 live install gated (Owner+backup) | BlockBiome live+rollback; backup verified; 331/331; Desktop PASS; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 69b7fc8a | Merge idle/lote após Desktop PASS; tip-final Build hold se em voo; programa 25,5% | 25,5% |
| 28/11/2026 | Desktop PASS live-install gated | tip 69b7fc8a sandbox; live untouched; H4 idle (review/share/setores OPEN) | 25,5% |
| 28/11/2026 | Integração H4 docs a674eb35 | Merge docs-only Desktop PASS notes; tip-final intacto; sem novo Build; programa 25,5% |
| 28/11/2026 | GPU-05 m50 transport wall-clock harness | GL stage timings + Desktop probe; H4 permanece 25% | 25,5% |
| 28/11/2026 | Integração H4 material 200a6b66 | Merge idle após Desktop PASS; tip-final Build hold se em voo; programa 25,5% | 25,5% |
| 28/11/2026 | m50 production setores/s harness | SectorThroughput + Desktop PASS; ≠ gain/transport; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 01b32e10 | Merge idle após Desktop PASS; tip-final Build no HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | Full ServerTile private materialize | MergeFromBase + BlockBiome only; no live overwrite; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 013e67a6 | Merge idle Gaps 2–3 lote; tip-final hold se em voo; programa 25,5% | 25,5% |
| 28/11/2026 | Gap 3 share design audited; activation BLOCKED | DonorSyncDesign + next=Application donor hook; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 70db11cc | Merge Gaps 2–3 (ServerTile + share design); tip-final hold se em voo; programa 25,5% | 25,5% |
| 28/11/2026 | GlShareDonorRegistry opt-in | Application donor hook; share still off; Desktop PASS; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material aeec0a81 | Merge idle após Desktop PASS; tip-final hold se em voo; programa 25,5% | 25,5% |
| 28/11/2026 | Wire SHARE_WITH + WorldThread MakeCurrent sync | Sibling create/claim; activation OFF; Desktop PASS; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material b59eda42 | Merge idle após Desktop PASS; tip-final Build no HEAD; programa 25,5% | 25,5% |

| 28/11/2026 | WorldThread SHARE_WITH claim (activation OFF) | Claim sibling path; Desktop STOP mouse; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Headless SHARE_WITH wired_claimed probe | Probe-only; no GUI; Desktop PASS; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 1bc1fba7 | Merge idle após Desktop PASS headless (inclui 8554d1bc); tip-final Build no HEAD; programa 25,5% | 25,5% |

| 28/11/2026 | Shared-sibling compute+fence under donor MakeCurrent | headless probe; renderer_share=0; Desktop PASS; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 4ef6ba4c | Merge idle após Desktop PASS; tip-final hold se em voo → Build no novo HEAD; programa 25,5% | 25,5% |

| 28/11/2026 | Independent-review gates renderer share | Packet + admission; rendererShareSupported OFF; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material bf19973e | Merge idle; tip-final hold se em voo → Build no novo HEAD; programa 25,5% | 25,5% |

| 28/11/2026 | Harden republish-while-claimed + rendererShareSupported opt-in | default-off; WorldThreadHidden; DenseUint32 refused; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 4c3eece9 | Merge idle; tip-final hold se em voo → Build no novo HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | Path C WorldServerThread claim observability | ShareClaimSource + lastShareClaimObservation; headless; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material cd95c4ac | Merge idle Path C claim observation; tip-final Build no HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | Desktop LIVE INSTALL tip-final de0dcc41 PASS | Installer→Instalaveis; next=headless Path C smoke; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Path C first-wired obs fix | wired+obs=none → claimed_*; headless; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material c3888af3 | Merge idle Path C first-wired (+ absorb); tip-final Build no HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | Desktop Path C smoke PASS fb4a06df | claimed_handoff + path_c_obs; share ladder closed headless; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | ServerTile private EnvironmentBiome | BlockBiome|EnvBiome BiomeIdBucket; semanticComplete=false; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 497ad143 | Merge idle EnvironmentBiome (cloud-safe); tip-final Build no HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | BaseTiles private EnvironmentBiome channel | environmentBiomeChannel + Block|Env fields; cloud-safe; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 5e3f20cd | Merge idle BaseTiles EnvBiome channel; tip-final hold→Build no novo HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | Runtime ServerTile materialize wiring | serverTileMaterializeLimited + materializeServerTilePrivate; cloud-safe; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 348d51be | Merge idle Runtime ServerTile; tip-final hold→Build no HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | LiveInstall optional EnvironmentBiome | gated path may apply EnvBiome channel; cloud-safe; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material 903f6444 | Merge idle LiveInstall EnvBiome; tip-final hold→Build no HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | ServerTile Block+Env semanticComplete | private Block|Env marks semanticComplete=true; H4 permanece 25%; sem claim | 25,5% |
| 28/11/2026 | Integração H4 material b7d0be6b | Merge idle semanticComplete; tip-final hold→Build no HEAD; programa 25,5% | 25,5% |
| 28/11/2026 | H4 CLAIM 50% LIBERADO | Project/user; GPU-01..04 25→50%; H4 25→50%; programa 25,5→27,6%; DenseUint32 refused | 27,6% |
| 28/11/2026 | Integração H4 claim cd0818b9 | Merge idle claim docs+gate; tip-final hold→Build no HEAD; H4 **50% claimed** | 27,6% |
| 28/11/2026 | H4 SelectionQuery for GPU-05 | GlTiming→sample + Runtime query; cross-phase; sem claim extra; DenseUint32 refused | 27,6% |
| 28/11/2026 | Integração H4 SelectionQuery 2c7cbea8 | Merge idle cloud-safe; tip-final hold→Build no HEAD; sem claim extra | 27,6% |
| 28/11/2026 | H4 m75 criteria proposal | GPU-01…04→75% checklist cloud+Desktop headless; PROPOSTA; sem self-claim | 27,6% |
| 28/11/2026 | Integração H4 m75 proposal e1af9149 | Docs-only; sem tip-final; H4 permanece 50% | 27,6% |
| 28/11/2026 | R1 local-shadow owner | Mailbox kinds/borda/checkpoint na OS thread dona; REG-01/02/WT-05 25→50%; R1 25→50% | 29,1% |
| 28/11/2026 | Integração R1 local-shadow 32205fb9 | Merge cloud-safe; tip-final hold/acumula; H5 claim HOLD | 29,1% |
| 28/11/2026 | H2 prefetch/cache 50% | RAM-02..05/WT-03/IO-01 25→50% sombra; H2 25→50%; PreparedSector INT canônico | 32,1% |
| 28/11/2026 | Integração H2 e5e8dcf1 | Merge cloud-safe; tip-final acumula; H5 claim HOLD | 32,1% |
| 28/11/2026 | H0 VAL-01 route/save | StreamingScenario rota/save/config + route-shadow; sem claim 50%; H0 permanece 25% | 32,1% |
| 28/11/2026 | Integração H0 622438d2 | Merge cloud-safe; tip-final acumula; H5 claim HOLD | 32,1% |
| 28/11/2026 | H1 PreparedSector stage + LivePublishBridge | DAG-02/CPU-02 25→50%; H1 27,5→32,5%; writesWorldStorage=false | 33,2% |
| 28/11/2026 | Integração H1 84814e39 | Merge cloud-safe; tip-final único no HEAD após fila; H5 claim HOLD | 33,2% |
| 28/11/2026 | H4 m75 bar ACEITA + cloud G01–G04 | Project accepted §5; M75CloudChecklist gtest; sem claim 75%; Desktop pending | 33,2% |
| 28/11/2026 | Integração H4 m75 cloud c471bac5 | Merge gtest G01–G04; seventy_five_pct_claim=false; tip-final acumula; H5 HOLD | 33,2% |
| 28/11/2026 | H2 m75 sombra tip | FakeStorage/deps/lifecycle + WorldGenerationH2M75Test; barra ACEITA; **sem claim 75%** | 33,2% |
| 28/11/2026 | Integração H2 m75 192fdac4 | Merge cloud-safe; tip-final HOLD 461813; H5 HOLD | 33,2% |
| 28/11/2026 | H4 m75 Desktop §6 runbook | Docs-only headless manifest; sem claim 75%; tip-final n/a docs | 33,2% |
| 28/11/2026 | Integração H4 docs d01b12d0 | Batch pós-H2 192fdac4; H5 HOLD; tip-final HOLD 461813 | 33,2% |
| 28/11/2026 | H0 VAL-01 multipass/applyOrigin | PassHarness windows + route-shadow admissions; sem claim 50%; H0 25% | 33,2% |
| 28/11/2026 | Integração H0 41634615 | Merge cloud-safe; tip-final HOLD 461813; H5 HOLD | 33,2% |
| 28/11/2026 | R1 m75 gtest gaps | FakeInterest/payload/dual-mode/FakeJournal + WorldRegionM75Test; **sem claim 75%**; R1 50% | 33,2% |
| 28/11/2026 | Integração R1 m75 411ec5be | Merge cloud-safe; tip-final HOLD 461813; H5 HOLD | 33,2% |
| 28/11/2026 | H2 m75 §6 T2-T4 | Residuals FakeStorage/gtest; **sem claim 75%**; H2 permanece 50% | 33,2% |
| 28/11/2026 | Integração H2 bfe341ed | Merge cloud-safe; tip-final HOLD 461813; H5 HOLD | 33,2% |
| 28/11/2026 | H1 residual 47,5% sombra | DAG-05/MD-01/CPU-03/WT-01/WT-02/CPU-05 25→50%; H1 32,5→47,5%; **sem claim 50% global** | 36,2% |
| 28/11/2026 | Integração H1 292cd91c | Merge cloud-safe; tip-final HOLD 461813; H5 HOLD | 36,2% |
| 28/11/2026 | R2 ops local-shadow 50% | REG-03/04/05 25→50%; R2 25→50%; OpsLocalShadow; **sem claim 75%** | 37,8% |
| 28/11/2026 | Integração R2 570921ad | Merge cloud-safe (INT LocalShadow retained); tip-final HOLD 461813; H5 HOLD | 37,8% |
| 28/11/2026 | H0 MOD-01 call sites OT-34 | Json/custom-terrain EffectCallSite; sem claim 50%; H0 permanece 25% | 37,8% |
| 28/11/2026 | Integração H0 6cead70c | Merge cloud-safe; tip-final após 461813 SUCCESS; H5 HOLD | 37,8% |
| 28/11/2026 | H2 m75 §6 R04/R05 filter | gtest filter self-contained; **sem claim 75%**; H2 permanece 50% | 37,8% |
| 28/11/2026 | Integração H2 3f277538 | Merge cloud-safe; tip-final 461826 HOLD; H5 HOLD | 37,8% |
| 28/11/2026 | H1 CPU-01 50% private context | CPU-01 25→50%; H1 47,5→50% rubrica; **sem claim adoção** | 38,3% |
| 28/11/2026 | Integração H1 65149238 | Merge cloud-safe; tip-final 461826 HOLD/acumula; H5 HOLD | 38,3% |
| 28/11/2026 | R2 m75 gtest gaps | OpsM75 + FakeJournal/gtest; barra ACEITA; **sem claim 75%**; R2 50% | 38,3% |
| 28/11/2026 | Integração R2 m75 b3c8c3eb | Merge cloud-safe; tip-final 461826 HOLD/acumula → Build no HEAD final; H5 HOLD | 38,3% |
| 28/11/2026 | H3 PublicationLiveShadow 50% | CPU-04…IO-05 25→50%; H3 25→50%; writesWorldStorage=false; **sem claim 75%** | 43,4% |
| 28/11/2026 | Integração H3 fe6ac1e9 | Merge cloud-safe + governor CI fix; tip-final 461826 HOLD→Build no HEAD final; H5 HOLD | 43,4% |
| 28/11/2026 | H0 VAL-02 planeta NoAssets | Comparador 4×4 NoAssets; VAL-02 permanece **25%**; **sem claim 50%** | 43,4% |
| 28/11/2026 | Integração VAL-02 182a1801 | Merge cloud-safe após H3; tip-final 461826 HOLD→Build no HEAD final; H5 HOLD | 43,4% |
| 28/11/2026 | H3 m75 gtest gaps | WorldGenerationH3M75Test T1/T3/T4/C04/W04/MD-B/IO-A..C; barra m75 ACEITA Project; **claim75=false**; H3 permanece 50% | 43,4% |
| 28/11/2026 | Integração H3 m75 028d5d99 | Merge cloud-safe PR#16; tip-final 461826 FAILURE→fix+1 Build no HEAD; H5 HOLD | 43,4% |
| 28/11/2026 | H1 m75 shadow gtest | WorldGenerationH1M75ShadowTest + proposta; barra ACEITA; **claim75=false**; H1 permanece 50% | 43,4% |
| 28/11/2026 | Integração H1 m75 bd084dad | Merge cloud-safe após H3 m75 #16; tip-final 461838 HOLD→Build no HEAD final; H5 HOLD | 43,4% |
| 28/11/2026 | H3 m75 MD-D/IO-D/E | Stale pass + partial checkpoint reject + unload keepAlive/handoff; barra ACEITA; **claim75=false**; H3 50% | 43,4% |
| 28/11/2026 | Integração H3 residual b38eae7f | Merge PR#17 após H1; tip-final 461838 HOLD→1 Build @HEAD final; H5 HOLD | 43,4% |
| 28/11/2026 | H0 VAL-02 shadow+mods | mods fingerprint + overlay route-shadow; VAL-02 permanece **25%**; **sem claim 50%** | 43,4% |
| 28/11/2026 | Integração VAL-02 19549be3 | Merge PR#18 após H1/H3 residual; tip-final 461838 HOLD→1 Build @HEAD final; H5 HOLD | 43,4% |
| 28/11/2026 | H1 m75 gaps latest | WorldGenerationH1M75ShadowTest IDs restantes; barra ACEITA; **claim75=false**; H1 50% | 43,4% |
| 28/11/2026 | Integração H1 50b281eb | Merge após VAL-02 #18; tip-final 461838 HOLD→1 Build @HEAD final; H5 HOLD | 43,4% |
| 28/11/2026 | H0 VAL-02 streaming A/B | Comparator NoAssets scenario/transcript/shadow; VAL-02 **25%**; **sem claim 50%** | 43,4% |
| 28/11/2026 | Integração VAL-02 5bd93be2 | Merge PR#19 + ADD_TEST fix in HEAD; tip-final 461838 HOLD→1 Build; H5 HOLD | 43,4% |
| 28/11/2026 | H5 GPU-05 50% claimed | SelectionQuery consume + calibrated gain; Project/user **liberado**; claim75=false | 43,9% |
| 28/11/2026 | H5 m75 cloud gaps | G05 gtests cloud-first; barra ACEITA; **sem claim 75%** | 43,9% |
| 28/11/2026 | Integração H5 3dd58619 | Merge pós-liberação; tip-final 461859 HOLD→1 Build @HEAD final se material | 43,9% |
| 28/11/2026 | H5 GPU-05 fifty-pct claim docs | Checklist auto-liberation report `edb31b64`; GPU-05 permanece **50%**; claim75=false | 43,9% |
| 28/11/2026 | Integração H5 edb31b64 | Merge docs stack pós `3dd58619`; tip-final 461859 HOLD→1 Build @HEAD; sem hold-h5 | 43,9% |
| 28/11/2026 | R2 CLAIM 75% | REG-03/04/05 50→75%; R2 50→75%; checklist §7; sem live network | 45,4% |
| 28/11/2026 | Integração R2 72fdbbab | Merge PR#20 lote INT; tip-final 461859 HOLD→1 Build @HEAD; hold-h5 removed | 45,4% |
| 28/11/2026 | H3 CLAIM 75% | CPU-04…IO-05 50→75%; H3 50→75%; filtro PASS `46187494992` @`e191d7e4`; auto | 50,5% |
| 28/11/2026 | Integração H3 528785b6 | Docs claim lote INT; tip-final 461885 intacto; **sem Build** (só docs) | 50,5% |
| 28/11/2026 | H4 M75 AUTO-CLAIM 75% | §6 cloud+Desktop @09dbcfe3/461885; GPU-01…04 50→75%; H4 8/16→12/16 | 52,6% |
| 28/11/2026 | H2 AUTO-CLAIM 75% | H2M75 NoAssets PASS; RAM-02…IO-01 50→75%; H2 12/24→18/24 | 55,6% |
| 28/11/2026 | H1 AUTO-CLAIM 75% | H1M75Shadow NoAssets PASS; 10 contratos 50→75%; H1 20/40→30/40 | 60,7% |
| 28/11/2026 | R1 AUTO-CLAIM 75% | WorldRegionM75 PASS; REG-01/02/WT-05 50→75%; R1 6/12→9/12 | 62,2% |
| 28/11/2026 | Integração claims H4+H2+H1+R1 | Docs-only lote INT (`e6a5992b`/`2eaf6047`/`e34469be`/`4a61dce7`); **sem Build** | 62,2% |
| 28/11/2026 | H5 GPU-05 CLAIM 75% | Desktop G05-F/G/T3/T5 PASS @09dbcfe3; GPU-05 50→75%; H5 8/28→9/28 | 62,8% |
| 28/11/2026 | Integração H5 a63726f1 | Docs claim lote INT; **sem Build** | 62,8% |
| 28/11/2026 | H0 CLAIM 50% | VAL-01/02 25→50%; T3 wall-clock deferred; docs `724c038b` | 63,8% |
| 28/11/2026 | H4 CLAIM 100% | GPU-01…04 75→100%; m100 cloud checklist `7fb1a55c` | 65,8% |
| 28/11/2026 | H5 CLAIM 100% | GPU-05 75→100%; VAL-05 selection adopt `46db51bb` | 66,3% |
| 28/11/2026 | R2 CLAIM 100% | REG-03/04/05 75→100%; FakePeer OpsM100 `05a6d83b`/`264ef719` | 67,9% |
| 28/11/2026 | Integração lote m100 | H1–H5/R1/R2 material + H0 docs; tip-final 1× no HEAD | 67,9% |
| 28/11/2026 | H3 CLAIM 100% | CPU-04…IO-05 75→100%; H3M100Test PASS `46194203073` @`ebda0002` | 73,0% |
| 28/11/2026 | Integração H3 6fbd8fe3 | Docs claim PR#30; tip-final `46194873647` intacto; **sem Build** | 73,0% |
| 28/11/2026 | H1 CLAIM 100% | 10 contratos 75→100%; H1M100Shadow PASS `46194862756` | 78,1% |
| 28/11/2026 | H2 CLAIM 100% | RAM-02…IO-01 75→100%; H2M100 PASS `46194862756` | 81,1% |
| 28/11/2026 | Integração H1/H2+R1/H4 fix | Docs `ed85473b`/`50fd2de8` + material `bacfb9d3`/`b5714cc3`; tip-final 1× | 81,1% |
| 28/11/2026 | Tip-final 461962 FAIL R01B | M75/T3/W05F/H4 PASS; R01B Absent vs Stopped | 81,1% |
| 28/11/2026 | H0 DAG/RAM/MOD 50% | `3176edd4` NoAssets; claim75=false | 83,2% |
| 28/11/2026 | Integração R01B+H0 lote | `b6b9cdca`+`cce30472`+`3176edd4`; tip-final 1× | 83,2% |
| 28/11/2026 | H0 CLAIM 75% | Desktop T1–T3 PASS; 6 contratos 50→75%; docs-only; tip-final intacto | 86,2% |
| 28/11/2026 | H0 CLAIM 100% | tip `3fd1d064` adoção m100; 6 contratos 75→100%; docs-only; tip-final intacto | 89,3% |
| 28/11/2026 | tip-final SUCCESS + R1 CLAIM100 | `46197314205` @`b02c191a`; WorldRegionM100 Passed; REG/WT 75→100%; docs-only | 90,8% |
| 28/11/2026 | H5 VAL/MOD m50 | tip `be3521c0`; 6 contratos 25→50%; H5 16/28; tip-final 1× | 93,9% |
| 28/11/2026 | H5 VAL/MOD m75 | tip `ddac6c68`; 6 contratos 50→75%; H5 22/28; tip-final m50 intacto | 96,9% |
| 28/11/2026 | H5 VAL/MOD m100 | tip `0aa45b03`; 6 contratos 75→100%; H5 28/28; programa 196/196; tip-final m50 intacto | 100% |
| 28/11/2026 | R1-BRIDGE BR-01 m25 | FakeStorage↔SectorLoadLevel shadow NoAssets; tip fresco da INT; **sem** reopen painel 196 | 100% |
| 29/11/2026 | R1-BRIDGE BR-02 m25 | Interest batch→noteInterest/releaseInterest harness; H1 DemandBatch read-only; base INT `2c934623` | 100% |
| 29/11/2026 | R1-BRIDGE BR-03 m25 | captureRegionalSnapshots shadow + versioned owner consume; base INT `490ba9e3` | 100% |
| 29/11/2026 | H5 VAL←STR bridge m25 | NoAssets STR A/B + cite Desktop STR-E/F; fora-painel; **sem** reopen 196 | 100% |
| 29/11/2026 | H5 VAL-LIVE bridge m25 | NoAssets live pump + cite L01-A/B; Tracy não fecha claim; **sem** reopen 196 | 100% |
| 29/11/2026 | H5 TD-01 L5 Tracy zones cite | Zonas diag + cite NoAssets; Tracy normal OUT; **sem** reopen 196 | 100% |
| 29/11/2026 | H5 TD-02 diag cite↔DeliveryMetrics | Bridge NoAssets session cite↔L01; TD-05 HOLD; **sem** reopen 196 | 100% |
| 29/11/2026 | H5 TD-03 Linux Tracy diag CI | Preset/workflow Linux STAR_ENABLE_TRACY=ON; Normal OFF; **sem** reopen 196 | 100% |
| 29/11/2026 | H5 TD-04 tracy-csvexport cite B | NoAssets pin b8c2e25 + Z1–Z5 filters; sem binário/TD-05; **sem** reopen 196 | 100% |
| 29/11/2026 | H4 GPU live m25 CLAIM | tip `998c8f5b` Desktop GL-C/F PASS + tip-final `8d12292d`; fora-painel; **sem** reopen 196 | 100% |
| 29/11/2026 | R1-BRIDGE glue installedSectors | SnapshotShadow frame via FakeStorage::installedSectors; sem dual index | 100% |
| 29/11/2026 | R1-BRIDGE P3 interest→LoadShadow | Harness auto-promote/demote SectorLoadLevel on note/release | 100% |
| 29/11/2026 | H4 L7-D tip Equal→install | `installLiveAfterShadowEqual` + gtest; A/B/C ACEITA; tip absorb→Desktop; % inalterado | 100% |
| 29/11/2026 | R1-BRIDGE BR-05-H m25 | FakeWST tick shadow (interest→load→snapshot→consume); sem .world/WST/MP vivo; base `2059decd` | 100% |
| 23/12/2026 | INT `@7e0cc0ed` / PR #349 | Janela lógica absorvida. Runtime atrás de `logicalWindowPreview`, desligado por padrão. Painéis passam a citar a ponta atual. Percentual inalterado; fora do denominador 196 | 100% |
| 28/12/2026 | Templates emprestados na janela lógica | Conjunto por mundo, até 8 + 1, no lugar de uma cópia por sector thread. Reduz parte da memória; cerca de 14 GiB do teste em jogo continuam sem dono. [Relatório](../sector-runtime-logical-template-pool-2026-12-28.md). Percentual inalterado; fora do denominador 196 | 100% |
| 01/01/2027 | Teto em voo e prioridade do setor perto | Etapas 2 e 3 da adequação C2ME, a partir da INT `0c9f08ef`. Pool, leases e threads de região contados em separado. O setor sob o jogador e à frente do movimento passa à frente da borda. [Relatório](../sector-runtime-c2me-teto-prioridade-2027-01-01.md). Percentual inalterado; fora do denominador 196 | 100% |

Compatibilidade com mods/saves/multiplayer e fallback CPU são gates essenciais.
Externalização de NPCs permanece suspensa; Linux Clang continua adiado.
Oceanos/clima e demais itens históricos permanecem no backlog geral e não
entram silenciosamente no denominador dos 49 contratos deste programa.

Conferência da criação original (`1c6fa74c`): 49 IDs únicos correspondentes aos contratos dos
módulos/roadmap, ordem 1–49 sem lacunas, oito totais de fase e fórmulas
recalculados; 355 links locais em 27 documentos sem destino ausente e todos
os 14 documentos da coleção alcançáveis pelo índice. `git diff --check`
aprovado. Nenhuma mudança em `source/` ou workflows; sem build, reexecução de
testes de runtime ou disparo de Actions naquela entrega documental original.
