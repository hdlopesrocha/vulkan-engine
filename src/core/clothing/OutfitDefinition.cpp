#include "src/core/clothing/OutfitDefinition.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

geojson::Value jStr(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value jNum(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value jBool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

bool forbiddenKey(const std::string& key) {
    static const std::set<std::string> kForbidden = {
        "octree", "octrees", "octree_data", "octree_nodes", "gpu_buffers",
        "gpubuffers", "buffers", "mesh_cache", "geometry_cache",
        "fitted_geometry", "render_state", "gpu_words", "world_transforms",
        "deformed_geometry"};
    return kForbidden.count(key) != 0;
}

bool findForbidden(const geojson::Value& value, std::string& found) {
    if (value.isObject()) {
        for (const auto& [key, child] : value.object) {
            if (forbiddenKey(key)) {
                found = key;
                return true;
            }
            if (findForbidden(child, found)) return true;
        }
    } else if (value.isArray()) {
        for (const geojson::Value& child : value.array)
            if (findForbidden(child, found)) return true;
    }
    return false;
}

}  // namespace

void OutfitDefinition::sanitize() {
    if (id.empty()) id = "outfit.unnamed";
    if (name.empty()) name = id;
    if (schemaVersion == 0 || schemaVersion > 16) schemaVersion = 1;
    for (GarmentInstanceConfig& config : instances) {
        config.sanitize();
        if (config.instanceId.empty())
            config.instanceId = config.garmentId;
    }
}

bool OutfitDefinition::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("outfit id is empty");
    if (name.empty()) return fail("outfit name is empty");
    if (schemaVersion == 0 || schemaVersion > 16)
        return fail("outfit schemaVersion out of range");
    std::set<std::string> ids;
    for (const GarmentInstanceConfig& config : instances) {
        if (!config.validate(error)) return false;
        if (!ids.insert(config.instanceId).second)
            return fail("duplicate outfit instance id: " + config.instanceId);
    }
    return true;
}

geojson::Value OutfitDefinition::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    documentJsonSetMember(root, "format", jStr(kFormatIdentifier));
    documentJsonSetMember(root, "version", jNum(kFormatVersion));
    geojson::Value metadata;
    metadata.type = geojson::Value::Type::Object;
    documentJsonSetMember(metadata, "id", jStr(id));
    documentJsonSetMember(metadata, "name", jStr(name));
    documentJsonSetMember(metadata, "description", jStr(description));
    documentJsonSetMember(metadata, "engineVersion", jStr(engineVersion));
    documentJsonSetMember(metadata, "createdUtc", jStr(createdUtc));
    documentJsonSetMember(root, "metadata", std::move(metadata));
    documentJsonSetMember(root, "schemaVersion", jNum(schemaVersion));
    geojson::Value instanceArray;
    instanceArray.type = geojson::Value::Type::Array;
    for (const GarmentInstanceConfig& config : instances) {
        geojson::Value node;
        node.type = geojson::Value::Type::Object;
        documentJsonSetMember(node, "instanceId", jStr(config.instanceId));
        documentJsonSetMember(node, "garmentId", jStr(config.garmentId));
        documentJsonSetMember(node, "fitProfile",
                              jStr(garmentFitProfileKey(config.fitProfile)));
        documentJsonSetMember(node, "fitProfileExplicit",
                              jBool(config.fitProfileExplicit));
        geojson::Value fitOverrides;
        fitOverrides.type = geojson::Value::Type::Object;
        for (const auto& [key, value] : config.fitOverrides)
            documentJsonSetMember(fitOverrides, key, jNum(value));
        documentJsonSetMember(node, "fitOverrides",
                              std::move(fitOverrides));
        if (!config.geometryOverrides.empty()) {
            geojson::Value geometry;
            geometry.type = geojson::Value::Type::Object;
            for (const auto& [key, value] : config.geometryOverrides)
                documentJsonSetMember(geometry, key, jNum(value));
            documentJsonSetMember(node, "geometryOverrides",
                                  std::move(geometry));
        }
        geojson::Value materials;
        materials.type = geojson::Value::Type::Array;
        for (const GarmentMaterialOverride& override : config.materialOverrides) {
            geojson::Value entry;
            entry.type = geojson::Value::Type::Object;
            documentJsonSetMember(entry, "slot", jStr(override.slot));
            if (!override.profile.empty())
                documentJsonSetMember(entry, "profile", jStr(override.profile));
            if (override.hasBaseColor)
                documentJsonSetMember(entry, "baseColor",
                                      documentJsonVec3(override.baseColor));
            if (override.roughness >= 0.0f)
                documentJsonSetMember(entry, "roughness",
                                      jNum(override.roughness));
            if (override.surfaceDetail >= 0.0f)
                documentJsonSetMember(entry, "surfaceDetail",
                                      jNum(override.surfaceDetail));
            if (override.textileScale >= 0.0f)
                documentJsonSetMember(entry, "textileScale",
                                      jNum(override.textileScale));
            if (override.bumpStrength >= 0.0f)
                documentJsonSetMember(entry, "bumpStrength",
                                      jNum(override.bumpStrength));
            if (override.normalStrength >= 0.0f)
                documentJsonSetMember(entry, "normalStrength",
                                      jNum(override.normalStrength));
            if (!override.pattern.empty())
                documentJsonSetMember(entry, "pattern", jStr(override.pattern));
            if (override.wearEnabled >= 0)
                documentJsonSetMember(entry, "wearEnabled",
                                      jBool(override.wearEnabled != 0));
            materials.array.push_back(std::move(entry));
        }
        documentJsonSetMember(node, "materialOverrides",
                              std::move(materials));
        documentJsonSetMember(node, "layerPriorityOffset",
                              jNum(config.layerPriorityOffset));
        documentJsonSetMember(node, "interGarmentClearance",
                              jNum(config.interGarmentClearance));
        documentJsonSetMember(node, "enabled", jBool(config.enabled));
        documentJsonSetMember(node, "visible", jBool(config.visible));
        instanceArray.array.push_back(std::move(node));
    }
    documentJsonSetMember(root, "instances", std::move(instanceArray));
    geojson::Value tagArray;
    tagArray.type = geojson::Value::Type::Array;
    for (const std::string& tag : tags)
        tagArray.array.push_back(jStr(tag));
    documentJsonSetMember(root, "tags", std::move(tagArray));
    if (extraFields.isObject())
        for (const auto& [key, value] : extraFields.object)
            if (!documentJsonMember(root, key.c_str()))
                documentJsonSetMember(root, key, value);
    return root;
}

bool OutfitDefinition::fromJson(const geojson::Value& root,
                                std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!root.isObject()) return fail("outfit document must be an object");
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier)
        return fail("outfit document format must be 'vulkan-outfit'");
    std::string found;
    if (findForbidden(root, found))
        return fail("outfit document contains forbidden transient state key: " +
                    found);
    double version = 0.0;
    if (!documentJsonReadNumber(root, "version", version))
        return fail("outfit document missing numeric version");
    const int sourceVersion = static_cast<int>(std::llround(version));
    if (sourceVersion < 1 || sourceVersion > kFormatVersion)
        return fail("outfit document version unsupported");
    OutfitDefinition loaded;
    if (const geojson::Value* metadata = documentJsonMember(root, "metadata")) {
        if (!metadata->isObject()) return fail("metadata must be an object");
        documentJsonReadString(*metadata, "id", loaded.id);
        documentJsonReadString(*metadata, "name", loaded.name);
        documentJsonReadString(*metadata, "description", loaded.description);
        documentJsonReadString(*metadata, "engineVersion", loaded.engineVersion);
        documentJsonReadString(*metadata, "createdUtc", loaded.createdUtc);
    }
    if (documentJsonReadNumber(root, "schemaVersion", version))
        loaded.schemaVersion = static_cast<uint32_t>(std::llround(version));
    if (const geojson::Value* tagsNode = documentJsonMember(root, "tags")) {
        if (!tagsNode->isArray()) return fail("tags must be an array");
        for (const geojson::Value& tag : tagsNode->array) {
            if (tag.type != geojson::Value::Type::String)
                return fail("tag must be a string");
            loaded.tags.push_back(tag.string);
        }
    }
    if (const geojson::Value* instancesNode = documentJsonMember(root, "instances")) {
        if (!instancesNode->isArray()) return fail("instances must be an array");
        for (const geojson::Value& node : instancesNode->array) {
            if (!node.isObject()) return fail("outfit instance must be object");
            GarmentInstanceConfig config;
            documentJsonReadString(node, "instanceId", config.instanceId);
            documentJsonReadString(node, "garmentId", config.garmentId);
            std::string profileKey;
            if (documentJsonReadString(node, "fitProfile", profileKey)) {
                if (!garmentFitProfileFromKey(profileKey.c_str(),
                                              config.fitProfile))
                    return fail("unknown outfit fit profile: " + profileKey);
            }
            documentJsonReadBool(node, "fitProfileExplicit",
                                 config.fitProfileExplicit);
            if (const geojson::Value* overrides = documentJsonMember(
                    node, "fitOverrides")) {
                if (!overrides->isObject())
                    return fail("fitOverrides must be an object");
                for (const auto& [key, value] : overrides->object) {
                    if (!documentJsonIsFiniteNumber(value))
                        return fail("fit override is not finite: " + key);
                    config.fitOverrides[key] = static_cast<float>(value.number);
                }
            }
            if (const geojson::Value* geometry = documentJsonMember(
                    node, "geometryOverrides")) {
                if (!geometry->isObject())
                    return fail("geometryOverrides must be an object");
                for (const auto& [key, value] : geometry->object) {
                    if (!documentJsonIsFiniteNumber(value))
                        return fail("geometry override is not finite: " + key);
                    config.geometryOverrides[key] =
                        static_cast<float>(value.number);
                }
            }
            double number = 0.0;
            if (documentJsonReadNumber(node, "layerPriorityOffset", number))
                config.layerPriorityOffset = static_cast<int>(std::llround(number));
            if (documentJsonReadNumber(node, "interGarmentClearance", number))
                config.interGarmentClearance = static_cast<float>(number);
            documentJsonReadBool(node, "enabled", config.enabled);
            documentJsonReadBool(node, "visible", config.visible);
            if (const geojson::Value* materials = documentJsonMember(
                    node, "materialOverrides")) {
                if (!materials->isArray())
                    return fail("materialOverrides must be an array");
                for (const geojson::Value& m : materials->array) {
                    if (!m.isObject()) return fail("material override must be object");
                    GarmentMaterialOverride override;
                    documentJsonReadString(m, "slot", override.slot);
                    documentJsonReadString(m, "profile", override.profile);
                    if (documentJsonMember(m, "baseColor")) {
                        documentJsonReadVec3(documentJsonMember(m, "baseColor"),
                                             override.baseColor);
                        override.hasBaseColor = true;
                    }
                    if (documentJsonReadNumber(m, "roughness", number))
                        override.roughness = static_cast<float>(number);
                    if (documentJsonReadNumber(m, "surfaceDetail", number))
                        override.surfaceDetail = static_cast<float>(number);
                    if (documentJsonReadNumber(m, "textileScale", number))
                        override.textileScale = static_cast<float>(number);
                    if (documentJsonReadNumber(m, "bumpStrength", number))
                        override.bumpStrength = static_cast<float>(number);
                    if (documentJsonReadNumber(m, "normalStrength", number))
                        override.normalStrength = static_cast<float>(number);
                    documentJsonReadString(m, "pattern", override.pattern);
                    bool wear = false;
                    if (documentJsonReadBool(m, "wearEnabled", wear))
                        override.wearEnabled = wear ? 1 : 0;
                    override.sanitize();
                    if (!override.validate(error)) return false;
                    config.materialOverrides.push_back(std::move(override));
                }
            }
            config.sanitize();
            if (!config.validate(error)) return false;
            loaded.instances.push_back(std::move(config));
        }
    }
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    for (const auto& [key, value] : root.object) {
        if (key != "format" && key != "version" && key != "metadata" &&
            key != "schemaVersion" && key != "instances" && key != "tags")
            documentJsonSetMember(extras, key, value);
    }
    loaded.extraFields = std::move(extras);
    loaded.sanitize();
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

std::string OutfitDefinition::serialize() const {
    JsonWriter writer;
    documentJsonWrite(writer, toJson());
    return writer.str();
}

bool OutfitDefinition::deserialize(const std::string& json,
                                   std::string* error) {
    geojson::Value parsed;
    std::string parseError;
    if (!geojson::parse(json, parsed, parseError)) {
        if (error) *error = parseError;
        return false;
    }
    return fromJson(parsed, error);
}

bool OutfitDefinition::saveToFile(const std::string& path,
                                  std::string* error) const {
    std::string validationError;
    if (!validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(p.parent_path(), ec);
        }
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open outfit file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing outfit file: " + path;
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(temp, path, ec);
            if (ec) {
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed to replace outfit file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool OutfitDefinition::loadFromFile(const std::string& path,
                                    std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open outfit file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    OutfitDefinition loaded;
    std::string parseError;
    if (!loaded.deserialize(contents.str(), &parseError)) {
        if (error) *error = parseError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

uint64_t OutfitDefinition::contentHash() const {
    uint64_t hash = documentJsonHash(toJson());
    for (const GarmentInstanceConfig& config : instances) {
        const uint64_t h = config.contentHash();
        hash ^= h + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2);
    }
    return hash;
}
