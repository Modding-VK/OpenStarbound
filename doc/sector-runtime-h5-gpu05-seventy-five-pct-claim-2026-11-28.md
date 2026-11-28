# H5 — GPU-05 75% CLAIMED (auto-liberado)

**Date:** 2026-11-28 · Branch `cursor/h5-hardware-scale-9f77`  
**Claim:** auto-liberado por checklist m75 completa (preferência Project — sem pedir “liberado” ao user).  
**DenseUint32:** refused · **share:** default-off · **Build/Actions:** não disparar neste tip  
**Adopt autoritativo (`gatesAdopt=true`):** fora de 75% (VAL-05 / 100%)

## Painel

| Item | Antes | Depois |
| --- | --- | --- |
| GPU-05 | 50% | **75%** |
| H5 fase | 8/28 (28,6%) | **9/28 (32,1%)** |
| Programa | 55/196 (28,1%) | **56/196 (28,6%)** |

## Checklist §5 (verde)

### Cloud (tips `3dd58619` / `edb31b64` @ INT `09dbcfe3`)

| ID | Evidência |
| --- | --- |
| G05-A..E, G05-G..L | gtest WorldThreadScale / SelectionQuery / evidence |
| T1..T4 | CPU fallback; DenseUint32 refuse; share opt-in false; adopt blocked |
| Filtro H5 | 68/68 (cloud) · Desktop contract **69/69** tipPrefix |

Relatório: [m75 cloud gaps](sector-runtime-h5-gpu05-m75-cloud-gaps-2026-11-28.md).

### Desktop headless @ tip-final `09dbcfe3` (sem mouse)

| ID | Evidência | Hash |
| --- | --- | --- |
| G05-F | `gain_pipeline` carga alta: `n=851968` passes=32 iters=8 **`gpu_faster=1` `equal=1` ratio=10.358** | `C7CDA217EA4075AEED0434CF6D40C123CDF1346B751C36829554E4D960C364EE` |
| G05-G | contract 69/69 · tipPrefix `0x09dbcfe3` · whatIfBootstrapOk | `B19D49E24AA55BAD7629B469D2552EBE99287E55EE0EFEAE73E06D0AD540D74A` |
| T3 | cite H4 §6 `renderer_share=opt_in_off` / GatesNamedShareInactive | `2B58A2C94EDDEBFFD2237231AD01CA1684BFA7F66EB84A891159A44F0D6E6587` |
| T5 | manifesto + result Desktop | store `h5-m75-desktop-gaps-result-09dbcfe3-2026-11-28.md` |

Store result: Project agent store `internal/h5-m75-desktop-gaps-result-09dbcfe3-2026-11-28.md`.

## Delta de critérios (50% → 75%)

| Antes (50%) | Acrescentado para 75% |
| --- | --- |
| SelectionQuery consume + amostra `509aaed0` + evidence WT + m75 cloud gaps | Desktop G05-F `gpu_faster=1`+`equal=1` no tip sob review (carga alta) |
| | Desktop G05-G tipPrefix attestation no tip `09dbcfe3` |
| | T3/T5 Desktop hashes no tip sob review |
| | Tip-final INT `09dbcfe3` (stack `edb31b64`) |

**Não incluído em 75%:** DenseUint32; share default-on; adopt autoritativo; mouse/GUI; re-probe caps NVIDIA/AMD.

## Tips → Integrador

| Tip | Papel |
| --- | --- |
| `edb31b64` | claim 50% (já em INT via `09dbcfe3`) |
| **este tip** | docs claim **75%** + painel (docs-only) |

**Merge:** absorb docs claim 75% em INT. **Sem Build spam**; tip-final só após ciclo material se Integrador exigir.

## Non-claims

- Não autoriza release / merge `main`.
- Não eleva VAL-05 / adopt.
- Probe GL completo pode `rc≠0` por dual_context flake; G05-F usa linha `gain_pipeline` hashed.
