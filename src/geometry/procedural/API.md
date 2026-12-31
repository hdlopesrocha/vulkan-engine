# `src/geometry/procedural/` API

Public contracts live in their owning headers:

| Header | Public types / functions |
|---|---|
| `ProceduralSdfGraph.hpp` | `ProceduralSdfGraph` |
| `ProceduralSdfNodeOp.hpp` | Node operator catalogue/descriptors |
| `ProceduralSdfGraphValidation.hpp` | Graph validation results and validators |
| `ProceduralSdfGraphCompiler.hpp` / `.cpp` | `ProceduralSdfGraphCompileStats`, `compileProceduralSdfGraphProgram()` (validation, dependency DCE/remap, deterministic GPU program packing) |
| `ProceduralTextureCatalog.hpp`, `ProceduralTextureFamily.hpp` | Texture catalogue/family queries, expanded subtype name tables (`proceduralTextureSubtypeCount/Name`, 161 subtypes) |
| `ProceduralTextureSettings.hpp`, `ProceduralSdfBounds.hpp` | Packed procedural settings (including coordinate and displacement controls), `applyProceduralTextureSubtypeDefaults()`, and bound helpers |
| `ProceduralCoordinateSpace.hpp/.cpp` | `enum class ProceduralCoordinateSpace { World = 0, Local = 1, Count }`, `kProceduralCoordinateSpaceCount`, `proceduralCoordinateSpaceName()` |
| `ProceduralDisplacementEncoding.hpp/.cpp` | `ProceduralDisplacementControls`, `packProceduralDisplacementWord()`, `unpackProceduralDisplacementWord()` (24-bit word in reserved `lipParams.w`) |
| `ProceduralMaterialRecipe.hpp`, `ProceduralMaterialRecipeCatalog.hpp/.cpp` | `ProceduralMaterialRecipe` (`id`, `name`, `category`, `description`, `family`, `subtype`, `baseProfile`, `shaderFile`, `newSubtype`), `proceduralMaterialRecipes()` (112 entries), `findProceduralMaterialRecipe()`, `applyProceduralMaterialRecipe()` |
| `ProceduralSdfGraphGpuPack.hpp` | Deterministic graph GPU packing |
| `ProceduralTextureStudioCatalog.hpp`, `ProceduralCompositionTechnique.hpp` | Studio definitions and composition techniques |
| `ProceduralTextureSourceMetrics.hpp` | Source metric tables |
| `gpu_types/*.hpp` | statically asserted std430 GPU mirrors |
| `lab/LabGpuPack.hpp`, `lab/ProceduralTextureLabState.hpp` | Lab state and GPU table packing |

## Graph compiler (`ProceduralSdfGraphCompiler.hpp/.cpp`)

```cpp
struct ProceduralSdfGraphCompileStats {
    uint32_t inputNodes = 0u;
    uint32_t compiledNodes = 0u;
    uint32_t removedNodes = 0u;
    uint32_t outputNode = 0u;
    bool valid = false;
};

bool compileProceduralSdfGraphProgram(const ProceduralSdfGraph& graph,
                                      uint32_t baseMaterial,
                                      ProceduralSdfGraphGpu& out,
                                      ProceduralSdfGraphCompileStats* stats = nullptr,
                                      std::string* error = nullptr);
```

Validates the graph (`validateProceduralSdfGraph`), walks backwards from the
output through enabled input edges to eliminate disabled/dead nodes, compacts
live nodes in original order, remaps `inputA`/`inputB`/`outputNode`, forces
live `enabled=true`, and packs deterministically through
`packProceduralSdfGraphGpu()` into the fixed `ProceduralSdfGraphGpu` record.
Returns false with `error` for an empty graph, validation failure, out-of-range
output or disabled output node. `ProceduralLabGpuPack` calls it for all 113
definition graphs and active entry graphs, falling back to raw
`packProceduralSdfGraphGpu()` if compilation fails. It performs no constant
folding, parameter sanitization beyond validation, or shader specialization;
the GPU binding remains the existing binding-46 table (no binding 49). The GPU
interpreter that consumes the packed record lives in
[`shaders/includes/procedural/`](../../../shaders/includes/procedural/README.md).

## `ProceduralTextureDocument` (`ProceduralTextureDocument.hpp`) / `ProceduralTextureEntry` (`ProceduralTextureEntry.hpp`)

```cpp
struct ProceduralTextureEntry {
    uint32_t baseIndex = 0;
    std::string name;
    ProceduralTextureFamily family = ProceduralTextureFamily::Ground;
    ProceduralTextureSettings settings;
};

class ProceduralTextureDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-procedural";
    static constexpr const char* kExtension = ".vkprocedural";
    std::string name, description, engineVersion, sourcePath;
    int formatVersion = kFormatVersion;
    std::vector<ProceduralTextureEntry> entries;
    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    const ProceduralTextureEntry* find(uint32_t baseIndex) const;
    const ProceduralTextureEntry* findByName(const std::string& entryName) const;
    static const ProceduralTextureDocument& builtin();
    static std::string resolvePath(const std::string& configured);
};
```

`ProceduralTextureDocument::builtin()` loads `assets/materials/scene.vkprocedural`
(or the staged/parent copies). `resetProceduralTextureSettings()` and
`proceduralTextureInfo()` read it as the source of truth; the compiled family
recipes remain a fallback if the asset is absent.

Optional JSON keys added by the true-displacement overhaul (older files load
with defaults): `coordinateSpace` (0 world, 1 local), `coordinateFrequency`
(clamped 0.05..32), `coordinateOrigin` (vec3), `coordinateYawDeg`,
`displacementPositive`/`displacementNegative` (0..2), `displacementStrength`
(0..1.5), `displacementDetailScale` (0.25..3.36),
`displacementNoiseIntensity`/`displacementInfluence` (0..1) and
`displacementScales` (1..4).

## Procedural settings, coordinate and displacement controls (`ProceduralTextureSettings.hpp`)

`ProceduralTextureSettings` adds: `ProceduralCoordinateSpace coordinateSpace =
World`, `float coordinateFrequency = 1.0f`, `glm::vec3 coordinateOrigin{0}`,
`float coordinateYawDeg = 0.0f`, `float displacementPositive = 1.0f`,
`displacementNegative = 1.0f`, `displacementStrength = 1.0f`,
`displacementDetailScale = 1.0f`, `displacementNoiseIntensity = 0.30f`,
`uint32_t displacementScales = 3u`, `float displacementInfluence = 0.75f`.
`packProceduralTextureParameters()` keeps the fixed 288-byte
`ProceduralTextureParamsGpu` layout: `lipParams = (L_q, 1/L_q,
local ? -frequency : frequency, float(packedDisplacementWord))`,
`cellParams.w` carries cell flags with bit 4 marking the legacy constant gravel
lattice offset, and `cellOffset = (origin.xyz, yawRadians)`.

`void applyProceduralTextureSubtypeDefaults(ProceduralTextureFamily family,
uint32_t subtype, ProceduralTextureSettings& settings)` resets to neutral
family/subtype defaults (technique, colours, structure, surface, displacement)
for expanded subtype recipes.

## Material recipe catalogue (`ProceduralMaterialRecipeCatalog.hpp/.cpp`)

```cpp
const std::vector<ProceduralMaterialRecipe>& proceduralMaterialRecipes();
const ProceduralMaterialRecipe* findProceduralMaterialRecipe(std::string_view id);
bool applyProceduralMaterialRecipe(uint32_t recipeIndex, uint32_t baseProfile,
                                   ProceduralTextureSettings& out);
```

The 112 recipes comprise all 48 expanded subtype materials (each with its own
categorized GLSL file) plus 64 curated recipes over the 113 original profiles
across ground, snow/ice, grass, rock, sand, mud, gravel, masonry, tile, wood,
bark, metal, coating and organic categories. Applying an existing-profile
recipe resets that base profile and selects its subtype; applying a new-subtype
recipe applies expanded subtype defaults and a deterministic seed derived from
the target base profile and recipe index. Out-of-range indices return false.
The catalogue is validation/test-covered in `tests/procedural_displacement_test.cpp`
(ids unique, every `shaderFile` exists, recipe applies subtype + SDF enabled).

## Stadium material profiles (`StadiumMaterialProfiles.hpp/.cpp`)

```cpp
class StadiumMaterialProfiles {
public:
    static constexpr uint32_t kBaseSlot = 113;
    static constexpr uint32_t kProfileCount = 54;
    static constexpr uint32_t kSlotCount = kBaseSlot + kProfileCount; // 167
    static bool validSlot(uint32_t slot);
    static const ProceduralTextureEntry* entry(uint32_t slot);
    static bool findSlot(std::string_view name, uint32_t& slot);
    static const char* profileName(uint32_t slot);
    static bool available();
};
```

Loads `assets/materials/stadium.vkprocedural` once through
`ProceduralTextureDocument::resolvePath()`; returns authored entries for slots
113--166 (names `Stadium_Concrete_Cast` ... `Stadium_LED_Red`).
`resetProceduralTextureSettings(base, settings)` prefers this entry when
`validSlot(base)` is true, and `packProceduralTextureParameters()` takes the
family from the same entry before writing the unchanged 288-byte
`ProceduralTextureParamsGpu` record (`header.x = base`, 113--166). Missing or
malformed documents leave source behaviour unchanged and log to stderr.
