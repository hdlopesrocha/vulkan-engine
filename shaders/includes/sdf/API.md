# `shaders/includes/sdf/` API

Generic SDF framework: primitive/operation umbrellas, model transforms, deformation noise, material/volume shading and the procedural smoke-bomb domain.

## Entry points / bindings

No stage entry point. The umbrellas only include their subfolders:

- `SdfPrimitives.glsl` → `primitives/Dispatcher.glsl`
- `SdfOps.glsl` → `operations/Combine.glsl`, `operations/Repeat.glsl`, `operations/EulerMat.glsl`

`SdfSmoke.glsl` declares the smoke state block (include exactly once per module; `SdfRenderer.frag` owns it):

```glsl
layout(std430, set = 1, binding = 8) readonly buffer SmokeBlock {
    SmokeFragBullet smokeGpu;
};
```

The generic SDF renderer's descriptor layout is declared by its own shaders: set 0 binding 0 camera `UniformObject`, set 1 bindings 0..5 scene SSBOs (instances, definitions, materials, containers, grid cells, grid indices), 6 params UBO, 7 scene depth, 8 smoke block, 9 water depth, 10 profile counters, 11 glyph records and 12 the R16 glyph SDF atlas. `TextGlyph.glsl` is included after those binding declarations and is called directly by `sdfEvalInstance()`, not through `sdfPrimitive()`.

## Functions

### `SdfPrimitives.glsl`

- `float sdfPrimitive(vec3 p, uint primType, vec4 p0, vec4 p1)` — dispatch over `SDF_PRIM_*`; unknown ids return `1e5` (empty space). `SDF_PRIM_TEXT_GLYPH`, `SDF_PRIM_GRASS`, `SDF_PRIM_LEAF_CLUSTER` and `SDF_PRIM_PITCH_GRASS` bypass this dispatcher and are evaluated directly by `sdfEvalInstance()` in `SdfRenderer.frag`.
- `float sdTextGlyph(vec3 p, SdfGlyphRecord rec, float halfDepth, vec3 axisScale, sampler2D atlas)` — atlas-backed text primitive (`primitives/TextGlyph.glsl`); returns a world-unit distance from the anisotropic 2D/Z terms.

### `SdfOps.glsl`

- `float sdfCombine(float a, float b, uint op, float k)` — dispatch over `SDF_OP_*`; unknown ids default to union.

### `SdfModel.glsl`

- `SdfModel sdfModelFromInstance(SdfInstance inst)` — builds translation/rotation/scale from `position`, `rotation`, `scale`, `radiusScale`, `heightScale`.
- `vec3 sdfModelToLocal(SdfModel m, vec3 wpos, out float outScale)` — world → local inverse TRS; `outScale` is the conservative min-axis local→world scale.
- `vec3 sdfModelDirToLocal(SdfModel m, vec3 wdir)` — rotate a world direction into the local frame (no translation).

### `SdfNoise.glsl`

- `uint sdfHashU(uvec3 u)` / `uint sdfHashU4(uvec4 u)` — integer hashes.
- `float sdfHash(vec3 p)` / `float sdfHash4(vec4 p)` — [0,1) noise hash.
- `float sdfNoise(vec3 p)` / `float sdfNoise4(vec4 p)` — value noise in [0,1].
- `float sdfFbmOct(vec3 p, int octaves)` / `float sdfFbmOct4(vec4 p, int octaves)` — normalized octave sums.
- `float sdfFlameDeform(vec3 p, float t, float seed, float turbulence, float rise)` — flame domain deformation.
- `float sdfFlameSpikes(vec3 q, float h, float seed, float freq, float amp)` — flame spike displacement.
- `vec3 sdfMod289(vec3 x)` / `vec4 sdfMod289(vec4 x)` — simplex helper.
- `vec4 sdfPermute(vec4 x)`, `vec4 sdfTaylorInvSqrt(vec4 r)` — simplex helpers.
- `float sdfCnoise(vec3 P)` — classic 3D simplex-style `cnoise` field.

### `SdfMaterial.glsl`

- `float sdfUnpackSmoothK(SdfDefinition def)` — returns `def.smoothK`.
- `vec3 sdfTemperatureColor(float t)` — black-body-ish ramp for `t` in [0,1].
- `vec4 sdfEvaluateVolume(float sdfDist, float height01, float noiseVal, SdfMaterial mat, float temperature)` — returns `(emission.rgb, density)`.

### `SdfVegetation.glsl`

Wind-reactive SDF-repetition vegetation primitives (`SDF_PRIM_GRASS` / `SDF_PRIM_LEAF_CLUSTER`). No descriptor bindings; the caller resolves the shared wind field (`windSVF`) and passes the resulting local wind direction/amplitude. Constants/self-contained helpers: `sdfVegHash1(float n)`, `sdfVegHash2(float n)`, `sdfVegHash3(float n)`, `sdfVegEllipsoid(vec3 p, vec3 r)`, `sdfVegRoundCone(vec3 p, vec3 a, vec3 b, float r1, float r2)`, `sdfVegTaper(...)`, `sdfVegBlade(...)`, `sdfVegLeanedUp(vec2 windDir, float lean)`, `sdfVegLeanPoint(vec3 q, vec2 windDir, float lean)`, `sdfVegFrame(vec3 up, out vec3 ux, out vec3 uz)`, `sdfVegGrassCell(...)`, `sdfVegCrownEnvelope(vec3 q, vec4 p0, float shapeId)`, `sdfVegLeafCell(...)`, `sdfVegSeasonTint(...)`, `sdfVegGrassColor(...)` and `sdfVegLeafColor(...)`.

- `float sdGrassPatch(vec3 p, vec4 p0, vec4 p1, float seed, float time, float lodT, vec2 windDir, float windAmp)` — finite patch (`p0.x` XZ half extent, `p0.y` max plant height, `p0.z` repetition cell size, `p0.w` coverage) evaluated one cell at a time over the patch grid, returning `min(cellPlant, cellBoundary)` as a conservative lower bound. Each cell deterministically selects empty, one of four meadow grass variants, a radial five-petal flower (`p1.z` flower probability) or a five-leaf broad-leaf rosette (`p1.w` small-plant probability). Uniform cell margin keeps cell walls out of the zero set; outside the patch footprint returns distance to the bounding rectangle plus margin. `p1.x` = max lean radians, `p1.y` = lean gain (radians per m/s).
- `float sdLeafCluster(vec3 q, vec4 p0, vec4 p1, float seed, float time, float lodT, float instWorldScale, vec2 windDir, float windAmp)` — tree-crown volume: `p0 = (radiusXZ, halfHeightY, leaf cell size, density)`, `p1 = (max lean radians, lean gain, leaf size, shapeId 0 ellipsoid / 1 cone)`. The crown leans rigidly into the local wind (distance-preserving), evaluates 3D repeated cells inside the local box, and fills each occupied cell with up to sixteen oriented leaf ellipsoids culled individually outside the crown envelope. It has no solid inner core. Beyond ~160 crown radii (`camScale`) the smooth conservative crown envelope is returned as the far-camera impostor; steps inside the leaf cloud are capped at `0.45 * cell`.
- `vec3 sdfVegGrassColor(vec3 qLocal, SdfDefinition def, SdfInstance inst, SdfMaterial mat, vec3 foliageTint, float foliageStrength)` / `vec3 sdfVegLeafColor(...)` — deterministic per-cell variant/flower/plant/leaf colours modulated by the shared seasonal foliage tint (`sdfVegSeasonTint`).

### `SdfPitchGrass.glsl`

Dedicated football-pitch SDF grass primitive (`SDF_PRIM_PITCH_GRASS = 14u`, macro defined here; no descriptor bindings; included directly by `SdfRenderer.frag` after `SdfVegetation.glsl`). Constants: `PITCH_GRASS_SLAB_THICKNESS = 0.02`, `PITCH_GRASS_SPOT_RADIUS = 0.15`, `PITCH_GRASS_MAX_CURVE = 0.22`.

- `PitchGrassParams pitchGrassParams(vec4 p0, vec4 p1)` — unpacks the 48 B definition packing: `p0 = (halfExtentX, halfExtentZ, maxBladeLength, cellSize)`, `p1.x = maxBladeRadius`, `p1.yzw = bit-packed byte records` (blades/coverage/min length/width fractions; stripe width/green variation/line width/wear; wind lean/gain/LOD near/far). CPU twin: `SdfPitchGrass`.
- `void sdfPitchGrassWind(vec4 p1, out float maxLean, out float gain)` — wind falloff scalars consumed by `sdfResolveVegetationWind()`.
- `float sdPitchGrassBase(vec3 p, float halfX, float halfZ)` — exact box distance to the thin flat turf slab whose top face is local `y=0`.
- `float sdfPitchTaper(vec3 p, vec3 a, vec3 b, float r0, float r1)` — capped tapered-segment conservative lower bound with clamped axis projection (authored blade length + rounded end cap, slope-corrected cone side).
- `float sdPitchBlade(vec3 p, vec3 root, vec3 up, float h, float radius, float tipFrac, float curve, vec2 bend)` — two-segment curved blade built from two `sdfPitchTaper` cones (root -> mid -> tip) with pointed tip radius `radius * tipFrac`.
- `float sdPitchGrassPatch(vec3 p, vec4 p0, vec4 p1, float seed, float time, float lodT, vec2 windDir, float windAmp)` — dense mown-turf field: rectangular cell repetition (`ceil` grid fit), per-cell deterministic low-discrepancy curved tapered SDF blades (up to 64/cell, 25-45 mm tall, 3-5 mm wide at the root) inscribed in each cell eroded by a uniform margin, plus the painted base slab. Returns `min(baseD, min(cellPlantD, neighbourBound))` with a cell-envelope early-out; outside the pitch rectangle returns the conservative slab+blades bounding-box distance. Distance LOD shrinks/fades individual blades smoothly between `lodNear` and `lodFar` and returns only the base slab beyond `lodFar`; wind lean and subtle time sway bend the blades.
- `float sdfPitchSegment2D(vec2 p, vec2 a, vec2 b)`, `float sdfPitchStripe(float x, float halfX, float stripeWidth)` — analytic line/stripe helpers.
- `float sdfPitchLineMask(float x, float z, PitchGrassParams pr, float seed)` — analytic football markings in pitch-local metres: touchlines, goal lines, halfway line, 9.15 m centre circle, centre/penalty spots (0.15 m radius), 16.5 x 40.32 m penalty areas, 5.5 x 18.32 m six-yard areas, 11 m penalty spots, 9.15 m penalty arcs outside the box and 1 m corner arcs, with a 4 mm soft edge and deterministic wear/grain (CPU twin `SdfPitchGrass::lineMask`).
- `vec3 sdfVegPitchGrassColor(vec3 qLocal, SdfDefinition def, SdfInstance inst, SdfMaterial mat, vec3 foliageTint, float foliageStrength, out float paintOut)` — mowing stripe colours (`mat.baseColor` light / `mat.emission` dark), coarse/fine green variation, root-to-tip gradient, seasonal tint on the green, then white line paint (`mat.density/absorption/scattering`) mixed by `sdfPitchLineMask`; `paintOut` drives the shader's roughness/specular paint mix.

### `SdfSmoke.glsl`

All points below are in the smoke instance's **local** frame; the module never transforms them.

- `vec3 smokeWorldToLocal(vec3 w)` — inverse transform packed in `smokeGpu`.
- `vec3 smokeDirToLocal(vec3 v)` — direction-only inverse transform, scaled like a point so ray parameters stay world distances.
- `float smokeLoopT(float time, float loopDur)` — `mod(time, max(loopDur, 1e-3))`.
- `float smokeShapeSDF(vec3 o, float r)` — cloud/sphere or cube shape at radius `r`.
- `float smokeShapeBand()` — density rim band (0.18 cloud, 0.06 solid shapes).
- `float smokeGrowthRadius(float shapeScale, float loopT, float growthDur)` — decelerating growth envelope.
- `float smokeEndFade(float loopT, float loopDur)` — seamless end-of-loop fade.
- `vec3 smokeDebugRamp(float v)` — blue→cyan→green→yellow→red debug ramp.
- `float smokeBulletRadius(Bullet bl, float s, float traveled, float age, Smoke t)` — wake-aged carve radius at path distance `s`.
- `SmokeBulletState smokeBulletState(Bullet bl, float time)` — per-bullet loop state.
- `float smokeTunnelCore(vec3 p, Bullet bl, SmokeBulletState st, Smoke t, float time)` — motion-blurred [0,1] bore core with refill fade.
- `vec3 smokeBulletSVF(vec3 p, float time, Smoke t, out float magOut)` — bullet drag velocity field; `magOut` is its magnitude.
- `SmokeBulletFX smokeBulletFX(vec3 p, float time, Smoke t)` — cheap geometry-only bullet response (no noise).
- `float smokeBaseDensity(vec3 o, float rNow, float shapeScale, vec3 windLocal, Smoke t, float time, float seed, float densityMul)` — layered base density.
- `SmokeSample smokeSampleDensity(vec3 p, float rNow, float shapeScale, vec3 windLocal, Smoke t, float time, float seed, float densityMul)` — full per-sample evaluation with debug metrics.
- `float smokeShadowDensity(vec3 p, float rNow, float shapeScale, vec3 windLocal, Smoke t, float time, float seed, float densityMul)` — density only, for the shadow march.
- `vec3 smokeShade(vec3 p, vec3 viewDir, float rNow, float shapeScale, vec3 windLocal, Smoke t, SdfMaterial mat, float time, float seed, float densityMul, vec3 sunDir, vec3 sunColor, float densS, float heatS, out float outTrans)` — lit smoke radiance; `outTrans` is the sample transmittance.
- `float smokeMarchSDF(vec3 q, SdfDefinition def, float time)` — marched smoke envelope SDF (growth applied).

## Types

No structs are declared here; the API consumes `SdfDefinition`, `SdfInstance`, `SdfMaterial`, `SdfModel`, `Bullet`, `Smoke`, `SmokeFragBullet`, `SmokeSample`, `SmokeBulletFX` and `SmokeBulletState` from [`../../types/`](../../types/API.md). `SDF_SMOKE_TAU` = 6.2831853 is the local constant.

## Contracts

- Every primitive follows `float sdfX(vec3 p, vec4 p0, vec4 p1)` and is evaluated in its own local frame; the evaluator applies `SdfModel` first. Parameter packing is documented in [`primitives/API.md`](primitives/API.md).
- Include order: `SdfOps.glsl` before `SdfModel.glsl` (`sdfEulerMat`); `SdfNoise.glsl` before `SdfSmoke.glsl`; `SdfPrimitives.glsl` / `SdfOps.glsl` before any evaluator. `SdfVegetation.glsl` is included directly by `SdfRenderer.frag` after `Perlin.glsl` and `Weather/WindField.glsl` (it uses `SdfDefinition`, `SdfInstance`, `SdfMaterial` and the caller-resolved wind parameters but declares no bindings); `SdfPitchGrass.glsl` follows it and reuses `sdfVegHash*`, `sdfVegLeanedUp` and `sdfVegSeasonTint` (its capped `sdPitchBlade` replaces the wild-grass infinite-line taper so mown blade lengths are finite).
- `SdfSmoke.glsl` requires the exact `SmokeBlock` layout and ownership (set 1 binding 8, declared once). Its functions read `smokeGpu` implicitly.
- `SdfMaterial`/`SdfDefinition`/`SdfInstance` layouts are canonical std430 records with CPU twins; do not reorder fields.
- Consumers: [`../../renderer/sdf/SdfRenderer.frag`](../../renderer/sdf/SdfRenderer.frag), [`../weather/Clouds.glsl`](../weather/Clouds.glsl), [`../brush/BrushSdf.glsl`](../brush/BrushSdf.glsl).
- Related API: [`primitives/API.md`](primitives/API.md), [`operations/API.md`](operations/API.md), [`effects/API.md`](effects/API.md), [`../../types/API.md`](../../types/API.md), [`../noise/API.md`](../noise/API.md), [`../../renderer/sdf/API.md`](../../renderer/sdf/API.md).
