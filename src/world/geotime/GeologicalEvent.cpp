#include "src/world/geotime/GeologicalEvent.hpp"

#include <algorithm>
#include <cmath>
#include <set>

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
void setString(geojson::Value& obj, const char* key, const std::string& value) {
    geojson::Value node;
    node.type = geojson::Value::Type::String;
    node.string = value;
    documentJsonSetMember(obj, key, std::move(node));
}
void readFloat(const geojson::Value& node, const char* key, float& field) {
    double v = 0.0;
    if (documentJsonReadNumber(node, key, v))
        field = static_cast<float>(v);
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

void GeologicalEvent::sanitize() {
    const int typeValue = static_cast<int>(type);
    if (typeValue >= static_cast<int>(GeologicalEventType::Count)) {
        type = GeologicalEventType::TectonicUplift;
    }
    if (id.empty()) id = "event";
    if (label.empty()) label = geologicalEventTypeName(type);
    startTimeYears = std::max(0.0, finiteOr(startTimeYears, 0.0));
    durationYears =
        std::clamp(finiteOr(durationYears, 1.0e6), 1.0, 1.0e10);
    intensity = clampF(intensity, 1.0f, 0.0f, 8.0f);
    influence.sanitize();
    verticalDisplacementMeters =
        clampF(verticalDisplacementMeters, 250.0f, -8192.0f, 8192.0f);
    deformationWavelengthMeters =
        clampF(deformationWavelengthMeters, 4096.0f, 64.0f, 65536.0f);
    foldAmplitudeMeters =
        clampF(foldAmplitudeMeters, 120.0f, 0.0f, 4096.0f);
    foldWavelengthMeters =
        clampF(foldWavelengthMeters, 2048.0f, 32.0f, 65536.0f);
    orientationDegrees = std::isfinite(orientationDegrees)
                             ? std::remainder(orientationDegrees, 360.0f)
                             : 0.0f;
    foldPhaseRadians = std::isfinite(foldPhaseRadians)
                           ? std::remainder(foldPhaseRadians, 6.283185307f)
                           : 0.0f;
    foldSharpness = clampF(foldSharpness, 0.5f, 0.0f, 1.0f);
    if (static_cast<int>(foldStyle) >=
        static_cast<int>(GeologicalFoldStyle::Count)) {
        foldStyle = GeologicalFoldStyle::Anticline;
    }
    if (static_cast<int>(faultType) >=
        static_cast<int>(GeologicalFaultType::Count)) {
        faultType = GeologicalFaultType::Normal;
    }
    faultThrowMeters =
        clampF(faultThrowMeters, 90.0f, 0.0f, 4096.0f);
    faultZoneWidthMeters =
        clampF(faultZoneWidthMeters, 96.0f, 1.0f, 4096.0f);
    faultLengthMeters =
        clampF(faultLengthMeters, 4096.0f, 16.0f, 65536.0f);
    faultStrikeDegrees = std::isfinite(faultStrikeDegrees)
                             ? std::remainder(faultStrikeDegrees, 360.0f)
                             : 0.0f;
    strikeSlipMeters =
        clampF(strikeSlipMeters, 40.0f, -2048.0f, 2048.0f);
    faultDipDegrees = clampF(faultDipDegrees, 60.0f, 5.0f, 90.0f);
    if (static_cast<int>(depositType) >=
            static_cast<int>(GeologicalDepositType::Count)) {
        depositType = GeologicalDepositType::Sedimentary;
    }
    depositThicknessMeters =
        clampF(depositThicknessMeters, 45.0f, 0.0f, 8192.0f);
    compactionFraction =
        clampF(compactionFraction, 0.18f, 0.0f, 0.85f);
    layerDipDegrees = clampF(layerDipDegrees, 0.0f, -90.0f, 90.0f);
    layerStrikeDegrees = std::isfinite(layerStrikeDegrees)
                             ? std::remainder(layerStrikeDegrees, 360.0f)
                             : 0.0f;
    volcanicConeHeightMeters =
        clampF(volcanicConeHeightMeters, 280.0f, 0.0f, 4096.0f);
    volcanicConeRadiusMeters =
        clampF(volcanicConeRadiusMeters, 1100.0f, 16.0f, 16384.0f);
    volcanicCraterRadiusMeters =
        clampF(volcanicCraterRadiusMeters, 170.0f, 0.0f,
               volcanicConeRadiusMeters);
    volcanicCraterDepthMeters =
        clampF(volcanicCraterDepthMeters, 55.0f, 0.0f, 2048.0f);
    volcanicCalderaRadiusMeters =
        clampF(volcanicCalderaRadiusMeters, 480.0f, 0.0f, 16384.0f);
    volcanicCalderaCollapseMeters =
        clampF(volcanicCalderaCollapseMeters, 90.0f, 0.0f, 2048.0f);
    lavaFlowLengthMeters =
        clampF(lavaFlowLengthMeters, 2200.0f, 0.0f, 32768.0f);
    lavaFlowWidthMeters =
        clampF(lavaFlowWidthMeters, 320.0f, 0.0f, 8192.0f);
    lavaFlowThicknessMeters =
        clampF(lavaFlowThicknessMeters, 24.0f, 0.0f, 2048.0f);
    lavaFlowDirectionDegrees =
        std::isfinite(lavaFlowDirectionDegrees)
            ? std::remainder(lavaFlowDirectionDegrees, 360.0f)
            : 0.0f;
    glacierTemperatureThresholdC =
        clampF(glacierTemperatureThresholdC, 0.0f, -30.0f, 30.0f);
    snowAccumulationScale =
        clampF(snowAccumulationScale, 1.0f, 0.0f, 8.0f);
    glacierFlowDirectionDegrees =
        std::isfinite(glacierFlowDirectionDegrees)
            ? std::remainder(glacierFlowDirectionDegrees, 360.0f)
            : 0.0f;
    glacierErosionIntensity =
        clampF(glacierErosionIntensity, 1.0f, 0.0f, 5.0f);
    glacierFlowIterations =
        clampF(glacierFlowIterations, 3.0f, 1.0f, 12.0f);
    glacierMoraineFraction =
        clampF(glacierMoraineFraction, 0.35f, 0.0f, 1.0f);
    glacierTillThicknessMeters =
        clampF(glacierTillThicknessMeters, 18.0f, 0.0f, 1024.0f);
    glacierLakeBasinDepthMeters =
        clampF(glacierLakeBasinDepthMeters, 24.0f, 0.0f, 1024.0f);
    glacierTemperatureLapseCPerKm =
        clampF(glacierTemperatureLapseCPerKm, 6.5f, 0.0f, 15.0f);
    targetSeaLevelMeters =
        clampF(targetSeaLevelMeters, 0.0f, -4096.0f, 4096.0f);
    coastalErosionStrength =
        clampF(coastalErosionStrength, 0.6f, 0.0f, 3.0f);
    coastalDepositionStrength =
        clampF(coastalDepositionStrength, 0.6f, 0.0f, 3.0f);
    shorelineBandMeters =
        clampF(shorelineBandMeters, 350.0f, 10.0f, 8192.0f);
    coastalDepositThicknessMeters =
        clampF(coastalDepositThicknessMeters, 6.0f, 0.0f, 512.0f);
    erosionIterations = std::clamp(erosionIterations, 1, 32);
    erosionIntensity = clampF(erosionIntensity, 1.0f, 0.0f, 8.0f);
    hydraulicStrength = clampF(hydraulicStrength, 1.0f, 0.0f, 8.0f);
    thermalStrength = clampF(thermalStrength, 0.6f, 0.0f, 8.0f);
    weatheringStrength = clampF(weatheringStrength, 0.5f, 0.0f, 8.0f);
    sedimentTransportCapacity =
        clampF(sedimentTransportCapacity, 1.0f, 0.0f, 8.0f);
    depositionStrength = clampF(depositionStrength, 0.8f, 0.0f, 8.0f);
    maxErosionDepthMeters =
        clampF(maxErosionDepthMeters, 18.0f, 0.0f, 2048.0f);
    maxDepositionHeightMeters =
        clampF(maxDepositionHeightMeters, 10.0f, 0.0f, 2048.0f);
    slopeStabilityThreshold =
        clampF(slopeStabilityThreshold, 0.85f, 0.05f, 8.0f);
    rockResistanceScale =
        clampF(rockResistanceScale, 1.0f, 0.05f, 8.0f);
    erosionRateScale =
        clampF(erosionRateScale, 1.0f, 0.05f, 8.0f);
    // Remove duplicate/self dependency names deterministically.
    std::vector<std::string> cleaned;
    std::set<std::string> seen;
    for (const std::string& dep : dependencies) {
        if (dep.empty() || dep == id) continue;
        if (seen.insert(dep).second) cleaned.push_back(dep);
    }
    dependencies = std::move(cleaned);
}

double GeologicalEvent::endTimeYears() const {
    return startTimeYears + durationYears;
}

bool GeologicalEvent::validate(std::string* error) const {
    if (id.empty()) {
        if (error) *error = "event id is empty";
        return false;
    }
    if (!(durationYears > 0.0) || !std::isfinite(startTimeYears) ||
        !std::isfinite(durationYears)) {
        if (error) *error = "event '" + id + "' has invalid time range";
        return false;
    }
    if (!(intensity >= 0.0f) || !std::isfinite(intensity)) {
        if (error) *error = "event '" + id + "' has invalid intensity";
        return false;
    }
    for (const std::string& dep : dependencies) {
        if (dep == id) {
            if (error) *error = "event '" + id + "' depends on itself";
            return false;
        }
    }
    return true;
}

geojson::Value GeologicalEvent::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setString(root, "id", id);
    setString(root, "label", label);
    setString(root, "type", geologicalEventTypeKey(type));
    setNumber(root, "startTimeYears", startTimeYears);
    setNumber(root, "durationYears", durationYears);
    setBool(root, "enabled", enabled);
    setNumber(root, "intensity", intensity);
    setNumber(root, "seed", static_cast<double>(seed));
    geojson::Value deps;
    deps.type = geojson::Value::Type::Array;
    for (const std::string& dep : dependencies) {
        geojson::Value node;
        node.type = geojson::Value::Type::String;
        node.string = dep;
        deps.array.push_back(std::move(node));
    }
    documentJsonSetMember(root, "dependencies", std::move(deps));
    documentJsonSetMember(root, "influence", influence.toJson());
    setNumber(root, "verticalDisplacementMeters", verticalDisplacementMeters);
    setNumber(root, "deformationWavelengthMeters",
              deformationWavelengthMeters);
    setNumber(root, "foldAmplitudeMeters", foldAmplitudeMeters);
    setNumber(root, "foldWavelengthMeters", foldWavelengthMeters);
    setNumber(root, "orientationDegrees", orientationDegrees);
    setNumber(root, "foldPhaseRadians", foldPhaseRadians);
    setNumber(root, "foldSharpness", foldSharpness);
    setString(root, "foldStyle", geologicalFoldStyleKey(foldStyle));
    setString(root, "faultType", geologicalFaultTypeKey(faultType));
    setNumber(root, "faultThrowMeters", faultThrowMeters);
    setNumber(root, "faultZoneWidthMeters", faultZoneWidthMeters);
    setNumber(root, "faultLengthMeters", faultLengthMeters);
    setNumber(root, "faultStrikeDegrees", faultStrikeDegrees);
    setNumber(root, "strikeSlipMeters", strikeSlipMeters);
    setNumber(root, "faultDipDegrees", faultDipDegrees);
    setString(root, "depositType", geologicalDepositTypeKey(depositType));
    setNumber(root, "depositThicknessMeters", depositThicknessMeters);
    setNumber(root, "compactionFraction", compactionFraction);
    setNumber(root, "layerDipDegrees", layerDipDegrees);
    setNumber(root, "layerStrikeDegrees", layerStrikeDegrees);
    setBool(root, "unconformity", unconformity);
    setNumber(root, "volcanicConeHeightMeters", volcanicConeHeightMeters);
    setNumber(root, "volcanicConeRadiusMeters", volcanicConeRadiusMeters);
    setNumber(root, "volcanicCraterRadiusMeters", volcanicCraterRadiusMeters);
    setNumber(root, "volcanicCraterDepthMeters", volcanicCraterDepthMeters);
    setNumber(root, "volcanicCalderaRadiusMeters",
              volcanicCalderaRadiusMeters);
    setNumber(root, "volcanicCalderaCollapseMeters",
              volcanicCalderaCollapseMeters);
    setNumber(root, "lavaFlowLengthMeters", lavaFlowLengthMeters);
    setNumber(root, "lavaFlowWidthMeters", lavaFlowWidthMeters);
    setNumber(root, "lavaFlowThicknessMeters", lavaFlowThicknessMeters);
    setNumber(root, "lavaFlowDirectionDegrees", lavaFlowDirectionDegrees);
    setNumber(root, "glacierTemperatureThresholdC",
              glacierTemperatureThresholdC);
    setNumber(root, "snowAccumulationScale", snowAccumulationScale);
    setNumber(root, "glacierFlowDirectionDegrees",
              glacierFlowDirectionDegrees);
    setNumber(root, "glacierErosionIntensity", glacierErosionIntensity);
    setNumber(root, "glacierFlowIterations", glacierFlowIterations);
    setNumber(root, "glacierMoraineFraction", glacierMoraineFraction);
    setNumber(root, "glacierTillThicknessMeters",
              glacierTillThicknessMeters);
    setNumber(root, "glacierLakeBasinDepthMeters",
              glacierLakeBasinDepthMeters);
    setNumber(root, "glacierTemperatureLapseCPerKm",
              glacierTemperatureLapseCPerKm);
    setNumber(root, "targetSeaLevelMeters", targetSeaLevelMeters);
    setNumber(root, "coastalErosionStrength", coastalErosionStrength);
    setNumber(root, "coastalDepositionStrength", coastalDepositionStrength);
    setNumber(root, "shorelineBandMeters", shorelineBandMeters);
    setNumber(root, "coastalDepositThicknessMeters",
              coastalDepositThicknessMeters);
    setNumber(root, "erosionIterations", erosionIterations);
    setNumber(root, "erosionIntensity", erosionIntensity);
    setNumber(root, "hydraulicStrength", hydraulicStrength);
    setNumber(root, "thermalStrength", thermalStrength);
    setNumber(root, "weatheringStrength", weatheringStrength);
    setNumber(root, "sedimentTransportCapacity", sedimentTransportCapacity);
    setNumber(root, "depositionStrength", depositionStrength);
    setNumber(root, "maxErosionDepthMeters", maxErosionDepthMeters);
    setNumber(root, "maxDepositionHeightMeters", maxDepositionHeightMeters);
    setNumber(root, "slopeStabilityThreshold", slopeStabilityThreshold);
    setNumber(root, "rockResistanceScale", rockResistanceScale);
    setNumber(root, "erosionRateScale", erosionRateScale);
    return root;
}

void GeologicalEvent::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    std::string text;
    if (documentJsonReadString(node, "id", text)) id = text;
    if (documentJsonReadString(node, "label", text)) label = text;
    if (documentJsonReadString(node, "type", text))
        type = geologicalEventTypeFromKey(text.c_str());
    readDouble(node, "startTimeYears", startTimeYears);
    readDouble(node, "durationYears", durationYears);
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    readFloat(node, "intensity", intensity);
    double seedNumber = 0.0;
    if (documentJsonReadNumber(node, "seed", seedNumber))
        seed = static_cast<std::uint32_t>(std::max(0.0, seedNumber));
    if (const geojson::Value* deps = node.find("dependencies");
        deps && deps->isArray()) {
        dependencies.clear();
        for (const geojson::Value& dep : deps->array) {
            if (dep.type == geojson::Value::Type::String)
                dependencies.push_back(dep.string);
        }
    }
    if (const geojson::Value* influenceNode = node.find("influence");
        influenceNode && influenceNode->isObject()) {
        influence.fromJson(*influenceNode);
    }
    readFloat(node, "verticalDisplacementMeters", verticalDisplacementMeters);
    readFloat(node, "deformationWavelengthMeters",
              deformationWavelengthMeters);
    readFloat(node, "foldAmplitudeMeters", foldAmplitudeMeters);
    readFloat(node, "foldWavelengthMeters", foldWavelengthMeters);
    readFloat(node, "orientationDegrees", orientationDegrees);
    readFloat(node, "foldPhaseRadians", foldPhaseRadians);
    readFloat(node, "foldSharpness", foldSharpness);
    if (documentJsonReadString(node, "foldStyle", text))
        foldStyle = geologicalFoldStyleFromKey(text.c_str());
    if (documentJsonReadString(node, "faultType", text))
        faultType = geologicalFaultTypeFromKey(text.c_str());
    readFloat(node, "faultThrowMeters", faultThrowMeters);
    readFloat(node, "faultZoneWidthMeters", faultZoneWidthMeters);
    readFloat(node, "faultLengthMeters", faultLengthMeters);
    readFloat(node, "faultStrikeDegrees", faultStrikeDegrees);
    readFloat(node, "strikeSlipMeters", strikeSlipMeters);
    readFloat(node, "faultDipDegrees", faultDipDegrees);
    if (documentJsonReadString(node, "depositType", text))
        depositType = geologicalDepositTypeFromKey(text.c_str());
    readFloat(node, "depositThicknessMeters", depositThicknessMeters);
    readFloat(node, "compactionFraction", compactionFraction);
    readFloat(node, "layerDipDegrees", layerDipDegrees);
    readFloat(node, "layerStrikeDegrees", layerStrikeDegrees);
    flag = unconformity;
    if (documentJsonReadBool(node, "unconformity", flag)) unconformity = flag;
    readFloat(node, "volcanicConeHeightMeters", volcanicConeHeightMeters);
    readFloat(node, "volcanicConeRadiusMeters", volcanicConeRadiusMeters);
    readFloat(node, "volcanicCraterRadiusMeters", volcanicCraterRadiusMeters);
    readFloat(node, "volcanicCraterDepthMeters", volcanicCraterDepthMeters);
    readFloat(node, "volcanicCalderaRadiusMeters",
              volcanicCalderaRadiusMeters);
    readFloat(node, "volcanicCalderaCollapseMeters",
              volcanicCalderaCollapseMeters);
    readFloat(node, "lavaFlowLengthMeters", lavaFlowLengthMeters);
    readFloat(node, "lavaFlowWidthMeters", lavaFlowWidthMeters);
    readFloat(node, "lavaFlowThicknessMeters", lavaFlowThicknessMeters);
    readFloat(node, "lavaFlowDirectionDegrees", lavaFlowDirectionDegrees);
    readFloat(node, "glacierTemperatureThresholdC",
              glacierTemperatureThresholdC);
    readFloat(node, "snowAccumulationScale", snowAccumulationScale);
    readFloat(node, "glacierFlowDirectionDegrees",
              glacierFlowDirectionDegrees);
    readFloat(node, "glacierErosionIntensity", glacierErosionIntensity);
    readFloat(node, "glacierFlowIterations", glacierFlowIterations);
    readFloat(node, "glacierMoraineFraction", glacierMoraineFraction);
    readFloat(node, "glacierTillThicknessMeters",
              glacierTillThicknessMeters);
    readFloat(node, "glacierLakeBasinDepthMeters",
              glacierLakeBasinDepthMeters);
    readFloat(node, "glacierTemperatureLapseCPerKm",
              glacierTemperatureLapseCPerKm);
    readFloat(node, "targetSeaLevelMeters", targetSeaLevelMeters);
    readFloat(node, "coastalErosionStrength", coastalErosionStrength);
    readFloat(node, "coastalDepositionStrength", coastalDepositionStrength);
    readFloat(node, "shorelineBandMeters", shorelineBandMeters);
    readFloat(node, "coastalDepositThicknessMeters",
              coastalDepositThicknessMeters);
    readInt(node, "erosionIterations", erosionIterations);
    readFloat(node, "erosionIntensity", erosionIntensity);
    readFloat(node, "hydraulicStrength", hydraulicStrength);
    readFloat(node, "thermalStrength", thermalStrength);
    readFloat(node, "weatheringStrength", weatheringStrength);
    readFloat(node, "sedimentTransportCapacity", sedimentTransportCapacity);
    readFloat(node, "depositionStrength", depositionStrength);
    readFloat(node, "maxErosionDepthMeters", maxErosionDepthMeters);
    readFloat(node, "maxDepositionHeightMeters", maxDepositionHeightMeters);
    readFloat(node, "slopeStabilityThreshold", slopeStabilityThreshold);
    readFloat(node, "rockResistanceScale", rockResistanceScale);
    readFloat(node, "erosionRateScale", erosionRateScale);
    sanitize();
}
