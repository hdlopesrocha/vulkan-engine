# `shaders/includes/procedural/materials/` API

Each `Proc3Material<Family>.glsl` is a scope-included recipe fragment (no
exported GLSL function). It is included only from the matching branch of
`proc3FamilyFields(const ProceduralTextureParamsGpu p, const vec3 q)` in
`../ProceduralMaterial3D.glsl` and reads/writes:

- Inputs in scope: `ProceduralTextureParamsGpu p`, `vec3 q`, `vec3 wq`,
  `float seed`, `int fam`, `int sub`, `float rows`, `float aspect`, `float jw`,
  `float bevel`, `float erosion`, `float erg`.
- Output `inout`-style record in scope: `Proc3Fields f` (`sdSolid`, `sdAccent`,
  plus full-variant `macro`, `accentBias`, `cellHash`, `bump`, `secondaryMix`,
  `jointMask`, `strata`, `motif`; post-family common assembly fills
  `sdWater`/`gapEstimate`/`accentMask`/`waterMask`/`wetMask` from accent/water
  builders).
- All recipes honor `#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY` guards for
  shading-only writes so the trace/telemetry geometry-only module stays within
  its SPIR-V budget.

Files: `Proc3MaterialGround.glsl`, `Proc3MaterialGrass.glsl`,
`Proc3MaterialRock.glsl`, `Proc3MaterialSand.glsl`, `Proc3MaterialMud.glsl`,
`Proc3MaterialGravel.glsl`, `Proc3MaterialMasonry.glsl`,
`Proc3MaterialTile.glsl`, `Proc3MaterialWood.glsl`,
`Proc3MaterialBark.glsl`, `Proc3MaterialMetal.glsl`,
`Proc3MaterialCoating.glsl`, `Proc3MaterialOrganic.glsl`.
