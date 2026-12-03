# `docs/renderdoc/`

A read-only RenderDoc capture and GPU performance investigation of the octree SDF raymarching renderer, published as `renderdoc_analysis.tex` / `.pdf`. The report separates measured GPU timestamps, capture-decoded values, debug-view decodes, static source observations and estimates.

## Contents

| File / folder | Purpose |
|---|---|
| `renderdoc_analysis.tex` | Main report: capture methodology, frame execution, workload breakdown, raymarch/water/shadow analysis, bottlenecks, recommendations R1–R5 and technical appendix. |
| `renderdoc_analysis.pdf` | Locally built PDF of the report (ignored build artifact). |
| `renderdoc_analysis.aux`, `.log`, `.out`, `.toc` | LaTeX build intermediates for the report. |
| `data/` | Raw capture exports, per-frame timing CSVs, reconstruction/debug images and decoded statistics (see `data/README.md`). |
| `figures/` | Figures included by the report (see `figures/README.md`). |

## Notes

Every table and figure in the report is labelled by evidence class: `[M]` measured GPU timestamp, `[C]` RenderDoc capture, `[D]` decoded debug view, `[S]` static source/Git observation or `[E]` estimate. The investigation changed no rendering algorithm; only a print-only CSV dump in `app/GpuProfiler.cpp` was added temporarily. `data/` is committed report input; PDFs and LaTeX intermediates are local build outputs.
