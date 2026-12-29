# `src/world/environment/`

Vulkan-free environmental domain layer (Phases 1, 2, 10 and 11). It owns the
scene-local CPU `EnvironmentalField` (terrain-derived geometry, geological and
soil classification, rock/soil/moisture properties, optional geological
formation metadata, hydrology/climate attachment and selective property masks),
plus the Phase 11 Stage F `SurfaceFormationField` that combines existing
environment/hydrology/erosion/climate fields into substrate/material/soil/
exposure outputs.

**API reference:** [API.md](API.md)  
**Related specs:** [`docs/specs/environmental-field.md`](../../../docs/specs/environmental-field.md),
[`docs/specs/geological-terrain-formation.md`](../../../docs/specs/geological-terrain-formation.md),
[`docs/specs/integrated-world-generation.md`](../../../docs/specs/integrated-world-generation.md)

## Files

| File | Role |
|---|---|
| `EnvironmentalField.hpp/.cpp` | Shared scene-local CPU field: sampled terrain geometry, geological/soil classes, rock/soil/moisture, formation sample, optional climate/hydrology channels, selective masks, mutex-protected exact-point cache with region invalidation. |
| `EnvironmentFieldConfig.hpp/.cpp` | Field/formation configuration + JSON codec (`terrainConfiguration.environmentField`). |
| `EnvironmentFieldSample.hpp`, `EnvironmentProperty.hpp` | Sample POD and 32-bit selective property mask (all bits occupied; Phase 11 adds no bit). |
| `GeologicalClass.hpp/.cpp`, `SoilClass.hpp/.cpp` | Semantic geological/soil classes and stable material-key interface. |
| `GeologicalFormation.hpp/.cpp`, `GeologicalFormationConfig.hpp/.cpp`, `GeologicalFormationClass.hpp/.cpp`, `GeologicalFormationSample.hpp` | Deterministic Phase 2 four-band geological formation/refinement metadata and configuration. |
| `SurfaceSubstrate.hpp` | Phase 11 semantic substrate enum (bedrock/gravel/sand/alluvium/loam/organic). |
| `SurfaceFormationConfig.hpp/.cpp` | Stage F controls, sanitize and `terrainConfiguration.surfaceFormation` JSON codec; presentation tint excluded from generation stage hashes. |
| `SurfaceFormationSample.hpp` | Stage F world-space soil/material/exposure sample POD. |
| `SurfaceFormationField.hpp/.cpp` | Deterministic CPU Stage F grid consuming environment/hydrology/erosion/climate; O(1) bilinear sampling, substrate coverage, summaries, regional `rebuildRegion()`, memory accounting. No GPU resources and no replacement material renderer. |

Phase 11 does not modify the existing `EnvironmentalField` contract; it adds
Stage F outputs beside it and lets `EcosystemField` optionally consume a
`SurfaceFormationField` for bounded soil/moisture feedback.

## Phase 12 exposure provider

`GeologicalExposureProvider`/`GeologicalExposureSample` let a geological
history override exposed class/hardness/exposure/soil class/depth/layer id in
`EnvironmentalField` (null preserves Phase 1/2/10 behavior). `SurfaceFormationField`
adds an optional `const ErosionSampleProvider*` so actual aggregate erosion/
deposition fields from `GeologicalState` can feed Stage F. See
`src/world/geotime/README.md` and `docs/specs/geological-time-machine.md`.


## Phase 13 hydrological landscape provider

`HydrologicalLandscapeProvider.hpp` / `HydrologicalLandscapeSample.hpp`
expose dynamic river/flood/alluvial/grain/groundwater/wetland/provenance data
from `HydrologyEvolutionField` to existing `EnvironmentalField` and
`SurfaceFormationField` without adding new `EnvironmentProperty` bits. Both
accept an optional provider (default null preserves exact prior behavior) and
override/augment geological/soil/moisture/wetland/flood/alluvial/material
outputs from actual dynamic samples.
