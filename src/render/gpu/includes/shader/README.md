# `vulkan/includes/shader/`

Shader-interface constants and Vulkan vertex-input descriptions. The headers give pipeline creation and C++ geometry code the same attribute, varying and fragment-output indices the GLSL shaders use, so locations are never duplicated as literals in renderers.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `locations.hpp` | `ATTR_*` vertex attribute locations, `VARY_*` inter-stage indices and `FRAG_OUT_*` attachment locations. |
| `vertex_layouts.hpp` | `vk_layouts::defaultAttributes()` built from `offsetof(Vertex, ...)`, plus `defaultAttributesFiltered()` for variants that consume only a subset. |

## Notes

- Must match `../../../shaders/includes/Locations.glsl`; the GLSL header is included by renderer and compute shaders.
- `vertex_layouts.hpp` depends on `Vertex` from `src/core/math/geometry/Vertex.hpp`, so a field reorder changes the generated `VkVertexInputAttributeDescription` offsets automatically.
- Filtered layouts exist to avoid the validation performance warning about attributes the vertex shader does not consume.
