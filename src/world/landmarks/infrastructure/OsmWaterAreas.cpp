#include "src/world/landmarks/infrastructure/OsmWaterAreas.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <span>
#include <utility>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/geodata/UtmProjection.hpp"

namespace {

using WorldRing = std::vector<glm::vec2>;

constexpr float kMinLakeAreaKm2 = 0.002f;
constexpr float kMinRiverLengthKm = 0.30f;
// Typical OSM channel widths in metres. The previous 400/300/350 m defaults
// existed to keep the WaterMask visible at 125/200 m terrain leaves; the
// 8 m stamp lattice in InlandWaterStamp now resolves a real channel and adds
// its visibility radius on top, so the base width stays realistic.
constexpr float kDefaultRiverWidth = 16.0f;
constexpr float kDefaultStreamWidth = 6.0f;
constexpr float kDefaultCanalWidth = 5.0f;

float ringArea(const WorldRing &ring) {
    double twice = 0.0;
    for (size_t i = 0; i < ring.size(); ++i) {
        const glm::vec2 &a = ring[i];
        const glm::vec2 &b = ring[(i + 1) % ring.size()];
        twice += static_cast<double>(a.x) * static_cast<double>(b.y) -
                 static_cast<double>(b.x) * static_cast<double>(a.y);
    }
    return static_cast<float>(std::abs(twice) * 0.5);
}

glm::vec2 ringCenter(const WorldRing &ring) {
    glm::dvec2 sum(0.0);
    for (const glm::vec2 &p : ring) sum += glm::dvec2(p);
    return ring.empty() ? glm::vec2(0.0f)
                        : glm::vec2(sum / static_cast<double>(ring.size()));
}

float lineLength(const WorldRing &line) {
    float length = 0.0f;
    for (size_t i = 0; i + 1 < line.size(); ++i)
        length += glm::distance(line[i], line[i + 1]);
    return length;
}

float parseWidth(const std::string *text) {
    if (text == nullptr || text->empty()) return 0.0f;
    char *end = nullptr;
    const float value = std::strtof(text->c_str(), &end);
    return (end != text->c_str() && value > 0.0f) ? value : 0.0f;
}

}  // namespace

std::string OsmWaterAreas::resolveDataPath(const std::string &relativePath) {
    const std::array<std::string, 3> candidates = {
        relativePath,
        "../" + relativePath,
        "../../" + relativePath,
    };
    for (const std::string &candidate : candidates) {
        std::ifstream probe(candidate, std::ios::binary);
        if (probe.good()) return candidate;
    }
    return relativePath;
}

OsmWaterAreas::OsmWaterAreas(ExtractSite site,
                             const HeightFieldSurface &height, float cellSize,
                             float minInlandHeight)
    : site_(std::move(site)),
      height_(height),
      minInlandHeight_(std::max(minInlandHeight, 0.0f)),
      mask_(glm::vec2(-site_.halfExtentX, -site_.halfExtentZ),
            glm::vec2(site_.halfExtentX, site_.halfExtentZ), cellSize) {}

void OsmWaterAreas::forEachLake(const LakeFn &fn) const {
    for (const Feature &feature : features_) {
        if (feature.lake)
            fn(std::span<const glm::vec2>(feature.points.data(),
                                          feature.points.size()));
    }
}

void OsmWaterAreas::forEachRiver(const RiverFn &fn) const {
    for (const Feature &feature : features_) {
        if (!feature.lake)
            fn(std::span<const glm::vec2>(feature.points.data(),
                                          feature.points.size()),
               feature.width);
    }
}

bool OsmWaterAreas::load(const std::string &path, std::string &error) {
    error.clear();
    stats_ = Stats{};

    geojson::Value root;
    if (!geojson::parseFile(path, root, error)) {
        error += " (run scripts/fetch_osm_water.py; assets/osm/ is staged to bin/)";
        return false;
    }
    const geojson::Value *features = root.find("features");
    if (!features || features->type != geojson::Value::Type::Array) {
        error = path + " has no GeoJSON features array";
        return false;
    }

    const auto project = [&](const geojson::Value &position, glm::vec2 &out) {
        if (position.type != geojson::Value::Type::Array ||
            position.array.size() < 2)
            return false;
        if (position.array[0].type != geojson::Value::Type::Number ||
            position.array[1].type != geojson::Value::Type::Number)
            return false;
        const glm::dvec2 projected = utm::forward(
            position.array[1].number, position.array[0].number, site_.utmZone);
        out = glm::vec2(
            static_cast<float>(projected.x - site_.centerEasting),
            static_cast<float>(site_.centerNorthing - projected.y));
        return true;
    };

    const auto readRing = [&](const geojson::Value &coordinates,
                              WorldRing &ring) {
        ring.clear();
        if (coordinates.type != geojson::Value::Type::Array) return false;
        ring.reserve(coordinates.array.size());
        for (const geojson::Value &position : coordinates.array) {
            glm::vec2 point(0.0f);
            if (project(position, point)) ring.push_back(point);
        }
        if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();
        return ring.size() >= 3;
    };

    const auto readLine = [&](const geojson::Value &coordinates,
                              WorldRing &line) {
        line.clear();
        if (coordinates.type != geojson::Value::Type::Array) return false;
        line.reserve(coordinates.array.size());
        for (const geojson::Value &position : coordinates.array) {
            glm::vec2 point(0.0f);
            if (project(position, point)) line.push_back(point);
        }
        return line.size() >= 2;
    };

    const auto addLake = [&](const WorldRing &ring) {
        const float areaKm2 = ringArea(ring) * 1.0e-6f;
        if (areaKm2 < kMinLakeAreaKm2) return;
        const glm::vec2 center = ringCenter(ring);
        if (height_.sampleColumn(center.x, center.y).height <=
            minInlandHeight_)
            return;
        mask_.addPolygon(std::span<const glm::vec2>(ring.data(), ring.size()));
        features_.push_back({true, ring, 0.0f});
        stats_.lakeAreaKm2 += areaKm2;
        stats_.polygons += 1;
        stats_.points += ring.size();
    };

    for (const geojson::Value &feature : features->array) {
        const geojson::Value *properties = feature.find("properties");
        const geojson::Value *geometry = feature.find("geometry");
        if (properties == nullptr || geometry == nullptr) continue;
        const geojson::Value *typeValue = geometry->find("type");
        const geojson::Value *coordinates = geometry->find("coordinates");
        const std::string *type = typeValue ? typeValue->asString() : nullptr;
        if (type == nullptr || coordinates == nullptr) continue;

        const geojson::Value *waterway = properties->find("waterway");
        const std::string *waterwayName =
            waterway ? waterway->asString() : nullptr;
        const bool isLine = waterwayName != nullptr &&
                            (*waterwayName == "river" ||
                             *waterwayName == "stream" ||
                             *waterwayName == "canal");

        bool added = false;
        if (*type == "LineString") {
            if (!isLine) continue;
            WorldRing line;
            if (!readLine(*coordinates, line)) continue;
            const float lengthKm = lineLength(line) * 1.0e-3f;
            if (lengthKm < kMinRiverLengthKm) continue;
            float maxHeight = -1.0e30f;
            for (const glm::vec2 &p : line)
                maxHeight = std::max(
                    maxHeight, height_.sampleColumn(p.x, p.y).height);
            if (maxHeight <= minInlandHeight_) continue;

            float width = kDefaultStreamWidth;
            if (*waterwayName == "river") width = kDefaultRiverWidth;
            else if (*waterwayName == "canal") width = kDefaultCanalWidth;
            width = std::max(width, parseWidth(
                [&]() -> const std::string * {
                    const geojson::Value *v = properties->find("width");
                    return v ? v->asString() : nullptr;
                }()));
            width = std::clamp(width, 1.0f, 120.0f);
            mask_.addCorridor(
                std::span<const glm::vec2>(line.data(), line.size()), width);
            features_.push_back({false, line, width});
            stats_.riverLengthKm += lengthKm;
            stats_.corridors += 1;
            stats_.points += line.size();
            added = true;
        } else if (*type == "Polygon" || *type == "MultiPolygon") {
            WorldRing ring;
            const size_t before = stats_.polygons;
            const auto addPolygon = [&](const geojson::Value &polygon) {
                if (polygon.type != geojson::Value::Type::Array ||
                    polygon.array.empty())
                    return;
                // Outer ring only: the union mask does not model lake holes.
                if (readRing(polygon.array.front(), ring)) addLake(ring);
            };
            if (*type == "Polygon") {
                // Polygon coordinates are an array of rings.
                if (coordinates->type == geojson::Value::Type::Array &&
                    !coordinates->array.empty() &&
                    readRing(coordinates->array.front(), ring))
                    addLake(ring);
            } else {
                for (const geojson::Value &polygon : coordinates->array)
                    addPolygon(polygon);
            }
            added = stats_.polygons > before;
        }
        if (added) stats_.features += 1;
    }

    mask_.build();
    stats_.coverage = mask_.coverage();
    if (mask_.empty()) {
        error = path + " contains no inland water above " +
                std::to_string(minInlandHeight_) + " m";
        return false;
    }
    return true;
}
