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
All built-in scenes except `main.vkscene` and `brush-showcase.vkscene`
explicitly author `sceneConfiguration.painterScale = 1.0`, the real-world
convention of one triplanar texture cycle per metre
(`OpenWorldTerrainConfig::kTextureUvScale`). `main.vkscene` keeps its historical
0.01 (100 m cycle) implicit inside `HeightmapIslandTerrain`,
`InfiniteTerrainListener` and `GlobalTrees`, and does not author a
`painterScale` field. `brush-showcase.vkscene` authors `0.1` (10 m cycle) for
its compact 8-50 m authored brush-landscape objects and the brush edits painted
onto them.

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
| `earth-global.vkscene` | Persistent global Earth scene (`earth-global`): stable Earth body/6,371 km radius, deterministic procedural continents/oceans/mountains/plains/plateaus/valleys/rivers/lakes/deserts/forests and material classes, always-available Level-A spherical globe representation with zero terrain chunks, spherical atmosphere (Rayleigh/Mie/ozone/haze scattering, optical depth/transmittance), three planet-fixed volumetric cloud layers with weather states, coherent sun/cloud/surface lighting, camera-driven regional/local/maximum octree refinement and optional Earth chunk residency; framed with `VULKAN_EARTH_VIEW=orbit|space|globe|limb|upper|entry|clouds|descent|regional|local|surface|ocean|coast` or `VULKAN_CAMERA`, selectable via `VULKAN_EARTH_SCENE=1`. |
| `moon-terrain.vkscene` | Persistent lunar surface scene (`moon-terrain`): Moon-local SDF octree at 1737.4 km radius with deterministic craters/highlands/maria/mountains/fine displacement, progressive global/regional/local/maximum LOD, no authored geometry; framed with `VULKAN_MOON_VIEW=far|regional|local|surface` or `VULKAN_CAMERA`, also selectable via `VULKAN_MOON_SCENE=1`. |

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
| `brush-showcase.vkscene` | `brush-showcase` (38th built-in scene, category `Cinematics`): 18 authored SDF landscape objects (valley floor, cliffs, ridge, terraces, shelves, outcrops, boulders), warm four-light rig, afternoon sky/clouds/atmosphere/wind/sun, `painterScale` 0.1, `surfaceWater.enabled=false`, disabled `weatherProfile` driver and enabled SDF grass; companion project `assets/animations/brush_showcase.vkanim`; see `docs/specs/brush-showcase.md`. |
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
| `human-character.vkscene` | Human Character Studio walking scene (`human-character`): shared geometry templates, granulated multilayer anatomy (`character.anatomy` explicit average-adult profile), `anatomyValidation` metadata (68 catalogue views: original 17 in order + 19 facial/skin/nail/muscle close-ups + 18 advanced eyelid/canthus/eyelash/nail close-ups + 14 dedicated anterior/posterior/side and regional musculature views; default `three-quarter`, neutral pose, complete mode) and `human-character` controller; companion 4 s walk projects. |
| `human-locomotion-validation.vkscene` | Procedural locomotion validation scene (`human-locomotion-validation`, 34th built-in scene): same human-character builder/controller plus four analytic ground lanes — flat floor (`x=-6`), 6° incline ramp (`x=-2`), 6° decline ramp (`x=2`) and a 0.12 m step at `z=1.5` (`x=6`) — matching `CharacterGroundSurface` presets for 18 automated walk/run/turn/posture/balance/gesture/terrain sequences rendered by `VULKAN_ANIMATION_AUTOTEST=human_locomotion_validation`; see `docs/specs/human-anatomy-validation.md` and `docs/human_locomotion_animation_upgrade.tex`. |
| `human-environment-interaction-validation.vkscene` | Human-environment interaction validation scene (`human-environment-interaction-validation`, `sceneKind` `human-character`, 35th built-in scene): same multilayer character plus static table/pedestal, chair, lean wall, push stop wall and low plinths authored with fine 0.05 m octree tiles, and nine dynamic props in `sceneConfiguration.interaction.objects` (small cube/sphere, medium/power boxes, cylinder tool, vertical handle weight, heavy floor box, push crate, carry floor box). Drives the 12-demo × four-view `HumanEnvironmentInteractionValidationProject` via `VULKAN_ANIMATION_AUTOTEST=human_environment_interaction_validation`; see `docs/specs/human-environment-interaction.md` and `docs/human_environment_interaction_upgrade.tex`. |
| `human-anatomy-validation.vkscene` | Dedicated anatomy inspection scene (`human-anatomy-validation`): same human-character builder/controller with neutral studio key/fill/rim/bounce lighting, soft daylight sky, explicit authored anatomy profile and `sceneConfiguration.anatomyValidation` views/pose/mode metadata for `VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` stills and interactive validation hooks; see `docs/specs/human-anatomy-validation.md`. |
| `football-stadium.vkscene` | Football Stadium: `sceneConfiguration.models` references nine categorized `stadium/*.vkmodel` documents (main stadium, entrances/tunnels/stairs, seats + impostor, goals, advertising, scoreboards, facilities, floodlights/gantry, landscaping) with `modelPrograms: true`; no inline program; 36 lights (4 directional, 32 point), shared root cube `[-760,+760]^3` (length 1520 m) and 8 composite-brush references. The main model builds the real-size 105 × 68 m pitch box (no raised white line SDFs), two-tier rounded bowl, facade, acrylic-plated cantilever roof and lamps; the entrances model carves the main entrance plus two secondary interior tunnels with staircases; the facilities model adds the full interior/VIP/BOH/ticket/cafeteria/lift programme; the landscaping model adds the 640 m forest/roads/empty parking/lighting/trail site plan; the seats model emits 6,000 real SDF seats and 6,000 impostor instances on the id-25 `Seats` layer (one shared 19,922,944-byte atlas, 15 m hand-off; placement hash `a4ea70222ff621a9`) with continuous contour-rainbow HSV/RGB shading and unchanged geometry; `initialEnvironment.cinematicToneMapping` enables ACES filmic exposure 0.75 to control the bright procedural surfaces. `sceneConfiguration.pitchGrass` enables the dedicated painted SDF pitch: dense mown curved blades (25-45 mm long, 3-5 mm wide, 48 per 0.125 m cell = 3072 blades/m²) over a painted flat turf base with analytic touchlines/goal lines/halfway line/centre circle+spot/penalty boxes (16.5 × 40.32 m)/six-yard boxes (5.5 × 18.32 m)/penalty spots (11 m)/penalty arcs (9.15 m)/corner arcs (1 m), 5.25 m mowing stripes, green variation, line wear, subtle wind and 25/90 m blade LOD; the main model `graphicsPolicy` sets `vegetation: true` and `grassMode: "sdf"`. Triangle/tessellation/vegetation gates come from the main model program’s `graphicsPolicy`. |
| `wildlife-anatomy-baseline.vkscene` | Diagnostic-only wildlife anatomy/biomechanics baseline capture scene (`wildlife-anatomy-baseline`, category `Validation`): neutral studio key/fill/rim/bounce lights, cloud-disabled neutral-grey sky, ground slab and `sceneConfiguration.wildlifeBaseline` driving `WildlifeBaselineRuntime` to feed one catalogue species or the 13-species overview through the unmodified `WildlifeRenderer` into the shared dynamic-SDF override; captures via `scripts/capture_wildlife_anatomy_baseline.py`; see `docs/reports/wildlife_anatomy_biomechanics_baseline_audit.tex`. |
| `football-stadium-architecture.json` | Generic `architecture-connectivity` v1 dataset for the stadium complex (81 spaces, 78 portals, 2 corridors, 8 stairs, 22 ramps, 3 lifts, 52 signs, 59 routes, 14 roads, 5 parking sections, 5 pedestrian paths, 20 lighting zones), validated against the real scene SDF by `src/world/architecture/` and `scripts/test_football_stadium_architecture.sh`. |

## Human Character scene

`human-character.vkscene` defines the Human Character Studio scene: a meter-scale
stone/asphalt ground slab authored as a `.vkscene` object and a `sceneConfiguration.character`
block (persistent definition id/name/proportions, explicit multilayer `anatomy` profile
and per-region template keys) plus `sceneConfiguration.anatomyValidation` metadata
(68 catalogue views: original 17 front/back/left/right/three-quarter/top and
face/eye/mouth/finger/hand/shoulder/torso/leg/foot close-ups plus 19
facial/skin/nail/muscle close-ups, 18 advanced eyelid/canthus/eyelash/nail
close-ups and 14 dedicated musculature full-body/regional close-ups; default `three-quarter` view, neutral standing
pose, complete visualization mode and available demo poses). The articulated
humanoid is rendered through the existing octree raymarcher dynamic SDF body path by
`HumanCharacterStudioController`; the companion walking projects are
`assets/animations/human_walk_4s.vkanim` and `human_walk_in_place_4s.vkanim`, rendered
to new `*_banner.mp4` outputs.

`human-anatomy-validation.vkscene` is the dedicated validation scene (`sceneType`
`human-anatomy-validation`, `sceneConfiguration.sceneKind = "human-character"`): neutral
studio lighting (shadowed key, fill, rim and bounce), soft daylight sky/atmosphere,
explicit authored anatomy profile, and the same `anatomyValidation` 68-view/pose/mode
metadata. `VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` renders clean PNG stills
(one frame per view) into `VULKAN_ANIMATION_OUTPUT`; see
`docs/specs/human-anatomy-validation.md`.

`human-social-interaction-validation.vkscene` (`sceneType`
`human-social-interaction-validation`, `human-character` builder) is the
dedicated multi-character social interaction validation scene: four explicitly
configured participants (Avery, Blake, Casey, Devon) with behavioural variation,
a discussion plinth topic object, group conversation configuration,
relationships and speech cues. It is used by
`HumanSocialInteractionValidationProject` (12 demos × 4 views = 48 sequences)
and the live Human Character Studio Social Interaction section.


`human-voice-speech-validation.vkscene` (`sceneType`
`human-voice-speech-validation`, `human-character` kind) is the dedicated
voice/speech validation scene: four explicitly voiced participants (English,
English-british, European Portuguese, English), pronunciation entries,
dialogue lines and synchronized gesture/expression/attention/breath/
vocalization events. It is consumed by `HumanVoiceSpeechValidationProject`
(12 demos × 4 views = 48 sequences) and the Studio Voice & Speech section.
