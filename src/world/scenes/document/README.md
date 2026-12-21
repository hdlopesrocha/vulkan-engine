# `src/world/scenes/document/`

Vulkan-free `.vkscene` scene document format and built-in document library.
A scene document is the deterministic, validated recipe counterpart of the
`.vkanim` project: it stores builder identity/configuration, presentation
metadata, camera, authored lights, dynamic layer declarations, object records,
environment blocks, assets and required features — never octree/topology/GPU
state. The built-in files live in [`assets/scenes/`](../../../../assets/scenes/README.md).

**API reference:** [API.md](API.md) · **Format specification:** [docs/specs/scene-document.md](../../../../docs/specs/scene-document.md)

## Contents

| File | Purpose |
|---|---|
| `SceneDocument.hpp/.cpp` | Top-level v1 `.vkscene` document: metadata, recipe fields (including typed `weatherProfile` reference and scene-level `weatherSimulation` day-duration/speed/seed config), presentation, camera, lights, dynamic layers, objects, assets, required features, validation/forbidden-state checks, weather dependency availability, deterministic serialize/deserialize, atomic save/load, referenced/portable export (copies referenced `.vkweather`) and content hash. |
| `SceneDocumentCamera.hpp/.cpp` | Camera framing record (`valid`, position, yaw/pitch/roll degrees, far plane) with quaternion conversion, validation and JSON codec. |
| `SceneDocumentLight.hpp/.cpp` | Directional/point light entry record mapped to `lighting::DirectionalLight`/`PointLight`, with validation and JSON codec (supports direction vectors or authoring azimuth/elevation). |
| `SceneDocumentLayer.hpp/.cpp` | Dynamic layer declaration (`id`, `name`, `renderer`, `role`, `enabled`, `global`, preserved extras) for generic host layer installation. |
| `SceneDocumentLibrary.hpp/.cpp` | Loads every `*.vkscene` in a directory in sorted order, rejects duplicate scene types, resolves the staged `assets/scenes` path (with `VULKAN_SCENE_LIBRARY` override) and finds documents by `sceneType`. |
| `SceneJson.hpp/.cpp` | Deterministic JSON helpers (write/string/member/set/vec3/vec4/read/hash/equal) used by the scene document codec, OpenWorldTerrainSettings configuration codec and document-driven loaders; keeps the helpers independent of the animation module's helper names. |
