# `textures/foliage/`

Leaf-card source maps and the packed leaf atlas used by the tree foliage
system.

## Atlas

`atlas/leaf_atlas_color.png`, `atlas/leaf_atlas_normal.png` and
`atlas/leaf_atlas_params.png` are 2048×1024 RGBA atlases with a 4×2 grid of
512×512 cells. Cells 0–5 are populated; cells 6–7 are transparent/flat
padding.

| Cell | Source | Intended tree family |
|---|---|---|
| 0 | `Leaf001` left leaf | Cork oak |
| 1 | `Leaf001` right leaf | Cork oak variant |
| 2 | `Leaf002` left leaf | Eucalyptus |
| 3 | `Leaf002` right leaf | Eucalyptus variant |
| 4 | `Leaf003` left compound leaf | Pine / fern-like |
| 5 | `Leaf003` right compound leaf | Pine variant |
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
source maps. The atlas generator crops each side of the two-leaf source
sheets, preserves the alpha, resizes to 512 px cells and packs the grid.
