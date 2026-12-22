#include "src/geometry/materials/TextureSetDocument.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

bool readPath(const geojson::Value& entry, const char* key, std::string& out,
              std::string* error) {
    if (!documentJsonReadString(entry, key, out) || out.empty()) {
        if (error) *error = std::string("texture entry requires string '") + key + "'";
        return false;
    }
    return true;
}

}  // namespace

bool TextureSetDocument::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (formatVersion != kFormatVersion)
        return fail("textures version unsupported");
    if (textures.empty()) return fail("textures must not be empty");
    for (size_t i = 0; i < textures.size(); ++i) {
        const SceneTextureTriple& t = textures[i];
        if (t.albedo.empty() || t.normal.empty() || t.height.empty() ||
            t.rough.empty() || t.ao.empty())
            return fail("textures[" + std::to_string(i) + "] has an empty map path");
    }
    return true;
}

std::string TextureSetDocument::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format"); w.string(kFormatIdentifier);
    w.key("version"); w.number(static_cast<double>(kFormatVersion));
    w.key("metadata");
    w.beginObject();
    w.key("name"); w.string(name);
    if (!description.empty()) {
        w.key("description"); w.string(description);
    }
    w.key("engineVersion"); w.string(engineVersion);
    w.endObject();
    w.key("textures");
    w.beginArray();
    for (const SceneTextureTriple& t : textures) {
        w.beginObject();
        std::string folder = t.albedo;
        const size_t slash = folder.find_last_of('/');
        if (slash != std::string::npos) folder = folder.substr(0, slash);
        const size_t prev = folder.find_last_of('/');
        if (prev != std::string::npos) folder = folder.substr(prev + 1);
        w.key("name"); w.string(folder);
        w.key("albedo"); w.string(t.albedo);
        w.key("normal"); w.string(t.normal);
        w.key("height"); w.string(t.height);
        w.key("roughness"); w.string(t.rough);
        w.key("ao"); w.string(t.ao);
        w.endObject();
    }
    w.endArray();
    w.endObject();
    return w.str();
}

bool TextureSetDocument::deserialize(const std::string& json,
                                     std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "textures root must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized textures format";
        return false;
    }
    double version = kFormatVersion;
    const geojson::Value* versionNode = documentJsonMember(root, "version");
    if (versionNode) {
        if (!documentJsonIsFiniteNumber(*versionNode) ||
            std::floor(versionNode->number) != versionNode->number ||
            versionNode->number < 1.0) {
            if (error) *error = "textures version is invalid";
            return false;
        }
        version = versionNode->number;
    }
    if (version > kFormatVersion) {
        if (error) *error = "textures version " +
                            std::to_string(static_cast<int>(version)) +
                            " is newer than supported (max " +
                            std::to_string(kFormatVersion) + ")";
        return false;
    }
    TextureSetDocument loaded;
    if (const geojson::Value* meta = documentJsonMember(root, "metadata");
        meta && meta->isObject()) {
        documentJsonReadString(*meta, "name", loaded.name);
        documentJsonReadString(*meta, "description", loaded.description);
        documentJsonReadString(*meta, "engineVersion", loaded.engineVersion);
    }
    const geojson::Value* list = documentJsonMember(root, "textures");
    if (!list || !list->isArray()) {
        if (error) *error = "textures: 'textures' must be an array";
        return false;
    }
    for (size_t i = 0; i < list->array.size(); ++i) {
        const geojson::Value& node = list->array[i];
        if (!node.isObject()) {
            if (error) *error = "textures[" + std::to_string(i) + "] must be an object";
            return false;
        }
        SceneTextureTriple triple;
        if (!readPath(node, "albedo", triple.albedo, error) ||
            !readPath(node, "normal", triple.normal, error) ||
            !readPath(node, "height", triple.height, error) ||
            !readPath(node, "roughness", triple.rough, error) ||
            !readPath(node, "ao", triple.ao, error)) {
            if (error) *error = "textures[" + std::to_string(i) + "]: " + *error;
            return false;
        }
        loaded.textures.push_back(std::move(triple));
    }
    if (!loaded.validate(error)) {
        if (error) *error = "textures validation failed: " + *error;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool TextureSetDocument::saveToFile(const std::string& path,
                                    std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open textures file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.put('\n');
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing textures file: " + path;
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
                if (error) *error = "failed to replace textures file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool TextureSetDocument::loadFromFile(const std::string& path,
                                      std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open textures file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    TextureSetDocument loaded;
    if (!loaded.deserialize(contents.str(), error)) return false;
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}

std::string TextureSetDocument::resolvePath(const std::string& configured) {
    namespace fs = std::filesystem;
    if (configured.empty()) return {};
    auto exists = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_regular_file(p, ec) && !ec;
    };
    const fs::path path(configured);
    if (path.is_absolute() || exists(path))
        return path.lexically_normal().generic_string();
    const fs::path candidates[] = {
        fs::path("bin") / path,
        fs::path("..") / path,
        fs::path("..") / fs::path("..") / path,
        fs::path("..") / fs::path("assets") / path.filename(),
        fs::path("..") / fs::path("..") / fs::path("assets") / path.filename(),
    };
    for (const fs::path& candidate : candidates) {
        if (exists(candidate)) return candidate.lexically_normal().generic_string();
    }
    return path.lexically_normal().generic_string();
}
