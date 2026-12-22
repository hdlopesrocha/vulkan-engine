# Landmark `.vkmodel` documents

Versioned `vulkan-model` v1 JSON documents that define Lisbon's landmark
models without C++ model classes or per-scene loaders. Every model contains:

- `metadata` and `modelType` (stable lookup key used by `.vkscene` `models`
  entries).
- `dimensions`: documented values (heights, spans, footprints) available to
  scenes/tools.
- `bounds`: `rootOffset`, `rootLength`, `simplifier`, `defaultPainterScale`,
  `defaultTile`.
- `materials`: named `{base, hsv, procedural?}` brushes.
- `operations`: ordered `add`/`cut` SDF stamps with a primitive shape, material
  name, tile (octree `minSize`) and optional `painterScale`/`simplifier`.
  Shapes: `box`, `ellipsoid`/`sphere`, `capsule`, `taperedCapsule`, `cylinder`,
  `torus`, `pyramid`, `prism`, `robe`, `crenellatedWall`, `convexHull` and
  `intersection`; each carries an optional primitive `bias` and Euler
  `rotationDeg` `[yaw,pitch,roll]`.
- `impostor`: `seed`, `height`, `fallbackTint`, `handoffDistance` and canonical
  far-billboard `solids` (`box`, `ellipsoid`, `capsule`).

| File | Model |
|---|---|
| `cristo-rei.vkmodel` | Cristo Rei: four-pier arched pedestal, chapel/terrace, 28 m figure with 28 m arm span. |
| `ponte-25-abril.vkmodel` | Ponte 25 de Abril: 1,012.88 m main span, 190.47 m towers, truss, two cable pairs, piers/anchorages. |
| `castelo-sao-jorge.vkmodel` | Castelo de São Jorge: mapped 80.5 × 78.7 m plan, 10 wall turrets + gatehouse + central tower, crenellated walls, barbican/moat, interior ranges. |
| `aqueduto-aguas-livres.vkmodel` | Aqueduto das Águas Livres: 13-arch representative slice, piers, cornice/gallery, channel, ventilation lanterns. |
| `padrao-descobrimentos.vkmodel` | Padrão dos Descobrimentos: caravel hull/sails, 33 figures, Henry the Navigator, facade and 50 m compass rose. |

The active `.vksettings` `directories.models` points at this folder
(`VULKAN_MODEL_LIBRARY` overrides it). Built-in Lisbon placements live in
`assets/scenes/lisbon.vkscene` (`sceneConfiguration.models` entries carry the
layer, model type, UTM coordinates, ground elevation, yaw, seed/tint and
impostor hand-off distance). `SceneDocumentScene`/`LisbonTerrain` stamp them
through the generic `ModelDocument` interpreter; the files are not octree or
GPU dumps.
