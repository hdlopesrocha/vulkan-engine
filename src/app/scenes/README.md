# `src/app/scenes/`

Application-side scene lifecycle: manager, tabs, type registry and material controller.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `SceneManager.cpp` | cpp source |
| `SceneManager.hpp` | Owns the dynamic scene documents and their cameras, the deferred tab/content |
| `SceneMaterialController.cpp` | Catalogue scenes use the live animated 3D cell field for slot 3, |
| `SceneMaterialController.hpp` | Owns the application-global secondary-SDF pattern material range. MusicScene |
| `SceneTab.cpp` | cpp source |
| `SceneTab.hpp` | One independently owned scene document: its CPU octrees/chunk state, its |
| `SceneTypeRegistry.cpp` | cpp source |
| `SceneTypeRegistry.hpp` | Registry of procedural scene factories and presentation metadata. New scenes |
