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
| `worldgen/` (`WorldGenerationCoordinator.hpp`, `WorldGenerationConfig.hpp`, `WorldGenesisConfig.hpp`, `WorldGenerationDependencyGraph.hpp`, `WorldGenerationData.hpp`, `WorldGenerationManifest.hpp`, `WorldGenerationCache.hpp`, `WorldChunkSampler.hpp`, etc.) | Optional Phase 11 integrated world-generation orchestration: A--I stage DAG, world identity/config/manifest, independent stage seeds, selective/regional regeneration, cancellation/progress/cache, chunk sampling and Open World integration; see [`worldgen/API.md`](worldgen/API.md). |
| `environment/` (`SurfaceFormationConfig.hpp`, `SurfaceFormationField.hpp`, `SurfaceSubstrate.hpp`, `SurfaceFormationSample.hpp`) | Phase 11 Stage F surface formation consuming environment/hydrology/erosion/climate fields into bounded substrate/material/soil/exposure outputs; see [`environment/API.md`](environment/API.md). |
| `ecosystem/` (`EcosystemConfig.hpp`, `EcosystemField.hpp`, `EcosystemPreset.hpp`, `EcosystemSpeciesCatalog.hpp`, `EcosystemSpeciesProfile.hpp`, `EcosystemSample.hpp`, `EcosystemSpeciesSample.hpp`, enum headers) | Optional Phase 10 CPU ecosystem / emergent-biome field: nine presets, 12-profile species catalogue, continuous niches, competition, succession, disturbance/recovery, forest structure/floor, bounded one-way root/soil feedback, continuous biome weights and O(1) placement/seasonal/debug queries; see [`ecosystem/API.md`](ecosystem/API.md). |
| `scenes/Scene.hpp` | Abstract scene document, layers, environment and generic builder contract. |

| `geotime/` (`GeologicalTimeMachine.hpp`, `GeologicalState.hpp`, `GeologicalTimelineConfig.hpp`, `GeologicalEvent.hpp`, `GeologicalPreset.hpp`, `GeologicalEvolvedTerrainSurface.hpp`, `GeologicalCrossSection.hpp`, `GeologicalDebugMap.hpp`, etc.) | Optional Phase 12 deep-time geological evolution: timeline/time/events/dependencies/spatial influence, 8 presets, `GeologicalState` strata/folds/faults/erosion/glacial/coastal/volcanic/history, existing erosion resistance/sample and environment exposure providers, conservative evolved surface/regional rebuild, 18 debug channels and cross-section; see [`geotime/API.md`](geotime/API.md). |
| `environment/GeologicalExposureProvider.hpp` | Optional read-only provider consumed by `EnvironmentalField` for actual exposed strata/soil overrides (null preserves analytic legacy classification). |
| `erosion/ErosionResistanceProvider.hpp`, `erosion/ErosionSampleProvider.hpp` | Optional resistance/rate and erosion-sample provider interfaces implemented by `ErosionField` and `GeologicalState`. |
