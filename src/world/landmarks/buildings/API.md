# `src/world/landmarks/buildings/` API

See the individual model header for the exact `stamp`/`impostorSolids`
signatures. The parent folder contract is in [../API.md](../API.md) and the
ownership rules in [../README.md](../README.md).

### `CasteloSaoJorgeModel` (`CasteloSaoJorgeModel.hpp`)
- `static constexpr float kFootprintX = 80.5f`, `kFootprintZ = 78.7f`, `kWallWalkHeight = 8.0f`, `kWallThickness = 2.0f`, `kMerlonHeight = 1.5f`, `kGateHouseHeight = 21.0f`, `kHighestTowerHeight = 23.0f`, `kTotalHeight = 23.0f` — mapped outline and wall/tower dimensions.
- `static constexpr double kMainGateEasting = 488400.53`, `kMainGateNorthing = 4285002.79` — real Main Gateway threshold (UTM 29N).
- `static constexpr float kSuggestedGroundY = 82.0f`, `kSuggestedYawRadians = 0.0f` — loader placement (plinth reaches the coarse DEM).
- `static void stamp(Octree& octree, Octree::OctreeNodeDataHandler& updateHandler, Octree::OctreeNodeDataHandler& deleteHandler, const glm::vec3& base)` — stamps the castelejo, barbican, dry moat, bridge and interior ranges.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — canonical far-impostor solids (walls, towers, roofs, gatehouse, barbican, main ranges).
