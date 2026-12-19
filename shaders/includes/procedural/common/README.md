# `shaders/includes/procedural/common/` — shared procedural shader helpers

Binding-free common code shared by the procedural material families, the GPU
SDF graph interpreter and the generator adapter. Split from the former
monolithic `ProceduralSdf.glsl` and `ProceduralMaterial3D.glsl` common block.

| File | Purpose |
|---|---|
| `ProceduralSdfNoise.glsl` | 3D hash, periodic gradient Perlin/fBm/LOD noise, Voronoi noise and octave-budget helpers. |
| `ProceduralSdfPrimitives.glsl` | Core SDF primitives, smooth CSG operators, analytic top-surface and cavity/AO helpers. |
| `ProceduralSdfExtendedPrimitives.glsl` | Extended conservative primitives (pebble/crystal/blade/fractured/organic), layer helpers and forward declarations. |
| `ProceduralSdfLipschitz.glsl` | Conservative Lipschitz-bound arithmetic for waves, noise, smoothsteps, primitives and conservative stepping. |
| `ProceduralSdfRepeat.glsl` | Extended periodic noise, `proc3WaveStatic`, bond/aniso/hex/radial repeats and repeated pebble fields. |
| `Proc3Types.glsl` | `PROC3_TECH_*` constants, `Proc3Cell`, reduced/full `Proc3Fields`, `Proc3Sample`. |
| `Proc3Math.glsl` | Percentage/technique decoding, periodic analytic waves/fBm/LOD, domain warp. |
| `Proc3Lattice.glsl` | Integer-periodic `proc3Cell`, lattice decode and cell-boundary conservative distance. |
| `Proc3Components.glsl` | Accent blob and water film/puddle builders (`Proc3Accent`, `Proc3Water`). |
| `Proc3Block.glsl` | Per-cell imperfect masonry/tile block helper (`proc3ImperfectBlock`). |
| `Proc3Composition.glsl` | Relief/component weighting, world-metre solid/shift fields, slice/height helpers and full `procEvaluateMaterial3D` composition. |

`ProceduralSdf.glsl` remains the public compatibility facade that includes the
five `ProceduralSdf*.glsl` files in original order.
