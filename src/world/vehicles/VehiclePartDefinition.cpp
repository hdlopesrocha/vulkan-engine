#include "src/world/vehicles/VehiclePartDefinition.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/world/vehicles/VehicleDocument.hpp"

namespace {

bool substituteParameters(const geojson::Value& input,
                          const std::map<std::string, float>& params,
                          geojson::Value& output, std::string& error) {
    output = input;
    switch (input.type) {
        case geojson::Value::Type::String: {
            if (!input.string.empty() && input.string.front() == '$') {
                const std::string key = input.string.substr(1);
                auto it = params.find(key);
                if (it == params.end()) {
                    error = "unknown part parameter '" + input.string + "'";
                    return false;
                }
                output.type = geojson::Value::Type::Number;
                output.number = static_cast<double>(it->second);
                output.string.clear();
            }
            return true;
        }
        case geojson::Value::Type::Array: {
            output.array.clear();
            output.array.reserve(input.array.size());
            for (const geojson::Value& child : input.array) {
                geojson::Value converted;
                if (!substituteParameters(child, params, converted, error))
                    return false;
                output.array.push_back(std::move(converted));
            }
            return true;
        }
        case geojson::Value::Type::Object: {
            output.object.clear();
            output.object.reserve(input.object.size());
            for (const auto& [key, value] : input.object) {
                geojson::Value converted;
                if (!substituteParameters(value, params, converted, error))
                    return false;
                output.object.emplace_back(key, std::move(converted));
            }
            return true;
        }
        default:
            return true;
    }
}

} // namespace

VehiclePartDefinition::VehiclePartDefinition() {
    constraints.type = geojson::Value::Type::Object;
    materialsJson.type = geojson::Value::Type::Object;
    componentsJson.type = geojson::Value::Type::Array;
    extraFields.type = geojson::Value::Type::Object;
}

bool VehiclePartDefinition::slotMatches(const std::string& pattern,
                                        const std::string& socket) {
    if (pattern.empty()) return false;
    if (pattern == socket) return true;
    if (pattern == "*") return true;
    const size_t star = pattern.find('*');
    if (star == std::string::npos) return false;
    const std::string prefix = pattern.substr(0, star);
    const std::string suffix = pattern.substr(star + 1);
    if (socket.size() < prefix.size() + suffix.size()) return false;
    if (socket.compare(0, prefix.size(), prefix) != 0) return false;
    if (!suffix.empty() &&
        socket.compare(socket.size() - suffix.size(), suffix.size(), suffix) != 0)
        return false;
    return true;
}

bool VehiclePartDefinition::supportsSlot(const std::string& socket) const {
    if (slots.empty()) return true;
    for (const std::string& pattern : slots)
        if (slotMatches(pattern, socket)) return true;
    return false;
}

std::vector<std::string> VehiclePartDefinition::variantNames() const {
    std::vector<std::string> names;
    for (const auto& [variantName, _] : variants)
        names.push_back(variantName);
    return names;
}

std::map<std::string, float> VehiclePartDefinition::effectiveParameters(
    const std::string& variant,
    const std::map<std::string, float>& overrides) const {
    std::map<std::string, float> result = parameters;
    if (!variant.empty()) {
        auto it = variants.find(variant);
        if (it != variants.end())
            for (const auto& [key, value] : it->second) result[key] = value;
    }
    for (const auto& [key, value] : overrides) result[key] = value;
    return result;
}

bool VehiclePartDefinition::parse(const geojson::Value& json,
                                  VehiclePartDefinition& out,
                                  std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!json.isObject()) return fail("part root must be an object");
    std::string format;
    if (!documentJsonReadString(json, "format", format) ||
        format != kFormatIdentifier)
        return fail("unrecognized part format identifier");
    double version = 1.0;
    if (documentJsonReadNumber(json, "version", version)) {
        if (!std::isfinite(version) || version < 1.0)
            return fail("part version is invalid");
        if (static_cast<int>(std::lround(version)) > kFormatVersion)
            return fail("part version newer than supported");
    }
    VehiclePartDefinition loaded;
    if (const geojson::Value* metadata = documentJsonMember(json, "metadata");
        metadata && metadata->isObject()) {
        documentJsonReadString(*metadata, "name", loaded.name);
        documentJsonReadString(*metadata, "description", loaded.description);
        documentJsonReadString(*metadata, "engineVersion", loaded.engineVersion);
        documentJsonReadString(*metadata, "createdUtc", loaded.createdUtc);
    }
    documentJsonReadString(json, "id", loaded.id);
    documentJsonReadString(json, "name", loaded.name);
    documentJsonReadString(json, "description", loaded.description);
    documentJsonReadString(json, "category", loaded.category);
    documentJsonReadString(json, "subcategory", loaded.subcategory);
    documentJsonReadString(json, "version", loaded.version);
    if (loaded.version.empty()) loaded.version = "1.0.0";
    if (const geojson::Value* slotsNode = documentJsonMember(json, "slots")) {
        if (slotsNode->isArray()) {
            for (const geojson::Value& slot : slotsNode->array)
                if (slot.type == geojson::Value::Type::String)
                    loaded.slots.push_back(slot.string);
        } else if (slotsNode->type == geojson::Value::Type::String) {
            loaded.slots.push_back(slotsNode->string);
        }
    }
    if (const geojson::Value* cats =
            documentJsonMember(json, "vehicleCategories")) {
        if (cats->isArray()) {
            for (const geojson::Value& cat : cats->array)
                if (cat.type == geojson::Value::Type::String)
                    loaded.vehicleCategories.push_back(cat.string);
        }
    }
    if (const geojson::Value* constraints =
            documentJsonMember(json, "constraints")) {
        if (!constraints->isObject())
            return fail("part constraints must be an object");
        loaded.constraints = *constraints;
    }
    if (const geojson::Value* params = documentJsonMember(json, "parameters");
        params && params->isObject()) {
        for (const auto& [name, value] : params->object) {
            if (!documentJsonIsFiniteNumber(value))
                return fail("part parameter '" + name + "' must be numeric");
            loaded.parameters[name] = static_cast<float>(value.number);
        }
    }
    if (const geojson::Value* variants = documentJsonMember(json, "variants");
        variants && variants->isObject()) {
        for (const auto& [variantName, variantNode] : variants->object) {
            if (!variantNode.isObject())
                return fail("part variant '" + variantName + "' must be an object");
            std::map<std::string, float> overrides;
            for (const auto& [key, value] : variantNode.object) {
                if (!documentJsonIsFiniteNumber(value))
                    return fail("part variant parameter '" + key +
                                "' must be numeric");
                overrides[key] = static_cast<float>(value.number);
            }
            loaded.variants[variantName] = std::move(overrides);
        }
    }
    if (const geojson::Value* materials = documentJsonMember(json, "materials");
        materials && materials->isObject()) {
        loaded.materialsJson = *materials;
        for (const auto& [name, node] : materials->object) {
            VehicleMaterial material;
            std::string materialError;
            if (!VehicleMaterial::readJson(name, node, material, &materialError)) {
                if (error) *error = "part " + loaded.id + ": " + materialError;
                return false;
            }
        }
    }
    if (const geojson::Value* components =
            documentJsonMember(json, "components");
        components && components->isArray()) {
        loaded.componentsJson = *components;
    }
    if (loaded.componentsJson.array.empty())
        return fail("part '" + loaded.id + "' has no components");
    if (!loaded.validate(error ? error : nullptr)) {
        // validate() already set error
        return false;
    }
    out = std::move(loaded);
    return true;
}

bool VehiclePartDefinition::parseJson(const std::string& json,
                                      VehiclePartDefinition& out,
                                      std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    return parse(root, out, error);
}

bool VehiclePartDefinition::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = "part '" + id + "': " + message;
        return false;
    };
    if (id.empty()) return fail("id is missing");
    if (name.empty()) return fail("name is missing");
    if (category.empty()) return fail("category is missing");
    if (componentsJson.type != geojson::Value::Type::Array ||
        componentsJson.array.empty())
        return fail("components must be a non-empty array");
    for (const auto& [variantName, overrides] : variants) {
        (void)variantName;
        for (const auto& [key, _] : overrides)
            if (parameters.find(key) == parameters.end())
                return fail("variant references unknown parameter '" + key + "'");
    }
    std::vector<VehicleMaterial> ignoredMaterials;
    std::vector<VehicleComponent> ignoredComponents;
    std::string instantiateError;
    if (!instantiate("validate", "validate", "", glm::vec3(0.0f), "", {},
                     ignoredMaterials, ignoredComponents, &instantiateError))
        return fail(instantiateError);
    return true;
}

bool VehiclePartDefinition::instantiate(
    const std::string& prefix, const std::string& slot,
    const std::string& socketParent, const glm::vec3& socketPosition,
    const std::string& variant, const std::map<std::string, float>& overrides,
    std::vector<VehicleMaterial>& materialsOut,
    std::vector<VehicleComponent>& componentsOut, std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(socketPosition.x) || !std::isfinite(socketPosition.y) ||
        !std::isfinite(socketPosition.z))
        return fail("socket position is invalid");
    if (!variant.empty() && variants.find(variant) == variants.end())
        return fail("unknown variant '" + variant + "'");
    const auto params = effectiveParameters(variant, overrides);
    for (const auto& [paramName, value] : params) {
        if (!std::isfinite(value))
            return fail("parameter '" + paramName + "' is non-finite");
    }
    if (!materialsJson.isObject())
        return fail("materials must be an object");

    std::vector<VehicleMaterial> localMaterials;
    for (const auto& [materialName, node] : materialsJson.object) {
        VehicleMaterial material;
        std::string materialError;
        if (!VehicleMaterial::readJson(materialName, node, material,
                                       &materialError))
            return fail(materialError);
        material.name = prefix + "." + materialName;
        bool exists = false;
        for (const VehicleMaterial& existing : materialsOut)
            if (existing.name == material.name) exists = true;
        for (const VehicleMaterial& existing : localMaterials)
            if (existing.name == material.name) exists = true;
        if (!exists) localMaterials.push_back(std::move(material));
    }
    for (const VehicleMaterial& material : localMaterials)
        materialsOut.push_back(material);

    std::set<std::string> localIds;
    std::vector<VehicleComponent> localComponents;
    for (size_t i = 0; i < componentsJson.array.size(); ++i) {
        geojson::Value substituted;
        std::string substitutionError;
        if (!substituteParameters(componentsJson.array[i], params, substituted,
                                  substitutionError))
            return fail(substitutionError);
        VehicleComponent component;
        std::string componentError;
        if (!VehicleDocument::parseComponentJson(substituted, component,
                                                 &componentError))
            return fail(componentError);
        if (component.id.empty())
            return fail("component template missing id");
        if (!localIds.insert(component.id).second)
            return fail("duplicate component id '" + component.id + "'");
        const std::string baseId = component.id;
        component.id = prefix + "." + baseId;
        component.part = id;
        component.slot = slot;
        if (!component.material.empty()) {
            const std::string prefixed = prefix + "." + component.material;
            bool partMaterial = false;
            for (const VehicleMaterial& material : localMaterials)
                if (material.name == prefixed) partMaterial = true;
            if (partMaterial) component.material = prefixed;
        }
        if (component.parent.empty()) {
            component.parent = socketParent;
            component.position += socketPosition;
        } else {
            component.parent = prefix + "." + component.parent;
        }
        if (component.part.empty()) component.part = id;
        localComponents.push_back(std::move(component));
    }
    for (VehicleComponent& component : localComponents)
        componentsOut.push_back(std::move(component));
    return true;
}

std::string VehiclePartDefinition::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format");
    w.string(kFormatIdentifier);
    w.key("version");
    w.integer(formatVersion);
    w.key("metadata");
    w.beginObject();
    w.key("name");
    w.string(name);
    w.key("description");
    w.string(description);
    w.key("engineVersion");
    w.string(engineVersion);
    w.key("createdUtc");
    w.string(createdUtc);
    w.endObject();
    w.key("id");
    w.string(id);
    w.key("name");
    w.string(name);
    w.key("description");
    w.string(description);
    w.key("category");
    w.string(category);
    w.key("subcategory");
    w.string(subcategory);
    w.key("version");
    w.string(version);
    w.key("slots");
    w.beginArray();
    for (const std::string& slot : slots) w.string(slot);
    w.endArray();
    w.key("vehicleCategories");
    w.beginArray();
    for (const std::string& cat : vehicleCategories) w.string(cat);
    w.endArray();
    w.key("constraints");
    documentJsonWrite(w, constraints);
    w.key("parameters");
    w.beginObject();
    for (const auto& [paramName, value] : parameters) {
        w.key(paramName);
        w.number(static_cast<double>(value));
    }
    w.endObject();
    w.key("variants");
    w.beginObject();
    for (const auto& [variantName, values] : variants) {
        w.key(variantName);
        w.beginObject();
        for (const auto& [paramName, value] : values) {
            w.key(paramName);
            w.number(static_cast<double>(value));
        }
        w.endObject();
    }
    w.endObject();
    w.key("materials");
    documentJsonWrite(w, materialsJson);
    w.key("components");
    documentJsonWrite(w, componentsJson);
    w.endObject();
    return w.str();
}

bool VehiclePartDefinition::loadFromFile(const std::string& path,
                                         std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open part document: " + path;
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (!parseJson(buffer.str(), *this, error)) return false;
    sourcePath = path;
    return true;
}

bool VehiclePartDefinition::saveToFile(const std::string& path,
                                       std::string* error) const {
    if (!validate(error)) return false;
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path target(path);
    if (!target.parent_path().empty())
        fs::create_directories(target.parent_path(), ec);
    if (ec) {
        if (error) *error = "cannot create part directory: " + ec.message();
        return false;
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "cannot write part document: " + path;
        return false;
    }
    out << serialize() << '\n';
    return out.good();
}
