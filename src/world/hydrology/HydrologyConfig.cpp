#include "src/world/hydrology/HydrologyConfig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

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

void readFloat(const geojson::Value& object, const char* key, float& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value))
        field = static_cast<float>(value);
}

void readUint32(const geojson::Value& object, const char* key,
                std::uint32_t& field) {
    double value = 0.0;
    if (documentJsonReadNumber(object, key, value) && value >= 0.0 &&
        value < 4294967296.0) {
        field = static_cast<std::uint32_t>(std::llround(value));
    }
}

void readBool(const geojson::Value& object, const char* key, bool& field) {
    bool value = field;
    if (documentJsonReadBool(object, key, value)) field = value;
}

} // namespace

void HydrologyConfig::sanitize() {
    resolutionMeters =
        clampFinite(resolutionMeters, 32.0f, 8.0f, 128.0f);
    if (static_cast<unsigned int>(flowAlgorithm) >=
        static_cast<unsigned int>(HydrologyFlowAlgorithm::Count)) {
        flowAlgorithm = HydrologyFlowAlgorithm::D8;
    }
    if (static_cast<unsigned int>(depressionMode) >=
        static_cast<unsigned int>(HydrologyDepressionMode::Count)) {
        depressionMode = HydrologyDepressionMode::PreserveBasins;
    }
    flowExponent = clampFinite(flowExponent, 4.0f, 1.0f, 16.0f);
    minChannelContributingAreaMeters2 =
        clampFinite(minChannelContributingAreaMeters2, 300000.0f, 1000.0f,
                    1.0e10f);
    headwaterThreshold =
        clampFinite(headwaterThreshold, 0.35f, 0.01f, 1.0f);
    riverWidthScale = clampFinite(riverWidthScale, 1.0f, 0.05f, 10.0f);
    riverWidthGrowth = clampFinite(riverWidthGrowth, 0.5f, 0.05f, 2.0f);
    headwaterWidthMeters =
        clampFinite(headwaterWidthMeters, 4.0f, 0.25f, 64.0f);
    minRiverWidthMeters =
        clampFinite(minRiverWidthMeters, 3.0f, 0.1f, 64.0f);
    maxRiverWidthMeters =
        clampFinite(maxRiverWidthMeters, 80.0f, minRiverWidthMeters, 512.0f);
    confluenceWidening =
        clampFinite(confluenceWidening, 0.25f, 0.0f, 2.0f);
    lakeSensitivity = clampFinite(lakeSensitivity, 0.5f, 0.0f, 1.0f);
    wetlandSensitivity =
        clampFinite(wetlandSensitivity, 0.5f, 0.0f, 1.0f);
    moistureInfluenceDistance =
        clampFinite(moistureInfluenceDistance, 200.0f, 10.0f, 5000.0f);
    geologicalInfluenceStrength =
        clampFinite(geologicalInfluenceStrength, 0.6f, 0.0f, 1.0f);
    erosionInfluenceStrength =
        clampFinite(erosionInfluenceStrength, 0.5f, 0.0f, 1.0f);
    coastalMarginMeters =
        clampFinite(coastalMarginMeters, 0.5f, 0.0f, 100.0f);
    maxRenderedLakes = std::min<std::uint32_t>(maxRenderedLakes, 512u);
    maxPaintedRiverSegments =
        std::min<std::uint32_t>(maxPaintedRiverSegments, 2048u);
}

void HydrologyConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    readBool(node, "enabled", enabled);
    readUint32(node, "seed", seed);
    readFloat(node, "resolutionMeters", resolutionMeters);
    std::string name;
    if (documentJsonReadString(node, "flowAlgorithm", name)) {
        HydrologyFlowAlgorithm parsed = flowAlgorithm;
        if (hydrologyFlowAlgorithmFromName(name.c_str(), parsed))
            flowAlgorithm = parsed;
    }
    if (documentJsonReadString(node, "depressionMode", name)) {
        HydrologyDepressionMode parsed = depressionMode;
        if (hydrologyDepressionModeFromName(name.c_str(), parsed))
            depressionMode = parsed;
    }
    readFloat(node, "flowExponent", flowExponent);
    readFloat(node, "minChannelContributingAreaMeters2",
              minChannelContributingAreaMeters2);
    readFloat(node, "headwaterThreshold", headwaterThreshold);
    readFloat(node, "riverWidthScale", riverWidthScale);
    readFloat(node, "riverWidthGrowth", riverWidthGrowth);
    readFloat(node, "headwaterWidthMeters", headwaterWidthMeters);
    readFloat(node, "minRiverWidthMeters", minRiverWidthMeters);
    readFloat(node, "maxRiverWidthMeters", maxRiverWidthMeters);
    readFloat(node, "confluenceWidening", confluenceWidening);
    readFloat(node, "lakeSensitivity", lakeSensitivity);
    readFloat(node, "wetlandSensitivity", wetlandSensitivity);
    readFloat(node, "moistureInfluenceDistance", moistureInfluenceDistance);
    readFloat(node, "geologicalInfluenceStrength",
              geologicalInfluenceStrength);
    readFloat(node, "erosionInfluenceStrength", erosionInfluenceStrength);
    readFloat(node, "coastalMarginMeters", coastalMarginMeters);
    readBool(node, "paintRivers", paintRivers);
    readBool(node, "stampLakes", stampLakes);
    readUint32(node, "maxRenderedLakes", maxRenderedLakes);
    readUint32(node, "maxPaintedRiverSegments", maxPaintedRiverSegments);
    sanitize();
}

geojson::Value HydrologyConfig::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    setBool(out, "enabled", enabled);
    setNumber(out, "seed", static_cast<double>(seed));
    setNumber(out, "resolutionMeters", resolutionMeters);
    setString(out, "flowAlgorithm",
              hydrologyFlowAlgorithmName(flowAlgorithm));
    setString(out, "depressionMode",
              hydrologyDepressionModeName(depressionMode));
    setNumber(out, "flowExponent", flowExponent);
    setNumber(out, "minChannelContributingAreaMeters2",
              minChannelContributingAreaMeters2);
    setNumber(out, "headwaterThreshold", headwaterThreshold);
    setNumber(out, "riverWidthScale", riverWidthScale);
    setNumber(out, "riverWidthGrowth", riverWidthGrowth);
    setNumber(out, "headwaterWidthMeters", headwaterWidthMeters);
    setNumber(out, "minRiverWidthMeters", minRiverWidthMeters);
    setNumber(out, "maxRiverWidthMeters", maxRiverWidthMeters);
    setNumber(out, "confluenceWidening", confluenceWidening);
    setNumber(out, "lakeSensitivity", lakeSensitivity);
    setNumber(out, "wetlandSensitivity", wetlandSensitivity);
    setNumber(out, "moistureInfluenceDistance", moistureInfluenceDistance);
    setNumber(out, "geologicalInfluenceStrength",
              geologicalInfluenceStrength);
    setNumber(out, "erosionInfluenceStrength", erosionInfluenceStrength);
    setNumber(out, "coastalMarginMeters", coastalMarginMeters);
    setBool(out, "paintRivers", paintRivers);
    setBool(out, "stampLakes", stampLakes);
    setNumber(out, "maxRenderedLakes", static_cast<double>(maxRenderedLakes));
    setNumber(out, "maxPaintedRiverSegments",
              static_cast<double>(maxPaintedRiverSegments));
    return out;
}
