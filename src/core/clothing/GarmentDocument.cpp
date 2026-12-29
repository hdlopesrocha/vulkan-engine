#include "src/core/clothing/GarmentDocument.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

geojson::Value jsonString(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value jsonNumber(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

bool forbiddenKey(const std::string& key) {
    static const std::set<std::string> kForbidden = {
        "octree", "octrees", "octree_data", "octree_nodes", "octree_state",
        "gpu_buffers", "gpubuffers", "buffers", "vertex_buffer",
        "index_buffer", "mesh_cache", "geometry_cache", "sdf_cache",
        "fitted_geometry", "render_state", "transient", "gpu_words"};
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

bool isKnownRootKey(const std::string& key) {
    return key == "format" || key == "version" || key == "metadata" ||
           key == "schemaVersion" || key == "garment" ||
           key == "compatibilityFormat";
}

}  // namespace

bool GarmentDocument::validate(std::string* error,
                               std::vector<std::string>* warnings) const {
    (void)warnings;
    if (!garment.validate(error)) return false;
    std::string found;
    if (findForbidden(toJson(), found)) {
        if (error)
            *error = "garment document contains forbidden transient state key: " +
                     found;
        return false;
    }
    return true;
}

geojson::Value GarmentDocument::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    documentJsonSetMember(root, "format", jsonString(kFormatIdentifier));
    documentJsonSetMember(root, "version", jsonNumber(kFormatVersion));
    geojson::Value metadata;
    metadata.type = geojson::Value::Type::Object;
    documentJsonSetMember(metadata, "id", jsonString(garment.id));
    documentJsonSetMember(metadata, "name", jsonString(garment.name));
    documentJsonSetMember(metadata, "description",
                          jsonString(garment.description));
    documentJsonSetMember(metadata, "engineVersion",
                          jsonString(engineVersion));
    documentJsonSetMember(metadata, "createdUtc", jsonString(createdUtc));
    documentJsonSetMember(root, "metadata", std::move(metadata));
    documentJsonSetMember(root, "schemaVersion",
                          jsonNumber(garment.schemaVersion));
    documentJsonSetMember(root, "garment", garment.toJson());
    return root;
}

bool GarmentDocument::fromJson(const geojson::Value& root,
                               std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!root.isObject()) return fail("garment document must be an object");
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier)
        return fail("garment document format must be '" +
                    std::string(kFormatIdentifier) + "'");
    std::string found;
    if (findForbidden(root, found))
        return fail("garment document contains forbidden transient state key: " +
                    found);
    double version = 0.0;
    if (!documentJsonReadNumber(root, "version", version))
        return fail("garment document missing numeric version");
    const int sourceVersion = static_cast<int>(std::llround(version));
    if (sourceVersion < 1)
        return fail("garment document version is invalid");
    if (sourceVersion > kFormatVersion)
        return fail("garment document version " +
                    std::to_string(sourceVersion) +
                    " is newer than supported version " +
                    std::to_string(kFormatVersion));
    GarmentDocument loaded;
    if (const geojson::Value* metadata = documentJsonMember(root,
                                                             "metadata")) {
        if (!metadata->isObject()) return fail("metadata must be an object");
        documentJsonReadString(*metadata, "engineVersion",
                               loaded.engineVersion);
        documentJsonReadString(*metadata, "createdUtc", loaded.createdUtc);
    }
    const geojson::Value* garmentNode = documentJsonMember(root, "garment");
    if (!garmentNode) return fail("garment document missing 'garment' block");
    std::string garmentError;
    if (!loaded.garment.fromJson(*garmentNode, &garmentError))
        return fail("garment: " + garmentError);
    if (const geojson::Value* metadata = documentJsonMember(root,
                                                             "metadata")) {
        std::string id, name;
        if (documentJsonReadString(*metadata, "id", id) && !id.empty() &&
            id != loaded.garment.id)
            return fail("metadata id does not match garment id");
        if (documentJsonReadString(*metadata, "name", name) && !name.empty())
            loaded.garment.name = name;
    }
    if (const geojson::Value* schema = documentJsonMember(root,
                                                          "schemaVersion")) {
        if (documentJsonIsFiniteNumber(*schema)) {
            const uint32_t value =
                static_cast<uint32_t>(std::llround(schema->number));
            if (value != loaded.garment.schemaVersion)
                return fail("document schemaVersion does not match garment");
        }
    }
    if (!loaded.garment.extraFields.isObject()) {
        loaded.garment.extraFields.type = geojson::Value::Type::Object;
    }
    for (const auto& [key, value] : root.object) {
        if (!isKnownRootKey(key))
            documentJsonSetMember(loaded.garment.extraFields, key, value);
    }
    loaded.sourcePath = sourcePath;
    std::string validationError;
    if (!loaded.validate(&validationError))
        return fail(validationError);
    *this = std::move(loaded);
    return true;
}

std::string GarmentDocument::serialize() const {
    JsonWriter writer;
    documentJsonWrite(writer, toJson());
    return writer.str();
}

bool GarmentDocument::deserialize(const std::string& json,
                                  std::string* error) {
    geojson::Value parsed;
    std::string parseError;
    if (!geojson::parse(json, parsed, parseError)) {
        if (error) *error = parseError;
        return false;
    }
    return fromJson(parsed, error);
}

bool GarmentDocument::saveToFile(const std::string& path,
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
                if (error) *error = "cannot open garment file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing garment file: " + path;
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
                if (error) *error = "failed to replace garment file: " +
                                    ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool GarmentDocument::loadFromFile(const std::string& path,
                                   std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open garment file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    GarmentDocument loaded;
    loaded.sourcePath = path;
    std::string parseError;
    if (!loaded.deserialize(contents.str(), &parseError)) {
        if (error) *error = parseError;
        return false;
    }
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}

uint64_t GarmentDocument::contentHash() const {
    return documentJsonHash(toJson());
}
