#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}
double finiteOr(double value, double fallback) {
    return std::isfinite(value) ? value : fallback;
}
float clampF(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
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
} // namespace

void HydrologyEvolutionConfig::sanitize() {
    resolutionMeters = clampF(resolutionMeters, 64.0f, 8.0f, 128.0f);
    channelSampleSpacingMeters =
        clampF(channelSampleSpacingMeters, 16.0f, 2.0f,
               std::max(2.0f, resolutionMeters));
    simulationYears =
        std::clamp(finiteOr(simulationYears, 200.0), 0.25, 1.0e6);
    timeStepYears =
        std::clamp(finiteOr(timeStepYears, 25.0), 0.05,
                   simulationYears);
    maxSteps = std::clamp(maxSteps, 1, 64);
    seasonalFloodPhase = std::isfinite(seasonalFloodPhase)
                             ? std::remainder(seasonalFloodPhase, 1.0f)
                             : 0.0f;
    if (static_cast<int>(preset) >=
        static_cast<int>(HydrologyLandscapePreset::Count)) {
        preset = HydrologyLandscapePreset::MeanderingPlain;
    }
    auto finitePosition = [](float value, float fallback) {
        return std::clamp(finiteOr(value, fallback), -65536.0f, 65536.0f);
    };
    regionMinX = finitePosition(regionMinX, -4096.0f);
    regionMinZ = finitePosition(regionMinZ, -4096.0f);
    regionMaxX = finitePosition(regionMaxX, 4096.0f);
    regionMaxZ = finitePosition(regionMaxZ, 4096.0f);
    if (regionMaxX < regionMinX) std::swap(regionMinX, regionMaxX);
    if (regionMaxZ < regionMinZ) std::swap(regionMinZ, regionMaxZ);
    migrationRate = clampF(migrationRate, 1.0f, 0.0f, 8.0f);
    migrationErosionIntensity =
        clampF(migrationErosionIntensity, 1.0f, 0.0f, 8.0f);
    cutoffThresholdMeters =
        clampF(cutoffThresholdMeters, 16.0f, 1.0f, 512.0f);
    meanderCurvatureGain =
        clampF(meanderCurvatureGain, 1.0f, 0.1f, 8.0f);
    erosionIntensity = clampF(erosionIntensity, 1.0f, 0.0f, 8.0f);
    rockResistanceScale = clampF(rockResistanceScale, 1.0f, 0.05f, 8.0f);
    upliftRateMetersPerYear =
        clampF(upliftRateMetersPerYear, 0.0f, -0.01f, 0.01f);
    waterfallSlopeThreshold =
        clampF(waterfallSlopeThreshold, 0.30f, 0.02f, 4.0f);
    waterfallRetreatRate =
        clampF(waterfallRetreatRate, 1.0f, 0.0f, 8.0f);
    erosionIterationsPerStep =
        std::clamp(erosionIterationsPerStep, 1, 8);
    sedimentTransport =
        clampF(sedimentTransport, 1.0f, 0.0f, 8.0f);
    sedimentDeposition =
        clampF(sedimentDeposition, 1.0f, 0.0f, 8.0f);
    grainSortingStrength =
        clampF(grainSortingStrength, 1.0f, 0.0f, 4.0f);
    floodFrequency = clampF(floodFrequency, 0.5f, 0.0f, 1.0f);
    floodplainDeposition =
        clampF(floodplainDeposition, 1.0f, 0.0f, 8.0f);
    leveeFormation = clampF(leveeFormation, 0.6f, 0.0f, 4.0f);
    floodplainSoilFormation =
        clampF(floodplainSoilFormation, 0.5f, 0.0f, 4.0f);
    seasonalFlooding = clampF(seasonalFlooding, 0.35f, 0.0f, 1.0f);
    channelCapacityScale =
        clampF(channelCapacityScale, 1.0f, 0.05f, 8.0f);
    floodDepthScale = clampF(floodDepthScale, 1.0f, 0.05f, 8.0f);
    lakeEvolution = clampF(lakeEvolution, 1.0f, 0.0f, 4.0f);
    lakeSedimentFilling = clampF(lakeSedimentFilling, 1.0f, 0.0f, 8.0f);
    wetlandFormation = clampF(wetlandFormation, 0.7f, 0.0f, 4.0f);
    groundwaterStrength = clampF(groundwaterStrength, 1.0f, 0.0f, 4.0f);
    groundwaterDepthScale =
        clampF(groundwaterDepthScale, 1.0f, 0.05f, 8.0f);
    seasonalWaterTableAmplitude =
        clampF(seasonalWaterTableAmplitude, 0.35f, 0.0f, 4.0f);
    deltaDevelopment = clampF(deltaDevelopment, 1.0f, 0.0f, 8.0f);
    coastalRedistribution =
        clampF(coastalRedistribution, 0.5f, 0.0f, 4.0f);
}

int HydrologyEvolutionConfig::effectiveStepCount() const {
    const double step = effectiveTimeStepYears();
    if (!(step > 0.0)) return 1;
    const double raw = std::ceil(std::max(0.25, simulationYears) / step);
    return std::clamp(static_cast<int>(std::lround(raw)), 1, maxSteps);
}

double HydrologyEvolutionConfig::effectiveTimeStepYears() const {
    const double years = std::clamp(finiteOr(simulationYears, 200.0), 0.25,
                                    1.0e6);
    const double requested =
        std::clamp(finiteOr(timeStepYears, 25.0), 0.05, years);
    const double minStep = years / static_cast<double>(std::max(maxSteps, 1));
    return std::max(requested, minStep);
}

geojson::Value HydrologyEvolutionConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "channelSampleSpacingMeters", channelSampleSpacingMeters);
    setNumber(root, "simulationYears", simulationYears);
    setNumber(root, "timeStepYears", timeStepYears);
    setNumber(root, "maxSteps", maxSteps);
    setNumber(root, "seasonalFloodPhase", seasonalFloodPhase);
    setBool(root, "regionalUpdateEnabled", regionalUpdateEnabled);
    setNumber(root, "regionMinX", regionMinX);
    setNumber(root, "regionMinZ", regionMinZ);
    setNumber(root, "regionMaxX", regionMaxX);
    setNumber(root, "regionMaxZ", regionMaxZ);
    setBool(root, "riverMigration", riverMigration);
    setNumber(root, "migrationRate", migrationRate);
    setNumber(root, "migrationErosionIntensity", migrationErosionIntensity);
    setNumber(root, "cutoffThresholdMeters", cutoffThresholdMeters);
    setNumber(root, "meanderCurvatureGain", meanderCurvatureGain);
    setNumber(root, "erosionIntensity", erosionIntensity);
    setNumber(root, "rockResistanceScale", rockResistanceScale);
    setNumber(root, "upliftRateMetersPerYear", upliftRateMetersPerYear);
    setNumber(root, "waterfallSlopeThreshold", waterfallSlopeThreshold);
    setNumber(root, "waterfallRetreatRate", waterfallRetreatRate);
    setBool(root, "useExistingErosionSolver", useExistingErosionSolver);
    setNumber(root, "erosionIterationsPerStep", erosionIterationsPerStep);
    setNumber(root, "sedimentTransport", sedimentTransport);
    setNumber(root, "sedimentDeposition", sedimentDeposition);
    setBool(root, "grainSizeSorting", grainSizeSorting);
    setNumber(root, "grainSortingStrength", grainSortingStrength);
    setNumber(root, "floodFrequency", floodFrequency);
    setNumber(root, "floodplainDeposition", floodplainDeposition);
    setNumber(root, "leveeFormation", leveeFormation);
    setNumber(root, "floodplainSoilFormation", floodplainSoilFormation);
    setNumber(root, "seasonalFlooding", seasonalFlooding);
    setNumber(root, "channelCapacityScale", channelCapacityScale);
    setNumber(root, "floodDepthScale", floodDepthScale);
    setNumber(root, "lakeEvolution", lakeEvolution);
    setNumber(root, "lakeSedimentFilling", lakeSedimentFilling);
    setNumber(root, "wetlandFormation", wetlandFormation);
    setNumber(root, "groundwaterStrength", groundwaterStrength);
    setNumber(root, "groundwaterDepthScale", groundwaterDepthScale);
    setNumber(root, "seasonalWaterTableAmplitude",
              seasonalWaterTableAmplitude);
    setNumber(root, "deltaDevelopment", deltaDevelopment);
    setNumber(root, "coastalRedistribution", coastalRedistribution);
    setString(root, "preset", hydrologyLandscapePresetKey(preset));
    return root;
}

void HydrologyEvolutionConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    double number = 0.0;
    if (documentJsonReadNumber(node, "seed", number))
        seed = static_cast<std::uint32_t>(std::max(0.0, number));
    readFloat(node, "resolutionMeters", resolutionMeters);
    readFloat(node, "channelSampleSpacingMeters", channelSampleSpacingMeters);
    readDouble(node, "simulationYears", simulationYears);
    readDouble(node, "timeStepYears", timeStepYears);
    readInt(node, "maxSteps", maxSteps);
    readFloat(node, "seasonalFloodPhase", seasonalFloodPhase);
    flag = regionalUpdateEnabled;
    if (documentJsonReadBool(node, "regionalUpdateEnabled", flag))
        regionalUpdateEnabled = flag;
    readFloat(node, "regionMinX", regionMinX);
    readFloat(node, "regionMinZ", regionMinZ);
    readFloat(node, "regionMaxX", regionMaxX);
    readFloat(node, "regionMaxZ", regionMaxZ);
    flag = riverMigration;
    if (documentJsonReadBool(node, "riverMigration", flag))
        riverMigration = flag;
    readFloat(node, "migrationRate", migrationRate);
    readFloat(node, "migrationErosionIntensity", migrationErosionIntensity);
    readFloat(node, "cutoffThresholdMeters", cutoffThresholdMeters);
    readFloat(node, "meanderCurvatureGain", meanderCurvatureGain);
    readFloat(node, "erosionIntensity", erosionIntensity);
    readFloat(node, "rockResistanceScale", rockResistanceScale);
    readFloat(node, "upliftRateMetersPerYear", upliftRateMetersPerYear);
    readFloat(node, "waterfallSlopeThreshold", waterfallSlopeThreshold);
    readFloat(node, "waterfallRetreatRate", waterfallRetreatRate);
    flag = useExistingErosionSolver;
    if (documentJsonReadBool(node, "useExistingErosionSolver", flag))
        useExistingErosionSolver = flag;
    readInt(node, "erosionIterationsPerStep", erosionIterationsPerStep);
    readFloat(node, "sedimentTransport", sedimentTransport);
    readFloat(node, "sedimentDeposition", sedimentDeposition);
    flag = grainSizeSorting;
    if (documentJsonReadBool(node, "grainSizeSorting", flag))
        grainSizeSorting = flag;
    readFloat(node, "grainSortingStrength", grainSortingStrength);
    readFloat(node, "floodFrequency", floodFrequency);
    readFloat(node, "floodplainDeposition", floodplainDeposition);
    readFloat(node, "leveeFormation", leveeFormation);
    readFloat(node, "floodplainSoilFormation", floodplainSoilFormation);
    readFloat(node, "seasonalFlooding", seasonalFlooding);
    readFloat(node, "channelCapacityScale", channelCapacityScale);
    readFloat(node, "floodDepthScale", floodDepthScale);
    readFloat(node, "lakeEvolution", lakeEvolution);
    readFloat(node, "lakeSedimentFilling", lakeSedimentFilling);
    readFloat(node, "wetlandFormation", wetlandFormation);
    readFloat(node, "groundwaterStrength", groundwaterStrength);
    readFloat(node, "groundwaterDepthScale", groundwaterDepthScale);
    readFloat(node, "seasonalWaterTableAmplitude",
              seasonalWaterTableAmplitude);
    readFloat(node, "deltaDevelopment", deltaDevelopment);
    readFloat(node, "coastalRedistribution", coastalRedistribution);
    std::string presetKey;
    if (documentJsonReadString(node, "preset", presetKey))
        preset = hydrologyLandscapePresetFromKey(presetKey.c_str());
    sanitize();
}
