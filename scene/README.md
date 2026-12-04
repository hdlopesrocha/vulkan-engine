# `scene/`

Scene documents and the application-side scene lifecycle. `SceneManager` owns
the open tabs, their cameras and CPU worlds, runs loaders on a background
thread and mirrors the active tab into the live `World*`/`Camera*` references.
All GPU work goes through the `SceneHost` interface, so this folder contains no
Vulkan calls.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `SceneManager.hpp/.cpp` | Tab list, deferred switch/close/new/load requests, background content build, content state/error and the main-thread `poll()`; also defines `LoadContext` and the `SceneHost` hooks. |
| `SceneTab.hpp/.cpp` | One scene document: owned `World`, persisted `Camera`, type id, selected `TestShape`, tree parameters, source path, ready flag and the loader kept alive for persistent listeners. |
| `SceneType.hpp/.cpp` | Built-in type ids (`empty`, `main`, `open-world`, `lisbon`, `test`, `music`, `pattern-test`, `blend-test`, `displacement-test`), `LoadOptions`, factory/presentation metadata and `SceneTypeRegistry::builtins()`. |
| `SceneMaterialController.hpp/.cpp` | Owns the nine secondary-SDF pattern material slots: authored catalogue defaults vs MusicScene axis/displacement setup, plus per-frame music modulation from `MusicAudioFrame`. |
| `SceneDebugOverlayController.hpp/.cpp` | Keeps SDF-cube and mesh bounding-box debug overlays in sync with their settings; toggling on performs the one-shot chunk collection. |
| `SceneWindowLayout.hpp` | Header-only binary split-tree layout for tiled scene panes: open/close/focus/maximize, flattened pane rectangles and draggable splitter handles. |

## Notes

- `SceneHost` is implemented by `MyApp`: it quiesces GPU state before a build,
  snapshots layer handlers and material slots, and finalizes or switches tabs on
  the main thread. `SceneManager` itself stays CPU-only and testable.
- `SceneTab` keeps its `SceneLoaderCallback` alive so a loader-owned event
  listener (for example the Main scene's infinite terrain) outlives the content
  build.
- `SceneManager::stopPools()` is terminal because thread pools cannot restart;
  it is only for shutdown or the device-lost path.
- The tiled workspace and its per-pane rendering are described in
  [docs/scene-windows.md](../docs/scene-windows.md).
