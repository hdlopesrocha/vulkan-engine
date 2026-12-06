# `vulkan/includes/debug/`

Debug-view identifiers shared by the renderer settings UI and the shader shading paths. The enum is the host-side source of truth; the fragment and raymarch shaders dispatch on the same integer values through `../../../shaders/includes/DebugModes.glsl`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `DebugMode.hpp` | `enum class DebugMode : int` covering normals, material channels, lighting/shadow, reflection, water diagnostics, vegetation LoD, cloud volumes, tessellation heat and octree raymarch/displacement views; also provides `kDebugModeNames` and `debugModeFromInt()`. |

## Notes

- `DebugMode::None` is 0 and means normal shading; the octree raymarch view forces the raymarch path when selected.
- Views without meaning on a surface fall through to that surface's normal shading, so the same enum is safe to pass to every pipeline.
- `PrimaryMarchIterations` (64) is the last value before `Count`; it renders the split trace's recorded march-step count and is the only octree telemetry view that runs the split pair (see `vulkan/renderer/octree/`).
- Order and values must match `../../../shaders/includes/DebugModes.glsl` exactly.
