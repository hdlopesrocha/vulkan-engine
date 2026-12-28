# Geological terrain formation and multi-scale refinement (Phase 2)

This specification defines the Phase 2 geological terrain formation layer built
on the Phase 1 environmental field architecture. The implementation report is
[`../reports/geological_terrain_formation.tex`](../reports/geological_terrain_formation.tex);
the broader architecture investigation is
[`../reports/geological_environmental_fields.tex`](../reports/geological_environmental_fields.tex)
and the Phase 1 evidence is
[`../reports/geological_environmental_fields_implementation.tex`](../reports/geological_environmental_fields_implementation.tex).
Source, tests and this specification are authoritative for current behavior.

## Scope and non-goals

Phase 2 adds a deterministic, scene-local, opt-in geological formation layer
that modifies the **final terrain heightfield** of either Open World generator
before the existing `TerrainColumnGrid` conservative slope envelope/SDF is
computed. It provides:

- coherent regional uplift/basin/mountain-system organization;
- major geological formations (mountain ridges, secondary ridges, valleys,
  escarpments/cliffs and eroded-profile shaping through strata terraces);
- medium geological detail and bounded fine rock/fracture/channel geometry;
- bounded bake-time bi-Lipschitz horizontal base-coordinate displacement;
- four ordered multi-scale frequency bands with explicit refinement and LOD
  detail limits;
- formation metadata integrated into the Phase 1 `EnvironmentalField`:
  formation class, layer id, formation/regional/ridge/valley/erosion
  influences, geological orientation and active refinement band;
- Open World settings/JSON codec/UI controls, an in-widget CPU debug map
  preview and an offline diagnostic map fixture;
- CPU contract tests and a benchmark against the original terrain.

It does **not** implement full hydraulic/thermal erosion simulation, drainage
networks, rivers, lakes, dynamic landslides/geological deformation, planetary
rendering, a new terrain generator/renderer/octree, material mixers, vegetation
placement or GPU field textures. The formation class is semantic geology and is
not coupled to `LandBrush` or renderer material/brush IDs.

## Code layout

| File | Role |
|---|---|
| `src/world/environment/GeologicalFormationConfig.hpp/.cpp` | Value config (11 controls), sanitize and nested JSON object codec. |
| `src/world/environment/GeologicalFormationClass.hpp/.cpp` | Semantic `GeologicalFormationClass` enum and names. |
| `src/world/environment/GeologicalFormationSample.hpp` | Compact value metadata (`formation`, layer id, influences, orientation, refinement band). |
| `src/world/environment/GeologicalFormation.hpp/.cpp` | Scene-local deterministic evaluator: horizontal warp, vertical formation offset and metadata; no globals. |
| `src/world/terrain/GeologicalTerrainSurface.hpp/.cpp` | `HeightFunction`/`SignedDistanceFunction` wrapper around the selected base surface; bakes final `TerrainColumnGrid`; disabled path forwards exactly. |
| `src/world/terrain/TerrainColumnGrid.hpp/.cpp` | Extended with `bakeFromHeights()` and `memoryBytes()`; existing bake/slope/SDF behavior unchanged. |
| `src/world/environment/EnvironmentFieldConfig.hpp/.cpp` | Embeds `GeologicalFormationConfig formation` and codec under `environmentField.geologicalFormation`. |
| `src/world/environment/EnvironmentFieldSample.hpp`, `EnvironmentProperty.hpp`, `EnvironmentalField.hpp/.cpp` | Phase 1 field extended with formation metadata properties and shared formation evaluator. |
| `src/world/scenes/components/OpenWorldTerrain.hpp` | Builds optional wrapper before live-layer mutation; supports `createGeologicalSurface()` and shares formation with the environmental field. |
| `src/ui/widgets/OpenWorldTerrainWidget.hpp/.cpp` | Formation controls and cached CPU debug-map preview/diagnostic readout. |

## Configuration

`GeologicalFormationConfig` is nested in `EnvironmentFieldConfig::formation` and
serialized as `terrainConfiguration.environmentField.geologicalFormation`.
Older JSON without the nested object keeps the disabled defaults.

| Field | Default | Sanitized range | Meaning |
|---|---:|---:|---|
| `enabled` | `false` | bool | Gates the formation wrapper. When false, `OpenWorldTerrain` constructs the exact base surface with no wrapper/grid allocation. |
| `intensity` | `1.0` | `[0, 2]` | Overall multiplier on vertical formation displacement. |
| `regionalStructureScaleMeters` | `4096` m | `[512, 16384]` m | Base regional wavelength; other bands are derived fractions with a grid-resolution floor. |
| `mountainFormationStrength` | `1.0` | `[0, 2]` | Strength of broad uplift/mountain systems and major/secondary ridges. |
| `ridgeDefinition` | `0.65` | `[0, 1]` | Ridge crest sharpness (exponent and amplitude shaping). |
| `valleyFormationStrength` | `0.85` | `[0, 2]` | Strength of basins, broad valleys, ravines and medium/fine channels. |
| `geologicalLayerInfluence` | `0.7` | `[0, 1]` | Influence of analytic strata terraces/cliffs and per-layer hardness shaping. |
| `fineDetailIntensity` | `0.4` | `[0, 1]` | Amplitude of the fine rock-fracture/channel surface band (geometry, not material bump). |
| `refinementLevel` | `4` | `[1, 4]` | Number of active frequency bands (1 regional .. 4 fine surface). |
| `lodDetailLimit` | `4` | `[1, 4]` | Cap on high-frequency bands; effective bands = `min(refinementLevel, lodDetailLimit)`. |
| `horizontalDisplacementMeters` | `32` m | `[0, 128]` m | Requested bake-time horizontal base-coordinate warp; further safety-limited by regional scale. |

`effectiveRefinementLevel()` returns `0` when disabled and otherwise
`min(refinementLevel, lodDetailLimit)` in `[1,4]`.

## Mathematical model

### Shared geological coordinates

For a sample point `(x,z)`, a slow strike field rotates coordinates into
along-strike `u` / across-strike `v` axes. A low-frequency seeded coordinate
warp (amplitude `0.08 * lambda0`) makes the structure organic. All noise fields
use deterministic seeded 2D gradient Perlin noise (`Perlin2D`, already shared
with Phase 1) with explicit per-channel seed offsets; no random device, time,
thread ID or pointer-derived state is used.

Band wavelengths are derived from `S = regionalStructureScaleMeters` and grid
step `d` (default 16 m) with monotonic separation and Nyquist floor:

```
lambda3 = max(S/64, 4d)      // fine surface structure; default 64 m
lambda2 = max(S/16, 2*lambda3) // medium detail; default 256 m
lambda1 = max(S/4, 2*lambda2)  // major formations; default 1024 m
lambda0 = max(S, 2*lambda1)    // regional structure; default 4096 m
```

Each band is evaluated only if the effective active band count includes it.

### Band 1 — regional structure (always active when enabled)

Two anisotropic low-frequency fields (`lambda0` along strike = 1.0, across
strike = 0.52; and `0.55*lambda0`) form `upliftSignal = 0.72*n1 + 0.28*n2`.
`upliftMask = smoothstep(0.02, 0.42, upliftSignal)` selects broad mountain
systems; `basinMask = smoothstep(0.03, 0.38, -upliftSignal)` selects broad
depressions. An anisotropic ridged field adds a broad ridge core inside the
mountain system; a second zero-crossing ridged field forms large valleys.
Offsets (metres):

```
band0 = intensity * (
  mountainFormationStrength * 150 * upliftMask * (0.55 + 0.45*regRidged)
- valleyFormationStrength * 85 * basinMask
- valleyFormationStrength * 38 * regionalValleyInfluence)
```

### Band 2 — major geological formations

Two anisotropic ridged fields at `lambda1` and `0.5*lambda1` are combined with
exponent `1 + 2.6*ridgeDefinition`, masked by uplift and reduced in basins/large
valleys. A `lambda1` valley-line field carves major valleys. An anisotropic
contour field with a narrow smoothstep transition produces escarpment/cliff
bands centered on the contour; its influence is masked by uplift and scaled by
layer influence. Escarpment step amplitude is 26 m requested scale; ridge
amplitude is 95 m * mountain strength when active; valley carve is 42 m *
valley strength.

### Band 3 — medium geological detail and strata terraces

Anisotropic secondary ridges at `lambda2` (20 m requested scale) and medium
valleys/ravines (13 m requested scale) are masked by the regional/uplift
structure. In `heightOffsetAt()` the pre-strata height `H_pre` also enters a
continuous analytic **strata terrace** function based on the Phase 1 bedding
normal `n_b` (from `beddingDipDegrees`/`beddingAzimuthDegrees`) and
`strataThicknessMeters = T`:

```
xi = (x*n_b.x + H_pre*n_b.y + z*n_b.z) / T
f  = xi - floor(xi)
q  = floor(xi) + smoothstep(0.32, 0.68, f)
deltaXi = q - xi
deltaH = deltaXi * (T / max(n_b.y, 0.25)) * layerInfluence
         * layerMask * (0.75 + 0.50*hardness) * intensity
```

`deltaH` is clamped to `[-T, T]`. `smoothstep` derivatives reduce height
gradient (benches) near layer boundaries and steepen it near layer mid-faces
(cliffs/risers). `hardness` uses the same seeded SplitMix64 layer hash as Phase
1; its discontinuity at a layer boundary multiplies `deltaXi = 0`, so the final
height is continuous. `layerMask` blends uplift/escarpment/basin masks. This is
a coherent differential-erosion-shaped profile approximation, not a mass-
conserving erosion simulation.

### Band 4 — fine surface structure

When enabled and `fineDetailIntensity > 0`, two anisotropic `lambda3` fields
form fine rock ridge/fracture and small channel terms (bounded to ~4.5--7 m
ridges and ~3--4.5 m channels before intensity scaling), masked by uplift and
ridge/escarpment influence and modulated by the erosion influence. Fine detail
changes height geometry only; it is deliberately separate from procedural
material bump/roughness shading.

### Formation metadata and classification

`GeologicalFormation::sample(x,z,surfaceHeight)` returns
`GeologicalFormationSample`:

- `formation` (`GeologicalFormationClass`): dominant coherent mask class:
  `Unknown` (disabled), `Lowland`, `Basin`, `MountainRange`, `RidgeBelt`,
  `Escarpment`, `Valley`, `StrataBench`. Classification uses basin, escarpment,
  major ridge, uplift, valley and layer masks in that priority; it is semantic
  geology, not a material/brush id.
- `geologicalLayerId`: `floor(xi) mod 16` from the same bedding coordinate,
  `[0,15]`, including negative layer indices (Euclidean wrap).
- `formationInfluence`: `[0,1]` overall structural influence.
- `regionalInfluence`, `ridgeInfluence`, `valleyInfluence`,
  `erosionInfluence`: `[0,1]` channel influences used by geometry, debug views
  and future consumers.
- `geologicalOrientation`: unit bedding/stratification normal from the Phase 1
  bedding controls.
- `refinementBand`: `0` disabled, otherwise highest spatial band active at the
  point (`1` regional through `4` fine), derived from the same masks/band
  influences. This is a debug/active-scale descriptor, not a separate field.

### Bake-time horizontal displacement and SDF safety

The horizontal warp `D(x,z)` is a smooth seeded 2D vector field at wavelength
`max(0.5*S, 8d)` with a smoothstep fade to zero over
`max(8d, 1.5*A/0.09375)` near all map edges (zero outside the map). The
requested amplitude is safety-clipped to

```
A_max = 0.20 * warpWavelength / 14
```

using an analytic gradient bound for normalized 2D gradient Perlin plus the
fade budget, keeping the map Jacobian contraction bound `alpha < 0.35`.
Finite-difference tests confirm the maximum sampled Jacobian is below 0.35.

The wrapper samples the selected base surface at
`(clamp(x + Dx), clamp(z + Dz))`, adds the vertical formation offset, clamps to
a 1 m interior margin of the map Y bounds, and bakes the final heights into one
`TerrainColumnGrid` using `bakeFromHeights()`. That recomputes the existing
conservative local slope envelope from the final heights, so the resulting
capped-heightfield SDF remains conservative at every octree LOD. The base
generators are never rewritten and do not evaluate formation code. Runtime 3D
domain warping/overhangs are not attempted; the single-valued heightfield and
conservative SDF contract are preserved, and horizontal displacement is applied
only as a bounded bake-time 2D base-coordinate warp. This is explicitly a
conservative alternative to bounded/runtime 3D geological displacement.

## Terrain integration and disabled path

`GeologicalTerrainSurface` implements `HeightFunction` and
`SignedDistanceFunction`:

- Disabled (`formation.enabled == false`): `getHeightAt()` and `distance()` forward
  bit-exactly to the wrapped generator; `check()`/`isContained()` forward too;
  no final grid is baked. `OpenWorldTerrain` bypasses even wrapper construction
  when disabled, so the legacy path has zero extra allocations/work.
- Enabled: constructor creates `GeologicalFormation`, bakes the final grid with
  parallel independent rows (deterministic per-sample math), and exposes
  `formation()`, `grid()`, `valid()`, `hasBakedGrid()`, `maxBakedSlope()` and
  `memoryBytes()`. Inside the map, `getHeightAt()` is the final grid bilinear
  height and `distance()` uses the final grid conservative capped distance.
  Outside the map, queries fall back to the evaluated final height and a
  conservative slope bound; the scene map box clips the terrain.
- `OpenWorldTerrain::loadScene()` constructs the selected base surface first,
  wraps it only when `environment.formation.enabled`, then builds the
  environmental field sharing `geologicalSurface->formation()` before any
  octree/layer mutation. Terrain stamping, water clipping and scene forest all
  use the same final wrapper surface. Both Classic fBM (`OpenWorldSurface`) and
  Fibonacci Curves (`FibonacciTerrainSurface`) use the identical wrapper and
  formation formula with no algorithm preference or hidden generator change.

## Multi-scale refinement and LOD integration

The four bands have distinct responsibilities (regional organization, major
geological formations, medium detail/strata terraces, fine bounded surface
structure) and strictly separated wavelengths (`lambda0..lambda3` with a `4d`
Nyquist floor). `refinementLevel` selects how many bands are evaluated;
`lodDetailLimit` caps the highest band allowed, so lowering either skips band
evaluation and reduces bake/sampling cost without changing lower-band results.
All bands are evaluated once into the final `TerrainColumnGrid`; the existing
octree and ray-marcher LOD architecture samples the same conservative SDF at
every cell size and never evaluates procedural geological frequencies at
runtime. Consequently distant LODs perform no fine-band runtime work, adjacent
octree cells/cubes share the same continuous final grid (no cracks/seams), and
coarse cells retain the large-scale identity through the SDF. `TerrainColumnGrid`
slope bounds are recomputed after all bands (including strata cliffs and horizontal
warp), preserving conservative stepping. The active-band metadata provides a
debug view of which scale is structurally active at a point.

## Phase 1 field integration

`EnvironmentFieldConfig` now embeds `formation`; `toJson()` emits
`geologicalFormation` inside the existing `environmentField` object.
`EnvironmentalField` optionally receives a shared
`std::shared_ptr<const GeologicalFormation>` (from the terrain wrapper), or
builds its own evaluator from the config/bounds/sample step when constructed
standalone.

New `EnvironmentProperty` bits extend `All` to `0x1FFFF` (bits 17..31 remain
reserved):

| Property bit | Sample fields populated | Height queries |
|---|---|---:|
| `FormationClass` (`1<<12`) | `geologicalFormation.formation` | 1 center height |
| `FormationStructure` (`1<<13`) | `formationInfluence`, `regionalInfluence`, `ridgeInfluence`, `valleyInfluence`, `erosionInfluence` | 1 |
| `GeologicalLayer` (`1<<14`) | `geologicalLayerId` | 1 |
| `GeologicalOrientation` (`1<<15`) | `geologicalOrientation` | 1 |
| `RefinementLevel` (`1<<16`) | `refinementBand` | 1 |
| existing `All` | all previous + all formation metadata | 9 (existing shared stencil) |

When formation is disabled, formation properties return neutral defaults
(`Unknown`, layer 0, zero influences, up orientation `(0,1,0)`, band 0) and the
Phase 1 classification/geometry/cache behavior is preserved. When enabled,
features such as `RockExposure` remain derived from the final terrain geometry
and Phase 1 bedding/hardness; formation metadata shares the final surface
height for layer evaluation. Unrequested fields remain default-initialized.
Phase 1 exact-point cache keys include the extended property mask and remain
result-neutral.

## Open World UI and diagnostics

`OpenWorldTerrainWidget` adds the **Geological Formation (Phase 2)** section:
enable, intensity, regional structure scale, mountain formation strength, ridge
definition, valley formation strength, geological layer influence, fine-detail
intensity, refinement level, LOD detail limit and horizontal displacement
controls, with current effective band display. Apply / Regenerate uses the
existing deferred snapshot/rebuild path; `SceneTab`/`LoadOptions` keep
formation settings scene-local and independent from Classic fBM/Fibonacci
blocks. The widget also provides:

- read-only diagnostic sample fields (formation class, layer id, active band,
  formation/region/ridge/valley/erosion influences and geological orientation);
- a cached CPU debug map preview (48x48 cells, regenerated on applied-field or
  channel change) with channels Formation Classification, Regional Structure,
  Ridge Influence, Valley Influence, Geological Layer, Erosion Influence and
  Refinement Band, drawn with existing ImGui draw lists (no GPU buffer or new
  render pass);
- the offline CPU fixture `tests/geological_formation_debug_maps.cpp`
  (`scripts/generate_geological_formation_maps.sh`) writing maps/summaries for
  both generators and refinement levels 1--4 under
  `logs/geological-terrain-formation/debug-maps/`.

## CPU/GPU boundary and performance approach

Phase 2 remains CPU-only. It adds no GPU texture, SSBO, descriptor, shader or
renderer pass; the conservative final SDF is stamped into the existing octree
table as before. `EnvironmentFieldConfig`, `GeologicalFormationConfig`,
`GeologicalFormationSample` and `EnvironmentFieldSample` remain compact
trivially copyable value types; the formation evaluator stores only small value
fields and is immutable/thread-safe after construction. Formation parameters,
metadata and eventual packed-field upload can be exposed to GPU consumers in a
later material/vegetation phase without changing the CPU terrain contract.

The benchmark (`scripts/bench_geological_terrain_formation.sh`) measures base
vs enabled construction, original vs formation-baked height/SDF sampling,
formation offset/metadata cost, refinement levels 1--4 and exact wrapper/grid/
formation memory on both generators; disabled formation adds no wrapper or
grid allocation.

## Tests and validation commands

- `scripts/test_geological_terrain_formation.sh`
  (`tests/geological_terrain_formation_test.cpp`): config/codec, sanitize,
  deterministic formation sampling/ranges/negative-large coordinates,
  bi-Lipschitz warp bound, neutral disabled path, bit-exact disabled base
  forwarding, property masks/query counts/shared metadata, all formation
  classes/refinement bands, refinement/lod-cap equivalence, continuity,
  coarse-scale identity, conservative SDF signs/gap/vertical sphere trace,
  default Classic + Fibonacci wrapper integration, settings/`LoadOptions`
  isolation and `OpenWorldTerrain::createGeologicalSurface`/
  `createEnvironmentField` sharing.
- `scripts/test_environment_field.sh` (Phase 1 regression) and
  `scripts/test_fibonacci_terrain.sh`, `scripts/test_open_world_sdf.sh`,
  `scripts/test_open_world_water.sh`, `scripts/test_scene_documents.sh` and
  other affected suites remain green.
- `scripts/bench_geological_terrain_formation.sh` (measurements under
  `logs/geological-terrain-formation/measurement/`).
- `scripts/generate_geological_formation_maps.sh` (maps under
  `logs/geological-terrain-formation/debug-maps/`).

## Known limitations

- Formation masks, strata terraces, escarpment contours and fine rock detail
  are deterministic landscape heuristics, not calibrated geology or a physical
  erosion solver; mass-balance/hydraulic/thermal erosion processes are out of
  scope.
- The 16 m default final grid resolves features down to ~4 cells (64 m
  wavelength); sub-grid cliffs/fractures are represented only as steep grid
  transitions or deferred to bounded material/detail phases, not true overhangs.
- Horizontal displacement is a safe bake-time 2D base-coordinate warp faded to
  zero at map edges; runtime 3D warping/overhang silhouettes are not supported
  without a new conservative SDF/displacement contract.
- No GPU field upload, material mapping, vegetation/water/drainage coupling or
  dynamic geological deformation is implemented in this phase.
- Detail level changes are scene rebuild settings (via Apply/Regenerate); the
  octree LOD itself does not switch geological frequency bands at runtime
  because all bands are baked into the shared conservative surface.
- Cross-platform transcendental math may differ by a few ULP; same-host
  repeated/parallel determinism is verified.
- Folder `README.md`/`API.md` files under `src/` were not edited because this
  task's documentation scope is confined to `docs/`.
