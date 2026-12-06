# `docs/renderdoc/`

RenderDoc-assisted performance investigations. `renderdoc_analysis.tex` is the prior octree SDF raymarching capture report; `mainscene_loader_rendering.tex` is the Main scene loader/rendering audit; `scene_forest_performance.tex` is the current scene-forest and RenderDoc audit (Main, Lisbon, Madeira and Test, including the new scene-local forests). Phase 0 of the Main audit added the loader phase timers and the per-pass GPU timestamps, then re-measured the app-global `GlobalTrees` forest, the Main loader, the first raymarch revision and the default/cork frames. Phase 1 bounded the tree bake/stamp unit slots so the forest no longer starves the Main loader; Phase 2 publishes the table before grass and adds a bounded first-build grace for the tree publish; Phase 3 lowers the default shadow cap to 64 steps after a 64/128/256 A/B. The reports separate measured GPU timestamps, capture-decoded values, static source observations and estimates. The new report includes a fresh 1.51 GB RenderDoc capture (frame 4356) and its command/resource inventory; qrenderdoc replay itself remains host-limited.

## Contents

| File / folder | Purpose |
|---|---|
| `renderdoc_analysis.tex` | Prior octree-raymarch capture report: capture methodology, frame execution, workload breakdown, raymarch/water/shadow analysis, recommendations R1–R5 and technical appendix. |
| `renderdoc_analysis.pdf` | Locally built PDF of the prior report (ignored build artifact). |
| `mainscene_loader_rendering.tex` | Main scene loader + rendering performance audit: Phase 0 two-track loader timeline (`GlobalTrees` + `MainSceneLoader`), Phase 1 bounded tree workers, Phase 2 table-first/grass-second publish, Phase 3 64-step shadow budget, first-revision latency, steady default/cork frame budget with per-pass timers, RenderDoc status, updated task register and phased plan. |
| `mainscene_loader_rendering.pdf` | Locally built PDF of the Main audit (ignored build artifact). |
| `scene_forest_performance.tex` | Current scene-forest and RenderDoc audit: Main/Lisbon/Madeira/Test load and frame budgets, forest A/B, root/node limits, fresh RenderDoc capture inventory, findings and recommendations. |
| `scene_forest_performance.pdf` | Locally built PDF of the scene-forest report (ignored build artifact). |
| `renderdoc_analysis.aux`, `.log`, `.out`, `.toc` | LaTeX build intermediates for the reports. |
| `data/` | Raw capture exports, per-frame timing CSVs, reconstruction/debug images and decoded statistics (see `data/README.md`); `data/phase4/` holds the scene-forest tables and capture counts. |
| `figures/` | Figures included by the reports (see `figures/README.md`); `figures/phase4/` holds the new charts and selected screenshots. |
| `tools/` | Reproducible parsers and chart generators for the phase-4 report (see `tools/README.md`). |

## Notes

Every table and figure in the report is labelled by evidence class: `[M]` measured GPU timestamp, `[C]` RenderDoc capture, `[D]` decoded debug view, `[S]` static source/Git observation or `[E]` estimate. Phase 0 landed instrumentation only: loader phase logging in `scenes/MainSceneLoader.hpp` / `scenes/GlobalTrees.cpp`, the impostor-upload timer in `MyApp.cpp`, and the 32-slot per-pass GPU query layout in `app/GpuProfiler.*`. `data/` is committed report input; PDFs and LaTeX intermediates are local build outputs.
