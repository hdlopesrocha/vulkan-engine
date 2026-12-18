# `src/render/gpu/includes/`

C++ shader-interface constants shared with GLSL. Nothing here allocates or owns GPU state; the headers pin numeric values that the vertex shaders, fragment shaders and pipeline creation code must agree on. The GLSL counterparts live in `../../shaders/includes/` and are included by name from both renderer and compute shaders.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| [`debug/`](debug/README.md) | `DebugMode` enum shared by the settings UI and the shading dispatch, including the material-mixing views 65–69 and the material-driven vegetation views 70–75. |
| [`shader/`](shader/README.md) | Attribute/varying/fragment-output locations and Vulkan vertex-input attribute descriptions derived from `src/core/math/geometry/Vertex.hpp`. |

## Notes

- Values are hand-mirrored to `shaders/includes/Locations.glsl` and `shaders/includes/DebugModes.glsl`; change both sides and rebuild shaders together.
- Vertex layouts are built from `offsetof(Vertex, ...)`, so packing changes in `Vertex` propagate automatically to the pipeline descriptions.
- `defaultAttributesFiltered()` exists to avoid validation warnings on variants whose vertex shader does not consume every default attribute.
