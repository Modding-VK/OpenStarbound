# H1 m25 — LivePublish journal ↔ FakeStorage typed token bytes

Data: 2026-11-29. Branch `cursor/h1-livepublish-fakestorage-e015`.

## Escopo

Bridge cloud-safe NoAssets: `WorldGenerationLivePublishFakeStorageBridge`
codifica envelope tipado (kind / contentToken / payloadBytes / publishToken /
identity) a partir de intents **AppliedShadow** e faz `put`/`get` em
`WorldGenerationFakeStorage`.

- `writesWorldStorage == false` sempre
- `FakeStorage::WritesWorldStorage == false` / sem SQLite / sem install
- `LiveDeferred` → `RefusedLiveWrite`
- Round-trip + epoch bump miss + dual-sector isolation

## Testes

Filtro: `WorldGenerationLivePublishFakeStorageTest.*` (label NoAssets).

## Fora

live WorldStorage · DenseUint32 · Tracy normal · tip spam docs-only.
