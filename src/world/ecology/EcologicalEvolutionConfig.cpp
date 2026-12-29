#include "src/world/ecology/EcologicalEvolutionConfig.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
float finiteOr(float v, float fallback) { return std::isfinite(v) ? v : fallback; }
double finiteOr(double v, double fallback) { return std::isfinite(v) ? v : fallback; }
float clampF(float v, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(v, fallback), lo, hi);
}
void setNumber(geojson::Value& obj, const char* key, double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    documentJsonSetMember(obj, key, std::move(node));
}
void setBool(geojson::Value& obj, const char* key, bool value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Bool;
    node.boolean = value;
    documentJsonSetMember(obj, key, std::move(node));
}
void setString(geojson::Value& obj, const char* key, const char* value) {
    geojson::Value node;
    node.type = geojson::Value::Type::String;
    node.string = value;
    documentJsonSetMember(obj, key, std::move(node));
}
void readFloat(const geojson::Value& node, const char* key, float& field) {
    double v = 0.0;
    if (documentJsonReadNumber(node, key, v)) field = static_cast<float>(v);
}
void readDouble(const geojson::Value& node, const char* key, double& field) {
    double v = 0.0;
    if (documentJsonReadNumber(node, key, v)) field = v;
}
void readInt(const geojson::Value& node, const char* key, int& field) {
    double v = 0.0;
    if (documentJsonReadNumber(node, key, v))
        field = static_cast<int>(std::lround(v));
}
const char* disturbanceKey(EcosystemDisturbanceType type) {
    switch (type) {
        case EcosystemDisturbanceType::None: return "none";
        case EcosystemDisturbanceType::Mortality: return "mortality";
        case EcosystemDisturbanceType::Drought: return "drought";
        case EcosystemDisturbanceType::Fire: return "fire";
        default: return "windthrow";
    }
}
EcosystemDisturbanceType disturbanceFromKey(const std::string& text) {
    if (text == "none" || text == "None")
        return EcosystemDisturbanceType::None;
    if (text == "mortality" || text == "Mortality")
        return EcosystemDisturbanceType::Mortality;
    if (text == "drought" || text == "Drought")
        return EcosystemDisturbanceType::Drought;
    if (text == "fire" || text == "Fire")
        return EcosystemDisturbanceType::Fire;
    return EcosystemDisturbanceType::Windthrow;
}
} // namespace

void EcologicalEvolutionConfig::sanitize() {
    const int presetValue = static_cast<int>(preset);
    if (presetValue < 0 || presetValue >= kEcosystemPresetCount)
        preset = EcosystemPreset::TemperateMixedForest;
    if (static_cast<int>(initialCondition) >=
        static_cast<int>(EcologicalInitialCondition::Count))
        initialCondition = EcologicalInitialCondition::YoungWoodland;
    if (static_cast<int>(disturbanceType) >=
        static_cast<int>(EcosystemDisturbanceType::Count))
        disturbanceType = EcosystemDisturbanceType::Windthrow;
    if (!fireEnabled && disturbanceType == EcosystemDisturbanceType::Fire)
        disturbanceType = EcosystemDisturbanceType::Windthrow;
    resolutionMeters = clampF(resolutionMeters, 64.0f, 8.0f, 256.0f);
    simulationYears = clampF(simulationYears, 120.0f, 0.002739726f, 10000.0f);
    timeStepYears = std::clamp(
        finiteOr(timeStepYears, 5.0), 0.002739726,
        static_cast<double>(simulationYears));
    maxSteps = std::clamp(maxSteps, 1, 64);
    simulationSpeed = clampF(simulationSpeed, 1.0f, 0.05f, 16.0f);
    growthRate = clampF(growthRate, 1.0f, 0.05f, 8.0f);
    regenerationIntensity = clampF(regenerationIntensity, 1.0f, 0.0f, 8.0f);
    environmentalStress = clampF(environmentalStress, 1.0f, 0.0f, 4.0f);
    populationDensity = clampF(populationDensity, 1.0f, 0.05f, 4.0f);
    disturbanceIntensity = clampF(disturbanceIntensity, 0.0f, 0.0f, 1.0f);
    disturbanceYearFraction =
        clampF(disturbanceYearFraction, 0.5f, 0.0f, 1.0f);
    decompositionRate = clampF(decompositionRate, 1.0f, 0.0f, 8.0f);
    climateResponse = clampF(climateResponse, 1.0f, 0.0f, 4.0f);
    seasonalAmplitude = clampF(seasonalAmplitude, 0.25f, 0.0f, 1.0f);
    climateTemperatureOffsetC =
        clampF(climateTemperatureOffsetC, 0.0f, -25.0f, 25.0f);
    climateTemperatureDriftCPerCentury =
        clampF(climateTemperatureDriftCPerCentury, 0.0f, -15.0f, 15.0f);
    climatePrecipitationScale =
        clampF(climatePrecipitationScale, 1.0f, 0.1f, 4.0f);
    climateMoistureScale =
        clampF(climateMoistureScale, 1.0f, 0.1f, 4.0f);
    detailedRadiusMeters =
        clampF(detailedRadiusMeters, 512.0f, 0.0f, 8192.0f);
    cohortRadiusMeters =
        clampF(cohortRadiusMeters, 1536.0f, 0.0f, 16384.0f);
    if (cohortRadiusMeters < detailedRadiusMeters)
        cohortRadiusMeters = detailedRadiusMeters;
    detailCenterX = clampF(detailCenterX, 0.0f, -65536.0f, 65536.0f);
    detailCenterZ = clampF(detailCenterZ, 0.0f, -65536.0f, 65536.0f);
    maxOrganisms = std::clamp(maxOrganisms, 64, 60000);
    maxCohorts = std::clamp(maxCohorts, 64, 120000);
}

int EcologicalEvolutionConfig::effectiveStepCount() const {
    const double step = effectiveTimeStepYears();
    if (!(step > 0.0)) return 1;
    const double raw =
        std::ceil(std::max(0.002739726, static_cast<double>(simulationYears)) /
                  step);
    return std::clamp(static_cast<int>(std::lround(raw)), 1, maxSteps);
}

double EcologicalEvolutionConfig::effectiveTimeStepYears() const {
    const double years = std::clamp(
        finiteOr(static_cast<double>(simulationYears), 120.0),
        0.002739726, 10000.0);
    const double requested =
        std::clamp(finiteOr(timeStepYears, 5.0), 0.002739726, years);
    const double minStep =
        years / static_cast<double>(std::max(maxSteps, 1));
    return std::max(requested, minStep);
}

geojson::Value EcologicalEvolutionConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setString(root, "preset", ecosystemPresetName(preset));
    setString(root, "initialCondition",
              ecologicalInitialConditionKey(initialCondition));
    setString(root, "disturbanceType", disturbanceKey(disturbanceType));
    setBool(root, "fireEnabled", fireEnabled);
    setBool(root, "autoDisturbance", autoDisturbance);
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "simulationYears", simulationYears);
    setNumber(root, "timeStepYears", timeStepYears);
    setNumber(root, "maxSteps", maxSteps);
    setNumber(root, "simulationSpeed", simulationSpeed);
    setNumber(root, "growthRate", growthRate);
    setNumber(root, "regenerationIntensity", regenerationIntensity);
    setNumber(root, "environmentalStress", environmentalStress);
    setNumber(root, "populationDensity", populationDensity);
    setNumber(root, "disturbanceIntensity", disturbanceIntensity);
    setNumber(root, "disturbanceYearFraction", disturbanceYearFraction);
    setNumber(root, "decompositionRate", decompositionRate);
    setBool(root, "pollinationRequired", pollinationRequired);
    setNumber(root, "climateResponse", climateResponse);
    setNumber(root, "seasonalAmplitude", seasonalAmplitude);
    setBool(root, "recycleNutrients", recycleNutrients);
    setNumber(root, "climateTemperatureOffsetC", climateTemperatureOffsetC);
    setNumber(root, "climateTemperatureDriftCPerCentury",
              climateTemperatureDriftCPerCentury);
    setNumber(root, "climatePrecipitationScale", climatePrecipitationScale);
    setNumber(root, "climateMoistureScale", climateMoistureScale);
    setBool(root, "hierarchicalSimulation", hierarchicalSimulation);
    setNumber(root, "detailedRadiusMeters", detailedRadiusMeters);
    setNumber(root, "cohortRadiusMeters", cohortRadiusMeters);
    setNumber(root, "detailCenterX", detailCenterX);
    setNumber(root, "detailCenterZ", detailCenterZ);
    setNumber(root, "maxOrganisms", maxOrganisms);
    setNumber(root, "maxCohorts", maxCohorts);
    setNumber(root, "enabledSpeciesMask",
              static_cast<double>(enabledSpeciesMask));
    return root;
}

void EcologicalEvolutionConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    double number = 0.0;
    if (documentJsonReadNumber(node, "seed", number) && number >= 0.0 &&
        number < 4294967296.0)
        seed = static_cast<std::uint32_t>(std::llround(number));
    std::string text;
    if (documentJsonReadString(node, "preset", text))
        preset = ecosystemPresetFromName(text.c_str());
    if (documentJsonReadString(node, "initialCondition", text))
        initialCondition = ecologicalInitialConditionFromKey(text.c_str());
    if (documentJsonReadString(node, "disturbanceType", text))
        disturbanceType = disturbanceFromKey(text);
    flag = fireEnabled;
    if (documentJsonReadBool(node, "fireEnabled", flag)) fireEnabled = flag;
    flag = autoDisturbance;
    if (documentJsonReadBool(node, "autoDisturbance", flag))
        autoDisturbance = flag;
    readFloat(node, "resolutionMeters", resolutionMeters);
    readFloat(node, "simulationYears", simulationYears);
    readDouble(node, "timeStepYears", timeStepYears);
    readInt(node, "maxSteps", maxSteps);
    readFloat(node, "simulationSpeed", simulationSpeed);
    readFloat(node, "growthRate", growthRate);
    readFloat(node, "regenerationIntensity", regenerationIntensity);
    readFloat(node, "environmentalStress", environmentalStress);
    readFloat(node, "populationDensity", populationDensity);
    readFloat(node, "disturbanceIntensity", disturbanceIntensity);
    readFloat(node, "disturbanceYearFraction", disturbanceYearFraction);
    readFloat(node, "decompositionRate", decompositionRate);
    flag = pollinationRequired;
    if (documentJsonReadBool(node, "pollinationRequired", flag))
        pollinationRequired = flag;
    readFloat(node, "climateResponse", climateResponse);
    readFloat(node, "seasonalAmplitude", seasonalAmplitude);
    flag = recycleNutrients;
    if (documentJsonReadBool(node, "recycleNutrients", flag))
        recycleNutrients = flag;
    readFloat(node, "climateTemperatureOffsetC", climateTemperatureOffsetC);
    readFloat(node, "climateTemperatureDriftCPerCentury",
              climateTemperatureDriftCPerCentury);
    readFloat(node, "climatePrecipitationScale", climatePrecipitationScale);
    readFloat(node, "climateMoistureScale", climateMoistureScale);
    flag = hierarchicalSimulation;
    if (documentJsonReadBool(node, "hierarchicalSimulation", flag))
        hierarchicalSimulation = flag;
    readFloat(node, "detailedRadiusMeters", detailedRadiusMeters);
    readFloat(node, "cohortRadiusMeters", cohortRadiusMeters);
    readFloat(node, "detailCenterX", detailCenterX);
    readFloat(node, "detailCenterZ", detailCenterZ);
    readInt(node, "maxOrganisms", maxOrganisms);
    readInt(node, "maxCohorts", maxCohorts);
    if (documentJsonReadNumber(node, "enabledSpeciesMask", number) &&
        number >= 0.0 && number < 4294967296.0)
        enabledSpeciesMask = static_cast<std::uint32_t>(std::llround(number));
    sanitize();
}
