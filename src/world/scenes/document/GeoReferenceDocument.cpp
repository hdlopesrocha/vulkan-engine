#include "src/world/scenes/document/GeoReferenceDocument.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

bool readNumber(const geojson::Value& root, const char* key, double& out,
                std::string* error) {
    const geojson::Value* value = documentJsonMember(root, key);
    if (!value) {
        if (error) *error = std::string("missing '") + key + "'";
        return false;
    }
    if (!documentJsonIsFiniteNumber(*value)) {
        if (error) *error = std::string("'") + key + "' must be finite";
        return false;
    }
    out = value->number;
    return true;
}

bool readString(const geojson::Value& root, const char* key, std::string& out,
                std::string* error) {
    const geojson::Value* value = documentJsonMember(root, key);
    if (!value) {
        if (error) *error = std::string("missing '") + key + "'";
        return false;
    }
    if (value->type != geojson::Value::Type::String) {
        if (error) *error = std::string("'") + key + "' must be a string";
        return false;
    }
    out = value->string;
    return true;
}

bool finitePositive(double value) {
    return std::isfinite(value) && value > 0.0;
}

}  // namespace

bool GeoReferenceDocument::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (formatVersion != kFormatVersion)
        return fail("georeference version unsupported");
    if (site.empty()) return fail("site is empty");
    if (targetSrs.empty()) return fail("targetSrs is empty");
    if (utmZone <= 0 || utmZone > 60) return fail("utmZone must be in 1..60");
    if (!std::isfinite(centerEasting) || !std::isfinite(centerNorthing))
        return fail("center easting/northing must be finite");
    if (!finitePositive(extentX) || !finitePositive(extentZ) ||
        !finitePositive(pixelSize) || !finitePositive(mapRootSize))
        return fail("extentX/extentZ/pixelSize/mapRootSize must be positive");
    if (!std::isfinite(minElevation) || !std::isfinite(maxElevation) ||
        maxElevation <= minElevation)
        return fail("elevation range is invalid");
    if (!std::isfinite(minY) || !std::isfinite(maxY) || maxY <= minY)
        return fail("vertical range is invalid");
    if (!std::isfinite(waterLevel)) return fail("waterLevel must be finite");
    if (heightmapDirectory.empty()) return fail("heightmapDirectory is empty");
    if (forestData.empty()) return fail("forestData is empty");
    if (waterData.empty()) return fail("waterData is empty");
    const double ocean[] = {oceanHalfExtent, oceanTileSize, oceanDepth,
                            oceanRootSize};
    for (double value : ocean) {
        if (!std::isfinite(value)) return fail("ocean fields must be finite");
    }
    if ((oceanHalfExtent > 0.0 || oceanTileSize > 0.0 ||
         oceanRootSize > 0.0) &&
        (!finitePositive(oceanHalfExtent) || !finitePositive(oceanTileSize) ||
         !finitePositive(oceanRootSize)))
        return fail("ocean slab requires positive halfExtent/tileSize/rootSize");
    return true;
}

std::string GeoReferenceDocument::serialize() const {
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
    w.key("site"); w.string(site);
    w.key("targetSrs"); w.string(targetSrs);
    w.key("utmZone"); w.integer(utmZone);
    w.key("centerEasting"); w.number(centerEasting);
    w.key("centerNorthing"); w.number(centerNorthing);
    w.key("extentX"); w.number(extentX);
    w.key("extentZ"); w.number(extentZ);
    w.key("pixelSize"); w.number(pixelSize);
    w.key("minElevation"); w.number(minElevation);
    w.key("maxElevation"); w.number(maxElevation);
    w.key("minY"); w.number(minY);
    w.key("maxY"); w.number(maxY);
    w.key("mapRootSize"); w.number(mapRootSize);
    w.key("waterLevel"); w.number(waterLevel);
    w.key("heightmapDirectory"); w.string(heightmapDirectory);
    w.key("forestData"); w.string(forestData);
    w.key("waterData"); w.string(waterData);
    if (oceanHalfExtent > 0.0 || oceanTileSize > 0.0 ||
        oceanDepth != 0.0 || oceanRootSize > 0.0) {
        w.key("ocean");
        w.beginObject();
        w.key("halfExtent"); w.number(oceanHalfExtent);
        w.key("tileSize"); w.number(oceanTileSize);
        w.key("depth"); w.number(oceanDepth);
        w.key("rootSize"); w.number(oceanRootSize);
        w.endObject();
    }
    w.endObject();
    return w.str();
}

bool GeoReferenceDocument::deserialize(const std::string& json,
                                       std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "georeference root must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized georeference format";
        return false;
    }
    double version = kFormatVersion;
    if (!readNumber(root, "version", version, error) ||
        std::floor(version) != version || version < 1.0) {
        if (error && error->empty()) *error = "georeference version is invalid";
        return false;
    }
    if (version > kFormatVersion) {
        if (error) *error = "georeference version " +
                            std::to_string(static_cast<int>(version)) +
                            " is newer than supported (max " +
                            std::to_string(kFormatVersion) + ")";
        return false;
    }
    GeoReferenceDocument loaded;
    const geojson::Value* meta = documentJsonMember(root, "metadata");
    if (meta && meta->isObject()) {
        documentJsonReadString(*meta, "name", loaded.name);
        documentJsonReadString(*meta, "description", loaded.description);
        documentJsonReadString(*meta, "engineVersion", loaded.engineVersion);
    }
    if (!readString(root, "site", loaded.site, error) ||
        !readString(root, "targetSrs", loaded.targetSrs, error) ||
        !readNumber(root, "centerEasting", loaded.centerEasting, error) ||
        !readNumber(root, "centerNorthing", loaded.centerNorthing, error) ||
        !readNumber(root, "extentX", loaded.extentX, error) ||
        !readNumber(root, "extentZ", loaded.extentZ, error) ||
        !readNumber(root, "pixelSize", loaded.pixelSize, error) ||
        !readNumber(root, "minElevation", loaded.minElevation, error) ||
        !readNumber(root, "maxElevation", loaded.maxElevation, error) ||
        !readNumber(root, "minY", loaded.minY, error) ||
        !readNumber(root, "maxY", loaded.maxY, error) ||
        !readNumber(root, "mapRootSize", loaded.mapRootSize, error) ||
        !readNumber(root, "waterLevel", loaded.waterLevel, error) ||
        !readString(root, "heightmapDirectory", loaded.heightmapDirectory, error) ||
        !readString(root, "forestData", loaded.forestData, error) ||
        !readString(root, "waterData", loaded.waterData, error)) {
        if (error && !error->empty()) *error = "georeference: " + *error;
        return false;
    }
    if (const geojson::Value* utm = documentJsonMember(root, "utmZone")) {
        if (!documentJsonIsFiniteNumber(*utm) ||
            std::floor(utm->number) != utm->number ||
            utm->number < 1.0 || utm->number > 60.0) {
            if (error) *error = "georeference: utmZone must be an integer 1..60";
            return false;
        }
        loaded.utmZone = static_cast<int>(utm->number);
    } else {
        if (error) *error = "georeference: missing 'utmZone'";
        return false;
    }
    if (const geojson::Value* ocean = documentJsonMember(root, "ocean")) {
        if (!ocean->isObject()) {
            if (error) *error = "georeference: ocean must be an object";
            return false;
        }
        double number = 0.0;
        if (!readNumber(*ocean, "halfExtent", number, error)) return false;
        loaded.oceanHalfExtent = number;
        if (!readNumber(*ocean, "tileSize", number, error)) return false;
        loaded.oceanTileSize = number;
        if (!readNumber(*ocean, "depth", number, error)) return false;
        loaded.oceanDepth = number;
        if (!readNumber(*ocean, "rootSize", number, error)) return false;
        loaded.oceanRootSize = number;
    }
    if (!loaded.validate(error)) {
        if (error) *error = "georeference validation failed: " + *error;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool GeoReferenceDocument::saveToFile(const std::string& path,
                                      std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open georeference file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.put('\n');
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing georeference file: " + path;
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
                if (error) *error = "failed to replace georeference file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool GeoReferenceDocument::loadFromFile(const std::string& path,
                                        std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open georeference file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    GeoReferenceDocument loaded;
    if (!loaded.deserialize(contents.str(), error)) return false;
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}

std::string GeoReferenceDocument::resolvePath(const std::string& configured,
                                              const std::string& ownerDocumentPath) {
    namespace fs = std::filesystem;
    if (configured.empty()) return {};
    auto exists = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_regular_file(p, ec) && !ec;
    };
    fs::path configuredPath(configured);
    if (configuredPath.is_absolute()) return configuredPath.lexically_normal().generic_string();
    if (exists(configuredPath))
        return configuredPath.lexically_normal().generic_string();
    if (!ownerDocumentPath.empty()) {
        const fs::path ownerDir = fs::path(ownerDocumentPath).parent_path();
        if (!ownerDir.empty()) {
            const fs::path relative = ownerDir / configuredPath;
            if (exists(relative)) return relative.lexically_normal().generic_string();
        }
    }
    const std::vector<fs::path> candidates = {
        fs::path("assets") / configuredPath,
        fs::path("bin") / configuredPath,
        fs::path("..") / fs::path("assets") / configuredPath,
        fs::path("..") / fs::path("..") / fs::path("assets") / configuredPath,
    };
    for (const fs::path& candidate : candidates) {
        if (exists(candidate)) return candidate.lexically_normal().generic_string();
    }
    return configuredPath.lexically_normal().generic_string();
}
