# Procedural historical gardens and landscapes (phase 5)

Vulkan-free subsystem under `src/world/civilizations/` that turns the
historical database's garden traditions, plants and material/technique records
into designed outdoor environments. It builds on the Prompt 3/4 shared
`ArchitecturalPrimitive`/`ArchitecturalPlan`/`ArchitecturalComponents` kit and
exports the same `vulkan-model` v1 operation schema; no separate renderer,
vegetation impostor system or water renderer is introduced.

## Typologies and traditions

`GardenConfig` keeps typology, tradition, related architectural style, period,
region, culture, year and seed independent. `GardenStyleCatalog` resolves the
tradition (optionally overridden by `traditionId`) through
`HistoricalDatabase::gardenTraditionsFor()` and derives a
`GardenLayoutProfile` from its geometry, enclosure, axes, symmetry, terrain
adaptation, water relationship, element types and planting systems. Supported
typologies: `roman-peristyle`, `greek-courtyard`, `medieval-cloister`,
`islamic-courtyard`, `mudejar-courtyard`, `portuguese-renaissance`,
`portuguese-baroque`, `portuguese-estate`, `italian-renaissance`,
`french-formal`, `english-landscape`, `romantic-picturesque`,
`victorian-public`, `botanical`, `mediterranean-terraced` and
`kitchen-garden`.

The database tradition ids are Greek courtyard, Roman peristyle, medieval
monastic, Islamic Iberian courtyard, Mudéjar courtyard, Portuguese
Renaissance, Portuguese Baroque, Italian Renaissance, French formal, English
landscape, Portuguese romantic, Victorian public park, botanical, Mediterranean
terraced and kitchen garden. Estate gardens after 1820 switch to the Portuguese
romantic/picturesque profile. Unknown traditions fall back to a geometric
layout with provenance warnings instead of crashing.

## Layout grammars

`GardenGenerator` dispatches to distinct spatial grammars (not one universal
layout with different plants):

- **Courtyard** (`roman-peristyle`, `greek-courtyard`, `islamic-courtyard`,
  `mudejar-courtyard`): enclosed rectangular walled court, axial cross paths,
  perimeter arcades/peristyle columns, central fountain/reflecting pool;
  Roman/Greek variants add pergolas and orchard/grove rows, Islamic/Mudéjar
  variants add cross rills, myrtle/clipped hedges, azulejo fountain walls and
  benches, potted citrus and shade trees.
- **Cloister** (`medieval-cloister`): walled precinct with paved ambulatory
  around a square garth, four arcaded walks, cross paths, central well/
  fountain, four raised herb quadrants, espalier fruit along the north wall,
  vine pergola, fishpond, walled kitchen garden beds, orchard grid, compost
  heap and tool shed.
- **Formal / axial terraced** (`portuguese-renaissance`, `portuguese-baroque`,
  `portuguese-estate`, `italian-renaissance`, `french-formal`): boundary
  walls/hedges, entrance gate, main axis and cross paths, parterres with box
  hedges and flower beds, terrace levels with retaining walls/balustrades/
  stairs for Portuguese and Italian profiles, allées and bosquets, orchards/
  citrus rows, loggias/pavilions/orangeries, urns/pots, statues and azulejo
  walls/benches on Portuguese profiles.
  - French formal: lawn terrasses, symmetrical parterres, bosquet
    compartments, theatre of greenery, grand canal, canal/terrace cascades,
    orangerie, statues/urns.
  - Italian Renaissance: paved terraces, chain fountains/cascades, grotto
    basin, balustraded stairs, loggia, obelisk, pots and pavilion.
  - Portuguese Renaissance/Baroque/estate: whitewashed retaining walls,
    stone canals/water stairs, azulejo fountains, walls and benches, loggia,
    casa de chá pavilion, orange pots, clipped hedges, kitchen plot, tool shed
    and orchard rows.
- **Organic landscape** (`english-landscape`, `romantic-picturesque`):
  meadow lawn, serpentine circuit path with deterministic wobble, irregular
  lake/pond with stream/bridge, ha-ha (English) or whitewashed wall (romantic),
  classical temple or folly/grotto/ruin, clumps and belts of trees, shrubbery,
  walled kitchen garden; romantic phase adds azulejo benches/walls and
  camellia groves where the plant is available.
- **Public/botanical** (`victorian-public`, `botanical`): walled promenades,
  central fountain, boating lake/aquatic pond, glasshouse/conservatory;
  Victorian bandstand and carpet bedding; botanical systematic quadrant beds
  with plant labels and arboretum rows.
- **Mediterranean terraced**: contour terraces with dry-stone retaining walls,
  central stairs, terrace olive/fig/almond rows, lavender/rosemary herb
  borders, cistern/reservoir, irrigation channel, well, pergola and bench.
- **Kitchen garden**: walled cross-path grid of raised vegetable beds, espalier
  fruit rows, small orchard, well, tool shed, compost heap and herb/flower
  borders.

Terrain slope raises `terraced`, increases terrace count, and enforces
retaining structures and stairs. Dimensions default from typology ranges with
deterministic seed variation and can be overridden.

## Water architecture

`GardenWaterFeature` records type, position, size, terrace level, centrality,
ornament and label while the SDF plan emits matching basins, pools, canals/
rills/cascades/channels, cisterns, wells and irrigation channels using the
shared `Water` material role and `ArchitecturalComponents::addFountainBasin`.
Types: fountain, basin, reflecting pool, rill, channel, canal, pond, cascade,
water stairs, irrigation channel, well, reservoir and aqueduct. Water is
suppressed when `waterEnabled` is false; validator checks that
tradition-required focal/central water exists when water is enabled.

## Planting systems

Plantings are selected through `HistoricalDatabase::gardenPlantsFor(ctx)`
(region, period, year, cultures) and merged with the tradition's allowed plant
list and optional preferred tree/shrub/flower ids. Hard-rejected plants are
never emitted; preferred plants unavailable in the context are recorded as
profile/plan warnings. Plants are grouped into trees, shrubs, hedges, flowers,
herbs, vines and (where relevant) lawn/bed layers with controlled density,
spacing, clipping/potting flags and deterministic radius/height variation.
Vietnamese-style random scatter is avoided: `treeRow`, `treeGrid`, `hedgeRow`,
`parterre`, terraced row, espalier, bosquet, arboretum and clump patterns
compose the vegetation. Existing vegetation/impostor rendering consumes the
serialized plan; no parallel renderer exists.

## Portuguese configurations

- **Monastic gardens** (Minho/Beira): cloister garth with herb quadrants,
  espalier fruit, vine pergola, fishpond, kitchen beds, orchard, compost and
  tool shed.
- **Renaissance/Baroque estates** (Estremadura, Madeira, Alentejo; references
  Queluz, Mafra, Fronteira, Regaleira/Bussaco states): terraced formal parterres,
  stone canals and water stairs, azulejo fountains/walls/benches, clipped box
  hedges, orange trees in pots, loggia, tea pavilion, kitchen garden and
  orchard. Regaleira/Bussaco/Bussaco-inspired romantic features (follies,
  grottoes, camellia groves, azulejo benches) appear after the 1820 romantic
  transition where plants are historically available.
- **Madeira historic estates**: terraced estate profile with whitewashed
  retaining walls, azulejo features, cistern/irrigation context reflected via
  water features and Mediterranean terraced garden flavor.

## Validation

`GardenValidator` checks non-empty valid primitives and finite bounds;
planting/structure/water ids, uniqueness, validity and bounds; required paths;
typology-appropriate enclosure; planting layer minima (cloister herbs, kitchen
herbs, landscape grove trees, formal/botanical flowers); required central water
when enabled; terraced slope requirements and retaining structures; parterre
and cloister arcade warnings; historical tradition compatibility for
region/year; and every emitted plant's availability for the resolved
region/period/year/cultures (unknown or hard-rejected plants are errors);
provenance presence.

## Lab, determinism and integration

`GardenLabRecipe` (`sceneKind: "garden-lab"`) and `GardenLabScene` mirror the
residential/religious labs: `sceneConfiguration.gardenLab` entries are
generated, translated side by side, merged with a lawn ground slab, serialized
as one `vulkan-model` document and stamped through `ModelDocument::stamp()`
into the opaque layer. `assets/scenes/garden-lab.vkscene` compares the nine
validation configurations. `SceneDocumentScene` dispatches `garden-lab`.
`GardenDesign::contentHash()` and all variation use a deterministic
SplitMix64-backed `ArchitecturalVariation` seeded by `GardenConfig::seed`;
identical inputs yield identical plans. Materials reuse the existing
procedural-only material roles; detail level adjusts tile size/simplifier.

## Tests and limitations

`scripts/test_historical_gardens.sh` / `tests/historical_gardens_test.cpp`
(CPU only, 162 checks, 0 failures): Roman peristyle, medieval cloister,
Islamic courtyard, Portuguese Renaissance, Portuguese Baroque, French formal,
English landscape, Mediterranean terraced and historic Portuguese estate
scenarios, plus kitchen garden, Victorian park, botanical garden, camellia
availability before/after 1820, determinism/seed variation, JSON/.vkmodel
round-trips, dry/detail overrides, invalid-plant validation and lab recipe
parsing.

Limitations: fountains/sculptures/roofs and foliage are abstracted to SDF
primitives; exact historical planting plans and garden yields are not
simulated; water is static SDF geometry without a new fluid/animation system;
plant geometry is emitted as records/plan operations consumed by the existing
vegetation path rather than a bespoke tree mesh generator; interactive ImGui
lab widgets and Maximum-mode GPU captures require the shared build/GPU window
and are recorded separately.



## Build/GPU status

CPU tests pass (gardens 162 checks, agriculture 276 checks; 0 failures) and
`make -j8 debug` builds warning-free under the shared build/GPU lock. The old
RC=139 flat split-shading smoke failure recorded in `logs/civilization-validation/`
is superseded by the current shader baseline (`OctreeRaymarchShadeFlat.frag.spv`
1,591,668 B, SHA-256 `1773ae3f...`), which compiles and renders cleanly in
Maximum mode with the documented RADV flat compatibility environment
(`VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0`); the full audit,
per-scenario captures, device-loss and geometry-resolution corrections and
widget controls are documented in
`docs/civilization_labs_runtime_validation_closure.tex`. The closure pass also
fixed missing `.vkmodel` impostor metadata and SDF minimum-cell/ground-slab
resolution aliasing in the lab scene builders.

## Interactive Historical Gardens Lab and runtime closure

`GardenLabWidget` exposes period/region/typology/architectural influence/style,
layout style, dimensions, slope, water enable/density, planting density,
preferred tree/shrub/flower selections, season, detail level, architecture
inclusion and seed, plus comparison entries and live regeneration through
`CivilizationLabController` and `SceneManager::requestReplaceDocument()`.
Maximum captures and closure evidence are in
`docs/civilization_labs_runtime_validation_closure.tex`; the earlier queued
capture note is superseded by the real captures produced by
`scripts/capture_civilization_labs.py`.

## Building-program registry status (TASK A1)

`GardenGenerator`/`AgricultureGenerator` remain landscape generators. In the shared building-program typology registry `garden` is intentionally Unsupported (not a building programme), `quinta` dispatches the complete agricultural-landscape programme as Partial, and individual farm buildings (`barn`, `stable`, `granary`, `espigueiro`, `pombal`, `dovecote`, `lagar`, `adega`, `eira`, `mill`) are Partial non-dispatchable landscape components with explicit diagnostics; no fake standalone farm-building programme is registered. See `docs/specs/historical-building-program-contract.md`.
