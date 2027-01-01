# Envio por cliente e descarga do setor não pedido

Etapas 6 e 7 do plano de adequação C2ME, sobre `cursor/integration-sector-runtime-7342` em `0c9f08ef`.

## Envio

`WorldServer::queueUpdatePackets` envia no máximo `sectorSendBudgetPerClient` setores prontos por cliente e por actualização. O valor por omissão é 4, os setores físicos de uma região lógica 2×2. Um valor configurado vale de 1 a 64. O multiplicador 200 do C2ME não entra.

Um setor ainda incompleto fica pendente e não bloqueia o envio dos setores prontos seguintes. O pacote de tiles de um setor é montado uma vez por actualização e reutilizado pelos clientes que ainda têm orçamento.

## Descarga

Até à primeira chamada de `noteSectorRequests`, a vida do setor publicado mantém o comportamento anterior. Depois disso, o servidor marca os setores monitorizados pelo cliente e, com o preview desligado, a margem activa. A margem de prefetch não conta como pedido.

Um setor publicado só para adiantar a geração pode chegar a `Complete` para o vizinho pedido terminar o terraform. Quando nenhum vizinho publicado ainda precisa dele, desce a tiles: deixa de estar activo e as entidades saem. Uma entidade que pede para o setor ficar mantém-no.

Com o preview desligado, um setor de prefetch que já não está na fila e ninguém pediu sai da memória no tick seguinte, sem esperar o tempo de vida normal do setor. A compressão dessa gravação continua no fio que descarrega; a etapa 5 não foi alterada.

O setor fora da janela publicada continua a ser gravado e retirado pelo tempo de vida já existente.

## Testes

- `core_tests --gtest_filter=SectorSendBudget.*`
- `logical_window_preview_toggle_tests`
