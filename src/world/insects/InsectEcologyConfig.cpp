#include "src/world/insects/InsectEcologyConfig.hpp"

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

InsectEcologyConfig::InsectEcologyConfig() { speciesPopulationScale.fill(1.0f); }

void InsectEcologyConfig::sanitize() {
    resolutionMeters = clampFinite(resolutionMeters, 64.0f, 8.0f, 256.0f);
    regionSizeMeters =
        clampFinite(regionSizeMeters, 512.0f, 128.0f, 4096.0f);
    if (regionSizeMeters < resolutionMeters)
        regionSizeMeters = resolutionMeters;
    timeStepYears = clampFinite(timeStepYears, 1.0 / 24.0,
                                1.0 / 365.25, 1.0);
    initialSimulationYears =
        clampFinite(initialSimulationYears, 0.0f, 0.0f, 500.0f);
    simulationSpeed = clampFinite(simulationSpeed, 1.0f, 0.05f, 16.0f);
    runtimeTimeScale =
        clampFinite(runtimeTimeScale, 0.05f, 0.0001f, 5.0f);
    pollinatorDensity =
        clampFinite(pollinatorDensity, 1.0f, 0.0f, 5.0f);
    insectPopulationScale =
        clampFinite(insectPopulationScale, 1.0f, 0.0f, 5.0f);
    colonyDensity = clampFinite(colonyDensity, 1.0f, 0.0f, 5.0f);
    soilActivityScale = clampFinite(soilActivityScale, 1.0f, 0.0f, 5.0f);
    decompositionScale = clampFinite(decompositionScale, 1.0f, 0.0f, 5.0f);
    herbivoryScale = clampFinite(herbivoryScale, 1.0f, 0.0f, 5.0f);
    fungalActivityScale =
        clampFinite(fungalActivityScale, 1.0f, 0.0f, 5.0f);
    mycorrhizalNetworkScale =
        clampFinite(mycorrhizalNetworkScale, 1.0f, 0.0f, 5.0f);
    maxIndividuals = std::clamp(maxIndividuals, 16, 20000);
    maxColonies = std::clamp(maxColonies, 4, 4000);
    maxPopulations = std::clamp(maxPopulations, 8, 50000);
    maxNetworkNodes = std::clamp(maxNetworkNodes, 8, 50000);
    maxNetworkEdges = std::clamp(maxNetworkEdges, 8, 200000);
    flowerUpdateIntervalYears = clampFinite(
        flowerUpdateIntervalYears, 0.05f, 0.004f, 5.0f);
    soilUpdateIntervalYears = clampFinite(
        soilUpdateIntervalYears, 0.10f, 0.004f, 5.0f);
    networkUpdateIntervalYears = clampFinite(
        networkUpdateIntervalYears, 0.10f, 0.004f, 5.0f);
    detailedRadiusMeters =
        clampFinite(detailedRadiusMeters, 512.0f, 0.0f, 8192.0f);
    cohortRadiusMeters =
        clampFinite(cohortRadiusMeters, 1536.0f, 0.0f, 16384.0f);
    if (cohortRadiusMeters < detailedRadiusMeters)
        cohortRadiusMeters = detailedRadiusMeters;
    detailCenterX = clampFinite(detailCenterX, 0.0f, -65536.0f, 65536.0f);
    detailCenterZ = clampFinite(detailCenterZ, 0.0f, -65536.0f, 65536.0f);
    renderQuality = std::clamp(renderQuality, 0, 2);
    nearLodDistanceMeters =
        clampFinite(nearLodDistanceMeters, 40.0f, 2.0f, 4096.0f);
    farLodDistanceMeters =
        clampFinite(farLodDistanceMeters, 180.0f, nearLodDistanceMeters,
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

double InsectEcologyConfig::effectiveTimeStepYears() const {
    return std::clamp(std::isfinite(timeStepYears) ? timeStepYears
                                                   : 1.0 / 24.0,
                      1.0 / 365.25, 1.0);
}

geojson::Value InsectEcologyConfig::toJson() const {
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
    setNumber(root, "pollinatorDensity", pollinatorDensity);
    setNumber(root, "insectPopulationScale", insectPopulationScale);
    setNumber(root, "colonyDensity", colonyDensity);
    setNumber(root, "soilActivityScale", soilActivityScale);
    setNumber(root, "decompositionScale", decompositionScale);
    setNumber(root, "herbivoryScale", herbivoryScale);
    setNumber(root, "fungalActivityScale", fungalActivityScale);
    setNumber(root, "mycorrhizalNetworkScale", mycorrhizalNetworkScale);
    setBool(root, "movementEnabled", movementEnabled);
    setBool(root, "pollinationEnabled", pollinationEnabled);
    setBool(root, "pollinationGating", pollinationGating);
    setBool(root, "coloniesEnabled", coloniesEnabled);
    setBool(root, "soilProcessesEnabled", soilProcessesEnabled);
    setBool(root, "mycorrhizalEnabled", mycorrhizalEnabled);
    setBool(root, "foodWebEnabled", foodWebEnabled);
    setNumber(root, "maxIndividuals", maxIndividuals);
    setNumber(root, "maxColonies", maxColonies);
    setNumber(root, "maxPopulations", maxPopulations);
    setNumber(root, "maxNetworkNodes", maxNetworkNodes);
    setNumber(root, "maxNetworkEdges", maxNetworkEdges);
    setNumber(root, "flowerUpdateIntervalYears", flowerUpdateIntervalYears);
    setNumber(root, "soilUpdateIntervalYears", soilUpdateIntervalYears);
    setNumber(root, "networkUpdateIntervalYears", networkUpdateIntervalYears);
    setBool(root, "hierarchicalSimulation", hierarchicalSimulation);
    setNumber(root, "detailedRadiusMeters", detailedRadiusMeters);
    setNumber(root, "cohortRadiusMeters", cohortRadiusMeters);
    setNumber(root, "detailCenterX", detailCenterX);
    setNumber(root, "detailCenterZ", detailCenterZ);
    setNumber(root, "renderQuality", renderQuality);
    setNumber(root, "nearLodDistanceMeters", nearLodDistanceMeters);
    setNumber(root, "farLodDistanceMeters", farLodDistanceMeters);
    setNumber(root, "maxRenderBodies", maxRenderBodies);
    setNumber(root, "climateResponse", climateResponse);
    setNumber(root, "climateTemperatureOffsetC", climateTemperatureOffsetC);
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

void InsectEcologyConfig::fromJson(const geojson::Value& node) {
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
    readFloat(node, "pollinatorDensity", pollinatorDensity);
    readFloat(node, "insectPopulationScale", insectPopulationScale);
    readFloat(node, "colonyDensity", colonyDensity);
    readFloat(node, "soilActivityScale", soilActivityScale);
    readFloat(node, "decompositionScale", decompositionScale);
    readFloat(node, "herbivoryScale", herbivoryScale);
    readFloat(node, "fungalActivityScale", fungalActivityScale);
    readFloat(node, "mycorrhizalNetworkScale", mycorrhizalNetworkScale);
    auto readBool = [&](const char* key, bool& field) {
        bool v = field;
        if (documentJsonReadBool(node, key, v)) field = v;
    };
    readBool("movementEnabled", movementEnabled);
    readBool("pollinationEnabled", pollinationEnabled);
    readBool("pollinationGating", pollinationGating);
    readBool("coloniesEnabled", coloniesEnabled);
    readBool("soilProcessesEnabled", soilProcessesEnabled);
    readBool("mycorrhizalEnabled", mycorrhizalEnabled);
    readBool("foodWebEnabled", foodWebEnabled);
    readInt(node, "maxIndividuals", maxIndividuals);
    readInt(node, "maxColonies", maxColonies);
    readInt(node, "maxPopulations", maxPopulations);
    readInt(node, "maxNetworkNodes", maxNetworkNodes);
    readInt(node, "maxNetworkEdges", maxNetworkEdges);
    readFloat(node, "flowerUpdateIntervalYears", flowerUpdateIntervalYears);
    readFloat(node, "soilUpdateIntervalYears", soilUpdateIntervalYears);
    readFloat(node, "networkUpdateIntervalYears", networkUpdateIntervalYears);
    readBool("hierarchicalSimulation", hierarchicalSimulation);
    readFloat(node, "detailedRadiusMeters", detailedRadiusMeters);
    readFloat(node, "cohortRadiusMeters", cohortRadiusMeters);
    readFloat(node, "detailCenterX", detailCenterX);
    readFloat(node, "detailCenterZ", detailCenterZ);
    readInt(node, "renderQuality", renderQuality);
    readFloat(node, "nearLodDistanceMeters", nearLodDistanceMeters);
    readFloat(node, "farLodDistanceMeters", farLodDistanceMeters);
    readInt(node, "maxRenderBodies", maxRenderBodies);
    readFloat(node, "climateResponse", climateResponse);
    readFloat(node, "climateTemperatureOffsetC", climateTemperatureOffsetC);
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
