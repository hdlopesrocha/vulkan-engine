#include "src/world/scenes/document/SceneDocumentCamera.hpp"

#include <cmath>

#include <glm/gtc/constants.hpp>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {

void writeVec3(JsonWriter& w, const glm::vec3& value) {
    w.beginArray();
    for (int i = 0; i < 3; ++i) w.number(static_cast<double>(value[i]));
    w.endArray();
}

} // namespace

glm::quat SceneDocumentCamera::orientation() const {
    const glm::quat qYaw =
        glm::angleAxis(glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat qPitch =
        glm::angleAxis(glm::radians(pitchDeg), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat qRoll =
        glm::angleAxis(glm::radians(rollDeg), glm::vec3(0.0f, 0.0f, 1.0f));
    return qYaw * qPitch * qRoll;
}

bool SceneDocumentCamera::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z)) {
        return fail("camera position must be finite");
    }
    if (!std::isfinite(yawDeg) || !std::isfinite(pitchDeg) ||
        !std::isfinite(rollDeg)) {
        return fail("camera orientation angles must be finite");
    }
    if (!std::isfinite(farPlane) || farPlane < 0.0f) {
        return fail("camera farPlane must be finite and non-negative");
    }
    return true;
}

void SceneDocumentCamera::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("valid");
    w.boolean(valid);
    w.key("position");
    writeVec3(w, position);
    w.key("yawDeg");
    w.number(static_cast<double>(yawDeg));
    w.key("pitchDeg");
    w.number(static_cast<double>(pitchDeg));
    w.key("rollDeg");
    w.number(static_cast<double>(rollDeg));
    w.key("farPlane");
    w.number(static_cast<double>(farPlane));
    w.endObject();
}

bool SceneDocumentCamera::readJson(const geojson::Value& node,
                                   SceneDocumentCamera& out,
                                   std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("camera must be an object");
    SceneDocumentCamera camera;
    documentJsonReadBool(node, "valid", camera.valid);
    const geojson::Value* position = documentJsonMember(node, "position");
    if (position) {
        if (!documentJsonReadVec3(position, camera.position)) {
            return fail("camera position must be an array of three numbers");
        }
    }
    double number = 0.0;
    if (documentJsonReadNumber(node, "yawDeg", number)) {
        camera.yawDeg = static_cast<float>(number);
    }
    if (documentJsonReadNumber(node, "pitchDeg", number)) {
        camera.pitchDeg = static_cast<float>(number);
    }
    if (documentJsonReadNumber(node, "rollDeg", number)) {
        camera.rollDeg = static_cast<float>(number);
    }
    if (documentJsonReadNumber(node, "farPlane", number)) {
        camera.farPlane = static_cast<float>(number);
    }
    if (camera.valid && !position) {
        return fail("valid camera requires a position array");
    }
    if (!camera.validate(error)) return false;
    out = camera;
    return true;
}
