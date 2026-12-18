# RenderDoc report tools

Reproducible helpers for the phase-4 scene-forest report. They are plain Python
scripts with no third-party dependencies beyond the report environment
(`matplotlib` for charts; the RenderDoc capture parser uses only the XML export).

| Script | Purpose |
|---|---|
| `parse_phase4.py` | Parses `logs/perf/phase4/*.log` into `data/phase4/{summary,load_phases,forest_units,frame_stats}.csv` and `measurements.txt`. |
| `parse_renderdoc_phase4.py` | Converts the RenderDoc capture XML export into `data/phase4/capture_stats.json` (draw/dispatch/barrier/resource counts). |
| `make_phase4_charts.py` | Generates the report charts under `figures/phase4/`, including the tree-model cache and root/card-culling follow-ups. |
| `parse_iteration4.py` | Parses `logs/perf/iteration4/*.log` into `data/iteration4/{summary,gpu_passes,load_phases,frame_stats,ab_cases}.csv` and `measurements.txt`. Matrix cases and one-variable A/B rows are kept separate. |
| `parse_capture_iteration4.py` | Converts one RenderDoc XML export into `data/iteration4/capture_<tag>.json` (draw/dispatch/barrier/resource counts and per-draw-kind breakdown). |
| `parse_callgrind_iteration4.py` | Runs `callgrind_annotate` (self and inclusive) on a `.out` profile and writes `data/iteration4/callgrind_<tag>_{self,inclusive,categories}.csv`. |
| `make_iteration4_charts.py` | Generates `figures/iteration4/` charts (GPU budget, CPU vs GPU, load with/without forest, trace vs nodes, GPU vs wall, A/B deltas). |
| `make_callgrind_charts.py` | Generates the callgrind top-function and subsystem-share charts for the iteration-4 report. |
| `rdtrigger.c` | `LD_PRELOAD` shim that calls RenderDoc's `RENDERDOC_GetAPI` from the loaded capture layer and triggers a capture when the run script touches a marker file. Used because `renderdoccmd capture` has no frame-selection flag. |
| `run_capture.sh` | Builds the environment for one capture: waits for the scene-ready log line, touches the marker and runs `renderdoccmd capture -w`. |
| `overdraw_heatmap.py` | Replays the `VULKAN_DUMP_FOLIAGE` leaf-card dump on the CPU (atlas alpha cutout, same LOD/fade rules) and writes a per-pixel overdraw heatmap; `--maximal` ignores the captured cull/visible/LOD limits. |

## Iteration-4 capture path

```sh
# 1. Build the trigger shim (needs /opt/renderdoc/include/renderdoc_app.h)
gcc -O2 -fPIC -shared -I/opt/renderdoc/include -o \
    docs/reports/renderdoc/tools/librdtrigger.so \
    docs/reports/renderdoc/tools/rdtrigger.c -ldl -lpthread

# 2. Capture: waits for the final raymarch table line, then triggers
RDOC_OUT=/tmp/rdoc docs/reports/renderdoc/tools/run_capture.sh main '683522 nodes' 3000 main
RDOC_OUT=/tmp/rdoc docs/reports/renderdoc/tools/run_capture.sh test '898 nodes' 240 test

# 3. Export without replay and parse
renderdoccmd thumb --out=/tmp/rdoc/main_thumb.png /tmp/rdoc/main_frameNNNN.rdc
renderdoccmd convert -f /tmp/rdoc/main_frameNNNN.rdc -i rdc -c xml -o /tmp/rdoc/main.xml
python3 docs/reports/renderdoc/tools/parse_capture_iteration4.py \
  /tmp/rdoc/main.xml /tmp/rdoc/main_frameNNNN.rdc main
```

The full `.rdc`/`.xml` stay outside the repository. The shim resolves
`RENDERDOC_GetAPI` by base address plus the `nm -D` offset because the Vulkan
loader loads the capture layer with local symbol visibility.

## RenderDoc export path

qrenderdoc replay of the 1.51 GB Main capture was killed by the host, but
`renderdoccmd` conversion and thumbnail extraction work:

```sh
renderdoccmd thumb --out=main_thumb.png main_capture_frame4356.rdc
renderdoccmd convert -f main_capture_frame4356.rdc -i rdc -c xml -o main.xml
python3 docs/reports/renderdoc/tools/parse_renderdoc_phase4.py \
  main.xml main_capture_frame4356.rdc
```

The `.rdc` and full `.xml` intentionally stay outside the repository; only the
small `capture_stats.json` and the thumbnail are committed.

## Report build

```sh
python3 docs/reports/renderdoc/tools/parse_phase4.py
python3 docs/reports/renderdoc/tools/make_phase4_charts.py
cd docs/reports/renderdoc
pdflatex -interaction=nonstopmode -halt-on-error scene_forest_performance.tex
pdflatex -interaction=nonstopmode -halt-on-error scene_forest_performance.tex
```

## callgrind Test frame path

```sh
cd bin
VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_NO_VALIDATION=1 VULKAN_NO_VIDEO=1 \
VULKAN_GENERATE_SCENE=test VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER=64 \
  valgrind --tool=callgrind --instr-atstart=no --suppressions=../valgrind.supp \
  --callgrind-out-file=../logs/perf/iteration4/callgrind_test.out \
  ./app --local

# once the log prints "SDF raymarch table: 898 nodes":
callgrind_control -i on <app pid>
# once the log prints "capture frame reached":
callgrind_control -i off <app pid>

python3 docs/reports/renderdoc/tools/parse_callgrind_iteration4.py \
  logs/perf/iteration4/callgrind_test.out test
python3 docs/reports/renderdoc/tools/make_callgrind_charts.py
```

Turning instrumentation off before the exit screenshot is required: the
screenshot's stb PNG compression otherwise dominates the profile. Video
decoding must be off for the same reason.

## Bench log and pipeline-cache hygiene (T9/T10)

Two scripts live in `scripts/` because they are runtime helpers, not report
parsers; both are used by the iteration-4 plan
([`iteration4_plan.md`](../iteration4_plan.md)).

```sh
# T9: frame count check + [gpu] spread for one or more run logs
python3 scripts/check_bench_log.py logs/perf/iteration4/main_default.log
# logs recorded before the engine off-by-one is fixed count one extra frame:
python3 scripts/check_bench_log.py --allow-extra 1 logs/perf/iteration4/*.log

# T10: keep each variant's RADV cache warm across a shader A/B
scripts/pipeline_cache_snapshot.sh save main-warm-1024
scripts/pipeline_cache_snapshot.sh save main-warm-256       # after the edit + one run
scripts/pipeline_cache_snapshot.sh restore main-warm-1024   # before the control run
scripts/pipeline_cache_snapshot.sh restore main-warm-256    # before the variant run
scripts/pipeline_cache_snapshot.sh list
```

`check_bench_log.py` takes the request from `--requested`, else the log's
`[Bench] capture frame reached (N ready frames)` echo, else a built-in table of
the iteration-4 cases. Its min/median/p95 come from `[gpu] total=...` lines,
which `GpuProfiler` throttles to every 32nd frame and > 40 ms: they are a
slow-frame sample, not the full ready-frame distribution. The true per-frame
percentiles need the `[Bench]` change specified in T9 of the plan.

`pipeline_cache_snapshot.sh` stores `<UTC timestamp>-<name>/` directories under
`logs/pipeline_cache/` (cache + shader/cache hashes in `meta.txt`) and refuses to
save or restore while `bin/app` holds the single-instance lock. It hashes the
compiled `bin/shaders/**/*.spv` the app loads (falling back to GLSL sources),
because that is what RADV keys the cache on. Snapshot each shader variant and
restore the matching one before its run; restoring the pre-edit cache does not
warm the edited variant. See T10 in the plan for the limits of this workflow and
the remaining pipeline-library work.


## Leaf-card overdraw and march heat

```sh
cd bin
# dump the GPU card records + viewProj + draw params for the cork view
VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_CAMERA="-1102,300,850,0,-15,0" \
VULKAN_DUMP_FOLIAGE=/tmp/overdraw/cork VULKAN_BENCH_EXIT_AFTER=32 \
VULKAN_GENERATE_SCENE=main ./app --local
cp screenshot.png /tmp/overdraw/cork.png

python3 docs/reports/renderdoc/tools/overdraw_heatmap.py /tmp/overdraw/cork \
  --screenshot /tmp/overdraw/cork.png \
  --out docs/reports/renderdoc/figures/iteration4/overdraw_cork_rendered.png \
  --overlay docs/reports/renderdoc/figures/iteration4/overdraw_cork_rendered_overlay.png
python3 docs/reports/renderdoc/tools/overdraw_heatmap.py /tmp/overdraw/cork --maximal \
  --screenshot /tmp/overdraw/cork.png \
  --out docs/reports/renderdoc/figures/iteration4/overdraw_cork_maximal.png \
  --overlay docs/reports/renderdoc/figures/iteration4/overdraw_cork_maximal_overlay.png

# march-iteration heatmap (debug view 55), same camera
VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_CAMERA="-1102,300,850,0,-15,0" \
VULKAN_DEBUG_MODE=55 VULKAN_BENCH_EXIT_AFTER=16 \
VULKAN_GENERATE_SCENE=main ./app --local
```

Card-LOD A/B (iteration-4 T13): repeat the two tool calls on a dump built with a
builder-side rank cap. The cap runs in `sceneforest::build`, so `cards_total`
and the maximal map shrink together; the printed statistics row is the gate
(the committed CSV keeps one row per mode). `VULKAN_FOLIAGE_CARD_RANKS=8` keeps
half of every cluster's ranks; `VULKAN_FOLIAGE_CARD_LOD=250:4` keeps full cards
within 250 m of the Main map origin and a quarter beyond it. See
[`docs/specs/foliage.md`](../../../specs/foliage.md#build-time-card-lod).
