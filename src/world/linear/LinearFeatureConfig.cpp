#include "src/world/linear/LinearFeatureConfig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>

#include "src/core/io/DocumentJson.hpp"

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

std::uint64_t hashName(const std::string& name) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : name) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ull;
    }
    return hash != 0 ? hash : 1ull;
}

void setNumber(geojson::Value& object, const char* key, double value) {
    geojson::Value number;
    number.type = geojson::Value::Type::Number;
    number.number = value;
    documentJsonSetMember(object, key, std::move(number));
}

void setBool(geojson::Value& object, const char* key, bool value) {
    geojson::Value flag;
    flag.type = geojson::Value::Type::Bool;
    flag.boolean = value;
    documentJsonSetMember(object, key, std::move(flag));
}

void setString(geojson::Value& object, const char* key,
               const std::string& value) {
    geojson::Value text;
    text.type = geojson::Value::Type::String;
    text.string = value;
    documentJsonSetMember(object, key, std::move(text));
}

void setVec2(geojson::Value& object, const char* key, const glm::vec2& v) {
    geojson::Value array;
    array.type = geojson::Value::Type::Array;
    for (int i = 0; i < 2; ++i) {
        geojson::Value number;
        number.type = geojson::Value::Type::Number;
        number.number = i == 0 ? v.x : v.y;
        array.array.push_back(std::move(number));
    }
    documentJsonSetMember(object, key, std::move(array));
}

void setVec3(geojson::Value& object, const char* key, const glm::vec3& v) {
    geojson::Value array;
    array.type = geojson::Value::Type::Array;
    for (float value : {v.x, v.y, v.z}) {
        geojson::Value number;
        number.type = geojson::Value::Type::Number;
        number.number = value;
        array.array.push_back(std::move(number));
    }
    documentJsonSetMember(object, key, std::move(array));
}

void readFloat(const geojson::Value& object, const char* key, float& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<float>(value);
}

void readInt(const geojson::Value& object, const char* key, int& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<int>(std::llround(value));
}

void readUint64(const geojson::Value& object, const char* key,
                std::uint64_t& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value) && value >= 0.0)
        field = static_cast<std::uint64_t>(std::llround(value));
}

void readUint32(const geojson::Value& object, const char* key,
                std::uint32_t& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value) && value >= 0.0)
        field = static_cast<std::uint32_t>(std::llround(value));
}

bool readBool(const geojson::Value& object, const char* key, bool& field) {
    bool value = field;
    if (documentJsonReadBool(object, key, value)) {
        field = value;
        return true;
    }
    return false;
}

bool readVec2(const geojson::Value& object, const char* key, glm::vec2& out) {
    const geojson::Value* array = object.find(key);
    if (!array || !array->isArray() || array->array.size() < 2) return false;
    if (array->array[0].type != geojson::Value::Type::Number ||
        array->array[1].type != geojson::Value::Type::Number) {
        return false;
    }
    out = glm::vec2(static_cast<float>(array->array[0].number),
                    static_cast<float>(array->array[1].number));
    return true;
}

bool readVec3(const geojson::Value& object, const char* key, glm::vec3& out) {
    const geojson::Value* array = object.find(key);
    if (!array || !array->isArray() || array->array.size() < 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (array->array[static_cast<std::size_t>(i)].type !=
            geojson::Value::Type::Number) {
            return false;
        }
    }
    out = glm::vec3(
        static_cast<float>(array->array[0].number),
        static_cast<float>(array->array[1].number),
        static_cast<float>(array->array[2].number));
    return true;
}

geojson::Value styleToJson(const LinearFeatureStyle& style) {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    setNumber(out, "width", style.width);
    setNumber(out, "shoulderWidth", style.shoulderWidth);
    setNumber(out, "shoulderOutwardSlope", style.shoulderOutwardSlope);
    setNumber(out, "cutRunPerRise", style.cutRunPerRise);
    setNumber(out, "fillRunPerRise", style.fillRunPerRise);
    setNumber(out, "maxGrade", style.maxGrade);
    setNumber(out, "maxCutDepth", style.maxCutDepth);
    setNumber(out, "maxFillHeight", style.maxFillHeight);
    setNumber(out, "profileStepMeters", style.profileStepMeters);
    setNumber(out, "profileSmoothPasses", style.profileSmoothPasses);
    setNumber(out, "camber", style.camber);
    setNumber(out, "banking", style.banking);
    setNumber(out, "maxBankingCrossfall", style.maxBankingCrossfall);
    setNumber(out, "terrainAdaptation", style.terrainAdaptation);
    setBool(out, "modifyTerrain", style.modifyTerrain);
    setBool(out, "clearVegetation", style.clearVegetation);
    setNumber(out, "vegetationClearanceMeters",
              style.vegetationClearanceMeters);
    setNumber(out, "vegetationFalloffMeters",
              style.vegetationFalloffMeters);
    setString(out, "surface", linearFeatureSurfaceName(style.surface));
    setNumber(out, "paintMarginMeters", style.paintMarginMeters);
    return out;
}

void styleFromJson(const geojson::Value& node, LinearFeatureStyle& style) {
    if (!node.isObject()) return;
    readFloat(node, "width", style.width);
    readFloat(node, "shoulderWidth", style.shoulderWidth);
    readFloat(node, "shoulderOutwardSlope", style.shoulderOutwardSlope);
    readFloat(node, "cutRunPerRise", style.cutRunPerRise);
    readFloat(node, "fillRunPerRise", style.fillRunPerRise);
    readFloat(node, "maxGrade", style.maxGrade);
    readFloat(node, "maxCutDepth", style.maxCutDepth);
    readFloat(node, "maxFillHeight", style.maxFillHeight);
    readFloat(node, "profileStepMeters", style.profileStepMeters);
    readInt(node, "profileSmoothPasses", style.profileSmoothPasses);
    readFloat(node, "camber", style.camber);
    readFloat(node, "banking", style.banking);
    readFloat(node, "maxBankingCrossfall", style.maxBankingCrossfall);
    readFloat(node, "terrainAdaptation", style.terrainAdaptation);
    readBool(node, "modifyTerrain", style.modifyTerrain);
    readBool(node, "clearVegetation", style.clearVegetation);
    readFloat(node, "vegetationClearanceMeters",
              style.vegetationClearanceMeters);
    readFloat(node, "vegetationFalloffMeters",
              style.vegetationFalloffMeters);
    std::string surfaceName;
    if (documentJsonReadString(node, "surface", surfaceName)) {
        for (int i = 0; i < static_cast<int>(LinearFeatureSurface::Count);
             ++i) {
            const auto surface = static_cast<LinearFeatureSurface>(i);
            if (surfaceName == linearFeatureSurfaceName(surface) ||
                surfaceName == std::string(linearFeatureSurfaceName(surface))) {
                style.surface = surface;
                break;
            }
        }
    }
    readFloat(node, "paintMarginMeters", style.paintMarginMeters);
    style.sanitize();
}

geojson::Value featureToJson(const LinearFeature& feature) {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    setNumber(out, "id", static_cast<double>(feature.id));
    setString(out, "name", feature.name);
    setString(out, "type", linearFeatureTypeName(feature.type));
    setBool(out, "generated", feature.generated);
    setString(out, "surface",
              linearFeatureSurfaceName(feature.style.surface));
    documentJsonSetMember(out, "style", styleToJson(feature.style));
    geojson::Value points;
    points.type = geojson::Value::Type::Array;
    for (const LinearFeatureControlPoint& point : feature.controlPoints) {
        geojson::Value entry;
        entry.type = geojson::Value::Type::Object;
        setVec3(entry, "position", point.position);
        setNumber(entry, "width", point.width);
        setVec3(entry, "up", point.up);
        setBool(entry, "hasElevationConstraint",
                point.hasElevationConstraint);
        setNumber(entry, "elevation", point.elevation);
        points.array.push_back(std::move(entry));
    }
    documentJsonSetMember(out, "controlPoints", std::move(points));
    return out;
}

void featureFromJson(const geojson::Value& node, LinearFeature& feature,
                     std::uint32_t fallbackSeed) {
    if (!node.isObject()) return;
    readUint64(node, "id", feature.id);
    std::string name;
    if (documentJsonReadString(node, "name", name)) feature.name = name;
    std::string typeName;
    if (documentJsonReadString(node, "type", typeName)) {
        for (int i = 0; i < static_cast<int>(LinearFeatureType::Count); ++i) {
            const auto type = static_cast<LinearFeatureType>(i);
            if (typeName == linearFeatureTypeName(type)) {
                feature.type = type;
                feature.style = defaultLinearFeatureStyle(type);
                break;
            }
        }
    }
    readBool(node, "generated", feature.generated);
    if (const geojson::Value* style = node.find("style");
        style && style->isObject()) {
        styleFromJson(*style, feature.style);
    }
    if (const geojson::Value* points = node.find("controlPoints");
        points && points->isArray()) {
        feature.controlPoints.clear();
        for (const geojson::Value& entry : points->array) {
            if (!entry.isObject()) continue;
            LinearFeatureControlPoint point;
            if (!readVec3(entry, "position", point.position)) continue;
            readFloat(entry, "width", point.width);
            readVec3(entry, "up", point.up);
            readBool(entry, "hasElevationConstraint",
                     point.hasElevationConstraint);
            readFloat(entry, "elevation", point.elevation);
            feature.controlPoints.push_back(point);
        }
    }
    if (feature.id == 0) {
        feature.id = hashName(feature.name + ":" +
                              std::to_string(fallbackSeed));
    }
    feature.sanitize();
}

geojson::Value requestToJson(const LinearRouteRequest& request) {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    setNumber(out, "id", static_cast<double>(request.id));
    setString(out, "name", request.name);
    setString(out, "type", linearFeatureTypeName(request.type));
    setVec2(out, "start", request.start);
    setVec2(out, "end", request.end);
    setNumber(out, "seed", static_cast<double>(request.seed));
    setNumber(out, "gridStepMeters", request.gridStepMeters);
    setNumber(out, "searchPaddingMeters", request.searchPaddingMeters);
    setNumber(out, "hardMaxSlope", request.hardMaxSlope);
    setNumber(out, "hardMaxGrade", request.hardMaxGrade);
    setNumber(out, "hardMinElevationAboveWater",
              request.hardMinElevationAboveWater);
    setNumber(out, "slopeWeight", request.slopeWeight);
    setNumber(out, "curvatureWeight", request.curvatureWeight);
    setNumber(out, "ridgeWeight", request.ridgeWeight);
    setNumber(out, "valleyBonus", request.valleyBonus);
    setNumber(out, "geologyWeight", request.geologyWeight);
    setNumber(out, "rockExposureWeight", request.rockExposureWeight);
    setNumber(out, "moistureWeight", request.moistureWeight);
    setNumber(out, "elevationWeight", request.elevationWeight);
    setNumber(out, "corridorWeight", request.corridorWeight);
    setNumber(out, "wetlandWeight", request.wetlandWeight);
    setNumber(out, "floodWeight", request.floodWeight);
    setNumber(out, "waterProximityWeight", request.waterProximityWeight);
    setNumber(out, "channelCrossingWeight", request.channelCrossingWeight);
    setNumber(out, "smoothingPasses", request.smoothingPasses);
    setNumber(out, "simplifyToleranceMeters",
              request.simplifyToleranceMeters);
    return out;
}

void requestFromJson(const geojson::Value& node,
                     LinearRouteRequest& request,
                     std::uint32_t fallbackSeed) {
    if (!node.isObject()) return;
    readUint64(node, "id", request.id);
    std::string name;
    if (documentJsonReadString(node, "name", name)) request.name = name;
    std::string typeName;
    if (documentJsonReadString(node, "type", typeName)) {
        for (int i = 0; i < static_cast<int>(LinearFeatureType::Count); ++i) {
            const auto type = static_cast<LinearFeatureType>(i);
            if (typeName == linearFeatureTypeName(type)) {
                request.type = type;
                break;
            }
        }
    }
    readVec2(node, "start", request.start);
    readVec2(node, "end", request.end);
    readUint32(node, "seed", request.seed);
    readFloat(node, "gridStepMeters", request.gridStepMeters);
    readFloat(node, "searchPaddingMeters", request.searchPaddingMeters);
    readFloat(node, "hardMaxSlope", request.hardMaxSlope);
    readFloat(node, "hardMaxGrade", request.hardMaxGrade);
    readFloat(node, "hardMinElevationAboveWater",
              request.hardMinElevationAboveWater);
    readFloat(node, "slopeWeight", request.slopeWeight);
    readFloat(node, "curvatureWeight", request.curvatureWeight);
    readFloat(node, "ridgeWeight", request.ridgeWeight);
    readFloat(node, "valleyBonus", request.valleyBonus);
    readFloat(node, "geologyWeight", request.geologyWeight);
    readFloat(node, "rockExposureWeight", request.rockExposureWeight);
    readFloat(node, "moistureWeight", request.moistureWeight);
    readFloat(node, "elevationWeight", request.elevationWeight);
    readFloat(node, "corridorWeight", request.corridorWeight);
    readFloat(node, "wetlandWeight", request.wetlandWeight);
    readFloat(node, "floodWeight", request.floodWeight);
    readFloat(node, "waterProximityWeight", request.waterProximityWeight);
    readFloat(node, "channelCrossingWeight", request.channelCrossingWeight);
    readInt(node, "smoothingPasses", request.smoothingPasses);
    readFloat(node, "simplifyToleranceMeters",
              request.simplifyToleranceMeters);
    if (request.id == 0) {
        request.id = hashName(request.name + ":" +
                              std::to_string(fallbackSeed));
    }
    request.sanitize();
}

} // namespace

void LinearFeatureConfig::sanitize() {
    terrainGridStepMeters =
        clampFinite(terrainGridStepMeters, 8.0f, 2.0f, 64.0f);
    paintTileMeters = clampFinite(paintTileMeters, 4.0f, 1.0f, 64.0f);
    std::set<std::uint64_t> ids;
    for (std::size_t i = 0; i < features.size(); ++i) {
        LinearFeature& feature = features[i];
        if (feature.id == 0) {
            feature.id = hashName(feature.name + ":" +
                                  std::to_string(seed) + ":" +
                                  std::to_string(i));
        }
        while (ids.find(feature.id) != ids.end()) ++feature.id;
        ids.insert(feature.id);
        feature.sanitize();
    }
    for (std::size_t i = 0; i < routeRequests.size(); ++i) {
        LinearRouteRequest& request = routeRequests[i];
        if (request.id == 0) {
            request.id = hashName(request.name + ":" +
                                  std::to_string(seed) + ":" +
                                  std::to_string(i));
        }
        while (ids.find(request.id) != ids.end()) ++request.id;
        ids.insert(request.id);
        request.sanitize();
    }
}

void LinearFeatureConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    readBool(node, "enabled", enabled);
    readBool(node, "terrainModificationEnabled", terrainModificationEnabled);
    readBool(node, "vegetationClearanceEnabled", vegetationClearanceEnabled);
    readFloat(node, "terrainGridStepMeters", terrainGridStepMeters);
    readFloat(node, "paintTileMeters", paintTileMeters);
    readUint32(node, "seed", seed);
    if (const geojson::Value* featuresNode = node.find("features");
        featuresNode && featuresNode->isArray()) {
        features.clear();
        for (const geojson::Value& entry : featuresNode->array) {
            LinearFeature feature;
            featureFromJson(entry, feature, seed);
            features.push_back(std::move(feature));
        }
    }
    if (const geojson::Value* requests = node.find("routeRequests");
        requests && requests->isArray()) {
        routeRequests.clear();
        for (const geojson::Value& entry : requests->array) {
            LinearRouteRequest request;
            requestFromJson(entry, request, seed);
            routeRequests.push_back(std::move(request));
        }
    }
    sanitize();
}

geojson::Value LinearFeatureConfig::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    setBool(out, "enabled", enabled);
    setBool(out, "terrainModificationEnabled", terrainModificationEnabled);
    setBool(out, "vegetationClearanceEnabled", vegetationClearanceEnabled);
    setNumber(out, "terrainGridStepMeters", terrainGridStepMeters);
    setNumber(out, "paintTileMeters", paintTileMeters);
    setNumber(out, "seed", static_cast<double>(seed));
    geojson::Value featuresNode;
    featuresNode.type = geojson::Value::Type::Array;
    for (const LinearFeature& feature : features) {
        featuresNode.array.push_back(featureToJson(feature));
    }
    documentJsonSetMember(out, "features", std::move(featuresNode));
    geojson::Value requestsNode;
    requestsNode.type = geojson::Value::Type::Array;
    for (const LinearRouteRequest& request : routeRequests) {
        requestsNode.array.push_back(requestToJson(request));
    }
    documentJsonSetMember(out, "routeRequests", std::move(requestsNode));
    return out;
}
