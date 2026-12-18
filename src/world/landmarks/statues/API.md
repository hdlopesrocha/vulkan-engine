# `src/world/landmarks/statues/` API

See the individual model headers for the exact `stamp`/`impostorSolids`
signatures. The parent folder contract is in [../API.md](../API.md) and the
ownership rules in [../README.md](../README.md).

### `CristoReiModel` (`CristoReiModel.hpp`)
- `static constexpr float kBaseWidth`, `kTopWidth`, `kArchCrown`, `kTerraceY`, `kStatuePlatformY`, `kStatueHeight`, `kTotalHeight`, `kArmSpan` — documented monument dimensions.
- `static void stamp(Octree&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, const glm::vec3& base)` — four-arch pedestal, chapel, terrace, platform and 28 m figure.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — canonical far-billboard solids.

### `PadraoDescobrimentosModel` (`PadraoDescobrimentosModel.hpp`)
- `static constexpr float kLength = 46.0f`, `kWidth = 20.0f`, `kTotalHeight = 52.0f` (roof terrace), `kOfficialHeight = 56.0f` (1960 technical sheet), `kPodiumHeight = 2.0f` — documented plan and heights; the 4–5 m quay explains the 52/56 m difference.
- `static constexpr float kSternX = -23.0f`, `kSternBlockLength = 22.0f`, `kProwX = 23.0f`, `kProwDeckY = 26.0f` — hull extents.
- `static constexpr float kHenryHeight = 9.0f`, `kFigureHeight = 7.0f`; `static constexpr int kFiguresPerSide = 16` — figures.
- `static constexpr float kCompassRoseDiameter = 50.0f`, `kCompassRoseRadius = 25.0f`, `kCompassRoseCenterX = -54.0f` — plaza rose.
- `static void stamp(Octree&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, const glm::vec3& base, float yawRadians)` — quay apron, podium, stern block, hull, sails, 33 figures, north facade, shields and compass rose.
- `static std::vector<treeimpostor::Solid> impostorSolids()` — 24 canonical solids; the quay, compass rose and armillary spheres are omitted.
