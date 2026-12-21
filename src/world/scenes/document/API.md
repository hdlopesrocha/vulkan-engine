# `src/world/scenes/document/` API

Public header contracts for the `.vkscene` scene document format. Include the owning header directly.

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

- Fields: `name`, optional explicit `id` (`-1` assigns next free), `renderer` (`solid|water|video`), informational `role`, `enabled`, `global`, preserved `extraFields`.
- `validate(error)`, `writeJson(JsonWriter&)`, `static readJson(node,out,error)`.

## `SceneDocumentLibrary` (`SceneDocumentLibrary.hpp`)

- `bool loadDirectory(directory,error)` — sorted `*.vkscene` load; rejects parse/validation errors and duplicate `sceneType`.
- `bool loadBuiltins(error)` — resolves and loads the staged built-in library.
- `documents()`, `findByType(sceneType)`, `clear()`.
- `static std::string findBuiltinDirectory()` — honours `VULKAN_SCENE_LIBRARY`, then `assets/scenes`, `bin/assets/scenes`, `../assets/scenes`, `../../assets/scenes`.

## `SceneJson` (`SceneJson.hpp`)

- `sceneJsonWrite`, `sceneJsonString`, `sceneJsonMember`, `sceneJsonMutableMember`, `sceneJsonSetMember`, `sceneJsonVec3`, `sceneJsonVec4`, `sceneJsonReadNumber/String/Bool/Vec3`, `sceneJsonEqual`, `sceneJsonParseOrNull`, `sceneJsonHash`, `sceneJsonIsFiniteNumber`.
