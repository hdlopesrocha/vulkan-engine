# `docs/renderdoc/`

RenderDoc-assisted performance investigations. `renderdoc_analysis.tex` is the prior octree SDF raymarching capture report; `mainscene_loader_rendering.tex` is the current Main scene loader/rendering audit. Phase 0 of that audit added the loader phase timers and the per-pass GPU timestamps, then re-measured the app-global `GlobalTrees` forest, the Main loader, the first raymarch revision and the default/cork frames. Phase 1 bounded the tree bake/stamp unit slots so the forest no longer starves the Main loader; Phase 2 publishes the table before grass and adds a bounded first-build grace for the tree publish; Phase 3 lowers the default shadow cap to 64 steps after a 64/128/256 A/B. The reports separate measured GPU timestamps, capture-decoded values, static source observations and estimates; the current HEAD capture is documented as still open.

## Contents

| File / folder | Purpose |
|---|---|
| `renderdoc_analysis.tex` | Prior octree-raymarch capture report: capture methodology, frame execution, workload breakdown, raymarch/water/shadow analysis, recommendations R1–R5 and technical appendix. |
| `renderdoc_analysis.pdf` | Locally built PDF of the prior report (ignored build artifact). |
| `mainscene_loader_rendering.tex` | Current Main scene loader + rendering performance audit: Phase 0 two-track loader timeline (`GlobalTrees` + `MainSceneLoader`), Phase 1 bounded tree workers, Phase 2 table-first/grass-second publish, Phase 3 64-step shadow budget, first-revision latency, steady default/cork frame budget with per-pass timers, RenderDoc status, updated task register and phased plan. |
| `mainscene_loader_rendering.pdf` | Locally built PDF of the current audit (ignored build artifact). |
| `renderdoc_analysis.aux`, `.log`, `.out`, `.toc` | LaTeX build intermediates for the report. |
| `data/` | Raw capture exports, per-frame timing CSVs, reconstruction/debug images and decoded statistics (see `data/README.md`). |
| `figures/` | Figures included by the report (see `figures/README.md`). |

## Notes

Every table and figure in the report is labelled by evidence class: `[M]` measured GPU timestamp, `[C]` RenderDoc capture, `[D]` decoded debug view, `[S]` static source/Git observation or `[E]` estimate. Phase 0 landed instrumentation only: loader phase logging in `scenes/MainSceneLoader.hpp` / `scenes/GlobalTrees.cpp`, the impostor-upload timer in `MyApp.cpp`, and the 32-slot per-pass GPU query layout in `app/GpuProfiler.*`. `data/` is committed report input; PDFs and LaTeX intermediates are local build outputs.
