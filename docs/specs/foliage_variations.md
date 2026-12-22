# Foliage variations for the procedural tree presets

Status note: the SDF foliage volumes described in this report are no longer
stamped into the tree octree, and the old `FoliageDistanceFunction` primitive
itself was removed as dead code; the shape/profile notes below are retained
as historical rationale for the leaf-card parameters. The current framework
extends these parameters with `FoliageArchitecture`, `FoliageDistributionMode`,
`windResponse`, `seasonalDrop`, `autumnColor`/`autumnMix`, whorl/along-branch/
cluster placement controls and the species profile registry under
`src/world/trees/species/`; see [`procedural_tree.md`](procedural_tree.md) and
[`src/world/trees/foliage/README.md`](../../models/tree/foliage/README.md). `TreeHandler::applyToOctree()` now emits branches
only; the generated foliage clusters feed the default runtime SDF-repetition
leaf-cluster scene (`SdfVegetationSceneBuilder`), the instanced leaf-card system
used when `sdfVegetation.sdfLeaves=false` (see `docs/specs/foliage.md`) and the
impostor bake. The placement, shape and palette parameters below still
configure those clusters.

Status: implemented in `src/world/trees/TreeParameters.hpp`, `src/world/trees/TreePresets.hpp`,
`src/world/trees/TreeGenerator.hpp`,
`src/world/trees/TreeHandler.hpp`, `widgets/TreeWidget.{hpp,cpp}` and a one-line
editor-state fix in `src/app/MyApp.cpp`. The Space Colonization growth, branch
capsules, taper functions, crown construction and octree insertion architecture
are unchanged; this report covers the foliage work only.

## 1. Existing implementation analysis

Before the change the foliage path already existed but was mostly dormant:

- `TreeParameters` contained a full `FoliageParameters` value, including
  shape, bump mode, placement, colors and a material index.
- `treePresetParameters()` disabled foliage in the shared preamble. Only
  `Generic`, `Paper7` and `Paper12` re-enabled it, so eleven of the fourteen
  paper archetypes produced bare branch skeletons.
- `TreeGenerator::placeFoliage()` walked nodes in growth order, applied a
  uniform `density` gate, and stopped as soon as `maxClusters` was reached.
  Because growth order starts at the trunk and reaches the outer twigs last,
  the cap could be consumed before the fine canopy was sampled. It also
  allowed foliage on any node that passed the depth test, including the
  trunk, and used a purely radial XZ offset with a random full-circle spin.
- `FoliageDistanceFunction` treated every shape as an ellipsoid with a
  scalar "carve" added near the tips. Five enum values existed, but Round,
  Lanceolate and Needle differed only by the size of that carve; none had a
  distinct profile. The Lobed shape had angular notches but no longitudinal
  scallops.
- Bump functions displaced by `amplitude * minHalf`, which could inflate a
  thin Needle/Lanceolate cluster into a shape wider than its own silhouette.
  Sine used a 2*pi phase multiplier that produced twice as many cycles as the
  frequency value suggested.
- The foliage bounding sphere used `max(halfX, halfY, halfZ)`. For an
  elongated cluster the true corner radius is `sqrt(hx^2+hy^2+hz^2)`, so the
  sphere could be too small; a cube near a leaf tip could be classified as
  disjoint by `Octree::shape()` and lose surface geometry.
- The editor exposed most fields but as one flat list. It did not expose
  material index or the minimum branch order, did not group controls, and the
  application marked the tree editor inactive for every paper preset
  (`treeActive` was true only for `TestShape::GeneratedTree`).
- The 2D preview always drew circles, so the five shapes were not
  distinguishable before a scene rebuild finished.
- `.scene` files store octree nodes only; `TreeParameters` are not part of the
  serialized scene format.

## 2. Changes made

### 2.1 Parameters

`FoliageParameters` gained `minBranchOrder` (default 1). Zero explicitly
allows foliage on the trunk (apart from the near-root radius guard), one skips
the trunk, and higher values keep foliage on progressively finer laterals.
Every other field already existed and remains per-tree value state.

### 2.2 Presets

`treePresetFoliage(TreePreset)` now returns the complete foliage
configuration for each archetype. `treePresetParameters()` assigns it before
the skeleton switch, so selecting a paper preset loads branches and foliage
together. `Generic` returns the historical default block unchanged; no preset
is left as a bare skeleton. The per-preset values are listed in section 3.

### 2.3 Placement

`TreeGenerator::placeFoliage()` was rewritten without touching the growth
algorithm:

- candidates must pass the depth fraction and `minBranchOrder`;
- an additional radius guard rejects near-root order-0 segments when the
  trunk is explicitly allowed;
- candidates receive a deterministic weight from depth, branch order and
  relative radius (favour deep, thin, high-order twigs);
- an Efraimidis-Spirakis key (`u^(1/weight)`) gives a stable weighted random
  order, so the cluster budget cannot be consumed by the growth order;
- the target count is `min(maxClusters, round(density * eligible))`;
- a surface pre-filter and a final surface test use the existing crown
  envelope metric when `surfaceOnly` is enabled;
- clusters are oriented with their long axis on the branch and their face
  biased along the crown-envelope normal, with a bounded random spin;
- the outward offset follows that envelope normal instead of a radial XZ
  direction, which also works for fan and umbrella crowns;
- a small minimum spacing rejects duplicate volumes at forks.

The same RNG seed reproduces the same cluster count, positions and axes.

### 2.4 Leaf shapes

`FoliageDistanceFunction` now uses a normalized cross-section profile
`profile(ux)` in the leaf frame (X along the branch, Y across the leaf, Z out
of the leaf plane):

| Shape | Profile | Intent |
| --- | --- | --- |
| Round | `sqrt(1 - ux²)` | rounded ellipsoidal volume |
| Elliptic | `(1 - ux²) * (1 + 0.35*ux²)` | broad body, linear taper to a pointed tip |
| Lanceolate | `0.72 * (1 - |ux|)` | narrow, linearly tapered to points |
| Lobed | elliptic base x angular notch x longitudinal scallop | six marginal indentations plus three scallops per side |
| Needle | `0.34 * (1 - |ux|)` | very narrow, elongated and pointed |

The volume is `{ |ux| <= 1, radial <= profile }`. The returned value is
`max(axial_gap, radial_gap)`: both are conservative lower bounds, and the
maximum keeps the sign correct outside the tips. This under-estimates the
magnitude for elongated axes, which is safe for the octree's corner sampling
and avoids punching holes.

### 2.5 Surface deformation

All seven modes remain independently selectable: None, Perlin, Sine, Saw,
Decay, Bell and Spikes. Changes:

- amplitude is clamped to `[0, 1]` and multiplied by the local shape profile,
  so a Needle does not receive the same absolute displacement as a Round
  cluster and pointed tips fade smoothly;
- Sine now uses one cycle per frequency unit across the `w` range instead of
  two;
- the noise/sine phase includes the cluster centre, so neighbouring volumes
  do not share an identical deformation phase;
- the bump remains a displacement of the existing SDF, not a mesh effect.

### 2.6 Bounding sphere and octree integration

`getSphere()` now uses the half-extent diagonal
`sqrt(halfX² + halfY² + halfZ²)` and the operator norm `max(|scale.x|,
|scale.y|, |scale.z|)` of the model transform, plus the amplitude margin. This
covers the rotated, anisotropic, deformed volume. Since the branch-only change,
`TreeHandler::applyToOctree` collects every branch capsule into one
`TreeGeometry` union and applies the complete tree once; foliage clusters are
instanced leaf cards (or, with the default `sdfLeaves` path, converted by
`SdfVegetationSceneBuilder` into `SDF_PRIM_LEAF_CLUSTER` SDF-repetition volumes
in the generic SDF renderer; see [`foliage.md`](foliage.md) and
[procedural_tree.md](procedural_tree.md#whole-tree-sdf-union)).

### 2.7 Colors and material

The color blend is now `mix(primary, secondary, noise * variation)`, matching
the editor text that variation 0 uses only the primary color. `materialIndex`
is exposed in the editor and passed to the existing `SimpleBrush`; the
per-cluster HSV tint is unchanged and is tuned relative to the green
`Grass_001` material.

### 2.8 Editor

The Tree Editor now:

- stays active for every tree preset, not only `GeneratedTree` (MyApp fix);
- groups controls into Shape, Placement, Surface deformation and Appearance;
- exposes enable, shape, deformation mode, frequency, amplitude, rotation,
  density, depth fraction, minimum branch order, base size, size variation,
  length/width/thickness, outward offset, maximum clusters, surface-only and
  threshold, foliage seed, primary/secondary colors, color noise frequency,
  color variation and material index;
- shows "Tree modified from the preset defaults." when the current snapshot
  differs from the preset/Reset defaults;
- draws oriented glyphs (circular, elliptical, lobed star, thin needle) in the
  2D preview so the selected silhouette is visible immediately.

Preset selection still uses the existing TestShape/preset semantics: choosing
a different paper preset seeds the new defaults; Reset restores the active
preset; edits stay in the active tree's `TreeParameters` and do not touch other
tabs or the preset function.

## 3. Foliage assigned to the 14 Paper presets

All values below come from `treePresetFoliage()`.

| Preset | Shape | Deformation | Density | Max clusters | Surface-only | Base size |
| --- | --- | --- | --- | --- | --- | --- |
| Paper 3a - Dense | Round | Perlin | 0.55 | 200 | yes | 0.042 |
| Paper 3b - Open | Elliptic | Sine | 0.40 | 120 | yes | 0.058 |
| Paper 3c - Smooth Sparse | Lanceolate | Sine | 0.35 | 110 | yes | 0.055 |
| Paper 3d - Very Sparse | Elliptic | None | 0.28 | 70 | no | 0.065 |
| Paper 4a - Fan Shrub | Lobed | Spikes | 0.62 | 150 | no | 0.050 |
| Paper 4b - Fan, Wiggly | Elliptic | Saw | 0.50 | 130 | yes | 0.052 |
| Paper 5a - Spreading | Round | Perlin | 0.55 | 200 | yes | 0.052 |
| Paper 5b - Spreading, Wiggly | Elliptic | Sine | 0.48 | 170 | yes | 0.054 |
| Paper 6a - Columnar | Needle | None | 0.58 | 200 | no | 0.060 |
| Paper 6b - Conical | Needle | Perlin | 0.62 | 220 | no | 0.058 |
| Paper 7 - Envelope Shrub | Round | Perlin | 0.55 | 140 | yes | 0.050 |
| Paper 8 - Mature Tree | Elliptic | Bell | 0.55 | 240 | no | 0.050 |
| Paper 9 - Pendulous | Lanceolate | Decay | 0.50 | 200 | no | 0.055 |
| Paper 12 - Leafy Tree | Elliptic | Perlin | 0.55 | 170 | yes | 0.060 |

`Custom / Generic` keeps the previous default: Elliptic, Perlin, density 0.60,
180 clusters, no surface-only restriction, size 0.060.

Design notes by family:

- **Dense/open broadleaf (3a/3b)**: small round clusters in the shell for the
  dense crown; larger, fewer elliptic masses with a sine ripple for the open
  crown.
- **Sparse broadleaf (3c/3d)**: long lanceolate leaves follow the smooth limbs;
  the very sparse tree uses a few large clean elliptic clusters and no bump so
  the skeleton stays readable.
- **Fan shrubs (4a/4b)**: a filled fan with broad lobed leaves and spikes for
  4a; a shell-biased, saw-rippled elliptical canopy for the wiggly 4b.
- **Spreading trees (5a/5b)**: round vs elliptic canopy and Perlin vs sine
  ripple, both shell-biased so the decurrent crown reads as a canopy rather
  than a solid ball.
- **Columnar/conical (6a/6b)**: narrow needles, filled volume (not shell-only),
  no bump for the smooth column and fine Perlin jitter for the conifer cone.
- **Shrub (7)**: the existing purple round flower clusters, shell-only.
- **Mature tree (8)**: a full 240-cluster elliptic canopy with the bell
  deformation for soft directional swells.
- **Pendulous (9)**: long lanceolate leaves with the decay mode, and no
  surface-only restriction because weeping branches hang outside the umbrella
  envelope.
- **Leafy tree (12)**: the established green elliptic canopy, now with a
  slightly larger cap so the preset reads as fully leafy.

## 4. Editor controls added/changed

The Foliage section is now subdivided with `SeparatorText`:

- **Shape**: foliage shape dropdown (five entries).
- **Placement**: density, minimum depth fraction, minimum branch order, base
  size, size variation, length/width/thickness, outward offset, maximum
  clusters, surface-only, surface threshold, foliage seed.
- **Surface deformation**: mode dropdown (seven entries), frequency,
  amplitude, rotation.
- **Appearance**: primary/secondary colors, color noise frequency, color
  variation, material index.

The existing live-debounce and "Regenerate"/"Reset" architecture is reused.
Because the generic builder resets the octree before each content build, a foliage edit
re-stamps the tree from scratch; the deterministic generator produces the same
branch topology for the unchanged branch parameters.

## 5. SDF and octree integration

Each generated `FoliageCluster` is a source for instanced leaf cards (or the
default SDF-repetition leaf-cluster scene built by `SdfVegetationSceneBuilder`),
not a tree-octree SDF volume: `TreeHandler::applyToOctree` now packs the branch
skeleton into one `TreeGeometry` union and stamps that complete tree once. No
leaf meshes or GPU-generated foliage were introduced; the SDF leaf clusters are
runtime `SDF_PRIM_LEAF_CLUSTER` instances in the generic SDF renderer. The
cluster's local axes are orthonormal and the world transform is the same model
as the branch capsules; the retired SDF foliage primitive used the same frame.

The bounding sphere is now conservative for elongated volumes. This matters
for `Octree::shape()`, which calls `function.check(cube)` after evaluating the
cell-centre SDF; a too-small sphere can mark a tip cell disjoint and drop its
surface. The new radius uses the full local diagonal and the maximum scale
component, with the maximum bump displacement added.

The octree is reset by `SceneDocumentScene`/`applySelectedShape()` before every
Test content build. A rebuild therefore removes obsolete foliage rather than
accumulating old SDF nodes. The verification harness reproduced a reset +
re-stamp and compared it with a fresh tree; node counts matched exactly.

## 6. Performance considerations

- **Per-preset caps**: 70-240 clusters. The distribution is weighted toward
  peripheral twigs, so a cap produces a canopy instead of a few dense limbs.
- **Placement**: one candidate scan plus a sort, O(N log N) in eligible branch
  segments (a few thousand at most). No per-frame work.
- **SDF cost**: two square roots for the base profile, optional `atan2`/`cos`
  only for Lobed, and the selected bump function. Perlin evaluates
  `stb_perlin_noise3`; all other modes are cheaper.
- **Octree**: the branch skeleton is packed into one `TreeGeometry` union and
  stamped with one `Octree::apply` per tree; the union's BVH preserves local
  query culling inside that single apply. Foliage clusters add no SDF volumes.
  The previous over-inflated `maxHalf` sphere was replaced by the exact box
  diagonal and max scale, reducing unnecessary checks.
- **Regeneration**: editing foliage currently re-stamps branches and foliage
  (the existing builder semantics), not just foliage. The branch work is
  deterministic and unavoidable with the current octree reset path.
- **Memory**: `FoliageCluster` is ~80 bytes; 240 clusters are negligible. The
  octree nodes they create dominate, and they are reclaimed by the normal
  reset/rebuild path.

Measured CPU times for generation plus a full octree stamp of each preset are
listed in section 7. They exclude GPU tessellation, upload and raymarch.

## 7. Tests performed and results

### 7.1 Build

`make -j8 debug` completed successfully after the changes (debug build, output
in `logs/build.log`). This compiles the tree headers, `TreeHandler`,
`MyApp`, `SceneManager` and `TreeWidget.cpp`.

### 7.2 Shape and deformation harness

A standalone harness was compiled against the repository headers and sources
(`src/world/trees/TreeGenerator.hpp`,
`src/world/trees/TreePresets.hpp`, geometry and SDF support files; no engine changes).
It samples the production SDF; it does not re-implement the profiles.

Shape sampling used half extents `(0.10, 0.05, 0.03)` and a full 3D grid. The
reported "center width" is the maximum `|y|` of a negative sample at
`x = z = 0`; "tip width" is the same at `x = 0.8 * halfX`.

| Shape | Negative samples | Negative extents (x,y,z) | Center width | Tip width |
| --- | --- | --- | --- | --- |
| Round | 40131 | 0.0975, 0.0475, 0.0275 | 0.0475 | 0.0275 |
| Elliptic | 35459 | 0.0975, 0.0475, 0.0275 | 0.0475 | 0.0200 |
| Lanceolate | 10423 | 0.0975, 0.0350, 0.0200 | 0.0350 | 0.0050 |
| Lobed | 33131 | 0.0975, 0.0450, 0.0275 | 0.0300 | 0.0200 |
| Needle | 2323 | 0.0975, 0.0150, 0.0100 | 0.0150 | 0.0025 |

The lobed cross-section had 6/6 angular notch sectors measurably deeper than
the midpoint between notches. All shapes stayed inside their declared half
extents and produced finite distances.

Additional harness results:

- Bounding-sphere test: eccentric extents `(0.09, 0.06, 0.035)` with a rotated,
  non-uniform model `(64, 48, 80)`; every negative sample was inside the
  reported sphere for all five shapes.
- All 35 shape x deformation combinations (5 x 7) produced finite distances,
  a non-empty interior and negative samples inside the bounding sphere. Every
  non-None mode changed the field relative to None.
- Every preset generated at least one foliage cluster and respected
  `maxClusters`; Generic generated 118. Generation and placement were
  bit-identical across two runs with the same parameters.
- No cluster's source/nearest branch order was below its configured
  `minBranchOrder` (0 violations for all 14 presets).
- All five shapes and all seven deformation modes are represented across the
  preset set (5/5 and 7/7 coverage).
- Editing one `TreeParameters` snapshot did not change another snapshot or
  the preset factory result.
- A world-space probe on the Test scene's actual leaf lattice (model scale 64,
  2-unit leaves) found zero crossings for the sampled cluster of every preset,
  i.e. the configured geometry is representable at the finished tree's octree
  resolution.

### 7.3 Octree integration harness

A second harness used the production `Octree` and
`TreeHandler::applyToOctree` path with the full preset parameters, a 512-unit
root, 32-unit chunks, model scale 64 and 2-unit leaves. These numbers predate
the branch-only stamp and the single-union packing; the current path stamps
branches only, once per tree, as documented in
[procedural_tree.md](procedural_tree.md#whole-tree-sdf-union).

| Preset | Branch nodes | Foliage clusters | Octree nodes | Surface nodes | Foliage-material nodes | CPU time |
| --- | --- | --- | --- | --- | --- | --- |
| Custom / Generic | 208 | 118 | 26569 | 14000 | 8356 | 0.34 s |
| Paper 3a - Dense | 413 | 182 | 17721 | 8429 | 5230 | 0.25 s |
| Paper 3b - Open | 278 | 78 | 18489 | 9081 | 5774 | 0.25 s |
| Paper 3c - Smooth Sparse | 116 | 26 | 7969 | 3706 | 943 | 0.12 s |
| Paper 3d - Very Sparse | 70 | 16 | 6577 | 3075 | 1289 | 0.06 s |
| Paper 4a - Fan Shrub | 317 | 150 | 10897 | 5760 | 4683 | 0.43 s |
| Paper 4b - Fan, Wiggly | 317 | 116 | 11481 | 6189 | 4646 | 0.32 s |
| Paper 5a - Spreading | 597 | 200 | 34241 | 17212 | 10198 | 0.56 s |
| Paper 5b - Spreading, Wiggly | 293 | 111 | 19817 | 9954 | 6605 | 0.31 s |
| Paper 6a - Columnar | 389 | 161 | 15449 | 7478 | 3482 | 0.39 s |
| Paper 6b - Conical | 472 | 220 | 21489 | 10838 | 4007 | 0.58 s |
| Paper 7 - Envelope Shrub | 323 | 124 | 17937 | 8442 | 5559 | 0.21 s |
| Paper 8 - Mature Tree | 803 | 240 | 33681 | 16866 | 12315 | 0.52 s |
| Paper 9 - Pendulous | 537 | 200 | 25377 | 12021 | 6827 | 0.53 s |
| Paper 12 - Leafy Tree | 375 | 168 | 23769 | 12094 | 9319 | 0.47 s |

Every preset produced surface nodes with the foliage material index (3), so
each preset's foliage is actually present in the octree, not only in the
generator. The times are single-run CPU measurements on the development
machine and include generation plus the octree stamp, not GPU tessellation.

Rebuild checks:

- Stamping Paper 3a, calling `Octree::reset()`, then stamping Paper 6b
  produced exactly the same node/surface/foliage counts as a fresh Paper 6b
  tree (`4007` foliage-material nodes in both cases): no stale foliage.
- A foliage-only edit of Paper 3a (Round/Perlin -> Needle/None, same branch
  parameters) kept the skeleton node count identical while the octree changed
  from `5230` to `1782` foliage-material surface nodes: changing the type does
  update the stamped result and does not reset branch topology.

### 7.4 Visual shape check

The production SDF was rendered on the CPU with an orthographic front view
into a 7 x 2 montage (five silhouettes with deformations, plus all seven
deformation modes on the elliptic shape). The images were inspected:

- Round reads as a round blob, Elliptic has a broad body and a more tapered
  end, Lanceolate is a narrow pointed leaf, Lobed shows the repeated marginal
  notches/scallops, and Needle is a thin elongated sliver.
- None, Perlin, Sine, Saw, Decay, Bell and Spikes produce visibly different
  surface patterns on the same elliptic base.
- Needle with Spikes stays narrow after the profile-scaled displacement.

This is a CPU render of the SDF, not a capture of the engine's final
raymarch/tessellation output.

### 7.5 Not tested / limitations of the test setup

- The interactive editor was compiled but not manually clicked in this
  environment; no GUI session was started. The control wiring is visible in
  `TreeWidget.cpp`, and the debug build verifies the ImGui calls compile.
- No `.scene` save/load round-trip was run for tree parameters because the
  format does not serialize them (see section 8).
- No GPU-assisted validation run was made after the change; no Vulkan state,
  shader, descriptor or synchronization code was modified.
- The octree lattice probe checks a representative cluster per preset, not
  every cluster of every preset.

## 8. Known limitations and recommended improvements

1. **`TreeParameters` are not serialized.** A saved `.scene` keeps the baked
   octree foliage geometry and per-node tint, but re-opening it cannot
   reconstruct the procedural foliage controls. Adding a small parameter block
   to the scene file (or a sidecar JSON) would fix this; it is a format change
   and was not done here.
2. **Foliage edits rebuild the whole tree.** The generic builder resets the octree and
   re-stamps branches plus foliage. The skeleton is deterministic, so topology
   is preserved, but larger trees pay the branch cost again. A future
   incremental path could tag foliage nodes and remove/replace only those.
3. **HSV tint is tuned for `Grass_001`.** `materialIndex` is exposed, but the
   tint conversion assumes the green grass material's average hue. Other
   materials will still receive a tint, just not a colorimetrically calibrated
   one.
4. **Perlin is isotropic.** `bumpRotationDeg` has no effect for Perlin by
   design; the editor could disable the rotation slider for that mode.
5. **Resolution aliasing.** The Test scene stamps with 2-unit leaves. Very
   high bump frequencies and the thinnest needle clusters can alias at that
   leaf size. Presets keep amplitudes/frequencies moderate, and the editor
   exposes both for experimentation.
6. **No foliage LOD/impostors.** Foliage is part of the solid SDF layer, which
   gives correct shadows and occlusion but is not an instanced leaf system.
   This is intentional for the current architecture.
7. **Shape family is still profile-based.** The five shapes are distinct, but
   a future revision could add palmate/serrated profiles or a per-leaf
   orientation map for more botanical variety.
