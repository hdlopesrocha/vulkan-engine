#include "src/world/wildlife/WildlifeConfig.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
float clampFinite(float v, float fallback, float lo, float hi) {
    if (!std::isfinite(v)) v = fallback;
    return std::clamp(v, lo, hi);
}
double clampFinite(double v, double fallback, double lo, double hi) {
    if (!std::isfinite(v)) v = fallback;
    return std::clamp(v, lo, hi);
}
void setNumber(geojson::Value& obj, const char* key, double value) {
    geojson::Value n;
    n.type = geojson::Value::Type::Number;
    n.number = value;
    documentJsonSetMember(obj, key, std::move(n));
}
void setBool(geojson::Value& obj, const char* key, bool value) {
    geojson::Value n;
    n.type = geojson::Value::Type::Bool;
    n.boolean = value;
    documentJsonSetMember(obj, key, std::move(n));
}
void readFloat(const geojson::Value& obj, const char* key, float& field) {
    double v = 0.0;
    if (documentJsonReadNumber(obj, key, v)) field = static_cast<float>(v);
}
void readDouble(const geojson::Value& obj, const char* key, double& field) {
    double v = 0.0;
    if (documentJsonReadNumber(obj, key, v)) field = v;
}
void readInt(const geojson::Value& obj, const char* key, int& field) {
    double v = 0.0;
    if (documentJsonReadNumber(obj, key, v))
        field = static_cast<int>(std::lround(v));
}
} // namespace

WildlifeConfig::WildlifeConfig() { speciesPopulationScale.fill(1.0f); }

void WildlifeConfig::sanitize() {
    resolutionMeters = clampFinite(resolutionMeters, 64.0f, 8.0f, 256.0f);
    regionSizeMeters =
        clampFinite(regionSizeMeters, 512.0f, 128.0f, 4096.0f);
    if (regionSizeMeters < resolutionMeters)
        regionSizeMeters = resolutionMeters;
    timeStepYears = clampFinite(timeStepYears, 1.0 / 12.0,
                                1.0 / 365.25, 5.0);
    initialSimulationYears =
        clampFinite(initialSimulationYears, 0.0f, 0.0f, 1000.0f);
    simulationSpeed = clampFinite(simulationSpeed, 1.0f, 0.05f, 16.0f);
    runtimeTimeScale =
        clampFinite(runtimeTimeScale, 0.05f, 0.0001f, 5.0f);
    populationDensity =
        clampFinite(populationDensity, 1.0f, 0.0f, 4.0f);
    maxIndividuals = std::clamp(maxIndividuals, 16, 20000);
    maxCohorts = std::clamp(maxCohorts, 16, 50000);
    maxGroups = std::clamp(maxGroups, 4, 2000);
    detailedRadiusMeters =
        clampFinite(detailedRadiusMeters, 512.0f, 0.0f, 8192.0f);
    cohortRadiusMeters =
        clampFinite(cohortRadiusMeters, 1536.0f, 0.0f, 16384.0f);
    if (cohortRadiusMeters < detailedRadiusMeters)
        cohortRadiusMeters = detailedRadiusMeters;
    detailCenterX = clampFinite(detailCenterX, 0.0f, -65536.0f, 65536.0f);
    detailCenterZ = clampFinite(detailCenterZ, 0.0f, -65536.0f, 65536.0f);
    perceptionQuality =
        clampFinite(perceptionQuality, 1.0f, 0.1f, 4.0f);
    renderQuality = std::clamp(renderQuality, 0, 2);
    nearLodDistanceMeters =
        clampFinite(nearLodDistanceMeters, 120.0f, 5.0f, 4096.0f);
    farLodDistanceMeters =
        clampFinite(farLodDistanceMeters, 600.0f, nearLodDistanceMeters,
                    16384.0f);
    maxRenderBodies = std::clamp(maxRenderBodies, 32, 2048);
    climateResponse = clampFinite(climateResponse, 1.0f, 0.0f, 4.0f);
    climateTemperatureOffsetC =
        clampFinite(climateTemperatureOffsetC, 0.0f, -25.0f, 25.0f);
    climatePrecipitationScale =
        clampFinite(climatePrecipitationScale, 1.0f, 0.1f, 4.0f);
    climateMoistureScale =
        clampFinite(climateMoistureScale, 1.0f, 0.1f, 4.0f);
    climateDroughtStress =
        clampFinite(climateDroughtStress, 0.0f, 0.0f, 1.0f);
    for (float& s : speciesPopulationScale)
        s = clampFinite(s, 1.0f, 0.0f, 5.0f);
}

double WildlifeConfig::effectiveTimeStepYears() const {
    return std::clamp(std::isfinite(timeStepYears) ? timeStepYears
                                                   : 1.0 / 12.0,
                      1.0 / 365.25, 5.0);
}

geojson::Value WildlifeConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "regionSizeMeters", regionSizeMeters);
    setNumber(root, "timeStepYears", timeStepYears);
    setNumber(root, "initialSimulationYears", initialSimulationYears);
    setNumber(root, "simulationSpeed", simulationSpeed);
    setNumber(root, "runtimeTimeScale", runtimeTimeScale);
    setNumber(root, "populationDensity", populationDensity);
    setNumber(root, "maxIndividuals", maxIndividuals);
    setNumber(root, "maxCohorts", maxCohorts);
    setNumber(root, "maxGroups", maxGroups);
    setBool(root, "hierarchicalSimulation", hierarchicalSimulation);
    setNumber(root, "detailedRadiusMeters", detailedRadiusMeters);
    setNumber(root, "cohortRadiusMeters", cohortRadiusMeters);
    setNumber(root, "detailCenterX", detailCenterX);
    setNumber(root, "detailCenterZ", detailCenterZ);
    setBool(root, "movementEnabled", movementEnabled);
    setBool(root, "reproductionEnabled", reproductionEnabled);
    setBool(root, "predatorPreyEnabled", predatorPreyEnabled);
    setBool(root, "migrationEnabled", migrationEnabled);
    setNumber(root, "perceptionQuality", perceptionQuality);
    setNumber(root, "renderQuality", renderQuality);
    setNumber(root, "nearLodDistanceMeters", nearLodDistanceMeters);
    setNumber(root, "farLodDistanceMeters", farLodDistanceMeters);
    setNumber(root, "maxRenderBodies", maxRenderBodies);
    setNumber(root, "climateResponse", climateResponse);
    setNumber(root, "climateTemperatureOffsetC",
              climateTemperatureOffsetC);
    setNumber(root, "climatePrecipitationScale", climatePrecipitationScale);
    setNumber(root, "climateMoistureScale", climateMoistureScale);
    setNumber(root, "climateDroughtStress", climateDroughtStress);
    setNumber(root, "enabledSpeciesMask",
              static_cast<double>(enabledSpeciesMask));
    geojson::Value scales;
    scales.type = geojson::Value::Type::Array;
    for (float s : speciesPopulationScale) {
        geojson::Value n;
        n.type = geojson::Value::Type::Number;
        n.number = s;
        scales.array.push_back(std::move(n));
    }
    documentJsonSetMember(root, "speciesPopulationScale", std::move(scales));
    return root;
}

void WildlifeConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    double number = 0.0;
    if (documentJsonReadNumber(node, "seed", number) && number >= 0.0 &&
        number < 4294967296.0)
        seed = static_cast<std::uint32_t>(std::llround(number));
    readFloat(node, "resolutionMeters", resolutionMeters);
    readFloat(node, "regionSizeMeters", regionSizeMeters);
    readDouble(node, "timeStepYears", timeStepYears);
    readFloat(node, "initialSimulationYears", initialSimulationYears);
    readFloat(node, "simulationSpeed", simulationSpeed);
    readFloat(node, "runtimeTimeScale", runtimeTimeScale);
    readFloat(node, "populationDensity", populationDensity);
    readInt(node, "maxIndividuals", maxIndividuals);
    readInt(node, "maxCohorts", maxCohorts);
    readInt(node, "maxGroups", maxGroups);
    flag = hierarchicalSimulation;
    if (documentJsonReadBool(node, "hierarchicalSimulation", flag))
        hierarchicalSimulation = flag;
    readFloat(node, "detailedRadiusMeters", detailedRadiusMeters);
    readFloat(node, "cohortRadiusMeters", cohortRadiusMeters);
    readFloat(node, "detailCenterX", detailCenterX);
    readFloat(node, "detailCenterZ", detailCenterZ);
    flag = movementEnabled;
    if (documentJsonReadBool(node, "movementEnabled", flag))
        movementEnabled = flag;
    flag = reproductionEnabled;
    if (documentJsonReadBool(node, "reproductionEnabled", flag))
        reproductionEnabled = flag;
    flag = predatorPreyEnabled;
    if (documentJsonReadBool(node, "predatorPreyEnabled", flag))
        predatorPreyEnabled = flag;
    flag = migrationEnabled;
    if (documentJsonReadBool(node, "migrationEnabled", flag))
        migrationEnabled = flag;
    readFloat(node, "perceptionQuality", perceptionQuality);
    readInt(node, "renderQuality", renderQuality);
    readFloat(node, "nearLodDistanceMeters", nearLodDistanceMeters);
    readFloat(node, "farLodDistanceMeters", farLodDistanceMeters);
    readInt(node, "maxRenderBodies", maxRenderBodies);
    readFloat(node, "climateResponse", climateResponse);
    readFloat(node, "climateTemperatureOffsetC",
              climateTemperatureOffsetC);
    readFloat(node, "climatePrecipitationScale", climatePrecipitationScale);
    readFloat(node, "climateMoistureScale", climateMoistureScale);
    readFloat(node, "climateDroughtStress", climateDroughtStress);
    if (documentJsonReadNumber(node, "enabledSpeciesMask", number) &&
        number >= 0.0 && number < 4294967296.0)
        enabledSpeciesMask = static_cast<std::uint32_t>(std::llround(number));
    if (const geojson::Value* scales = node.find("speciesPopulationScale");
        scales && scales->isArray()) {
        const std::size_t count =
            std::min<std::size_t>(scales->array.size(), 32u);
        for (std::size_t i = 0; i < count; ++i) {
            if (scales->array[i].type == geojson::Value::Type::Number &&
                std::isfinite(scales->array[i].number))
                speciesPopulationScale[i] =
                    static_cast<float>(scales->array[i].number);
        }
    }
    sanitize();
}
