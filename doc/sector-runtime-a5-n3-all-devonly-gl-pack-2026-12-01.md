# A5-N3 — All-DevOnly + GL compute pack (non-tracy tip-final)

**When:** 2026-12-01 · Integrador tip · OT-201 · pin base INT `9276dfbe`  
**Axis:** A5 residual packaging (Opção B) · **≠** re-tip Tracy Opção A  
**DenseUint32:** OFF

## Purpose

Ship **G1** `world_generation_gl_compute_probe` (+ **G2/G3** transport/sector probes) in the
**non-tracy** Windows tip-final path so artifact **OpenStarbound-Windows-All-DevOnly**
(and Client `win\`) contain GL probes without requiring `tracy=true`.

## Compatibility

| Surface | Effect |
| --- | --- |
| `windows-release-ci` | `STAR_ENABLE_WORLDGEN_GL_COMPUTE=ON` · `STAR_BUILD_GUI=ON` (GUI already default ON) |
| `windows-tracy-ci` | unchanged (still GL ON + Tracy) |
| tip-final N3 | **1×** `windows=true` · **`tracy=false`** |
| Linux / macOS presets | untouched |
| Gameplay / DenseUint32 / C++ liveInstall defaults | untouched |

## Evidence path

1. PR material FF into INT  
2. tip-final non-tracy SUCCESS → All-DevOnly art · G1 PRESENT (bytes>0)  
3. Desktop ACEITA_A5_N3 (Programs untouched · DenseUint32 OFF)

## Files

- `source/CMakePresets.json` — P1  
- `scripts/ci/windows/files_client_gl_probes.txt` — P2 (G1–G3)  
- `scripts/ci/windows/assemble.bat` — P3 non-tracy hard-fail pack  
