# Tabela de setores sob a trava viva

**Data:** 28/12/2026. **Branch:** `cursor/sector-table-live-lock-ebca`, sobre a integração `74e764f2`.

[Janela lógica](sector-runtime/janela-logica-filas-thread.md) · [Crash ao desconectar](runtime-crash-remove-client-2026-12-28.md) · [Checklist](regional-runtime-execution-checklist.md)

## Objetivo

Com `logicalWindowPreview` ligado, as threads de região inserem setores em `m_sectorMetadata` com a trava viva na mão. Dois sítios consultavam a mesma tabela sem a trava. Se a tabela crescer nesse instante, a consulta lê memória já libertada.

Só acontece com o preview ligado. Com ele desligado, uma única thread usa a tabela.

## Causa

| Sítio | Acesso sem trava | Quem escreve ao mesmo tempo |
| --- | --- | --- |
| `WorldStorage::advanceLogicalPhysicalSector` | `sectorActive` de um setor já completo, depois de soltar a trava | Outra thread de região, em `loadSectorToLevel` |
| `WorldStorage::activateSector` | `setSectorTimeToLive` depois da espera, quando quem chama não segurava a trava: criação do mundo e `addClient` | `loadSectorToLevel` e `renewLogicalPhysicalSector` |

O primeiro caso repete-se em cada volta de cada thread de região, para todos os setores já completos.

## Correção

- A resposta para um setor completo sai de dentro do bloco que já tinha a trava.
- O prazo do setor é renovado na mesma secção com trava que confirma que ele está ativo.
- `m_logicalWindowPreview` passa a ser atómica. Quem chama lê-a antes de decidir se toma a trava.

O valor devolvido por `advanceLogicalPhysicalSector` não muda, e o runtime ignora-o. Saves, rede, mods e o caminho com o preview desligado ficam iguais.

### Ordem das travas

A correção não toma nenhuma trava nova nem a toma mais cedo. As duas consultas entram em blocos que já seguravam a trava viva, e `sectorActive` e `setSectorTimeToLive` não tomam nenhuma. A ordem continua a ser `WorldServerThread::m_mutex`, trava viva, `m_queueMutex`. O #366 já está na base desta branch, por isso os testes correm com as duas mudanças juntas.

### Outros acessos à tabela

Foram lidos todos os acessos a `m_sectorMetadata`.

- As restantes funções da janela lógica já tomam a trava.
- `sectorActive`, `sectorLoadLevel`, `sectorGenerationLevel`, `sync`, `readChunks` e semelhantes não a tomam: contam com quem as chama.
- `WorldServerThread::executeAction`, `findPlayerStart`, `findPlayerSpaceStart`, `setCentralStructure` e `initLua` ainda as podem chamar sem a trava. É um defeito diferente, na entrada do mundo, e fica para o PR seguinte.

## Evidência

O teste `logical_window_sector_table_tests` cria um `WorldServer` real com o preview ligado e gera regiões afastadas a partir de uma thread sem trava. Usa só ficheiros próprios, sem os assets do jogo. Sem ThreadSanitizer, só verifica que todas as regiões acabam.

Compilação com `-fsanitize=thread` em `CMAKE_CXX_FLAGS` e `CMAKE_C_FLAGS`, `-O1`. O binário tem 34 símbolos `__tsan_`. `TSAN_OPTIONS="exitcode=66 second_deadlock_stack=1"`.

| Base e código | Corridas | Avisos por corrida | Código de saída |
| --- | --- | --- | --- |
| Integração `679ab4de`, sem a correção (limite de 10 s) | 5 | 1 a 4 | 1, por excesso de tempo |
| Integração `9cee5bb0`, sem a correção | 5 | 2 a 5 | 66 |
| Integração `9cee5bb0`, com a correção | 10 | 0 | 0 |
| O mesmo, nos 10 testes de ligar e desligar o preview (#366) | 10 | 0 | 0 |

Na primeira linha o teste percorria mais regiões e o limite era curto para um
binário com ThreadSanitizer: com 100 s acabou em 38 s, com 4 avisos e código 66.
O teste foi encurtado e o limite subiu para 60 s.

Sem a correção, os 16 avisos sobre `9cee5bb0` dividem-se assim:

| Par | Avisos |
| --- | --- |
| `loadSectorToLevel` escreve, `advanceLogicalPhysicalSector` lê um setor completo | 11 |
| `renewLogicalPhysicalSector` e `activateSector` escrevem o prazo | 4 |
| `loadSectorToLevel` escreve, `activateSector` consulta o setor | 1 |

Depois destas corridas a branch passou para a integração `74e764f2`, que só muda
ficheiros de CI. O resultado da suite `NoAssets` está na descrição do PR.

## Limites

- A corrida não foi ligada a nenhum crash observado em jogo.
- O teste não usa scripts, clientes nem os assets do jogo.
- O ThreadSanitizer só vê os caminhos que o teste percorre.

## Próximos passos

1. Revisão independente deste PR.
2. PR da entrada do mundo, com os acessos listados acima.
3. PR da terraformação com o preview ligado.
