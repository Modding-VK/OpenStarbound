# Terraformação com o preview ligado

**Data:** 28/12/2026. **Branch:** `cursor/terraform-with-preview-4d5a`, sobre a integração `79899e8c`.

[Janela lógica](sector-runtime/janela-logica-filas-thread.md) · [Tabela de setores](sector-table-live-lock-2026-12-28.md) · [Checklist](regional-runtime-execution-checklist.md)

## Objetivo

Com `logicalWindowPreview` ligado, uma zona terraformada nunca ficava pronta. Quem esperava por ela, por exemplo a entrada de um jogador ou o script do terraformador, não voltava.

## Causas

| Defeito | Preview | Efeito |
| --- | --- | --- |
| As threads de região não tratavam o nível `Terraform` | Ligado | A zona nunca fica ativa |
| O template do mundo era lido sem a trava viva enquanto a terraformação o alterava | Ligado | Corrida de dados |
| `WorldTile` não copiava `biomeTransition` nem o inicializava | Ligado e desligado | O setor gravado leva um valor indefinido nesse campo |

O terceiro defeito é herdado. `WorldStorage` grava uma cópia dos tiles do setor, por isso o valor errado chega ao save mesmo sem o preview. Só a terraformação o lê: `reapplyBiome` usa-o para escolher os tiles onde põe plantas e objetos.

## Correção

- Um setor em `Terraform` é terraformado na thread da sua região, com a trava viva. Antes disso, espera que o próprio setor esteja carregado e que os vizinhos tenham as entidades.
- Cada fase de geração usa uma cópia do template tirada com a trava viva. Se o template mudou entretanto, o resultado é descartado e a fase repete-se.
- `addBiomeRegion`, `expandBiomeRegion`, `setLayerEnvironmentBiome`, `setPlanetType` e `setTemplate` mudam o template com a trava viva.
- `WorldTile` copia `biomeTransition` e começa em `false`.

### Ordem das travas

A trava viva vem antes de `m_logicalStageMutex`, como já acontecia. O empréstimo de um template continua a ser pedido sem a trava viva.

### Compatibilidade

- O formato dos saves, a rede e a API Lua não mudam.
- Com o preview desligado, só muda a cópia de `biomeTransition`.
- Um mundo já gravado mantém o valor errado nesse campo até o setor voltar a ser terraformado ou gerado. Não há forma de distinguir um valor errado de um certo, por isso não há migração.

## Evidência

`logical_window_terraform_tests` cria um `WorldServer` real só com ficheiros próprios, sem os assets do jogo. Um dos testes segue `/objects/terraformer/terraformer.lua`: `addBiomeRegion`, quatro vezes `expandBiomeRegion` e, no fim, `setPlanetType` com `setLayerEnvironmentBiome`. Outro compara tiles e objetos com o preview ligado e desligado.

| Código | Resultado |
| --- | --- |
| Integração `79899e8c` (7 testes) | 7 falham: a zona não fica pronta em 60 s |
| Correção sem a espera pelas entidades e pelos vizinhos | Falha o teste de superfície: relva e objetos errados |
| Correção sem a cópia de `biomeTransition` | Falham 3 testes: o que grava e reabre um setor sem o preview e os dois que comparam o preview com o caminho normal |
| Correção completa | 8 passam |

ThreadSanitizer (`-fsanitize=thread -O1 -g1`, `TSAN_OPTIONS="exitcode=66 second_deadlock_stack=1"`):

| Código | Testes | Avisos |
| --- | --- | --- |
| Correção sem as cinco travas do `WorldServer` | 2 de terraformação | 42, e um dos testes não acaba em 60 s |
| Correção completa | 8 de terraformação, 10 de ligar e desligar o preview e 1 da tabela de setores | 0 |

`StoredTilesKeepEveryField` foi acrescentado depois das duas primeiras linhas da primeira tabela e da primeira linha da segunda.

Em Linux, GCC, release: todos os alvos compilam e passam 174 dos 175 testes `NoAssets`. O que falha, `sector_runtime_keep_oracle`, abre o próprio ficheiro fonte por `__FILE__`, que nesta máquina ficou relativo por causa do `ccache`. Passa quando corre a partir da pasta de build.

### Dados do jogo

- O bioma sai nulo na fronteira de uma região se `blendSize` for 0. Um levantamento do jogo base e dos 47 mods do utilizador encontrou 101 tipos, todos com 80 ou 30. O teste usa 30. O código não ganhou proteção para o 0.
- No mesmo levantamento, só `terraformer.lua` e `microformer.lua`, do jogo base, chamam estas funções por Lua.

## Limites

- Nada disto foi repetido no jogo, com assets, mods ou clientes.
- A terraformação de um setor corre inteira com a trava viva. A pausa que causa não foi medida.
- Um setor na borda exterior da área publicada espera até os vizinhos serem pedidos.
- Uma exceção na terraformação de um setor é tratada como nas outras fases das threads de região: não chega a quem espera.
- `findPlayerStart`, `addClient`, `executeAction`, `setCentralStructure` e `initLua` ficam para o PR da entrada do mundo.

## Próximos passos

1. Revisão independente.
2. No jogo, com o preview ligado: usar um terraformador até ao fim, sair do planeta e voltar a entrar.
3. Medir a pausa com Tracy nessa sessão.
