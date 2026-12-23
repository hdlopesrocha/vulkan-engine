#include "src/world/scenes/components/WaterEnvironmentsScene.hpp"

#include <cstdlib>
#include <string>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

SceneCameraPose WaterEnvironmentsScene::cameraPose(const SceneDocument& document) {
    const geojson::Value* views = document.configMember("views");
    if (!views || !views->isArray() || views->array.empty()) return {};

    int selected = 0;
    if (const char* env = std::getenv("VULKAN_WATER_ENV_VIEW")) {
        const std::string value(env);
        bool parsed = false;
        int index = std::atoi(env);
        if (!(value.size() == 1 && value[0] == '0') &&
            (index == 0 || index < 0 || index >= static_cast<int>(views->array.size()))) {
            // Allow named views as well as numeric ids.
            for (size_t i = 0; i < views->array.size(); ++i) {
                std::string name;
                if (views->array[i].isObject() &&
                    documentJsonReadString(views->array[i], "name", name) &&
                    name == value) {
                    selected = static_cast<int>(i);
                    parsed = true;
                    break;
                }
            }
        } else {
            selected = index;
            parsed = true;
        }
        if (!parsed) selected = 0;
    }
    if (selected < 0 || selected >= static_cast<int>(views->array.size()))
        selected = 0;
    const geojson::Value& entry = views->array[static_cast<size_t>(selected)];
    if (!entry.isObject()) return {};

    glm::vec3 position(0.0f);
    if (const geojson::Value* p = documentJsonMember(entry, "position"))
        documentJsonReadVec3(p, position);
    double yaw = 0.0, pitch = 0.0, roll = 0.0;
    documentJsonReadNumber(entry, "yawDeg", yaw);
    documentJsonReadNumber(entry, "pitchDeg", pitch);
    documentJsonReadNumber(entry, "rollDeg", roll);
    SceneCameraPose pose = makeSceneCameraPose(
        position, static_cast<float>(yaw), static_cast<float>(pitch),
        static_cast<float>(roll));
    double farPlane = 0.0;
    if (documentJsonReadNumber(entry, "farPlane", farPlane) && farPlane > 0.0)
        pose.farPlane = static_cast<float>(farPlane);
    return pose;
}
