# R1-BRIDGE glue — SnapshotShadow ↔ FakeStorage::installedSectors

Data: 29/11/2026 UTC. Branch `cursor/r1-bridge-snapshot-sectors-b4a3`.

Base INT HEAD: `9c05fb45` (fetch). Um eixo polish glue residual cloud-safe.
Sem tip spam nos outros eixos (mailbox / interest→LoadShadow).

## Entrega

| Mudança | Detalhe |
| --- | --- |
| `captureRegionalSnapshots` | Enumera via `FakeStorage::installedSectors()` (API R2 m50) |
| Dual index | Removido `m_installedIndex`; `noteInstalled*` viram no-op/compat |
| gtest | BR03C atualizado; **BR03G** discovery sem note index |

Filtro: `WorldRegionRegionalSnapshotShadowTest.*`

## Fora deste tip

- snapshot → LocalShadow mailbox
- interest → auto-promote LoadShadow
- BR-05 Desktop

## Ready-for-integration

Tip SHA após push; absorb cirúrgico.
