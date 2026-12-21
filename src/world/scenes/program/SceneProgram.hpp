#pragma once

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/expr/ExpressionValue.hpp"
#include "src/core/io/GeoJsonValue.hpp"

struct SceneProgramData;

// Parsed, validated `.vkscene` sceneConfiguration.program block.
//
// The program JSON schema is documented in SceneProgramScene.hpp and in the
// folder README. SceneProgram owns the static configuration (root, defaults,
// detail buckets, constants, materials, parsed BrushEntry composites, function
// definitions, impostor definitions, steps, graphicsPolicy and material base
// list). Expression ASTs are compiled once per unique source by the
// SceneProgramScene's ExpressionEvaluator during execution.
class SceneProgram {
public:
    SceneProgram();

    // Parses and validates the structure/static references of a program object.
    // Expression evaluation errors (unknown variables, non-finite results,
    // loop/stamp/instance caps) are reported by SceneProgramScene::loadScene().
    static SceneProgram parse(const geojson::Value& program,
                              std::string* error = nullptr);
    static SceneProgram parseJson(const std::string& json,
                                  std::string* error = nullptr);

    bool valid() const;
    const std::string& error() const;

    // The authored program JSON copy (nullptr when no data was parsed).
    const geojson::Value* raw() const;

    // Arbitrary graphicsPolicy record accessors for the host application.
    const geojson::Value* graphicsPolicy() const;
    ExpressionValue graphicsPolicyValue() const;

    // Source-material base indices whose procedural cache slots the host
    // should warm. Top-level `proceduralMaterialBases` or
    // `graphicsPolicy.proceduralMaterialBases`.
    std::vector<int> proceduralMaterialBases() const;

    // First program material declaration whose base matches; returns its HSV.
    bool materialBaseHsv(int base, glm::vec3& hsv) const;

private:
    std::shared_ptr<const SceneProgramData> data_;
    std::string error_;

    friend class SceneProgramScene;
};
