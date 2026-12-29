# `src/world/history/` API

One public type per header, all Vulkan-free. Include the owning header directly.

- `EvidenceLevel`: `Documented`, `Archaeological`, `Comparative`, `Plausible`,
  `Speculative`, `Unspecified`; `evidenceLevelName(level)`,
  `evidenceLevelFromName(name)`.
- `HistoricalDateRange`: inclusive signed years (`fromYear`, `toYear`,
  `openEnded`, approximate flags); `valid()`, `contains(year)`,
  `overlaps(other)`, `toJson()`, `fromJson(value)`.
- `HistoricalEvidence`: `level`, `confidence` (0..1), `note`, `sourceRefs`;
  `valid()`, JSON codec.
- `RegionDateApplicability`: `regionId`, `dateRange`, optional `periodId`,
  `evidence`; `valid()`, JSON codec.
- `GeographicRegion`: `id`, `name`, `kind`, `parentId`, `description`,
  optional center coordinates; JSON codec.
- `HistoricalPeriod`: `id`, `name`, `description`, `dateRange`, `regionIds`,
  `predecessorIds`, `successorIds`, `transitionNote`, `evidence`.
- `HistoricalCulture`: `id`, `name`, `kind`, `description`, `regionIds`,
  `periodIds`, `styleIds`, `agriculturalSystemIds`, `gardenTraditionIds`,
  `cropIds`, `influencedByIds`, `influencesIds`, `notes`, `evidence`.
- `StyleCharacteristics`: structural/material/technique/roof/wall/opening/
  vault/order/decorative/layout string lists and named `proportionRanges`.
- `HistoricalStyle`: `id`, `name`, `description`, `periodIds`, `regionIds`,
  `parentStyleIds`, `influenceStyleIds`, `typologyIds`, `exampleIds`,
  `applicability`, `characteristics`, `evidence`.
- `HistoricalMaterial`: `id`, `name`, `category`, `description`,
  `appearanceHints`, `availability`, `evidence`.
- `ConstructionTechnique`: `id`, `name`, `category`, `description`,
  `materialIds`, `availability`, `evidence`.
- `BuildingTypology`: `id`, `name`, `category`, `description`, `parentId`,
  `compatibleStyleIds`, `typicalSpaces`, `planTraits`, `structuralTraits`,
  `availability`, `exampleIds`, `evidence`.
- `GardenTradition`: `id`, `name`, `description`, `periodIds`, `regionIds`,
  `cultureIds`, `geometry`, `enclosure`, `axes`, `symmetry`,
  `terrainAdaptation`, `waterRelationship`, `elementTypes`,
  `plantingSystems`, `plantIds`, `availability`, `exampleIds`, `evidence`.
- `GardenPlant`: `id`, `name`, `category`, `description`, `uses`,
  `plantingSystems`, `availability`, `evidence`.
- `CropAvailability`: `regionId`, `dateRange`, `note`, `evidence`,
  `confidence`, `hardConstraint`; `contains(region, year)`.
- `Crop`: `id`, `name`, `scientificName`, `category`, `description`,
  `originRegionIds`, `notBeforeYear`, `notBeforeNote`, `availability`,
  `climateSuitability`, `soilNotes`, `waterNeeds`, `sowMonths`,
  `harvestMonths`, `growthStages`, `plantingDensity`, `rowSpacingMeters`,
  `plantSpacingMeters`, `rotationRole`, `rotationCompatibility`,
  `cultivationTechniques`, `landscapeForms`, `evidence`.
- `AgriculturalPractice`: `id`, `name`, `category`, `description`,
  `availability`, `evidence`.
- `AgriculturalSystem`: `id`, `name`, `description`, `regionIds`,
  `periodIds`, `cultureIds`, `cropIds`, `practiceIds`, `rotationPatterns`,
  `fieldLayouts`, `irrigationMethods`, `livestock`, `ruralTypologyIds`,
  `applicability`, `exampleIds`, `evidence`.
- `HistoricalExample`: `id`, `name`, `locationName`, `regionId`, `dateRange`,
  `styleIds`, `typologyId`, `gardenTraditionId`, `agriculturalSystemId`,
  `cultureIds`, `significance`, `heritageStatus`, `sourceRefs`, `evidence`.
- `HistoricalSource`: `id`, `title`, `author`, `year`, `type`, `url`, `notes`.
- `HistoricalQueryContext`: `regionId`, `periodId`, `year` (sentinel
  `-1000000` unspecified), `cultureIds`, `styleId`, `typologyId`,
  `category`, `month`.
- `HistoricalCompatibility`: `id`, `score`, `hardRejected`, `reason`,
  `evidence`, `confidence`, `provenance`, `toJson()`.
- `HistoricalDatabase`:
  - collections: `regions`, `periods`, `cultures`, `styles`, `materials`,
    `techniques`, `typologies`, `gardenTraditions`, `gardenPlants`, `crops`,
    `agriculturalPractices`, `agriculturalSystems`, `examples`, `sources`;
  - `findRegion/findPeriod/...` lookup pointers;
  - `regionAncestors(id)`, `regionMatches(recordRegionId, queryRegionId)`,
    `regionListMatches(...)`;
  - `validate(error, warnings)`, `fromJson(value, error)`, `toJson()`,
    `serialize()`, `loadFromFile(path, error)`, `saveToFile(path, error)`,
    `resolveBuiltinPath()`, `loadBuiltin(out, error)`, `contentHash()`;
  - weighted queries: `stylesFor`, `culturesFor`, `influencesFor(cultureId,
    ctx)`, `materialsFor`, `techniquesFor`, `typologiesFor`,
    `gardenTraditionsFor`, `gardenPlantsFor`, `cropsFor`,
    `agriculturalSystemsFor`, `practicesFor`, `examplesFor`,
    `transitionsAt(regionId, year)`;
  - predicates: `cropAvailableIn(cropId, regionId, year)`,
    `stylePresentIn(styleId, regionId, year)`,
    `materialAvailableIn(materialId, regionId, year)`.

## Builtin data asset

`assets/history/european_civilizations.vkhistory` (format `vulkan-history`,
version 1). Regions include Portugal's Minho, Trás-os-Montes, Douro, Beira,
Estremadura, Ribatejo, Alentejo, Algarve, Madeira and Azores plus Iberian and
European macro/regions. It carries 29 periods, 34 styles, 72 typologies, 37
crops, 22 garden plants, 15 garden traditions, 23 agricultural practices,
13 agricultural systems, 23 materials, 21 techniques and documented examples.

## Test

`scripts/test_history_database.sh` compiles and runs
`tests/history_database_test.cpp` (CPU only; 150 checks) and writes
`logs/history/history_database_test.log`.
