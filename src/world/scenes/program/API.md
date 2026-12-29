# Scene program API

## `SceneProgram`

```cpp
class SceneProgram {
public:
    SceneProgram();
    static SceneProgram parse(const geojson::Value& program,
                              std::string* error = nullptr);
    static SceneProgram parseJson(const std::string& json,
                                  std::string* error = nullptr);

    bool valid() const;
    const std::string& error() const;
    const geojson::Value* raw() const;

    const geojson::Value* graphicsPolicy() const;
    ExpressionValue graphicsPolicyValue() const;
    std::vector<int> proceduralMaterialBases() const;
    bool materialBaseHsv(int base, glm::vec3& hsv) const;
};
```

`parse` validates the program object structure, static references
(materials/brushes/functions/impostor definitions), expression syntax
(including shape field expressions), finite numbers, detail/thickness buckets
and limits. Brushes are decoded with `brushEntryFromJson` and composites are
validated/compiled. `parseJson` first parses JSON via `geojson::parse`.
Copyable (shared immutable data). `graphicsPolicy()` returns the authored raw
object or nullptr; `graphicsPolicyValue()` converts it to an `ExpressionValue`
record; `proceduralMaterialBases()` returns the authored source-base list from
top-level `proceduralMaterialBases` or `graphicsPolicy.proceduralMaterialBases`;
`materialBaseHsv(base, hsv)` returns the HSV of the first material declaration
using that base. Materials may also declare `contourRainbow` (see README) for
position-aware periodic rainbow shading shared by SDF nodes and impostor
instances.
See [README.md](README.md) for the full schema and host-applied policy keys.

## `SceneProgramScene`

```cpp
class SceneProgramScene : public SceneContentBuilder {
public:
    SceneProgramScene();
    explicit SceneProgramScene(SceneProgram program);
    ~SceneProgramScene() override;

    bool setProgram(const geojson::Value& program, std::string* error = nullptr);
    bool setProgramJson(const std::string& json, std::string* error = nullptr);
    const SceneProgram& program() const;

    void setSceneLayers(const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) override;
    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    std::vector<LayerImpostorBinding> layerImpostors() const override;

    const geojson::Value* graphicsPolicy() const;
    ExpressionValue graphicsPolicyValue() const;
    std::vector<int> proceduralMaterialBases() const;
    bool materialBaseHsv(int base, glm::vec3& hsv) const;

    const std::string& error() const;
    bool succeeded() const;
};
```

If `setProgram`/`setProgramJson` was not called, `loadScene` reads
`sceneConfiguration.program` from `sceneDocument()` via
`SceneDocument::configObject("program")`. `SceneDocumentScene`
returns a `SceneProgramScene` before per-scene loader dispatch whenever the
`LoadOptions::document` has a `program` object (so `football-stadium` needs no
dedicated loader). `layerImpostors()` is populated after a successful
`loadScene` with one binding per used impostor definition, sorted by positional
layer index. `error()` holds the last parse/load error and `succeeded()`
reports the last `loadScene` result. Material resolution honors
`VULKAN_SCENE_LOADED_MATERIALS` to force loaded brush bases. Tests:
`scripts/test_scene_program.sh` (176 checks), `scripts/test_football_stadium_scene.sh`
(98 checks).
