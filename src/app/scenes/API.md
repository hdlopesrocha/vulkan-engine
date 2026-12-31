# `src/app/scenes/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `SceneManager.hpp` | `SceneManager` (including `setActiveOpenWorldTerrain()`, `requestReplaceDocument(std::shared_ptr<const SceneDocument>)` for live same-type recipe rebuilds with `keepCamera`, per-tab Open World settings copied into `LoadOptions` for `kOpenWorldType`; `.vkscene` document/legacy `.scene` file loading), `PendingLoad`, `PendingTab` |
| `SceneMaterialController.hpp` | `SceneMaterialController` |
| `SceneTab.hpp` | `SceneContentBuilder`, `SceneTab` (including per-tab `openWorldTerrain()`/`setOpenWorldTerrain()` and the tab `.vkscene` `document()`/`setDocument()`/`previousDocument()`) |
| `SceneTypeRegistry.hpp` | `SceneTypeRegistry` (`builtins()` loads `assets/scenes/*.vkscene` through `SceneDocumentLibrary`; `SceneType` carries the document) |
