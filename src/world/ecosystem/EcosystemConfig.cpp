#include "src/world/ecosystem/EcosystemConfig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "src/core/io/DocumentJson.hpp"

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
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

void setString(geojson::Value& object, const char* key, const char* value) {
    geojson::Value text;
    text.type = geojson::Value::Type::String;
    text.string = value;
    documentJsonSetMember(object, key, std::move(text));
}

void readFloatField(const geojson::Value& object, const char* key,
                    float& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<float>(value);
}

void readUintField(const geojson::Value& object, const char* key,
                   std::uint32_t& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value) && value >= 0.0 &&
        value < 4294967296.0) {
        field = static_cast<std::uint32_t>(std::llround(value));
    }
}

void readIntField(const geojson::Value& object, const char* key, int& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<int>(std::llround(value));
}

} // namespace

void EcosystemConfig::sanitize() {
    const int presetValue = static_cast<int>(preset);
    if (presetValue < 0 || presetValue >= kEcosystemPresetCount)
        preset = EcosystemPreset::TemperateMixedForest;
    const int disturbanceValue = static_cast<int>(disturbanceType);
    if (disturbanceValue < 0 ||
        disturbanceValue >=
            static_cast<int>(EcosystemDisturbanceType::Count)) {
        disturbanceType = EcosystemDisturbanceType::Windthrow;
    }
    resolutionMeters =
        clampFinite(resolutionMeters, 64.0f, 8.0f, 512.0f);
    simulationYears =
        clampFinite(simulationYears, 80.0f, 0.0f, 1000.0f);
    regenerationSpeed =
        clampFinite(regenerationSpeed, 1.0f, 0.05f, 4.0f);
    speciesDiversity = clampFinite(speciesDiversity, 0.70f, 0.0f, 1.0f);
    competitionIntensity =
        clampFinite(competitionIntensity, 0.65f, 0.0f, 1.0f);
    competitionRadiusMeters =
        clampFinite(competitionRadiusMeters, 128.0f, 0.0f, 2048.0f);
    forestDensity = clampFinite(forestDensity, 1.0f, 0.0f, 2.0f);
    canopyCoverage = clampFinite(canopyCoverage, 0.85f, 0.0f, 1.0f);
    disturbanceIntensity =
        clampFinite(disturbanceIntensity, 0.15f, 0.0f, 1.0f);
    seasonalResponse = clampFinite(seasonalResponse, 1.0f, 0.0f, 1.0f);
    rootSoilInfluence = clampFinite(rootSoilInfluence, 0.50f, 0.0f, 1.0f);
    initialSuccessionStage = std::clamp(initialSuccessionStage, -1, 5);
    if (!fireEnabled && disturbanceType == EcosystemDisturbanceType::Fire)
        disturbanceType = EcosystemDisturbanceType::Windthrow;
    if (fireEnabled && disturbanceType == EcosystemDisturbanceType::None)
        disturbanceType = EcosystemDisturbanceType::Fire;
}

void EcosystemConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    readUintField(node, "seed", seed);
    std::string presetName;
    if (documentJsonReadString(node, "preset", presetName))
        preset = ecosystemPresetFromName(presetName.c_str());
    readFloatField(node, "resolutionMeters", resolutionMeters);
    readFloatField(node, "simulationYears", simulationYears);
    readFloatField(node, "regenerationSpeed", regenerationSpeed);
    readFloatField(node, "speciesDiversity", speciesDiversity);
    readFloatField(node, "competitionIntensity", competitionIntensity);
    readFloatField(node, "competitionRadiusMeters", competitionRadiusMeters);
    readFloatField(node, "forestDensity", forestDensity);
    readFloatField(node, "canopyCoverage", canopyCoverage);
    readFloatField(node, "disturbanceIntensity", disturbanceIntensity);
    readFloatField(node, "seasonalResponse", seasonalResponse);
    readFloatField(node, "rootSoilInfluence", rootSoilInfluence);
    readIntField(node, "initialSuccessionStage", initialSuccessionStage);
    std::string disturbanceName;
    if (documentJsonReadString(node, "disturbanceType", disturbanceName)) {
        if (disturbanceName == "none" || disturbanceName == "None") {
            disturbanceType = EcosystemDisturbanceType::None;
        } else if (disturbanceName == "mortality" ||
                   disturbanceName == "Mortality") {
            disturbanceType = EcosystemDisturbanceType::Mortality;
        } else if (disturbanceName == "drought" ||
                   disturbanceName == "Drought") {
            disturbanceType = EcosystemDisturbanceType::Drought;
        } else if (disturbanceName == "fire" ||
                   disturbanceName == "Fire") {
            disturbanceType = EcosystemDisturbanceType::Fire;
        } else {
            disturbanceType = EcosystemDisturbanceType::Windthrow;
        }
    }
    bool fire = fireEnabled;
    if (documentJsonReadBool(node, "fireEnabled", fire)) fireEnabled = fire;
    bool feedback = rootSoilFeedback;
    if (documentJsonReadBool(node, "rootSoilFeedback", feedback))
        rootSoilFeedback = feedback;
    readUintField(node, "enabledSpeciesMask", enabledSpeciesMask);
    sanitize();
}

geojson::Value EcosystemConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setString(root, "preset", ecosystemPresetName(preset));
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "simulationYears", simulationYears);
    setNumber(root, "regenerationSpeed", regenerationSpeed);
    setNumber(root, "speciesDiversity", speciesDiversity);
    setNumber(root, "competitionIntensity", competitionIntensity);
    setNumber(root, "competitionRadiusMeters", competitionRadiusMeters);
    setNumber(root, "forestDensity", forestDensity);
    setNumber(root, "canopyCoverage", canopyCoverage);
    setNumber(root, "disturbanceIntensity", disturbanceIntensity);
    setNumber(root, "seasonalResponse", seasonalResponse);
    setNumber(root, "rootSoilInfluence", rootSoilInfluence);
    setNumber(root, "initialSuccessionStage", initialSuccessionStage);
    const char* disturbance = "windthrow";
    switch (disturbanceType) {
        case EcosystemDisturbanceType::None: disturbance = "none"; break;
        case EcosystemDisturbanceType::Mortality:
            disturbance = "mortality"; break;
        case EcosystemDisturbanceType::Drought: disturbance = "drought"; break;
        case EcosystemDisturbanceType::Fire: disturbance = "fire"; break;
        default: break;
    }
    setString(root, "disturbanceType", disturbance);
    setBool(root, "fireEnabled", fireEnabled);
    setBool(root, "rootSoilFeedback", rootSoilFeedback);
    setNumber(root, "enabledSpeciesMask",
              static_cast<double>(enabledSpeciesMask));
    return root;
}
