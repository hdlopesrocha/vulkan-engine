# `shaders/includes/solid/` API

Terrain-pipeline stage bodies and shading helpers shared by the tessellated solid path and the octree raymarch shading body.

## Entry points / bindings

- `SolidTesc.glsl` defines the tessellation control stage `void main()` and its `layout(vertices = 3) out`. It is included by [`../../renderer/solid/SolidRenderer.tesc`](../../renderer/solid/SolidRenderer.tesc).
- `SolidTese.glsl` defines the tessellation evaluation stage `void main()` and its `layout(triangles, equal_spacing, cw) in`. It is included by [`../../renderer/solid/SolidRenderer.tese`](../../renderer/solid/SolidRenderer.tese).
- `SolidSurface.glsl` defines `void shadeSolidSurface(vec3 geomNormalOverride)`, which writes the global `outColor`; it is not an entry point by itself.

Required before inclusion:

| File | Requirements |
|------|--------------|
| `SolidTesc.glsl` | `ubo`, `Locations.glsl`, `materials[]` / `materialNamed()` |
| `SolidTese.glsl` | `ubo`, `Locations.glsl`, `Textures.glsl`, `Common.glsl`, `Displacement.glsl`; `SHADOW_PASS` selects the depth-only interface |
| `SolidSurface.glsl` | `ubo`, textures, the solid varyings (`fragUV`, `fragNormal`, `fragPosWorld`, `fragTexIndices`, `fragTextureTypes`, `fragTexWeights`, `fragHSV`), `solidShadowTrace()`, triplanar helpers, `brush` (set 1 binding 0), `outColor`, `fragSdfAO`, optional `fragSnowCoverage` |
| `Displacement.glsl` | `materials[]`, `TextureMapping.glsl`, `ubo` |
| `Triplanar.glsl` | `materials[]`, `Textures.glsl`, `ubo` |
| `TangentBasis.glsl` | none |

## Functions

### Tessellation stages

- `float computeEdgeTess(vec3 a, vec3 b, int brushA, int brushB)` — per-edge tessellation level from distance and the deterministic lower brush index; symmetric for adjacent patches.
- `void main()` — `SolidTesc.glsl`: passes varyings through, compresses the three brush indices to up to three unique slots, writes per-edge/inside tess levels.
- `void main()` — `SolidTese.glsl`: barycentric interpolation, material displacement, world position/normal/UV and the fragment varyings (or `VARY_POSWORLD` only under `SHADOW_PASS`).

### Surface shading

- `void shadeSolidSurface(vec3 geomNormalOverride)` — full terrain shading into `outColor`: material blend, triplanar/projection sampling, dynamic snow (Snow_001 triplanar albedo/normal/roughness/AO), direct light, SDF/cloud shadows, debug views. A zero `geomNormalOverride` derives the geometric normal by screen-space derivatives (raymarch parity).
- `vec3 applyDisplacement(vec3 localPos, vec3 localNormal, vec3 worldPos, vec3 worldNormal, vec2 uv, ivec3 texIndices, ivec3 texTypes, vec3 weights)` — height-map displacement for the three patch corners, returns the displaced position.
- `float materialDisplacementLod(int texIndex, int texType, vec2 uv, vec3 worldPos, vec3 worldNormal)` — explicit-LOD displacement height used outside the raster stage.

### Triplanar sampling (`Triplanar.glsl`)

- `void computeTriplanarUVs(in vec3 fragPosWorld, in vec3 geomN, in vec2 scale, out vec2 uvX, out vec2 uvY, out vec2 uvZ)` — projection UVs for the three axes.
- `vec3 computeTriplanarAlbedoUVs(in vec3 triW, in int brushIndex, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — blended albedo.
- `vec3 sampleNormalTexel(vec2 uv, int brushIndex)` — one normal-map fetch.
- `vec3 transformProjectionNormal(vec3 nSample, vec3 surfaceN)` — projection normal → world.
- `vec3 computeProjectionNormal(vec2 uv, int brushIndex, vec3 surfaceN)` — fetch + transform for one projection.
- `vec3 computeTriplanarNormalBlended(in vec3 triW, in int brushIndex, in vec3 surfaceN, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — whiteout-blended triplanar normal.
- `float computeTriplanarRoughnessDominant(in vec3 triW, in int brushIndex, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — roughness of the dominant axis.
- `float computeTriplanarAODominant(in vec3 triW, in int brushIndex, in vec2 uvX, in vec2 uvY, in vec2 uvZ)` — AO of the dominant axis.

### Normal conventions (`TangentBasis.glsl`)

- `vec3 applyNormalConvention(in vec3 n, in vec4 normalParams)` — applies `flipNormalY` (`normalParams.x`) and `swapNormalXZ` (`normalParams.y`).

## Types

None. The stage interfaces use the location constants from [`../Locations.glsl`](../Locations.glsl); materials/water parameters use [`../../ssbo/API.md`](../../ssbo/API.md) and [`../../types/API.md`](../../types/API.md).

## Contracts

- `SolidTesc.glsl` must see `SceneBindings.glsl` and `Locations.glsl`; it declares the `vertices = 3` layout itself. `SolidTese.glsl` must see `Textures.glsl`, `Common.glsl` and `Displacement.glsl`; it declares the `triangles` layout itself.
- `shadeSolidSurface()` requires the caller's varyings, `ubo`, textures, `solidShadowTrace()` and the triplanar helpers in scope. It writes `outColor` and can return early for debug views.
- Raster and octree paths must evaluate the same displacement: the TES applies `(height - 0.5) * tessHeightScale`; `materialDisplacementLod()` is the explicit-LOD twin used where implicit derivatives are invalid.
- `Triplanar.glsl` UV math must match [`../Common.glsl`](../Common.glsl) (`sampleHeightTriplanarW`) so height and albedo align.
- Related API: [`../API.md`](../API.md), [`../octree/API.md`](../octree/API.md), [`../brush/API.md`](../brush/API.md), [`../../ssbo/API.md`](../../ssbo/API.md).
