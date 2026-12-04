# `app/`

Application-level controllers composed by `MyApp`. Each one owns a long-lived
job or GPU resource behind a small interface so the frame code only calls
`update`, `dispatch` or `draw`, and none of them implement UI or scene loading.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `BenchCameraController.hpp/.cpp` | Deterministic benchmark camera paths (`static`, `pan5`, `pan60`, `dolly`, `strafe`) selected with `VULKAN_CAMERA_PATH`; captures the start pose and rebases when a new scene loads. |
| `BlenderExportController.hpp/.cpp` | Owns the background Blender export thread, its cooperative cancel flag and the progress/phase/status snapshot polled by the main thread. |
| `DropletController.hpp/.cpp` | Owns the GPU droplet simulation, its `DropletRenderer` and the per-scene SDF collision region; dispatches physics, draws the ray-marched droplets and throttles stats readback. |
| `GpuProfiler.hpp/.cpp` | GPU timestamp profiler with one query pool per frame in flight, interval markers and readback into `Times` (octree traversal/shading, sky, solid, vegetation, SDF, post, ImGui, CPU update/record). The legacy `depthPrepass`/`water` fields stay for the stats overlay but are no longer measured. |
| `ImGuiTheme.hpp/.cpp` | Project editor themes: the default futuristic navy/cyan style with Rajdhani body/heading fonts and the classic stock ImGui dark style/font, switchable at runtime. |

## Notes

- `BenchCameraController` holds the start pose while content is still building
  (`update(..., frozen)`), so A/B runs align on the ready period.
- `DropletController::destroy()` drops only the simulation on a scene or tab
  change; `shutdown()` also releases the renderer. See
  [docs/water_droplets.md](../docs/water_droplets.md).
- `BlenderExportController` is copy-disabled, joins in its destructor, and
  hands the finished `blender_export::Stats` to the UI exactly once; the file
  set is documented in [docs/blender_export.md](../docs/blender_export.md).
- `GpuProfiler` uses 24 timestamps and 3 frame slots; a zero
  `timestampPeriod` leaves the pools uncreated and profiling disabled.
- Interval boundaries use `vkCmdWriteTimestamp2` with
  `VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT` when core synchronization2 is
  available, so a start mark waits for prior work instead of absorbing the
  previous frame's queue tail. Devices without it fall back to the legacy
  top/bottom-of-pipe calls. Slots 6/7 (depth) and 14/15 (water) are retired,
  never written and never read; the `[gpu]` line reports `total sky solid veg
  post imgui octreeT octreeS sdf fps`.
