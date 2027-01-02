# `src/world/history/`

Vulkan-independent historical and cultural knowledge base for the European
Civilizations and Procedural Architecture system. The folder owns only
historical knowledge, compatibility resolution and validation; it contains no
rendering, SDF, scene or procedural-geometry code.

**API reference:** [API.md](API.md)  
**Specification:** [docs/specs/european-historical-database.md](../../../docs/specs/european-historical-database.md)  
**Design report:** [docs/european_historical_database.tex](../../../docs/european_historical_database.tex)

## Contents

- Record types (one public type per header): `HistoricalDateRange`,
  `EvidenceLevel`, `HistoricalEvidence`, `RegionDateApplicability`,
  `GeographicRegion`, `HistoricalPeriod`, `HistoricalCulture`,
  `StyleCharacteristics`, `HistoricalStyle`, `HistoricalMaterial`,
  `ConstructionTechnique`, `BuildingTypology`, `GardenTradition`,
  `GardenPlant`, `CropAvailability`, `Crop`, `AgriculturalPractice`,
  `AgriculturalSystem`, `HistoricalExample`, `HistoricalSource`,
  `HistoricalQueryContext`, `HistoricalCompatibility`.
- `HistoricalDatabase`: validated record collections, lookups, region
  hierarchy matching, JSON serialization (`vulkan-history` v1), builtin
  loading, content hash and weighted compatibility queries for styles,
  cultures, influences, materials, techniques, typologies, gardens, plants,
  crops, agricultural practices/systems, examples and transitions.
- `detail/HistoryJson.hpp`: internal `geojson::Value` helpers (not public API).
- Data asset: `assets/history/european_civilizations.vkhistory` with a
  representative European, Portuguese and Iberian dataset used by the
  architecture/garden/agriculture generators.

## Notes

- Queries return `HistoricalCompatibility` entries for every candidate with
  `hardRejected`, score, reason, evidence and confidence. Callers filter on
  `!hardRejected` for generation and can inspect rejected entries for UI
  explanations and provenance.
- The 72 `BuildingTypology` records are consumed directly by
  `BuildingTypologyRegistry` (`src/world/civilizations/BuildingTypologyRegistry.hpp`)
  for explicit per-typology capability reporting; the registry reads identity,
  compatible style IDs and availability from this database and does not
  duplicate historical data (see
  `docs/specs/historical-building-program-contract.md`).
- Historical accuracy is data-driven: crop introduction boundaries
  (`notBeforeYear`), regional/date availability windows and evidence levels
  live in the database document, not in generator conditionals. Crop records
  also carry growth stages, planting density/spacing, rotation compatibility
  and cultivation techniques; the asset holds 37 crops, 23 practices and 13
  agricultural systems (including Beira mixed farming).
