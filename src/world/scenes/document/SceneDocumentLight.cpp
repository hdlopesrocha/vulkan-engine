#include "src/world/scenes/document/SceneDocumentLight.hpp"

#include <cmath>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {

bool finiteVec3(const glm::vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) &&
           std::isfinite(value.z);
}

void writeVec3(JsonWriter& w, const glm::vec3& value) {
    w.beginArray();
    for (int i = 0; i < 3; ++i) w.number(static_cast<double>(value[i]));
    w.endArray();
}

} // namespace

bool SceneDocumentLight::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!finiteVec3(color) || color.x < 0.0f || color.y < 0.0f ||
        color.z < 0.0f) {
        return fail("light color must be finite and non-negative");
    }
    if (!std::isfinite(intensity) || intensity < 0.0f) {
        return fail("light intensity must be finite and non-negative");
    }
    if (type == Type::Directional) {
        if (!finiteVec3(direction)) return fail("directional light direction invalid");
        const float lengthSq = glm::dot(direction, direction);
        if (!std::isfinite(lengthSq) || lengthSq < 1.0e-12f) {
            return fail("directional light direction must be non-zero");
        }
        if (spot) {
            if (!finiteVec3(spotPosition))
                return fail("directional spot position invalid");
            if (!std::isfinite(spotBeamAngleDeg) || spotBeamAngleDeg <= 0.0f ||
                spotBeamAngleDeg >= 180.0f)
                return fail("directional spot beamAngleDeg must be in (0, 180)");
            if (!std::isfinite(spotSoftness) || spotSoftness < 0.0f ||
                spotSoftness > 1.0f)
                return fail("directional spot softness must be in [0, 1]");
        }
    } else if (type == Type::Point) {
        if (!finiteVec3(position)) return fail("point light position invalid");
        if (!finiteVec3(attenuation) || attenuation.x < 0.0f ||
            attenuation.y < 0.0f || attenuation.z < 0.0f) {
            return fail("point light attenuation must be finite and non-negative");
        }
        if (!std::isfinite(range) || range < 0.0f) {
            return fail("point light range must be finite and non-negative");
        }
    } else {
        return fail("unknown light type");
    }
    return true;
}

void SceneDocumentLight::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("type");
    w.string(type == Type::Directional ? "directional" : "point");
    w.key("name");
    w.string(name);
    w.key("enabled");
    w.boolean(enabled);
    w.key("castShadows");
    w.boolean(castShadows);
    w.key("color");
    writeVec3(w, color);
    w.key("intensity");
    w.number(static_cast<double>(intensity));
    if (type == Type::Directional) {
        w.key("direction");
        writeVec3(w, direction);
        if (spot) {
            w.key("spot");
            w.beginObject();
            w.key("position");
            writeVec3(w, spotPosition);
            w.key("beamAngleDeg");
            w.number(static_cast<double>(spotBeamAngleDeg));
            w.key("softness");
            w.number(static_cast<double>(spotSoftness));
            w.endObject();
        }
    } else {
        w.key("position");
        writeVec3(w, position);
        w.key("attenuation");
        writeVec3(w, attenuation);
        w.key("range");
        w.number(static_cast<double>(range));
    }
    w.endObject();
}

bool SceneDocumentLight::readJson(const geojson::Value& node,
                                  SceneDocumentLight& out, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("light entry must be an object");
    SceneDocumentLight light;
    std::string typeName;
    if (!documentJsonReadString(node, "type", typeName)) {
        return fail("light entry requires a string type");
    }
    if (typeName == "directional") {
        light.type = Type::Directional;
    } else if (typeName == "point") {
        light.type = Type::Point;
    } else {
        return fail("unknown light type: " + typeName);
    }
    auto readStrictBool = [&](const char* key, bool& target) {
        const geojson::Value* value = documentJsonMember(node, key);
        if (!value) return true;
        if (value->type != geojson::Value::Type::Bool) {
            return fail(std::string("light ") + key + " must be a boolean");
        }
        target = value->boolean;
        return true;
    };
    if (const geojson::Value* name = documentJsonMember(node, "name")) {
        if (name->type != geojson::Value::Type::String)
            return fail("light name must be a string");
        light.name = name->string;
    }
    if (!readStrictBool("enabled", light.enabled) ||
        !readStrictBool("castShadows", light.castShadows)) {
        return false;
    }
    if (const geojson::Value* color = documentJsonMember(node, "color")) {
        if (!documentJsonReadVec3(color, light.color)) {
            return fail("light color must be an array of three numbers");
        }
    }
    if (const geojson::Value* intensity = documentJsonMember(node, "intensity")) {
        if (!documentJsonIsFiniteNumber(*intensity) || intensity->number < 0.0)
            return fail("light intensity must be a finite non-negative number");
        light.intensity = static_cast<float>(intensity->number);
    }
    if (light.type == Type::Directional) {
        const geojson::Value* direction = documentJsonMember(node, "direction");
        if (direction) {
            if (!documentJsonReadVec3(direction, light.direction)) {
                return fail("directional light direction must be three numbers");
            }
        } else {
            double azimuth = 0.0;
            double elevation = 0.0;
            const bool hasAzimuth = documentJsonReadNumber(node, "azimuthDeg", azimuth);
            const bool hasElevation =
                documentJsonReadNumber(node, "elevationDeg", elevation);
            if (!hasAzimuth || !hasElevation) {
                return fail("directional light requires direction or azimuthDeg/elevationDeg");
            }
            const float az = glm::radians(static_cast<float>(azimuth));
            const float el = glm::radians(-static_cast<float>(elevation));
            light.direction = glm::vec3(std::cos(el) * std::sin(az),
                                        std::sin(el),
                                        std::cos(el) * std::cos(az));
        }
        if (const geojson::Value* spot = documentJsonMember(node, "spot")) {
            if (!spot->isObject()) return fail("directional spot must be an object");
            if (!documentJsonReadVec3(documentJsonMember(*spot, "position"),
                                      light.spotPosition)) {
                return fail("directional spot requires a position array");
            }
            double beam = 20.0;
            if (!documentJsonReadNumber(*spot, "beamAngleDeg", beam) ||
                !std::isfinite(beam)) {
                return fail("directional spot requires beamAngleDeg");
            }
            light.spotBeamAngleDeg = static_cast<float>(beam);
            double soft = 0.35;
            if (!documentJsonReadNumber(*spot, "softness", soft) ||
                !std::isfinite(soft)) {
                soft = 0.35;
            }
            light.spotSoftness = static_cast<float>(soft);
            light.spot = true;
        }
    } else {
        if (const geojson::Value* position = documentJsonMember(node, "position")) {
            if (!documentJsonReadVec3(position, light.position)) {
                return fail("point light position must be three numbers");
            }
        }
        if (const geojson::Value* attenuation =
                documentJsonMember(node, "attenuation")) {
            if (!documentJsonReadVec3(attenuation, light.attenuation)) {
                return fail("point light attenuation must be three numbers");
            }
        }
        if (const geojson::Value* range = documentJsonMember(node, "range")) {
            if (!documentJsonIsFiniteNumber(*range) || range->number < 0.0)
                return fail("point light range must be a finite non-negative number");
            light.range = static_cast<float>(range->number);
        }
    }
    if (!light.validate(error)) return false;
    out = light;
    return true;
}
