# `vulkan/includes/shader/` API

Shader location constants and the Vulkan vertex-input descriptions derived from `Vertex`.

## Classes

This folder declares no classes.

## Structs and enums

This folder declares no structs or enums; it exposes constants and functions.

Constants in `locations.hpp` (all `static constexpr uint32_t`):

| Group | Values |
|---|---|
| Vertex attributes | `ATTR_POS = 0`; `ATTR_COLOR = 1`; `ATTR_UV = 2`; `ATTR_NORMAL = 3`; `ATTR_BRUSH_INDEX = 4`; `ATTR_INSTANCE = 5`; `ATTR_HSV = 6`; `ATTR_VEG_AUX = 7`; `ATTR_VEG_NORMAL = 8`; `ATTR_TEXTURE_TYPE = 9` |
| Fragment outputs | `FRAG_OUT_COLOR = 0`; `FRAG_OUT_NORMAL = 1`; `FRAG_OUT_DEPTH = 2` |
| Inter-stage varyings | `VARY_SHARPNORMAL = 6`; `VARY_UV = 7`; `VARY_NORMAL = 8`; `VARY_POSWORLD = 9`; `VARY_BRUSHPATCH = 10`; `VARY_POSLIGHT = 11`; `VARY_PLANE_NORMAL = 12`; `VARY_FACE_NORMAL = 13`; `VARY_ROTFRAC = 14`; `VARY_LOCALNORMAL = 15`; `VARY_TEXWEIGHTS = 16`; `VARY_POSCLIP = 17`; `VARY_DEBUG = 18`; `VARY_TANGENTWS = 19`; `VARY_LOCALPOS = 20`; `VARY_SDF = 21`; `VARY_COLOR = 22`; `VARY_HSV = 23`; `VARY_TEXTURETYPE = 24` |

## Free functions

Functions in `namespace vk_layouts` (`vertex_layouts.hpp`):

- `std::vector<VkVertexInputAttributeDescription> defaultAttributes()` — returns the full binding-0 attribute set: `ATTR_POS` (`R32G32B32_SFLOAT`, `offsetof(Vertex, position)`), `ATTR_COLOR` (`R32G32B32_SFLOAT`, `color`), `ATTR_UV` (`R32G32_SFLOAT`, `texCoord`), `ATTR_NORMAL` (`R32G32B32_SFLOAT`, `normal`), `ATTR_BRUSH_INDEX` (`R32_SINT`, `brushIndex`), `ATTR_TEXTURE_TYPE` (`R32_SINT`, `textureType`), `ATTR_HSV` (`R32G32B32_SFLOAT`, `hsv`).
- `std::vector<VkVertexInputAttributeDescription> defaultAttributesFiltered(std::initializer_list<uint32_t> keepLocations)` — returns the subset of `defaultAttributes()` whose locations are listed in `keepLocations`, preserving the original order.

## Contracts

- Values must match `../../../shaders/includes/Locations.glsl`; the GLSL header is included by renderer and compute shaders.
- `vertex_layouts.hpp` depends on `Vertex` from `../../../math/geometry/Vertex.hpp`; a field reorder changes the generated `VkVertexInputAttributeDescription` offsets automatically.
- Filtered layouts exist to avoid the validation performance warning about attributes a vertex shader does not consume.
- `ATTR_INSTANCE`, `ATTR_VEG_AUX` and `ATTR_VEG_NORMAL` are supplied by the vegetation instance/aux buffers rather than by `defaultAttributes()`.
- Related APIs: [`../API.md`](../API.md), [`../debug/API.md`](../debug/API.md), [`../../core/API.md`](../../core/API.md), [`../../../shaders/includes/README.md`](../../../shaders/includes/README.md).
