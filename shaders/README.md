# `shaders/`

GLSL sources for the engine. `make shaders` compiles every `.vert`, `.frag`, `.geom`, `.comp`, `.tesc` and `.tese` into `bin/shaders/<same path>.spv`, and the application loads the modules relative to the `bin/` working directory. The tree has two entry-point families that mirror the C++ side: `renderer/<subsystem>/` mirrors `src/render/scene/<subsystem>/`, while `computation/<subsystem>/` mirrors the renderer or service that dispatches the pass.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `renderer/` | Per-renderer shader stages, mirrored subsystem for subsystem by [`src/render/scene/`](../vulkan/renderer/); includes the shared fullscreen triangle in `renderer/Fullscreen.vert`. |
| `computation/` | Compute passes grouped for indirect culling, octree topology, particle physics, procedural materials, vegetation, video and wind, plus headless octree compressed-SDF probe/validation shaders. |
| `renderer/matrix/` | Matrix Digital Rain Sphere shaders: analytic sphere shell/source mask, upright instanced glyphs and alpha-tested glyph shadow depth pass (shared helpers in `includes/matrix/`). |
| `includes/` | Shared GLSL helpers: scene bindings (including the Surface Effects sidecar bindings 47/48), noise, SDF library, weather/sky, solid/vegetation shading, the Surface Effects mask/pattern/shading library (`includes/surfaceeffects/`) and octree raymarch bodies (including `includes/octree/SdfCompression.glsl` and `SurfaceEffectField.glsl`, plus `includes/matrix/` glyphs/rain/shadow helpers). |
| `ubo/` | std140 uniform-block structs, mirroring [`src/render/gpu/ubo/`](../vulkan/ubo/). |
| `ssbo/` | std430 storage-buffer element structs (`DrawCmd`, `Material`, `WaterParams`, `SurfaceEffectStackGpu`/`SurfaceEffectLayerGpu`) and raw tables (`SdfCompressionTable`, `Procedural*`, `SurfaceEffectStack.glsl`) used by the indirect culling pass and the scene bindings. |
| `src/core/types/` | Shared structs and enum ids for SDF scenes, smoke/bullets, water, materials and debug instances. |
| `RenderTargetsWidget.vert` / `.frag` | Fullscreen triangle and depth linearize/preview used by [`src/ui/widgets/RenderTargetsWidget.cpp`](../widgets/RenderTargetsWidget.cpp) (ImGui builds). |

## Notes

- `make shaders` invokes `glslc --target-env=vulkan1.3 -Ishaders/includes`, falling back to `glslangValidator`; the exact rules and the per-variant defines (`VEG_CAPTURE`, `SDF_VARIANT`, `OCTREE_NO_PROCEDURAL_SDF`, `OCTREE_SDF_COMPRESSION`) live in the [Makefile](../Makefile). Every `OctreeRaymarchShade*.frag.spv` target then passes through `scripts/optimize_shade_spirv.sh`, a conservative two-pass `spirv-opt` pipeline (no fragment-output pruning, function `OpName`s preserved) that shrinks the large octree solid-shading modules; the expanded Task 04 module still exceeds the RADV Mesa 25.2 ACO cold-compile allocator budget (see `docs/human_dermatological_pigmentation_model.tex`), and `glslc -O`/`-Os` trips an SSA-rewrite assertion on these modules.
- Includes are resolved relative to the including file, hence the `../../ubo/...` and `../ssbo/...` spellings. Every library file has an include guard.
- Shared struct headers document their byte offsets and name a CPU twin; both sides must stay in lockstep (the CPU side usually asserts the offsets with `static_assert`).
- `bin/shaders/` also receives generated variants with no same-named source, such as `renderer/sdf/SdfRendererSurface.frag`, `renderer/vegetation/ImpostorCapture.vert` and the octree `*Flat`/`*Compressed` variants (`renderer/octree/OctreeRaymarch*Flat.frag.spv`, `OctreeRaymarch*CompressedFlat.frag.spv`, `OctreeRaymarch*Compressed.frag.spv`). Compressed variants add `OCTREE_SDF_COMPRESSION=1`; `*CompressedFlat` also adds `OCTREE_NO_PROCEDURAL_SDF=1`.
- Pipeline placement is documented per folder; start with [`computation/`](computation/) and [`includes/`](includes/) for the pass and helper overviews.
