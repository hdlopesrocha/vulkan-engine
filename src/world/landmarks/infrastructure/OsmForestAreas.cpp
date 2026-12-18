#include "src/world/landmarks/infrastructure/OsmForestAreas.hpp"

#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <span>
#include <utility>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/geodata/UtmProjection.hpp"

namespace {

// One GeoJSON ring, in scene metres.
using WorldRing = std::vector<glm::vec2>;

// Projected ring area (shoelace) in square metres, for the loader stats.
double ringArea(const WorldRing &ring) {
    double twice = 0.0;
    for (size_t i = 0; i < ring.size(); ++i) {
        const glm::vec2 &a = ring[i];
        const glm::vec2 &b = ring[(i + 1) % ring.size()];
        twice += static_cast<double>(a.x) * static_cast<double>(b.y) -
                 static_cast<double>(b.x) * static_cast<double>(a.y);
    }
    return std::abs(twice) * 0.5;
}

}  // namespace

std::string OsmForestAreas::resolveDataPath(const std::string &relativePath) {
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

OsmForestAreas::OsmForestAreas(ExtractSite site, float cellSize)
    : site_(std::move(site)),
      mask_(glm::vec2(-site_.halfExtentX, -site_.halfExtentZ),
            glm::vec2(site_.halfExtentX, site_.halfExtentZ), cellSize) {}

bool OsmForestAreas::load(const std::string &path, std::string &error) {
    error.clear();
    stats_ = Stats{};

    geojson::Value root;
    if (!geojson::parseFile(path, root, error)) {
        error += " (run scripts/fetch_osm_forest.py; assets/osm/ is staged to bin/)";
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

    // Reads one ring array and stores it in `ring`. Returns false for rings
    // that do not describe an area.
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

    for (const geojson::Value &feature : features->array) {
        const geojson::Value *properties = feature.find("properties");
        if (properties == nullptr) continue;
        const auto tagIs = [&](const char *key, const char *expected) {
            const geojson::Value *value = properties->find(key);
            const std::string *text = value ? value->asString() : nullptr;
            return text != nullptr && *text == expected;
        };
        if (!tagIs("landuse", "forest") && !tagIs("natural", "wood")) continue;

        const geojson::Value *geometry = feature.find("geometry");
        if (geometry == nullptr) continue;
        const geojson::Value *typeValue = geometry->find("type");
        const geojson::Value *coordinates = geometry->find("coordinates");
        const std::string *type = typeValue ? typeValue->asString() : nullptr;
        if (type == nullptr || coordinates == nullptr) continue;

        WorldRing ring;
        bool added = false;
        // `outer` selects the ring that contributes to the area statistic;
        // inner rings are clearings and are still added to the mask.
        const auto addPolygon = [&](const geojson::Value &ringArray) {
            if (ringArray.type != geojson::Value::Type::Array) return;
            bool outer = true;
            for (const geojson::Value &ringValue : ringArray.array) {
                const bool contributes = outer;
                outer = false;
                if (!readRing(ringValue, ring)) continue;
                stats_.points += ring.size();
                if (contributes) stats_.areaKm2 += ringArea(ring) * 1e-6;
                mask_.addRing(
                    std::span<const glm::vec2>(ring.data(), ring.size()));
                stats_.rings += 1;
                added = true;
            }
        };

        if (*type == "Polygon") {
            addPolygon(*coordinates);
        } else if (*type == "MultiPolygon") {
            for (const geojson::Value &polygon : coordinates->array)
                addPolygon(polygon);
        }
        if (added) stats_.features += 1;
    }

    mask_.build();
    stats_.coverage = mask_.coverage();
    if (mask_.cellCount() == 0) {
        error = path + " contains no forest polygons";
        return false;
    }
    return true;
}
