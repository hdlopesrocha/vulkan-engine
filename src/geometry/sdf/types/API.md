# `src/geometry/sdf/types/` API

Canonical std430-compatible SDF scene records, smoke/bullet state, CPU tuning structs and the CPU-side `SdfScene` builder that the renderer uploads verbatim.

## Classes

### `SdfScene` (`SdfScene.hpp`)
CPU scene builder owning the canonical GPU-layout vectors; namespace `sdf_gpu`.
- Type aliases: `using FlameAnchor = sdf_gpu::FlameAnchor; using FlameShape = sdf_gpu::FlameShape;`
- `uint32_t addDefinition(const SdfDefinition& d)`
- `uint32_t addMaterial(const SdfMaterial& m)`
- `uint32_t addGlyph(const SdfGlyphRecord& glyph)` — adds one unique-glyph record; add records before the `TextGlyph` instances that reference them so `computeInstanceBounds()` sees their local extents.
- `uint32_t addContainer(const glm::vec3& minp, const glm::vec3& maxp, glm::uvec3 res = glm::uvec3(8u, 8u, 8u), uint32_t flags = 0u)`
- `uint32_t addInstance(const SdfInstance& in)` — stores the instance and recomputes its world AABB immediately; the definition/material/glyph must already exist for an exact bound.
- `void clear()`
- Accessors: `const std::vector<SdfDefinition>& definitions() const`, `std::vector<SdfDefinition>& definitions()` (and the same const/non-const pair for `materials()`, `glyphs()`, `instances()`, `containers()`); `const std::vector<SdfGridCell>& cells() const`; `const std::vector<uint32_t>& indices() const`; `const std::shared_ptr<const SdfGlyphAtlas>& glyphAtlas() const`; `void setGlyphAtlas(std::shared_ptr<const SdfGlyphAtlas>)`.
- `void rebuild()` — refreshes every instance AABB and rebuilds container grids/cells and each `cellStart`.
- `BoundingBox computeInstanceBounds(const SdfInstance& in) const` — conservative world AABB for one instance. `Grass` uses its finite XZ footprint (`params0.x * radiusScale`) and height (`params0.y * heightScale`) with only `max(scale * 0.01, 1e-4)` padding (no generic noise inflation); `PitchGrass` uses its rectangular half extents `params0.x * radiusScale` (X), `params0.y * radiusScale` (Z) and `max(max(params0.z * heightScale, 0.02), 0.001)` (Y, covering the slab below local y=0) with the same small padding and no material turbulence inflation; `LeafCluster` covers the rigid wind lean up to `params1.x` radians with `half.x/z = rad + hh*sin(lean) + 0.05*rad`, `half.y = hh + 0.5*rad*sin(lean) + 0.05*hh`.
- `static SdfScene merge(const SdfScene& a, const SdfScene& b)` — concatenates with index remapping.
- `static SdfScene createSmokeBomb(const glm::vec3& center, float scale, float seed = 0.0f)` — one Smoke definition, one gray volumetric material, one container, one instance.
- `static SdfScene createFireFromAnchors(const std::vector<FlameAnchor>& anchors, const FlameShape& shape)` — tapered flames with auto-fit containers (~6 m cells); empty input yields no containers.
- `static glm::vec3 eulerAlignYToNormal(const glm::vec3& n)` — shortest-arc XYZ euler radians (order `R = Rx * Ry * Rz`) taking `+Y` to `n`.

### `SdfPitchGrass` (`SdfPitchGrass.hpp`)
CPU authoring, parameter packing, analytic-marking twin and scene builder for the dedicated football-pitch SDF grass primitive (`SdfPrimitiveType::PitchGrass = 14`).
- Constants: `kSlabThickness = 0.02f` m, `kSpotRadius = 0.15f` m, `kMaxBladesPerCell = 128`, `kMaxCurve = 0.22f`.
- `static SdfPitchGrassConfig configFromConfiguration(const geojson::Value& sceneConfiguration)` — parses `pitch` (`length`, `width`, `runOff`, `topY` -> `surfaceY` fallback) and `sceneConfiguration.pitchGrass` (`enabled`, dimensions, `surfaceY`, `baseLift`, blade length/width/thickness alias, `bladesPerCell`, `cellSize`, `coverage`, mowing stripe width/colours, `greenVariation`, `lineWidth`, `lineColor`, `lineWear`, `windMaxLean`, `windGain`, `lodNear`, `lodFar`, `boundsPadding`, `seed`, `turfRoughness`); missing block returns disabled defaults.
- `static void sanitize(SdfPitchGrassConfig&)` — clamps all fields into shader/quantisation ranges (including a minimum `cellSize` that keeps the conservative blade root inset positive).
- `static SdfDefinition makeDefinition(const SdfPitchGrassConfig&)` / `static SdfMaterial makeMaterial(const SdfPitchGrassConfig&)` — 48 B definition packing and material colour/roughness mapping.
- `static glm::vec4 packParams0(...)` / `packParams1(...)` — `params0 = (halfX, halfZ, maxBladeLength, cellSize)`, `params1.x = bladeRadiusMax`, `params1.yzw = bit-packed byte records` (blades/coverage/min length/width fractions; stripe width/green variation/line width/wear; wind lean/gain/LOD near/far).
- `static SdfPitchGrassConfig decodePacked(const SdfDefinition&)` — decodes the packed scalar fields back to quantised config values for parity tests.
- `static sdf_gpu::SdfScene buildScene(const SdfPitchGrassConfig&, float surfaceY)` — one PitchGrass definition/material/instance + tight single-cell container flagged `kSdfContainerFlagsText` (opaque tight container: skips smoke dither) at `surfaceY + baseLift`; disabled config returns an empty scene.
- `static float bladeDensityPerSquareMeter(const SdfPitchGrassConfig&)` — average blades/m² after ceil-fitting the cell grid (default 3072).
- `static float lineMask(float x, float z, const SdfPitchGrassConfig&)` — analytic football marking mask (0..1) in pitch-local metres, including soft paint edges and deterministic wear (CPU twin of `sdfPitchLineMask` in `SdfPitchGrass.glsl`).
- `static float stripeFactor(float x, ...)` / `static glm::vec3 stripeColor(float x, ...)` — alternating mowing bands along local X.

### `SdfPitchGrassConfig` (`SdfPitchGrassConfig.hpp`)
POD authoring block with defaults for the real 105 x 68 m football pitch: `enabled=false` (document block defaults true), `length=105`, `width=68`, `runOff=9`, `surfaceY=0.1`, `baseLift=0.006`, `bladeLengthMin/Max=0.025/0.045`, `bladeWidthMin/Max=0.003/0.005`, `bladesPerCell=48`, `cellSize=0.125`, `coverage=1`, `mowingStripeWidth=5.25`, `stripeColorLight/Dark`, `greenVariation=0.12`, `lineWidth=0.12`, `lineColor=(0.88,0.87,0.82)`, `lineWear=0.22`, `windMaxLean=0.10`, `windGain=0.025`, `lodNear=25`, `lodFar=90`, `boundsPadding=0.05`, `seed=20261221`, `turfRoughness=0.84`.

## Structs and enums

### Canonical GPU records (uploaded verbatim)

| Type | Header | Fields | Notes |
| --- | --- | --- | --- |
| `SdfInstance` | `SdfInstance.hpp` | `position`, `scale`, `rotation`, `heightScale`, `radiusScale`, `intensity`, `seed`, `defIdx`, `matIdx`, `containerIdx`, `glyphIdx`, `boundsMin`, `boundsMax` | 96 bytes; `rotation` is XYZ euler radians (`R = Rx*Ry*Rz`); `boundsMin/Max` are the precomputed rotated world AABB; `glyphIdx` selects a record for `TextGlyph` (fills std430 padding). |
| `SdfGlyphRecord` | `SdfGlyphRecord.hpp` | `atlasRect` (`vec4`), `localBounds` (`vec4`), `params` (`vec4`) | 48 bytes; `atlasRect` is `(u0,v0,u1,v1)`, `localBounds` covers the SDF padding, `params.x` is the distance range, `params.yz` are the tight outline half extents. |
| `SdfGlyphAtlas` | `SdfGlyphAtlas.hpp` | `width`, `height`, `pixels` (`uint16_t`), `revision` | CPU R16_UNORM atlas; row 0 is the local bottom row. The renderer uploads a slot when `revision` changes. |
| `SdfDefinition` | `SdfDefinition.hpp` | `params0` (`vec4`), `params1` (`vec4`), `prim`, `op`, `deformFlags`, `smoothK` | 48 bytes; `params0/params1` are tagged per-primitive parameter blocks selected by `prim`. |
| `SdfMaterial` | `SdfMaterial.hpp` | `baseColor`, `roughness`, `metallic`, `opacity`, `mode`, `emission`, `emissionIntensity`, `density`, `absorption`, `scattering`, `tempScale`, `noiseScale`, `turbulence`, `riseSpeed`, `textureLayer`, `textureTiling` | 96 bytes; `textureLayer < 0` keeps flat `baseColor`/`roughness` shading. `PitchGrass` reinterprets the unused surface fields: `baseColor.rgb` = light stripe green, `emission.rgb` = dark stripe green, `density/absorption/scattering` = line paint RGB, `roughness` = turf roughness; `turbulence` stays 0 so the fire/smoke skip radius is unaffected. |
| `SdfContainer` | `SdfContainer.hpp` | `boundsMin`, `boundsMax`, `resX`, `resY`, `resZ`, `cellStart`, `flags` | 48 bytes; uniform-grid broadphase; resolutions must be `> 0`; `flags` carries `kSdfContainerFlagsText` (skip the smoke march dither for opaque glyphs). |
| `SdfGridCell` | `SdfGridCell.hpp` | `offset`, `count` | 8 bytes; range in the global index buffer. |

### Enums (values mirror the GLSL twins)

| Type | Header | Values | Notes |
| --- | --- | --- | --- |
| `SdfPrimitiveType` | `SdfPrimitiveType.hpp` | `Sphere=0`, `Box=1`, `RoundedBox=2`, `Capsule=3`, `Cylinder=4`, `Cone=5`, `Torus=6`, `Plane=7`, `Flame=8`, `Smoke=9`, `Grass=11`, `TextGlyph=12`, `LeafCluster=13`, `PitchGrass=14` | `10` is retired; `Grass=11` is active as the wind-reactive SDF-repetition grass/flower/small-plant patch and `LeafCluster=13` is the wind-reactive repeated leaf crown (both evaluated by `shaders/includes/sdf/SdfVegetation.glsl` directly from `SdfRenderer.frag`; shader macro `SDF_PRIM_LEAF_CLUSTER 13u`). `PitchGrass=14` is the dedicated football-pitch turf (dense mown SDF blades + painted flat turf base with analytic markings, evaluated by `shaders/includes/sdf/SdfPitchGrass.glsl`; shader macro `SDF_PRIM_PITCH_GRASS 14u` defined there; CPU packing/bounds in `SdfPitchGrass.*` and `SdfScene.cpp`). `TextGlyph` samples the glyph atlas and extrudes along local Z. |
| `SdfOpType` | `SdfOpType.hpp` | `Union=0`, `Intersection=1`, `Subtraction=2`, `SmoothUnion=3`, `SmoothIntersection=4`, `SmoothSubtraction=5`, `Interpolation=6` | `Interpolation` blends `mix(accumulated, primitive, smoothK)` with `smoothK` clamped to `[0,1]`. |
| `SdfMaterialType` | `SdfMaterialType.hpp` | `Surface=0`, `Emissive=1`, `Volume=2`, `Transparent=3` | Shading mode. |
| `SdfDeformFlags` | `SdfDeformFlags.hpp` | `None=0`, `Noise=1<<0`, `Twist=1<<1`, `Bend=1<<2`, `Taper=1<<3`, `Repeat=1<<4` | Bit flags stored in `SdfDefinition::deformFlags`. |

### Smoke and bullet state

| Type | Header | Fields | Notes |
| --- | --- | --- | --- |
| `Smoke` | `Smoke.hpp` | `growthDuration`, `loopDuration`, `dissipation`, `noiseScale`, `noiseStrength`, `noiseWarp`, `wind`, `densityScale`, `tunnelStrength`, `tunnelFalloff`, `wakeStrength`, `wakeDissipation`, `wakeRadius`, `wakeExpansion`, `wakeLength`, `pressureRadius`, `pressureStrength`, `rippleAmp`, `rippleFreq`, `turbScale`, `turbStrength`, `turbSpeed`, `shadowSamples`, `shadowStrength`, `heatStrength`, `shape`, `smokeColor`, `goldDeep`, `goldSpecPower`, `goldBright`, `goldPatternScale`, `goldSpecStrength`, `goldFresnelBoost`, `goldWarmFloor`, `goldNormalDistort` | 176 bytes; `wind` is a local-frame `vec2`; `shape` 0 cloud / 1 sphere / 2 cube. |
| `Bullet` | `Bullet.hpp` | `start`, `radiusStart`, `velocity`, `pathLength`, `radiusEnd`, `loopDuration`, `intensity`, `phase` | 48 bytes; `start`/`velocity` are smoke-local; `intensity == 0` marks an empty slot. |
| `SmokeFragBullet` | `SmokeFragBullet.hpp` | `tuning` (Smoke), `bullets[8]`, `worldPos`, `worldScale`, `rotCol0`, `rotCol1`, `rotCol2`, `tracerActive`, `tracerSphere`, `tracerMeta` | 656 bytes; nested `set=1 binding=8` block; bullets/wind are packed in the instance's local frame. |
| `kSmokeMaxBullets` | `Bullet.hpp` | `inline constexpr uint32_t = 8u` | Bullet slot count. |

### CPU tuning and authoring (not uploaded)

| Type | Header | Fields | Notes |
| --- | --- | --- | --- |
| `SdfSmokeConfig` | `SdfSmokeConfig.hpp` | `enabled`, `pos`, `scale`, `shape`, `yawDeg`, `pitchDeg`, `rollDeg`, `seed`, `density`, `absorption`, `scattering`, `growthDuration`, `loopDuration`, `dissipation`, `noiseScale`, `noiseStrength`, `noiseWarp`, `windSpeed`, `windAngleDeg`, `densityScale`, `shadowSamples`, `shadowStrength`, `heatStrength`, `smokeColor`, `debugView` | Widget/renderer tuning; `shape` 0 cloud / 1 sphere / 2 cube / 3 fire. Default `enabled = false` (Main scene smoke-free; Animation Studio `effects.smoke.*` tracks / Bullet Animation preset enable it per sequence; the Raymarch widget remains an explicit manual override). |
| `SdfBulletConfig` | `SdfBulletConfig.hpp` | `radius`, `finalRadius`, `loopDuration`, `speed`, `length`, `angleDeg`, `autoFire`, `tunnelStrength`, `tunnelFalloff`, `wakeStrength`, `wakeRadius`, `wakeExpansion`, `wakeLength`, `wakeDissipation`, `pressureRadius`, `pressureStrength`, `rippleAmp`, `rippleFreq`, `turbScale`, `turbStrength`, `turbSpeed`, `goldDeep`, `goldBright`, `goldSpecPower`, `goldSpecStrength`, `goldFresnelBoost`, `goldWarmFloor`, `goldPatternScale`, `goldNormalDistort` | Defaults stamped into SSBO slots on fire; gold fields drive tracer shading. Default `autoFire = false` (Animation Studio `effects.bullet.*` tracks / Bullet Animation preset enable automatic rounds). |
| `SdfLavaConfig` | `SdfLavaConfig.hpp` | `density`, `scale`, `spikiness`, `tipRadius`, `baseRadius`, `height`, `spikeFreq`, `flameDensity` | Lava-anchored flame tuning. |
| `SdfEffectConfig` | `SdfEffectConfig.hpp` | `lava`, `smoke`, `bullet` | Whole-module aggregate owned by `SdfRenderer`. |
| `sdf_gpu::FlameAnchor` | `SdfFlameAnchor.hpp` | `pos`, `euler`, `scale`, `heightScale`, `seed`, `intensity` | CPU input to `createFireFromAnchors`; local `+Y` is the flame axis. |
| `sdf_gpu::FlameShape` | `SdfFlameShape.hpp` | `baseRadius`, `height`, `tipRadius`, `spikiness`, `spikeFreq`, `density` | Packed into a Flame `SdfDefinition`. |

### Diagnostics and proxy geometry

| Type | Header | Fields | Notes |
| --- | --- | --- | --- |
| `SdfStats` | `SdfStats.hpp` | `containerCount`, `definitionCount`, `materialCount`, `gridCellCount`, `lastDrawInstances`, `lastCellVisits`, `lastFragments`, `lastMarchSteps`, `lastCandidateEvals`, `lastHits`, `lavaAnchors`, `lavaChunks`, `textGlyphs` | CPU renderer diagnostics; GPU counters read back with 3-frame latency. |
| `SdfProfileCounters` | `SdfProfileCounters.hpp` | `rays`, `steps`, `cellVisits`, `candidates`, `hits`, `enabled` | 24 bytes; `set=1 binding=10`; shader only atomically increments when `enabled`. |
| `SdfProxyVertex` | `SdfProxyVertex.hpp` | `glm::vec3 position` | Unit-cube proxy vertex mapped onto a container AABB. |

## Free functions

None.

## Contracts

- Every GPU-layout record must match its GLSL declaration under `shaders/types/`; sizes and offsets are pinned with `static_assert` in the header, so changing a field, size or enum value requires updating the shader in the same change.
- `SdfScene` depends only on standard C++/GLM and `src/core/math/geometry/BoundingBox.hpp` — no Vulkan, `src/geometry/octree/Octree` or CPU primitive headers. `rebuild()` is the only required step after mutating scene vectors before upload; per-container membership is derived from `SdfInstance::containerIdx`.
- `merge()` concatenates glyph records and rebases `SdfInstance::glyphIdx` for `TextGlyph` instances. A merged scene carries one non-null glyph atlas; the text builder is the only producer.
- The `Sdf*Config` aggregates are plain tuning data, not uploaded state: the renderer packs them into the smoke/bullet buffers and rebuilds scenes from them.
- `SdfProfileCounters` requires fragment stores and atomics; the renderer enables it only when the device advertises both.
- Related: [../core/API.md](../core/API.md), [../../math/geometry/API.md](../../math/geometry/API.md), [../../services/API.md](../../services/API.md). Folder overview: [README.md](README.md).

### `ContourRainbowConfig` (`ContourRainbowConfig.hpp`)
POD shading config: `center`, `halfExtents`, `cornerRadius`, `hueOffsetDegrees`, `sourceBaseHueDegrees`, `brushSaturation`, `brushValue`, `impostorSaturation`, `impostorValue`, `quantizeToLattice`, `latticeCounts`, `latticeSpacing`, `latticeOrigin`, `latticeTranslate`, `latticeScale`, `latticeRotation`.
