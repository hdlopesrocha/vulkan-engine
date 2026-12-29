# `src/world/civilizations/` API

One public type per header; Vulkan-free (except `ArchitectureLabScene`, which
only uses the generic SceneContentBuilder/ModelDocument/Document APIs).

- `ArchitecturalMaterialRole`: `StoneWall`, `Whitewash`, `Plaster`,
  `AdobeEarth`, `RoofTile`, `RoofSlate`, `Thatch`, `Timber`, `TimberFloor`,
  `Paving`, `StoneTrim`, `Glass`, `Metal`, `Azulejo`, `DarkStone`,
  `ModernConcrete`; `architecturalMaterialRoleName/FromName`,
  `architecturalMaterialBase(role)`, `architecturalMaterialHsv(role, h,s,v)`,
  `architecturalMaterialRoleForHistorical(id, whitewashed, volcanic)`.
- `ArchitecturalPrimitive`: `ShapeKind { Box, RoundedBox, Cylinder, Prism,
  Pyramid, Torus, Capsule }`, `Operation { Add, Cut }`, material, center,
  size, cornerRadius, rotationDeg, tileSize, simplifier, group, label;
  `boundsMin()`, `boundsMax()`, `valid()`, `materialName()`,
  `toModelOperation(materialKey)`, JSON codec.
- `ArchitecturalPlan`: typology/style/region/period ids, title, seed,
  primitives, rooms, openings, materialIds, provenance, warnings;
  `boundsMin()`, `boundsMax()`, `floorArea()`, `primitiveCount()`,
  `contentHash()`, `toJson()/fromJson()`, `serialize()`,
  `toModelDocumentJson()`, `serializeModelDocument()`.
- `ResidentialRoom`: `Function { Living, Kitchen, Bedroom, Hall, Stable,
  Storage, Cellar, Workshop, Shop, Chapel, Courtyard, Byre, Attic, Bath,
  Service }`, id/name/bounds/floor/openToSky; `area()`, `valid()`, JSON.
- `ResidentialOpening`: `Kind { Door, Window, Archway, Shutter, ShopFront }`,
  `WallSide { North, South, East, West, Interior }`, center, width, height,
  wallThickness, shutters, lattice, arched, interiorAlongX, sillHeight; JSON.
- `ArchitecturalValidationIssue` / `ArchitecturalValidationReport`:
  issue severity/code/message/subject, `valid()`, `errorCount()`,
  `warningCount()`, `addError/Warning/Info()`, `append()`, JSON.
- `ArchitecturalComponents`: static `addBox/addPrism/addPyramid/addCylinder`,
  `openingCutSize`, `cutOpening`, `addOpeningDetails`, `addRoof`,
  `addChimney`, `addExternalStoneStair`, `addBalcony`, `addVeranda`,
  `addHearth`, `addInteriorStair`, `addColumnRow`, `addEspigueiro`,
  `addOutbuildingWing`, `addEira`, `addCistern`, `addAzulejoBench`,
  `addFountainBasin`, `addHalfTimbering`.
- `ArchitecturalStyleProfile`: `RoofForm { Gable, Hip, CrossGable,
  FlatTerrace, SteepThatch, GableWithWing }`, `ChimneyForm { None,
  SimpleStone, Alentejo, Algarve, Madeira }`, `ShutterForm { None, Wooden,
  Lattice }`, `PlanForm { LinearSingleStorey, TwoStoreyNorthern, Courtyard,
  RomanDomus, AlentejoWing, AlgarveTerrace, MadeiraAframe, HalfTimberedHall,
  RenaissanceSymmetric }`, `StairForm { None, Interior, ExternalStone }`,
  material roles, feature flags and dimension/proportion ranges.
- `ArchitecturalStyleCatalog`: `resolve(db, styleId, regionId, typologyId,
  periodId)`, `regionalVariants()`, `supportedStyles()`.
- `ResidentialBuildingConfig`: typology/style/period/region/culture/year/seed,
  floors/width/depth/wallThickness/roofPitch/roofType overrides, detailLevel,
  includeInterior/includeOutbuilding/allowSpeculative; JSON codec.
- `ResidentialBuilding`: config, profile, plan, validation, resolved
  style/period/region/year and evidence level; `valid()`.
- `ResidentialBuildingGenerator`: `generate(db, config, error)`,
  `resolveYear(db, config, style)`.
- `ArchitecturalValidator`: `validate(db, config, profile, plan, year)`.
- `ArchitecturalVariation`: deterministic SplitMix64 streams
  (`nextU64`, `unit`, `range`, `rangeInt`, `chance`, static `mix`).
- `ArchitectureLabRecipe`: `kSceneKind = "architecture-lab"`, entries,
  spacingMeters, includeGround; JSON codec.
- `ArchitectureLabScene`: `SceneContentBuilder::loadScene(...)`, `error()`,
  `combinedPlan()`; reads `sceneConfiguration.architectureLab`, generates
  buildings, combines with ground slab, exports `.vkmodel` and stamps via
  `ModelDocument::stamp`.

## Test

`scripts/test_residential_architecture.sh` compiles/runs
`tests/residential_architecture_test.cpp` (96 checks, 0 failures).
`ArchitectureLabScene.cpp` is excluded from the CPU test binary because it
links the scene/ModelDocument stack; it is syntax-checked with g++ and wired
into `SceneDocumentScene` for the normal build.

## Religious architecture

- `ReligiousTradition`: `Catholic`, `Orthodox`, `Protestant`, `Islamic`,
  `Jewish`, `Other`; `religiousTraditionName/FromName`.
- `ReligiousBuildingConfig`: typologyId, styleId, periodId, regionId,
  cultureIds, tradition, year, seed, towers, naveBays, aisles, transept,
  choir, dome, monastery, cloister, crypt, width, length, naveHeight,
  decorationDensity, detailLevel, includeInterior; JSON codec.
- `ReligiousArchitectureProfile`: planKind (Chapel, RomanesqueParish,
  GothicCathedral, ManuelineChurch, BaroqueChurch, OrthodoxCrossInSquare,
  MudejarChurch, ItalianRenaissanceChurch, MonasteryComplex,
  MosqueHypostyle, SynagogueHall), vaultKind (TimberRoof, Barrel, Groin,
  RibVault, StarVault, DomeOnPendentiive [sic], PendentiveDome, Artesonado),
  towerKind, apseKind, material roles and feature flags.
- `ReligiousStyleCatalog`: `resolve(db, config)`, `supportedConfigurations()`.
- `ReligiousComponents`: `addPortal`, `addRoseWindow`, `addStainedWindow`,
  `addButtress`, `addFlyingButtress`, `addTower`, `addBellGable`, `addDome`,
  `addVaultRibs`, `addAltar`, `addChoirStalls`, `addPulpit`, `addPews`,
  `addCloister`, `addMonasticRange`.
- `ReligiousBuilding`: config, profile, plan, validation, resolved ids/year,
  evidence; `valid()`.
- `ReligiousBuildingGenerator`: `generate(db, config, error)`,
  `resolveYear(db, config, style)`.
- `ReligiousArchitectureValidator`: `validate(db, config, profile, plan,
  year)`.
- `ReligiousLabRecipe` (`kSceneKind = "religious-architecture-lab"`) and
  `ReligiousLabScene` (`SceneContentBuilder`, `error()`, `combinedPlan()`).

## Test

`scripts/test_religious_architecture.sh` builds/runs
`tests/religious_architecture_test.cpp` (CPU only, 118 checks): all nine
required scenarios plus chapel, mosque, synagogue smoke tests, determinism,
seed variation and `.vkmodel` export.
