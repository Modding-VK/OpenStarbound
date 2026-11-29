# R2 / BR-05 V3 — FakePeer FakeHost m25

Data: 29/11/2026 UTC. Branch `cursor/r2-br05-v3-fakepeer-0a11`

Cloud-safe FakeHost V3 no harness BR-05 vivo. Desktop vivo / sockets **OUT**.

## Critérios (C1–C4)

| ID | Critério |
| --- | --- |
| C1 | `WorldRegionFakePeerMpHost` + `V3Driver`: config-sync e/ou cross-op A→B |
| C2 | `exposesOsSockets=false`; `OpensMultiplayer=false`; DenseUint32 off |
| C3 | Partition dropa; heal não inventa held |
| C4 | gtest `WorldRegionBr05VivoTest.V3_*` NoAssets |

Filtro: `WorldRegionBr05VivoTest.*`  
Flags: `V3MultiplayerOut=false`, `V3FakePeerHarness=true`
