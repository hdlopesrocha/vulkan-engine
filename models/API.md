# `models/`

CPU-side 3D model compositions, tree/foliage models and the Lisbon road
network. See [README.md](README.md) for ownership and dependency rules.
Exact signatures live in each owning header; this page indexes them.

## Statues

### `CristoReiModel` (`statues/CristoReiModel.hpp`)
- `static constexpr float kBaseWidth`, `kTopWidth`, `kArchCrown`, `kTerraceY`, `kStatuePlatformY`, `kStatueHeight`, `kTotalHeight`, `kArmSpan` — documented monument dimensions.
- `static void stamp(Octree&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, const glm::vec3& base)` — four-arch pedestal, chapel, terrace, platform and 28 m figure.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — canonical far-billboard solids.

### `PadraoDescobrimentosModel` (`statues/PadraoDescobrimentosModel.hpp`)
- `static constexpr float kLength = 46`, `kWidth = 20`, `kTotalHeight = 52`, `kOfficialHeight = 56`, `kPodiumHeight = 2`, `kProwX = 23`, `kSternX = -23`, `kHenryHeight = 9`, `kFigureHeight = 7`, `kCompassRoseDiameter = 50`; `static constexpr int kFiguresPerSide = 16` — documented plan/height and figure counts.
- `static void stamp(..., const glm::vec3& base, float yawRadians)` — quay apron, podium, stern block, caravel hull, sails, Henry and the 32 lateral figures, north facade and compass rose.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — 24 canonical solids (the quay, compass rose and armillary spheres are omitted).

## Buildings

### `CasteloSaoJorgeModel` (`buildings/CasteloSaoJorgeModel.hpp`)
- `static constexpr float kFootprintX = 80.5`, `kFootprintZ = 78.7`, `kWallWalkHeight = 8`, `kWallThickness = 2`, `kMerlonHeight = 1.5`, `kGateHouseHeight = 21`, `kHighestTowerHeight = 23`, `kTotalHeight = 23` — mapped outline and wall/tower dimensions.
- `static constexpr double kMainGateEasting = 488400.53`, `kMainGateNorthing = 4285002.79`; `static constexpr float kSuggestedGroundY = 82`, `kSuggestedYawRadians = 0` — real placement at the Main Gateway threshold.
- `static void stamp(..., const glm::vec3& base)` — castelejo walls/towers, barbican, dry moat, bridge, timber hoardings/roofs and the interior ranges.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — canonical walls, towers, roofs and ranges.

## Infrastructure

### `Ponte25AbrilModel` (`infrastructure/Ponte25AbrilModel.hpp`)
- `static constexpr float kMainSpan = 1012.88f`, `kSideSpan = 483.42f`, `kSouthBackstay = 98.64f`, `kNorthBackstay = 99.64f`, `kTowerHeight = 190.47f`, `kClearance = 70.0f`, `kTrussDepth = 10.70f`, `kRoadY = 81.0f`, `kTrussHalfWidth = 8.0f`, `kDeckHalfWidth = 12.25f`.
- `static void stamp(..., const glm::vec3& center, float yawRadians)` — deck, Warren truss, towers, cables, suspenders, piers and anchorages.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — main-span solids.

### `AquedutoAguasLivresModel` (`infrastructure/AquedutoAguasLivresModel.hpp`)
- `static constexpr float kRealArcadeLength = 941`, `kArcoGrandeSpan = 28.86`, `kArcoGrandeHeight = 65.29`, `kStructureWidth = 3.5`, `kWalkwayWidth = 0.66`; `static constexpr int kRealArchCount = 35`, `kRealRoundArchCount = 21`, `kRealPointedArchCount = 14` — documented arcade.
- `static constexpr float kModelledLength = 384.86`, `kHalfLength = 192.43`, `kCorniceY = 62`, `kAtticTopY = 65`, `kWalkwayY = 65.29`, `kLanternTopY = 68.5`, `kTotalHeight = 68.5`, `kChannelWidth = 1.5`, `kChannelDepth = 0.55`; `static constexpr int kModelledArchCount = 13` — representative modelled slice.
- `static void stamp(..., const glm::vec3& base, float yawRadians)` — piers, pointed/semicircular arches, cornice, gallery, water channel and ventilation lanterns.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — canonical arcade solids.

### `HighwayClass` (`infrastructure/HighwayClass.hpp`)
- `enum class HighwayClass { Motorway, Trunk, Primary, MotorwayLink, TrunkLink, PrimaryLink, Count }` — source OSM class retained by the road reader.

### `LisbonRoads` (`infrastructure/LisbonRoads.hpp`)
- `struct Stats` (nested) — `sourceWays`, `sourcePoints`, per-class `sourceByClass`/`stampedByClass`, `stampedWays`, `segments`, `skippedTunnels`, `skippedBridges`, `skippedWater`, `lengthKm`, `corridorAreaKm2`.
- `using HeightSampler = std::function<float(float x, float z)>` — DEM height lookup supplied by the loader.
- `static constexpr float kDefaultTileSize = 32`, `kMinorTileSize = 64`.
- `static float widthFor(HighwayClass, int lanes)`, `static const char *className(HighwayClass)` — real carriageway width and OSM tag name.
- `bool load(const std::string& path, std::string& error)` — parses the GeoJSON FeatureCollection, projects WGS84→UTM 29N→scene and fills `Stats`.
- `void stamp(Octree&, const HeightSampler&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, float tileSize = kDefaultTileSize)` — one additive asphalt-bench pass per tile group into the terrain octree; bridge and tunnel ways are retained but not stamped.
- `const Stats& stats() const`, `bool empty() const`, `size_t wayCount() const`, `static std::string resolveDataPath(const std::string&)`.

## Tree

- [`tree/API.md`](tree/API.md) — tree parameters, presets, generator, handler and impostor placement.
- [`tree/foliage/API.md`](tree/foliage/API.md) — leaf-card builder, settings, instance format and family types.
