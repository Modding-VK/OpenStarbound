# H3 — m75 gtest gaps (cloud-safe, claim75=false)

Data: 28/11/2026 UTC. Branch `cursor/h3-kernels-publication-9f77`.

Proposta m75 (Project store): `internal/h3-m75-criteria-proposal-2026-11-28.md`
· [PublicationLiveShadow 50%](sector-runtime-h3-publication-live-shadow-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Objetivo

Fechar gaps gtest da proposta m75 H3 **sem claim 75%**: filtro
`WorldGenerationH3M75Test.*`, só sombra, `writesWorldStorage=false`.

## Cobertura nesta tip

| ID proposta | Caso gtest |
| --- | --- |
| T1 / C04-A / MD-A | `T1_AllStagesNeverWriteWorldStorage` |
| C04-B | `C04B_StepDeltaPublishTokenDeterministic` |
| C04-C / T3 | `C04C_StaleIdentityDoesNotApply` |
| W04-A/B | `W04_ConfirmedPassAndLiveDeferredRefuse` |
| W04-C | `W04C_DiscardJournalForSectorAllowsReapply` |
| W04-D | `W04D_ForgedWriteFlagRejectedByApplyShadow` |
| MD-B | `MDB_ConfirmedPassTokenStableAcrossHarnesses` |
| IO-A/B | `IO_DeliverRequiresJournalThenSucceeds` |
| T4 / IO-C | `T4_TwoWorldIdsIsolatedPackets` |
| MD-D | `MDD_StalePassDiscardsBeforeJournal` |
| IO-D | `IOD_PartialCheckpointRejectsPacket` |
| IO-E | `IOE_UnloadKeepAliveAndPartialHandoffBlocked` |

Barra Project: **ACEITA**. Código checklist §6 cloud fechado nesta tip.
Preferência Project: **auto-claim 75%** quando CI PASS do filtro (sem pedir liberado).

### Fix Windows CI (Sector Runtime)

- **W04C:** após discard, novo `productId` muda `publishToken` — assert re-apply Ok +
  `writesWorldStorage=false` (não igualdade de token).
- **IOE:** `tryHandoffPartialToCentral` com leases em Unloading → `PartialBlocked`
  **antes** de `drainDiscard` (depois do drain o handoff pode retornar Ok).

## Validação

`g++ -fsyntax-only` no TU de teste. Suite NoAssets via CI/vcpkg.
**seventy_five_pct_claim=false** até PASS.
