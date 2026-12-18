# `src/world/landmarks/buildings/`

Building compositions. They are Vulkan-free and follow the `stamp` +
`impostorSolids` contract in [../README.md](../README.md).

**API reference:** [API.md](API.md)

## Files

| File | Role |
|---|---|
| `CasteloSaoJorgeModel.hpp/.cpp` | Castelo de São Jorge: mapped 80.5 x 78.7 m castelejo plan, 10 wall turrets + gatehouse keep + central tower, curtain walls, crenellations, barbican/dry moat, timber hoardings and roofs, and the interpretative interior ranges. The header lists the OSM/official sources and every documented vs estimated dimension. |

## Notes

- The origin is the Main Gateway (Torre de Ulisses) threshold at UTM 29N
  `488400.53, 4285002.79`; local +X is east, +Z south, y=0 is the gate ground.
- The loader seats the model at `kSuggestedGroundY` (82 m): the 125 m DEM
  cell reads ~76 m, so the stamped bedrock plinth reaches down to the coarse
  terrain instead of floating the curtain walls.
- Materials: `Wall_Stone_010` (0) and `Stone_Floor_002` (14) for masonry and
  paving, `Wood_015` (32) for doors/hoardings/stairs/roofs,
  `Metal_Pattern_008` (5) for ironwork.
- `impostorSolids()` mirrors the stamped silhouette (walls, towers, roofs,
  gatehouse, barbican and main ranges) for the far billboard.
