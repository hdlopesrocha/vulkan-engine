# `src/world/scenes/document/`

Vulkan-free `.vkscene` scene document format, built-in document library and
the generic `SceneDocumentScene` builder. A `.vkscene` is the deterministic,
validated recipe counterpart of `.vkanim`: metadata, presentation, camera,
authored lights, dynamic layer declarations, scene configuration (objects,
program, terrain/forest/model/water recipes), environment blocks, assets and
required features — never octree/topology/GPU state. Built-in files live in
[`assets/scenes/`](../../../../assets/scenes/README.md).

**API reference:** [API.md](API.md) · **Format specification:**
[docs/specs/scene-document.md](../../../../docs/specs/scene-document.md)

## Contents

| File | Purpose |
|---|---|
| `SceneDocument.hpp/.cpp` | Top-level v1 `.vkscene` document: metadata, recipe blocks (including `weatherProfile`/`weatherSimulation`), presentation, camera, lights, dynamic layers, objects, assets, required features, validation/forbidden-state checks, deterministic serialize/deserialize, atomic save/load, referenced/portable export (copies `.vkweather`) and content hash. |
| `SceneDocumentCamera.hpp/.cpp` | Camera pose record. |
| `SceneDocumentLight.hpp/.cpp` | Directional/point light record (direction or azimuth/elevation). |
| `SceneDocumentLayer.hpp/.cpp` | Dynamic layer declaration (`id`, `name`, `renderer`, `role`, `enabled`, extras). |
| `SceneDocumentLibrary.hpp/.cpp` | Sorted `*.vkscene` discovery (configured `.vksettings` scenes directory/`VULKAN_SCENE_LIBRARY`), duplicate-type rejection and lookup. |
| `GeoReferenceDocument.hpp/.cpp` | Versioned `.vkgeo` georeference document (`format: "vulkan-georeference"`, `version: 1`): site/UTM/SRS/crop/DEM extent/vertical range/map root/ocean slab/OSM data paths, validation, deterministic JSON, atomic save/load and asset path resolution (`assets/geo/`). |
| `SceneDocumentScene.hpp/.cpp` | Single generic `SceneContentBuilder` for all `.vkscene` documents: delegates `sceneConfiguration.program` and `modelPrograms: true` `sceneConfiguration.models` lists to `SceneProgramScene`, dispatches terrain/forest/landmark/plant scene kinds to `components/`, runs the authored `objects` interpreter (box, sphere/ellipsoid, capsule, taperedCapsule, cylinder, torus, roundedBox, rock, csg, text; add/cut/paint; procedural (with per-object `hsv` tint applied)/simple/alpha/normal/pattern/materialSlot brushes; layer selection), provides `test-shape`/`procedural-texture-lab` runtime views, the `building-placement` scene kind (`BuildingPlacementScene` from `src/world/civilizations/`, a minimal A2 multi-root placement validation builder) and dynamic cameras, forwards impostor/foliage/event/forest late-binding results and the active component's read-only world fields (`environmentField`, `vegetationDensityField`, `linearFeatureNetwork`, `hydrologyField`, `climateField`, `erosionField`) so Open World widgets, the Phase 9 fog-map bridge and weather/climate controls see the same data for document-loaded and procedural scenes. When `sceneConfiguration.settlementLayout` is present (opt-in, default off), `SceneDocumentScene` also runs the A4 settlement planner on the active component's real `environmentField()`/`linearFeatureNetwork()` after its load, logs `[SettlementLayout]` layout/stamp manifests and stamps preflighted A2 root layers through `BuildingMultiRootStamper`. `sceneType == "madeira-river-cinematic"` selects `MadeiraCinematicScene` (wrapping `MadeiraTerrain` plus the river foreground vegetation) instead of plain `MadeiraTerrain`. Generic objects, test-shape and procedural-texture-lab stamps use `sceneConfiguration.painterScale` (default `1.0`, real-world one triplanar texture cycle per metre; `brush-showcase` authors `0.1` for its 8-50 m authored objects); Main keeps its historical `0.01` inside the terrain components. `SceneInitialEnvironmentApplicator` applies `initialEnvironment.surfaceWater` (`enabled` + clamped surface-water fields) alongside weather/sky/clouds/atmosphere/wind/sun/snow/fog/dust. |

Phase 11 forwarding: `SceneDocumentScene` also forwards the active Open World component's `surfaceFormationField()`, `worldGenerationManifest()` and `worldGenerationProgress()` in addition to environment/vegetation/linear/hydrology/climate/erosion/ecosystem fields; see `docs/specs/integrated-world-generation.md`.

Phase 12: `SceneDocumentScene` forwards `geologicalEvolution()` and
`geologicalState()` from the active component so the Open World widget can
inspect timeline checkpoints, cross-sections and location history.


Phase 13: `SceneDocumentScene` also forwards
`hydrologicalEvolution()`, `hydrologyEvolutionField()` and
`hydrologicalEvolvedSurface()` to the widget/app.


## Phase 16 insect ecology

`SceneDocumentScene` forwards `insectEcologyWorld()` and
`insectRenderSnapshot()` from the active scene component to `MyApp`/widget.

## Directional spot JSON (stadium floodlights)

A directional light in a `.vkscene` / `SceneDocumentLight` record may carry an
optional `spot` object:

```json
{ "type": "directional", "direction": [x, y, z],
  "spot": { "position": [x, y, z], "beamAngleDeg": 72.0, "softness": 0.35 } }
```

`SceneDocumentLight::validate()` requires finite fixture position,
`beamAngleDeg in (0,180)` and `softness in [0,1]`; missing `spot` preserves the
legacy non-spot record. `writeJson()` emits the block only when `spot` is set.
`applySceneLightPreset()` forwards the parsed spot fields to
`DirectionalLight::setSpot()`.
