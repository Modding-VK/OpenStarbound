# H0 Prefetch → WorldStorage install vivo (harness)

Data: 29/11/2026 UTC. Branch `cursor/h0-prefetch-ws-vivo-013c`.
Fecha `HARNESS_MISS` Prefetch→WS (Integrador). ACEITA PW-A..D.
A2 S2 (2026-11-30): Opção A soft same-pass Complete∧entities.

## Artefato

- `StarWorldGenerationPrefetchWsVivoHarness.hpp` — FakeHost + driver
  PrefetchPlan/Scenario → queue → BaseTiles (cloud gtest); H0-GQ-COMPLETE
  `runToLevel(Complete)` + tokens `HARNESS_OK`/`HARNESS_MISS`; A2 S2 same-pass
  helpers (`samePassOk`, `worldGenerationPrefetchSamePassToken`)
- `StarWorldGenerationPrefetchWsVivoWorldStorageHost.hpp` — Live scratch
  `.world` + `queueSectorPrefetch` / `queueSectorActivation` + ProgressiveFacade
  (Complete metadata; **entities=0** sem WorldServer); M1
  `ScratchOpenMode::{CreateWipe,AdoptKeepFile}` + `sealWorldMetadataForAdopt`
- `StarWorldGenerationPrefetchSamePassGqAdapter.hpp` — A2 S2 Opção A adapter
  (`WorldRegionHeadlessWstHost`) · `openAdopt` → `WorldServer(IODevicePtr)` +
  `GqEntitiesDriver`; OT-173 Adopt seed via `placeDungeon` / eternal ItemDrop
  when pad `generateRegion` leaves `entityIds` empty (facade Complete no-op)
- Probe Desktop: `world_generation_prefetch_ws_vivo_probe`
  - D4 baseline: `--target-complete` (facade entities=0 — **não** S2 PASS)
  - D2 canónico: `--complete-entities` (alias `--same-pass-gq`)
  - S1: `--a2-s1` / `--no-fairness` — **BAN** na barra PASS S2
  - Ban: `--gq-entities` isolado no Prefetch probe (= SPLIT_PASS)
  - stdout S2: `A2-S2: pin=… scratch=… complete=… entities=… wipedMid=… samePass=… dense=0 token=…`
- Catálogo: `prefetch-ws-vivo-install`
- Tip Complete: [H0-GQ-COMPLETE](sector-runtime-h0-gq-complete-2026-11-30.md)

## Aceite cloud

gtest FakeHost: plan install matches seedable; Saved skip; Hot complete skip;
same-pass FakeHost → `ENTITIES_SKIP` / Miss (nunca Ok cloud).
Log: `/opt/cursor/artifacts/h0-prefetch-ws-vivo-2026-11-29.log`
SHA256 `7a5010ace13a43f7ec03066d59f5d84c970e69a9cd43b54ed84fb3b826618b4b`

## Desktop (após BR-05 + H4 M50-D)

Sandbox `storage-prefetch-ws-vivo`; zero mouse; Programs intocado.
S2 Desktop: scratch único · `wipedMid=0` · PASS = D0∧D2∧D5.

## Fora

Tip só-docs · DenseUint32 · Opção B `adoptStorage` sem GO · publish amplo ·
reopen claim_streaming_m25.
