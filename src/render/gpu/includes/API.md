# `src/render/gpu/includes/` API

Index of the shader-interface constant headers; this folder owns no headers or GPU state itself, only the two subfolders below.

## Classes

This folder declares no classes.

## Structs and enums

| Folder | API reference | Public types and constants |
|---|---|---|
| `debug/` | [`debug/API.md`](debug/API.md) | `enum class DebugMode : int` with `Count = 168`; `kDebugModeNames[]`; `debugModeFromInt(int)`; `isVirtualSdfDebugMode(int)`. |
| `shader/` | [`shader/API.md`](shader/API.md) | `ATTR_*` vertex-attribute locations, `VARY_*` inter-stage locations, `FRAG_OUT_*` attachment locations, `vk_layouts::defaultAttributes()`, `vk_layouts::defaultAttributesFiltered()`. |

Constants exposed by `shader/locations.hpp` (all `static constexpr uint32_t`):

| Group | Names and values |
|---|---|
| Vertex attributes | `ATTR_POS = 0`, `ATTR_COLOR = 1`, `ATTR_UV = 2`, `ATTR_NORMAL = 3`, `ATTR_BRUSH_INDEX = 4`, `ATTR_INSTANCE = 5`, `ATTR_HSV = 6`, `ATTR_VEG_AUX = 7`, `ATTR_VEG_NORMAL = 8`, `ATTR_TEXTURE_TYPE = 9` |
| Fragment outputs | `FRAG_OUT_COLOR = 0`, `FRAG_OUT_NORMAL = 1`, `FRAG_OUT_DEPTH = 2` |
| Inter-stage varyings | `VARY_SHARPNORMAL = 6`, `VARY_UV = 7`, `VARY_NORMAL = 8`, `VARY_POSWORLD = 9`, `VARY_BRUSHPATCH = 10`, `VARY_POSLIGHT = 11`, `VARY_PLANE_NORMAL = 12`, `VARY_FACE_NORMAL = 13`, `VARY_ROTFRAC = 14`, `VARY_LOCALNORMAL = 15`, `VARY_TEXWEIGHTS = 16`, `VARY_POSCLIP = 17`, `VARY_DEBUG = 18`, `VARY_TANGENTWS = 19`, `VARY_LOCALPOS = 20`, `VARY_SDF = 21`, `VARY_COLOR = 22`, `VARY_HSV = 23`, `VARY_TEXTURETYPE = 24` |

`debug/DebugMode.hpp` exposes the debug IDs `0..167` (`DebugMode::None` through `DebugMode::SurfaceEffectRayConsistency`, including the unified ray transport views 134..137, experimental SVSO views 138..147 and Surface Effects views 148..167) and the matching display strings; see [`debug/API.md`](debug/API.md) for the complete value list. `65..69` are the hierarchical material-mixing views (`MaterialGroup`, `GroupMixerMask`, `TerrainMixerMask`, `FinalBlendWeights`, `MaterialVariation`) and `70..75` the material-driven vegetation views (`VegetationGrassDensity`, `VegetationBushDensity`, `VegetationGroundDensity`, `VegetationTreeDensity`, `VegetationCanopy`, `VegetationType`); the shader constants are `DEBUG_MODE_*` in `../../shaders/includes/DebugModes.glsl`.

## Free functions

All free functions live in the subfolder APIs:

- `constexpr DebugMode debugModeFromInt(int value)` and `constexpr bool isVirtualSdfDebugMode(int value)` — [`debug/API.md`](debug/API.md).
- `std::vector<VkVertexInputAttributeDescription> vk_layouts::defaultAttributes()` and `vk_layouts::defaultAttributesFiltered(std::initializer_list<uint32_t> keepLocations)` — [`shader/API.md`](shader/API.md).

## Contracts

- Values are hand-mirrored to `../../shaders/includes/Locations.glsl` and `../../shaders/includes/DebugModes.glsl`; change both sides and rebuild shaders together.
- Vertex layouts are built from `offsetof(Vertex, ...)`, so packing changes in `Vertex` propagate automatically to the pipeline descriptions.
- `defaultAttributesFiltered()` exists to avoid the validation performance warning about attributes a vertex shader does not consume.
- Related APIs: [`debug/API.md`](debug/API.md), [`shader/API.md`](shader/API.md), [`../core/API.md`](../core/API.md), [`../../shaders/includes/README.md`](../../shaders/includes/README.md).
