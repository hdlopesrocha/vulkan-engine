# `docs/parts/`

Chapter sources of the octree meshing book assembled by `../gpu_octree_meshing.tex`. Each file is a bare LaTeX section (no preamble) pulled in with `\input{parts/...}`, so they are not standalone documents.

## Contents

| File / folder | Purpose |
|---|---|
| `01_intro.tex` | Problem statement, requirements and contributions of the split CPU/GPU pipeline. |
| `02_foundations.tex` | SDFs, CSG, dual contouring/Surface Nets, adaptive octrees and related work. |
| `03_sdf.tex` | Primitives, corner sampling, classification, trilinear reconstruction and the QEF vertex. |
| `04_octree_data.tex` | CPU node layout, cube corners/edges, sentinels, chunk ladder, memory and concurrency. |
| `05_cpu_shape.tex` | `Octree::apply`/`shape`: sampling, early-outs, composition, painting and node publishing. |
| `06_lod.tex` | Simplification error criterion, guards, level propagation and chunk versions. |
| `07_cpu_walk.tex` | CPU reference walker: frontier, scan cells, edge spans, owner selection and triangle fans. |
| `08_gpu_design.tex` | GPU meshing contract, single geometry pass, overflow safety, determinism and precision. |
| `09_flatten.tex` | Flattened node neighbourhood, ancestor chain, scan-cell list and deterministic vertex slots. |
| `10_walk.tex` | GPU geometry pass: invocation model, node accessors, edge spans and scan loop. |
| `11_stitch.tex` | Adaptive stitching recursion, GPU stack, sample offsets, break lists and overflow. |
| `12_polygon.tex` | Polygon reconstruction, winding oracle, triangle fans, degenerates and index emission. |
| `13_qef.tex` | QEF accumulation, corner snap, sentinels, clamping, memoization and payload layout. |
| `14_finalize.tex` | Index generation, lazy vertex reconstruction, slot alignment and output publication. |
| `15_orchestration.tex` | One submission per chunk: driver, uploads, capacity planning, growth and error policy. |
| `16_sync.tex` | Queues, barriers, fences, deferred release, submission mutex and destruction order. |
| `17_render.tex` | Pool span to frame: draw entries, depth/offscreen composition, shadows, ray tracing and materials. |
| `18_cull.tex` | GPU culling, hierarchical rung gate, visible-LoD stamp, vegetation/water rules and indirect count. |
| `19_effects.tex` | Shared span for vegetation placement and lava/fire anchors, plus ownership and cleanup. |
| `20_performance.tex` | Cost model, measured topology rates, utilization profiling, memory budget and streaming. |
| `21_validation.tex` | Invariants, validation layers, GPU-assisted checks, CPU parity, determinism and regressions. |
| `22_discussion.tex` | Trade-offs, remaining host cost, crack handling, density caps, limitations and future work. |
| `23_conclusion.tex` | Summary of the CPU/GPU split and its results. |
| `90_appendix.tex` | Host/GPU storage layouts, packed vertices, push constants, constants, scan-cell algorithm and glossary. |
| `91_bibliography.tex` | Bibliography for the book. |

## Notes

Include order is defined at the end of `../gpu_octree_meshing.tex`; adding or renaming a chapter requires editing that list. The readable output is `../gpu_octree_meshing.pdf`, rebuilt locally with `pdflatex`.
