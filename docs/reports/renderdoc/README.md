# `docs/reports/renderdoc/`

RenderDoc-assisted performance investigations. `procedural_testshape_slowdown.md` is the December 2026 procedural-material TestShape investigation (loaded vs procedural capture pair, shader-size regression and fix prompts; resolved by the flat/procedural octree variants, active brush scoping, geometry-only procedural trace and `scripts/bench_procedural_testshape.sh`); `renderdoc_analysis.tex` is the prior octree SDF raymarching capture report; `mainscene_loader_rendering.tex` is the Main scene loader/rendering audit; `scene_forest_performance.tex` is the scene-forest and RenderDoc audit (Main, Lisbon, Madeira and Test); `performance_iteration4.tex` is the current RenderDoc + callgrind iteration, with `iteration4_plan.md` as its actionable issue/prompt/plan companion. Phase 0 of the Main audit added the loader phase timers and the per-pass GPU timestamps, then re-measured the app-global `GlobalTrees` forest, the Main loader, the first raymarch revision and the default/cork frames. Phase 1 bounded the tree bake/stamp unit slots so the forest no longer starves the Main loader; Phase 2 publishes the table before grass and adds a bounded first-build grace for the tree publish; Phase 3 lowers the default shadow cap to 64 steps after a 64/128/256 A/B. Iteration 4 adds callgrind instruction profiles, one-variable validation/shadow/reflection/step A/Bs, and a fresh RenderDoc capture pair (Main frame 6283, 1.57 GB; Test frame 3558, 1.43 GB). The reports separate measured GPU timestamps, capture-decoded values, static source observations and estimates. The consolidated CPU/GPU audit built from these tables is [`../performance.tex`](../performance.tex).

## Contents

| File / folder | Purpose |
|---|---|
| `procedural_testshape_slowdown.md` | Current procedural-material TestShape slowdown investigation: loaded vs procedural RenderDoc captures (identical 6 draws/1 dispatch/7 pipelines), trace/shade SPIR-V old-vs-new growth, old-octree-SPIR-V control (33.5 ms vs 233.9 ms GPU on default Cube), `VULKAN_DISPLACEMENT=1` CSG differential, prioritized improvements and copy-paste prompts; raw evidence in `data/procedural_test/` and thumbnails in `figures/procedural_test/`. |
| `procedural_testshape_slowdown.tex` | LaTeX version of the TestShape slowdown report, including the loaded/procedural capture thumbnails and prompt listings. |
| `procedural_testshape_slowdown.pdf` | Locally built PDF of the TestShape slowdown report (ignored build artifact). |
| `renderdoc_analysis.tex` | Prior octree-raymarch capture report: capture methodology, frame execution, workload breakdown, raymarch/water/shadow analysis, recommendations R1–R5 and technical appendix. |
| `renderdoc_analysis.pdf` | Locally built PDF of the prior report (ignored build artifact). |
| `mainscene_loader_rendering.tex` | Main scene loader + rendering performance audit: Phase 0 two-track loader timeline (`GlobalTrees` + `MainSceneLoader`), Phase 1 bounded tree workers, Phase 2 table-first/grass-second publish, Phase 3 64-step shadow budget, first-revision latency, steady default/cork frame budget with per-pass timers, RenderDoc status, updated task register and phased plan. |
| `mainscene_loader_rendering.pdf` | Locally built PDF of the Main audit (ignored build artifact). |
| `scene_forest_performance.tex` | Current scene-forest and RenderDoc audit: Main/Lisbon/Madeira/Test load and frame budgets, forest A/B, root/node limits, fresh RenderDoc capture inventory, findings and recommendations. |
| `scene_forest_performance.pdf` | Locally built PDF of the scene-forest report (ignored build artifact). |
| `performance_iteration4.tex` | Current RenderDoc + callgrind audit: steady GPU/CPU budgets, trace step-budget A/B, water shadow/reflection isolation, load/forest cost, callgrind function profile, capture inventory (Main frame 6283, Test frame 3558), maximal leaf-card overdraw and primary march-iteration maps for the Main cork view, issue register, prompts and phased plan. |
| `performance_iteration4.pdf` | Locally built PDF of the iteration-4 report (ignored build artifact). |
| `iteration4_plan.md` | Actionable iteration-4 companion: measured snapshot, T1--T13 register, copy-paste prompts, execution order, verification checklist, and the T9/T10 tooling status and `MyApp.cpp` handoff. |
| `renderdoc_analysis.aux`, `.log`, `.out`, `.toc` | LaTeX build intermediates for the reports. |
| `data/` | Raw capture exports, per-frame timing CSVs, reconstruction/debug images and decoded statistics (see `data/README.md`); `data/phase4/` holds the scene-forest tables and capture counts, `data/iteration4/` the RenderDoc + callgrind tables. |
| `figures/` | Figures included by the reports (see `figures/README.md`); `figures/phase4/` holds the scene-forest charts, `figures/iteration4/` the new charts and screenshots. |
| `tools/` | Reproducible parsers and chart generators for the phase-4 and iteration-4 reports (see `tools/README.md`). |

## Notes

Every table and figure in the report is labelled by evidence class: `[M]` measured GPU timestamp, `[C]` RenderDoc capture, `[D]` decoded debug view, `[S]` static source/Git observation or `[E]` estimate. Phase 0 landed instrumentation only: loader phase logging in `scenes/MainSceneLoader.hpp` / `scenes/GlobalTrees.cpp`, the impostor-upload timer in `MyApp.cpp`, and the 32-slot per-pass GPU query layout in `app/GpuProfiler.*`. `data/` is committed report input; PDFs and LaTeX intermediates are local build outputs.
