# `src/app/scenes/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `SceneManager.hpp` | `SceneManager` (including `setActiveOpenWorldTerrain()`; per-tab Open World settings copied into `LoadOptions` for `kOpenWorldType`), `PendingLoad`, `PendingTab` |
| `SceneMaterialController.hpp` | `SceneMaterialController` |
| `SceneTab.hpp` | `SceneLoaderCallback`, `SceneTab` (including per-tab `openWorldTerrain()`/`setOpenWorldTerrain()`) |
| `SceneTypeRegistry.hpp` | `SceneTypeRegistry` |
