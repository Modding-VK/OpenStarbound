# Erros de sincronização ignorados em Linux e macOS

Data: 28/12/2026. Branch `cursor/unix-fsync-errors-7342`, sobre o #371
(`52e14d9c`).

## Problema

`File::fsync`, em `StarFile_unix.cpp`, ignorava o resultado do sistema. Um disco
pode aceitar as escritas e só comunicar o erro ao sincronizar. Nesse caso,
`BTreeDatabase` dava o commit por concluído e escolhia a raiz nova sem garantia
de que os blocos estavam no disco. O #375 depende desta garantia para manter o
mundo legível depois de uma queda de energia.

## Correção

| Resultado | Antes | Agora |
| --- | --- | --- |
| Erro real: `EIO`, `ENOSPC`, `EDQUOT`, `EROFS` e outros | Ignorado | `IOException`, como já faz a versão de Windows |
| `EINTR` | Ignorado, sem sincronizar | Repete a chamada |
| `EINVAL`, `ENOTSUP`, `EOPNOTSUPP` | Ignorado | Ignorado: o destino não suporta sincronização |

Só `EINTR` é repetido. Depois de outro erro, o Linux pode marcar os dados como
gravados, e uma segunda chamada daria sucesso sem eles estarem no disco. Quem
repete o commit reescreve os blocos.

`EROFS` é um erro de propósito: um sistema de ficheiros que passou a só leitura
depois de uma falha do disco pode devolvê-lo.

Sem mudança de formato, protocolo, API Lua ou configuração.

## Quem passa a ver o erro

Em Unix, `File::sync` só é chamado por `BTreeDatabase` e, no #372, pela cópia de
uma nave ilegível, que já trata a exceção.

| Uso de `BTreeDatabase` | Com erro ao sincronizar |
| --- | --- |
| `WorldStorage`: `sync`, `tick`, `unloadAll` e outros | Já tratado: o mundo para com erro |
| `CelestialMasterDatabase::cleanupAndCommit` | Já tratado no ciclo do servidor, que tenta outra vez |
| `btree_repacker` | Já tratado: mostra o erro e termina com código 1 |
| Cliente a gravar a nave ou um mundo personalizado | Commit no destrutor: **termina o processo** sem o #377 |
| `CelestialMasterDatabase` ao fechar | Commit no destrutor: **termina o processo** sem o #377 |
| `~WorldStorage` e construtores | Termina o processo sem o #374 |

Por isso, **este PR só deve entrar depois do #374 e do #377**. Com os dois,
nenhum destes casos termina o processo.

## Limites

- Em macOS, `fsync` não obriga o disco a esvaziar a própria cache. Isso exige
  `F_FULLFSYNC`, que é mais lento e não é usado aqui.
- `File::overwriteFileWithRename` não sincroniza em Unix, nem o ficheiro nem a
  pasta. Os ficheiros de jogador não têm garantia numa queda de energia.

## Validação

- `core_tests`: 207 testes passam, quatro novos em `file_test.cpp`. Não precisam
  de assets nem de permissões especiais.
  - Unix: sincronizar um `pipe` não é erro; um descritor inválido é.
  - Só Linux, com `fdatasync` substituído no executável de testes: só `EINTR` é
    repetido, e um commit de `BTreeDatabase` com a sincronização falhada dá
    exceção em vez de sucesso.
- Sem a correção, falham três dos quatro. O do `pipe` protege contra tratar um
  destino sem suporte como erro.
- 100 repetições dos testes de ficheiro e de `BTreeDatabase` sem falha.
- Só localmente, junto com #372, #374, #375, #376 e #377: a sincronização falhou
  em cada ponto da gravação da nave, ao fechar um mundo, ao criar e abrir um
  mundo e ao fechar a base celeste. O processo continuou sempre, e a nave e o
  mundo abriram depois. Sem o #377, a nave e a base celeste terminaram o
  processo.

Compilado em Linux com gcc. Não foi compilado nem corrido em macOS. O jogo não
foi aberto e não houve corte de energia real.
