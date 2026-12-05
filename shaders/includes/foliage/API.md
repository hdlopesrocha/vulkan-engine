# `shaders/includes/foliage/` API

Shared leaf-atlas and wind functions for the foliage stages.

## Constants

`LeafAtlas.glsl`:
- `FOLIAGE_ATLAS_COLUMNS 4`, `FOLIAGE_ATLAS_ROWS 2`,
  `FOLIAGE_ATLAS_CELL_SIZE 512`, `FOLIAGE_LEAF_TYPE_COUNT 6` — must match
  `models/tree/foliage/FoliageLeafType.hpp` and `FoliageRenderer`.
- `const vec2 FOLIAGE_UV_INSET = vec2(1.5 / 512.0)` — card UV inset.

`Wind.glsl`:
- `const float FOLIAGE_TWO_PI = 6.28318530718` — reserved for callers that
  want to wrap phases.

## Functions

### `LeafAtlas.glsl`

- `int foliageClampCell(int cell)` — clamps to `0 .. FOLIAGE_LEAF_TYPE_COUNT - 1`.
- `vec2 foliageCardUV(vec2 uv)` — clamps a card UV into the inset interior.
- `vec3 foliageLayerUV(vec2 cardUV, int cell)` — returns `(u, v, layer)` for
  `texture(sampler2DArray, ...)`; `layer` is the atlas cell.
- `vec3 foliagePackedAtlasUV(vec2 cardUV, int cell)` — equivalent packed-2D
  atlas coordinate (returns z = 0); kept for tools/tests that do not split the
  atlas into layers.

### `Wind.glsl`

- `vec3 foliageSafeNormalize(vec3 value, vec3 fallback)` — normalize with a
  finite fallback for zero-length input.
- `vec3 foliageWindDirection(float x, float z)` — flattens to XZ, normalizes,
  falls back to `+X`.
- `vec3 foliageSwayOffset(float size, float stiffness, float phase, float time,
  vec3 windDirection, float strength, float branchSway)` — whole-card sway in
  world units. `branchSway` is a card-size fraction; stiffness 1 gives no sway.
- `vec3 foliageFlutterOffset(vec2 quad, float size, float stiffness, float phase,
  float time, float frequency, float amplitude, float strength,
  vec3 windDirection, vec3 axisX, vec3 axisY, vec3 axisZ)` — per-corner bend in
  the card frame; amplitude is a card-size fraction and low stiffness flutters
  more.

## Push constants

`FoliageParams.glsl` declares the shared block, identical in both stages:

```
layout(push_constant) uniform FoliagePushConstants {
    vec4 wind;    // x=time, y=windX, z=windZ, w=strength
    vec4 flutter; // x=amplitude, y=frequency, z=branchSway, w=cullDistance
    vec4 render;  // x=alphaCutoff, yzw reserved
} pc;
```

## Contracts

- No bindings are declared in these files; the entry points own the set 0 scene
  UBO and set 1 atlas samplers.
- `foliageCardUV()` is idempotent and safe at UV borders.
- Wind functions are stateless and pure; time/strength must be supplied by the
  caller. With `strength == 0` both offsets return zero.
- Keep constants in lockstep with `models/tree/foliage/FoliageLeafType.hpp` (cell grid) and
  `FoliageRenderer::FoliagePushConstants` (block layout).
