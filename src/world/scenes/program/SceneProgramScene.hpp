#pragma once

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/expr/ExpressionValue.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/program/SceneProgram.hpp"

// Generic `.vkscene` scene program runner exposed as a SceneLoaderCallback.
//
// The document supplies a JSON program under sceneConfiguration.program (or
// setProgram()/setProgramJson()). The program describes the root lattice,
// defaults, constants, materials, generic BrushEntry composites, user
// functions and steps. Supported steps:
//
//   let {name, expr | value}  |  let {vars: {name: literal | {expr: ...}}}
//   set {name, expr | value}
//   if {cond, then: [...], else?: [...]}
//   for {var, from, to, step?, body: [...]}
//   call {name, args?: [...]}
//   return {expr | value}
//   break / continue
//   stamp {shape, layer?, material?, tile?, minSize?, simplifier?, sdfBias?,
//          label?}
//   repeat {shape|model, layer?, count|counts, spacing, origin?, transform?,
//           material?, tile?, minSize?, simplifier?, sdfBias?, label?,
//           impostor?: {definition|name, normal?, yaw/yawRad?, scale?, sway?,
//                       tint?}}
//   emitInstances {count|counts, spacing, origin?, transform?, material?,
//                  impostor: {...}, layer?}
//
// Shapes: box, sphere, capsule, torus, cylinder, taperedCapsule, roundedBox,
// stadiumBowl, terracedStand, stadiumRoof, goalNet, composite, finiteRepeat,
// multiUnion, text. Numeric/vector shape fields accept JSON numbers/arrays,
// expression strings ("x * 2"), or {expr: "..."}; literal strings for names/
// labels/text use {expr: "..."} when dynamic.
//
// Shape: {type: "box", ...} or shorthand {box: {...}}.
//
// Functions map entries are {params?: [...], expr: "..."} or
// {params?: [...], steps: [...]}; expression functions can be called directly
// (helper(x)) or via call("helper", x), and statement functions perform
// stamps/repeats and return values through return.
//
// Layer reset happens once at the start of loadScene(): every octree gets the
// authored root min/length and reset(); layers not targeted by the program have
// their root set to SpaceType::Empty with DISCARD_BRUSH_INDEX. Targeted layers
// stay usable. Impostor definitions are baked after steps and returned through
// layerImpostors() as LayerImpostorBinding entries ordered by layer index.
class SceneProgramScene : public SceneLoaderCallback {
public:
    SceneProgramScene();
    explicit SceneProgramScene(SceneProgram program);
    ~SceneProgramScene() override;

    // Parses and stores an explicit program (overrides sceneDocument()).
    bool setProgram(const geojson::Value& program, std::string* error = nullptr);
    bool setProgramJson(const std::string& json, std::string* error = nullptr);
    const SceneProgram& program() const;

    void setSceneLayers(const std::vector<SceneLoaderCallback::SceneLayerInfo>& layers) override;

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;

    std::vector<LayerImpostorBinding> layerImpostors() const override;

    // Accessors delegated to the active program (for the host application).
    const geojson::Value* graphicsPolicy() const;
    ExpressionValue graphicsPolicyValue() const;
    std::vector<int> proceduralMaterialBases() const;
    bool materialBaseHsv(int base, glm::vec3& hsv) const;

    // Last parse/load error; empty when the last loadScene succeeded.
    const std::string& error() const;
    bool succeeded() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
