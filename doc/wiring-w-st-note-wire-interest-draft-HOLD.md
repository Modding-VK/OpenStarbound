# DRAFT HOLD — W-st `noteWireInterest` (¬merge até A1 abrir)

**Status:** DRAFT / HOLD  
**Branch:** `cursor/wiring-w-st-note-wire-interest-draft-bbcc`  
**Depends on:** #279 libs (border `WireInterest`) · stack parent after #279 absorb  
**Owner window:** A1 integrador-storage (fan-out W-st)  
**A3 role:** patch pré-escrito; **¬merge** enquanto A1 não abrir a janela.

## Diff previsto (só estes paths)

| Path | Mudança |
| --- | --- |
| `source/game/StarWorldStorage.hpp` | `#include StarSectorWireBorder.hpp` + `noteWireInterest` no fim da API pública TTL |
| `source/game/StarWorldStorage.cpp` | implementação (sem `loadSectorToLevel`, sem criar setor) |

## Algoritmo (etapa 3)

1. Setor ausente de `m_sectorMetadata` → return (não cria).
2. `loadLevel == None` → **não** chama `loadSectorToLevel` (TTL ainda pode ser aplicado se a entrada existe).
3. `ttl = max(atual, min(desired, randomizedSectorTTL()))`.
4. `setSectorTimeToLive(sector, ttl)`.

## Fora deste draft

- ¬WireProcessor (W-wp-3 acumula tickets e chama isto)
- ¬flag runtime flip; default continua off / ninguém chama
- ¬WorldServer / Object
- Contador `wiring.interestDropped` fica no integrador-wiring quando o ticket não tem applier

## Aceite quando A1 abrir

- Diff limitado aos dois arquivos storage (+ este doc se desejado)
- Oracle KEEP off inalterado
- Testes de política já cobertos pelo dublê em `sector_wire_border_test`
