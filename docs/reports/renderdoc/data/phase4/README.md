# Phase 4 scene-forest measurements

Committed inputs for `docs/reports/renderdoc/scene_forest_performance.tex`. The raw
logs and screenshots stay under `logs/perf/phase4/` (git-ignored); this folder
contains only the small derived tables, the capture inventory and selected log
lines.

## Matrix

All runs use `VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_CAMERA_PATH=static
VULKAN_BENCH_REPORT=1` at 1280x720 on the Renoir host.

| Case | Scene | Forest | Camera | Ready frames |
|---|---|---|---|---|
| `main_default` | Main | global | loader default | 256 |
| `main_cork` | Main | global | `-1102,300,850,0,-15,0` | 128 |
| `main_notrees` | Main | none | loader default | 256 |
| `lisbon_default` | Lisbon | scene | loader default | 64 |
| `lisbon_close` | Lisbon | scene | `-4622,120,10384,0,-5,0` | 64 |
| `lisbon_notrees` | Lisbon | none | loader default | 64 |
| `madeira_default` | Madeira | scene | loader default | 64 |
| `madeira_close` | Madeira | scene | `-2381,500,10154,0,-5,0` | 64 |
| `madeira_notrees` | Madeira | none | loader default | 64 |
| `test_default` | Test | none | Test default | 128 |

`VULKAN_NO_TREES=1` runs now skip creating the nine scene forest layers, so
Lisbon's no-tree table has 7 roots (terrain/water + five landmarks) and
Madeira's has 2.

## Files

| File | Contents |
|---|---|
| `summary.csv` | One row per case: scene load, forest phases, table nodes/roots/build/upload, `[Bench]` frame fields, last `[gpu]` fields, frame-wall stats and validation status. |
| `load_phases.csv` | Load-oriented subset: terrain/scene build, forest placement/bake/stamp/total, global forest total/published, table build/upload. |
| `forest_units.csv` | Per-layer forest stamp time and instance/node/cluster counts for Lisbon and Madeira. |
| `frame_stats.csv` | Median/p90/max of printed `[frame]` wall lines (>100 ms). |
| `capture_stats.json` | RenderDoc frame 4356 inventory (draws, dispatches, barriers, bindings, images, buffers, pipeline/resource counts). |
| `tree_cache_followup.csv` | Pre-cache vs warm tree-model-cache forest build totals for the report chart. |
| `tree_cache_followup.txt` | Selected cache/Main/Lisbon/Madeira log lines after the shared `BiomeTreeCache` landed. |
| `root_culling_followup.csv` | Before/after default-camera frames and visited root counts for Lisbon/Madeira. |
| `root_culling_followup.txt` | Selected visible-root/`[Bench]` lines for the root and card tail cull. |
| `measurements.txt` | Selected raw `[load]`, `[raymarch]`, `[Bench]` and `[gpu]` lines for provenance. |

## Evidence and caveats

- `[M]` values come from the engine's timestamp queries and phase timers.
- `[C]` values come from the RenderDoc capture XML; qrenderdoc replay OOM'd
  on this host, so there are no RenderDoc GPU timings or ACO stats.
- One run per case. The earlier audit measured 12.4% peak-to-peak spread; use
  differences below that as noise.
- The build is debug (`-O0 -g`), not release. Absolutes are not comparable to
  the 680M release report.
- `[Bench]` starts at the first ready frame and includes capture/exit effects;
  `[frame]` prints only >100 ms frames, so Main's wall median is a slow-frame
  subset.
