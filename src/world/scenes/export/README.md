# `src/world/scenes/export/`

Plain-old-data metadata passed from the application to the offline Blender
exporter in `src/world/scenes/export/BlenderExport.hpp`. The structs carry options, SDF effect
instances and the final statistics; they contain no Vulkan or Blender types and
are safe for the headless server path.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Options.hpp` | Output path (`.glb` vs `.blend`), cancellation flag, water/grass toggles, vegetation placement limits, script/executable paths, light and camera metadata, triplanar settings. |
| `Extras.hpp` | Optional SDF effect input: primitive definitions, material descriptions and per-instance transforms; filled from the renderer's CPU-side SDF scene and empty in headless exports. |
| `SdfPrimitiveInfo.hpp` | One SDF primitive: type id and two `vec4` parameter blocks. |
| `SdfMaterialInfo.hpp` | SDF surface appearance: base colour, emission, roughness/metallic, opacity, terrain texture layer and tiling. |
| `SdfInstanceInfo.hpp` | One placed SDF effect: position, Euler rotation, scale/height/radius, intensity, seed and definition/material indices. |
| `Stats.hpp` | Export result and counters (layers, chunks, triangles/vertices, water, grass/SDF instances, materials, images) plus output/script/log paths, warning and success flag. |

## Notes

- `Options::cancel` is overwritten by `app::BlenderExportController` with its
  own atomic flag; the exporter polls it between chunks and layers.
- `Extras` is only needed for `sdf_gpu` effects (flames, smoke). Scene geometry,
  water, grass and trees are read directly from `Scene`.
- `Stats` is transferred once to the UI through
  `BlenderExportController::takeStatus()`; see
  [docs/specs/blender_export.md](../../docs/specs/blender_export.md) for the generated file
  set and the headless Blender step.

## Sidecar v2 compression block

`BlenderExport.cpp` writes sidecar version 2 with a `"compression"` object
carrying the active scene's `SdfCompressionConfig` fields and measured
`SdfCompressionStats` (enabled, algorithm, preset, quality/quantization/runtime/LOD limits, bytes,
ratio, templates/instances, errors). `scripts/blender/octree_import.py` parses
and validates this optional block, normalizes defaults for version-1 sidecars,
supports `--compression` / `--compression-preset` overrides and stores the
result on Blender scene custom properties (`sdf_compression_*`).
