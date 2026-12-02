# R1 m100 CI fix — stub id namespace + inventory discard

Data: 28/11/2026 UTC. Branch `cursor/r1-regional-owners-9f77`.

Falhas em INT `506b9996` / CI Sector Runtime `46194862756`:

1. `WorldRegionM75Test.T3` / `WorldRegionM100Test.T3` — `stubThreadId` colidia com
   `regionGeneration` (ambos `++` a partir de 0 → 1).
2. `WorldRegionM100Test.W05F` — `declareLocalKinds` → `OwnerMismatch` após
   retire: inventário legado da geração anterior.

## Fix

- `StubIdBase = 0xA11C000000000001` em LocalShadow e ThreadStub.
- `LocalStateLedger::discard/clear` + reclaim de inventário stale; Runtime
  descarta local/border no `OwnerRetired`; `retireAll` limpa ledgers.
- Follow-up tip-final `46196273661`: **não** discard shadow worker no
  `OwnerRetired` — join deixa fase `Stopped` (R01B); Absent quebrava o teste.

Sem claim 100% até CI verde. Sem DenseUint32.
