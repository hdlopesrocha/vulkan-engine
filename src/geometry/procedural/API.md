# `src/geometry/procedural/` API

Public contracts live in their owning headers:

| Header | Public types / functions |
|---|---|
| `ProceduralSdfGraph.hpp` | `ProceduralSdfGraph` |
| `ProceduralSdfNodeOp.hpp` | Node operator catalogue/descriptors |
| `ProceduralSdfGraphValidation.hpp` | Graph validation results and validators |
| `ProceduralSdfGraphCompiler.hpp` / `.cpp` | `ProceduralSdfGraphCompileStats`, `compileProceduralSdfGraphProgram()` (validation, dependency DCE/remap, deterministic GPU program packing) |
| `ProceduralTextureCatalog.hpp`, `ProceduralTextureFamily.hpp` | Texture catalogue/family queries |
| `ProceduralTextureSettings.hpp`, `ProceduralSdfBounds.hpp` | Packed procedural settings and bound helpers |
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
