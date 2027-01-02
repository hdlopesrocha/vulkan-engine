# Procedural historical agriculture and rural landscapes (phase 6)

Vulkan-free subsystem under `src/world/civilizations/` built on the historical
database (`src/world/history/`, Prompt 2/6 extension), the shared architectural
component/residential generator (Prompt 3), religious/garden generators
(Prompts 4-5) and the existing scene/ModelDocument/terrain/vegetation/water
infrastructure. It generates complete historical agricultural land-use systems
rather than random crop scatter: field/parcel geometry, crop selection,
irrigation, boundaries, access routes, farm buildings, livestock infrastructure
and seasonal state are generated coherently from the historical system record.
Output serializes to the existing `vulkan-model` v1 SDF operation schema and
stamps through `ModelDocument::stamp()`; no new renderer, tree/impostor system,
water renderer or animal renderer is added.

## Historical database extension

`Crop` now carries, in addition to id/name/category/origin/notBeforeYear/
availability/climate/soil/water/sowing-harvest months/rotationRole/
landscapeForms/evidence: `growthStages`, `plantingDensity`,
`rowSpacingMeters`, `plantSpacingMeters`, `rotationCompatibility` and
`cultivationTechniques`. The builtin asset grows to 37 crops (cereals, legumes,
vegetables, fibre, vine, olive/tree crops, fruit/agroforestry, medicinal/
aromatic plants and pasture/forage species: e.g. cabbage, turnip, onion,
garlic, chickpea, vetch, alfalfa, meadow-hay, lavender, rosemary, hemp added
alongside the existing wheat/barley/rye/oats/maize/rice/grapevine/olive/fruit/
cork-oak/holm-oak/sugar-cane/tea/citrus/flax/etc.), 23 agricultural practices
(adding ard/traditional ploughing, manual cultivation, sickle harvesting,
threshing/winnowing, haymaking, traditional grain storage and managed grazing;
existing two-/three-field rotation, Norfolk four-course, fallow, polyculture,
terracing, acequia/levada irrigation, dry farming, transhumance, montado,
orchard/vineyard management, manuring and mills remain), and 13 agricultural
systems (adding `portuguese-beira-mixed` and enriching regional crop/practice
lists and Mediterranean crop availability for grapevine, olive, fig, almond
and carob in Italy/Greece/Mediterranean). American crops retain 1492
introduction boundaries and are hard-rejected before availability windows
(e.g. maize in medieval England, potato before 1750 in Portugal).

## Systems, profiles and crop resolution

`AgriculturalLandscapeConfig` keeps system/tradition alias, region, period,
year, cultures, seed, terrain/slope, dimensions, requested crop palette,
preferred trees, field-layout override, parcel-size scale, crop density,
irrigation/livestock/buildings/boundaries flags, season/growth month and
detail level independent. `AgriculturalSystemCatalog::resolve()` maps
tradition aliases (douro, minho, beira, tras-os-montes, alentejo, algarve,
ribatejo, madeira, azores, open-field, roman-estate, portuguese-farm, huerta,
mediterranean-triad) and regions to the database's `AgriculturalSystem`, queries
`HistoricalDatabase::agriculturalSystemsFor()` for compatibility, and derives an
`AgriculturalProfile` with dimensions, default terrain/slope, crop palette,
practices, rotations, field layouts, irrigation methods, livestock species,
rural typology ids, architectural style/typology for the residential
farmhouse/estate and feature flags (terraced, vineyard/olive/orchard/cereal/
pasture dominant, montado, open-field/strip, irrigated, alluvial, smallholder,
volcanic, roman estate, huerta, eira/espigueiro/lagar/adega/pombal/mill/
levada/acequia/cork-oak).

`AgBuilder` filters crops through `HistoricalDatabase::cropsFor(ctx)` (region,
period, year, cultures), intersects with the system palette or explicit
`cropIds`, excludes hard-rejected/anachronistic crops, excludes high-water
crops when irrigation is disabled (with a provenance warning for requested
crops) and records unavailable requested crops as warnings. Crop growth stage
and seasonal state are derived deterministically from sowing/harvest months,
`Crop::growthStages`, season and growth month; fallow/pasture states are
explicit.

## Field and parcel generators

`FieldParcel` records id, crop, layout style, soil type, growth stage, seasonal
state, center/size, terrace level, rotation group, row/plant counts, fallow/
pasture/irrigated/terraced flags. Layout grammars adapt to slope, terrain,
system and buildings:

- **Terraced hillside** (Douro, Trás-os-Montes, Beira, Madeira): cut-and-fill
  terrace slabs with dry-stone/basalt retaining walls, terrace drops derived
  from slope, central stairs/lanes, terrace-row vineyards/olive/almond/cereal/
  orchard fields, side walls, terraced access lanes. Madeira uses four narrow
  `poios` terraces with stepped levadas.
- **Irregular smallholder** (Minho, Beira): jittered rectilinear `courelas`
  with stone walls/perimeter enclosure, maize/rye/wheat/legumes/vegetables,
  small orchard grid, boundary vines, small pasture, spring channels/water
  mill, espigueiro/eira/barn/storage.
- **Extensive estate/montado** (Alentejo): large dry cereal blocks, explicit
  fallow rotation block, dense olive grove, open cork-oak/holm-oak montado
  grid with wide spacing, sheep/pig pasture strips, whitewashed/stone estate
  walls, monte house + press/cellar/granary/pombal/mill/eira, cistern/well/
  channel.
- **Alluvial estate** (Ribatejo): rectangular alluvial fields with wheat/
  barley/vineyard/orchard/legume/rice (when available), levee/ditch/acequia
  grid, irrigation reservoir/water mill/well, quinta house + cellar/barn/
  stable/granary/eira, cattle/pig pasture, tree rows.
- **Mediterranean orchard/terraces** (Algarve): two terraces with stone walls,
  fig/almond/carob/citrus/olive orchard grids, small cereal plots, acequia
  network, well/waterwheel/nora and alberca tank, irrigated parcels, goats/
  sheep pasture, farmhouse/mill/storage/stable.
- **Volcanic pasture** (Azores): stone-walled paddocks with dairy cattle/sheep/
  poultry herds, small arable plots (maize/potato/tea/vine/citrus when
  historically available), basalt walls, cistern/spring well, windbreak trees,
  eira, casa acoriana farmhouse + mill/barn/stable.
- **Open-field** (medieval northern Europe): three rotation courses divided
  into long narrow strips (`open-field-strip`), fallow course, boundary
  markers/baulks instead of enclosing hedges, headland/furlong paths, common
  meadow/pasture, farmhouse (medieval style), barn, raised granary, water mill,
  windmill with sails and stable. No American crops.
- **Roman villa estate**: centuriated rectangular plots on two low terraces,
  wheat/barley/vineyard/olive/legume/fig/flax, low stone walls, villa rustica
  (Roman classical style), olive press, wine cellar, granary, stable, barn,
  eira, aqueduct/channel/cistern/well, oxen/sheep/goats/pigs/horses pasture.
- **Islamic huerta**: irrigated grid plots with wheat/barley/rice/fig/olive/
  almond/citrus/legumes/aromatics, whitewashed walls, acequia network,
  alberca/waterwheel/well, huerta farmhouse, granary/stable/barn, livestock.
- **Portuguese farm complex**: compact irregular small-plots mix (maize/rye/
  wheat/legumes/vegetables + orchard + pasture), stone walls, boundary vines,
  farmhouse + espigueiro + eira + barn + stable + granary + storage + well/
  channel, pigs/poultry/cattle.
- **Mediterranean triad fallback**: wheat/olive/vineyard/orchard blocks with
  dry-stone walls, cistern/well and sheep/goats pasture.

Fields are emitted as tilled/pasture/fallow SDF slabs (semantic roles
`FlowerBed`/`Lawn`/`AdobeEarth`) plus capped crop row strips for row crops;
planting instances (`AgriculturalPlanting`) record trees, vines, shrubs,
herbaceous crops and pasture sward for the existing tree/vegetation path
(no parallel impostor/mesh system). Tree/vine planting respects crop spacing
from the database, deterministic age/size variation, grove/grid/row/montado/
windbreak/boundary patterns and historical pruning/training context.

## Irrigation and water management

`IrrigationFeature` records wells, water tanks, reservoirs/cisterns, irrigation
channels, ditches, aqueducts, levadas, acequias, water wheels, water mills,
troughs and cisterns with position/size/terrace/gravity/powered/connected plot
ids. SDF geometry reuses the `Water` material role and stone channels/rims.
Layouts connect sources to plots through channels/acequias/levadas/aqueducts:
Douro/Trás-os-Montes spring channels; Minho/Ribatejo alluvial channels and
water wheels/mills; Algarve acequias/nora/alberca; Madeira levadas + tank;
Alentejo wells/cisterns; Roman aqueduct/cistern/channel; Islamic huerta
acequia grid + alberca + noria; livestock troughs in paddocks. Disabling
irrigation removes water features and irrigated flags; high-water crops are
excluded.

## Farm buildings and rural infrastructure

`AgriculturalBuilding` records farmhouse, estate house, villa rustica, barn,
stable, animal shelter, granary, espigueiro, shed, workshop, wine cellar,
olive press, mill, water mill, wind mill, drying floor/eira, storage, pombal
(dovecote) and palheiro with position/size, functional role, residential flag
and access-path connectivity. Main farmhouses/estate houses/villa rustica/
palheiros are generated by `ResidentialBuildingGenerator` (regional style and
typology from the profile: Portuguese vernacular, Portuguese baroque/roman
classical/medieval/islamic-iberian where appropriate) and merged/translated
into the combined plan; auxiliary buildings reuse `ArchitecturalComponents`
(including `addEspigueiro`, `addEira`, `addCistern`) with stone/whitewash
walls, thatched or tile roofs, door cuts, open-sided animal shelters, raised
granaries, wine vats, olive press basins, water-wheel/mill towers, windmill
sails, pombal nest holes and eira paving. A non-overlapping yard placement
scans the yard row/north row/margins, reserves building footprints and
connects buildings/fields through entrance, yard, headland, terrace and field
tracks.

`AgriculturalStructure` records stone walls, dry-stone terraces, retaining
walls, hedges, fences, ditches, paths, access tracks, field gates, troughs,
eira, espigueiro, boundary markers, windbreaks, storage mounds, tool sheds,
animal shelters, well heads and cistern lids.

## Livestock and pasture foundations

`LivestockHerd` records species (cattle/dairy cattle/oxen/sheep/goats/pigs/
horses/mules/donkeys/poultry), count, pasture area/center/size, enclosure type
(stone wall/open pasture/fence), shelter id, water source id and seasonal
note. Generator layouts place pasture parcels with stone walls or timber
fences, water troughs, shelter links to stables/barns and seasonal notes
(winter stabling, summer grazing/transhumance context). No separate animal
renderer is added; existing animal systems can consume the herd records.

## Seasonal representation

`AgriculturalLandscapeConfig::season` (spring/summer/autumn/winter plus
sowing/harvest/growing aliases) and optional `growthMonth` resolve to a
1–12 month. Each crop parcel/planting receives a growth stage from the crop's
database `growthStages` and a seasonal state (sowing/growth/flowering/fruiting/
maturation/harvest/dormant/fallow/pasture). Different seasons/months change
stages/states deterministically without a heavyweight simulation framework;
fallow parcels are explicitly represented.

## Validation

`AgricultureValidator` checks non-empty valid primitives/bounds; parcel
validity/ids/bounds/crop presence/stage/irrigation flags/cultivated area;
historical system compatibility; per-parcel crop existence and availability
for region/period/year/cultures (unknown/unavailable/anachronistic crops are
errors); high-water crop requiring disabled irrigation; planting validity/
bounds/availability; building validity/ids/bounds/access connectivity/farmhouse
and functional building presence; access path/track presence; open-field
rotation groups, fallow and strip parcels; terrace/retaining requirements for
terraced profiles and steep slopes; irrigation feature validity/ids/bounds/
connected plots/channel-or-distribution presence and levada/acequia specific
requirements; livestock validity/pasture/shelter/water references; montado oak
plantings, vineyard vines, olive groves/orchard trees; boundary warnings,
season/growth-month validity and provenance.

## Lab, determinism and integration

`AgricultureLabRecipe` (`sceneKind: "agriculture-lab"`) and
`AgricultureLabScene` mirror the garden/religious/residential labs:
`sceneConfiguration.agricultureLab` entries generate landscapes, translate
them side by side, merge with a lawn ground slab, serialize as one
`vulkan-model` document and stamp through `ModelDocument::stamp()` into the
opaque layer. `assets/scenes/agriculture-lab.vkscene` compares the nine
required configurations. `SceneDocumentScene` dispatches `agriculture-lab`.
All randomness uses SplitMix64 `ArchitecturalVariation` seeded by
`AgriculturalLandscapeConfig::seed`; identical inputs give identical
designs/content hashes. Detail level adjusts tile size/simplifier.

## Tests and limitations

`scripts/test_historical_agriculture.sh` / `tests/historical_agriculture_test.cpp`
(CPU only, 276 checks, 0 failures): nine required scenarios (Douro vineyard,
Minho mixed, Trás-os-Montes olive/cereal, Alentejo cereal/cork oak, Algarve
orchard, Ribatejo estate, medieval northern open-field, Roman Iberian estate,
traditional Portuguese farm), plus Beira terraces, Madeira levadas/sugar-cane
at 1600, Azores dairy pastures, Islamic huerta, Mediterranean triad,
crop-introduction filtering (maize/potato before/after introduction), seasonal
stage/state changes, determinism/seed variation, JSON/.vkmodel round-trips,
building/irrigation/boundary/livestock overrides, detail levels, deliberately
invalid crops/irrigation/paths and lab recipe/asset parsing.

Limitations: crops/foliage/livestock are represented as placement/SDF records
for existing vegetation/animal systems rather than bespoke meshes; buildings
and mills are simplified SDF masses; hydrology is static geometry without
fluid simulation; exact historic yields/rotations are not simulated; the
interactive ImGui Agriculture Lab widgets and GPU captures require the shared
build/GPU window and are recorded separately.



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

## Interactive Historical Agriculture Lab and runtime closure

`AgricultureLabWidget` exposes period/region/agricultural tradition/terrain,
crop multi-selection (empty = historical profile palette), field layout,
parcel-size scale, crop density, dimensions/slope, irrigation/orchard/vineyard/
livestock-pasture toggles, preferred orchard trees, season, detail level,
farm/residential-buildings and boundary flags and seed, with comparison
entries and live regeneration. `AgriculturalLandscapeConfig` now serializes
additive `orchardEnabled`/`vineyardEnabled` toggles (default true, preserving
existing output); `preferredTrees` prioritises orchard tree selection and the
toggles suppress orchard/vineyard crops/rows. Maximum captures and per-scenario
verdicts are in `docs/civilization_labs_runtime_validation_closure.tex`.

## Building-program registry status (TASK A1)

`GardenGenerator`/`AgricultureGenerator` remain landscape generators. In the shared building-program typology registry `garden` is intentionally Unsupported (not a building programme), `quince`/`quinta` dispatches the complete agricultural-landscape programme as Partial, and individual farm buildings (`barn`, `stable`, `granary`, `espigueiro`, `pombal`, `dovecote`, `lagar`, `adega`, `eira`, `mill`) are Partial non-dispatchable landscape components with explicit diagnostics; no fake standalone farm-building programme is registered. See `docs/specs/historical-building-program-contract.md`.
