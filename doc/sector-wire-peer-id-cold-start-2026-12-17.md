# WirePeer id cold-start · ORDER-B · 17/12/2026

**Branch:** `cursor/wire-peer-id-cold-start-cbac`  
**Base INT:** `cursor/integration-sector-runtime-7342` @ `fd003cb4` (#337)  
**Âmbito:** `object.getInputNodeIds` / `getOutputNodeIds` no tick sector-owned.

## Problema

Com o contexto WirePeer activo, um tile que **nunca** entrou no prior Fase A lia uma tabela vazia. As ligações locais (`atTile`) continuavam no objecto. O primeiro `update` depois do runtime setorial (e qualquer objecto ainda não publicado) perdia os ids — a mesma classe de falha que o cold-start de `getInputNodeLevel` (#334).

## Alteração

`selectPeerIdRead`: prior publicado do lado (input ou output) ganha, inclusive lista vazia. Tile ausente desse lado volta ao `atTile` legado. Modo off inalterado.

## Fora deste PR

- ORDER-A SectorCall: activar o binder tira o retorno síncrono de `callScriptedEntity`.
- ORDER-C Container: take/add precisa do saco de volta; continua na world thread.

## Evidência

`SectorWireBindingTest.W2cColdStartMissingTileUsesLocal`, `W2dPublishedTileWinsEvenWhenEmpty`.
