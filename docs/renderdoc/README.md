# `docs/renderdoc/`

RenderDoc-assisted performance investigations. `renderdoc_analysis.tex` is the prior octree SDF raymarching capture report; `mainscene_loader_rendering.tex` is the current Main scene loader/rendering audit, combining current engine timestamps and source anatomy with the committed RenderDoc capture dataset. The reports separate measured GPU timestamps, capture-decoded values, static source observations and estimates.

## Contents

| File / folder | Purpose |
|---|---|
| `renderdoc_analysis.tex` | Prior octree-raymarch capture report: capture methodology, frame execution, workload breakdown, raymarch/water/shadow analysis, recommendations R1–R5 and technical appendix. |
| `renderdoc_analysis.pdf` | Locally built PDF of the prior report (ignored build artifact). |
| `mainscene_loader_rendering.tex` | Current Main scene loader + rendering performance audit: 48-view bake/stamp budget, first-revision latency, steady default/cork frame budget, RenderDoc evidence status, task register and phased plan. |
| `mainscene_loader_rendering.pdf` | Locally built PDF of the current audit (ignored build artifact). |
| `renderdoc_analysis.aux`, `.log`, `.out`, `.toc` | LaTeX build intermediates for the report. |
| `data/` | Raw capture exports, per-frame timing CSVs, reconstruction/debug images and decoded statistics (see `data/README.md`). |
| `figures/` | Figures included by the report (see `figures/README.md`). |

## Notes

Every table and figure in the report is labelled by evidence class: `[M]` measured GPU timestamp, `[C]` RenderDoc capture, `[D]` decoded debug view, `[S]` static source/Git observation or `[E]` estimate. The investigation changed no rendering algorithm; only a print-only CSV dump in `app/GpuProfiler.cpp` was added temporarily. `data/` is committed report input; PDFs and LaTeX intermediates are local build outputs.
