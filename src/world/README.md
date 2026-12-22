# `src/world/`

Vulkan-free world/domain layer (tier 2). Depends only on `src/core` and
`src/geometry`; renderers, UI and app code may depend on it, never the reverse.

**API reference:** [API.md](API.md)

## Submodules

| Folder | Role |
|---|---|
| [`lighting/`](lighting/README.md) | Directional/point lights and `LightCollection`. |
| [`weather/`](weather/README.md) | `WeatherSystem`, seasons/time-of-day, sky/cloud/atmosphere/water/wind/snow settings. |
| [`vegetation/`](vegetation/README.md) | Material vegetation rules, forest configuration/distribution, grass placement and clump helpers. |
| [`trees/`](trees/README.md) | Procedural tree framework (attractor/growth/geometry/foliage/species), tree-biome catalogues, layer foliage assets and impostor placement/baking. |
| [`plants/`](plants/README.md) | Fibonacci desert plant families, generators and caches. |
| [`landmarks/`](landmarks/README.md) | Building/infrastructure/statue SDF models and OSM forest/water area readers. |
| [`characters/`](characters/README.md) | Character instances, deterministic walking gait and native Human Walk Animation Studio project builder. |
| [`layers/`](layers/README.md) | Scene `Layer` container, renderer type and impostor/foliage layer descriptors. |
| [`terrain/`](terrain/README.md) | Open World terrain generators and shared heightfield/SDF helpers: Classic fBM `OpenWorldSurface`, independent `FibonacciTerrainSurface`/`FibonacciCurveNetwork`, parameters, and `TerrainColumnGrid`. |
| [`scenes/`](scenes/README.md) | Scene documents (`Scene`, `LocalScene`, `RemoteScene`), generic document builders/components, `.vkmodel` landmark documents, forest builders/caches, test catalogue and offline Blender export. |

`SceneManager`, `SceneTab`, `SceneTypeRegistry` and `SceneMaterialController`
live in `src/app/scenes/`; `SceneMaterialTable` lives in
`src/geometry/materials/`; `World` and `SceneDebugOverlayController` live in
`src/render/scene/`; remote chunk wire records live in `scenes/remote/protocol/`.
