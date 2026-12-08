# `assets/textures/foliage/`

Leaf-card source maps and the packed leaf atlas used by the tree foliage
system.

## Atlas

`atlas/leaf_atlas_color.png`, `atlas/leaf_atlas_normal.png` and
`atlas/leaf_atlas_params.png` are 2048×1024 RGBA atlases with a 4×2 grid of
512×512 cells. Cells 0–5 are populated; cells 6–7 are transparent/flat
padding.

| Cell | Source | Intended tree family |
|---|---|---|
| 0 | `Leaf001` left spray | Cork oak |
| 1 | `Leaf001` right spray | Cork oak variant |
| 2 | `Leaf002` left spray | Eucalyptus |
| 3 | `Leaf002` right spray | Eucalyptus variant |
| 4 | `Leaf003` left spray | Pine / fern-like |
| 5 | `Leaf003` right spray | Pine variant |
| 6–7 | — | spare |

`leaf_atlas_params.png` packs `R = ambient occlusion`, `G = roughness`,
`B = opacity`, `A = 1`.

## Sources

The source maps are the 1K PNG variants from AmbientCG, which publishes them
under CC0:

- <https://ambientcg.com/view?id=Leaf001>
- <https://ambientcg.com/view?id=Leaf002>
- <https://ambientcg.com/view?id=Leaf003>

`source/<id>/{COLOR,NORMAL,OPACITY,ROUGHNESS,AO}.png` are the unmodified
source maps. `scripts/build_leaf_atlas.sh` crops each side of the two-leaf
source sheets, trims the scanner border, builds a deterministic ten-leaf spray
around a short stem (the same transform drives colour, normal and packed
params), and packs the 4×2 grid. The spray layout makes one card read as a
leafy branchlet instead of a single oversized leaf.
