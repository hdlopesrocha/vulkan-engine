# `src/world/landmarks/buildings/`

Building landmark data note. Castelo de São Jorge is no longer implemented as a
C++ model class: its complete SDF operation list, materials, dimensions and
far-impostor solids live in
[`assets/models/castelo-sao-jorge.vkmodel`](../../../../assets/models/castelo-sao-jorge.vkmodel)
and are placed by `assets/scenes/lisbon.vkscene` `sceneConfiguration.models`
through the generic `.vkmodel` interpreter.

**API reference:** [API.md](API.md)

## Notes

- The mapped 80.5 × 78.7 m castelejo plan, 10 wall turrets, gatehouse keep,
  central tower, crenellated curtain walls, barbican/dry moat, timber
  hoardings/roofs and interpretative interior ranges are authored in the
  `.vkmodel` operations.
- The Lisbon placement entry seats the model at the Main Gateway threshold
  (UTM 29N `488400.53, 4285002.79`, elevation 82 m, yaw 0) as recorded in
  `assets/scenes/lisbon.vkscene`.
