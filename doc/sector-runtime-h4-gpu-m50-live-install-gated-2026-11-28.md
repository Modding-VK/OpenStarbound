# H4 — live WorldStorage install gated (backup + rollback)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77`  
**Owner auth:** live install limitado **com backup de save**  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** stop  

## Gate

- `backupPath` não vazio + `backupCopyVerified=true`
- BiomeIdBucket → `blockBiomeIndex` only; snapshot → rollback
- Probe: `world_generation_live_install_probe <assetDir> <storageDir> <backupDir> [--create-backup] [--rollback]`

## Desktop

1. Localizar backups / saves  
2. Copiar save de teste isolado → `backupDir`  
3. Build tip; rodar probe (RTX ok)  
4. Report PASS/FAIL + tip SHA em store  

## Non-claims

Não fecha 50%. Não full ServerTile / share activation.
