# `src/world/scenes/document/` API

Public header contracts for the `.vkscene` scene document format and generic
builder. Include the owning header directly.

## `SceneDocumentScene` (`SceneDocumentScene.hpp`)

`SceneDocumentScene : public SceneContentBuilder, public sceneforest::SceneForestLateBinding`

- `SceneDocumentScene()`, `explicit SceneDocumentScene(scene::LoadOptions options)`, `~SceneDocumentScene()`.
- `void setSceneLayers(const std::vector<SceneContentBuilder::SceneLayerInfo>&) override`.
- `void loadScene(std::vector<Octree*>&, std::vector<Octree::OctreeNodeDataHandler>&, std::vector<Octree::OctreeNodeDataHandler>&) override` — dispatches the document: `sceneConfiguration.program` or `modelPrograms` model list → `SceneProgramScene`; terrain/forest/landmark/plant scene kinds → component; `sceneKind: "building-placement"` → `BuildingPlacementScene` (A2 multi-root validation/placement builder reading `sceneConfiguration.buildingPlacement`); `test-shape`/`procedural-texture-lab` → runtime view; otherwise executes authored `objects`. After an active component loads, an opt-in `sceneConfiguration.settlementLayout` block (default absent/disabled) runs `SettlementLayoutPlanner` on the component's `environmentField()`/`linearFeatureNetwork()` and stamps successes into declared root layers via `BuildingMultiRootStamper::stamp()`, logging `[SettlementLayout]` plan/manifest/stamp manifests; failures are reported through `error()`.
- `std::vector<LayerImpostorBinding> layerImpostors() const override`; `std::vector<LayerFoliageBinding> layerFoliage() const override`; `SceneCameraPose cameraPose() const override`.
- `std::shared_ptr<const EnvironmentalField> environmentField() const override`; `vegetationDensityField() const override`; `linearFeatureNetwork() const override`; `hydrologyField() const override`; `climateField() const override`; `erosionField() const override` — forward the active component's read-only world fields (null when inactive), so document-loaded Open World scenes expose the same fields as procedural components to widgets, climate/weather mapping and the Phase 9 `AtmosphereFogMap` bridge.
- `IEventHandler* eventHandler() override`; `void rebindEventHandlers(...) override`; `Octree* eventLayerOctree() const override`; `bool hasPendingEvents() const override`; `std::vector<size_t> processPendingEvents() override`; `std::shared_ptr<sceneforest::SceneForestBuild> takePendingSceneForest() override`.
- `const std::string& error() const`.

Generic object, `test-shape` and `procedural-texture-lab` stamping uses
`sceneConfiguration.painterScale` as the triplanar UV scale, with a `1.0`
fallback (real-world one texture cycle per metre). Every built-in scene except
Main (implicit historical `0.01` in `HeightmapIslandTerrain`/
`InfiniteTerrainListener`/`GlobalTrees`) and `brush-showcase` (`0.1`, 10 m
cycle for its authored 8-50 m objects) authors `1.0`. `MyApp::applyBrushEventToLayer`
reads the active scene document's `painterScale` for brush rewrites. The
`initialEnvironment` applicator also parses `surfaceWater` (enabled and
clamped `SurfaceWaterSettings` fields).

Object records in `objects` support `shape` = `box`, `sphere`/`ellipsoid`
(radius or radii), `capsule`, `taperedCapsule` (radiusA/radiusB), `cylinder`
(halfExtents scale or radius/height), `torus` (radius scale + normalizedRadii/
radii), `roundedBox`, `rock` (halfExtents/radii + Perlin/RockChop parameters),
`csg` (`primitives` + `operations`), and `text` (`text`, `fontPath`,
`heightMeters`/`fitHeightMeters`, `widthMeters`, `depthMeters`, `position`).
Common fields: `id`/`label`, `layer` (index or name), `operation`
(`add|cut|delete|paint`), `tileSize`/`tile`, `simplifier`, `rotationDeg`
`[yaw,pitch,roll]`, `center`/`min`/`max`, and brushes `brush: {kind: simple|
procedural|alpha|normal|pattern|lab|slot|testDefault, ...}` or
`materialSlot`/`materialBase`/`pattern`.

## `SceneDocument` (`SceneDocument.hpp`)

- `static constexpr int kFormatVersion = 1`, `kFormatIdentifier = "vulkan-scene"`, `kCompatibilityFormatIdentifier = "vulkan-engine-scene"`.
- Metadata fields: `name`, `description`, `engineVersion`, `createdUtc`, `formatVersion`.
- Recipe fields: `sceneType` (`empty`/builder id), `sceneName`, `worldSize`, `chunkSize`, `seed`, JSON object blocks `sceneConfiguration`, `terrainConfiguration`, `initialEnvironment`, `proceduralSeeds`, `materials`, `dependencyVersions`, arrays `objects` (`geojson::Value`) and `dynamicLayers` (`SceneDocumentLayer`), plus `WeatherProfileReference weatherProfile` (default `../weather/mediterranean.vkweather`/`mediterranean`, enabled/autoAdvance) and `WeatherSimulationConfig weatherSimulation` (default `dayDurationMinutes=24.0`, `simulationSpeed=1.0`, seed 12345, start 2026-06-21 12:00).
- Presentation fields: `displayName`, `category`, `testShapePicker`, `musicReactive`, `editable`, `globalForest`, `sceneForest`.
- Initial look: `camera` (`SceneDocumentCamera`), `lights` (`std::vector<SceneDocumentLight>`), `assets` (`AnimationAssetManifest`, shared manifest contract with `.vkanim`), `requiredFeatures`.
- Unknown top-level fields preserved in `extraFields`.
- Typed configuration accessors: `configMember(key)`, `configNumber(key,double&)`, `configFloat(key,fallback)`, `configInt(key,fallback)`, `configBool(key,fallback)`, `configString(key,fallback)`, `configObject(key)`.
- Validation: `validate(error,warnings)` (recipe bounds, blocks, layers, lights, camera, weather reference/simulation ranges, forbidden state, assets), `validateAssetAvailability(baseDir,error,warnings)`, `validateWeatherProfileAvailability(sceneDirectory,error,warnings)` (resolves/loads referenced `.vkweather` and verifies matching profile ID), `containsForbiddenState(foundKey)` (rejects octree/nodes/children/topology/SDF-array/GPU/cache keys and forbidden asset types).
- Codec/files: `serialize()` deterministic pretty JSON including `weatherProfile`/`weatherSimulation`, `deserialize(json,error)` (accepts current/compatibility format, rejects future versions/malformed/invalid documents, missing weather fields default Mediterranean/24 min, normalizes unknown fields), `saveToFile(path,error)` atomic temp+rename, `loadFromFile(path,error)` parses/validates, checks asset and weather-profile availability relative to CWD or file parent.
- Export/hash: `exportReferenced(path,assetBaseDir,error)`, `exportPortable(directory,assetBaseDir,documentFilePathOut,error)` copies assets under `assets/<key>/<file>`, rewrites manifest paths and matching path strings in recipe/configuration/object blocks, copies the referenced `.vkweather` to `assets/weather/<filename>` with rewritten `weatherProfile.path`, and writes `directory/scene.vkscene`; `contentHash()` covers `sceneType`, `sceneName` and canonical serialization.

## `SceneDocumentCamera` (`SceneDocumentCamera.hpp`)

- Fields: `valid`, `position` (`glm::vec3`), `yawDeg`, `pitchDeg`, `rollDeg`, `farPlane`.
- `glm::quat orientation() const` — `makeSceneCameraPose` yaw→pitch→roll convention.
- `validate(error)`, `writeJson(JsonWriter&)`, `static readJson(const geojson::Value&, SceneDocumentCamera&, std::string* error)`.

## `SceneDocumentLight` (`SceneDocumentLight.hpp`)

- `enum class Type { Directional, Point }`; fields `type`, `name`, `enabled`, `castShadows`, `color`, `intensity`, directional `direction` (light-to-scene) and point `position`, `attenuation`, `range`.
- `validate(error)`, `writeJson(JsonWriter&)`, `static readJson(node,out,error)` (reads canonical `direction` or authoring `azimuthDeg`/`elevationDeg` for directional).

## `SceneDocumentLayer` (`SceneDocumentLayer.hpp`)

- Fields: `name`, optional explicit `id` (`-1` assigns next free), `renderer` (`solid|water|video`), informational `role`, `enabled`, `global`, preserved `extraFields`. Scene-forest layers may carry `"tree": "assets/trees/<type>.vktree"` and `"model": "assets/models/trees/<type>.vkmodel"` in `extraFields`.
- `validate(error)`, `writeJson(JsonWriter&)`, `static readJson(node,out,error)`.

## `GeoReferenceDocument` (`GeoReferenceDocument.hpp`)

- `static constexpr int kFormatVersion = 1`; `kFormatIdentifier = "vulkan-georeference"`; `kExtension = ".vkgeo"`.
- Fields: metadata (`name`, `description`, `engineVersion`), `site`, `targetSrs`, `utmZone`, `centerEasting`, `centerNorthing`, `extentX`, `extentZ`, `pixelSize`, `minElevation`, `maxElevation`, `minY`, `maxY`, `mapRootSize`, `waterLevel`, `heightmapDirectory`, `forestData`, `waterData`, optional ocean slab (`oceanHalfExtent`, `oceanTileSize`, `oceanDepth`, `oceanRootSize`), `sourcePath`.
- `bool validate(error)`, `serialize()`, `deserialize(json,error)`, `saveToFile(path,error)`, `loadFromFile(path,error)`.
- `static std::string resolvePath(configured, ownerDocumentPath = {})` — absolute, CWD, scene-relative, `assets/geo/`, `bin/` or parent asset roots.

## `SceneDocumentLibrary` (`SceneDocumentLibrary.hpp`)

- `bool loadDirectory(directory,error)` — sorted `*.vkscene` load; rejects parse/validation errors and duplicate `sceneType`.
- `bool loadBuiltins(error)` — resolves and loads the staged built-in library.
- `documents()`, `findByType(sceneType)`, `clear()`.
- `static std::string findBuiltinDirectory()` — honours `VULKAN_SCENE_LIBRARY`, then `assets/scenes`, `bin/assets/scenes`, `../assets/scenes`, `../../assets/scenes`.

Phase 11 forwarding: `SceneDocumentScene` also forwards the active Open World component's `surfaceFormationField()`, `worldGenerationManifest()` and `worldGenerationProgress()` in addition to environment/vegetation/linear/hydrology/climate/erosion/ecosystem fields; see `docs/specs/integrated-world-generation.md`.

Phase 12: `SceneDocumentScene::geologicalEvolution()` and
`geologicalState()` override the `SceneContentBuilder` forwarding methods
(returning null when unsupported).


Phase 13: `SceneDocumentScene::hydrologicalEvolution()`,
`SceneDocumentScene::hydrologyEvolutionField()` and
`SceneDocumentScene::hydrologicalEvolvedSurface()` override the
`SceneContentBuilder` forwarding methods from the active component.


## Phase 16 additions

- `std::shared_ptr<InsectEcologyWorld> SceneDocumentScene::insectEcologyWorld() const override;`
- `std::shared_ptr<const InsectRenderSnapshot> SceneDocumentScene::insectRenderSnapshot() const override;`

### `SceneDocumentLight` spot extension

`bool spot = false; glm::vec3 spotPosition{0}; float spotBeamAngleDeg = 20.0f;
float spotSoftness = 0.35f;` Optional JSON member `spot` on directional
lights with required `position` and `beamAngleDeg` (softness defaults to 0.35);
`validate()` checks finite values and open beam-angle range; `writeJson()`
round-trips the block only when `spot` is true.


Task 05: `SceneContentBuilder::terrainHeightSurface()` exposes the authoritative read-only terrain `HeightFunction` selected by a loader (`OpenWorldTerrain` implements it; `SceneDocumentScene` forwards the active component); `WildlifeRenderer`/MyApp consumes it through the read-only `WildlifeHeightFunctionGroundProvider` adapter. `SceneDocumentScene` also accepts generic `heightmap` objects backed by `WildlifeAnalyticTerrain` + the existing `HeightMapDistanceFunction` SDF for the Task 05 diagnostic terrain scene.
