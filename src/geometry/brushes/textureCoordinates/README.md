# `src/geometry/brushes/textureCoordinates/`

Texture-coordinate painters passed to `Octree::apply`. Each painter writes a
`TextureType` and a `glm::vec2` of mapping data onto the octree node; the
topology pass copies both into the GPU vertex payload.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `TriplanarMappingPainter.hpp` / `.cpp` | `TextureType::Triplanar`; carries the `(scaleU, scaleV)` applied to the weighted X/Y/Z world-space projection. |
| `ProjectionXMappingPainter.hpp` / `.cpp` | `TextureType::ProjectionX`; single YZ-plane world projection with a UV scale. |
| `ProjectionYMappingPainter.hpp` / `.cpp` | `TextureType::ProjectionY`; single XZ-plane world projection with a UV scale. |
| `ProjectionZMappingPainter.hpp` / `.cpp` | `TextureType::ProjectionZ`; single XY-plane world projection with a UV scale. |
| `AngularMappingPainter.hpp` / `.cpp` | `TextureType::Angular`; spherical coordinates around the material's mapping origin, so the node data is `(0, 0)` and tiling comes from `mappingOrigin.w`. |

## Notes

- All painters inherit `TextureCoordPainter` from `src/core/math/TextureCoordPainter.hpp`; the scale-carrying painters take a UV scale (default `0.01`).
- UVs are derived on the GPU from the world position for every mode here; the painter only selects the technique and its scale. The mapping enum and shader logic live in `src/core/math/TextureType.hpp` and `shaders/includes/TextureMapping.glsl`.
- `TextureType::Custom` exists in the enum for painter-authored per-vertex UVs but has no implementation in this folder.
- Keeping painter output and shader constants in sync matters: a changed enum or scale convention shifts every textured surface.
