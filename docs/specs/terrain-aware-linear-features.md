# Terrain-aware linear features: roads, paths and reusable landscape linear features (Phase 4)

This specification defines the Phase 4 scene-local terrain-aware linear feature
contract for Open World scenes. It builds on the Phase 1/2
`EnvironmentalField`/formation system and the Phase 3 vegetation density field.
Implementation and dated evidence are in
[`../reports/terrain_aware_linear_features.tex`](../reports/terrain_aware_linear_features.tex);
source, tests, scripts and this specification are authoritative for live
behaviour.

## Scope

Implemented:

- a reusable, one-public-type-per-header module under `src/world/linear/` with
  data-driven road/path types, shared style controls, variable-width
  Catmull-Rom/Hermite curves, arc-length frames, vertical profiles and optional
  cut/fill terrain adaptation;
- deterministic route suitability and bounded A* route generation over the
  existing `EnvironmentalField`, distinguishing hard water/slope/grade
  constraints from soft slope, curvature/ridge/valley, geology, rock exposure,
  moisture, elevation and corridor costs;
- separate original terrain, desired target, adapted road surface and cut/fill
  delta layers with grade-limit projection, cut/fill bounds, camber and signed
  curvature-responsive banking;
- a conservative `RoadModifiedTerrainSurface` wrapping the selected
  Classic/Fibonacci (and optional geological formation) surface with one final
  `TerrainColumnGrid`, recomputed conservative slope envelope and conservative
  SDF contract, plus spatially limited incremental updates;
- material integration through the existing `PaintSignedDistanceOperation` and
  a `RoadPaintBrush` that paints existing `SceneMaterialTable` indices with
  geology/soil/rock-exposure adaptation and smooth shoulder transitions; no new
  material mixer, shader material system or texture array;
- curved, natural-edge vegetation clearance integrated into the existing
  `VegetationDensityField` and the existing tree/grass placement gaps;
- deterministic authored and procedurally generated routes, Open World
  scene-local settings/codec, widget editing/route-generation/profile/debug
  controls, a seven-channel CPU debug preview, offline maps for both terrain
  generators, CPU tests and a benchmark;
- disabled-by-default parity: disabling the block builds no network, wrapper,
  paint pass or clearance; existing scenes keep their original terrain, SDF,
  materials and vegetation behaviour.

Explicitly excluded: traffic/vehicles, AI navigation, complete transport-network
planning, bridges/tunnels/railways engineering systems, full hydrology/erosion,
landslides, planetary planning, and replacement terrain/octree/renderer/
material-mixer/vegetation-renderer systems. No new SDF primitive, QEF,
Marching Cubes, Dual Contouring or Surface Nets stage is added.

## Module and ownership

All new public types follow the one-public-type-per-header rule:

| File | Public type / role |
|---|---|
| `LinearFeatureType.hpp/.cpp` | `LinearFeatureType` enum (`MainRoad`, `SecondaryRoad`, `RuralRoad`, `WalkingPath`, `HikingTrail`, `DirtTrack`, `Count`), names and road classification. |
| `LinearFeatureSurface.hpp/.cpp` | `LinearFeatureSurface` enum (`Asphalt`, `Gravel`, `CompactedEarth`, `Dirt`, `Stone`, `NaturalTrail`, `Count`) and names. |
| `LinearFeatureStyle.hpp/.cpp` | Shared `LinearFeatureStyle` cross-section/profile/adaptation/clearance/material controls, `sanitize()` and `defaultLinearFeatureStyle()`. |
| `LinearFeatureControlPoint.hpp` | `LinearFeatureControlPoint` POD (XZ position, optional width override, `up` hint, optional elevation constraint). |
| `LinearFeature.hpp/.cpp` | `LinearFeature` (stable id, name, type, ordered control points, style, `generated` flag) and idempotent `sanitize()`. |
| `LinearRouteRequest.hpp/.cpp` | `LinearRouteRequest` endpoints/type/seed/bounds, hard-constraint thresholds, soft weights, simplification/smoothing and `sanitize()`. |
| `LinearFeatureConfig.hpp/.cpp` | Scene-local `LinearFeatureConfig` (enable flags, grid/paint steps, seed, authored `features`, `routeRequests`) and `terrainConfiguration.linearFeatures` JSON codec. |
| `LinearFeatureFrame.hpp` | Horizontal `LinearFeatureFrame` (position, tangent, lateral, up hint, width, arc length). |
| `LinearFeatureCurve.hpp/.cpp` | Variable-width Catmull-Rom/Hermite curve, arc-length resampling/support table, closest point, curvature and stable frames. |
| `LinearFeatureProfilePoint.hpp` | One profile sample's terrain/desired/adapted/cut-fill/grade layers. |
| `LinearFeatureVerticalProfile.hpp/.cpp` | Deterministic grade/cut-fill-bounded vertical profile builder and layer sampler. |
| `LinearFeatureHit.hpp` | World-space query result separating road-surface elevation and cut/fill delta. |
| `LinearFeatureSample.hpp` | Final 3D orthonormal frame and profile layers at one arc length. |
| `LinearRouteCellSample.hpp` | Per-cell route suitability/hard-constraint sample. |
| `LinearRouteResult.hpp` | Planner success/violation flag, cost, expanded count, raw path and editable control points. |
| `LinearRoutePlanner.hpp/.cpp` | `evaluateCell()`, bounded deterministic `plan()` and `resolveRequests()`. |
| `LinearFeatureNetwork.hpp/.cpp` | Immutable world-space network owning curves/profiles/spatial bins, nearest hit/sample/height-delta/clearance queries, conservative influence bounds, memory accounting and `withUpdatedFeature()`. |
| `LinearFeatureMaterialResolver.hpp/.cpp` | Maps surfaces/shoulders + optional `EnvironmentFieldSample` + seed to existing scene material indices. |
| `RoadPaintBrush.hpp/.cpp` | `BrushPainter` adapter painting existing road/shoulder material indices while delegating outer terrain/HSV to the base terrain brush. |
| `RoadModifiedTerrainSurface.hpp/.cpp` | `HeightFunction` + `SignedDistanceFunction` conservative final-grid wrapper and incremental `updateNetwork()`. |

Integration files: `OpenWorldTerrainSettings` embeds
`LinearFeatureConfig linearFeatures` (default disabled) and serializes it under
`terrainConfiguration.linearFeatures`; `SceneContentBuilder::linearFeatureNetwork()`
exposes the shared read-only network; `OpenWorldTerrain` resolves requests,
builds the network/wrapper/field/density/terrain/paint/forest chain;
`BiomeForestBuildSettings::linearFeatures`, `TreeImpostor`, `VegetationSampler`,
`PendingRaymarchSamples` and `MyApp` carry the shared network into background
workers; `OpenWorldTerrainWidget` provides scene-local editing, generation and
debug/preview controls. `TerrainColumnGrid` gains `heights()` and
`replaceHeights()`/`replaceHeightsInRegion()` for the wrapper and incremental
slope-envelope updates. Existing `RoadSpline`/`RoadDistanceFunction` and
`PaintSignedDistanceOperation` are reused unchanged for paint ribbons; the
legacy river-paint path remains intact.

## Configuration defaults and sanitized ranges

`LinearFeatureConfig::sanitize()` is idempotent:

| Field | Default | Rule |
|---|---|---|
| `enabled` | `false` | gate for resolving/building/painting/clearing |
| `terrainModificationEnabled` | `true` | when false, no wrapper is built and height deltas are zero (paint still works on original terrain) |
| `vegetationClearanceEnabled` | `true` | when false, clearance queries return 1 |
| `terrainGridStepMeters` | `8.0` m | clamped `[2, 64]`; wrapper uses `max(1, min(requestedStep, configStep))` (Open World passes its 16 m tile so the default final grid is 8 m) |
| `paintTileMeters` | `4.0` m | clamped `[1, 64]`; actual paint tile is `min(config, terrain tile)` |
| `seed` | `0x4C465452` | any `uint32_t` |
| `features` | empty | sanitized; duplicate ids incremented to unique stable ids; missing ids derived from name/seed/index |
| `routeRequests` | empty | sanitized; unique ids assigned against features and earlier requests |

`LinearFeatureStyle::sanitize()`: width `[0.5, 64]` m; shoulderWidth
`[0, 32]` m; shoulderOutwardSlope `[0, 0.5]`; cut/fill runPerRise `[0.25, 10]`;
maxGrade `[0.005, 1]`; maxCutDepth/maxFillHeight `[0, 64]` m; profileStepMeters
`[0.5, 64]` m; profileSmoothPasses `[0, 8]`; camber `[0, 0.25]`; banking
`[0, 1]`; maxBankingCrossfall `[0, 0.25]`; terrainAdaptation `[0, 1]`;
vegetationClearanceMeters `[0, 100]` m; vegetationFalloffMeters `[0.01, 100]`
m; paintMarginMeters `[0, 16]` m; invalid surface falls back to `Asphalt`.

Built-in starting styles (`defaultLinearFeatureStyle()`; all editable levels are
ordinary data, not hard-coded geometry branches):

| Type | Width / shoulder (m) | Max grade | Max cut / fill (m) | Surface | Clearance / falloff (m) |
|---|---:|---:|---:|---|---:|
| `MainRoad` | 10 / 2.0 | 0.075 | 4.0 / 3.0 | Asphalt | 4.0 / 4.0 |
| `SecondaryRoad` | 7 / 1.5 | 0.10 | 3.0 / 2.5 | Asphalt | 3.0 / 4.0 |
| `RuralRoad` | 4.5 / 1.2 | 0.14 | 2.0 / 1.8 | Gravel | 2.5 / 4.0 |
| `WalkingPath` | 1.8 / 0.5 | 0.22 | 0.8 / 0.8 | Stone | 1.2 / 2.0 |
| `HikingTrail` | 1.2 / 0.4 | 0.30 | 0.5 / 0.5 | NaturalTrail | 1.0 / 1.5 |
| `DirtTrack` | 3.2 / 0.8 | 0.18 | 1.2 / 1.0 | Dirt | 1.8 / 2.5 |

All styles also carry camber (0.008--0.025 default), banking (0 in paths,
0.05--0.35 in roads), maxBankingCrossfall 0.06, terrainAdaptation 1.0,
modifyTerrain/clearVegetation true and paintMarginMeters 1.0.

`LinearFeature::sanitize()` drops non-finite XZ points, normalizes `up` (zero/
invalid -> world Y-up), clears invalid elevation constraints, removes
consecutive duplicate XZ points closer than 0.05 m and clamps widths non-negative
(the curve further clamps to `[0.25, 128]`). `LinearRouteRequest::sanitize()`:
gridStep `[4, 256]` m, searchPadding `[32, 4096]` m, hardMaxSlope `[0.01, 10]`,
hardMaxGrade `[0.005, 2]`, hardMinElevationAboveWater `[-100, 100]` m, soft
weights each `[0, 20]` (slope 1.4, curvature 0.5, ridge 0.8, valleyBonus 0.6,
geology 0.8, rockExposure 0.9, moisture 0.35, elevation 0.4, corridor 0.15 by
default), smoothingPasses `[0, 8]` (default 2), simplifyTolerance `[0.25, 1024]`
m (default 48). The JSON codec reads present members over defaults and writes
deterministic fields; absent `linearFeatures` keeps `enabled=false`.

## Curve, frame and sampling contract

`LinearFeatureCurve` cleans control points (keeps XZ/finite, drops consecutive
duplicates <0.05 m), computes Hermite tangents: endpoints use the adjacent
chord; interior points use `0.5*(d0+d1)`, limited to `1.5*min(|d0|,|d1|)` to
prevent sharp-turn loops. Each segment is evaluated with cubic Hermite basis
functions on `u` in `[0,1]`. Widths interpolate linearly between control widths
(`width <= 0` inherits style width); `up` hints interpolate and normalize to the
requested local up (default world Y-up). A support polyline with 16
subdivisions per segment is resampled by accumulated chord length into an
arc-length table (`supportDistances`) and monotonic sample sampling. When a
sample span crosses a control point, the upper segment's `u=0` shared corner is
used so there is no backward span jump. `sampleAtDistance()`/`sampleNormalized()`
return finite position, unit tangent, right lateral `(-t.y, t.x)`, normalized
up hint and arc-length width. `closestPoint()` finds the nearest segment of the
support polyline, samples the exact Hermite frame at that arc length, and
returns Euclidean distance, signed lateral dot, center arc length and optional
frame; `curvatureAtDistance()` uses the signed angle between tangents a
finite distance around the sample (clamped to `±0.5` 1/m). Invalid (<2 clean
points or tiny length) curves are rejected deterministically. In
`LinearFeatureNetwork::sampleFeature()` the horizontal curve is combined with
the adapted profile elevation and grade: `forward = normalize(tangent.x, grade,
tangent.y)`, the up hint is projected orthogonal to forward with fallbacks,
`lateral = normalize(cross(forward, upHint))` and `up = cross(lateral, forward)`,
giving a finite right-handed orthonormal frame with no frame twist and stable
explicit-up support. All queries are pure functions of world XZ and immutable
network data.

## Route suitability and bounded A* generation

`LinearRoutePlanner::evaluateCell()` samples only existing
`EnvironmentalField` properties: `Elevation | Slope | Orientation | Curvature |
RidgeValley | GeologicalClass | RockExposure | RockHardness | FormationClass |
FormationStructure | Moisture`. It never invents hydrology or climate data.

Hard constraints: `slope > hardMaxSlope` marks `slopeBlocked`; `elevationMeters
<= waterLevelMeters + hardMinElevationAboveWater` marks `waterBlocked`; either
sets `hardBlocked`. Start/end points are hard-validated at their exact
coordinates. `plan()` searches a bounded cell grid (`gridStepMeters`, padded by
`searchPaddingMeters` and clamped to field bounds; at most 256×256 cells), with
8-neighbour moves, no corner-cutting through blocked orthogonal cells, per-edge
`|elevationDelta| / horizontal > hardMaxGrade` rejection, start/end cell
endpoint tolerance and deterministic priority-queue tie-break by cell index.

Soft cell cost (floor `0.10`):
`1 + slopeWeight*slope²*4 + curvatureWeight*clamp(|curvature|*250,0,1) +
ridgeWeight*ridgeScore - valleyBonus*valleyScore +
rockExposureWeight*rockExposure +
geologyWeight*(geologicalClassCost + 0.7*formationEnabled*formationClassCost)
+ moistureWeight*smoothstep(0.55,0.92,moisture)
+ 0.30*clamp(rockHardness*0.5,0,1)`.
Edge cost adds
`sample.cost*diagonalFactor + elevationWeight*grade²*8 +
corridorWeight*corridorNormalized*4 + 0.02*seededCellNoise`, floored at
minimum edge cost 0.05; heuristic is `0.30*distanceToEndCell/gridStep`. The
search is fully deterministic for identical field, request and seed.
`LinearRouteResult` keeps raw `pathPoints` plus RDP-simplified (tolerance
`max(simplifyToleranceMeters, 0.35*gridStep)`), 64-point-capped and
moving-average-smoothed (endpoints fixed) editable `controlPoints`.
`resolveRequests()` runs each `routeRequests` entry in order, skips failures,
appends a `LinearFeature` with request id/name/type, default type style and
`generated=true`, and leaves authored features untouched. Generated features
are ordinary `LinearFeature`s and can be selected/edited/rebuilt; the widget
also appends a generated editable feature directly after planning against the
applied environmental field. Generated routes are not automatically written
back into serialized authored features; deterministic `routeRequests` in the
scene document regenerate on load.

## Vertical profile, cross-section and adaptation

`LinearFeatureVerticalProfile::build(curve, terrain, style)` samples the
centreline at `spacing = length / (count-1)` with
`count = clamp(ceil(length/profileStep)+1, 4, 16384)`. It stores four distinct
layers per sample: original `terrainElevation` (from the shared `HeightFunction`),
`desiredElevation` (terrain with explicit control-point elevation constraints,
moving `[0.25,0.5,0.25]` smoothing passes preserving anchors), and
`adaptedElevation` initialized from desired then projected by up to 512
alternating forward/backward grade-limit clamps (`|Δa| <= maxGrade*spacing`)
and cut/fill box clamps (`terrain - maxCutDepth <= a <= terrain +
maxFillHeight`) until max change `<1e-5`. `cutFillMeters = adapted -
terrain`, and `grade` is the central/one-sided finite difference. The profile
reports `constraintsFeasible` only when both grade and cut/fill envelopes are
satisfied within small numerical tolerances and exposes max grade/min/max
cut-fill. `sample(s, ...)` linearly interpolates all layers. Where terrain
geometry makes both constraints mutually impossible with the configured
budget, cut/fill bounds are still enforced and `constraintsFeasible` reports
false honestly; no hidden clamp claims feasibility.

`LinearFeatureNetwork::evaluateHit()` computes the cross-section from the
closest curve frame using radial Euclidean distance from the centreline
(so endpoints naturally receive rounded caps and never extend as infinite
strips): road core `r <= halfWidth` uses `adapted - camber*r -
bankCross*lateral`, where `bankCross = clamp(curvature*40,-1,1) * banking *
maxBankingCrossfall` is a signed superelevation crossfall (opposite sides tilt
in opposite directions on curves) and camber lowers both sides from the crown.
Shoulder `halfWidth < r <= halfWidth+shoulderWidth` continues the side-specific
edge elevation outward with `shoulderOutwardSlope`. Outside the shoulder, the
edge delta is clamped to style cut/fill limits, then faded with smoothstep over
`|edgeDelta| * (cutRunPerRise or fillRunPerRise)` to untouched terrain; the
influence weight fades to zero continuously, keeping the influence radius
bounded even against cliffs. `heightDeltaAt()` combines overlapping feature
weights, clamps each feature delta to `[-maxCutDepth,+maxFillHeight]`, scales by
`terrainAdaptation`, and returns zero when global/per-feature modification is
off or outside influence. `influenceRadius = halfWidthMax + shoulderWidth +
max(maxCutDepth*cutRunPerRise, maxFillHeight*fillRunPerRise,
clearanceMeters + variationMax + falloffMeters, paintMarginMeters) + 2`,
where `variationMax = min(2.5, falloffMeters*0.40)`.

## Conservative terrain surface and SDF integration

`RoadModifiedTerrainSurface` composes the selected Classic/Fibonacci base
surface or `GeologicalTerrainSurface` (via `HeightFunction` + existing
`SignedDistanceFunction`) with a `LinearFeatureNetwork`. Unless
`terrainModificationEnabled` is false, `OpenWorldTerrain::loadScene()` wraps
`heightSurface`/`distanceSurface` after route resolution/profile build and
before building the final `EnvironmentalField` and stamping the octree. The
wrapper bakes one final `TerrainColumnGrid` at the selected map box and step
(Open World default 8 m; 1025×1025 nodes over 8192 m), evaluating each node as
`base(x,z) + clamp(network.heightDeltaAt(x,z,base), map min+margin, map
max-margin)`. `TerrainColumnGrid::bakeFromHeights()` recomputes the same
conservative probe-radius slope envelope as the base terrain.

Queries inside the baked grid use bilinear height and conservative signed
distance: `sign(p.y - H) * min(|p.y - H| / sqrt(1 + slopeUpper^2),
probeRadius)`, with `probeRadius = 4*step`. Outside the grid rectangle the
surface falls back to the unbaked base+delta evaluation with global slope
bound + 1 and `max(probeRadius, 4*step)` radius. The result is a conservative
Lipschitz lower bound rather than an exact Euclidean SDF, matching the existing
Classic/Fibonacci/geological contract; it never returns an inflated distance,
keeps negative below/positive above and uses constant `Intersects` containment
to avoid unsafe root culling. Disabling terrain modification bypasses the
wrapper in the loader (and `heightDeltaAt()` returns zero when the network flag
is off); a wrapper built with modification disabled bakes base node heights
bit-exactly. `RoadModifiedTerrainSurface` adds no new SDF primitive,
QEF/Marching Cubes/Dual Contouring/Surface Nets, or renderer traversal path.

Incremental edits are spatially limited: `LinearFeatureNetwork::withUpdatedFeature()`
rebuilds only the matching feature curve/profile and reuses unchanged shared
curve pointers; `RoadModifiedTerrainSurface::updateNetwork()` compares curve
pointers, collects old/new influence bounds of changed features (or falls back
to whole-network old/new bounds for a fresh/reordered network), re-evaluates
only nodes inside that dirty rectangle from cached base heights, and calls
`TerrainColumnGrid::replaceHeightsInRegion()`, which swaps the height vector
and recomputes only conservative slope-envelope nodes within the probe window
around changed cells plus rescans the scalar global max slope. Updated heights
and slope envelopes match a fresh conservative bake (tests). The `LinearFeatureNetwork`
build is deterministic; unchanged features are shared, not regenerated.

## Material integration

`RoadPaintBrush` is a `BrushPainter` passed to the existing
`PaintSignedDistanceOperation` during `OpenWorldTerrain::loadScene()`. The
paint pass samples each curved feature every ~8 m (capped 1024 controls) into
an existing `RoadSpline`/`RoadDistanceFunction` ribbon whose slab bounds include
road width, shoulder, paint margin and cut/fill extent, then calls
`Octree::apply()` on the opaque terrain at `min(paintTileMeters, terrain tile)`
(default 4 m) and `bias = max(1, tile*0.25)`. Paint conservation follows the
existing operation (`min(existing, max(existing, shape))`): every stored SDF
value is unchanged; only node material/HSV state is painted. For each node
centre the brush queries the nearest network feature: inside the road core it
resolves `style.surface`; inside the inner ~55% of the shoulder it resolves a
compacted/gravel shoulder; outer shoulder and outside delegate to the base
terrain brush, preserving base HSV (`paintHSV` delegates). Material selection
uses `EnvironmentFieldSample` (geological class, rock exposure, soil class,
soil depth) when the shared field is valid and a deterministic position/feature
seed. `LinearFeatureMaterialResolver` returns only existing material indices:

| Surface category | Deterministic index mapping / geology-aware choices |
|---|---|
| `Asphalt` | `13` (`Asphalt_001`) |
| `Stone` | `75..77` (`Stone_Path_001..003`) by position/feature seed |
| `Gravel` | exposed rock -> `15` (`Canyon_Rock_001`); sedimentary/rock -> `49` (`Pebbles_005`); gravelly/alluvial -> `50` (`Pebbles_006`); default seeded `49/50` |
| `CompactedEarth` | exposed rock -> `7/17/24/25` rough-rock choice; alluvial -> `1` (`Ground_Dirt_007`); sandy -> `10` (`Sand_002`); gravelly -> `50`; default `1/66` seeded |
| `Dirt` | exposed rock -> rough-rock choice; alluvial -> `1`; sandy -> `8` (`Sand_007`); gravelly -> `49`; sedimentary/rock -> `66` (`Dirt_006`); default `21/66` seeded |
| `NaturalTrail` | exposed rock -> rough-rock choice; alluvial -> `1`; sandy -> `10`; gravelly -> `49`; sedimentary/rock -> `21` (`Ground_Dirt_008`); default `21/66` seeded |

Shoulders map Asphalt/Stone to the Gravel resolver, Gravel to CompactedEarth,
and all other surfaces to Dirt. These are existing `SceneMaterialTable` indices
and blend through the existing material mixer/shader; no new materials, mixer,
texture or shader material system is created.

## Vegetation interaction

`LinearFeatureNetwork::vegetationClearanceAt(x,z)` returns 1 when disabled/out
of range and otherwise multiplies the minimum clearance factor over nearby
features with `clearVegetation=true`. For each feature it uses the radial
distance to the curved centerline, `clearEdge = halfWidth + shoulderWidth +
clearanceMeters + max(seededPerlinEdgeVariation, -0.5*clearanceMeters)` with
`edgeVariation = (0.5+0.5*Perlin2D(x/23,z/23+featureSeed)) - 0.5` scaled by
`min(2.5, falloffMeters*0.40)`, factor 0 inside `clearEdge`, smoothstep
0→1 over `falloffMeters`, and 1 outside. This yields curved clearance with
natural noisy edges and rounded ends rather than a rectangular exclusion mask.

`VegetationDensityField` accepts an optional shared `LinearFeatureNetwork` in
its constructor (default null keeps all existing call sites/source
compatible). `hasFeatureClearance()` and `featureClearanceAt()` expose the
capability; `spatialVariationAt()` and `computeProfile()` multiply the existing
coherent spatial variation/density by the clearance factor, and
`VegetationDensitySample::featureClearance` records it. Existing tree placement
(`TreeImpostor`/`BiomeForestBuilder`) consumes the density field as before;
when the Phase 3 density field is disabled, the same clearance function gates
tree candidates directly (deterministic hash/occupancy and base density scaling)
in both the full-density lattice and grove paths. Existing grass sampling
(`app::VegetationSampler`/`PendingRaymarchSamples`) propagates the shared
network to background workers; environmental mode relies on the density field's
spatial factor, and non-environmental/direct mode gates node and per-blade
samples with the same clearance and local relative fade. No replacement
vegetation renderer or rectangular exclusion is added.

Local core edits (network `withUpdatedFeature()` + `RoadModifiedTerrainSurface::updateNetwork()`)
reuse unchanged curves and only re-evaluate dirty terrain nodes. The existing
widget **Apply / Regenerate Terrain** path remains the deferred full Open World
scene rebuild; local-only incremental UI rebuild is not wired.

## Open World load order, controls and debug tools

`OpenWorldTerrain::loadScene()` integration order:

1. selected Classic fBM or Fibonacci surface;
2. optional `GeologicalTerrainSurface` (Phase 2);
3. if `linearFeatures.enabled && !routeRequests.empty()`, build a pre-road
   `EnvironmentalField` over the selected/geological surface and resolve
   requests via `LinearRoutePlanner::resolveRequests()`;
4. build `LinearFeatureNetwork` from authored + resolved features;
5. if enabled and `terrainModificationEnabled`, wrap the surface/SDF with
   `RoadModifiedTerrainSurface` (fallback log and original surface if wrapper
   unavailable);
6. build final `EnvironmentalField` over the final surface (forced when
   linear features are enabled, cache 8192 if caller left 0) and optional
   `VegetationDensityField` carrying the network;
7. stamp opaque terrain using the final `distanceSurface` and existing terrain
   brush; paint road/path materials with `PaintSignedDistanceOperation` +
   `RoadPaintBrush` at the paint tile;
8. stamp water with the existing slab;
9. build the scene forest on the final `heightSurface` with
   `BuildSettings::linearFeatures = network`.

Disabled config returns null network and performs none of steps 3--5/7/9
linear additions; the exact original surfaces, fields and vegetation paths are
retained. `SceneContentBuilder::linearFeatureNetwork()` exposes the network;
`MyApp::syncOpenWorldTerrainWidget()` passes it to the widget alongside the
field/density field, and `MyApp` attaches it to the raymarch vegetation job.

`OpenWorldTerrainWidget` adds a **Terrain-Aware Roads and Paths (Phase 4)**
section with: enable, terrain modification, vegetation clearance, terrain grid
step (4--16 m), road paint tile (2--16 m), add/delete road/path, feature
selector, feature type (6 types), surface (6 categories), width, shoulder,
max grade, max cut/fill, camber, terrain adaptation, per-feature modify/clear
toggles, clearance and falloff, control-point selector with XZ edit, width
override, elevation constraint/elevation, append/insert/remove point,
procedural route start/end XZ, grid step, hard slope limit and
**Generate Candidate Route** (plans against the applied field and appends a
`generated=true` editable feature). The debug preview offers seven channels:
road layout (centerlines, frame arrows, road/shoulder widths and control
points), route suitability cost, hard route constraints, terrain grade, cut/fill
regions, vegetation clearance and 512 m affected chunks, plus a vertical
profile comparison plot (original terrain, desired, adapted, grade and
cut/fill bounds/feasibility). The CPU route-suitability/constraint channels use
the applied post-road environmental field; scene-load route requests use the
pre-road field. All controls map to implemented data; applying still goes
through the existing deferred scene rebuild.

Offline fixture `tests/linear_feature_debug_maps.cpp`
(`scripts/generate_linear_feature_maps.sh`) builds Classic and Fibonacci
surfaces, geological formation, pre-road field, authored + resolved procedural
features, conservative modified surface and writes 320×320 PPM/PNG maps for
nine views (road layout, route suitability, hard constraints, terrain grade,
cut/fill, vegetation clearance, affected chunks, conservative SDF probe ratio,
material surface) plus `summary.json` under
`logs/terrain-aware-linear-features/debug-maps/`.

## LOD, chunks, determinism and locality

Road geometry, terrain delta, clearance and material queries are pure
world-space functions of immutable network data and shared terrain surfaces;
they do not depend on chunk load order, render LOD, traversal order or
floating-point sample order. Spatial bins (`64 m` bins inserted over each
support segment's AABB expanded by the feature influence radius) only select
candidate features; nearest-hit tie breaks by feature index; overlapping
features combine deltas by weighted average (identical duplicates do not double
or gap); feature order does not change height deltas/test results. Conservative
influence bounds enclose every nonzero delta/clearance query point, and
queries outside an influence region return exact zero delta/clearance 1. Because
the final terrain is baked once into the existing `TerrainColumnGrid`,
adjacent octree chunks at any LOD sample the same continuous conservative
surface, with no per-chunk road meshes or duplicate/gap ownership. Incremental
updates are spatially limited and deterministic (tests compare updated grid and
slope envelope against a fresh bake). No new GPU buffers, textures, shaders,
descriptors or LOD systems are added; debug previews are CPU/ImGui draw lists
and offline map fixtures are CPU files.

## Tests, benchmarks and reproduction

- `scripts/test_linear_features.sh` (`tests/linear_feature_test.cpp`, 136
  checks): config/style/request sanitize/id/JSON round-trip and scene-local
  settings; data-driven types/styles; variable-width curve/arc-length/degenerate
  points/sharp turns/explicit up/closest point; profile grade/cut-fill bounds,
  layer separation, elevation anchor and tight-budget feasibility reporting;
  route cell hard water/slope, soft costs, deterministic bounded A* detour,
  hard grade failure, water start rejection, request resolution/editable
  generated features and formation-enabled field; network queries/hit
  classification/camber-banking/cross-section continuity/cut-fill bounds/
  modification disables/influence bounds; material resolver existing indices
  and geology choices; `RoadPaintBrush` material/shoulder/base/HSV delegation;
  curved natural-edge vegetation clearance and density-field integration
  (enabled/disabled/feature toggle); conservative wrapper grid/SDF signs and
  bounds, disabled bit-exact base parity, incremental update height/slope
  parity and spatial fraction, order/duplicate overlap, negative/large
  coordinates, chunk continuity and query order independence.
- Re-run green: Phase 1 environmental field 121, Phase 2 formation 66, Phase 3
  vegetation density 76, Fibonacci terrain 322, scene documents 426, Open
  World water 14, tree botanical 895, tree documents 2071, octree paint
  refinement 18; zero-warning `make -j8 debug`.
- `scripts/bench_linear_features.sh` (host-dependent CPU benchmark under
  `logs/terrain-aware-linear-features/measurement/`): curve/profile/network
  build, frame/hit/delta/clearance/material latencies, route plan, synthetic
  wrapper bake and incremental update (height + local slope), SDF conservative
  check, vegetation density overhead, and full 8.192 km Classic/Fibonacci
  surface + wrapper bake/update/determinism.
- `scripts/generate_linear_feature_maps.sh`: both-generator diagnostic maps
  and summaries under `logs/terrain-aware-linear-features/debug-maps/`.
- `logs/terrain-aware-linear-features/runtime/`: Maximum-mode
  (`VULKAN_GRAPHICS_QUALITY=maximum`, `VULKAN_HIDE_UI=1`,
  `VULKAN_BENCH_EXIT_AFTER=1`) Open World scene copies for Classic
  enabled/disabled and Fibonacci enabled/disabled; all exit 0 with zero
  validation errors/VUIDs, enabled logs include network/paint lines.

## Limitations

- The vertical-profile projection is a deterministic alternating
  grade/cut-fill envelope projection, not a global optimal earthwork solver.
  Feasible inputs converge to both bounds; mutually impossible inputs retain
  cut/fill bounds and report `constraintsFeasible=false` (the offline debug
  fixture's four long cross-island routes on both steep generators report false
  under their authored budgets). The A* planner is discrete grid-bounded
  (≤256×256 cells) and its smoothed Hermite control polygon is a deterministic
  editable approximation, not a globally optimal civil-engineering alignment;
  final vertical feasibility is reported by the profile, not silently assumed.
- The SDF is a conservative heightfield lower bound on a fixed grid (default
  8 m, config range 2--64 m), not an exact signed distance and cannot represent
  features narrower than grid/tile resolution as independent geometry; paint is
  node-center material assignment at the paint tile (default min 4 m) through
  the existing octree/material system, not a per-pixel shader blend or new
  material mixer.
- The core network/wrapper incremental update APIs are tested and used by
  benchmarks, and `withUpdatedFeature()`/`updateNetwork()` reuse unchanged
  curves/dirty nodes; however the Open World widget Apply path still rebuilds
  the full scene asynchronously, and forest/grass placement is still rebuilt by
  the existing scene reload rather than a live chunk-only vegetation update.
- Vegetation clearance multiplies existing density/gates and adds natural edge
  noise; it is not a vegetation growth/mortality or full forestry model and
  does not guarantee every forest candidate cell is sampled at sub-32 m
  resolution by the legacy forest lattice.
- Route suitability relies on Phase 1/2 static environmental/formation fields
  (no hydrology, erosion, live weather, traffic, vehicles, AI navigation,
  bridges/tunnels, railways, landslides or planetary planning). Route
  suitability debug preview uses the applied field, while load-time route
  requests use the pre-road field.
- No new GPU resource, shader, material mixer, terrain generator, octree,
  vegetation renderer or SDF primitive exists; tests/benchmarks/logs are CPU
  or existing-renderer evidence as labelled.

## Phase 11 integration

Phase 11 orchestrates this system as a named dependency-graph stage in the unified world-generation coordinator; see [`integrated-world-generation.md`](integrated-world-generation.md).
