# `shaders/includes/procedural/materials/` — per-material recipes

One GLSL file per procedural material subtype (the 108 declared subtypes across
the 13 families). Each family keeps a thin dispatcher
`Proc3Material<Family>.glsl` that computes the decoded common parameters
(`p`, `q`, `wq`, `seed`, `fam`, `sub`, `rows`, `aspect`, `jw`, `bevel`,
`erosion`, `erg`) and scope-includes the matching subtype file directly in the
family branch, so there is zero function-call/context overhead and the octree
trace SPIR-V stays within its 740,000 B budget.

Subtype files hold that material's subtype-specific recipe logic, tuning
constants or dispatch flags. Families with a shared structural algorithm keep
the common SDF in the family dispatcher and let each subtype file supply its
own parameters/branch (for example the Rock accent-bias macros, Tile
shape/motif descriptors or Ground stone trigger macros). Families with distinct
subtype branches keep each branch's exact geometry/shading code in its own
subtype file. Alias wrappers (`Proc3MaterialOrganic_Crystal_Metal.glsl`,
`Proc3MaterialMasonry_Cobblestone.glsl`, `Proc3MaterialMasonry_Flagstone.glsl`)
include their shared recipe once so no code is duplicated in SPIR-V. The
113-entry catalogue maps each profile to one `(family, subtype)` pair and
therefore to one of these files; profiles that differ only in profile data
(colours/scales/seeds) share the subtype recipe.

| Family id | Family dispatcher | Material family | Subtype recipe files |
|---:|---|---|---|
| 0 | `Proc3MaterialGround.glsl` | Ground / soil / leaf litter / snow crust | `Proc3MaterialGround_Dirt.glsl`, `Proc3MaterialGround_Forest_Floor.glsl`, `Proc3MaterialGround_Leaf_Litter.glsl`, `Proc3MaterialGround_Mossy_Ground.glsl`, `Proc3MaterialGround_Peat.glsl`, `Proc3MaterialGround_Snow.glsl`, `Proc3MaterialGround_Soil.glsl`, `Proc3MaterialGround_Wet_Ground.glsl` |
| 1 | `Proc3MaterialGrass.glsl` | Grass with 3D blade capsules | `Proc3MaterialGrass_Dry_Grass.glsl`, `Proc3MaterialGrass_Forest_Grass.glsl`, `Proc3MaterialGrass_Lush_Grass.glsl`, `Proc3MaterialGrass_Short_Turf.glsl`, `Proc3MaterialGrass_Tall_Grass.glsl` |
| 2 | `Proc3MaterialRock.glsl` | Rock strata, chunks, fractures and moss bias | `Proc3MaterialRock_Basalt_Columns.glsl`, `Proc3MaterialRock_Canyon_Strata.glsl`, `Proc3MaterialRock_Chipped_Boulder.glsl`, `Proc3MaterialRock_Granite.glsl`, `Proc3MaterialRock_Layered_Sandstone.glsl`, `Proc3MaterialRock_Mossy_Rock.glsl`, `Proc3MaterialRock_Pitted_Limestone.glsl`, `Proc3MaterialRock_Slate.glsl`, `Proc3MaterialRock_Stratified_Rock.glsl`, `Proc3MaterialRock_Wet_Rock.glsl` |
| 3 | `Proc3MaterialSand.glsl` | Sand ripples and coarse grains/pebbles | `Proc3MaterialSand_Coarse_Beach.glsl`, `Proc3MaterialSand_Dune_Ripples.glsl`, `Proc3MaterialSand_Fine_Sand.glsl`, `Proc3MaterialSand_Pebbled_Sand.glsl`, `Proc3MaterialSand_Wet_Tidal_Sand.glsl` |
| 4 | `Proc3MaterialMud.glsl` | Mud plates/stones and water-filled cracks | `Proc3MaterialMud_Clay.glsl`, `Proc3MaterialMud_Dry_Cracked_Mud.glsl`, `Proc3MaterialMud_Rocky_Mud.glsl`, `Proc3MaterialMud_Slurry.glsl`, `Proc3MaterialMud_Wet_Smooth_Mud.glsl` |
| 5 | `Proc3MaterialGravel.glsl` | Gravel repeated pebble field + filler union | `Proc3MaterialGravel_Angular_Gravel.glsl`, `Proc3MaterialGravel_Fine_Gravel.glsl`, `Proc3MaterialGravel_Mixed_Cobble.glsl`, `Proc3MaterialGravel_Rounded_Pebbles.glsl`, `Proc3MaterialGravel_Wet_Pebbles.glsl` |
| 6 | `Proc3MaterialMasonry.glsl` | Masonry blocks, mortar, pattern and rivets | `Proc3MaterialMasonry_Basket_Weave_Brick.glsl`, `Proc3MaterialMasonry_Brick_Pavers.glsl`, `Proc3MaterialMasonry_Cobblestone.glsl`, `Proc3MaterialMasonry_Concrete_Block.glsl`, `Proc3MaterialMasonry_Flagstone.glsl`, `Proc3MaterialMasonry_Herringbone_Brick.glsl`, `Proc3MaterialMasonry_Hex_Concrete_Pavers.glsl`, `Proc3MaterialMasonry_Portuguese_Wave_Paving.glsl`, `Proc3MaterialMasonry_Rubble_Stone.glsl`, `Proc3MaterialMasonry_Running_Bond_Brick.glsl`, `Proc3MaterialMasonry_Stacked_Stone_Block.glsl` |
| 7 | `Proc3MaterialTile.glsl` | Roof/ceramic slabs, hex/barrel/octagon tiles, azulejo motifs | `Proc3MaterialTile_Blue_Azulejo.glsl`, `Proc3MaterialTile_Curved_Roof_Tile.glsl`, `Proc3MaterialTile_Flat_Roof_Tile.glsl`, `Proc3MaterialTile_Glazed_Quarry_Tile.glsl`, `Proc3MaterialTile_Hex_Tile.glsl`, `Proc3MaterialTile_Japanese_Roof_Tile.glsl`, `Proc3MaterialTile_Octagon_Tile.glsl`, `Proc3MaterialTile_Patchwork_Tile.glsl`, `Proc3MaterialTile_Patterned_Azulejo.glsl`, `Proc3MaterialTile_Square_Tile.glsl`, `Proc3MaterialTile_Terracotta_Floor.glsl`, `Proc3MaterialTile_Terracotta_Wall_Tile.glsl`, `Proc3MaterialTile_Wood_Roof_Shingle.glsl` |
| 8 | `Proc3MaterialWood.glsl` | Planks, grain, knots and hex wood tiles | `Proc3MaterialWood_Hex_Wood_Tiles.glsl`, `Proc3MaterialWood_Horizontal_Planks.glsl`, `Proc3MaterialWood_Parquet.glsl`, `Proc3MaterialWood_Polished_Wood.glsl`, `Proc3MaterialWood_Raw_Wood_Grain.glsl`, `Proc3MaterialWood_Rough_Timber.glsl`, `Proc3MaterialWood_Vertical_Planks.glsl`, `Proc3MaterialWood_Weathered_Wood.glsl`, `Proc3MaterialWood_Wood_Shingles.glsl` |
| 9 | `Proc3MaterialBark.glsl` | Bark ridges, plates and furrows | `Proc3MaterialBark_Cork_Bark.glsl`, `Proc3MaterialBark_Furrowed_Bark.glsl`, `Proc3MaterialBark_Grey_Weathered_Bark.glsl`, `Proc3MaterialBark_Peeling_Bark.glsl`, `Proc3MaterialBark_Pine_Plate_Bark.glsl`, `Proc3MaterialBark_Ridged_Bark.glsl`, `Proc3MaterialBark_Smooth_Bark.glsl` |
| 10 | `Proc3MaterialMetal.glsl` | Metal/tech plates, greebles and brushed panels | `Proc3MaterialMetal_Brushed_Metal.glsl`, `Proc3MaterialMetal_Diamond_Plate.glsl`, `Proc3MaterialMetal_Greeble_Tech.glsl`, `Proc3MaterialMetal_Metal_Panels.glsl`, `Proc3MaterialMetal_Patterned_Metal.glsl`, `Proc3MaterialMetal_Plastic_Mesh.glsl`, `Proc3MaterialMetal_Riveted_Plates.glsl`, `Proc3MaterialMetal_Rusted_Steel.glsl`, `Proc3MaterialMetal_Sci_Fi_Armor.glsl`, `Proc3MaterialMetal_Sci_Fi_Floor.glsl`, `Proc3MaterialMetal_Sci_Fi_Wall.glsl` |
| 11 | `Proc3MaterialCoating.glsl` | Plaster/concrete/floor coatings | `Proc3MaterialCoating_Asphalt.glsl`, `Proc3MaterialCoating_Concrete.glsl`, `Proc3MaterialCoating_Cracked_Plaster.glsl`, `Proc3MaterialCoating_Linoleum.glsl`, `Proc3MaterialCoating_Painted_Concrete.glsl`, `Proc3MaterialCoating_Pavement_Stone.glsl`, `Proc3MaterialCoating_Rough_Stucco.glsl`, `Proc3MaterialCoating_Smooth_Plaster.glsl`, `Proc3MaterialCoating_Terrazzo.glsl` |
| 12 | `Proc3MaterialOrganic.glsl` | Organic/crystal/abstract patterns and fallback | `Proc3MaterialOrganic_Alien_Flesh.glsl`, `Proc3MaterialOrganic_Cellular_Abstract.glsl`, `Proc3MaterialOrganic_Concentric_Rings.glsl`, `Proc3MaterialOrganic_Crystal_Metal.glsl`, `Proc3MaterialOrganic_Lava_Crust.glsl`, `Proc3MaterialOrganic_Marble_Vein.glsl`, `Proc3MaterialOrganic_Plaid_Abstract.glsl`, `Proc3MaterialOrganic_Sapphire_Crystal.glsl`, `Proc3MaterialOrganic_Swirling_Abstract.glsl`, `Proc3MaterialOrganic_Wavy_Abstract.glsl` |

Shared primitives/noise/lattice/block/accent/water code lives in `../common/`.
All files are include-guarded and honor `#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY`
on shading-only writes.
