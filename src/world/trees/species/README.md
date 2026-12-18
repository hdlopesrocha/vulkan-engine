# `src/world/trees/species/`

Immutable, data-driven tree species profiles, age stages, registry and
parameter applicators for the procedural tree framework. Profiles describe
initial procedural archetypes, not botanically exact simulations; they are
copied into per-instance `TreeParameters` snapshots so instance overrides never
mutate shared presets.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
| --- | --- |
| `TreeSpeciesId.hpp` | Species enum (Cork Oak, Holm Oak, Pedunculate Oak, Maritime Pine, Stone Pine, Cypress, Willow, Birch, Poplar, Olive plus Generic Broadleaf/Conifer/Shrub) and display/Latin names. |
| `TreeAgeStage.hpp` | Sapling, Young, Mature, Old, Ancient enum and names. |
| `TreeAgeProfile.hpp/.cpp` | Per-stage scalar morphology multipliers and linear interpolation. |
| `TrunkProfile.hpp`, `CrownProfile.hpp`, `BranchingProfile.hpp`, `ThicknessProfile.hpp`, `VariationProfile.hpp` | Focused configuration value types for trunk, crown, branch topology, taper/radius and deterministic individual variation. |
| `TreeSpeciesProfile.hpp` | Aggregate profile: identity, trunk/crown/branching/growth/thickness/foliage/variation blocks and an array of five age profiles. |
| `TreeSpeciesRegistry.hpp/.cpp` | Process-lifetime immutable profile registry returning profiles by id and as a span. |
| `TreeSpeciesPresets.hpp/.cpp` | Applies profiles and age profiles into `TreeParameters` snapshots, supports deterministic seed variation and continuous age interpolation. |

## Profiles and age

Every profile supplies trunk dimensions/curvature/asymmetry, crown shape and
dimensions/asymmetry/envelope variation, branching frequency/angle/curvature/
order limits, a growth strategy and weights, taper/radius settings, a complete
`FoliageParameters` block (architecture, distribution, palette, seasonal/wind
controls) and five `TreeAgeProfile` entries that modify actual generation
parameters rather than uniformly scaling a finished mesh.

`treeSpeciesParameters(id, stage, seed)` applies the selected age stage and
deterministic per-instance variation. `treeSpeciesParameters(id, age, seed)`
interpolates adjacent age profiles. Existing paper/Cork `TreePreset` values
remain available unchanged; the Cork age presets carry Cork Oak species/age
metadata for migration.

## Integration

`TreeGenerator` consumes the resulting `TreeParameters` without species-specific
branches. `BiomeTreeCache`/`BuildSettings` can select a species and age per
family layer through `useSpeciesProfiles`, `familySpecies` and `familyAges`,
while the default nine-layer forest keeps its legacy tuned catalogue.
