# `shaders/`

GLSL sources for the engine. `make shaders` compiles every `.vert`, `.frag`, `.geom`, `.comp`, `.tesc` and `.tese` into `bin/shaders/<same path>.spv`, and the application loads the modules relative to the `bin/` working directory. The tree has two entry-point families that mirror the C++ side: `renderer/<subsystem>/` mirrors `vulkan/renderer/<subsystem>/`, while `computation/<subsystem>/` mirrors the renderer or service that dispatches the pass.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `renderer/` | Per-renderer shader stages, mirrored subsystem for subsystem by [`vulkan/renderer/`](../vulkan/renderer/); includes the shared fullscreen triangle in `renderer/Fullscreen.vert`. |
| `computation/` | Compute passes: top-level `TextureMixer.comp` plus groups for indirect culling, octree topology, particle physics, vegetation, video and wind. |
| `includes/` | Shared GLSL helpers: scene bindings, noise, SDF library, sky, solid/vegetation shading, weather snow and octree raymarch bodies. |
| `ubo/` | std140 uniform-block structs, mirroring [`vulkan/ubo/`](../vulkan/ubo/). |
| `ssbo/` | std430 storage-buffer element structs (`DrawCmd`, `Material`, `WaterParams`) used by the indirect culling pass and the scene bindings. |
| `types/` | Shared structs and enum ids for SDF scenes, smoke/bullets, water, materials and debug instances. |
| `RenderTargetsWidget.vert` / `.frag` | Fullscreen triangle and depth linearize/preview used by [`widgets/RenderTargetsWidget.cpp`](../widgets/RenderTargetsWidget.cpp) (ImGui builds). |
| `TextureMixer.comp` | 16x16 compute that blends a primary and a secondary texture layer into a target layer; dispatched by [`services/TextureMixer.cpp`](../services/TextureMixer.cpp). |

## Notes

- `make shaders` invokes `glslc --target-env=vulkan1.3 -Ishaders/includes`, falling back to `glslangValidator`; the exact rules and the per-variant defines (`SOLID_NO_TESS`, `VEG_CAPTURE`, `SDF_VARIANT`) live in the [Makefile](../Makefile).
- Includes are resolved relative to the including file, hence the `../../ubo/...` and `../ssbo/...` spellings. Every library file has an include guard.
- Shared struct headers document their byte offsets and name a CPU twin; both sides must stay in lockstep (the CPU side usually asserts the offsets with `static_assert`).
- `bin/shaders/` also receives generated variants with no same-named source, such as `renderer/solid/SolidRendererNoTess.vert` and `renderer/sdf/SdfRendererSurface.frag`.
- Pipeline placement is documented per folder; start with [`computation/`](computation/) and [`includes/`](includes/) for the pass and helper overviews.
