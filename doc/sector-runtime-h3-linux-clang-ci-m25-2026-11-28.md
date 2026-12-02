# H3 — tip m25 Linux Clang CI (opt-in, residual §2)

Data: 28/11/2026 UTC (dispatch 29/11). Branch `cursor/h3-linux-clang-ci-m25-6f4b`.
Proposta ACEITA: store `internal/h3-linux-clang-ci-m25-criteria-proposal-2026-11-28.md`.
Inventário: `internal/h3-linux-clang-ci-residual-inventory-2026-11-28.md`.

## Objetivo

Fechar gaps G1–G3 do residual MOD-04 §2 **sem** tornar Clang gate de push e
**sem** flip `LinuxClangDeferred` → Supported (painel 196/196 intacto).

## Entregas

| ID | Artefato |
| --- | --- |
| C1 | `testPreset` `linux-release-clang` (+ arm) em `source/CMakePresets.json` |
| C2/C3 | `.github/workflows/ci-linux-clang.yml` — **workflow_dispatch only** |
| C4 | `build.yml` clang x64/ARM: `testPreset` clang (corrige quirk GCC) |
| C5 | `StarWorldGenerationClangCiM25Wiring` + `WorldGenerationH3ClangCiM25Test` |

## Fora

Push gate · PlatformMatrix Supported · tip-final Build · ARM NoAssets obrigatório ·
mouse · DenseUint32 · reabrir MOD-04 %.

## Validação

- `g++ -fsyntax-only` no TU de teste + header (cloud).
- Suite NoAssets via **1×** `workflow_dispatch` de `CI Linux Clang` após absorb INT (C6).

## Claim residual

`clang_ci_m25=true` no front-status H3 após C1–C5 no tip + C6 PASS (auto-claim).
MOD-04 permanece **100%**; Clang continua Deferred na matriz.
