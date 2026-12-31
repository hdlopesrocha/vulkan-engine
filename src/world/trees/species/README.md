# `src/world/trees/species/`

Immutable data-driven botanical tree species profiles, age stages, registered
parameters and deterministic per-specimen variation for the procedural tree
framework. Profiles are authoring archetypes with explicit botanical
architecture (not runtime growth simulations): trunk/bark, crown, branching,
roots, foliage morphology, seasonal colors, flowers/fruits, age progression and
variation ranges are copied into per-instance `TreeParameters` snapshots so
editor edits never mutate shared registry data.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
| --- | --- |
| `TreeSpeciesId.hpp` | 30-entry enum preserving historical values 0..12 (Cork Oak, Holm Oak, English/Pedunculate Oak, Maritime Pine, Stone Pine, Cypress, White Willow, Silver Birch, Black Poplar, Olive + generic broadleaf/conifer/shrub) plus 11 European species (Strawberry Tree, Portuguese Oak, Chestnut, Carob, Almond, Fig, Eucalyptus, European Beech, European Ash, European Sycamore, European Linden) and 6 Madeira/tropical species (Banana, Canary Laurel, Madeira Mahogany, Madeira Til, Madeira Heather, Madeira Juniper); compatibility aliases `EnglishOak`, `WhiteWillow`, `SilverBirch`, `BlackPoplar`; names, Latin binomials and slugs. |
| `TreeAgeStage.hpp` | Sapling, Young, Mature, Old, Ancient enum and names. |
| `TreeAgeProfile.hpp/.cpp` | Per-stage scalar morphology multipliers plus botanical progression fields (trunk flare, bark rugosity, root exposure/spread/depth, dead/broken branches, hollow/cavity, crown irregularity, feature scale, branch twist, foliage age shift); linear interpolation. |
| `BotanicalProfile.hpp` | Descriptive family/genus/habit, evergreen, mature height range, lifespan, autumn color, edible fruit, pollination and notes. |
| `BarkType.hpp` / `BarkProfile.hpp` | Bark archetype enum (smooth, fissured, cork, peeling, scaly plates, twisted, fibrous) and parameters (colors, roughness, fissure depth/frequency, plate scale, cork thickness, peeling, twist, knot tendency, existing procedural material base). |
| `RootArchitecture.hpp` / `RootMode.hpp` / `RootProfile.hpp` | Root architecture enum (taproot, heart, lateral, surface, buttress, fibrous), visibility mode enum (underground only, visible only, both) and root parameters (depth, spread, density, primary count, secondary/fine density, surface exposure, buttress flare/height, radius scale, twist, downward bias). |
| `BotanicalFeatureProfile.hpp` | Flower/fruit phenology profile (types, colors, sizes, densities, cluster radius, height fraction, max features, seasons, maturity stage, persistence, dioecy). |
| `TrunkProfile.hpp`, `CrownProfile.hpp`, `BranchingProfile.hpp`, `ThicknessProfile.hpp`, `VariationProfile.hpp` | Focused configuration value types: trunk shape/flare/twist/buttress/damage, crown envelope, branch topology/angles/taper, thickness/taper functions and individual variation strengths (incl. root/bark/damage/feature variation). |
| `TreeSpeciesProfile.hpp` | Aggregate profile: identity, botanical, trunk, bark, crown, branching, growth, thickness, roots, foliage, features, variation blocks and five age profiles. |
| `TreeSpeciesRegistry.hpp/.cpp` | Process-lifetime immutable registry with 27 botanical species + 3 generic archetypes (30 profiles), all distinct architectural signatures and species-specific features. |
| `TreeSpeciesPresets.hpp/.cpp` | Applies profiles/ages/seed/season/intensity into `TreeParameters` snapshots; `treeSpeciesParameters`, `treeSpecimenParameters`, `applyTreeSpeciesProfile`, `applyTreeSpeciesAge`, `applyTreeSpeciesVariation`; assigns deterministic `BotanicalMaterialCatalog::defaultBinding(profile.id)` and applies bark profile morphology once through `BotanicalBarkMaterial::applyMorphologyToTreeParameters()`; legacy `treePresetParameters()` stays empty-binding and sanitization stays via `TreeParametersValidator`. |

## Profiles, ages and variation

Every botanical profile defines species-specific trunk architecture (e.g.
gnarled olive with flare/twist/hollows, slender birch peeling bark, banana
clustered pseudostems, cork buttressed oak), root architecture, branching
angles/curvature/order/taper/splitting, crown envelope/density/irregularity,
foliage morphology/shape/leaf dimensions/orientation/distribution/tone palette,
bark type/parameters, evergreen/deciduous habit and autumn colors,
flowers/fruits (oak catkins/acorns, chestnut husks, pine cones, eucalyptus
flowers/capsules, strawberry-tree berries, olive fruit, carob pods, almond
blossom/nuts, fig syconia, beech nuts, ash/sycamore samaras, linden flowers,
laurel/heather/juniper features, banana fruit) and variation ranges.

The five age profiles change actual generation inputs and feature flags:
saplings are thin/juvenile with hidden feature stages and minimal roots/bark;
mature specimens add crown width, mature bark, full root systems and
reproductive structures; old/ancient profiles add buttress flare, twisted
bark, exposed roots, dead/broken limbs, hollows/cavities, irregular crowns and
reduced/sparser ancient foliage or resprouting. Age changes are never a
uniform post-generation mesh scale.

`treeSpecimenParameters(id, stage, seed, season, variationIntensity)` creates a
deterministic specimen snapshot: identical inputs are bit-identical; different
seeds vary trunk curvature/thickness, crown dimensions/asymmetry, branch
angles/curvature, foliage density/size, bark details, root spread/depth and
damage fractions within clamped biological ranges. `season` is part of the
snapshot and drives seasonal foliage/features. `TreeParametersValidator`
rejects non-finite or implausible parameters; snapshots are sanitized on apply.

## Integration

`TreeGenerator` consumes the resulting `TreeParameters` without
species-specific branches. `BiomeTreeCache`/`BuildSettings` can select a
species and age per family layer through `useSpeciesProfiles`,
`familySpecies` and `familyAges`; the default nine-layer forest now uses the
botanical Cork Oak / Eucalyptus / Maritime Pine profiles at forest-LOD budgets
while keeping their stable asset identities. `TreeValidationCatalog` exposes
all 30 profiles x five stages and seven cameras for validation scenes/tools.
