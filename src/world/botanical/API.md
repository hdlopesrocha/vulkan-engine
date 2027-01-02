# `src/world/botanical/` API

## Layer identity

- `enum class BotanicalLayerType : std::uint8_t` — `Roots = 0`,
  `StructuralSystem`, `BarkSurface`, `Foliage`, `Reproductive`,
  `SecondaryVegetation`, `Count`.
- `kBotanicalLayerTypeCount`, `kBotanicalAllLayersMask`.
- `botanicalLayerBit(layer)`, `botanicalLayerValid(layer)`.
- `botanicalLayerTypeName(layer)`, `botanicalLayerStableKey(layer)`,
  `botanicalLayerTypeFromKey(key, out)`.

## Changes and invalidation

- `enum class BotanicalChange : std::uint8_t` — `Geometry`, `Material`,
  `ConfigurationVersion`, `Seed`, `EnableState`, `Season`, `Maturity`,
  `Environment`, `Damage`, `Species`.
- `struct BotanicalInvalidation { std::uint32_t geometryMask; std::uint32_t materialMask; bool empty() const; bool invalidatesGeometry(layer) const; bool invalidatesMaterial(layer) const; }`.
- `botanicalLayerDependencyMask(layer)` — forward dependencies.
- `botanicalLayerDependentMask(layer)` — reverse dependencies.
- `botanicalLayerInvalidation(changed, change)` — invalidation matrix.
  - `Material` changes return geometryMask `0` and only the changed layer's
    material bit.
  - `Season` changes return geometryMask `0`, material bits for foliage and
    reproductive layers.
  - `Maturity` changes invalidate geometry + material of reproductive only.
  - `Environment` changes invalidate roots, structural system and their
    dependents.
  - Geometry/version/seed/enable/damage changes invalidate the changed layer,
    its dependents and material on the same mask.
  - `Species` changes invalidate every layer.

## Seeds

`class BotanicalSeed`:
- `static std::uint64_t mix(value, stream)`
- `static std::uint64_t hashText(text)`
- `static std::uint64_t fromIdentity(speciesId, instanceId, salt = 0)`
- `static std::uint64_t forLayer(plantSeed, layer)`
- `static int toTreeSeed(seed)`
- `static std::uint32_t toUint32(seed)`

## Layer configuration

`struct BotanicalLayerConfig`:
`type`, `enabled`, `seed` (uint64), `version`, `dependencies`, `parameters`
(map<string,double>), `materialProfile`, `materialIndex`, `materialTint`,
`materialParameters` (map<string,double>).
- `operator==`, `sameGeometry(other)`, `sameMaterial(other)`, `validate(error)`.
- `toJson()`, `fromJson(node, error)`.
- `botanicalDefaultLayerConfig(type)`.

## Species definition and catalog

`struct BotanicalSpeciesDefinition`:
`id`, `scientificName`, `commonNames`, `legacySpecies`, `growthStages`,
`layers`, `version`; constants `kFormatVersion = 1`,
`kFormatIdentifier = "vulkan-botanical-species"`.
- `const tree::TreeSpeciesProfile& profile() const`
- `supportsLayer(type)`, `layer(type)` (const/mutable)
- `validate(error)`, `toJson()`, `fromJson(node, error)`, `serialize()`,
  `deserialize(json, error)`.

`class BotanicalSpeciesCatalog`:
- `static std::span<const BotanicalSpeciesDefinition> species()`
- `static const BotanicalSpeciesDefinition* findById(id)`
- `findByScientificName(name)`, `findByLegacySpecies(tree::TreeSpeciesId)`
- `static bool validateAll(error)`
- built-ins: `quercus-suber`, `quercus-ilex`, `olea-europaea`,
  `pinus-pinaster`, `pinus-pinea`, `arbutus-unedo`, `erica-arborea`.

## Individual plant and runtime

`struct BotanicalPlant`: `id`, `speciesId`, `seed`, `growthStage`,
`variation` (`tree::VariationProfile`), `variationIntensity`, `layers`,
`version`; constants `kFormatVersion = 1`,
`kFormatIdentifier = "vulkan-botanical-plant"`.
- `static BotanicalPlant create(species, instanceId, seed = 0)`
- `supportsLayer`, `layer`, `layerSeed`, `setSeed`, `validate(species, error)`,
  `toJson`, `fromJson(node, species = nullptr, error)`, `serialize`,
  `deserialize(json, species = nullptr, error)`.

`struct BotanicalLayerRuntime`: `geometryRevision`, `materialRevision`,
`appliedLayerVersion`, `geometryDirty`, `materialDirty`.

`class BotanicalPlantRuntime`:
- `reset(plant, species)`, `initialized()`
- `applyLayerConfig(plant, updated) -> BotanicalInvalidation`
- `notifyChange(source, change) -> BotanicalInvalidation`
- `applyPlantSeed(plant, seed) -> BotanicalInvalidation`
- `applyGrowthStage(plant, stage) -> BotanicalInvalidation`
- `markGeometryGenerated(layer)`, `markMaterialGenerated(layer)`
- `geometryDirty`, `materialDirty`, `geometryRevision`, `materialRevision`,
  `appliedLayerVersion`, `layerRuntime`, `anyGeometryDirty`,
  `anyMaterialDirty`.

## Bark and wood (Task 13)

- `enum class BotanicalBarkModel` — `Generic`, `CorkOak`, `HolmOak`, `Olive`,
  `MaritimePine`, `StonePine`, `StrawberryTree`, `Count`; `botanicalBarkModelName`,
  `botanicalBarkModelKey`, `botanicalBarkModelFromKey`.
- `struct BotanicalBarkQuery` — `age01`, `diameterMeters`, `moisture`,
  `sunExposure`, `damage`, `corkRemoved`, `moss`, `lichen`, `seed`.
- `struct BotanicalBarkSample` — `height`, `fissure`, `exposedWood`, `cork`,
  `moss`, `lichen`, `albedo`, `roughness`, `ao`, `moisture`.
- `struct BotanicalBarkProfile` — species/model/material base, palettes,
  roughness, fissure depth/density, plate scale/irregularity, ridge
  verticality, cork thickness/removal, peel amount, twist, knot tendency,
  lenticels, detail scale, moisture darkening, moss/lichen affinity, age
  threshold; `validate`, `sample(query, uv)`, `toJson`, `fromJson`.
- `struct BotanicalWoodProfile` — palettes, ring spacing/contrast, grain
  strength/scale, knot/scar/pore density, roughness, decay, moisture
  darkening; `validate`, `sample(query, local, cutSurface = false)`, `toJson`,
  `fromJson`.
- `struct BotanicalWoodSample` — `height`, `ring`, `grain`, `knot`, `scar`,
  `decay`, `albedo`, `roughness`, `ao`.
- `class BotanicalBarkCatalog` — `profiles()`, `find(id)`, `profileFor(id)`,
  `wood(id)`, `woodFor(id)`, `validateAll(error)`.
- `class BotanicalBarkMaterial` —
  `applyToSettings(profile, settings)`;
  `applyAppearanceToTreeParameters(bark, wood, parameters)` (appearance-only:
  legacy bark base/colours/roughness/fissure/cork/peel/plate/type, never
  geometry); `applyMorphologyToTreeParameters(const BotanicalBarkProfile&, TreeParameters&)`
  (max twist/knot geometry contribution) and
  `applyMorphologyToTreeParameters(const tree::BarkProfile&, TreeParameters&)`
  (species profile twist max, authoritative trunk knot preserved);
  `applyToTreeParameters(bark, wood, parameters)` (appearance-only compatibility
  wrapper).

## Leaf morphology and distribution (Task 14)

- `enum class BotanicalLeafShape` — `Elliptic`, `Lanceolate`, `Ovate`,
  `Cordate`, `Lobed`, `Serrated`, `Needle`, `Scale`, `Triangular`, `Palmate`,
  `Count`; name/key/fromKey helpers.
- `enum class BotanicalLeafMargin` — `Entire`, `Serrate`, `Dentate`,
  `Undulate`, `Ciliate`, `Rolled`, `Count`; helpers.
- `enum class BotanicalPhyllotaxis` — `Alternate`, `Opposite`, `Whorled`,
  `Fascicle`, `ScaleImbricate`, `Count`; helpers.
- `struct BotanicalLeafProfile` — identity/legacy species, shape/margin/
  phyllotaxis, dimensions/outline/margin/vein/petiole/curvature/thickness/
  surface fields, cluster/bundle fields, colours and seasonal windows;
  `halfWidthAt(t)`, `marginOffsetAt(t)`, `colorAt(progress, season, drying)`,
  `validate`, `applyToFoliage`, `applyToTreeParameters`, `toJson`, `fromJson`.
- `class BotanicalLeafCatalog` — `profiles()`, `find(id)`,
  `findByLegacySpecies(id)`, `profileFor(id)`, `profileForLegacy(id)`,
  `validateAll`.
- `struct BotanicalLeafPlacement` — stable `id`, `clusterIndex`, position,
  orthonormal leaf axes, scale, phase, droop, sun exposure.
- `class BotanicalLeafDistribution` —
  `sampleClusters(profile, clusters, seed, maxLeaves = 0, lod = 0)`.
- GLSL: `shaders/includes/botanical/BotanicalLeaf.glsl`
  (`botanicalLeafWidth`, `botanicalLeafMargin`, `botanicalLeafSdf`,
  `botanicalLeafVeinColor`, `botanicalLeafSurfaceColor`).

## Branch architecture (Task 15)

- `enum class BotanicalBranchModel` — `Generic`, `CorkOakBroadIrregular`,
  `HolmOakDenseCompact`, `OliveTwistedIndividual`, `StonePineUmbrella`,
  `MaritimePineWhorledApical`, `SilverBirchDroopingFine`,
  `WhiteWillowWeeping`, `SweetChestnutStrongBroad`, `Count`.
- `enum class BotanicalBranchLevel` — `Trunk`, `Primary`, `Secondary`,
  `Tertiary`, `Fine`, `Count`; `botanicalBranchLevelName/Key/FromKey`.
- `enum class BotanicalBranchLod` — `Close`, `Medium`, `Far`, `Count`.
- `struct BotanicalBranchLevelParameters` — `length`, `radiusRatio`, `taper`,
  `curvature`, `angleDeg`, `angleVariationDeg`, `azimuthJitterDeg`, `droop`,
  `attachmentMin`, `attachmentMax`, `upwardBias`, `children`, `emergenceAge`.
- `struct BotanicalBranchProfile` — identity/legacy/model, trunk/crown dims,
  apicalDominance, axillaryBranching, whorled, whorlSize, whorlSpacing,
  plagiotropic, acrotony, basitony, suppression, lightResponse,
  waterResponse, droopResponse, twist, knots, maxTotalNodes,
  stageOverallScale[5], levels[5]; `validate`, `applyToTreeParameters`,
  `toJson`, `fromJson`.
- `class BotanicalBranchCatalog` — `profiles()`, `find(id)`, `profileFor(id)`,
  `validateAll`.
- `struct BotanicalBranchNode` — stable `id`, `parentId`, `level`, start/end/
  bend, baseRadius/tipRadius, length, attachment, health, foliageCapacity,
  dead/broken/foliageAttachment flags.
- `struct BotanicalBranchEnvironment` — lightExposure, windExposure,
  competition, slope, availableSpace, waterAvailability, damage, pruning.
- `class BotanicalBranchHierarchy` — `nodes`,
  `static generate(profile, seed, ageStage, environment = {})`,
  `toSegments()`, `foliageAttachmentNodeIds()`, `prunedForLod(lod)`,
  `validate(error)`.

## Root systems (Task 16)

- `enum class BotanicalRootModel` — `Generic`,
  `CorkOakExtensiveLateral`, `HolmOakDualDepth`, `OliveIrregularExposed`,
  `StonePineLateralDeeper`, `MaritimePineSoilAdaptive`,
  `WhiteWillowMoistureSeeking`, `BlackPoplarLateralMoisture`, `Count`.
- `enum class BotanicalRootOrder` — `Collar`, `Primary`, `Secondary`,
  `Tertiary`, `Fine`, `Count`.
- `enum class BotanicalRootLod` — `Close`, `Medium`, `Far`, `Count`.
- `struct BotanicalRootNode` — stable id/parentId, order, start/end/bend,
  radii, length, depth, health, surface/dead/broken flags.
- `struct BotanicalFineRootCluster` — center, radius, density, moisture,
  depth, health.
- `struct BotanicalRootEnvironment` — moistureScale, nutrientAvailability,
  competition, windExposure, damage, soilDepthScale, soilResistanceScale.
- `class BotanicalRootTerrain` — height/slope/noise, soil depth/resistance,
  moisture/water table, `obstacles` (vec4 xyz+radius); `heightAt`,
  `normalAt`, `soilDepthAt`, `resistanceAt`, `moistureAt`,
  `isInsideObstacle`, `isBlocked`.
- `struct BotanicalRootProfile` — identity/legacy/model/material refs,
  spread/depth/shallow fraction, radius ratio/taper/tortuosity/angles,
  hierarchy counts, gravitropism/hydrotropism/resistance/avoidance/surface
  exposure/moisture seek/fine-root aggregation/anchoring/damage/knots,
  stageScale[5]; `validate`, `applyToTreeParameters`, `toJson`, `fromJson`.
- `class BotanicalRootCatalog` — `profiles`, `find`, `profileFor`,
  `validateAll`.
- `class BotanicalRootSystem` — `underground`, `surface`, `fineRoots`,
  `surfaceVisible`; `static generate(profile, seed, trunkRadius, ageStage,
  terrain = {}, environment = {})`; `setSurfaceVisible`,
  `toSegments(includeUnderground = true, includeSurface = true)`,
  `segmentsForLod`, `structuralForLod`, `visibleSurface`,
  `exposedSurfaceSegments`, `validate`.

## Reproductive structures (Task 17)

- `enum class BotanicalReproductiveStage` — `BudFormation`,
  `FlowerEmergence`, `Flowering`, `Pollinated`, `FruitFormation`,
  `FruitDevelopment`, `Maturation`, `SeedMaturity`, `DropOrPersistence`,
  `Count`; name/key/fromKey helpers.
- `enum class BotanicalFlowerModel`, `BotanicalFruitModel`,
  `BotanicalSeedModel` — reusable procedural morphology selectors with
  name/key/fromKey helpers.
- `struct BotanicalReproductiveProfile` — identity/legacy, flower/fruit/seed
  models, petal/cluster/flower morphology, fruit diameter/aspect/hanging/
  spines/seeds, colours, density/height/cluster, persistence/overwintering,
  seasonal windows, material references; `validate`, `stageAt`,
  `flowerScaleAt`, `fruitScaleAt`, `seedScaleAt`, `fruitColorAt`,
  `applyToTreeParameters`, `toJson`, `fromJson`.
- `class BotanicalReproductiveCatalog` — `profiles`, `find`, `profileFor`,
  `validateAll` (8 species).
- `struct BotanicalReproductiveStructure` — stable id, attachmentNodeId,
  position/axis, baseScale, development/maturity, stage, flower/fruit/seed
  scales and visibility flags.
- `class BotanicalReproductiveSystem` — `structures`;
  `static generate(profile, seed, ageStage, branches = nullptr,
  densityScale = 1.0f)`; `updateSeason(profile, seed, yearProgress,
  maturity = 1.0f)`;
  `toBotanicalFeatures(profile, seed)`; `validate`.
- GLSL: `shaders/includes/botanical/BotanicalReproductive.glsl`
  (`botanicalFlowerColor`, `botanicalFruitColor`, `botanicalFruitSpine`,
  `botanicalSeedColor`).

## Growth animation (Task 18)

- `enum class BotanicalLifeStage` — `Seedling`, `Sapling`, `Young`, `Mature`,
  `Old`, `Ancient`, `Count`; helpers + `botanicalTreeAgeStageFor`.
- `enum class BotanicalGrowthCurveType` — `Linear`, `Logistic`, `Piecewise`.
- `struct BotanicalGrowthCurve` — `type`, `minValue`, `maxValue`, `rate`,
  `midpoint`, `earlySlope`, `lateSlope`, `initialValue`; `evaluate(t)`,
  `validate(error)`.
- `struct BotanicalGrowthEnvironment` — waterAvailability, lightExposure,
  soilQuality, slope, temperatureSuitability, seasonProgress, seasonStrength,
  damage, pruning.
- `struct BotanicalGrowthProfile` — identity/legacy, stageStart[6], seven
  curves, seasonal/environment controls, previewDurationSeconds,
  referenceYearsScale; `lifeStageAt`, `treeAgeStageAt`, `referenceYearsAt`,
  `validate`, `toJson`, `fromJson`.
- `class BotanicalGrowthCatalog` — `profiles`, `find`, `profileFor`,
  `validateAll`.
- `struct BotanicalGrowthState` — development, previewSeconds,
  referenceYears, lifeStage, treeAgeStage, heightScale, diameterScale,
  structureScale, rootScale, branchEmergence, foliageDensityScale,
  foliageSizeScale, foliageSeasonScale, reproductiveMaturity, flowerScale,
  fruitScale, rootSpreadScale, rootDepthScale, fineRootDensityScale,
  environmentFactor, seasonalFactor, integrity.
- `class BotanicalGrowthTimeline` — configure(profile, seed, environment),
  `normalizeTime`, `evaluateAtDevelopment`, `evaluateAtTime`,
  `changesBetween`, `makeTreeParameters`;
  accessors `profile`, `seed`, `environment`, `setEnvironment`.
- `class BotanicalGrowthPlayer` — `playing`, `timeSeconds`, `speed`, `loop`;
  `play`, `pause`, `toggle`, `reset`, `seek`, `advance`, `evaluate`,
  `serialize`, `deserialize`, `validate`.

## Wind and motion (Task 19)

- `struct BotanicalWindSettings` — direction, speed, gustStrength,
  gustFrequency, gustWavelength, turbulence, turbulenceScale, frequency,
  shelter, rain, wetness, temperatureC, stormFactor, seasonalLeafDensity,
  canopyCoverage; `botanicalWindFromWeather(...)`,
  `botanicalWindSettingsValid(...)`.
- `struct BotanicalWindSample` — velocity, direction, speed, gust,
  turbulence, shelter, exposure, gustPhase.
- `class BotanicalWindField` — `sample(x, z, time, settings,
  extraCanopyCoverage = 0, terrainShelter = 0)`,
  `sampleAt(position, time, settings, extraCanopyCoverage = 0)`.
- `struct BotanicalWindProfile` — identity/legacy, trunk/primary/secondary/
  twig stiffness, damping, branch/leaf/cluster flexibility, needle stiffness,
  flutter frequency/amplitude, drag, crown shelter, mass proxies; `validate`,
  `toJson`, `fromJson`.
- `class BotanicalWindCatalog` — `profiles`, `find`, `profileFor`,
  `validateAll`.
- `struct BotanicalWindNodeDeformation` — id, parentId, level, offset,
  localOffset, bendAngle, leafOffset, flutterPhase, flutterAmplitude,
  detailActive.
- `struct BotanicalWindDeformation` — `nodes`, `find`, `offsetOf`, `valid`.
- `class BotanicalWindSolver` — `evaluate(hierarchy, profile, wind, time,
  lod = Close)`.
- GLSL: `shaders/includes/botanical/BotanicalWind.glsl`
  (`botanicalWindField`, `botanicalBranchSway`, `botanicalLeafFlutter`).

## Ground cover and forest floor (Task 20)

- `enum class BotanicalGroundCategory` — `Grasses`, `Ferns`, `Mosses`,
  `Lichens`, `Wildflowers`, `LowShrubs`, `Seedlings`, `Litter`, `Count`.
- `struct BotanicalGroundEnvironment` — elevationMeters, slope, soilMoisture,
  soilDepth, soilFertility, sunExposure, canopyShade, rockCoverage,
  temperatureC, disturbance, seasonProgress.
- `struct BotanicalGroundSeasonState` — growthScale, dryness,
  flowerVisibility, litterFall, tint.
- `struct BotanicalGroundSpeciesProfile` — identity/synonym/category,
  morphology (height/spread/stems/leaves/flower/colours), habitat ranges,
  density/clumping/blue-noise, seasonal/scale/drought/wind/LOD/material
  controls; `validate`, `suitability(environment)`,
  `seasonalState(yearProgress, soilMoisture)`, `toJson`, `fromJson`.
- `class BotanicalGroundCatalog` — `profiles` (13 species), `find`,
  `profileFor`, `validateAll`.
- `struct BotanicalGroundInstance` — stable id, speciesIndex, category,
  position, normal, scale, rotationYaw, phenologyScale, dryness,
  flowerVisibility, tint, lod.
- `class BotanicalGroundCover` — `generateRegion(minX, minZ, maxX, maxZ,
  environment, terrain = {}, seed = 1, densityScale = 1, cellSize = 1,
  lod = 0)`, `applySeason(instances, yearProgress, soilMoisture)`.
- `class BotanicalForestLitter` — nested `Kind` (`Leaf`, `Needle`, `Twig`,
  `BarkFragment`, `Cone`, `Count`), nested `Spec`/`Piece`; `specs()`,
  `generateRegion(minX, minZ, maxX, maxZ, environment, terrain = {},
  seed = 1, density = 1, cellSize = 0.75)`.
- GLSL: `shaders/includes/botanical/BotanicalGroundCover.glsl`
  (`botanicalGrassBladeColor`, `botanicalFernFrondColor`,
  `botanicalMossLichenColor`, `botanicalWildflowerColor`,
  `botanicalLitterColor`).

## Ecosystems and succession (Task 21)

- `enum class BotanicalBiome` — `MediterraneanWoodland`, `CorkOakWoodland`,
  `HolmOakWoodland`, `MaritimePineForest`, `StonePineWoodland`,
  `MediterraneanScrubland`, `Grassland`, `RiparianWoodland`, `MoistWoodland`,
  `RockyVegetation`, `Count`; name/key/fromKey.
- `enum class BotanicalStratum` — `Canopy`, `Subcanopy`, `UnderstoryShrub`,
  `Herbaceous`, `Ground`, `Litter`, `Count`.
- `enum class BotanicalRegenerationStrategy` — `Seed`, `Resprout`,
  `SeedAndResprout`, `Rhizome`, `WindSeed`, `Count`.
- `enum class BotanicalSuccessionStage` — `Bare`, `Pioneer`, `Herbaceous`,
  `Shrub`, `YoungWoodland`, `MatureWoodland`, `OldWoodland`, `Count`.
- `enum class BotanicalDisturbanceType` — `None`, `Clearing`, `Trampling`,
  `Drought`, `Storm`, `Fire`, `Count`.
- `struct BotanicalHabitatSample` — temperature/precipitation/seasonality/
  moisture/soil depth/fertility/elevation/slope/solar/canopy/rock/water/
  disturbance.
- `struct BotanicalEcologicalProfile` — identity, stratum, regeneration,
  typical biome, climate/soil/light/topography tolerances, life history and
  succession traits; `validate`, `suitability(habitat)`, `toJson`, `fromJson`.
- `class BotanicalEcologicalCatalog` — `profiles`, `find`, `profileFor`,
  `validateAll`.
- `struct BotanicalSpeciesSuitability` — speciesId, stratum, suitability,
  adjustedSuitability, density.
- `struct BotanicalCommunitySample` — biomeWeights, dominant/secondary biome,
  stratumDensity[6], totalDensity, canopyCoverage, litterCoverage,
  competitionPressure, facilitationBoost, speciesRichness, species vector.
- `struct BotanicalSuccessionState` — stage, yearsSinceDisturbance,
  canopy/shrub/herbaceous coverage, regenerationPotential, lastDisturbance,
  lastDisturbanceSeverity, version.
- `class BotanicalCommunityGenerator` — `biomeWeights(habitat)`,
  `dominantBiome(habitat)`, `evaluateSuccession(habitat, years,
  previous = nullptr)`, `applyDisturbance(state, habitat, type, severity)`,
  `sampleCommunity(habitat, succession, worldX = 0, worldZ = 0, seed = 1)`,
  `updateSuccession(state, habitat, yearsDelta)`.

## LOD and streaming (Task 22)

- `enum class BotanicalLodLevel` — `Near`, `Intermediate`, `Far`, `VeryFar`,
  `Count`.
- `struct BotanicalLodPolicy` — near/intermediate/far/cull distances, screen
  size thresholds, hysteresis, crossFadeFraction, density scales; `validate`,
  `toJson`, `fromJson`.
- `struct BotanicalLodSelection` — level, visible, distance, projectedSize,
  crossFade, densityScale, memoryWeight.
- `class BotanicalLodSelector` — `select(cameraPosition, viewDirection,
  verticalFovDeg, viewportHeightPixels, objectPosition, objectHeight,
  objectRadius, policy, previousLevel = -1)`.
- `struct BotanicalCanopyDescriptor` — speciesId, lod, center, height,
  crownRadius/crownHeight/crownDensity/crownIrregularity,
  conifer/scale weights, opacity, densityConservation, crossFade, colours,
  seed.
- `struct BotanicalForestPatch` — chunk coords/center/extent, biome, lod,
  dominant/secondary/tertiary species, speciesCount, canopyCoverage,
  treeDensity, meanHeight, opacity, colours, contentHash.
- `class BotanicalCanopyBuilder` — `describeSpecies(speciesId, center,
  heightMeters, lod, seasonProgress, seed = 0)`,
  `describeCommunity(community, chunkX, chunkZ, chunkCenter, extent,
  seasonProgress, seed = 0)`.
- `struct BotanicalChunkLodState` — chunk coords/center/extent, level,
  visibility, distance, projectedSize, crossFade, densityScale, contentHash,
  representation counts, memoryBytes, lastSeenFrame.
- `class BotanicalVegetationStreamer` — constructor(policy, regionSize = 64,
  maxResidentChunks = 64, worldSeed = 1); `update`, `clear`, `chunks`,
  `findChunk`, `contentHashFor`, `frame`, `policy`, `regionSize`,
  `maxResidentChunks`, `residentCount`, `totalMemoryBytes`,
  `detailedInstanceCount`, `intermediateInstanceCount`, `farInstanceCount`,
  `aggregateInstanceCount`.
- GLSL: `shaders/includes/botanical/BotanicalCanopy.glsl`
  (`botanicalCanopyShade`, `botanicalCanopyOpacity`,
  `botanicalCanopyCrossFade`, `botanicalForestPatchColor`).

## Leaf optics and canopy lighting (Task 23)

- `struct BotanicalLeafOptics` — identity/legacy, thickness, translucency,
  backlightStrength, diffuseTransmission, roughness, specular, waxiness,
  wetDarkening, wetTransmissionLoss, seasonalDrop, needleOrScale, front/back/
  transmission/autumn colours; `validate`, `toJson`, `fromJson`.
- `struct BotanicalLeafOpticsSample` — frontRadiance, transmittedRadiance,
  transmittance, thicknessAttenuation, backlight, specular, seasonalDrop,
  wetFactor.
- `class BotanicalLeafOpticsCatalog` — `profiles`, `find`, `profileFor`,
  `validateAll`, `evaluate(optics, lightDirection, viewDirection, lightColor,
  sunElevation01, wetness, seasonalProgress)`.
- `struct BotanicalCanopyLightResult` — interception, understoryLight,
  groundLight, shadowFactor, gapVariation, directFraction, diffuseFraction,
  ambientTint, transmittedTint.
- `class BotanicalCanopyLight` — `evaluate(canopyCoverage, canopyDensity,
  leafThickness, shadeTolerance, sunElevationDeg, cloudCover,
  seasonalDensity, windTime, windStrength = 0.3)`,
  `leafTransmissionFactor(leafThickness, translucency, wetness)`.
- GLSL: `shaders/includes/botanical/BotanicalLeafOptics.glsl`
  (`botanicalLeafTransmission`, `botanicalLeafTransmissionColor`,
  `botanicalLeafShade`, `botanicalCanopyLight`); integrated in `Foliage.frag`.

## Forest atmosphere (Task 24)

- `struct BotanicalAtmosphereSettings` — enabled, density, heightFalloff,
  groundMist, valleyFog, valleyHeight, spatialScale, temporalScale,
  hazeDensity, scatteringStrength, anisotropy, shaftStrength,
  particleDensity, canopyAttenuation, forestEdgeBoost, moistureBoost,
  rainBoost, timeOfDay, cloudCover, rain, humidity, seasonProgress,
  sunElevationDeg, sunAzimuthDeg, sunColor, fogColor; `validate`, `toJson`,
  `fromJson`.
- `struct BotanicalAtmosphereSample` — density, opticalDepth, transmittance,
  mist, canopyInfluence, shaftVisibility, particleDensity, inScatter,
  fogColor.
- `class BotanicalForestAtmosphere` — `applyWeather(settings, rain,
  cloudCover, humidity, windSpeed, timeOfDay, seasonProgress)`,
  `densityAt(settings, worldPosition, terrainHeight, canopyCoverage,
  canopyDensity, waterProximity, time)`,
  `shaftStrengthAt(settings, worldPosition, canopyCoverage, canopyDensity,
  sunVisibility, time)`,
  `sample(settings, worldPosition, cameraPosition, terrainHeight,
  canopyCoverage, canopyDensity, waterProximity, time, sunVisibility = 1)`,
  `integrateOpticalDepth(settings, cameraPosition, targetPosition,
  terrainHeight, canopyCoverage, canopyDensity, waterProximity, time,
  steps = 8)`.
- GLSL: `shaders/includes/botanical/BotanicalForestAtmosphere.glsl`
  (`botanicalForestFogDensity`, `botanicalHenyeyGreenstein`,
  `botanicalFogInScatter`, `botanicalFogTransmittance`,
  `botanicalShaftVisibility`).

## Planetary-scale vegetation (Task 25)

- `class BotanicalPlanetaryCoordinate` — latitudeDeg, longitudeDeg,
  elevationMeters, planetRadiusMeters; `toEcef`, `fromEcef`,
  `localOffsetFrom`, `tangentFrameX/Z`, `tangentBasis`,
  `tangentOrientation`, `planetFixedFromTangent`, `tangentFromPlanetFixed`,
  `greatCircleDistanceMeters`, `tileKey(level)`, `normalize` (ECEF/tangent
  math delegates to `src/core/planetary/PlanetaryGeodeticCoordinate`).
- `class BotanicalPlanetaryClimate` — planetRadiusMeters, baseTemperatureC,
  latitudeLapseC, elevationLapseCPerKm, seaLevelMeters, basePrecipitationMm,
  precipitationLatitudeDrop, orographicStrength, rotationPhaseDeg;
  `habitatAt(latitudeDeg, longitudeDeg, elevationMeters)` and
  `habitatAt(coordinate)`.
- `struct BotanicalPlanetaryTile` — tileX/tileY/level, center lat/lon,
  elevation, biome, hasVegetation, dominant/secondarySpecies,
  canopyCoverage, vegetationDensity, meanHeight, dominant/seasonalColor,
  contentHash.
- `class BotanicalPlanetaryVegetation` — `tileCenter(tileX, tileY, level)`,
  `tileContentHash(tileX, tileY, level, worldSeed)`,
  `describeTile(tileX, tileY, level, worldSeed = 1, climate = {},
  seasonProgress = 0.4)`,
  `selectVisibleTiles(camera, viewDirection, level, radiusTiles,
  worldSeed = 1, climate = {}, seasonProgress = 0.4)`,
  `cameraRelativeFloatPosition(camera, point)`.

## Integrated environmental foundation (Task 26)

- `enum class BotanicalClimateZone : unsigned char` — Mediterranean,
  Temperate, Continental, Oceanic, Arid, SemiArid, Tropical, Alpine, Boreal,
  Count; `botanicalClimateZoneName(zone)`.
- `struct BotanicalClimateWeights` — array of nine non-negative normalized
  weights; `weight(zone)`, `dominant()`, `normalizedEntropy()`, `valid()`.
- `enum class BotanicalSoilType : unsigned char` — Sand, SandyLoam, Loam,
  SiltLoam, Clay, Peat, Rocky, Count; `botanicalSoilTypeName`,
  `botanicalSoilRetention`, `botanicalSoilDrainage`,
  `botanicalSoilInfiltration`.
- `struct BotanicalEnvironmentalSample` — terrain elevation/slope/aspect;
  season phase; temperature/mean/seasonal offset; precipitation annual,
  intensity, seasonal factor/variation, orographic/windward/rain shadow;
  humidity/cloud/solar/wind speed/exposure/snow; lake/wetland/surface water,
  water proximity, runoff, flow accumulation, drainage direction, watershed
  id, stream order and river strength; soil type/depth/fertility/moisture/
  retention/drainage/infiltration/rock; seasonal moisture factor, vegetation
  suitability and bounded drought/flood/saturation/scarcity/wind/disturbance
  stresses; `toHabitatSample()`.
- `struct BotanicalEnvironmentalSettings` — size/seed/elevation/relief/water
  level, latitude, climate/gradient lapse/seasonal amplitudes, precipitation/
  seasonal/wind/weather, humidity/evaporation, base soil type, soil/rock/
  moisture diffusion, river/water range and season; `validate`, `toJson`,
  `fromJson`.
- `struct BotanicalEnvironmentalRegionSummary` — bounds/season/sample count,
  dominant watershed, mean elevation/temperature/precipitation/humidity/
  moisture/runoff/flow/suitability, max drought/flood stress, dominant
  climate/soil; `toJson`, `fromJson`.
- `class BotanicalEnvironmentalTileCache` — constructor(settings,
  tileSizeMeters = 1024, resolution = 9, capacity = 32);
  `acquireTile(tileX, tileZ, seasonProgress)`, `invalidateTile`,
  `invalidateAll`, `setSettings`, `settings`, `tileSizeMeters`, `resolution`,
  `capacity`, `tileCount`, `hits`, `misses`, `evictions`, `memoryBytes`.
- `class BotanicalEnvironmentalField` — constructor(settings); `settings`,
  `sample(x, z)`, `sampleAtSeason(x, z, seasonProgress)`, `sampleAtTime(x, z,
  dayOfYear)`, `habitatAt(x, z)`, `elevationAt(x, z)`;
  `static climateWeights(sample)`, `summarizeRegion(minX, minZ, maxX, maxZ,
  samplesPerAxis = 9, seasonProgress = 0.35)`;
  `static fromEnvironmentField(EnvironmentFieldSample)`, `fromClimateSample(
  ClimateSample, elevation, slope, rockCoverage)`, `fromWorldChunk(
  WorldGenerationChunkSample)`, `habitatFromEnvironmentField`,
  `habitatFromWorldChunk`.

## Existing pipeline bridge

`class BotanicalPlantBridge`:
- `static tree::TreeParameters toTreeParameters(plant, species, season = Summer)`
  — default layers are bit-identical to
  `tree::treeSpecimenParameters(species.legacySpecies, stage, seed, season, variationIntensity)`;
  layer enable/material overrides map to existing `TreeParameters` flags and
  material indices. The snapshot inherits the species preset's default
  `TreeParameters::materials`; exact canonical `bark.<slug>` profiles override
  `trunkBark`+`branchBark`, `root.<slug>` maps to canonical
  `root-bark.<slug>` and `root-bark.<slug>` overrides `rootBark`, and
  `wood.<slug>` overrides `exposedRoot`+`deadwood`+`detailWood`. `leaf.`,
  `reproductive.` and `secondary.` are not wood slots; noncanonical variants
  leave the binding unchanged and legacy indices/enables still apply.

## Semantic material catalog (Tasks 20/22)

- `enum class BotanicalMaterialMode : std::uint8_t` — `Procedural = 0`,
  `LegacyImage`, `Count`; `botanicalMaterialModeKey()`,
  `botanicalMaterialModeFromKey()`.
- `class BotanicalProceduralBase` — `static fromIndex(index, out, error)`,
  `index()`, `valid()`; constructed only through procedural-catalogue
  validation.
- `class BotanicalLegacyImageLayer` — `static fromIndex(index, out, error)`,
  `static catalogueSize()`, `static packName(index)`, `index()`, `valid()`;
  loaded-image validation uses the actual `scene.vktextures` catalogue.
- `class BotanicalMaterialDomain` — `using Value =
  std::variant<BotanicalProceduralBase, BotanicalLegacyImageLayer>`;
  `BotanicalMaterialDomain()`, explicit constructors from either typed value,
  `hasValue()`, `mode()`, `procedural()`, `legacy()`, defaulted equality.
- `struct BotanicalMaterialResolution` — `semanticId`, `domain`,
  `profileSpeciesId`, `fallbackReason`, `unavailableReason`, `available()`,
  `resolved()`, `mode()`; no raw base/brush/mode/available fields.
- `struct BotanicalMaterialBinding` — `trunkBark`, `branchBark`, `rootBark`,
  `exposedRoot`, `deadwood`, `detailWood`, `empty()`, `validate(error)`,
  defaulted equality.
- `class BotanicalMaterialCatalog` —
  `speciesSlug(species)`, `speciesForSlug(slug, out)`,
  `canonicalOrganKey(organ, species, out)`, `isCanonicalId(id, error)`,
  `defaultBinding(species[, out, error])`, `resolve(id, out, error)`,
  `validateResolution(resolution, error)`, `validateBinding(binding, error)`,
  `validateAll(error)`, `validateProceduralBaseForOrgan(base, organ, error)`,
  `validateLegacyImageLayerForOrgan(layer, organ, error)`,
  `verifiedLegacyFallbackLayer(species, organ) -> optional<BotanicalLegacyImageLayer>`,
  `toOctreeBrush(resolution, outBrush, error)`.
