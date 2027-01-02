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

## Stadium material-base dispatch

`Proc3Math.glsl` maps dedicated stadium material bases 199--252 one-to-one to
canonical profile IDs 113--166 (`proc3StadiumProfileId`). Category headers call
this helper before source-profile checks:

- `masonry/Category.glsl`: profiles 113--116 use the refined architectural
  `Rough_Concrete.glsl`/`Cracked_Concrete.glsl` concrete formwork/seam recipe;
  profile 117 selects `Pavement_006.glsl` (concrete paving slabs) instead of
  the subtype-14 brick fallback.
- `metal/Category.glsl`: profiles 123/124/156 select
  `Stadium_Brushed_Metal.glsl`; 127 selects `Stadium_Acrylic_Roof.glsl` and
  133/162--166 select `Stadium_LED_Module.glsl`; 119/120/154 use
  `Painted_Metal`, 121/157 use `Worn_Metal`, 122 uses `Corroded_Metal`.
- `coating/Category.glsl`: profiles 125/126/128/134/145 select
  `Stadium_Smooth_Coating.glsl`; 129--132/152 select `Stadium_Paint_Render`,
  153 `Stadium_Ceiling_Panel`, 151 `Stadium_Floor_Terrazzo`, 148/158--161
  `Stadium_Fabric_Weave` and 155 `Stadium_Net_Fibre`; tile profile 150 uses the
  refined `Worn_Ceramic` tile grid. Source profile dispatch (including
  `p.header.x == 92u` for `Plaster_002.glsl`) is unchanged.

Nine additional material recipe files are therefore present under `materials/`
(170 material files, 198 GLSL files including the 14 `Category.glsl` and 14
`Recipe.glsl` headers).
