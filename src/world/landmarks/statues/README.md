# `src/world/landmarks/statues/`

Statue and monument compositions. They are Vulkan-free and follow the
`stamp` + `impostorSolids` contract in [../README.md](../README.md).

**API reference:** [API.md](API.md)

## Files

| File | Role |
|---|---|
| `CristoReiModel.hpp/.cpp` | Sanctuary of Christ the King: 25 m square four-arch pedestal, 82 m statue platform and 28 m Christ figure with a 28 m arm span, chapel and terrace. |
| `PadraoDescobrimentosModel.hpp/.cpp` | Monument of the Discoveries: 46 x 20 m ship-prow ensemble rising to the 52 m roof terrace, 33 figures (Henry the Navigator plus 32 lateral figures), sails, north facade and the 50 m compass rose. The quay apron is an explicit site estimate. |

## Notes

- Both models expose documented dimensions as `static constexpr` fields and
  list their sources at the top of the header; estimated dimensions are marked
  as such.
- The far billboard is baked from `impostorSolids()` with `sway = 0`; it is a
  static landmark, not a tree.
- Materials use the shared scene slots: `Wall_Stone_010` (0),
  `Stone_Floor_002` (14), `Concrete_Blocks_013` (12) and
  `Metal_Pattern_008` (5).
