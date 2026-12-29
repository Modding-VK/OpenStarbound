# Disco cheio prendia o servidor em Linux e macOS

Data: 28/12/2026. Branch `cursor/unix-file-io-errors-7342`, sobre a integração
`a93ed84d`. O achado é da revisão do #370, é anterior a ele e não depende dele.

## Problema

`File::pread` e `File::pwrite`, em `StarFile_unix.cpp`, devolviam o resultado do
sistema sem o verificar. Um erro é `-1`, que convertido para `size_t` parece um
tamanho enorme.

`IODevice::readFullAbsolute` e `writeFullAbsolute` repetem até completar o
pedido. Com esse valor, a posição e os dados recuavam um byte, o tamanho crescia
um byte e o ciclo recomeçava. Com o disco cheio, `BTreeDatabase::commit` nunca
terminava, e a thread do mundo ficava presa com a trava.

Se o disco recuperasse a meio, a escrita seguinte começava antes do bloco e com
memória anterior ao buffer. Este ponto foi visto só na leitura do código.

## Correção

- Erro do sistema: `IOException` com o motivo, como já faziam `File::fread` e
  `File::fwrite`, e como já faz a versão de Windows.
- `EINTR`: a chamada é repetida, porque nada foi lido ou escrito.

Sem mudança de formato, protocolo, API Lua ou configuração.

## Quem usa estas funções

Nenhum chamador contava com o `-1`.

| Uso | Com erro, antes | Com erro, agora |
| --- | --- | --- |
| `BTreeDatabase`: mundos e base celeste | Ciclo sem fim | Exceção |
| `PackedAssetSource`: ficheiros `.pak` | Ciclo sem fim | Exceção |
| `Image::isPng` | Lia zeros e respondia "não é PNG" | Exceção |

Zero bytes não prende: `readFullAbsolute` e `writeFullAbsolute` já lançavam
exceção com `0`. As leituras e escritas sequenciais também não: `fread` e
`fwrite` verificam o erro, e `readFull` e `writeFull` fazem uma só tentativa.

## O que ainda pode acontecer

- **Gravação final num destrutor.** `~WorldStorage` e `~BTreeDatabase` gravam ao
  fechar. Se o disco encher depois do último `sync` bom e o mundo for destruído
  antes do seguinte, a exceção sai do destrutor e termina o processo. Antes, o
  processo ficava preso no mesmo ponto. Se o `sync` periódico falhar primeiro, a
  base já está fechada e o mundo termina normalmente.
- Um erro que o sistema só comunique ao sincronizar era ignorado. Está corrigido
  em separado: `unix-file-sync-errors-2026-12-28.md`.

## Validação

- `core_tests`, 203 testes, com dois novos em `file_test.cpp`. Correm só em Unix
  e não precisam de assets, de partição nem de permissões especiais.
  - Escrita num ficheiro aberto só para leitura, e o inverso.
  - Limite de tamanho de ficheiro (`RLIMIT_FSIZE`), que falha como um disco
    cheio: a primeira escrita fica curta e a seguinte dá erro. Depois de retirar
    o limite, a escrita completa funciona.
- Sem a correção, os dois falham em menos de um segundo, sem prender.
- 200 repetições dos testes de ficheiro sem falha.
- Só localmente:
  - `EINTR` injetado em duas de cada três chamadas: 520 840 interrupções nos
    testes de ficheiro e de `BTreeDatabase`, sem falha. Sem a repetição, falham.
  - `WorldStorage` real de 169 entradas numa partição de 400 KB: antes não
    terminava em 8 segundos; agora `sync` falha com "No space left on device".

Compilado em Linux com gcc. Não foi compilado nem corrido em macOS. O jogo não
foi aberto.

## Próximo passo

Revisão independente. Depois, decidir como tratar uma falha na gravação final
dentro dos destrutores.
