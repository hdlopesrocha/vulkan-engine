# `models/infrastructure/` API

See the individual model headers for the exact `stamp`/`impostorSolids`
signatures. The parent folder contract is in [../API.md](../API.md) and the
ownership rules in [../README.md](../README.md).

### `Ponte25AbrilModel` (`Ponte25AbrilModel.hpp`)
- `static constexpr float kMainSpan = 1012.88f`, `kSideSpan = 483.42f`, `kSouthBackstay = 98.64f`, `kNorthBackstay = 99.64f`, `kTowerHeight = 190.47f`, `kClearance = 70.0f`, `kTrussDepth = 10.70f`, `kRoadY = 81.0f`, `kTrussHalfWidth = 8.0f`, `kDeckHalfWidth = 12.25f` — documented span chain and section.
- `static void stamp(Octree&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, const glm::vec3& center, float yawRadians)` — deck, Warren truss, towers, cables, suspenders, piers and anchorages.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — main-span solids.

### `AquedutoAguasLivresModel` (`AquedutoAguasLivresModel.hpp`)
- `static constexpr float kRealArcadeLength = 941.0f`, `kArcoGrandeSpan = 28.86f`, `kArcoGrandeHeight = 65.29f`, `kStructureWidth = 3.5f`, `kWalkwayWidth = 0.66f`; `static constexpr int kRealArchCount = 35`, `kRealRoundArchCount = 21`, `kRealPointedArchCount = 14` — documented monument.
- `static constexpr int kModelledArchCount = 13`; `static constexpr float kPierWidth = 5.0f`, `kArcadeLength = 372.86f`, `kAbutmentLength = 6.0f`, `kModelledLength = 384.86f`, `kHalfLength = 192.43f`, `kCorniceY = 62.0f`, `kAtticTopY = 65.0f`, `kWalkwayY = 65.29f`, `kLanternTopY = 68.5f`, `kTotalHeight = 68.5f`, `kChannelWidth = 1.5f`, `kChannelDepth = 0.55f` — representative modelled slice.
- `static constexpr int kAshlarMaterialLayer = 0` — `Wall_Stone_010`.
- `static void stamp(Octree&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, const glm::vec3& base, float yawRadians)` — piers, arches, cornice, gallery, water channel and lanterns.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — canonical arcade solids.

### `ExtractSite` (`ExtractSite.hpp`)
- `struct ExtractSite { std::string name; int utmZone = 29; double centerEasting = 0.0; double centerNorthing = 0.0; float halfExtentX = 0.0f; float halfExtentZ = 0.0f; }` — scene projection/crop for an OSM extract; `name` labels the logs, and the world mapping is `(easting - centerEasting, y, centerNorthing - northing)`.

### `OsmWaterAreas` (`OsmWaterAreas.hpp`)
- `OsmWaterAreas(ExtractSite site, const HeightFieldSurface& height, float cellSize = 100.0f, float minInlandHeight = 1.0f)` — the mask covers the site crop; `height` is the scene DEM, used to reject sea-level features.
- `struct Stats` (nested) — `features`, `polygons`, `corridors`, `points`, `lakeAreaKm2`, `riverLengthKm`, `coverage`.
- `bool load(const std::string& path, std::string& error)` — parses lake/reservoir/riverbank Polygon/MultiPolygon features and river/stream/canal LineStrings, filters by area/length and DEM height, and union-fills them into the `WaterMask`.
- `static std::string resolveDataPath(const std::string& relativePath)`.
- `void forEachLake(const std::function<void(std::span<const glm::vec2>)>&) const`; `void forEachRiver(const std::function<void(std::span<const glm::vec2>, float)>&) const` — pass world-space lake rings and river centrelines with their scene widths.
- `const WaterMask& mask() const`, `const Stats& stats() const`, `bool empty() const`.

### `OsmForestAreas` (`OsmForestAreas.hpp`)
- `explicit OsmForestAreas(ExtractSite site, float cellSize = 100.0f)` — the mask grid covers the site crop at `cellSize` metres.
- `struct Stats` (nested) — `features`, `rings`, `points`, `areaKm2` (outer rings), `coverage` (masked cells / crop cells).
- `bool load(const std::string& path, std::string& error)` — parses `Polygon`/`MultiPolygon` features tagged `landuse=forest` or `natural=wood`, projects them and rasterizes the rings (even-odd, holes kept).
- `static std::string resolveDataPath(const std::string& relativePath)` — tries the staged runtime path, then source-tree paths.
- `const ForestMask& mask() const`, `const Stats& stats() const`, `bool empty() const`.
