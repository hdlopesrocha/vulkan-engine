#include "src/world/vehicles/VehicleMaterial.hpp"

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

} // namespace

int VehicleMaterial::brushIndex() const {
    return procedural ? makeProceduralBrush(base) : base;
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
    documentJsonReadBool(node, "procedural", material.procedural);
    double number = 0.0;
    if (documentJsonReadNumber(node, "base", number)) {
        material.base = static_cast<int>(std::lround(number));
    }
    if (material.base < 0 || material.base > 4096)
        return fail("base material index out of range");
    if (!documentJsonReadVec3(documentJsonMember(node, "hsv"), material.hsv)) {
        // hsv is required unless omitted by a legacy/default material.
        if (documentJsonMember(node, "hsv") != nullptr)
            return fail("hsv must be a vec3");
    }
    std::string localError;
    if (documentJsonReadNumber(node, "painterScale", number)) {
        if (!std::isfinite(number) || number <= 0.0)
            return fail("painterScale must be positive");
        material.painterScale = static_cast<float>(number);
    }
    if (!readOptionalVec3(node, "albedo", material.albedo, localError))
        return fail(localError);
    if (documentJsonReadNumber(node, "roughness", number)) {
        if (!std::isfinite(number)) return fail("roughness must be finite");
        material.roughness = static_cast<float>(number);
    }
    if (documentJsonReadNumber(node, "metallic", number)) {
        if (!std::isfinite(number)) return fail("metallic must be finite");
        material.metallic = static_cast<float>(number);
    }
    documentJsonReadBool(node, "emissive", material.emissive);
    if (!readOptionalVec3(node, "emission", material.emission, localError))
        return fail(localError);
    if (documentJsonReadNumber(node, "emissionIntensity", number)) {
        if (!std::isfinite(number) || number < 0.0)
            return fail("emissionIntensity must be non-negative");
        material.emissionIntensity = static_cast<float>(number);
        if (material.emissionIntensity > 0.0f) material.emissive = true;
    }
    out = material;
    return true;
}
