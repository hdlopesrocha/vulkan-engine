# `src/world/vehicles/` API

## VehicleComponentCategory

```cpp
enum class VehicleComponentCategory {
    Chassis, Exterior, Interior, Wheels, Braking, Suspension, Steering,
    Drivetrain, Engine, Transmission, Cooling, FuelAir, Exhaust, Safety, Other
};
const char* vehicleComponentCategoryName(VehicleComponentCategory);
VehicleComponentCategory vehicleComponentCategoryFromName(const std::string&);
int vehicleComponentCategoryCount();
```

## VehicleGeometry

```cpp
class VehicleGeometry {
public:
    enum class Type { None, Box, RoundedBox, Ellipsoid, Sphere, Cylinder,
        Capsule, TaperedCapsule, Torus, Prism, AutomotiveBody, Union,
        SmoothUnion, Intersection, SmoothIntersection, Subtraction,
        SmoothSubtraction, Transform };
    struct Node { Type type; glm::vec3 position, rotationDeg, scale;
        AutomotiveBodyDesign automotiveDesign;
        AutomotiveBodyRegion automotiveRegion = AutomotiveBodyRegion::Shell;
        ... };
    Node root;
    geojson::Value source;
    bool present() const;
    bool isGroup() const;
    static bool parse(const geojson::Value&, VehicleGeometry&, std::string* error = nullptr);
    bool validate(std::string* error = nullptr) const;
    std::string summary() const;
    std::unique_ptr<SignedDistanceFunction> buildSdf(float bias = 0.0f,
                                                     std::string* error = nullptr) const;
    bool computeBounds(float bias, BoundingSphere& out, std::string* error = nullptr) const;
    static std::unique_ptr<SignedDistanceFunction> wrapTransform(
        std::unique_ptr<SignedDistanceFunction>, const glm::vec3& translate,
        const glm::quat& rotation, const glm::vec3& scale);
    static std::unique_ptr<SignedDistanceFunction> wrapMatrix(
        std::unique_ptr<SignedDistanceFunction>, const glm::mat4& worldFromLocal);
    static std::unique_ptr<SignedDistanceFunction> wrapMatrixRef(
        const SignedDistanceFunction& child, const glm::mat4& worldFromLocal);
    size_t primitiveCount() const;
    uint64_t contentHash() const;
    void syncSourceFromRoot();
    static geojson::Value nodeToJson(const Node& node);
    static const char* typeName(Type);
};
```

## AutomotiveBodyCategory / AutomotiveBodyRegion / AutomotiveBodyDesign / AutomotiveBodyModel

```cpp
enum class AutomotiveBodyCategory { Hatchback, Sedan, SportsCoupe,
    StationWagon, Suv, Pickup, Supercar, Count };
const char* automotiveBodyCategoryName(AutomotiveBodyCategory);
const char* automotiveBodyCategoryLabel(AutomotiveBodyCategory);
bool automotiveBodyCategoryFromName(const std::string&, AutomotiveBodyCategory&);
int automotiveBodyCategoryCount();

enum class AutomotiveBodyRegion { Shell, Windshield, RearWindow,
    SideFrontLeft, SideFrontRight, SideRearLeft, SideRearRight,
    QuarterLeft, QuarterRight, Grille, FrontIntake, FrontBumper, RearBumper,
    HeadlightLeft, HeadlightRight, TaillightLeft, TaillightRight,
    RearDiffuser, SideSkirts, FrontPlate, RearPlate, DoorFrontLeft,
    DoorFrontRight, DoorRearLeft, DoorRearRight, HoodPanel, TailgatePanel,
    BedLiner, Count };
const char* automotiveBodyRegionName(AutomotiveBodyRegion);
bool automotiveBodyRegionFromName(const std::string&, AutomotiveBodyRegion&);
int automotiveBodyRegionCount();

struct AutomotiveBodyDesign {
    AutomotiveBodyCategory category = AutomotiveBodyCategory::Sedan;
    float length=4.62f, width=1.82f, height=1.46f;
    float wheelbase=2.75f, frontOverhang=0.935f, rearOverhang=0.935f;
    float frontTrack=1.56f, rearTrack=1.56f;
    float wheelRadius=0.34f, tireWidth=0.235f, groundClearance=0.18f;
    float hoodLength=1.30f, cabinPosition=0.0f, roofCurvature=0.04f;
    float frontSlope=38.0f, rearSlope=34.0f;
    float fenderShape=0.55f, rearBodyArchitecture=0.55f;
    static AutomotiveBodyDesign categoryDefaults(AutomotiveBodyCategory);
    static bool validate(const AutomotiveBodyDesign&, std::string* error = nullptr);
    static bool readJson(const geojson::Value&, AutomotiveBodyDesign&, std::string* error = nullptr);
    void writeJson(JsonWriter&) const;
    geojson::Value toJson() const;
    uint64_t contentHash() const;
};

class AutomotiveBodyModel {
public:
    struct Sample { float bottom, belt, top, halfWidth, topRatio, bottomRatio, crown; };
    struct RegionBounds { glm::vec3 center; float radius; };
    explicit AutomotiveBodyModel(const AutomotiveBodyDesign&);
    bool valid() const; const std::string& validationError() const;
    const AutomotiveBodyDesign& design() const;
    Sample sample(float z) const;
    float outerDistance(const glm::vec3& p) const;
    float regionDistance(AutomotiveBodyRegion, const glm::vec3& p) const;
    RegionBounds regionBounds(AutomotiveBodyRegion) const;
    // layout accessors: halfLength, halfWidth, axleFrontZ, axleRearZ, noseZ,
    // tailZ, cowlZ, roofFrontZ, roofRearZ, glassBaseZ, deckStartZ, bedStartZ,
    // cabBaseZ, hoodRearY, beltFrontY, beltRearY, tailTopY, bedRailY,
    // bedFloorY, cavityFrontZ, cavityRearZ, cavityFloorY, wheelArchRadius,
    // wheelArchXInner, wheelArchGap, shellThickness, crestAmp,
    // pillarHalfWidth, bPillarZ, cPillarZ, hasBed, hasQuarterWindow,
    // hasRearSideWindows, coupeSideWindow, tailDropRear, doorCount,
    // sectionHalfWidth(z,y), fenderCrestAt(z,x).
};

class AutomotiveBodyDistanceFunction : public SignedDistanceFunction {
public:
    AutomotiveBodyDistanceFunction(std::shared_ptr<const AutomotiveBodyModel>,
        AutomotiveBodyRegion, const glm::vec3& origin, float bias);
    float distance(const glm::vec3&) const override;
    BoundingSphere getSphere(const Transformation&, float bias) const override;
    bool isFiniteRegion() const;
};
```

## VehicleMaterial

```cpp
struct VehicleMaterial {
    std::string name;
    bool procedural = true;
    int base = 19;
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    float painterScale = 1.0f;
    glm::vec3 albedo{0.5f};
    float roughness = 0.5f;
    float metallic = 0.0f;
    float clearcoat = 0.0f;
    float clearcoatRoughness = 0.08f;
    float ior = 1.5f;
    float transmission = 0.0f;
    float thickness = 0.0f;
    float microVariation = 0.0f;
    glm::vec3 emission{0.0f};
    float emissionIntensity = 0.0f;
    bool emissive = false;
    int brushIndex() const;
    float dielectricF0() const;
    AutomotivePbrParams toAutomotiveParams() const;
    void writeJson(JsonWriter&) const;
    static bool readJson(const std::string& name, const geojson::Value&,
                         VehicleMaterial&, std::string* error = nullptr);
};
glm::vec3 vehicleHsvToLinearRgb(const glm::vec3& hsv);
```

## VehicleComponent

```cpp
struct VehicleComponent {
    std::string id, name;
    VehicleComponentCategory category;
    std::string parent;
    glm::vec3 position, rotationDeg, scale;
    bool visible = true, enabled = true;
    std::string material;
    float tile = 0.05f;
    VehicleGeometry geometry;
    bool hasPivot = false;
    glm::vec3 pivot{0.0f}, pivotAxis{0.0f, 1.0f, 0.0f};
    std::map<std::string, glm::vec3> anchors;
    std::vector<std::string> tags;
    std::string slot, part;
    bool isGroup() const;
    glm::quat localRotation() const;
};
```

## VehicleDocument

```cpp
class VehicleDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-vehicle";
    // fields: id, name, description, category, variant, baseTemplate,
    // boundsMin, boundsLength, paintMaterial, configuration,
    // materials, components, sourcePath, builtIn
    const VehicleMaterial* findMaterial(const std::string&) const;
    VehicleMaterial* findMaterial(const std::string&);
    const VehicleComponent* findComponent(const std::string&) const;
    VehicleComponent* findComponent(const std::string&);
    bool validate(std::string* error = nullptr, std::vector<std::string>* warnings = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    uint64_t contentHash() const;
    static bool parseComponentJson(const geojson::Value&, VehicleComponent&,
                                   std::string* error = nullptr);
    static void writeComponentJson(JsonWriter&, const VehicleComponent&);
    VehicleDocument cloneAsUserCopy(const std::string& newId,
                                    const std::string& newName) const;
};
```

## VehicleAssembly

```cpp
class VehicleAssembly {
public:
    VehicleAssembly();
    explicit VehicleAssembly(std::shared_ptr<const VehicleDocument> definition);
    // metadata accessors: definitionId(), name(), category(), variant(),
    // configuration(), boundsMin(), boundsLength(), paintMaterial()
    size_t componentCount() const;
    int findComponentIndex(const std::string& id) const;
    const VehicleComponent* component(size_t) const;
    VehicleComponent* component(size_t);
    const VehicleComponent* componentById(const std::string&) const;
    const VehicleMaterial* material(const std::string&) const;
    VehicleMaterial* material(const std::string&);
    std::vector<int> childIndices(int parentIndex) const;
    std::vector<int> rootIndices() const;
    glm::mat4 localMatrix(size_t) const;
    glm::mat4 worldMatrix(size_t) const;
    glm::vec3 worldPosition(size_t) const;
    glm::quat worldRotation(size_t) const;
    glm::vec3 worldScale(size_t) const;
    glm::vec3 worldAnchor(size_t, const std::string& anchor) const;
    bool effectiveVisible(size_t) const;
    bool effectiveVisible(const std::string& id) const;
    size_t visibleLeafCount() const;
    bool componentBounds(size_t, float bias, BoundingSphere& out) const;
    size_t subtreeLeafCount(size_t) const;
    std::string componentPath(size_t) const;
    bool setVisible(size_t, bool);
    bool setEnabled(size_t, bool);
    bool setPosition(size_t, const glm::vec3&);
    bool setRotationDeg(size_t, const glm::vec3&);
    bool setScale(size_t, const glm::vec3&);
    bool setMaterial(size_t, const std::string&);
    bool setMaterialHsv(const std::string&, const glm::vec3&);
    bool setPaintHsv(const glm::vec3&);
    void setPaintMaterial(const std::string&);
    void notifyChanged();
    void refreshCaches() const;
    size_t removeComponentsInSlot(const std::string& slot);
    void appendComponents(std::vector<VehicleComponent>);
    void removeComponentById(const std::string&);
    void removeComponentAt(size_t);
    std::vector<bool> captureVisibility() const;
    void restoreVisibility(const std::vector<bool>&);
    std::vector<bool> captureEnabled() const;
    void restoreEnabled(const std::vector<bool>&);
    uint64_t revision() const;
    bool resetToDefinition();
    bool validate(std::string* error = nullptr) const;
    VehicleDocument toDocument() const;
};
```

## VehicleOctreeStamper

```cpp
class VehicleOctreeStamper {
public:
    struct Stats { size_t stamped = 0, skippedHidden = 0, skippedGroups = 0;
                   uint64_t hash = 0; };
    static bool stamp(const VehicleAssembly& assembly, Octree& octree,
                      const glm::vec3& rootMin, float rootLength,
                      float scenePainterScale, float simplifier = 0.02f,
                      const glm::mat4& placement = glm::mat4(1.0f),
                      bool resetRoot = true, Stats* stats = nullptr,
                      std::string* error = nullptr);
};
```

## VehicleLibrary / VehiclePartDefinition / VehiclePartLibrary / VehicleCompatibility

```cpp
class VehicleLibrary {
public:
    static std::string defaultBuiltinDirectory();
    static std::string defaultUserDirectory();
    bool loadDefault(std::string* error = nullptr);
    bool loadDirectories(const std::string& builtinDir, const std::string& userDir,
                         std::string* error = nullptr);
    std::vector<std::shared_ptr<const VehicleDocument>> definitions() const;
    std::vector<std::shared_ptr<const VehicleDocument>> builtinDefinitions() const;
    std::vector<std::shared_ptr<const VehicleDocument>> userDefinitions() const;
    std::shared_ptr<const VehicleDocument> find(const std::string& id) const;
    bool saveUserDocument(VehicleDocument, std::string* savedPath = nullptr,
                          std::string* error = nullptr);
    bool deleteUserDocument(const std::string& id, std::string* error = nullptr);
    bool isBuiltIn(const std::string& id) const;
};

class VehiclePartDefinition {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-vehicle-part";
    // fields: id, name, description, category, subcategory, version, slots,
    // vehicleCategories, constraints, parameters, variants, materialsJson,
    // componentsJson, sourcePath, builtIn
    static bool parse(const geojson::Value&, VehiclePartDefinition&,
                      std::string* error = nullptr);
    static bool parseJson(const std::string&, VehiclePartDefinition&,
                          std::string* error = nullptr);
    bool loadFromFile(const std::string&, std::string* error = nullptr);
    bool saveToFile(const std::string&, std::string* error = nullptr) const;
    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    std::map<std::string, float> effectiveParameters(
        const std::string& variant,
        const std::map<std::string, float>& overrides = {}) const;
    std::vector<std::string> variantNames() const;
    bool supportsSlot(const std::string& socket) const;
    bool instantiate(const std::string& prefix, const std::string& slot,
                     const std::string& socketParent, const glm::vec3& socketPosition,
                     const std::string& variant,
                     const std::map<std::string, float>& overrides,
                     std::vector<VehicleMaterial>& materialsOut,
                     std::vector<VehicleComponent>& componentsOut,
                     std::string* error = nullptr) const;
    static bool slotMatches(const std::string& pattern, const std::string& socket);
};

class VehiclePartLibrary {
public:
    static std::string defaultBuiltinDirectory();
    static std::string defaultUserDirectory();
    bool loadDefault(std::string* error = nullptr);
    bool loadDirectories(const std::string& builtinDir, const std::string& userDir,
                         std::string* error = nullptr);
    const std::vector<VehiclePartDefinition>& parts() const;
    const VehiclePartDefinition* find(const std::string& id) const;
    std::vector<std::string> categories() const;
    std::vector<const VehiclePartDefinition*> browse(
        const std::string& query, const std::string& category,
        const VehicleAssembly* compatibilityVehicle = nullptr,
        bool compatibleOnly = false) const;
    bool saveUserPart(VehiclePartDefinition, std::string* savedPath = nullptr,
                      std::string* error = nullptr);
    bool deleteUserPart(const std::string& id, std::string* error = nullptr);
    bool isBuiltIn(const std::string& id) const;
};

struct VehicleCompatibilityResult { bool compatible = true; std::string reason; };
class VehicleCompatibility {
public:
    static VehicleCompatibilityResult check(const VehiclePartDefinition&,
                                            const VehicleAssembly&);
    static const geojson::Value* findConfigValue(const geojson::Value& config,
                                                 const std::string& key);
    static bool configString(const geojson::Value&, const std::string&, std::string&);
    static bool configNumber(const geojson::Value&, const std::string&, float&);
};
```


## Validation

`VehicleLabController` and `VehicleLabWidget` are documented in
`src/app/controllers/API.md` and `src/ui/widgets/API.md`. The CPU contract is
`tests/vehicle_lab_test.cpp` via `scripts/test_vehicle_lab.sh`; the repeatable
Maximum-quality capture harness is
`scripts/capture_vehicle_lab_validation.sh` (agent command
`vehicle.scenario`). Validation evidence and per-phase closure status live in
`docs/vehicle_lab_runtime_validation_closure.tex`.


## VehicleOctreeStamper options and performance types

```cpp
struct VehicleOctreeStamper::Options {
    int materialSlotBase = -1;          // automotive table slots (base + material index)
    const std::vector<uint32_t>* materialSlots = nullptr; // optional deduplicated absolute table
    VehicleStampCache* cache = nullptr;
    VehicleAdaptiveDetail* adaptive = nullptr;
};
struct VehicleOctreeStamper::Stats {
    size_t stamped = 0, skippedHidden = 0, skippedGroups = 0, adaptiveAdjusted = 0;
    uint64_t hash = 0;
};
static bool VehicleOctreeStamper::stamp(..., bool resetRoot = true,
    Stats* stats = nullptr, std::string* error = nullptr,
    const Options* options = nullptr);

class VehicleStampCache {
public:
    struct Stats { uint64_t hits, misses, evictions; size_t entries, bytes; };
    explicit VehicleStampCache(size_t maxEntries = 256, size_t maxBytes = 32 MiB);
    void setLimits(size_t maxEntries, size_t maxBytes);
    std::shared_ptr<const SignedDistanceFunction> acquire(
        const VehicleGeometry&, float bias, std::string* error);
    void clear(); Stats stats() const;
    size_t maxEntries() const; size_t maxBytes() const;
};

class VehicleAdaptiveDetail {
public:
    static constexpr size_t kMaxTrackedComponents = 2048;
    void setCameraDistance(float distanceMeters);
    void setEnabled(bool enabled);
    float effectiveTile(const VehicleComponent&, uint64_t* adjustedCount = nullptr);
    void reset();
};
```

## VehicleParametricRecipe / VehicleParametricGenerator

```cpp
struct VehicleParametricRecipe {
    static constexpr int kVersion = 2;
    int version = kVersion;
    float wheelbase = 2.75f, frontOverhang = 0.935f, rearOverhang = 0.935f;
    float width = 1.82f, height = 1.46f;
    float frontTrack = 1.56f, rearTrack = 1.56f;
    float groundClearance = 0.18f, wheelRadius = 0.34f, tireWidth = 0.235f;
    AutomotiveBodyCategory bodyCategory = AutomotiveBodyCategory::Sedan;
    float hoodLength = 1.30f, cabinPosition = 0.0f, roofCurvature = 0.04f;
    float frontSlope = 38.0f, rearSlope = 34.0f;
    float fenderShape = 0.55f, rearBodyArchitecture = 0.55f;
    AutomotiveBodyDesign bodyDesign() const;
    void applyBodyDefaults(AutomotiveBodyCategory);
    float length() const; float frontAxleZ() const; float rearAxleZ() const;
    static bool validate(const VehicleParametricRecipe&, std::string* error = nullptr);
    static bool readJson(const geojson::Value&, VehicleParametricRecipe&, std::string*);
    void writeJson(JsonWriter&) const;
    void writeToConfiguration(geojson::Value& configuration) const;
    static bool fromConfiguration(const geojson::Value& configuration,
                                  VehicleParametricRecipe&, std::string* error = nullptr);
};

class VehicleParametricGenerator {
public:
    struct Result { bool ok = false; std::string error; std::vector<std::string> warnings; };
    static Result regenerate(const VehicleDocument& referenceTemplate,
                             const VehicleParametricRecipe&, VehicleDocument& out);
    static uint64_t assemblyFingerprint(const VehicleDocument&);
};
bool vehicleJsonSetNumber(geojson::Value& object, const std::string& key, double value);
bool vehicleJsonSetString(geojson::Value& object, const std::string& key, const std::string& value);
```
