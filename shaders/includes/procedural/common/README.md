# `shaders/includes/procedural/common/` — shared procedural shader helpers

Binding-free common code shared by the procedural material categories, the GPU
SDF graph interpreter, the octree displacement/field bridge and the generator
adapter. Split from the former monolithic `ProceduralSdf.glsl` and
`ProceduralMaterial3D.glsl` common block.

| File | Purpose |
|---|---|
| `ProceduralSdfNoise.glsl` | 3D hash, periodic gradient Perlin/fBm/LOD noise, Voronoi noise and octave-budget helpers. |
| `ProceduralSdfPrimitives.glsl` | Core SDF primitives, smooth CSG operators, analytic top-surface and cavity/AO helpers. |
| `ProceduralSdfExtendedPrimitives.glsl` | Extended conservative primitives (pebble/crystal/blade/fractured/organic), layer helpers and forward declarations. |
| `ProceduralSdfLipschitz.glsl` | Conservative Lipschitz-bound arithmetic for waves, noise, smoothsteps, primitives and conservative stepping. |
| `ProceduralSdfRepeat.glsl` | Extended periodic noise, `proc3WaveStatic`, bond/aniso/hex/radial repeats and repeated pebble fields. |
| `Proc3Types.glsl` | `PROC3_TECH_*` constants, `Proc3Cell`, reduced/full `Proc3Fields` (adds `materialStyle`), `Proc3Sample` (adds `emissive`). |
| `Proc3Math.glsl` | Percentage/technique decoding, periodic analytic waves/fBm/LOD, domain warp, the always-available stadium material-base mapping (`PROC3_STADIUM_MATERIAL_BASE=199`..`PROC3_STADIUM_MATERIAL_LAST=252` -> profile IDs `113`..`166`, `proc3StadiumMaterialSlot`, `proc3StadiumProfileId`) and includes `Proc3Displacement.glsl` + (`Proc3StadiumCompact.glsl` under `OCTREE_STADIUM_COMPACT_SHADE`, otherwise `Proc3Stadium.glsl`) + `Proc3Appearance.glsl`. |
| `Proc3Displacement.glsl` | Continuous 3D coordinate controls (`proc3CoordinateTransform`, direction/world scale, signed-frequency local frame), 24-bit displacement-word decode, independent asymmetric positive/negative gain, band-limited 4-layer multi-scale detail, subtype detail integration, world-metre scalar shift/detail and conservative Lipschitz/max bounds. |
| `Proc3SubtypeDetail.glsl` | Family/subtype anisotropic periodic 3D detail height (`proc3Wave` combos for strata/ripples/ridges/grain/cracks/veins/pores/corrosion) and matching conservative q-space bound. |
| `Proc3Stadium.glsl` | Stadium-only shading helper keyed by the mapped profile ID: microgeometry height, geometry-aware weathering, optical clamps and LED/lamp emission; guarded out of flat/geometry-only builds. |
| `Proc3StadiumCompact.glsl` | Compact-live RADV stadium helper included instead of `Proc3Stadium.glsl` when `OCTREE_STADIUM_COMPACT_SHADE=1` is defined: strict Nyquist detail fade (`proc3StadiumDetailFade`, full <=0.20 and zero at 0.50 cycles/pixel), translucent acrylic roof optical response (`proc3StadiumCompactAcrylicOptical`: profile-glaze-driven diffuse/opacity reduction + Fresnel/sky reflection floor), live-profile metallic helper (`proc3StadiumCompactMetallic`), and compact-filtered microgeometry/weathering/LED emission while keeping full-module/flat SPIR-V byte-identical. |
| `Proc3Appearance.glsl` | Profile-driven appearance refinement shared by legacy and Graph samples: role palette variation, spatially varying roughness, metallic/glaze, cavity AO, wet film/puddle response and lava/crystal emission, plus the `proc3StadiumSlot` hook for dedicated material bases 199--252; compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`. |
| `Proc3Lattice.glsl` | Integer-periodic `proc3Cell`, lattice decode and cell-boundary conservative distance; constant gravel lattice offset is reconstructed from `cellParams.w` bit 4 so `cellOffset.xyz` is reserved for the local coordinate origin. |
| `Proc3Components.glsl` | Accent blob and water film/puddle builders (`Proc3Accent`, `Proc3Water`). |
| `Proc3Block.glsl` | Per-cell imperfect masonry/tile block helper (`proc3ImperfectBlock`). |
| `Proc3Composition.glsl` | Relief/component weighting, world-metre solid/shift fields, slice/height helpers and full `procEvaluateMaterial3D` composition with appearance refinement/emission. |

`ProceduralSdf.glsl` remains the public compatibility facade that includes the
five `ProceduralSdf*.glsl` files in original order.
