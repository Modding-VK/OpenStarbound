# R1-BRIDGE P3 glue — noteInterest → LoadShadow auto-promote

Data: 29/11/2026 UTC. Branch `cursor/r1-bridge-interest-loadshadow-b4a3`.
Base INT: `6e3ecddc`.

## Entrega

`WorldRegionInterestStreamingHarness` aceita `WorldRegionStorageLoadShadow*`:
após `noteInterest` **Noted**, promove Tiles/Entities; após release
MemberRemoved/Drain/Retired, demote → None. Sem LoadShadow = no-op (métrica
`loadPromoteSkipped`).

gtest: BR02G / BR02H. Filtro `WorldRegionInterestStreamingHarnessTest.*`

## Fora

- FakeWST / BR-05 Desktop (proposta store, sem tip)
- DenseUint32 / mailbox P1
