# H3 Linux Clang CI m25 — CLAIM residual §2

Data: 29/11/2026 UTC. Tip docs-only `cursor/h3-clang-ci-m25-claim-6f4b`.
**clang_ci_m25=true** (critérios C1–C6 verdes). Não reabre MOD-04 / painel 196;
`LinuxClangDeferred` permanece Deferred.

[Tip material](sector-runtime-h3-linux-clang-ci-m25-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Checklist C1–C6

| ID | Status | Evidência |
| --- | --- | --- |
| C1 | ☑ | `testPreset` `linux-release-clang` (+ arm) · tip `bf5740e9` / absorb `9aaed5ec` |
| C2 | ☑ | `.github/workflows/ci-linux-clang.yml` · `workflow_dispatch` only |
| C3 | ☑ | presets clang + `STAR_USE_JEMALLOC=OFF` no job |
| C4 | ☑ | `build.yml` clang x64/ARM → `testPreset` clang |
| C5 | ☑ | `WorldGenerationClangCiM25Wiring` + gtest · PlatformMatrix intacta |
| C6 | ☑ | Run [`46207046143`](https://github.com/Modding-VK/OpenStarbound/actions/runs/46207046143) SUCCESS @`76749573` |

Default-branch register (dispatch API): PR [#44](https://github.com/Modding-VK/OpenStarbound/pull/44) → `main` `dc77e9a1`.

## Fora deste claim

Push gate · flip PlatformMatrix Supported · tip-final Build · ARM NoAssets
obrigatório · mouse · DenseUint32 · reabrir MOD-04 %.

## ClaimRecord

```
ClaimClangCiM25 {
  modelVersion: 1,
  tipMaterial: bf5740e9,
  intAbsorb: 9aaed5ec,
  workflowMain: dc77e9a1,
  c6Run: 46207046143,
  c6Sha: 76749573,
  pushGate: false,
  flipsPlatformMatrix: false,
  denseUint32: false,
  decision: ClaimedResidualClangCiM25
}
```
