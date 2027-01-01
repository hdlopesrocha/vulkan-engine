#include "src/world/vehicles/VehicleMaterial.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/types/BrushIndex.hpp"

namespace {

void writeVec3(JsonWriter& writer, const glm::vec3& v) {
    writer.beginArray();
    writer.number(static_cast<double>(v.x));
    writer.number(static_cast<double>(v.y));
    writer.number(static_cast<double>(v.z));
    writer.endArray();
}

bool readOptionalVec3(const geojson::Value& object, const char* key,
                      glm::vec3& out, std::string& error) {
    const geojson::Value* node = documentJsonMember(object, key);
    if (!node) return true;
    if (!documentJsonReadVec3(node, out)) {
        error = std::string("material.") + key + " must be a vec3";
        return false;
    }
    if (!(std::isfinite(out.x) && std::isfinite(out.y) &&
          std::isfinite(out.z))) {
        error = std::string("material.") + key + " must be finite";
        return false;
    }
    return true;
}

bool readRange(const geojson::Value& node, const char* key, float minValue,
               float maxValue, float& out, std::string& error) {
    double number = 0.0;
    if (!documentJsonReadNumber(node, key, number)) return true;
    if (!std::isfinite(number)) {
        error = std::string("material.") + key + " must be finite";
        return false;
    }
    if (number < minValue - 1.0e-6 || number > maxValue + 1.0e-6) {
        error = std::string("material.") + key + " out of range";
        return false;
    }
    out = static_cast<float>(std::clamp(number,
                                       static_cast<double>(minValue),
                                       static_cast<double>(maxValue)));
    return true;
}

float srgbToLinear(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.04045f ? c / 12.92f
                         : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

} // namespace

glm::vec3 vehicleHsvToLinearRgb(const glm::vec3& hsv) {
    const float h = std::fmod(hsv.x, 360.0f) < 0.0f
                        ? std::fmod(hsv.x, 360.0f) + 360.0f
                        : std::fmod(hsv.x, 360.0f);
    const float s = std::clamp(hsv.y, 0.0f, 1.0f);
    const float v = std::clamp(hsv.z, 0.0f, 1.0f);
    const float c = v * s;
    const float hp = h / 60.0f;
    const float x = c * (1.0f - std::fabs(std::fmod(hp, 2.0f) - 1.0f));
    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (hp < 1.0f) { r = c; g = x; }
    else if (hp < 2.0f) { r = x; g = c; }
    else if (hp < 3.0f) { g = c; b = x; }
    else if (hp < 4.0f) { g = x; b = c; }
    else if (hp < 5.0f) { r = x; b = c; }
    else { r = c; b = x; }
    const float m = v - c;
    return glm::vec3(srgbToLinear(r + m), srgbToLinear(g + m),
                     srgbToLinear(b + m));
}

int VehicleMaterial::brushIndex() const {
    return procedural ? makeProceduralBrush(base) : base;
}

float VehicleMaterial::dielectricF0() const {
    const float n = std::clamp(ior, 1.0f, 2.5f);
    const float f = (n - 1.0f) / (n + 1.0f);
    return std::clamp(f * f, 0.0f, 0.16f);
}

AutomotivePbrParams VehicleMaterial::toAutomotiveParams() const {
    AutomotivePbrParams out;
    out.active = true;
    out.albedo = glm::clamp(albedo, glm::vec3(0.0f), glm::vec3(1.0f));
    out.metallic = std::clamp(metallic, 0.0f, 1.0f);
    out.roughness = std::clamp(roughness, 0.02f, 1.0f);
    out.clearcoat = std::clamp(clearcoat, 0.0f, 1.0f);
    out.clearcoatRoughness = std::clamp(clearcoatRoughness, 0.02f, 1.0f);
    out.f0 = dielectricF0();
    out.transmission = std::clamp(transmission, 0.0f, 1.0f);
    // Layer opacity drives the real transparent SDF continuation path;
    // thicker/tinted glass keeps more of its tint in front of the cabin.
    const float tintAlpha = 1.0f - 0.78f * out.transmission;
    out.opacity = std::clamp(tintAlpha, 0.08f, 1.0f);
    out.thickness = std::clamp(thickness, 0.0f, 0.2f);
    out.microVariation = std::clamp(microVariation, 0.0f, 1.0f);
    out.emission = glm::max(emission, glm::vec3(0.0f));
    out.emissionIntensity = (emissive && emissionIntensity <= 0.0f)
                                ? 1.0f
                                : std::max(emissionIntensity, 0.0f);
    return out;
}

void VehicleMaterial::writeJson(JsonWriter& writer) const {
    writer.beginObject();
    writer.key("procedural");
    writer.boolean(procedural);
    writer.key("base");
    writer.integer(base);
    writer.key("hsv");
    writeVec3(writer, hsv);
    writer.key("painterScale");
    writer.number(static_cast<double>(painterScale));
    writer.key("albedo");
    writeVec3(writer, albedo);
    writer.key("roughness");
    writer.number(static_cast<double>(roughness));
    writer.key("metallic");
    writer.number(static_cast<double>(metallic));
    writer.key("clearcoat");
    writer.number(static_cast<double>(clearcoat));
    writer.key("clearcoatRoughness");
    writer.number(static_cast<double>(clearcoatRoughness));
    writer.key("ior");
    writer.number(static_cast<double>(ior));
    writer.key("transmission");
    writer.number(static_cast<double>(transmission));
    writer.key("thickness");
    writer.number(static_cast<double>(thickness));
    writer.key("microVariation");
    writer.number(static_cast<double>(microVariation));
    writer.key("emissive");
    writer.boolean(emissive);
    if (emissive || emissionIntensity > 0.0f) {
        writer.key("emission");
        writeVec3(writer, emission);
        writer.key("emissionIntensity");
        writer.number(static_cast<double>(emissionIntensity));
    }
    writer.endObject();
}

bool VehicleMaterial::readJson(const std::string& materialName,
                               const geojson::Value& node,
                               VehicleMaterial& out, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = "material '" + materialName + "': " + message;
        return false;
    };
    if (!node.isObject()) return fail("must be an object");
    VehicleMaterial material;
    material.name = materialName;
    material.procedural = true;
    documentJsonReadBool(node, "procedural", material.procedural);
    double number = 0.0;
    if (documentJsonReadNumber(node, "base", number)) {
        if (!std::isfinite(number))
            return fail("base material index must be finite");
        material.base = static_cast<int>(std::lround(number));
    }
    if (material.base < 0 || material.base > 4096)
        return fail("base material index out of range");
    if (!documentJsonReadVec3(documentJsonMember(node, "hsv"), material.hsv)) {
        // hsv is required unless omitted by a legacy/default material.
        if (documentJsonMember(node, "hsv") != nullptr)
            return fail("hsv must be a vec3");
    }
    if (!(std::isfinite(material.hsv.x) && std::isfinite(material.hsv.y) &&
          std::isfinite(material.hsv.z)))
        return fail("hsv must be finite");
    std::string localError;
    if (documentJsonReadNumber(node, "painterScale", number)) {
        if (!std::isfinite(number) || number <= 0.0)
            return fail("painterScale must be positive");
        material.painterScale = static_cast<float>(number);
    }
    const bool hasAlbedo =
        documentJsonMember(node, "albedo") != nullptr;
    if (!readOptionalVec3(node, "albedo", material.albedo, localError))
        return fail(localError);
    if (hasAlbedo) {
        if (material.albedo.x < 0.0f || material.albedo.x > 1.0f ||
            material.albedo.y < 0.0f || material.albedo.y > 1.0f ||
            material.albedo.z < 0.0f || material.albedo.z > 1.0f)
            return fail("albedo components must be in [0, 1]");
    } else {
        material.albedo = vehicleHsvToLinearRgb(material.hsv);
    }
    if (documentJsonReadNumber(node, "roughness", number)) {
        if (!std::isfinite(number) || number < 0.0 || number > 1.0)
            return fail("roughness must be in [0, 1]");
        material.roughness = static_cast<float>(number);
    }
    if (documentJsonReadNumber(node, "metallic", number)) {
        if (!std::isfinite(number) || number < 0.0 || number > 1.0)
            return fail("metallic must be in [0, 1]");
        material.metallic = static_cast<float>(number);
    }
    if (!readRange(node, "clearcoat", 0.0f, 1.0f, material.clearcoat,
                   localError) ||
        !readRange(node, "clearcoatRoughness", 0.0f, 1.0f,
                   material.clearcoatRoughness, localError) ||
        !readRange(node, "ior", 1.0f, 2.5f, material.ior, localError) ||
        !readRange(node, "transmission", 0.0f, 1.0f, material.transmission,
                   localError) ||
        !readRange(node, "thickness", 0.0f, 0.2f, material.thickness,
                   localError) ||
        !readRange(node, "microVariation", 0.0f, 1.0f,
                   material.microVariation, localError))
        return fail(localError);
    documentJsonReadBool(node, "emissive", material.emissive);
    if (!readOptionalVec3(node, "emission", material.emission, localError))
        return fail(localError);
    if (material.emission.x < 0.0f || material.emission.y < 0.0f ||
        material.emission.z < 0.0f)
        return fail("emission components must be non-negative");
    if (documentJsonReadNumber(node, "emissionIntensity", number)) {
        if (!std::isfinite(number) || number < 0.0)
            return fail("emissionIntensity must be non-negative");
        material.emissionIntensity = static_cast<float>(number);
        if (material.emissionIntensity > 0.0f) material.emissive = true;
    }
    out = material;
    return true;
}
