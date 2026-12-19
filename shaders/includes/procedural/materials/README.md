# `shaders/includes/procedural/materials/` — per-material recipes

One GLSL file per procedural material family (family id = `p.header.y`). Each
file is included inside the matching `proc3FamilyFields()` branch scope in
`../ProceduralMaterial3D.glsl`, so it directly shares the decoded common
parameters (`p`, `q`, `wq`, `seed`, `fam`, `sub`, `rows`, `aspect`, `jw`,
`bevel`, `erosion`, `erg`) and `Proc3Fields f`. This is source modularity with
zero function-call/context overhead, preserving the octree trace SPIR-V budget.

| Family id | File | Material family |
|---:|---|---|
| 0 | `Proc3MaterialGround.glsl` | Ground / soil / leaf litter / snow crust |
| 1 | `Proc3MaterialGrass.glsl` | Grass with 3D blade capsules |
| 2 | `Proc3MaterialRock.glsl` | Rock strata, chunks, fractures and moss bias |
| 3 | `Proc3MaterialSand.glsl` | Sand ripples and coarse grains/pebbles |
| 4 | `Proc3MaterialMud.glsl` | Mud plates/stones and water-filled cracks |
| 5 | `Proc3MaterialGravel.glsl` | Gravel repeated pebble field + filler union |
| 6 | `Proc3MaterialMasonry.glsl` | Masonry blocks, mortar, pattern and rivets |
| 7 | `Proc3MaterialTile.glsl` | Roof/ceramic slabs, hex/barrel/octagon tiles, azulejo motifs |
| 8 | `Proc3MaterialWood.glsl` | Planks, grain, knots and hex wood tiles |
| 9 | `Proc3MaterialBark.glsl` | Bark ridges, plates and furrows |
| 10 | `Proc3MaterialMetal.glsl` | Metal/tech plates, greebles and brushed panels |
| 11 | `Proc3MaterialCoating.glsl` | Plaster/concrete/floor coatings |
| 12 | `Proc3MaterialOrganic.glsl` | Organic/crystal/abstract patterns and fallback |

Each file has its own include guard and contains the exact geometry/shading
assignments for that family; shared primitives/noise/lattice/block/accent/water
code lives in `../common/`.
