# `docs/reports/renderdoc/data/measured/`

Decoded measurements and plot-ready tables derived from the RenderDoc capture and the GPU timestamp logs. The report consumes these files for its performance tables and histograms.

## Contents

| File / folder | Purpose |
|---|---|
| `ab_deltas.csv` | Octree-pass time deltas for the dense-scene A/B configurations relative to the baseline. |
| `pass_times.csv` | Per-pass GPU times (octree, sky, post, ImGui, SDF, vegetation, frame) for each dense configuration. |
| `repeats.csv`, `repeats.json` | Run-to-run octree timings and medians for the repeated baseline/ablation sessions. |
| `iterations_hist.csv` | Histogram of march iterations per pixel, used for the iteration-distribution figure. |
| `lod_hist.csv` | Histogram of effective hit-cell levels with mid-cell sizes. |
| `shadow_hist.csv` | Histogram of shadow-march sample distribution. |
| `shader_stats.csv` | ACO shader statistics: SGPR/VGPR counts, spills, scratch size, code size and instruction count. |
| `event_classes.csv` | Count of capture events by class (draw, dispatch, clear, copy, present, etc.). |
| `pose_comparison.json` | Octree-pass timings for the authored wide pose and its no-shadow variant. |
| `raymarch_stats.json` | Per-pixel march statistics: valid pixels, mean/median/max and percentiles of iterations. |
| `coverage_mask.png` | Image-space classification mask of the analysed frame's water coverage. |

## Notes

All values are decoded, not re-measured, so they can be regenerated only from the committed capture exports in the parent `data/` directory. The report labels these results by evidence class `[C]` (capture) or `[D]` (decoded debug view). `coverage_mask.png` is duplicated under `../figures/` for inclusion.
