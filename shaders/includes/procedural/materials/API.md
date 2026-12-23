# `shaders/includes/procedural/materials/` API

Each category header `Category.glsl` exports one callable GLSL function:

```glsl
void proc3EvaluateGroundCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
    float seed, float rows, float aspect, float jw, float bevel,
    float erosion, float erg, inout Proc3Fields f);
```

The same signature/name pattern exists for `Grass`, `Rock`, `Sand`, `Mud`,
`Gravel`, `Masonry`, `Tile`, `Wood`, `Bark`, `Metal`, `Coating`, `Organic` and
`SnowIce` (`../snow_ice/Category.glsl`, called by the ground dispatcher for
subtypes 5/14/15 and base 9). Each header includes its `Recipe.glsl` builder
and scope-includes the selected per-material file, then calls the builder
`proc3Build<Family>(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg,
recipeA, recipeB, recipeC, recipeD, f)`.

- Per-material files (`<category>/<MaterialName>.glsl`) are scope-included
  fragments, not functions. They only assign the four in-scope `vec4`
  variables `recipeA`, `recipeB`, `recipeC`, `recipeD` describing structural
  recipe, appearance and displacement tuning. Files are unique-guarded with
  `PROC3_MAT_<CATEGORY>_<NAME>_GLSL`.
- Selection order in every `Category.glsl`: expanded subtypes
  (`int(p.header.z + 0.5) == sub`) then original base profiles
  (`p.header.x == <index>u`). `snow_ice` is checked first in
  `ground/Category.glsl`.
- `Recipe.glsl` builders own the shared family algorithms and emit the
  `Proc3Fields` geometry/masks; shading-only fields and `materialStyle` stay
  under `#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY`.
- Material file assignments are consumed after selection; no other exported
  symbols exist in this directory. `Category.glsl` includes `Recipe.glsl` once
  and is include-guarded per category.
- `sha`/`API` consumers: `ProceduralMaterial3D.glsl::proc3FamilyFields`
  dispatches by `header.y` family; `ProceduralMaterialRecipeCatalog` maps
  curated recipes to the same category paths. Complete file inventory and
  counts are in [README.md](README.md).
