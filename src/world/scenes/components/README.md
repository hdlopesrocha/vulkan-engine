# `src/world/scenes/components/`

Generic document-driven terrain/forest/plant content components used by
`SceneDocumentScene`. They contain engine algorithms, not scene geometry:
all sizes, placements, paths, biome/forest/rock/plant recipes and layer names
come from the active `.vkscene` document (and optional per-tab terrain settings
snapshots). Per-scene C++ loader classes and `SceneLoaderFactory` no longer
exist.

**API reference:** [API.md](API.md)

| File | Role |
|---|---|
| `HeightmapIslandTerrain.hpp` | Heightmap-island terrain component (`main.vkscene`): reads terrain/fire/testCatalogue config, builds the round clipped heightmap island, sea, fire, catalogue display geometry and camera-following `InfiniteTerrainListener`. Keeps Main's historical `0.01` triplanar UV scale (100 m texture cycle). |
| `OpenWorldTerrain.hpp` | Open-world terrain component (`open-world`/`dynamic-materials`): Classic fBM or Fibonacci Curves surface, water slab, scene-local biome forest late binding and `defaultTerrainSettings()`/`stampWater()` helpers; real-world `1.0` uvScale (1 m cycle). Builds optional Phase 1–10 environment/hydrology/climate/erosion/ecosystem fields, exposes `ecosystemField()`/`createEcosystemField()`, logs ecosystem cells/species/preset/canopy/diversity/disturbance/memory/time and configures forest species profiles from the ecosystem preset; forced field cache when any field/ecosystem layer is enabled. Phase 11 `worldGenesis.enabled` runs `WorldGenerationCoordinator` (or cache reuse) before live-layer mutation, assigns generated surfaces/fields/manifest/progress through `WorldGenerationData`, logs world identity/stage statuses, and throws cleanly on cancelled/failed generation without partial scene mutation. |
| `LisbonTerrain.hpp` | Satellite DEM component for Lisbon: all UTM crop/directory/landmark placement values come from `lisbon.vkscene`; landmarks are stamped from `.vkmodel` documents; OSM lakes are stamped as transparent prisms and rivers are painted into the opaque terrain (`sceneConfiguration.riverPaint`) for `RiverSurface.glsl`; OSM woodland/inland water and scene-local biome forest use the real-world `1.0` uvScale (1 m cycle). |
| `MadeiraTerrain.hpp` | Satellite DEM component for Madeira: crop/directories/elevation/ocean parameters from `madeira.vkscene`; OSM lakes are transparent prisms and rivers/levadas are painted into the opaque terrain (`sceneConfiguration.riverPaint`); OSM woodland/water and scene-local biome forest use the real-world `1.0` uvScale (1 m cycle). |
| `MadeiraCinematicScene.hpp/.cpp` | Madeira river cinematic wrapper around `MadeiraTerrain`: delegates terrain/water/OSM forest late binding and builds three additive foreground layers (`Madeira Tropical Canopy`, `Madeira Banana Plants`, `Madeira Riverbank Trees`) from the real OSM Ribeira da Janela polyline and DEM; prefers authored Madeira/laurisilva `.vktree` assets discovered in the tree library (semantic stamping) and falls back to existing authored/generated tree models; generated fallbacks explicitly clear semantic bindings and use the documented legacy raw material policy. Each foreground layer's instance loop is one `OctreeTransaction`; any post-preflight stamp/cancellation/finalization failure rolls back all of that layer's octree mutations and discards its private impostor/foliage assets, while commit publishes both assets atomically and preserves other committed foreground units. Controlled by `sceneConfiguration.madeiraCinematic` (`enabled`, river/segment km, counts, offsets, seed); `VULKAN_MADEIRA_FOREGROUND=0`, `VULKAN_MADEIRA_FOREGROUND_SCALE`, `VULKAN_NO_TREES` and `VULKAN_TREES_PER_FAMILY=0` gates apply. |
| `WaterEnvironmentsScene.hpp/.cpp` | Camera-view helper for the built-in `water-environments` validation scene: reads authored `sceneConfiguration.views` presets (nine environments, suggested profiles) and selects one via `VULKAN_WATER_ENV_VIEW` (index or name). Geometry is authored as generic document objects. |
| `TreeLabValidationScene.hpp/.cpp` | Loader for the built-in `tree-lab-validation` scene: reads the 30-species × five-stage validation catalogue, loads the selected species' precomputed `.vktree`/`.vkfoliage` library assets through `BiomeTreeCache`, stamps all five stage SDF skeletons on five dedicated layers with foliage-card/impostor bindings using reusable semantic `TreeMaterialStampPlan` preflight and the validation minimum-size override, adds a ground slab (hidden for root close-ups) and resolves the seven validation cameras; unavailable species fail closed per stage with diagnostics while the ground slab and other stages remain intact. Select species/stage/view via `VULKAN_TREE_VALIDATION_SPECIES`, `VULKAN_TREE_VALIDATION_STAGE`, `VULKAN_TREE_VALIDATION_VIEW` (and `VULKAN_TREE_VALIDATION_GROUND=0`). |
| `EarthGlobalScene.hpp/.cpp` | Persistent global Earth scene component (`earth-global`): owns `EarthPlanetaryBody` + always-ready global spherical map, wraps the live opaque layer octree non-owningly as `EarthTerrainOctree`, keeps zero terrain chunks for a global-tier camera, refines bounded priority regions on camera movement, optionally integrates `EarthChunkResidency`, logs global coverage/land/ocean/chunk counts; `VULKAN_EARTH_ZERO_TERRAIN=1` suppresses refinement for atmosphere/cloud capture isolation. |
| `MoonTerrainScene.hpp/.cpp` | Persistent lunar octree scene component (`moon-terrain`): builds the Moon-local root cube from `MoonTerrainSdf`/`MoonTerrainOctree` into the live opaque layer without copying node data, reads `moonSeed`/relief/crater/LOD configuration from `sceneConfiguration`, and follows camera movement through `CameraMovedEvent`/`processPendingEvents` with progressive regional/local/maximum refinement. No triangles or separate lunar renderer. |
| `DesertBiome.hpp/.cpp` | Dune/rock/plant biome component: all dune, rock and plant parameters come from `desert.vkscene`; eight plant layers with shared atlas/card bindings; terrain, rocks and plant stamps use the real-world `1.0` uvScale (1 m cycle). |

Phase 12 `OpenWorldTerrain` runs `GeologicalTimeMachine` when
`geologicalTime.enabled` through World Genesis Stage E or before the legacy
final environment/hydrology/water/forest build, exposes
`geologicalEvolution()`/`geologicalState()`/`geologicalEvolvedSurface()`,
tracks final simulated sea level as selected water level, attaches the
geological exposure provider to the legacy/final environment field and logs
timeline events/age/layers/sea level/memory/simulation time.


Phase 13 `OpenWorldTerrain` runs `HydrologyEvolutionSimulator` via World
Genesis Stage E or the legacy loader when `hydrologicalEvolution.enabled`
(after optional geological time, before final fields/hydrology/water/forest),
skips direct Phase 6 erosion, updates Phase 12 strata with dynamic height
deltas, consumes the resulting provider in the final environment field,
exposes `hydrologicalEvolution()`/`hydrologyEvolutionField()`/
`hydrologicalEvolvedSurface()` and logs channels/lakes/deltas/waterfalls/
sediment accounting/memory/simulation time.


## Phase 16 insect ecology

`OpenWorldTerrain` includes and exposes `insectEcologyWorld()` and
`insectRenderSnapshot()`, resets/assigns them from `WorldGenerationData` or
the legacy loader, builds `InsectEcologyWorld` after the ecological world and
before wildlife, wires `WildlifeWorld::setInsectFoodProvider()` when both are
enabled, logs insect metrics, and includes `settings.insectEcology.enabled` in
environment-field build/cache/log gating. See
`docs/specs/insect-ecology-pollination-soil-networks.md`.
