#include "src/world/worldgen/WorldGenesisConfig.hpp"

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

} // namespace

void WorldGenesisConfig::sanitize() {
    const int qualityValue = static_cast<int>(quality);
    if (qualityValue < 0 ||
        qualityValue >= static_cast<int>(WorldGenerationQuality::Count)) {
        quality = WorldGenerationQuality::Standard;
    }
    resolutionScale = clampFinite(resolutionScale, 1.0f, 0.25f, 4.0f);
    worldSizeMeters = clampFinite(worldSizeMeters, 8192.0f, 256.0f, 65536.0f);
    chunkSizeMeters = clampFinite(chunkSizeMeters, 512.0f, 64.0f, 4096.0f);
    if (chunkSizeMeters > worldSizeMeters)
        chunkSizeMeters = worldSizeMeters;
    enabledStages &= kAllWorldGenerationStagesMask;
    regenerateStageMask &= kAllWorldGenerationStagesMask;
    regenerateStageMask &= enabledStages;
}

void WorldGenesisConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    double value = 0.0;
    if (documentJsonReadNumber(node, "seed", value) && value >= 0.0 &&
        value < 4294967296.0) {
        seed = static_cast<std::uint32_t>(std::llround(value));
    }
    std::string qualityName;
    if (documentJsonReadString(node, "quality", qualityName))
        quality = worldGenerationQualityFromName(qualityName.c_str());
    if (documentJsonReadNumber(node, "resolutionScale", value))
        resolutionScale = static_cast<float>(value);
    if (documentJsonReadNumber(node, "worldSizeMeters", value))
        worldSizeMeters = static_cast<float>(value);
    if (documentJsonReadNumber(node, "chunkSizeMeters", value))
        chunkSizeMeters = static_cast<float>(value);
    if (documentJsonReadNumber(node, "enabledStagesMask", value) &&
        value >= 0.0 && value < 65536.0) {
        enabledStages =
            static_cast<WorldGenerationStageMask>(std::llround(value));
    }
    bool preserve = preserveAuthoredLinearFeatures;
    if (documentJsonReadBool(node, "preserveAuthoredLinearFeatures", preserve))
        preserveAuthoredLinearFeatures = preserve;
    bool regional = allowRegionalGeneration;
    if (documentJsonReadBool(node, "allowRegionalGeneration", regional))
        allowRegionalGeneration = regional;
    regenerateStageMask = 0u;
    sanitize();
}

geojson::Value WorldGenesisConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setString(root, "quality", worldGenerationQualityName(quality));
    setNumber(root, "resolutionScale", resolutionScale);
    setNumber(root, "worldSizeMeters", worldSizeMeters);
    setNumber(root, "chunkSizeMeters", chunkSizeMeters);
    setNumber(root, "enabledStagesMask",
              static_cast<double>(enabledStages));
    setBool(root, "preserveAuthoredLinearFeatures",
            preserveAuthoredLinearFeatures);
    setBool(root, "allowRegionalGeneration", allowRegionalGeneration);
    return root;
}
