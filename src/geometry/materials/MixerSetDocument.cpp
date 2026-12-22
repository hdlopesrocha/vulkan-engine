#include "src/geometry/materials/MixerSetDocument.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

bool readUInt(const geojson::Value& object, const char* key, uint32_t& out,
              std::string* error) {
    const geojson::Value* node = documentJsonMember(object, key);
    if (!node) {
        if (error) *error = std::string("missing '") + key + "'";
        return false;
    }
    if (!documentJsonIsFiniteNumber(*node) || node->number < 0.0 ||
        std::floor(node->number) != node->number ||
        node->number > 4294967295.0) {
        if (error) *error = std::string("'") + key + "' must be a uint32";
        return false;
    }
    out = static_cast<uint32_t>(node->number);
    return true;
}

bool readFloat(const geojson::Value& object, const char* key, float& out,
               std::string* error) {
    const geojson::Value* node = documentJsonMember(object, key);
    if (!node) {
        if (error) *error = std::string("missing '") + key + "'";
        return false;
    }
    if (!documentJsonIsFiniteNumber(*node)) {
        if (error) *error = std::string("'") + key + "' must be finite";
        return false;
    }
    out = static_cast<float>(node->number);
    return true;
}

}  // namespace

bool MixerSetDocument::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (formatVersion != kFormatVersion)
        return fail("mixers version unsupported");
    if (mixers.empty()) return fail("mixers must not be empty");
    for (size_t i = 0; i < mixers.size(); ++i) {
        const SceneMixerDesc& m = mixers[i];
        if (!std::isfinite(m.perlinScale) || m.perlinScale <= 0.0f ||
            !std::isfinite(m.perlinOctaves) || m.perlinOctaves <= 0.0f ||
            !std::isfinite(m.perlinPersistence) ||
            !std::isfinite(m.perlinLacunarity) ||
            !std::isfinite(m.perlinBrightness) ||
            !std::isfinite(m.perlinContrast) ||
            !std::isfinite(m.perlinTime))
            return fail("mixers[" + std::to_string(i) + "] has invalid numbers");
    }
    return true;
}

std::string MixerSetDocument::serialize() const {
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
    w.key("mixers");
    w.beginArray();
    for (const SceneMixerDesc& m : mixers) {
        w.beginObject();
        w.key("target"); w.integer(static_cast<long long>(m.target));
        w.key("primary"); w.integer(static_cast<long long>(m.primary));
        w.key("secondary"); w.integer(static_cast<long long>(m.secondary));
        w.key("perlinScale"); w.number(m.perlinScale);
        w.key("perlinOctaves"); w.number(m.perlinOctaves);
        w.key("perlinPersistence"); w.number(m.perlinPersistence);
        w.key("perlinLacunarity"); w.number(m.perlinLacunarity);
        w.key("perlinBrightness"); w.number(m.perlinBrightness);
        w.key("perlinContrast"); w.number(m.perlinContrast);
        w.key("perlinSeed"); w.integer(static_cast<long long>(m.perlinSeed));
        w.key("perlinTime"); w.number(m.perlinTime);
        w.endObject();
    }
    w.endArray();
    w.endObject();
    return w.str();
}

bool MixerSetDocument::deserialize(const std::string& json,
                                   std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "mixers root must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized mixers format";
        return false;
    }
    double version = kFormatVersion;
    if (const geojson::Value* versionNode = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*versionNode) ||
            std::floor(versionNode->number) != versionNode->number ||
            versionNode->number < 1.0) {
            if (error) *error = "mixers version is invalid";
            return false;
        }
        version = versionNode->number;
    }
    if (version > kFormatVersion) {
        if (error) *error = "mixers version " +
                            std::to_string(static_cast<int>(version)) +
                            " is newer than supported (max " +
                            std::to_string(kFormatVersion) + ")";
        return false;
    }
    MixerSetDocument loaded;
    if (const geojson::Value* meta = documentJsonMember(root, "metadata");
        meta && meta->isObject()) {
        documentJsonReadString(*meta, "name", loaded.name);
        documentJsonReadString(*meta, "description", loaded.description);
        documentJsonReadString(*meta, "engineVersion", loaded.engineVersion);
    }
    const geojson::Value* list = documentJsonMember(root, "mixers");
    if (!list || !list->isArray()) {
        if (error) *error = "mixers: 'mixers' must be an array";
        return false;
    }
    for (size_t i = 0; i < list->array.size(); ++i) {
        const geojson::Value& node = list->array[i];
        if (!node.isObject()) {
            if (error) *error = "mixers[" + std::to_string(i) + "] must be an object";
            return false;
        }
        SceneMixerDesc m;
        std::string fieldError;
        if (!readUInt(node, "target", m.target, &fieldError) ||
            !readUInt(node, "primary", m.primary, &fieldError) ||
            !readUInt(node, "secondary", m.secondary, &fieldError) ||
            !readFloat(node, "perlinScale", m.perlinScale, &fieldError) ||
            !readFloat(node, "perlinOctaves", m.perlinOctaves, &fieldError) ||
            !readFloat(node, "perlinPersistence", m.perlinPersistence, &fieldError) ||
            !readFloat(node, "perlinLacunarity", m.perlinLacunarity, &fieldError) ||
            !readFloat(node, "perlinBrightness", m.perlinBrightness, &fieldError) ||
            !readFloat(node, "perlinContrast", m.perlinContrast, &fieldError) ||
            !readUInt(node, "perlinSeed", m.perlinSeed, &fieldError) ||
            !readFloat(node, "perlinTime", m.perlinTime, &fieldError)) {
            if (error) *error = "mixers[" + std::to_string(i) + "]: " + fieldError;
            return false;
        }
        loaded.mixers.push_back(m);
    }
    if (!loaded.validate(error)) {
        if (error) *error = "mixers validation failed: " + *error;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool MixerSetDocument::saveToFile(const std::string& path,
                                  std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open mixers file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.put('\n');
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing mixers file: " + path;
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
                if (error) *error = "failed to replace mixers file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool MixerSetDocument::loadFromFile(const std::string& path,
                                    std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open mixers file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    MixerSetDocument loaded;
    if (!loaded.deserialize(contents.str(), error)) return false;
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}

std::string MixerSetDocument::resolvePath(const std::string& configured) {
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
