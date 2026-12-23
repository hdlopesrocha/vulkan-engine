# Built-in `.vkscene` scene documents

This directory is the authoritative library of built-in scene definitions.
`SceneTypeRegistry::builtins()` loads every `*.vkscene` file in sorted order
through `SceneDocumentLibrary` (staged into `bin/assets/scenes/` by the build),
so the scene catalogue, presentation flags, camera poses, authored lights,
extra layer declarations and consumed builder configuration/objects are data.
Most scenes still use a C++ loader for their procedural algorithm; a document
with a `sceneConfiguration.program` object is instead executed generically by
`SceneProgramScene` (`src/world/scenes/program/`, expression core in
`src/core/expr/`) through `SceneLoaderFactory` with no per-scene loader. Fields
that mirror algorithm constants are explicitly listed as metadata in
[`docs/specs/scene-document.md`](../../docs/specs/scene-document.md).
Diorama tree crowns can be authored as `sceneConfiguration.leafCanopies`
entries (`center`, `radii`, optional `shape`/`density`/`color`), which
`SdfVegetationSceneBuilder` renders as wind-reactive SDF leaf clusters.
All built-in scenes except `main.vkscene` explicitly author
`sceneConfiguration.painterScale = 1.0`, the real-world convention of one
triplanar texture cycle per metre (`OpenWorldTerrainConfig::kTextureUvScale`).
`main.vkscene` keeps its historical 0.01 (100 m cycle) implicit inside
`HeightmapIslandTerrain`, `InfiniteTerrainListener` and `GlobalTrees`, and does
not author a `painterScale` field.

A `.vkscene` file is a deterministic JSON scene recipe (`format:
"vulkan-scene"`, `version: 1`). It never stores octree nodes, topology,
generated SDF arrays, GPU buffers or mesh caches; those remain generated at
runtime by the loader named by `sceneType`. See
[`docs/specs/scene-document.md`](../../docs/specs/scene-document.md) for the
schema, validation rules and portable export contract.

Files:

| File | Scene type |
|---|---|
| `empty.vkscene` | Blank scene document with the neutral sun rig |
| `main.vkscene` | Main heightmap island, infinite terrain and global forest |
| `open-world.vkscene` | Open World 8.192 km SDF terrain, sea and scene forest |
| `dynamic-materials.vkscene` | Open World terrain with procedural LandBrush |
| `lisbon.vkscene` | Lisbon EU-DEM/OSM terrain, landmarks and scene forest |
| `madeira.vkscene` | Madeira GLO-30 terrain, Atlantic and scene forest |
| `madeira-river-cinematic.vkscene` | Madeira river cinematic (`sceneType` `madeira-river-cinematic`): same 112 x 88 km GLO-30/UTM 28N georeference and OSM woodland/water, dense nine-layer OSM scene forest, tropical/subtropical Atlantic afternoon `initialEnvironment`, and three additive foreground vegetation layers around the Ribeira da Janela corridor (Madeira Tropical Canopy, Madeira Banana Plants, Madeira Riverbank Trees) built by `MadeiraCinematicScene`. Companion project: `assets/animations/madeira_river_cinematic.vkanim`; see `docs/specs/madeira-river-cinematic.md`. |
| `desert.vkscene` | Desert dunes, canyon rocks and eight plant layers |
| `test.vkscene` | Single selected TestShape with per-role materials |
| `music.vkscene` | Seven music-reactive capsules with explicit object list |
| `pattern-test.vkscene` | Secondary-SDF pattern displacement test |
| `blend-test.vkscene` | Smooth secondary-SDF blend test |
| `displacement-test.vkscene` | Flat slab and sphere true-displacement test |
| `visibility-test.vkscene` | Alpha/opacity stack and optional water continuation |
| `lighting-test.vkscene` | Ground plus six solids with six authored lights |
| `volumetric-sunlight.vkscene` | Validation scene for shadow-aware volumetric sunlight: indoor room with window opening plus block-building cluster |
| `surface-water-weather.vkscene` | Thunderstorm / surface-water validation scene: flat base, shallow inclined slab, steep slope, carved concave bowl, V-valley drainage channel, multiple material slots and reflective props across multiple chunks/LODs. |
| `water-environments.vkscene` | Water rendering overhaul validation scene (`water-environments`): nine authored environments (sandy beach, rocky coast, calm mountain lake, open ocean, rough sea, river with rocks, estuary, sheltered lagoon, waterfall and rapids) with nine camera presets (`VULKAN_WATER_ENV_VIEW=0..8`, named views) and suggested profiles rendered via `VULKAN_WATER_PROFILE`/UI. |
| `tree-lab-validation.vkscene` | Tree Lab botanical validation scene (`tree-lab-validation`): full 30-species × five-stage catalogue manifest (150 entries) and seven camera presets (`front`, `side`, `three-quarter`, `closeup-trunk`, `closeup-foliage`, `closeup-root`, `crown-silhouette`). `TreeLabValidationScene` builds the selected species' five stages on dedicated layers from `assets/trees/library/**` and `assets/models/trees/library/**`; select with `VULKAN_TREE_VALIDATION_SPECIES/_STAGE/_VIEW` (`VULKAN_GENERATE_SCENE=tree-lab-validation` or `VULKAN_SCENE=../assets/scenes/tree-lab-validation.vkscene`). |
| `surface-mapping.vkscene` | Five mapping test objects sharing one material |
| `sdf-materials.vkscene` | Nine procedural SDF material pads |
| `realism.vkscene` | Visual-realism shoreline, snow, masonry and pillars |
| `wall-destruction.vkscene` | Brick floor for the Voronoi SDF wall destruction film (Animation A): warm key/cool fill/cool rim/bounce/impact light rig, low-density volumetric dust environment, real-size (`painterScale` 1.0, ~0.167 m six-cell paving bricks) paver floor and opt-in ACES filmic tone mapping |
| `real-brick-wall-destruction.vkscene` | Brick floor for the independent individual-brick masonry destruction film (Animation B): same cinematic light/dust/tone-mapping setup with real-size (`painterScale` 1.0, ~0.167 m six-cell paving bricks) paver floor, no Voronoi path |
| `brick-text-cinematic.vkscene` | Alpine lake diorama and dynamic brick-sign "v0.5.0" cinematic; ten conifers use 90 `sceneConfiguration.leafCanopies` SDF leaf-cluster volumes (no crown spheres); the default Mediterranean `weatherProfile` stays enabled with `initialEnvironment.snow` disabled, and the autotest overlays smooth explicit environment tracks |
| `procedural-biome-text.vkscene` | Eight-biome natural procedural "procedural" word cinematic; four rock outcrops use non-displacing natural rock brush indices 74/47/48/74 |
| `surface-effects-lab.vkscene` | 5x6 surface-effects comparison lab |
| `procedural-texture-lab.vkscene` | Isolated procedural material studio viewer |
| `matrix-sphere.vkscene` | Isolated-night Matrix Digital Rain Sphere cinematic: one pure analytic SDF sphere, scene-local green point light and logical `sceneConfiguration.matrixSphere` config for translucent emissive shell, deterministic 3D glyph rain, glyph shadows and sphere-sourced lens flare. |
| `human-character.vkscene` | Human Character Studio walking scene (`human-character`): shared geometry templates, granulated multilayer anatomy (`character.anatomy` explicit average-adult profile), `anatomyValidation` metadata (11 catalogue views, default `three-quarter`, neutral pose, complete mode) and `human-character` controller; companion 4 s walk projects. |
| `human-anatomy-validation.vkscene` | Dedicated anatomy inspection scene (`human-anatomy-validation`): same human-character builder/controller with neutral studio key/fill/rim/bounce lighting, soft daylight sky, explicit authored anatomy profile and `sceneConfiguration.anatomyValidation` views/pose/mode metadata for `VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` stills and interactive validation hooks; see `docs/specs/human-anatomy-validation.md`. |
| `football-stadium.vkscene` | Football Stadium: `sceneConfiguration.models` references nine categorized `stadium/*.vkmodel` documents (main stadium, entrances/tunnels/stairs, seats + impostor, goals, advertising, scoreboards, facilities, floodlights/gantry, landscaping) with `modelPrograms: true`; no inline program. The main model builds the real-size 105 × 68 m pitch box (no raised white line SDFs), two-tier rounded bowl, facade, acrylic-plated cantilever roof and lamps; the entrances model carves the main entrance plus two secondary interior tunnels with staircases; the seats model emits 6,620 real SDF seats and 6,620 impostor instances on the id-25 `Seats` layer (one shared 19,922,944-byte atlas, 15 m hand-off). `sceneConfiguration.pitchGrass` enables the dedicated painted SDF pitch: dense mown curved blades (25-45 mm long, 3-5 mm wide, 48 per 0.125 m cell = 3072 blades/m²) over a painted flat turf base with analytic touchlines/goal lines/halfway line/centre circle+spot/penalty boxes (16.5 × 40.32 m)/six-yard boxes (5.5 × 18.32 m)/penalty spots (11 m)/penalty arcs (9.15 m)/corner arcs (1 m), 5.25 m mowing stripes, green variation, line wear, subtle wind and 25/90 m blade LOD; the main model `graphicsPolicy` sets `vegetation: true` and `grassMode: "sdf"`. Triangle/tessellation/vegetation gates come from the main model program’s `graphicsPolicy`. |

## Human Character scene

`human-character.vkscene` defines the Human Character Studio scene: a meter-scale
stone/asphalt ground slab authored as a `.vkscene` object and a `sceneConfiguration.character`
block (persistent definition id/name/proportions, explicit multilayer `anatomy` profile
and per-region template keys) plus `sceneConfiguration.anatomyValidation` metadata
(front/back/left/right/three-quarter/top/face/hands/feet close-up views, default view,
default standing pose, visualization mode and available demo poses). The articulated
humanoid is rendered through the existing octree raymarcher dynamic SDF body path by
`HumanCharacterStudioController`; the companion walking projects are
`assets/animations/human_walk_4s.vkanim` and `human_walk_in_place_4s.vkanim`, rendered
to new `*_banner.mp4` outputs.

`human-anatomy-validation.vkscene` is the dedicated validation scene (`sceneType`
`human-anatomy-validation`, `sceneConfiguration.sceneKind = "human-character"`): neutral
studio lighting (shadowed key, fill, rim and bounce), soft daylight sky/atmosphere,
explicit authored anatomy profile, and the same `anatomyValidation` view/pose/mode
metadata. `VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` renders clean PNG stills
(one frame per view) into `VULKAN_ANIMATION_OUTPUT`; see
`docs/specs/human-anatomy-validation.md`.
