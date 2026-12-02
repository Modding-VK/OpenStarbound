# R2 / BR-05 V3 — probe FakePeer wiring m25

Data: 29/11/2026 UTC. Branch `cursor/r2-br05-v3-probe-0a11`

Probe deixa de imprimir `V3=OUT` fixo; chama `FakePeerMpHost` + `V3Driver`.
Sockets / Desktop vivo / Steam **OUT**. DenseUint32 off.

## Critérios

| ID | Critério |
| --- | --- |
| C1 | Probe/`probePass` + `defaultProbeRequest` (config+cross+partition) |
| C2 | `exposesOsSockets=false` |
| C3 | Relatório `V3=PASS/FAIL` |
| C4 | gtest `V3_ProbeContract_NoHardcodedOut` |

Filtro: `WorldRegionBr05VivoTest.V3_*`
