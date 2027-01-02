# `src/world/landmarks/document/` API

## `ModelDocument` (`ModelDocument.hpp`)

- Shape validation/build supports `box`, `roundedBox` (`center`, positive finite `half`, `0 < radius <= 0.95 * min(half)`, optional `rotationDeg`), `sphere`/`ellipsoid`, `capsule`, `taperedCapsule`, `cylinder`, `torus`, `pyramid`, `prism`, `robe`, `crenellatedWall`, `convexHull`, `intersection`. `roundedBox` executes through the existing `RoundedBoxDistanceFunction` with half extents as scale; validation and execution agree on the 0.95 radius limit.

- `static constexpr int kFormatVersion = 1`; `kFormatIdentifier = "vulkan-model"`; `kExtension = ".vkmodel"`.
- Fields: `name`, `description`, `engineVersion`, `createdUtc`, `formatVersion`, `modelType`, `std::map<std::string,double> dimensions`, `glm::vec3 rootOffset`, `float rootLength`, `float simplifier`, `float defaultPainterScale = 1.0f`, `float defaultTile`, raw validated `materials` (`geojson::Value`; all entries must set `procedural: true` with a source base 0..112 or a dedicated stadium material base 199..252 (terrain-mix/paint/video/texture-mixer/pattern bases 113..198 and reserved slots >=253 are rejected)), `std::vector<geojson::Value> operations`, required `std::vector<std::string> comments` (element-group descriptions), optional embedded `program` (`geojson::Value`), `impostor` (`geojson::Value`), `extraFields`, `sourcePath`. `defaultPainterScale` is the real-world triplanar UV default (one texture cycle per metre); per-operation `painterScale` falls back to it.
- `ModelDocument()`; `bool hasProgram() const`; `double dimension(const char* key, double fallback = 0.0) const`; `uint32_t impostorSeed() const`; `float impostorHeight() const`; `glm::vec3 impostorFallbackTint() const`; `float impostorHandoffDistance() const`.
- `bool validate(std::string* error = nullptr, std::vector<std::string>* warnings = nullptr) const`; `std::string serialize() const`; `bool deserialize(const std::string& json, std::string* error = nullptr)`; `bool saveToFile(const std::string& path, std::string* error = nullptr) const`; `bool loadFromFile(const std::string& path, std::string* error = nullptr)`; `uint64_t contentHash() const`.
- `bool stamp(Octree&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, const glm::vec3& base, float yawRadians = 0.0f, std::string* error = nullptr) const` — legacy path: rebases/resets the octree to `base + rootOffset` / `rootLength` and applies all operations in order in the local frame transformed by `base` + yaw; repeated calls destroy previous geometry.
- `bool stampInto(Octree&, Octree::OctreeNodeDataHandler&, Octree::OctreeNodeDataHandler&, const glm::vec3& base, float yawRadians = 0.0f, std::string* error = nullptr) const` — non-resetting path: validates the document, requires a configured octree root, never calls `reset()` or modifies root bounds, rejects program-bearing documents and applies the same ordered SDF operations/material/painter/simplifier/placement transform as `stamp()`.
- `std::vector<treeimpostor::Solid> impostorSolids(std::string* error = nullptr) const`.
- `static std::string formatExtension()`.

## `ModelDocumentLibrary` (`ModelDocumentLibrary.hpp`)

- `bool loadDirectory(directory, error)` — recursively sorted `*.vkmodel` load across category folders, duplicate `modelType` rejection.
- `bool loadBuiltins(error)` — resolves the `.vksettings` models directory and loads every document.
- `void clear()`, `bool empty()`, `documents()`, `findByType(modelType)`, `findByName(name)`.
- `static std::string findBuiltinDirectory()`; `static std::string resolveDocumentPath(const std::string& configured)`.
