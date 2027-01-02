#include "src/core/animation/EarthBodyReference.hpp"

#include <cmath>
#include <limits>

#include <glm/gtx/quaternion.hpp>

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

bool readBool(const geojson::Value& node, const char* key, bool& out) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Bool) return false;
    out = v->boolean;
    return true;
}

bool containsGeometryKey(const geojson::Value& node) {
    static const char* forbidden[] = {
        "octree", "octreeNode", "nodes", "gpuBuffers", "buffers", "sdf",
        "sdfCorners", "chunks", "chunkPayloads", "triangles", "mesh",
        "marchingCubes", "surfaceNets", "dualContouring", "globalMap",
        "globalMapPixels", "textureData", "residency", "records",
        "cloudVolume", "cloudVolumes", "cloudCache", "atmosphereCache",
        "atmosphereLut", "cloudBuffer"};
    for (const char* key : forbidden) {
        if (node.find(key) != nullptr) return true;
    }
    return false;
}

glm::dquat normalizedOrIdentity(const glm::dquat& q) {
    const double n = std::sqrt(q.w * q.w + q.x * q.x +
                               q.y * q.y + q.z * q.z);
    if (!std::isfinite(n) || n <= 1.0e-12)
        return glm::dquat(1.0, 0.0, 0.0, 0.0);
    return q / n;
}

bool writeGeodetic(JsonWriter& w, const PlanetaryGeodeticCoordinate& c) {
    w.beginObject();
    w.key("latitudeDeg"); w.number(c.latitudeDeg);
    w.key("longitudeDeg"); w.number(c.longitudeDeg);
    w.key("elevationMeters"); w.number(c.elevationMeters);
    w.key("planetRadiusMeters"); w.number(c.planetRadiusMeters);
    w.endObject();
    return true;
}

bool readGeodetic(const geojson::Value& node, const char* key,
                  PlanetaryGeodeticCoordinate& out, std::string* error) {
    const auto* obj = node.find(key);
    if (!obj || !obj->isObject()) {
        if (error) *error = std::string("earthBody.") + key + " is missing";
        return false;
    }
    double lat = 0.0, lon = 0.0, elev = 0.0, radius = 0.0;
    if (!readNumber(*obj, "latitudeDeg", lat) ||
        !readNumber(*obj, "longitudeDeg", lon) ||
        !readNumber(*obj, "elevationMeters", elev) ||
        !readNumber(*obj, "planetRadiusMeters", radius)) {
        if (error)
            *error = std::string("earthBody.") + key + " fields are invalid";
        return false;
    }
    out = PlanetaryGeodeticCoordinate(lat, lon, elev, radius);
    return true;
}

} // namespace

bool EarthBodyReference::hasAtmosphereOverrides() const {
    return std::fabs(atmosphereDensity - 1.0f) > 1.0e-7f ||
           std::fabs(atmosphereVisibilityKm + 1.0f) > 1.0e-7f ||
           std::fabs(cloudCoverageScale - 1.0f) > 1.0e-7f ||
           std::fabs(cloudAltitudeOffsetMeters) > 1.0e-6f ||
           std::fabs(cloudDensityScale - 1.0f) > 1.0e-7f ||
           std::fabs(weatherState + 1.0f) > 1.0e-7f;
}

bool EarthBodyReference::isValid(std::string* error) const {
    auto fail = [&](const char* message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (persistentBodyId.empty() || persistentBodyId.size() > 128)
        return fail("earth persistent body id is empty or too long");
    if (body != PlanetaryBodyId::Earth)
        return fail("earth body reference must identify Earth");
    if (!std::isfinite(radiusMeters) ||
        std::fabs(radiusMeters - kEarthPhysicalRadiusMeters) > 1.0)
        return fail("earth body radius must match 6371 km");
    if (!std::isfinite(continentReliefScale) || continentReliefScale <= 0.0f ||
        continentReliefScale > 8.0f || !std::isfinite(mountainReliefScale) ||
        mountainReliefScale <= 0.0f || mountainReliefScale > 8.0f ||
        !std::isfinite(detailReliefScale) || detailReliefScale <= 0.0f ||
        detailReliefScale > 8.0f || !std::isfinite(oceanDepthScale) ||
        oceanDepthScale <= 0.0f || oceanDepthScale > 8.0f)
        return fail("earth terrain relief scales are out of range");
    if (!std::isfinite(globalCellSizeMeters) ||
        !std::isfinite(regionalCellSizeMeters) ||
        !std::isfinite(localCellSizeMeters) ||
        !std::isfinite(maximumCellSizeMeters) ||
        !(globalCellSizeMeters > regionalCellSizeMeters &&
          regionalCellSizeMeters > localCellSizeMeters &&
          localCellSizeMeters > maximumCellSizeMeters) ||
        maximumCellSizeMeters <= 0.0f)
        return fail("earth LOD cell sizes are invalid");
    if (!std::isfinite(regionalRegionRadiusMeters) ||
        !std::isfinite(localRegionRadiusMeters) ||
        !std::isfinite(maximumRegionRadiusMeters) ||
        regionalRegionRadiusMeters <= 0.0f ||
        localRegionRadiusMeters <= 0.0f ||
        maximumRegionRadiusMeters <= 0.0f)
        return fail("earth LOD region radii are invalid");
    const double qn = std::sqrt(baseOrientation.w * baseOrientation.w +
                                baseOrientation.x * baseOrientation.x +
                                baseOrientation.y * baseOrientation.y +
                                baseOrientation.z * baseOrientation.z);
    if (!std::isfinite(qn) || qn <= 1.0e-9)
        return fail("earth base orientation is degenerate");
    if (!std::isfinite(rotationAngleRad) ||
        !std::isfinite(rotationRateRadPerSec))
        return fail("earth rotation state is invalid");
    if (!destinationCoordinate.isValid() || !startCoordinate.isValid())
        return fail("earth geodetic coordinates are invalid");
    if (std::fabs(destinationCoordinate.planetRadiusMeters - radiusMeters) > 1.0 ||
        std::fabs(startCoordinate.planetRadiusMeters - radiusMeters) > 1.0)
        return fail("earth geodetic coordinates must use the Earth radius");
    if (!std::isfinite(atmosphereDensity) || atmosphereDensity < 0.0f ||
        atmosphereDensity > 4.0f)
        return fail("earth atmosphere density is out of range");
    if (!std::isfinite(atmosphereVisibilityKm) ||
        (atmosphereVisibilityKm >= 0.0f &&
         (atmosphereVisibilityKm < 0.5f || atmosphereVisibilityKm > 300.0f)))
        return fail("earth atmosphere visibility is out of range");
    if (!std::isfinite(cloudCoverageScale) || cloudCoverageScale < 0.0f ||
        cloudCoverageScale > 4.0f || !std::isfinite(cloudDensityScale) ||
        cloudDensityScale < 0.0f || cloudDensityScale > 4.0f ||
        !std::isfinite(cloudAltitudeOffsetMeters) ||
        cloudAltitudeOffsetMeters < -2000.0f ||
        cloudAltitudeOffsetMeters > 30000.0f)
        return fail("earth cloud parameters are out of range");
    if (!std::isfinite(weatherState) ||
        (weatherState >= 0.0f && weatherState > 7.0f))
        return fail("earth weather state is out of range");
    if (error != nullptr) error->clear();
    return true;
}

glm::dquat EarthBodyReference::orientationAtTime(double seconds) const {
    if (!std::isfinite(seconds)) seconds = 0.0;
    const double angle = rotationAngleRad + rotationRateRadPerSec * seconds;
    return normalizedOrIdentity(
        normalizedOrIdentity(baseOrientation) *
        glm::angleAxis(angle, glm::dvec3(0.0, 1.0, 0.0)));
}

CelestialBodyState EarthBodyReference::bodyStateAtTime(
    const glm::dvec3& centreAstronomical, double seconds) const {
    return CelestialBodyState::earth(centreAstronomical,
                                     orientationAtTime(seconds));
}

void EarthBodyReference::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("version"); w.integer(1);
    w.key("enabled"); w.boolean(enabled);
    w.key("body"); w.string(planetaryBodyIdName(body));
    w.key("persistentBodyId"); w.string(persistentBodyId);
    w.key("radiusMeters"); w.number(radiusMeters);
    w.key("terrainSeed"); w.number(static_cast<double>(terrainSeed));
    w.key("continentReliefScale"); w.number(continentReliefScale);
    w.key("mountainReliefScale"); w.number(mountainReliefScale);
    w.key("detailReliefScale"); w.number(detailReliefScale);
    w.key("oceanDepthScale"); w.number(oceanDepthScale);
    w.key("globalCellSizeMeters"); w.number(globalCellSizeMeters);
    w.key("regionalCellSizeMeters"); w.number(regionalCellSizeMeters);
    w.key("localCellSizeMeters"); w.number(localCellSizeMeters);
    w.key("maximumCellSizeMeters"); w.number(maximumCellSizeMeters);
    w.key("regionalRegionRadiusMeters"); w.number(regionalRegionRadiusMeters);
    w.key("localRegionRadiusMeters"); w.number(localRegionRadiusMeters);
    w.key("maximumRegionRadiusMeters"); w.number(maximumRegionRadiusMeters);
    w.key("requireCameraVicinityRefinement");
    w.boolean(requireCameraVicinityRefinement);
    w.key("baseOrientation");
    w.beginArray();
    w.number(baseOrientation.w); w.number(baseOrientation.x);
    w.number(baseOrientation.y); w.number(baseOrientation.z);
    w.endArray();
    w.key("rotationAngleRad"); w.number(rotationAngleRad);
    w.key("rotationRateRadPerSec"); w.number(rotationRateRadPerSec);
    w.key("destinationCoordinate");
    writeGeodetic(w, destinationCoordinate);
    w.key("startCoordinate");
    writeGeodetic(w, startCoordinate);
    if (hasAtmosphereOverrides()) {
        w.key("atmosphere");
        w.beginObject();
        w.key("density"); w.number(atmosphereDensity);
        w.key("visibilityKm"); w.number(atmosphereVisibilityKm);
        w.key("cloudCoverageScale"); w.number(cloudCoverageScale);
        w.key("cloudAltitudeOffsetMeters"); w.number(cloudAltitudeOffsetMeters);
        w.key("cloudDensityScale"); w.number(cloudDensityScale);
        w.key("weatherState"); w.number(weatherState);
        w.endObject();
    }
    w.endObject();
}

bool EarthBodyReference::readJson(const geojson::Value& node,
                                  EarthBodyReference& out,
                                  std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("earthBody must be an object");
    if (containsGeometryKey(node))
        return fail("earthBody must not serialize octree/GPU/terrain state");
    if (const auto* version = node.find("version")) {
        if (version->type != geojson::Value::Type::Number ||
            static_cast<int>(std::llround(version->number)) != 1)
            return fail("unsupported earthBody version");
    }
    EarthBodyReference parsed;
    if (const auto* v = node.find("enabled")) {
        if (v->type != geojson::Value::Type::Bool)
            return fail("earthBody.enabled must be a boolean");
        parsed.enabled = v->boolean;
    }
    const auto* bodyNode = node.find("body");
    if (!bodyNode || bodyNode->type != geojson::Value::Type::String ||
        !planetaryBodyIdFromName(bodyNode->string.c_str(), parsed.body))
        return fail("earthBody.body must be a valid body id");
    if (!readString(node, "persistentBodyId", parsed.persistentBodyId))
        return fail("earthBody.persistentBodyId is missing");
    if (!readNumber(node, "radiusMeters", parsed.radiusMeters))
        return fail("earthBody.radiusMeters is missing or invalid");
    double seedNumber = 0.0;
    if (!readNumber(node, "terrainSeed", seedNumber) || seedNumber < 0.0 ||
        seedNumber > 9007199254740992.0)
        return fail("earthBody.terrainSeed is missing or invalid");
    parsed.terrainSeed = static_cast<std::uint64_t>(std::llround(seedNumber));
    auto readFloat = [&](const char* key, float& value) -> bool {
        double number = 0.0;
        if (!readNumber(node, key, number)) return false;
        value = static_cast<float>(number);
        return std::isfinite(value);
    };
    if (!readFloat("continentReliefScale", parsed.continentReliefScale) ||
        !readFloat("mountainReliefScale", parsed.mountainReliefScale) ||
        !readFloat("detailReliefScale", parsed.detailReliefScale) ||
        !readFloat("oceanDepthScale", parsed.oceanDepthScale))
        return fail("earthBody relief scales are missing or invalid");
    if (!readFloat("globalCellSizeMeters", parsed.globalCellSizeMeters) ||
        !readFloat("regionalCellSizeMeters", parsed.regionalCellSizeMeters) ||
        !readFloat("localCellSizeMeters", parsed.localCellSizeMeters) ||
        !readFloat("maximumCellSizeMeters", parsed.maximumCellSizeMeters) ||
        !readFloat("regionalRegionRadiusMeters",
                   parsed.regionalRegionRadiusMeters) ||
        !readFloat("localRegionRadiusMeters",
                   parsed.localRegionRadiusMeters) ||
        !readFloat("maximumRegionRadiusMeters",
                   parsed.maximumRegionRadiusMeters))
        return fail("earthBody terrain/LOD parameters are missing or invalid");
    if (!readBool(node, "requireCameraVicinityRefinement",
                  parsed.requireCameraVicinityRefinement))
        return fail("earthBody refinement requirement is missing or invalid");
    const auto* orientationNode = node.find("baseOrientation");
    if (!orientationNode || !orientationNode->isArray() ||
        orientationNode->array.size() < 4)
        return fail("earthBody.baseOrientation must be a 4-number array");
    double orientationValues[4] = {1.0, 0.0, 0.0, 0.0};
    for (int c = 0; c < 4; ++c) {
        const auto& v = orientationNode->array[static_cast<std::size_t>(c)];
        if (v.type != geojson::Value::Type::Number || !std::isfinite(v.number))
            return fail("earthBody.baseOrientation must be finite");
        orientationValues[c] = v.number;
    }
    parsed.baseOrientation = glm::dquat(orientationValues[0],
                                        orientationValues[1],
                                        orientationValues[2],
                                        orientationValues[3]);
    if (!readNumber(node, "rotationAngleRad", parsed.rotationAngleRad) ||
        !readNumber(node, "rotationRateRadPerSec",
                    parsed.rotationRateRadPerSec))
        return fail("earthBody rotation state is missing or invalid");
    if (!readGeodetic(node, "destinationCoordinate",
                      parsed.destinationCoordinate, error))
        return fail(error ? *error : "earthBody.destinationCoordinate invalid");
    if (!readGeodetic(node, "startCoordinate", parsed.startCoordinate, error))
        return fail(error ? *error : "earthBody.startCoordinate invalid");
    if (const auto* atmo = node.find("atmosphere")) {
        if (!atmo->isObject())
            return fail("earthBody.atmosphere must be an object");
        if (containsGeometryKey(*atmo))
            return fail("earthBody.atmosphere must not serialize cloudVolume/cloudCache/atmosphereCache data");
        double number = 0.0;
        if (atmo->find("density") != nullptr) {
            if (!readNumber(*atmo, "density", number))
                return fail("earthBody.atmosphere.density is invalid");
            parsed.atmosphereDensity = static_cast<float>(number);
        }
        if (atmo->find("visibilityKm") != nullptr) {
            if (!readNumber(*atmo, "visibilityKm", number))
                return fail("earthBody.atmosphere.visibilityKm is invalid");
            parsed.atmosphereVisibilityKm = static_cast<float>(number);
        }
        if (atmo->find("cloudCoverageScale") != nullptr) {
            if (!readNumber(*atmo, "cloudCoverageScale", number))
                return fail("earthBody.atmosphere.cloudCoverageScale is invalid");
            parsed.cloudCoverageScale = static_cast<float>(number);
        }
        if (atmo->find("cloudAltitudeOffsetMeters") != nullptr) {
            if (!readNumber(*atmo, "cloudAltitudeOffsetMeters", number))
                return fail("earthBody.atmosphere.cloudAltitudeOffsetMeters is invalid");
            parsed.cloudAltitudeOffsetMeters = static_cast<float>(number);
        }
        if (atmo->find("cloudDensityScale") != nullptr) {
            if (!readNumber(*atmo, "cloudDensityScale", number))
                return fail("earthBody.atmosphere.cloudDensityScale is invalid");
            parsed.cloudDensityScale = static_cast<float>(number);
        }
        if (atmo->find("weatherState") != nullptr) {
            if (!readNumber(*atmo, "weatherState", number))
                return fail("earthBody.atmosphere.weatherState is invalid");
            parsed.weatherState = static_cast<float>(number);
        }
    }
    std::string validationError;
    if (!parsed.isValid(&validationError))
        return fail("earthBody: " + validationError);
    out = parsed;
    if (error != nullptr) error->clear();
    return true;
}
