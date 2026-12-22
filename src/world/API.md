# `src/world/` API

See each submodule's `API.md` and the owning headers:

| Header / submodule | Contract |
|---|---|
| `lighting/LightCollection.hpp` | Scene-owned light list, add/remove/duplicate, presets and serialization. |
| `weather/WeatherSystem.hpp` | Per-scene weather state, time-of-day/season blending and serialization. |
| `trees/TreeGenerator.hpp`, `trees/TreeParameters.hpp` | Species-driven tree generation and parameter snapshots. |
| `trees/TreeImpostor.hpp` | Impostor atlas baking and biome forest scatter. |
| `plants/PlantGenerator.hpp` | Desert plant model generation. |
| `layers/Layer.hpp` | Scene layer identity, renderer kind, gates and octree ownership. |
| `terrain/` (`OpenWorldSurface.hpp`, `FibonacciTerrainSurface.hpp`, `FibonacciCurveNetwork.hpp`, `FibonacciTerrainParameters.hpp`, `TerrainColumnGrid.hpp`, `OpenWorldTerrainAlgorithm.hpp`) | Open World Classic fBM and Fibonacci Curves height/SDF surfaces, parameters, spatial curve network and shared conservative column grid; see [`terrain/API.md`](terrain/API.md). |
| `scenes/Scene.hpp` | Abstract scene document, layers, environment and generic builder contract. |
