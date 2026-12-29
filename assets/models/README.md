# `.vkmodel` documents by category

Versioned `vulkan-model` v1 JSON documents define procedural SDF models with
no C++ model classes or per-scene loaders. `ModelDocumentLibrary` recursively
discovers every `*.vkmodel` under `assets/models/`, so models are grouped by
category:

```text
assets/models/
├── landmarks/   # Lisbon landmark models (Cristo Rei, Ponte 25 de Abril, Castelo de São Jorge, Aqueduto, Padrão)
├── stadium/     # Football stadium structure, entrances, seats, goals, advertising, scoreboards, facilities, floodlights, landscaping
└── trees/       # Procedural tree models generated from assets/trees/*.vktree
```

Every model contains:

- `metadata` and `modelType` (stable lookup key used by `.vkscene` `models`
  entries).
- `comments`: required array of human-readable descriptions of each element
  group in the model (all built-in `.vkmodel` files have them).
- `dimensions`: documented values (heights, spans, footprints) available to
  scenes/tools.
- `bounds`: `rootOffset`, `rootLength`, `simplifier`, `defaultPainterScale`,
  `defaultTile`.
- `materials`: named `{base, hsv, procedural}` entries; **all model materials
  must be procedural (`procedural: true`)** and use a base inside the
  procedural texture catalogue (0..112).
- `operations`: ordered `add`/`cut` SDF stamps with a primitive shape, material
  name, tile (octree `minSize`) and optional `painterScale`/`simplifier`/
  `group`/`comment`. Shapes: `box`, `ellipsoid`/`sphere`, `capsule`,
  `taperedCapsule`, `cylinder`, `torus`, `pyramid`, `prism`, `robe`,
  `crenellatedWall`, `convexHull` and `intersection`; each carries an optional
  primitive `bias` and Euler `rotationDeg` `[yaw,pitch,roll]`.
- `program` (optional): a complete embedded `SceneProgram` block for large
  procedural models (stadium parts). When present, `operations` may be empty
  and the generic `SceneProgramScene` executes the model program. Program
  materials must also be procedural.
- `impostor`: `seed`, `height`, `fallbackTint`, `handoffDistance` and canonical
  far-billboard `solids` (`box`, `ellipsoid`, `capsule`).

| File | Model |
|---|---|
| `landmarks/cristo-rei.vkmodel` | Cristo Rei: four-pier arched pedestal, chapel/terrace, 28 m figure with 28 m arm span. |
| `landmarks/ponte-25-abril.vkmodel` | Ponte 25 de Abril: 1,012.88 m main span, 190.47 m towers, truss, two cable pairs, piers/anchorages. |
| `landmarks/castelo-sao-jorge.vkmodel` | Castelo de São Jorge: mapped 80.5 × 78.7 m plan, 10 wall turrets + gatehouse + central tower, crenellated walls, barbican/moat, interior ranges. |
| `landmarks/aqueduto-aguas-livres.vkmodel` | Aqueduto das Águas Livres: 13-arch representative slice, piers, cornice/gallery, channel, ventilation lanterns. |
| `landmarks/padrao-descobrimentos.vkmodel` | Padrão dos Descobrimentos: caravel hull/sails, 33 figures, Henry the Navigator, facade and 50 m compass rose. |
| `stadium/*.vkmodel` | Nine-part Football Stadium complex: main stadium, entrances/tunnels/stairs, seats + shared impostor (6,000 seats, continuous contour-rainbow shading, unchanged placement), goals, advertising, scoreboards, complete interior/VIP/BOH/ticket/cafeteria/facility programmes, floodlights/gantry and 640 m forest/roads/empty parking/lighting site plan. |
| `trees/*.vkmodel` | Nine authored biome tree models (cork oak, eucalyptus, pine × young/mature-old) generated from their `.vktree` assets. |

The active `.vksettings` `directories.models` points at this folder
(`VULKAN_MODEL_LIBRARY` overrides it). Lisbon landmark placements live in
`assets/scenes/lisbon.vkscene` (`sceneConfiguration.models` entries carry the
layer, model type, UTM coordinates, ground elevation, yaw, seed/tint and
impostor hand-off distance). The Football Stadium scene references the nine
`stadium/*.vkmodel` documents from `sceneConfiguration.models` with
`modelPrograms: true`. `SceneDocumentScene`/`SceneProgramScene`/`LisbonTerrain`
stamp them through the generic `ModelDocument`/`SceneProgram` interpreters; the
files are not octree or GPU dumps.
