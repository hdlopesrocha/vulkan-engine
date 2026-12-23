#include "src/world/scenes/MadeiraCinematicRiver.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/geodata/UtmProjection.hpp"
#include "src/world/scenes/document/GeoReferenceDocument.hpp"

namespace {

bool projectPosition(const geojson::Value& position, const GeoReferenceDocument& geo,
                     glm::vec2& out) {
    if (!position.isArray() || position.array.size() < 2) return false;
    const geojson::Value& lon = position.array[0];
    const geojson::Value& lat = position.array[1];
    if (lon.type != geojson::Value::Type::Number ||
        lat.type != geojson::Value::Type::Number) {
        return false;
    }
    const glm::dvec2 projected = utm::forward(lat.number, lon.number, geo.utmZone);
    out = glm::vec2(static_cast<float>(projected.x - geo.centerEasting),
                    static_cast<float>(geo.centerNorthing - projected.y));
    return std::isfinite(out.x) && std::isfinite(out.y);
}

bool readLine(const geojson::Value& coordinates, const GeoReferenceDocument& geo,
              std::vector<glm::vec2>& line) {
    line.clear();
    if (!coordinates.isArray()) return false;
    line.reserve(coordinates.array.size());
    for (const geojson::Value& position : coordinates.array) {
        glm::vec2 point(0.0f);
        if (!projectPosition(position, geo, point)) continue;
        line.push_back(point);
    }
    return line.size() >= 2;
}

float lineLength(const std::vector<glm::vec2>& points) {
    float length = 0.0f;
    for (size_t i = 0; i + 1 < points.size(); ++i)
        length += glm::distance(points[i], points[i + 1]);
    return length;
}

} // namespace

std::string MadeiraCinematicRiver::resolveDataPath(const std::string& configured) {
    if (configured.empty()) return {};
    namespace fs = std::filesystem;
    auto exists = [](const fs::path& path) {
        std::error_code error;
        return fs::is_regular_file(path, error) && !error;
    };
    const fs::path raw(configured);
    if (raw.is_absolute()) return raw.lexically_normal().generic_string();
    const fs::path candidates[] = {
        raw,
        fs::path("..") / raw,
        fs::path("../..") / raw,
        fs::path("assets") / raw,
        fs::path("../assets") / raw,
        fs::path("../../assets") / raw,
        fs::path("bin/assets") / raw,
    };
    for (const fs::path& candidate : candidates) {
        if (exists(candidate)) return candidate.lexically_normal().generic_string();
    }
    return raw.lexically_normal().generic_string();
}

bool MadeiraCinematicRiver::loadWorldPolyline(
    const GeoReferenceDocument& geo, const std::string& featureName,
    const std::string& waterDataPath, std::vector<glm::vec2>& outWorldXZ,
    std::string* error) {
    outWorldXZ.clear();
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (geo.utmZone <= 0 || geo.utmZone > 60)
        return fail("georeference has no valid UTM zone");
    if (featureName.empty()) return fail("featureName is empty");
    const std::string configured =
        waterDataPath.empty() ? geo.waterData : waterDataPath;
    const std::string path = resolveDataPath(configured);
    geojson::Value root;
    std::string parseError;
    if (!geojson::parseFile(path, root, parseError))
        return fail("cannot parse water GeoJSON '" + path + "': " + parseError);
    const geojson::Value* features = root.find("features");
    if (!features || !features->isArray())
        return fail("water GeoJSON '" + path + "' has no features array");

    std::vector<glm::vec2> best;
    float bestLength = -1.0f;
    for (const geojson::Value& feature : features->array) {
        if (!feature.isObject()) continue;
        const geojson::Value* properties = feature.find("properties");
        const geojson::Value* geometry = feature.find("geometry");
        if (!properties || !geometry) continue;
        const geojson::Value* name = properties->find("name");
        if (!name) continue;
        const std::string* nameText = name->asString();
        if (!nameText || *nameText != featureName) continue;
        bool isWaterway = false;
        if (const geojson::Value* waterway = properties->find("waterway")) {
            const std::string* kind = waterway->asString();
            isWaterway = kind != nullptr &&
                         (*kind == "river" || *kind == "stream" ||
                          *kind == "canal");
        }
        if (!isWaterway) continue;
        const geojson::Value* geometryType = geometry->find("type");
        const geojson::Value* coordinates = geometry->find("coordinates");
        if (!geometryType || !coordinates) continue;
        const std::string* type = geometryType->asString();
        if (!type) continue;
        if (*type == "LineString") {
            std::vector<glm::vec2> line;
            if (readLine(*coordinates, geo, line)) {
                const float length = lineLength(line);
                if (length > bestLength) {
                    bestLength = length;
                    best = std::move(line);
                }
            }
        } else if (*type == "MultiLineString" && coordinates->isArray()) {
            for (const geojson::Value& part : coordinates->array) {
                std::vector<glm::vec2> line;
                if (!readLine(part, geo, line)) continue;
                const float length = lineLength(line);
                if (length > bestLength) {
                    bestLength = length;
                    best = std::move(line);
                }
            }
        }
    }
    if (best.size() < 2)
        return fail("waterway '" + featureName + "' not found in '" + path + "'");
    outWorldXZ = std::move(best);
    return true;
}

float MadeiraCinematicRiver::polylineLength(
    const std::vector<glm::vec2>& points) {
    return lineLength(points);
}

bool MadeiraCinematicRiver::samplePolyline(
    const std::vector<glm::vec2>& points, float distanceAlong,
    glm::vec2& outPoint, glm::vec2& outTangent) {
    if (points.empty()) return false;
    if (points.size() == 1) {
        outPoint = points.front();
        outTangent = glm::vec2(0.0f, 1.0f);
        return true;
    }
    const float clamped = std::max(0.0f, distanceAlong);
    float travelled = 0.0f;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const glm::vec2 delta = points[i + 1] - points[i];
        const float segment = glm::length(delta);
        if (segment <= 1.0e-5f) continue;
        if (travelled + segment >= clamped || i + 2 == points.size()) {
            const float u = std::clamp((clamped - travelled) / segment, 0.0f, 1.0f);
            outPoint = points[i] + delta * u;
            outTangent = delta / segment;
            return true;
        }
        travelled += segment;
    }
    outPoint = points.back();
    outTangent = glm::normalize(points.back() - points.front());
    return true;
}
