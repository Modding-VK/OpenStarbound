# A2 R3 TTL generateQueue expire probe

- Pin base: INT `af9ab3ed`
- Harness: `StarWorldGenerationA2R3TtlGqHarness.hpp` (Fake mirrors `WorldStorage::tick` TTL drop + event `expired`)
- Probe: `world_generation_a2_r3_ttl_gq_probe` (All-DevOnly / dist)
- DenseUint32 **off** · Ban PrefetchPlan TTL tip · Ban S1 `expiryRisk` preview-as-Ok
- Cloud: Fake path always · Live skipped without assets
- Desktop ACEITA: Live `queueActivation` → `WorldStorage::tick` → `expire_action=1`

```text
world_generation_a2_r3_ttl_gq_probe.exe <assets> <scratch-storage> [--fake-only]
```
