# `docs/reports/renderdoc/figures/`

Figure images included by the RenderDoc reports. They are either reconstructed frames from the capture, RenderDoc UI screenshots, decoded debug views produced by the engine, or the generated phase-4 charts/screenshots.

## Contents

| File / folder | Purpose |
|---|---|
| `capture_frame.png` | Analysed frame reconstructed from the capture's scene colour output, without the ImGui overlay. |
| `presented_frame.png` | The same frame as presented, including the settings panel and frame-time HUD composited by ImGui. |
| `renderdoc_ui_eventbrowser.png` | RenderDoc event browser screenshot showing the captured frame's event list. |
| `coverage_mask.png` | Image-space water/coverage classification used for the lake-area estimate. |
| `view_lod.png` | Decoded effective hit-cell size over the frame (coarse to fine). |
| `view_iterations.png` | Decoded march iterations per pixel. |
| `view_shadow_lod.png` | Decoded effective LoD of the shadow march. |
| `view_shadow_visibility.png` | Decoded shadow-visibility/contact debug view. |
| `supplementary/` | Additional capture reconstructions and debug views retained as evidence but not reproduced in the report (see `supplementary/README.md`). |
| `procedural_test/` | RenderDoc thumbnails of the loaded and procedural TestShape Cube captures for [`../procedural_testshape_slowdown.md`](../procedural_testshape_slowdown.md). |
| `phase4/` | Scene-forest charts and selected 1280x720 screenshots for `../scene_forest_performance.tex` (see `phase4/README.md`). |
| `iteration4/` | RenderDoc + callgrind charts, A/B isolation, load and pass budgets, scene screenshots and capture thumbnails for `../performance_iteration4.tex` (see `iteration4/README.md`). |

## Notes

The report includes these with `\includegraphics{figures/...}`; `view_*.png` files correspond to the engine's diagnostic debug views and are labelled `[D]` in captions, while capture reconstructions are labelled `[C]`. Higher-resolution duplicates of some frames also exist under `../data/`.
