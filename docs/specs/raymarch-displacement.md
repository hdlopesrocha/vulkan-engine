# True raymarched displacement mapping

Status: implemented in the octree SDF raymarcher (split flat/procedural
`OctreeRaymarchTrace/Shade/WaterShade/Telemetry.frag` compile-time variants) and
the shared field definition `shaders/includes/octree/DisplacementField.glsl`.
Directional sun visibility is a per-hit SDF shadow ray that inherits the
primary hit's exact effective LOD.

This is real geometric displacement: the ray/surface intersection is moved, so
silhouettes, depth, shadows, normals, AO and secondary rays all see the same
displaced zero set. It is not normal mapping or bump mapping
occlusion mapping, and it does not require tessellated meshes or permanent
octree subdivision.

## 1. Mathematical formulation

The octree stores one signed value per cell corner. The field used by the
renderer is the trilinear reconstruction of those eight corners:

```
d_base(p) = trilinear(corner SDFs of the containing cell, p)
```

A material height sample produces a signed world-space offset `h(p)`:

```
h_legacy(p) = (height(p) - 0.5) * tessHeightScale
h_true(p)   = clamp((height(p) - 0.5 + offset) * amplitude * strength,
                    -bounds, +bounds)
```

The displaced surface is the zero level set of

```
F(p) = d_base(p) - h(p)
```

The sign convention follows the old raster tessellation path: positive `h`
moves the surface along the base outward normal, negative recesses it. The
vertex displacement convention (`p + n * h`) and the field convention
(`d_base - h`) are therefore identical to first order. The specification's
`d_original + displacement` is the same equation with their displacement
defined as `-h`.

The legacy mode is still available and is bit-compatible with the previous
tessellation bump: `mappingEnabled` plus `ubo.displacementEnabled` (the global
`Settings::displacementEnabled` master) plus `ubo.tessellationEnabled` uses
`(height - 0.5) * tessHeightScale` with a `0.5 * |scale|` bound. Both
`rmDisplacementParams()` and `rmDisplacementActive()` require
`displacementEnabled` for the legacy branch, so turning the displacement
master off suppresses legacy height displacement even if the legacy
tessellation toggle remains set; `MyApp::preRenderPass()` uses the same
predicate for the legacy `maxMaterialDisplacementBound` contribution. The new
path is enabled independently per material by a non-zero
`displacementStrength`/`displacementAmplitude` and the global
`Settings::displacementEnabled` flag.

Height textures are sampled with an explicit integer mip LOD selected from the
owning octree cell edge (`rmDisplacementHeightLod`):
`floor(log2(max(N * maxScale * nodeSize, 1)))`, so one mip texel spans roughly
one cell and sub-cell height texture noise is filtered like a texture mip
chain. The primary field, shadow/secondary samples and the displaced normal use
the same LOD (the hit normal reuses the field sample's invocation-local
`rmFieldDisplacementLod`); `rmDisplacementHeightLipschitz` scales the texture
derivative bound to `N_eff = max(N / 2^lod, 1)` so the conservative step matches
the sampled mip.

**Graphics presets (Minimal marches the flat base surface).** The
`GraphicsSettingsCommand` presets control the displacement masters together
with the other render gates. **Minimal** (the boot default) sets
`Settings::displacementEnabled = false` (and `tessellationEnabled = false`), so
its single primary octree march intersects the flat trilinear base SDF with no
material height displacement, secondary-SDF CSG or live 3D procedural SDF CSG
geometry. **Maximum** sets both flags true, restoring tessellation and true
raymarched displacement / live 3D procedural SDF CSG. The Raymarch widget's
**True displacement master** and `VULKAN_DISPLACEMENT=1` override the preset in
either direction; `VULKAN_DISPLACEMENT=0` forces the flat march even under
Maximum. Shading still evaluates the procedural 3D material in Minimal; only
the marched surface geometry is flat. The focused `VULKAN_PATTERN_TEST` and
`VULKAN_BLEND_TEST` scenes force the master on unless `VULKAN_DISPLACEMENT=0`
is specified.

**Procedural 3D SDF materials (true CSG + multi-scale displacement).** Every
procedural brush (MSB set) whose profile has `componentB.w = 1` resolves to a
real 3D SDF volume, not a scalar height offset. `RmDisplacement` gains
`procedural = true`; `R = proc3ReliefMeters(profile)` is the physical
shell/feature depth in metres (`componentB.y * shapeD.w * shapeB.w`). The
profile comes from the scene-wide 113-record table at set 0 binding 45, and
coordinates are continuous 3D functions:

```
World: q = p * worldScale(uvScale, 1) * |frequency|             (lipParams.z > 0)
Local: q = R_y(cellOffset.w) * (p - cellOffset.xyz) * worldScale * |frequency|  (lipParams.z < 0)
```

where `frequency = clamp(|lipParams.z|, 0.05, 32)` (default 1) and `R_y` is an
orthogonal rotation around +Y, so the Lipschitz scale is uniform. All geometry,
shading, cell-boundary clamps, Lab entries and Graph samples use the same
transform. `P(p) = procMaterial3DSolidWorld(profile, q, 1 / proc3WorldScale)`
is the world-metre signed distance of the material's solid components
(negative inside bricks/pebbles/leaves/accent blobs, positive in
mortar/joint voids). The legacy family recipe (used by generator/preview and
fallback) evaluates

```
shell = abs(d_base(p)) - R
add   = min(d_base(p), max(P(p), shell))
F(p)  = max(add, min(P(p), -shell)) - h_detail(p)
```

The first line unions protruding 3D component solids with the base surface
(clipped to the shell of thickness `R`); the second subtracts the gap/void
volume from the same shell, carving real walls/floors and exposing actual
component silhouettes and overhangs. For the live Graph/definition base path
the field is the scalar surface shift `d_base - h(p)` evaluated through
`procProceduralBrushGeometry()`, where

```
h(p) = s * r_asym * R + s * noiseIntensity * R * 0.24 * detail(q)
r    = clamp(-sd * 1.65, -1, 1)
r_asym = r >= 0 ? r * positiveGain : r * negativeGain
detail(q) = 0.62 * genericMultiScale(q) + 0.55 * subtypeDetail(q)
```

`positiveGain`/`negativeGain` (0..2, independent), `strength` (0..1.5),
`detailScale` (0.25..3.36 frequency multiplier), `noiseIntensity` (0..1),
active scale count 1..4 and blend `influence` are packed in the reserved
`lipParams.w` 24-bit word; `detail(q)` uses up to four integer-periodic waves
derived from the profile scale controls plus anisotropic family/subtype waves
(`Proc3SubtypeDetail.glsl`). `rmBaseFieldEx()` reports `csgField = true` inside
the shell; `rmHitAllowed()` and `rmResolveHitShading()` use
`rmCsgNormal()`/`rmDisplacedNormal()` (adaptive central differences of the
canonical final field) as the true hit normal and skip the inverse-displacement
mapping. SDF AO probes, shadows, water secondary rays, GI/continuation and
`rmCanSkipDisplacedChild()` all sample the identical final field, and the
`RmDisplacement.bounds`/`maxAbs` and `rmDisplacementBoundForMaterial()` values
use the effective maximum `proc3BrushDisplacementMaxAbs()` (not just raw `R`).
The declared waveform feature wavelength is
`min(tile / (2 * patternCells), tile / 16, 2 * R)` with
`tile = 1 / max(|uvScale| * coordinateFrequency)`, using cheap analytic
periodic 3D waves/primitives for structural geometry and detail (one periodic
3D fBm is reserved for shading detail colour/roughness; the grain channel uses
`proc3Wave1`). Shading evaluates `procEvaluateMaterial3D()` or the Graph sample
at the true hit point plus shared profile appearance refinement
(`Proc3Appearance.glsl`: roles, spatially varying roughness, metallic/glaze,
cavity AO, porous puddle/wet film, lava/crystal emission) for
albedo/roughness/AO/emission and component percentages. The raster
tessellation path and its `applyDisplacement()` helper were removed with the
unused solid shader family; the octree raymarcher is the authoritative terrain
path. The baked texture arrays remain fallback/
preview when the live 3D path or global displacement is disabled.
`MyApp::preRenderPass()` passes the active procedural/raw brush indices from the
published raymarch table to the generator, folds the active
`maxSdfReliefMeters()` into `ubo.displacementMaxBound` (used for the root
rejection box and shadow bias) and the global `displacementEnabled` gate, and
selects the octree shader variant from the same active procedural state; the
per-node Empty/Solid child skip uses `rmDisplacementBoundForMaterial()`. The
solid root rejection box expands the surface AABB by that global bound (plus
snow when active) and clamps it to the root node cube; the shadow march clamps
its displacement-expanded box the same way. Inside the root cube the march
descends stored cells; a box extending past the cube would leave every child
exit plane behind the ray, so `rmChildExitFast` would fail and the traversal
would advance by a fixed hair nudge per iteration until its step budget ran
out on every miss. The Minimal preset leaves the displacement gate off, so its
primary march is the flat base surface; choose Maximum or enable the True
displacement master to ray-march the live 3D CSG materials.

**Compile-time flat/procedural octree shader variants.** The octree entry
points are built as flat modules (`OCTREE_NO_PROCEDURAL_SDF`) that exclude
`ProceduralMaterialScene.glsl`/`ProceduralMaterial3D.glsl` and every
`d.procedural`/`proc3*` branch from `DisplacementField.glsl`,
`RaymarchPrelude.glsl` and
`MaterialMixSample.glsl`, plus full procedural modules. Procedural
trace/telemetry modules additionally define `OCTREE_PROCEDURAL_GEOMETRY_ONLY`:
only the geometry solid/gap evaluator (`procMaterial3DSolidWorld`) is compiled,
with shading fBm, `Proc3Sample` and the full material evaluator removed, so the
trace never computes shading noise. `MyApp::preRenderPass()` selects the
variants from the active procedural set: loaded-only scenes stay
`trace=flat shade=flat` and never build or bind a procedural module; procedural
Minimal flat uses `trace=flat shade=procedural` (fast flat geometry march plus
live 3D material shading); active procedural CSG uses
`trace=procedural shade=procedural`. The renderer builds the flat pipelines in
`init()` and lazily builds the procedural pipelines on first request, logging
the selected variant once. `scripts/bench_procedural_testshape.sh` guards the
trace SPIR-V sizes (flat <=600,000 B, procedural <=740,000 B, flat smaller; raised for the Graph/Surface Effects field core) and
the TestShape loaded/procedural default/fullscreen flat budgets. Legacy Angular
height displacement is pole-regularized and covered by the height bound and
angular branch-cut clamp in the octree march.

### Material controls

`MaterialProperties` (CPU) and the packed `Material` SSBO (GPU) carry:

| Control | Field | Meaning |
|---|---|---|
| Enable | `displacementStrength > 0` | 0 disables; 1 applies the full amplitude |
| Amplitude | `displacementAmplitude` | Signed world units at the height extremes (negative inverts peaks/pits) |
| Frequency | `displacementFrequency` | UV multiplier on top of the per-vertex texture scale; also the declared feature wavelength for diagnostics and precomputed pattern bounds |
| Strength | `displacementStrength` | Blend between undisplaced (0) and full amplitude (1) |
| Offset | `displacementOffset` | Normalized height bias (+0.5 raises the neutral surface by half the amplitude) |
| Bounds | `displacementBounds` | Optional clamp on `|h|` in world units (0 = `|amplitude| * strength`) |
| Texture | `displacementTexture` | Height layer used for displacement (-1 = the material's own layer, otherwise resolved through the brush map) |
| Pattern | `displacementPattern` | 0 = texture, 1 = triangles, 2 = hexagons, 3 = Perlin, 4 = Voronoi, 5..9 = Platonic solids, 10 = sphere, 11 = cone, 12 = cylinder, 13 = stellated icosahedron, 14 = ridged noise |
| Pattern operation | `displacementPatternOperation` | `Displace` (surface offset) or `Union` / `Intersection` / `Subtraction` against the primary octree SDF |
| Pattern scale | `displacementPatternDisplacement` | Peak world-unit scale displacement / secondary-SDF feature scale (Voronoi: the carved border gap); in Displace mode it is the peak surface offset |
| Pattern repeat | `displacementPatternRepeat` | World-unit size of one pattern cell |
| Primitive radius | `displacementPatternRadius` | Sphere radius, or cone/cylinder base radius (world units) |
| Primitive height | `displacementPatternHeight` | Finite cone/cylinder height along the pattern axis (world units) |
| Primitive top radius | `displacementPatternTopRadius` | 0 = pointed cone; positive = truncated cone; ignored by cylinder/sphere |
| Primitive variation | `displacementPatternVariation` | Per-cell jitter and size variation [0..1] |
| Primitive axis | `displacementPatternAxis`, `displacementPatternAxisMode` | Fixed world axis, or mode 0 = follow the segment velocity |
| Primitive caps | `displacementPatternCaps` | Open lateral wall for the Displace cylinder mask; CSG keeps a closed solid |
| Blend target | `displacementPatternTarget` | 0 = disabled; 5..13 = destination solid |
| Blend amount | `displacementPatternBlend` | 0 = source, 1 = destination |
| Blend easing | `displacementPatternBlendEasing` | 0 = linear, 1 = smoothstep, intermediate = curve mix |
| Stroke ramp | `displacementPatternBlendRamp/Offset/Length` | Spatial blend along the pattern axis |
| Target dimensions | `displacementPatternTargetRadius/Height/TopRadius` | Primitive world dimensions; radius is a circumradius for Platonic/star targets |
| Segment | `displacementSegmentTime/Velocity/Intensity` | Last dragged brush segment; orientation, animation phase and intensity |

The packed `Material` carries `displacementParams`, `patternParams`,
`segmentParams`, the three primitive parameter vectors and two blend vectors,
and is 320 bytes (four further `vec4` blocks carry the Albedo-derived video
bump/carving parameters). Two previously reserved floats carry the texture
bounds clamp and texture index. A material with `displacementStrength == 0`
(the default) behaves exactly as before.

Smooth blending is documented in `docs/specs/secondary_sdf_blending.md`. The source
is `displacementPattern`, the destination is `displacementPatternTarget`, and
the shader mixes the two conservative world-space signed fields. The endpoints
are exact; the intermediate field remains 1-Lipschitz, so the CSG half-distance
step stays safe.

## 2. Conservative marching

A displaced field is not a signed distance field. The march therefore uses a
two-region strategy.

### Outside the displacement band

When `|d_base| > maxAbs(h)`, the sign of `F` is the sign of `d_base` because
`|h| <= maxAbs < |d_base|`. The guaranteed-positive remainder

```
safe = |d_base| - maxAbs
```

can be advanced using the base field's own Lipschitz bound `L_base`:

```
step = safe / L_base
```

The engine already caches `1/L_base` per node (`OctreeDerive.comp` writes
`hsv1.z` from the corner differences). Cells without the payload use the
classical 0.5 factor. This region cannot skip a crossing.

### Inside the displacement band

Inside the band the field is not a distance field. `rmFieldExLip` returns a
conservative world-space Lipschitz bound `L_F` and guaranteed clearance
`max(|F| - errorBound, 0)`; every march advances by

```
step = eta * clearance / max(L_F, 1e-6),   eta = 0.98
```

`L_F` is built from the active terms: the trilinear base bound `L_B`, the
height-map displacement bound (texture term using the cell-scale mip
`N_eff = max(N / 2^lod, 1)` plus triplanar-weight/angular derivative terms), the
CPU-precomputed secondary pattern/CSG bounds, procedural profile bounds and the
snow shell bound. The step is additionally clamped to the next child-cell exit
and to a material-cell discontinuity face or angular branch cut, so an entering
Surface child is never skipped. There is no wavelength or pixel floor:
sub-cell height texture detail is band-limited by the cell-scale mip LOD and
the conservative bound matches that sampled mip. Displaced primary rays stay
under the `RM_DISPLACEMENT_STEPS=512` cap; shadow rays use their inherited-LOD
budget; unresolved rays discard rather than risking device loss.

### Intersection refinement

When a sample pair brackets a crossing with `F(t) > 0 >= F(t + step)`, the
march establishes `[lo, hi]` and runs a safeguarded root finder:

1. the first two iterations bisect (guaranteed bracket reduction);
2. later iterations take a secant step clamped to the bracket;
3. a secant step outside the bracket falls back to bisection;
4. the loop exits on `|F| <= max(eps * 0.05, 1e-6)` or
   `hi - lo <= max(eps * 0.05, 1e-6)`;
5. the returned position is the bracket midpoint; the residual is evaluated
   again for the debug view.

A hard 16-iteration cap is a safety limit, not the precision criterion. The
same node is used for the bracket, so the field expression is identical at
every refinement sample.

### Virtual subdivision

No octree node is allocated for displacement. The traversal still walks the
stored Surface hierarchy, and the stored cell AABB gives the conservative
spatial interval. The displacement band does two things:

* Empty/Solid child skipping uses `rmCanSkipDisplacedChild()`: the parent
  trilinear field at the eight child corners bounds the base field over the
  whole child (multilinear interpolation range), and the child is skipped only
  when the base field stays beyond the resolved node material's own displacement
  bound plus snow (otherwise the parent field is sampled through the child);
* height displacement is evaluated analytically per sample (with the cell-scale
  mip LOD filtering texture detail below the cell), while secondary SDF patterns
  and procedural CSG are evaluated directly inside coarse cells ("virtual"
  refinement) with the conservative Lipschitz step.

The distance-adaptive octree LOD gate is unchanged; details that are below the
screen-space target are already sub-pixel and do not need extra node descent.

## 3. Triplanar displacement

Displacement uses the same mapping modes as the material:

* **Triplanar**: world-space XY/XZ/YZ projections with the existing
  dead-zone/exponent weights from the geometric normal. The three height
  samples are blended *before* the displacement is formed, so projection
  transitions remain continuous and no UV seam is introduced.
* **Single projection / Angular / Custom**: the dominant mapped UV is sampled,
  matching the old displacement path.

The per-vertex UV scale (`OctreeNode::data`, painted by the
`TextureCoordPainter`) is used, multiplied by the material frequency. Negative
world coordinates are handled by the existing mirrored projection convention.
Height textures are sampled at the cell-scale integer mip LOD returned by
`rmDisplacementHeightLod()`, and the displaced normal uses the same LOD so
geometry and normals agree; texture detail finer than the owning octree cell is
filtered. The field only depends on world position + material + owning cell LOD,
not on the camera, so camera and shadow rays see the same surface.

`displacementTexture` selects another material's height layer through the brush
map; the owner material's invert-U/V flags are still applied. The special value
`-2` selects a procedural world-space 2D Perlin field in the same projection
frame (the "procedural displacement function" path), so no height texture is
required.

### 3.1 Secondary SDF scale patterns

The alternative source is a **GPU-only secondary SDF**: a procedural scale
pattern that is added to the displacement field but never stored in the
octree. A material selects it with `displacementPattern`:

* **Triangular scales** — a staggered grid of isosceles scales. Each scale's
  tip points along `-velocity`; its base is on the trailing side.
* **Hexagonal scales** — a staggered grid of pointed hexagons using the same
  `-velocity` orientation.
* **Perlin noise** — animated 2-octave 3D FBM, advected by the full segment
  velocity vector.
* **Ridged noise** — animated 3-octave `(1 - |Perlin|)^2` field. The abs fold
  produces sharp ridge crests instead of the smooth Perlin undulation; the
  field is advected by the segment velocity and uses the same repeat/wavelength
  contract as the Perlin mask.
* **Voronoi cells** — animated cellular field. In the CSG modes it is a true
  3D jittered lattice evaluated live on the GPU: the sign is inverted relative
  to a wall Voronoi, so the cell interiors are solid and the border gap is
  carved away (an intersection keeps the cells, not the walls). The lattice is
  advected by the segment velocity and each seed orbits its cell centre, so the
  cells keep animating. The Displace mode keeps the 2D cellular mask in the
  same cylindrical frame, advected by velocity and time.
* **Platonic solids** — tetrahedron, cube, octahedron, dodecahedron and
  icosahedron reliefs, one per pattern cell. Each cell spins around the
  pattern axis with a cell-specific phase while the lattice itself is
  advected by velocity and time.
* **Sphere / cone / cylinder** — the shared geometric-primitive path. A
  sphere is one radius; a cone/cylinder is a finite frustum with radius,
  height, optional truncated top radius and optional cylinder caps. Per-cell
  variation jitters the position and shrinks the size while keeping the solid
  inside its repeat cell. The primitive axis is either the stroke velocity, a
  fixed world axis, or the Aim surface normal (resolved on the CPU).
* **Stellated icosahedron** — the existing star primitive reused as a GPU
  field: one pyramid per icosahedron face (`spikeHeight = 0.8`), normalized to
  unit circumradius. The 20 base planes and 60 lateral planes are unioned
  conservatively; bounding-sphere lower bounds keep the sharp spikes stable
  under raymarching. The field is never stored in the octree.

The solid patterns can transform into one another. `displacementPatternTarget`
selects a destination and `displacementPatternBlend` moves the zero set from
the source to the destination. Both shapes use the shared cell frame; source
and target dimensions are carried independently. The shader mixes conservative
world-space fields, optionally eases the transition and can ramp the blend
along the pattern axis. At `0` and `1` it takes explicit endpoint branches so
the original source and destination geometry is reproduced exactly. The star,
Platonic reference circumradii and the blend math are detailed in
`docs/specs/secondary_sdf_blending.md`.

The scale masks (triangles, hexagons) and the Voronoi mask use a cylindrical
frame around the brush segment velocity:
`u = dot(p, axis)`, `v = angle(p - axis * dot(p, axis)) * radius`. Using a
stable world-frame cylinder instead of a per-sample tangent frame is what
keeps the scalar field continuous across octree cells. `u` animates from
`appTime - segmentTime` and `v` uses the local radius, so triangles/hexagons
stay cell-sized around the trail. The Perlin and ridged-noise masks use a 3D
domain `q = p / repeat + velocity * age / repeat` with the same age drift, so
the noise travels along the stroke and remains continuous across cells. The
pattern height is multiplied by `displacementPatternDisplacement`,
`displacementStrength` and the segment intensity, then clamped to the same
conservative bound used by the march. The CSG step applies an extra
conservative scale for the sharp ridged mask so its crests cannot overstep the
half-distance bound.

The solid patterns (Platonic and the new primitives) share one world-space
cell lattice and orientation frame. Local `+Y` follows the selected axis, the
lattice is advected by velocity/time, and each cell has a stable hash phase.
Sphere/cone/cylinder evaluate a true local signed distance and multiply it by
the repeat to obtain a world-space field, so the CSG step remains
mathematically consistent. The radius/height are clamped to fit inside one
cell (0.49/0.98 of the repeat); an oblique axis applies an additional uniform
fit so the rotated solid's world support still fits the cell. Variation only
shrinks the solid and its jitter is bounded by the remaining cell margin, so
no neighbour-cell search is required.

`displacementPatternOperation` selects how the secondary field combines with
the primary octree SDF:

- **Displace** — the historical path: the pattern becomes a signed surface
  offset, `F = d_primary - h(pattern)`.
- **Union** — `F = min(d_primary, d_secondary)`.
- **Intersection** — `F = max(d_primary, d_secondary)`.
- **Subtraction** — `F = max(d_primary, -d_secondary)`.

The CSG modes use the pattern's signed field (Platonic solids use their local
cell distance; primitives use their world-space distance; mask patterns become
a signed relief scaled by the pattern displacement; blends use a mix of two
conservative world fields). Both the raymarch and its inherited-LOD shadow ray
evaluate the same combined field, so the visible surface and its shadow agree.
CSG hits use a finite-difference gradient of the combined field for the shading
normal.

A same-material CSG crossing can straddle an octree cell boundary. The march
now detects the cross-node case (`prevD > 0`, first sample in the new node
`<= 0`) and accepts the node-entry sample as a front crossing. This keeps flat
destination faces and cylinder caps from being skipped when their plane lies
near a cell face. The cross-node hit uses the same secondary field and the
continuous trilinear primary field, so the camera, shadow, normal and depth
paths still agree. The primary march also accepts entry-face crossings across
node/LOD changes and after skipping an all-outside child for the base field,
where the same-material gate is unnecessary; this keeps steep capped-cylinder
terrain from tunnelling through coarse parent/child field mismatches.

`BrushEntry` carries the authoring fields and the last segment
`(secondarySdfSegmentTime, secondarySdfVelocity, secondarySdfIntensity)`, plus
the shared primitive radius/height/top radius/variation/axis/caps. Keyboard and
gamepad brush translation compute velocity as `worldDelta / deltaTime`;
gamepad intensity is the normalized stick/trigger magnitude, keyboard
intensity is 1. Defaults are `(0, +Y, 1)` and can be edited in the Brush 3D
widget. Applying the brush synchronizes the fields into the material's packed
GPU block; selecting a different brush does not retroactively change an
already-painted material until it is applied.

The catalogue's Directional Sphere test shapes paint the dedicated pattern
materials through `scenePatternMaterialBase() + pattern id - 1`, covering the
mask patterns and the Platonic solids; their material slots live in the
runtime pattern block, not at hard-coded indices. The
focused `VULKAN_PATTERN_TEST=1` scene uses fourteen swept spheres over a slab,
covering all patterns including sphere, cone, cylinder, the stellated
icosahedron, ridged noise and the live animated Voronoi cells. The `VULKAN_BLEND_TEST=1`
scene stamps five primary envelopes with blend values `0/0.25/0.5/0.75/1` for
the mandatory pairings. Both scenes show the pattern/field clearly in debug
view 52. All patterns are GPU-only: the octree stores just the swept-sphere
primary.

## 4. Normals

The shading normal is

```
N = normalize(grad(F)) = normalize(grad(d_base) - grad(h))
```

Accepted displaced/CSG hit normals (primary `rmCsgNormal`/`rmDisplacedNormal`,
GI/continuation `rmIndirectGeoNormal`, shadow/AO/reflection/refraction callers)
use an adaptive **six-tap central difference of the canonical final field**
`rmFinalFieldCentralNormal`:

```
grad(F) ~= (F(p+h x) - F(p-h x), F(p+h y) - F(p-h y), F(p+h z) - F(p-h z)) / (2h)
```

with `h = clamp(max(eps, 2e-4 * cellSize), 1e-5*max(1,|p|), 0.45 * faceDist)`
so the stencil follows the hit pixel footprint, has a cell-relative precision
floor, and never mixes neighbour cells. `F` is sampled through the canonical
`rmEvaluateSurfaceGeometry()` with snow/effects/procedural/Graph/pattern-CSG/
displacement flags, so the normal always matches the final displaced zero set
(base + scalar/CSG displacement + geometric effects + snow). Degenerate or
non-finite gradients retry once with a wider cell-clamped stencil and then fall
back to the base/precomputed node normal. `dispAtHit` is still reported for
debug displacement views (`DISPLACEMENT_MAGNITUDE`/`BOUNDS`). The old
four-vertex tetrahedral displacement-gradient approximation (and the separate
`grad(base) - grad(disp)` split for legacy height displacement) is removed
from these octree paths; the ring's blended per-cell base normals are still
used for the undisplaced path (raster-parity normal smoothing across cell
boundaries); with displacement active the true displaced normal replaces them
for lighting, visibility, shadow bias, AO and secondary rays.

The base normal is recomputed only for the inverse mapping used to recover the
undisplaced shading point; it is not used as the surface normal.

## 5. Depth integration

The fullscreen raymarch writes `gl_FragDepth` from the actual displaced hit
position:

```
clip = viewProjection * vec4(hitPos, 1)
gl_FragDepth = clip.z / clip.w
```

The pass keeps the existing D32 depth attachment, compare op and viewport. It
depth-tests and depth-writes exactly like the old terrain pass, so the displaced
surface occludes and is occluded by rasterized geometry through the same depth
buffer. The water pass, composite, droplets and any depth reconstruction keep
their existing solid-depth dependency. No depth convention was hardcoded; the
projection matrix already carries the engine's clip-space convention.

## 6. Shadow integration

### Self-shadowing / terrain-to-terrain

`solidShadowTrace()` marches the same solid-layer roots from the shaded point
toward the sun. Because it calls the same `rmField()` / `rmRootTestBox()`, the
shadow ray intersects the displaced zero set, not the base surface.

The shadow ray is locked to the effective LOD of the primary hit
(`rmInheritedLodSize = rmNodeSize(hitNode)`). Its descent condition is
`nodeSize > inheritedCellSize`; once a cell reaches that size it is sampled
and the traversal never descends further. There is no distance, screen-space
or camera-dependent LOD selection in the shadow path. If the inherited size is
not stored in a region (leaf above it, pruned/non-surface child, cross-layer
level mismatch), the explicit fallback samples the only existing
representation and sets the `ShadowLodMissing` diagnostic.

One exact skip stays enabled for secondary-SDF CSG: an all-outside (Empty)
child of a confined mode (intersection/subtraction) cannot contain the combined
zero set because `max(base, secondary)` and `max(base, -secondary)` keep the
positive sign of `base > 0`. The shadow march and the camera march both skip
those children instead of sampling the parent's coarse trilinear field (which
otherwise dips negative just outside the fine surface and caused false shadow
stipple on the directional Perlin/Voronoi test scenes).

The ray starts at the displaced hit, lifted along the displaced normal by

```
eps  = max(lodCell * 2e-3, 1e-4)
bias = max(4 * eps, displacementBound * 0.05, fragShadowBias)
bias = max(bias, 0.05 * lodCell)
origin = hit + normal * bias + 0.05 * bias * lightDir
```

so a peak cannot shadow its own surface, while the bias scales with the
inherited cell size and material amplitude instead of a fixed world constant.
The factor 4 clears the camera march's accepted hit band: `rmHitEpsilon()`
can accept a hit up to one cell-epsilon OUTSIDE the trilinear zero set (or
marginally inside it after refinement), so a one-epsilon lift left the shadow
origin in the same residual band. The `0.05 * lodCell` floor clears the broad
negative trilinear pockets around coarse inherited cells.
The CSG term is needed because a secondary-SDF field is not a distance field:
its hit-epsilon shell can be several node-epsilon widths wide in world units,
and without the pattern-feature bias the shadow ray starts inside that shell
and false-self-shadows pixel by pixel (shallow Perlin/Voronoi/platonic fields).

Occlusion is proven by an inside sample (`d <= 0`), a sign change at the next
conservative sample, or a **converging acceptance band**. Conservative stepping
`dt <= eta * d / L < d / |slope|` guarantees that a ray entering a smooth solid
approaches the zero set asymptotically without ever sampling a negative value,
so a sign-only test silently misses smooth cast shadows. Conversely, treating
every positive sample with `|d| <= eps` as contact made coarse terrain cells
self-shadow while seams stayed lit (the field magnitude is not a world distance
when the interpolated gradient drops below one). `rmShadowMarchRoot()`
therefore remembers whether the current sample lies inside the cell-scaled
acceptance band (`d <= eps`) and looks at the next conservative sample: if the
field strictly decreases (`dNext < d`) the ray is converging on a front
crossing and occludes; if it increases the ray is leaving the receiver or
grazing away. The test uses only field values, so base, displaced, procedural
and secondary CSG fields follow the same rule. After an inside sample,
samples within `1.5 * bias` of the origin still skip the owning cell to clear
residual trilinear pockets on the receiver itself; the converging acceptance
band is also disabled inside that near-origin band.

Soft shadows use the standard SDF penumbra estimate
`visibility = min(visibility, k * fieldDistance / rayDistance)`; the shader
skips the first few bias lengths and `k = 0` preserves hard shadows.

There is no raster CSM term: the engine has no shadow maps, cascades or EVSM
receiver path. Rasterized vegetation keeps ambient/cloud shading only because
it is not part of the octree SDF representation.

## 7. Ambient occlusion and secondary effects

The material AO texture is unchanged. When AO is enabled and the hit material
uses displacement, a four-probe hemisphere SDF occlusion term is evaluated on
the displaced field and multiplied with the texture AO:

```
occ += clamp((0.35 * radius - F(probe)) / (0.35 * radius), 0, 1)^2
ao  = 1 - 0.5 * occ
```

The probe radius covers `2 * maxAbs` and half a feature wavelength, clamped to
the hit cell. A plane contributes zero because its SDF distance along a tilted
probe is larger than the threshold. This makes displaced peaks/overhangs
darken crevices, not just tint them with the albedo map.

Water reflection and refraction rays (`rmMarchSolidRoots`) use the same field
and the same displaced hit normals as the camera ray, so secondary hits see the
same geometry. The solid environment reflection is procedural sky (there is no
raster scene-color trace for SDF terrain), and that is unchanged.

## 8. Debug views

The Settings debug combo includes:

| View | Shows |
|---|---|
| Original SDF Surface | Base isosurface (displacement bypassed; march and normals use the base field) |
| Displacement Magnitude | Signed `h / bound` (green = outward, red = recessed) |
| Displacement Bounds | Green inside the conservative band, red outside |
| Displaced Normals | `normal(grad(F))` encoded as RGB |
| Displacement March Iterations | Iteration heat of the accepted primary march |
| Displacement Conservative Step | Last accepted step length relative to one pixel |
| Displacement Intersection Residual | `|F|` at the refined hit / hit epsilon |
| Displacement Shadow Ray | R = shadow-ray step heat, G = final occlusion term |

The views are produced by the same march that shaded the hit; they are not a
parallel approximation.

## 9. Performance

The implementation reuses the existing octree table, root sorting, child-cell
clamping and node payload cache. New costs are:

* one or two displacement texture taps per field evaluation (only when the
  material disables legacy mode; legacy was already sampling height maps),
* cell-scale height mip LOD and matching conservative clearance/lip steps,
* six canonical final-field samples at each accepted displaced/CSG solid hit
  for the central-difference normal (one wider retry only on degenerate
  gradients; debug displacement telemetry adds one sample in the two debug
  modes),
* four field probes at each accepted solid hit when AO + displacement are on,
* one shadow-ray march per shaded surface hit (bounded by the inherited LOD,
  the configured maximum distance and the step budget).

Outside the displacement band the step is the same base-SDF distance step as
before, so flat/unmapped materials pay nothing. The shadow ray stops at the
first occluder and is capped by `shadowMaxDistance` / `shadowMaxSteps`. The new
path can be A/B tested
without touching materials through the global flags; the legacy path remains
bit-compatible with the legacy tessellation bump but now also requires
`ubo.displacementEnabled` (the displacement master suppresses legacy height
displacement too).

`scripts/bench_raymarch_displacement.sh` runs the deterministic benchmark
camera with displacement off/on and prints the octree march timing from
`logs/run.log`. On the reference AMD Radeon 680M the cost is dominated by the
in-band step count; lowering the amplitude/frequency reduces the band and the
step count. Measured debug-build behaviour (1280x720, deterministic slab +
sphere test scene, geometry filling the view):

| Configuration | Measured `[frame]` |
|---|---|
| Displacement off, deterministic scene | below the app's 100 ms print threshold (≈70–90 ms) |
| amp 1.0, freq 1, AO + SDF shadows | avg 106 ms (100–118) |
| amp 1.0, freq 1, SDF AO off | avg 106 ms (100–133) |
| amp 0.4, freq 16 | avg 105 ms (100–117) |
| amp 8.0, freq 2, AO + SDF shadows | ~700–1000 ms |
| Full 15 km procedural map, amp 0.5 | ~650–750 ms for the first ready frames (debug build) |
| Blend scene, 5 envelopes, target disabled | ~271 ms |
| Blend scene, sphere -> cylinder | ~294 ms |
| Blend scene, sphere -> star | ~354 ms |
| Pattern test from the blend extension, 13 objects, star disabled | ~333 ms |
| Pattern test from the blend extension, 13 objects, star enabled | ~525 ms |

The star field evaluates 80 planes plus 20 bounding-sphere lower bounds per
sample; the one star object adds roughly 190 ms to that crowded 13-object test
scene. It adds no octree nodes or draw calls. The blend scene's cylinder
transition adds about 8% over the no-target baseline, while the star target
adds about 31%.

The full procedural map is already close to the Radeon 680M's watchdog budget
even **without** displacement (the latest baseline `logs/run.log` shows
~0.5 s frames followed by a device loss after a long run). Enabling the
shadow rays on that map can also cross the watchdog; use a bounded
`shadowMaxDistance` and a small step budget. Use the deterministic test scene for
validation and a small amplitude (≤1 m) on the full map. A release build and a
smaller raycast resolution are the next steps for real-time use.

Run the acceptance sweep with:

```
VULKAN_TEST_FRAMES=24 ./scripts/test_raymarch_displacement.sh
```

It covers baseline, positive/negative amplitude, high frequency, offset/bounds,
procedural source, AO off, the displaced-normal debug view, the 14-pattern
scene, CSG modes, the five blend values, the mandatory blend pairings, fixed
axis, stroke ramp, subtraction and the full-map smoke case. It fails on any
validation error or device loss. `VULKAN_DEBUG_MODE=<id>` selects any debug
view headlessly; `VULKAN_BLEND_TEST=1` selects the blend scene.

## 10. Known limitations

* The base field is a trilinear reconstruction, not the exact analytic scene
  SDF. Displacement is added to that reconstruction; a cell with one unknown
  corner (INFINITY sentinel) interpolates over its finite corners, as before.
* Height textures are sampled at a cell-scale integer mip LOD
  (`rmDisplacementHeightLod`, one mip texel about one octree cell edge), so
  sub-cell height texture detail is filtered rather than marched; a one-texel
  spike below the cell scale is missed, exactly as a rasterizer misses
  sub-pixel geometry. The conservative height bound `N_eff = max(N / 2^lod, 1)`
  matches the sampled mip. The material frequency control remains the
  tiling/authoring contract for the texture coordinate scale.
* Node material changes are cell-quantized during the march. The shading
  blend and the hit-time ring reconstruct the raster per-vertex material
  transition, but two adjacent cells with very different displacement
  amplitudes can still show a small geometric step at their shared face. The
  same limitation exists in the legacy tessellation path.
* The SDF shadow ray inherits the primary hit's LOD, so a distant coarse hit
  casts a coarse shadow. This is deliberate: it guarantees shadow and image
  evaluate the same representation.
* The secondary-SDF segment is material-level: the latest dragged segment
  orients/animates the whole material. Voxels do not store a segment id, so a
  later stroke reorients earlier stamps of the same material. This is the
  explicit trade-off for keeping the secondary SDF out of the octree.
* CSG operations evaluate the secondary pattern as a global signed field.
  `Intersection` can remove most of the primary shape and `Union` adds the
  periodic pattern volumes around it; use a large repeat and a localized
  platonic pattern when only a surface-scale relief is desired. A destination
  surface buried inside a much larger, coarse primary solid depends on the
  traversal reaching it; the cross-node fix covers shared cell faces, but a
  low-LOD interior target can still be under-sampled. The blend test scene
  places the primary at the blended envelope.
* The stellated icosahedron is a conservative plane/union field, not an exact
  triangle-distance SDF. Its spike tips remain sharp; a CSG field containing
  the star uses a smaller hit tolerance to avoid its near-zero circumsphere.
  It costs more than the 20-plane Platonic fields.
* A spatial blend ramp adds `|dB-dA| * dt/ds` to the gradient. The ramp length
  is clamped to at least one repeat and the CSG step is reduced conservatively;
  extremely short ramps are filtered detail. A three-stage
  sphere -> cylinder -> cone chain is authored with separate materials/strokes,
  not one two-target control.
* Procedural 3D SDF materials are true CSG volumes combined with the base
  terrain inside a bounded shell `|d_base| <= R`; the shell confinement prevents
  the periodic material lattice from filling empty space away from the surface,
  at the cost of clipping any component that would extend farther than `R`.
  The world-scaled material SDF is an approximate conservative distance field
  (not an exact Euclidean SDF), so the march relies on the declared physical
  relief bound and profile wavelength.
* Water is never displaced by the solid material height map (the Gerstner
  swell is a shading normal/height offset, not a change of the lake's SDF
  interface); this preserves the existing water/terrain contract. The SDF
  water shading path consumes the existing per-layer `WaterSettings`
  foam/volumetric fields through `shaders/includes/weather/WaterFoam.glsl`
  (near-shore depth-gated breaking-crest whitewater, refracted-depth shoreline contact foam,
  single-scattering water-column in-scatter); existing debug views 33/35/37
  are implemented there and no extra secondary ray is launched when
  refractions are gated off.
* The reflection path is environment-only for solid terrain, as before; there
  is no screen-space SDF reflection ray that could show displaced geometry in
  a mirror. Water reflection/refraction rays do traverse the displaced field.

## 11. Future improvements

* Precompute a per-layer maximum height slope on the CPU/GPU upload path and
  feed it into `L_h` for a data-derived bound independent of the cell-scale
  mip resolution.
* Add a per-material displacement LOD / max step clamp to trade precision for
  fill rate on lower-end GPUs.
* Use a shared hierarchical empty-space skip that is displacement-aware (the
  current skip is suspended inside the band, which is correct but not optimal).
* Add a compute-side acceleration structure for shadow rays (the current path
  re-traverses the node table per shaded fragment).
* Extend the displacement texture selector to a full material slot with
  independent invert/offset controls in the editor.

## 12. Files

| File | Role |
|---|---|
| `src/core/types/MaterialProperties.hpp` | CPU material controls |
| `src/render/gpu/ssbo/Material.hpp` | Packed GPU material (+3 vec4: displacement/pattern/segment) |
| `src/render/gpu/resources/MaterialManager.cpp` | CPU -> GPU packing |
| `shaders/includes/octree/DisplacementField.glsl` | Shared field/material sampling/wavelength, blend math, star field |
| `shaders/includes/octree/RaymarchPrelude.glsl` + `RaymarchField/RootSchedule/Refine/HitAccept/Primary/AO/HitResolve/Shadow/SolidRoots/CompactTrace/GI/WaterSurface.glsl` | Shared field/traversal state and per-operation camera march, LOD-locked SDF shadow ray, CSG step, cross-node hit, AO and GFX/secondary traces |
| `shaders/includes/octree/RaymarchShadeBody.glsl` + `RaymarchWaterReflection.glsl` / `RaymarchWaterRefraction.glsl` | Hit shading, debug views and split water reflection/refraction lobes (one shared layered SOLID-root call site) |
| `shaders/renderer/octree/OctreeRaymarchTrace.frag`, `OctreeRaymarchShade.frag`, `OctreeRaymarchWaterShade.frag` | Split trace + solid/water shading path, built as flat (`*Flat.frag.spv`, `OCTREE_NO_PROCEDURAL_SDF`) and full procedural variants; trace/telemetry procedural modules are geometry-only |
| `shaders/renderer/octree/OctreeRaymarchTelemetry.frag` | March-only telemetry views (13 displacement/normal/shadow/LOD diagnostics; lazy pipeline, no shading body), flat and procedural geometry-only variants. `OctreeRaymarch.frag` is dormant and not built. |
| `shaders/includes/procedural/ProceduralMaterial3D.glsl` | True 3D composite evaluator; `OCTREE_PROCEDURAL_GEOMETRY_ONLY` compiles out shading fBm/albedo/relief helpers and styling-only bump/accent-mask work for the march-only trace/telemetry variants |
| `shaders/includes/RayVisibility.glsl` | Per-pixel visibility/opacity map, class-aware rejection and early termination |
| `vulkan/renderer/octree/OctreeRaymarchRenderer.*` | Node-table pipeline + record path |
| `src/ui/widgets/textures/MaterialsTab.cpp` | Material/texture and pattern displacement editor |
| `src/ui/widgets/Brush3dWidget.cpp` | Secondary-SDF authoring and segment defaults |
| `src/ui/widgets/components/SecondarySdfControls.hpp` | Shared primitive/blend editor |
| `src/ui/widgets/RaymarchWidget.cpp` | Global path / AO switches |
| `src/ui/widgets/SettingsWidget.cpp` | Shadow softness / max distance / max steps |
| `src/world/scenes/SceneDocumentScene.hpp`, `src/app/scenes/SceneTypeRegistry.cpp` | Five-value blend-test scene |
| `docs/specs/secondary_sdf_blending.md` | Blend/star technical report |
| `scripts/test_raymarch_displacement.sh` | Headless A/B + secondary-SDF/blend validation test |
| `scripts/test_shadow_march.sh` | Directional SDF shadow-march regression (hard/soft shadows ON vs OFF) |
| `scripts/bench_raymarch_displacement.sh` | Timing A/B |
| `scripts/bench_procedural_testshape.sh` | Loaded/procedural TestShape Cube default/fullscreen Minimal-flat and displacement benchmark + trace SPIR-V size guard and variant-binding assertions |
