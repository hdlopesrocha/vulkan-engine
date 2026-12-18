# `src/geometry/brushes/textureCoordinates/` API

Texture-coordinate painters passed to `Octree::apply`: each writes a `TextureType` and a `glm::vec2` of mapping data onto the octree node.

## Classes

All painters inherit `TextureCoordPainter` from `src/core/math/TextureCoordPainter.hpp`; see [src/core/math/API.md](../../math/API.md). The scale-carrying painters default to a UV scale of `0.01f`.

### `TriplanarMappingPainter` (`TriplanarMappingPainter.hpp`)

`TextureType::Triplanar`; the data carries the `(scaleU, scaleV)` applied to the weighted X/Y/Z world-space projection.
- `explicit TriplanarMappingPainter(glm::vec2 uvScale = glm::vec2(0.01f))` — projection scale.
- `TextureType textureType() const override` — returns `TextureType::Triplanar`.
- `glm::vec2 paintUV(const OctreeNode& o) const override` — returns the configured UV scale.

### `ProjectionXMappingPainter` (`ProjectionXMappingPainter.hpp`)

`TextureType::ProjectionX`; a single YZ-plane world projection with a UV scale.
- `explicit ProjectionXMappingPainter(glm::vec2 uvScale = glm::vec2(0.01f))` — projection scale.
- `TextureType textureType() const override` — returns `TextureType::ProjectionX`.
- `glm::vec2 paintUV(const OctreeNode& o) const override` — returns the configured UV scale.

### `ProjectionYMappingPainter` (`ProjectionYMappingPainter.hpp`)

`TextureType::ProjectionY`; a single XZ-plane world projection with a UV scale.
- `explicit ProjectionYMappingPainter(glm::vec2 uvScale = glm::vec2(0.01f))` — projection scale.
- `TextureType textureType() const override` — returns `TextureType::ProjectionY`.
- `glm::vec2 paintUV(const OctreeNode& o) const override` — returns the configured UV scale.

### `ProjectionZMappingPainter` (`ProjectionZMappingPainter.hpp`)

`TextureType::ProjectionZ`; a single XY-plane world projection with a UV scale.
- `explicit ProjectionZMappingPainter(glm::vec2 uvScale = glm::vec2(0.01f))` — projection scale.
- `TextureType textureType() const override` — returns `TextureType::ProjectionZ`.
- `glm::vec2 paintUV(const OctreeNode& o) const override` — returns the configured UV scale.

### `AngularMappingPainter` (`AngularMappingPainter.hpp`)

`TextureType::Angular`; spherical coordinates around the material's mapping origin, with tiling taken from `mappingOrigin.w`.
- `TextureType textureType() const override` — returns `TextureType::Angular`.
- `glm::vec2 paintUV(const OctreeNode& o) const override` — returns `(0, 0)`; tiling comes from the material origin.

## Contracts

- UVs are derived on the GPU from the world position for every mode here; the painter only selects the technique and its scale. The mapping enum and shader logic live in `src/core/math/TextureType.hpp` (see [src/core/math/API.md](../../math/API.md)) and `shaders/includes/TextureMapping.glsl`.
- `TextureType::Custom` exists in the enum for painter-authored per-vertex UVs but has no implementation in this folder.
- Keeping painter output and shader constants in sync matters: a changed enum or scale convention shifts every textured surface.
- See [../brush/API.md](../brush/API.md) for the material counterpart passed to the same `Octree::apply` call.
