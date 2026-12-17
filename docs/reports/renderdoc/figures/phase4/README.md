# Phase 4 figures

Figures and selected screenshots for
`docs/reports/renderdoc/scene_forest_performance.tex`.

## Charts (generated)

| File | Contents |
|---|---|
| `load_breakdown.png` | Lisbon/Madeira additive scene-forest load bars; Main loader vs concurrent global forest. |
| `forest_units.png` | Per-layer forest stamp seconds for Lisbon and Madeira (nine parallel units). |
| `frame_budget.png` | Steady frame breakdown for Main default/cork, Lisbon default/close, Madeira default/close and Test. |
| `forest_ab.png` | Forest vs `VULKAN_NO_TREES=1` GPU total for Main/Lisbon/Madeira. |
| `tree_cache_reuse.png` | Pre-cache vs warm shared tree-model-cache forest build totals. |
| `root_culling.png` | Default-camera frame before/after scene-forest root and card tail culling. |
| `scene_budget.png` | Raymarch node and root budgets with the 3.146M node cap and 16-root shader limit. |
| `renderdoc_events.png` | RenderDoc frame 4356 command/resource counts. |

Regenerate with:
```sh
python3 docs/reports/renderdoc/tools/make_phase4_charts.py
```
It reads `docs/reports/renderdoc/data/phase4/{summary,load_phases,forest_units}.csv`
and `capture_stats.json`.

## Screenshots

| File | Source |
|---|---|
| `main_wide.png` / `main_cork.png` | `logs/perf/phase4/main_default.png` / `main_cork.png` (1280x720, resized to 1024x576). |
| `lisbon_wide.png` / `lisbon_forest.png` | `logs/perf/phase4/lisbon_default.png` / `lisbon_close.png`. |
| `madeira_wide.png` / `madeira_forest.png` | `logs/perf/phase4/madeira_default.png` / `madeira_close.png`. |
| `test_default.png` | `logs/perf/phase4/test_default.png` (not included in the report body). |
| `renderdoc_capture.png` | RenderDoc thumbnail extracted with `renderdoccmd thumb` from `main_capture_frame4356.rdc`. |

The raw `.rdc`/`.xml` and the full-resolution screenshots are not committed;
the selected report images are resized/compressed copies under this folder.
