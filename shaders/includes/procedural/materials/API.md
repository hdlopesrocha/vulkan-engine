# `shaders/includes/procedural/materials/` API

Each family dispatcher `Proc3Material<Family>.glsl` is a scope-included recipe
fragment (no exported GLSL function). It is included only from the matching
branch of `Proc3Fields proc3FamilyFields(const ProceduralTextureParamsGpu p, const vec3 q)`
in `../ProceduralMaterial3D.glsl` and reads/writes:

- Inputs in scope: `ProceduralTextureParamsGpu p`, `vec3 q`, `vec3 wq`,
  `float seed`, `int fam`, `int sub`, `float rows`, `float aspect`, `float jw`,
  `float bevel`, `float erosion`, `float erg`.
- Output `inout`-style record in scope: `Proc3Fields f` (`sdSolid`, `sdAccent`,
  plus full-variant `macro`, `accentBias`, `cellHash`, `bump`, `secondaryMix`,
  `jointMask`, `strata`, `motif`; post-family common assembly fills
  `sdWater`/`gapEstimate`/`accentMask`/`waterMask`/`wetMask` from accent/water
  builders).
- Per-subtype files `Proc3Material<Family>_<Subtype>.glsl` are scope-included
  from the family dispatcher's `sub == ...` branches (or macro-defined and
  included before the shared branch). They either contain that subtype's exact
  scope-included recipe body, initialize its subtype tuning locals/macros, or
  are alias wrappers that include a shared recipe file once. No file exports a
  callable function.
- All recipes honor `#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY` guards for
  shading-only writes so the trace/telemetry geometry-only module stays within
  its 616,156 B / 740,000 B trace SPIR-V budget.

Family dispatchers: `Proc3MaterialGround.glsl`, `Proc3MaterialGrass.glsl`,
`Proc3MaterialRock.glsl`, `Proc3MaterialSand.glsl`, `Proc3MaterialMud.glsl`,
`Proc3MaterialGravel.glsl`, `Proc3MaterialMasonry.glsl`,
`Proc3MaterialTile.glsl`, `Proc3MaterialWood.glsl`,
`Proc3MaterialBark.glsl`, `Proc3MaterialMetal.glsl`,
`Proc3MaterialCoating.glsl`, `Proc3MaterialOrganic.glsl`.

Each family has one file per declared subtype; the complete filename table is
in [README.md](README.md). Shared recipe files included by alias wrappers:
`Proc3MaterialOrganic_Sapphire_Crystal.glsl` (used by both crystal subtypes)
and `Proc3MaterialMasonry_Rubble_Stone.glsl` (used by rubble, cobblestone and
flagstone subtypes).
