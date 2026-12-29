# `src/world/erosion/`

Vulkan-free deterministic CPU landscape evolution (Phase 6) and optional
Phase 12 resistance/sample provider hooks. `ErosionField` simulates hydraulic,
thermal, weathering, sediment transport/deposition and river incision over
existing terrain/environment/hydrology; `ErodedTerrainSurface` wraps evolved
heights in one conservative `TerrainColumnGrid` HeightFunction/SDF.
`ErosionConfig` is serialized as `terrainConfiguration.erosion`.

Phase 12 adds `ErosionResistanceProvider` (optional third constructor argument
to `ErosionField`, bounded resistance/erosion-rate multipliers; null preserves
legacy behavior) and `ErosionSampleProvider` (read-only sample interface
implemented by `ErosionField` and `GeologicalState`). No hydraulic solver is
duplicated by geological time; timeline erosion events build a temporary
existing environment/hydrology over evolved terrain and invoke `ErosionField`.

See `docs/specs/landscape-evolution-erosion.md`,
`docs/specs/geological-time-machine.md` and
`docs/reports/landscape_evolution_erosion.tex` /
`docs/reports/geological_time_machine.tex`.

## Files

| File | Public type / role |
|---|---|
| `ErosionConfig.hpp/.cpp` | Scene-local config, sanitize and JSON codec. |
| `ErosionSample.hpp` | Erosion/deposition/process/resistance/exposure sample POD. |
| `ErosionResistanceProvider.hpp` | Virtual `geologicalResistanceMultiplier(x,z)` / `erosionRateScale(x,z)` provider interface. |
| `ErosionSampleProvider.hpp` | Virtual `sampleErosion(x,z,ErosionSample&)` interface. |
| `ErosionField.hpp/.cpp` | Deterministic CPU solver, sampling, volume/accounting diagnostics, memory accounting; implements `ErosionSampleProvider`. |
| `ErodedTerrainSurface.hpp/.cpp` | Conservative HeightFunction/SDF wrapper baking evolved heights. |
