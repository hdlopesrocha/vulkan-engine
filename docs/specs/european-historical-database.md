# European historical database (`.vkhistory` v1)

Vulkan-free historical knowledge base under `src/world/history/`, introduced
by the European Civilizations and Procedural Architecture programme. It owns
periods, regions, cultures/civilizations, architectural styles, materials,
construction techniques, building typologies, garden traditions/plants,
crops, agricultural practices/systems, historical examples and sources. It
is intentionally independent of rendering, SDF scenes and procedural
generators: generators resolve historical facts and compatibility through
this module, while the module contains no geometry code.

## Document format

Format identifier `vulkan-history`, version `1`, builtin asset
`assets/history/european_civilizations.vkhistory`. Record arrays: `regions`,
`periods`, `cultures`, `styles`, `materials`, `techniques`, `typologies`,
`gardenTraditions`, `gardenPlants`, `crops`, `agriculturalPractices`,
`agriculturalSystems`, `examples`, `sources`. Every dated/placed assertion
uses applicability (or crop availability) entries with `regionId`,
`dateRange` and `evidence`; crops additionally carry `notBeforeYear` for
historical introduction boundaries (e.g. 1492 for American crops such as maize, potato, tomato and tobacco).

## Compatibility model

`HistoricalDatabase::...For(context)` returns a sorted
`HistoricalCompatibility` list for every candidate with `score`,
`hardRejected`, `reason`, `evidence`, `confidence` and `provenance`. Regions
match themselves and ancestors/descendants (`europe` matches every European
region; `mediterranean` covers Iberia/Italy/Greece). A record is hard
rejected when it has no applicability entry for the requested region, when
the requested year is outside its availability window, or when a crop is
earlier than its `notBeforeYear`. Soft scoring weights evidence confidence,
evidence strength, exact vs.\ ancestor region specificity, period match and
requested culture/style/typology links. Unspecified query fields act as
wildcards.

## Validation

`HistoricalDatabase::validate()` checks per-collection unique IDs, valid
record/evidence/confidence values, valid date ranges, region hierarchy cycles,
dangling references (regions, periods, styles, materials, techniques,
typologies, cultures, crops, practices, systems, examples, sources), crop
availability entries starting before `notBeforeYear`, and unsupported format
versions. The test also mutates records to verify contradictory data is
rejected.

## Builtin dataset

Initial data focuses on Portugal and Iberia alongside representative European
regions (France, British Isles/England, Italy/Sicily, German/Central Europe,
Low Countries, Scandinavia, Balkans, Eastern Europe, Byzantine world,
Mediterranean). Portuguese regions are Minho, Trás-os-Montes, Douro, Beira,
Estremadura, Ribatejo, Alentejo, Algarve, Madeira and Azores. Data includes
Roman Lusitania, Visigothic/Suebi, Al-Andalus, Portuguese Romanesque, Gothic,
Manueline, Mannerism, Baroque/Rococo, Pombaline, Neoclassicism/Romanticism,
Modernism/Contemporary, vernacular architecture, religious typologies,
gardens (monastic, Islamic/Mudéjar, Renaissance, Baroque, landscape,
romantic) and regional agricultural systems/crops. Prompt 5 added garden
material roles/plants usage (the database already held 22 garden plants and
15 traditions), and Prompt 6 extended the agricultural dataset to 37 crops
(cereals, legumes, vegetables, fibre, vineyards, olive/tree crops, fruit,
agroforestry, medicinal/aromatic plants and pasture/forage species), 23
practices (including ard/traditional ploughing, manual cultivation, sickle
harvesting, threshing/winnowing, haymaking, traditional grain storage and
managed grazing) and 13 agricultural systems (adding the Beira mixed system
and expanding regional crop/practice lists). Crop records carry introduction
boundaries, availability windows, climate/soil/water needs, sowing/harvest
months, growth stages, expected planting density, row/plant spacing, rotation
role/compatibility and historical cultivation techniques.

## Integration

HistoricalDatabase is a tier-2 `src/world/` module with no Vulkan linkage. It
is reusable by architecture, religious, garden and agriculture generators,
future lab widgets and validators. The shared building-program contract
(`docs/specs/historical-building-program-contract.md`) reads all 72
`BuildingTypology` records from this database into `BuildingTypologyRegistry`
without duplicating the historical data; capability states and generator
adapters live in `src/world/civilizations/`. The builtin path resolver checks
`assets/history/...`, `../assets/history/...`, `bin/assets/history/...` and
`../../assets/history/...` so CPU tests and staged runtime runs share the
file. Serialization uses `geojson::Value` and `DocumentJson` helpers with a
deterministic content hash.

## Tests

`scripts/test_history_database.sh` builds `tests/history_database_test.cpp`
with g++ (CPU only) and runs schema/round-trip, validation, region hierarchy,
weighted compatibility, crop introduction dates and seven required
validation scenarios: medieval Portuguese rural settlement, Portuguese
Manueline religious building, Roman Iberian settlement, Islamic-influenced
Iberian garden, northern European medieval village, Renaissance European
garden and regional agricultural landscapes.

## Tests

`scripts/test_history_database.sh` / `tests/history_database_test.cpp` (CPU
only, 150 checks) cover schema/round-trip, validation, hierarchy, weighted
compatibility, crop introduction boundaries, extended crop/practice/system
records (growth stages, planting density/spacing, rotation compatibility,
cultivation techniques, Beira system) and the Prompt 2 validation scenarios.

## Limits

The initial dataset is a representative foundation, not an exhaustive
catalogue of every European culture, building or crop. Dates are approximate
and evidence-tagged; detailed provenance/citations are intentionally limited
to the initial source list and should be expanded before treating entries as
primary research. Generators, typology-specific dimensional rules and
settlement-scale reasoning are implemented in later phases.
