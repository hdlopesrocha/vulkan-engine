# `src/app/scenes/`

Application-side scene lifecycle: manager, tabs, type registry and material controller.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `SceneManager.cpp` | Deferred tab/content queue, async build and `.vkscene`/`.scene` file loading. Reads and validates `.vkscene` documents, resolves their builder through the registry, applies document camera/lights/layer declarations/configuration, and keeps legacy binary `.scene` V1–V8 loading intact. |
| `SceneManager.hpp` | Owns the dynamic scene documents and their cameras, the deferred tab/content |
| `SceneMaterialController.cpp` | Catalogue scenes use the live animated 3D cell field for slot 3, |
| `SceneMaterialController.hpp` | Owns the application-global secondary-SDF pattern material range. MusicScene |
| `SceneTab.cpp` | cpp source |
| `SceneTab.hpp` | One independently owned scene document: its CPU octrees/chunk state, persisted camera, selected TestShape/tree/text/material inputs, per-tab Open World terrain settings and its `.vkscene` document (`document()`/`setDocument()`). |
| `SceneTypeRegistry.cpp` | Loads `assets/scenes/*.vkscene` through `SceneDocumentLibrary` and derives every built-in `SceneType` (id, display name, category, flags, camera, builder factory, shared document). |
| `SceneTypeRegistry.hpp` | Registry of scene factories and presentation metadata populated from the `.vkscene` library. New scenes |
- **Live recipe replacement:** `SceneManager::requestReplaceDocument(document)` installs an edited same-type `.vkscene` document on the active tab and queues a deferred rebuild with `keepCamera=true`; `startLoad()` preserves the tab document while reusing the normal async content-build path. Used by the four Civilization lab widgets/controllers for live regeneration without restart.
