# H0 streaming-real m25 — CLAIM

Data: 29/11/2026 UTC. Tip docs-only `cursor/h0-claim-streaming-m25-013c`.
**claim_streaming_m25=true** (plano §5.4 verde). Não reabre painel 196 / claim100
fundações H0.

[Tip material STR-A/B/C](sector-runtime-h0-streaming-real-m25-2026-11-28.md)
· [H2 STR-D prefetch](sector-runtime-h2-streaming-prefetch-m25-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Checklist §5.4

| ID | Status | Evidência |
| --- | --- | --- |
| STR-A | ☑ | tip `f1eedef3` · digest NoAssets ≠ 0 |
| STR-B | ☑ | wall-clock + A/B digests · ASan/UBSan 37/37 |
| STR-C | ☑ | Hot/Saved sem liveWork |
| STR-D | ☑ | H2 INT `cf0b38f1` / absorb prefetch |
| Tip absorb + tip-final | ☑ | INT `8d12292d` · Build `46205308556` SUCCESS |
| STR-E | ☑ | Desktop PASS · digest BaseTiles estável 2× |
| STR-F | ☑ | Desktop PASS · cold A/B `usedLiveGeneration=1` |

Desktop: store
`internal/h0-t-streaming-str-ef-desktop-result-8d12292d-2026-11-28.md`.

## Fora deste claim

WorldStorage publish · generateQueue vivo · mouse · DenseUint32 · reabrir
H0 fundações 100%.

## ClaimRecord

```
ClaimStreamingRealM25 {
  modelVersion: 1,
  tipMaterial: f1eedef3,
  intAbsorb: 8d12292d,
  tipFinalBuild: 46205308556,
  desktopStrEF: PASS,
  denseUint32: false,
  decision: ClaimedResidualStreamingM25
}
```
