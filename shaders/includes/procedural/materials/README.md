# `shaders/includes/procedural/materials/` — categorized per-material recipes

One GLSL file per procedural material profile, organized into **14 category
folders** containing **170 material files** (113 original catalogue
profiles + 48 expanded subtype materials + 9 stadium-specific recipes). Each category folder also owns a
`Category.glsl` dispatch header and a `Recipe.glsl` shared parameter builder,
so the folder contains `170` material files + 14 `Category.glsl` + 14
`Recipe.glsl` = **198 GLSL files** in total (14 category dispatch headers; 13
family builders, because `snow_ice/Recipe.glsl` includes the ground builder).

## Dispatch contract

`ProceduralMaterial3D.glsl` includes each category's `Category.glsl` once and
calls `proc3Evaluate<Category>Category(p, q, wq, seed, rows, aspect, jw,
bevel, erosion, erg, f)`. Each category header:

1. selects a per-material profile file into scope by expanded subtype
   (`header.z`) first, then by catalogue base index (`header.x`) for the 113
   original profiles;
2. the material file assigns four `vec4` parameter blocks (`recipeA`..`recipeD`)
   owning that profile's structural recipe, appearance response and
   displacement/detail tuning;
3. the category `Recipe.glsl` builder consumes those four vectors and writes
   the real 3D SDF `Proc3Fields` (`sdSolid`, `sdAccent`, shading masks,
   `materialStyle`).

The material files are scope-included in branch scope (no emitted GLSL
functions), so adding a profile does not add call/context overhead in SPIR-V.
`snow_ice/` contains Snow_001, Ice and Frozen Ice and is delegated to from
`ground/Category.glsl` (`proc3EvaluateSnowIceCategory`); its `Recipe.glsl`
includes `../ground/Recipe.glsl` so snow/ice share the ground family builder.

**Stadium material bases:** `Proc3Math.glsl` maps dedicated stadium material
bases 199--252 one-to-one onto canonical profile IDs 113--166
(`proc3StadiumProfileId`). Masonry concrete profiles 113--116 use the refined
architectural `Rough_Concrete`/`Cracked_Concrete` formwork/seam recipe and
profile 117 uses `Pavement_006`; metal selects `Stadium_Brushed_Metal` for
123/124/156, `Stadium_Acrylic_Roof` for 127 and `Stadium_LED_Module` for
133/162--166; coating selects `Stadium_Smooth_Coating` for glass, polymer, lamp
and flower profiles, `Stadium_Paint_Render` for 129--132/152,
`Stadium_Ceiling_Panel` for 153, `Stadium_Floor_Terrazzo` for 151,
`Stadium_Fabric_Weave` for 148/158--161 and `Stadium_Net_Fibre` for 155; tile
profile 150 uses the refined `Worn_Ceramic` grid. Source profile dispatch is
unchanged.

Shared primitives/noise/lattice/displacement/appearance helpers live in
`../common/`. All files are include-guarded with
`PROC3_<CATEGORY>_<NAME>_GLSL` / `PROC3_CATEGORY_<CATEGORY>_GLSL` /
`PROC3_RECIPE_<CATEGORY>_GLSL` and honor `#ifndef
OCTREE_PROCEDURAL_GEOMETRY_ONLY` on shading-only writes.

## Category folders and material files

| Category folder | Files | Material files |
|---|---:|---|
| `bark/` | 12 | `Bark_001.glsl`, `Bark_003.glsl`, `Bark_004.glsl`, `Bark_005.glsl`, `Bark_006.glsl`, `Bark_006_Grey.glsl`, `Bark_Pine_001.glsl`, `Bark_Pine_002.glsl`, `Bark_Pine_003.glsl`, `Lichen_Bark.glsl`, `Mossy_Bark.glsl`, `Root_Bark.glsl` |
| `coating/` | 16 | `Asphalt_001.glsl`, `Cracked_Concrete.glsl`, `Linoleum_Floor_001.glsl`, `Mortar.glsl`, `Plaster_001.glsl`, `Plaster_002.glsl`, `Plaster_Rough_001.glsl`, `Rough_Concrete.glsl`, `Stadium_Ceiling_Panel.glsl`, `Stadium_Fabric_Weave.glsl`, `Stadium_Floor_Terrazzo.glsl`, `Stadium_Net_Fibre.glsl`, `Stadium_Paint_Render.glsl`, `Stadium_Smooth_Coating.glsl`, `Wall_Plaster_001.glsl`, `Worn_Paint.glsl` |
| `grass/` | 7 | `Grass_001.glsl`, `Grass_003.glsl`, `Grass_004.glsl`, `Grass_005.glsl`, `Ground_Grass_001.glsl`, `Root_bound_Turf.glsl`, `Wet_Grass.glsl` |
| `gravel/` | 6 | `Ground_Wet_Pebbles_001.glsl`, `Loose_Stones.glsl`, `Pebbles_005.glsl`, `Pebbles_006.glsl`, `Stony_Sediment.glsl`, `Wet_Gravel.glsl` |
| `ground/` | 15 | `Compacted_Soil.glsl`, `Dead_leaves_001.glsl`, `Dirt_006.glsl`, `Forest_Floor_004.glsl`, `Ground_Dirt_007.glsl`, `Ground_Dirt_008.glsl`, `Ground_Forest_002.glsl`, `Ground_Forest_003.glsl`, `Ground_Wet_002.glsl`, `Ground_Wet_003.glsl`, `Loose_Soil.glsl`, `Organic_Debris.glsl`, `Roots.glsl`, `Sandy_Soil.glsl`, `Stony_Soil.glsl` |
| `masonry/` | 21 | `Concrete_Blocks_013.glsl`, `Cracked_Concrete.glsl`, `Mortar.glsl`, `Pavement_005.glsl`, `Pavement_006.glsl`, `Pavement_Brick_001.glsl`, `Portuguese_Floor_001.glsl`, `Rough_Concrete.glsl`, `Stone_Floor_002.glsl`, `Stone_Floor_003.glsl`, `Stone_Path_001.glsl`, `Stone_Path_002.glsl`, `Stone_Path_003.glsl`, `Stone_Tiles_003.glsl`, `Stone_Tiles_004.glsl`, `Terracotta_Tiles_007.glsl`, `Wall_Stone_010.glsl`, `Wall_Stone_027.glsl`, `Wall_Stone_031.glsl`, `Weathered_Brick.glsl`, `Worn_Brick.glsl` |
| `metal/` | 16 | `Corroded_Metal.glsl`, `Greeble_Techno_002.glsl`, `Metal_Panels_009.glsl`, `Metal_Pattern_008.glsl`, `Metal_Plate_011.glsl`, `Metal_Plate_Sci-fi_002.glsl`, `Painted_Metal.glsl`, `Plastic_Mesh_001.glsl`, `Sci-Fi_Wall_014.glsl`, `Sci-fi_Armor_001.glsl`, `Sci-fi_Floor_001.glsl`, `Sci-fi_Floor_002.glsl`, `Stadium_Acrylic_Roof.glsl`, `Stadium_Brushed_Metal.glsl`, `Stadium_LED_Module.glsl`, `Worn_Metal.glsl` |
| `mud/` | 6 | `Compacted_Mud.glsl`, `Deep_Cracked_Mud.glsl`, `Loose_Mud.glsl`, `Mud_001.glsl`, `Mud_Rocks_001.glsl`, `Organic_Mud.glsl` |
| `organic/` | 10 | `Abstract_004.glsl`, `Abstract_005.glsl`, `Abstract_006.glsl`, `Abstract_Organic_004.glsl`, `Abstract_Organic_005.glsl`, `Alien_Flesh_002.glsl`, `Crystal_Metal_001.glsl`, `Lava_005.glsl`, `Metal_Alien_001.glsl`, `Sapphire_001.glsl` |
| `rock/` | 13 | `Canyon_Rock_001.glsl`, `Cracked_Rock.glsl`, `Embedded_Pebbles.glsl`, `Eroded_Rock.glsl`, `Ground_Wet_Rocks_001.glsl`, `Marble.glsl`, `Mossy_Limestone.glsl`, `Rock_Moss_001.glsl`, `Rough_rock_001.glsl`, `Rough_rock_006.glsl`, `Rough_rock_018.glsl`, `Rough_rock_021.glsl`, `Weathered_Rock.glsl` |
| `sand/` | 6 | `Desert_Sand.glsl`, `Fine_Sediment.glsl`, `Sand_002.glsl`, `Sand_007.glsl`, `Stony_Sand.glsl`, `Wet_Rippled_Sand.glsl` |
| `snow_ice/` | 3 | `Frozen_Ice.glsl`, `Ice.glsl`, `Snow_001.glsl` |
| `tile/` | 27 | `Azulejos_001.glsl`, `Azulejos_002.glsl`, `Azulejos_003.glsl`, `Azulejos_005.glsl`, `Glazed_Ceramic.glsl`, `Portuguese_Tiles_006.glsl`, `Roof_Tiles_Japanese_001.glsl`, `Roof_Tiles_Japanese_002.glsl`, `Roof_Tiles_Terracota_002.glsl`, `Roof_Tiles_Terracotta_003.glsl`, `Roof_Tiles_Terracotta_004.glsl`, `Roof_Tiles_Terracotta_005.glsl`, `Roof_Tiles_Terracotta_007.glsl`, `Stylized_Roof_Tiles_001.glsl`, `Stylized_Roof_Tiles_002.glsl`, `Terracota_floor_tiles_001.glsl`, `Terracotta_Floor_Tiles_005.glsl`, `Terracotta_Tiles_002.glsl`, `Tiles_002.glsl`, `Tiles_015.glsl`, `Tiles_027.glsl`, `Tiles_028.glsl`, `Tiles_Azulejos_004.glsl`, `Tiles_Azulejos_004a.glsl`, `Tiles_Stone_006.glsl`, `Wood_Roof_Tiles_001.glsl`, `Worn_Ceramic.glsl` |
| `wood/` | 12 | `Lichen_Wood.glsl`, `Mossy_Wood.glsl`, `Smooth_Wood.glsl`, `Weathered_Roots.glsl`, `Wood_007.glsl`, `Wood_012_Tiles.glsl`, `Wood_015.glsl`, `Wood_Planks_008.glsl`, `Wood_Planks_009.glsl`, `Wood_Planks_010.glsl`, `Wood_floor_002.glsl`, `Wood_floor_004.glsl` |

## Material file template

```glsl
#ifndef PROC3_MAT_ROCK_ROUGH_ROCK_021_GLSL
#define PROC3_MAT_ROCK_ROUGH_ROCK_021_GLSL
// Procedural material profile: Rough_rock_021 (category rock)
recipeA = vec4(...);   // structural mode/parameters
recipeB = vec4(...);   // secondary/joint/geometry parameters
recipeC = vec4(...);   // surface/appearance parameters
recipeD = vec4(...);   // displacement/detail/appearance response
#endif
```

`recipeA`..`recipeD` are plain assignments (no local declarations) and every
material file in the repository has a unique 16-float parameter tuple,
enforced by `tests/procedural_displacement_test.cpp`. The CPU recipe catalogue
(`ProceduralMaterialRecipeCatalog`) maps curated names and all 48 expanded
subtypes to these categorized files.
