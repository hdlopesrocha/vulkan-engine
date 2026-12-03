# `vulkan/renderer/sdf/`

Generic GPU-driven SDF renderer, independent of the terrain octree. Each SDF container is a proxy-cube instanced draw; the fragment shader traverses the container's SDF definitions, materials and spatial grid for the surface, volume, emissive and transparent modes. It renders into its own per-frame color+depth targets, which the post-process composite layers over the scene. Procedural fire is the first consumer.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SdfRenderer.hpp`, `.cpp` | Scene upload, per-frame slot buffers, descriptor sets, proxy-cube draw, cull preparation and profile passes, plus offscreen target management; owns the generic and surface-only fragment pipeline variants. |
| `SdfRendererTypes.hpp` | `SdfFrameSlot`: the Vulkan buffer handles (staging and device-local twins) for one frame slot. |

## Notes

- All march inputs are frame-slot local, so rewriting scene buffers for frame N cannot race draws still reading slots N-1/N-2. Large arrays are staged to device-local copies; only the small params/smoke blocks stay host-visible.
- GPU-layout structs live in `../../../sdf/types/` and mirror `../../../shaders/types/`; the renderer uploads them without conversion.
- Two fragment pipelines share the vertex module, descriptor layout and pipeline layout: the generic `SdfRenderer.frag` and the surface variant (`SdfRendererSurface.frag`, compiled with `-DSDF_VARIANT=1`). Surface/Transparent modes use the variant when available.
- Shaders: `../../../shaders/renderer/sdf/SdfRenderer.vert`, `.frag`; grid and scene helpers under `../../../shaders/includes/sdf/`.
