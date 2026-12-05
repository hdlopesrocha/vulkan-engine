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

### `HighwayClass` (`HighwayClass.hpp`)
- `enum class HighwayClass { Motorway, Trunk, Primary, MotorwayLink, TrunkLink, PrimaryLink, Count }` — OSM class retained by `LisbonRoads`.

### `LisbonRoads` (`LisbonRoads.hpp`)
- `struct Stats` (nested) — `sourceWays`, `sourcePoints`, `sourceByClass`, `stampedByClass`, `stampedWays`, `segments`, `skippedTunnels`, `skippedBridges`, `skippedWater`, `lengthKm`, `corridorAreaKm2`.
- `using HeightSampler = std::function<float(float x, float z)>` — DEM height lookup.
- `static constexpr size_t kClassCount`, `float kDefaultTileSize = 16.0f`, `float kMinorTileSize = 32.0f`.
- `static float widthFor(HighwayClass highwayClass, int lanes)`, `static const char *className(HighwayClass highwayClass)`.
- `bool load(const std::string& path, std::string& error)` — parses the GeoJSON FeatureCollection, projects WGS84→UTM 29N→scene and fills `Stats`.
- `void stamp(Octree& octree, const HeightSampler& heightAt, Octree::OctreeNodeDataHandler& updateHandler, Octree::OctreeNodeDataHandler& deleteHandler, float tileSize = kDefaultTileSize)` — one additive asphalt-bench pass per tile group into the terrain octree (16 m major / 32 m minor by default).
- `const Stats& stats() const`, `bool empty() const`, `size_t wayCount() const`.
- `static std::string resolveDataPath(const std::string& relativePath)` — tries the staged runtime path, then source-tree paths.
