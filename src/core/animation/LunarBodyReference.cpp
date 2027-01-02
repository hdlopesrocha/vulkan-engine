#include "src/core/animation/LunarBodyReference.hpp"

#include <cmath>
#include <limits>

#include "src/core/io/JsonWriter.hpp"

namespace {

bool readNumber(const geojson::Value& node, const char* key, double& out) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number ||
        !std::isfinite(v->number))
        return false;
    out = v->number;
    return true;
}

bool readString(const geojson::Value& node, const char* key, std::string& out) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::String) return false;
    out = v->string;
    return true;
}

bool containsGeometryKey(const geojson::Value& node) {
    static const char* forbidden[] = {
        "octree", "octreeNode", "nodes", "gpuBuffers", "buffers", "sdf",
        "sdfCorners", "chunks", "chunkPayloads", "triangles", "mesh",
        "marchingCubes", "surfaceNets", "dualContouring"};
    for (const char* key : forbidden) {
        if (node.find(key) != nullptr) return true;
    }
    return false;
}

} // namespace

bool LunarBodyReference::isValid(std::string* error) const {
    auto fail = [&](const char* message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (persistentBodyId.empty() || persistentBodyId.size() > 128)
        return fail("lunar persistent body id is empty or too long");
    if (body != PlanetaryBodyId::Moon)
        return fail("lunar body reference must identify the Moon");
    if (!std::isfinite(radiusMeters) ||
        std::fabs(radiusMeters - kMoonPhysicalRadiusMeters) > 1.0)
        return fail("lunar body radius must match 1737.4 km");
    if (largeCraterCount < 0 || largeCraterCount > 64 ||
        mediumCraterCount < 0 || mediumCraterCount > 256 ||
        smallCraterCount < 0 || smallCraterCount > 512)
        return fail("lunar terrain crater counts are out of range");
    if (!std::isfinite(baseReliefScale) || baseReliefScale <= 0.0f ||
        baseReliefScale > 8.0f || !std::isfinite(roughReliefScale) ||
        roughReliefScale <= 0.0f || roughReliefScale > 8.0f)
        return fail("lunar terrain relief scales are out of range");
    if (!std::isfinite(globalCellSizeMeters) ||
        !std::isfinite(regionalCellSizeMeters) ||
        !std::isfinite(localCellSizeMeters) ||
        !std::isfinite(maximumCellSizeMeters) ||
        !(globalCellSizeMeters > regionalCellSizeMeters &&
          regionalCellSizeMeters > localCellSizeMeters &&
          localCellSizeMeters > maximumCellSizeMeters) ||
        maximumCellSizeMeters <= 0.0f)
        return fail("lunar LOD cell sizes are invalid");
    if (!startCoordinate.isValid())
        return fail("lunar starting coordinate is invalid");
    if (std::fabs(startCoordinate.planetRadiusMeters - radiusMeters) > 1.0)
        return fail("lunar starting coordinate must use the lunar radius");
    if (error != nullptr) error->clear();
    return true;
}

void LunarBodyReference::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("version"); w.integer(1);
    w.key("enabled"); w.boolean(enabled);
    w.key("body"); w.string(planetaryBodyIdName(body));
    w.key("persistentBodyId"); w.string(persistentBodyId);
    w.key("radiusMeters"); w.number(radiusMeters);
    w.key("terrainSeed"); w.number(static_cast<double>(terrainSeed));
    w.key("largeCraterCount"); w.integer(largeCraterCount);
    w.key("mediumCraterCount"); w.integer(mediumCraterCount);
    w.key("smallCraterCount"); w.integer(smallCraterCount);
    w.key("baseReliefScale"); w.number(baseReliefScale);
    w.key("roughReliefScale"); w.number(roughReliefScale);
    w.key("globalCellSizeMeters"); w.number(globalCellSizeMeters);
    w.key("regionalCellSizeMeters"); w.number(regionalCellSizeMeters);
    w.key("localCellSizeMeters"); w.number(localCellSizeMeters);
    w.key("maximumCellSizeMeters"); w.number(maximumCellSizeMeters);
    w.key("startCoordinate");
    w.beginObject();
    w.key("latitudeDeg"); w.number(startCoordinate.latitudeDeg);
    w.key("longitudeDeg"); w.number(startCoordinate.longitudeDeg);
    w.key("elevationMeters"); w.number(startCoordinate.elevationMeters);
    w.key("planetRadiusMeters"); w.number(startCoordinate.planetRadiusMeters);
    w.endObject();
    w.endObject();
}

bool LunarBodyReference::readJson(const geojson::Value& node,
                                  LunarBodyReference& out,
                                  std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("lunarBody must be an object");
    if (containsGeometryKey(node))
        return fail("lunarBody must not serialize octree/GPU geometry state");
    if (const auto* version = node.find("version")) {
        if (version->type != geojson::Value::Type::Number ||
            static_cast<int>(std::llround(version->number)) != 1)
            return fail("unsupported lunarBody version");
    }
    LunarBodyReference parsed;
    if (const auto* v = node.find("enabled")) {
        if (v->type != geojson::Value::Type::Bool)
            return fail("lunarBody.enabled must be a boolean");
        parsed.enabled = v->boolean;
    }
    const auto* bodyNode = node.find("body");
    if (!bodyNode || bodyNode->type != geojson::Value::Type::String ||
        !planetaryBodyIdFromName(bodyNode->string.c_str(), parsed.body))
        return fail("lunarBody.body must be a valid body id");
    if (!readString(node, "persistentBodyId", parsed.persistentBodyId))
        return fail("lunarBody.persistentBodyId is missing");
    if (!readNumber(node, "radiusMeters", parsed.radiusMeters))
        return fail("lunarBody.radiusMeters is missing or invalid");
    double seedNumber = 0.0;
    if (!readNumber(node, "terrainSeed", seedNumber) || seedNumber < 0.0 ||
        seedNumber > 9007199254740992.0)
        return fail("lunarBody.terrainSeed is missing or invalid");
    parsed.terrainSeed = static_cast<std::uint64_t>(std::llround(seedNumber));
    auto readInt = [&](const char* key, int& value) -> bool {
        double number = 0.0;
        if (!readNumber(node, key, number)) return false;
        if (number < -100000.0 || number > 100000.0) return false;
        value = static_cast<int>(std::llround(number));
        return true;
    };
    if (!readInt("largeCraterCount", parsed.largeCraterCount) ||
        !readInt("mediumCraterCount", parsed.mediumCraterCount) ||
        !readInt("smallCraterCount", parsed.smallCraterCount))
        return fail("lunarBody crater counts are missing or invalid");
    auto readFloat = [&](const char* key, float& value) -> bool {
        double number = 0.0;
        if (!readNumber(node, key, number)) return false;
        value = static_cast<float>(number);
        return std::isfinite(value);
    };
    if (!readFloat("baseReliefScale", parsed.baseReliefScale) ||
        !readFloat("roughReliefScale", parsed.roughReliefScale) ||
        !readFloat("globalCellSizeMeters", parsed.globalCellSizeMeters) ||
        !readFloat("regionalCellSizeMeters", parsed.regionalCellSizeMeters) ||
        !readFloat("localCellSizeMeters", parsed.localCellSizeMeters) ||
        !readFloat("maximumCellSizeMeters", parsed.maximumCellSizeMeters))
        return fail("lunarBody terrain/LOD parameters are missing or invalid");
    const auto* coordNode = node.find("startCoordinate");
    if (!coordNode || !coordNode->isObject())
        return fail("lunarBody.startCoordinate is missing");
    double lat = 0.0, lon = 0.0, elev = 0.0, radius = 0.0;
    if (!readNumber(*coordNode, "latitudeDeg", lat) ||
        !readNumber(*coordNode, "longitudeDeg", lon) ||
        !readNumber(*coordNode, "elevationMeters", elev) ||
        !readNumber(*coordNode, "planetRadiusMeters", radius))
        return fail("lunarBody.startCoordinate fields are invalid");
    parsed.startCoordinate = PlanetaryGeodeticCoordinate(
        lat, lon, elev, radius);
    std::string validationError;
    if (!parsed.isValid(&validationError))
        return fail("lunarBody: " + validationError);
    out = parsed;
    if (error != nullptr) error->clear();
    return true;
}
