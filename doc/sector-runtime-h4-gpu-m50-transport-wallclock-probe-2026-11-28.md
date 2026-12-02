# H4 — transport wall-clock probe (GPU-05 sample)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** skipped  

## Delivered

- `lastTransportTiming()` on `WorldGenerationComputeGlDevice::dispatch`
  (upload / dispatch / fence / readback us)
- Probe `world_generation_transport_wallclock_probe` (GL compute builds)
- Cloud: `TransportTimingApiClearedWithoutGlDispatch`

## Desktop

```
world_generation_transport_wallclock_probe.exe [words] [iters] [warmup]
```

Defaults 65536 / 8 / 2. RTX. Report store
`internal/h4-desktop-transport-wallclock-2026-11-28.md` with averages + GPU string.

## Non-claims

Not setores/s produção. Not H4 50%.
