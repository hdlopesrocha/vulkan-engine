#include "src/world/scenes/StadiumWeatherControls.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {

float readUnit(const geojson::Value& object, const char* key, float fallback) {
    double value = 0.0;
    if (!documentJsonReadNumber(object, key, value) || !std::isfinite(value))
        return fallback;
    return std::clamp(static_cast<float>(value), 0.0f, 1.0f);
}

uint32_t quantize(float value) {
    return static_cast<uint32_t>(
        std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

}  // namespace

StadiumWeatherControls StadiumWeatherControls::defaults() {
    return StadiumWeatherControls{};
}

bool StadiumWeatherControls::load(const geojson::Value& block) {
    if (!block.isObject()) return false;
    bool enabledValue = true;
    if (documentJsonReadBool(block, "enabled", enabledValue))
        enabled = enabledValue;
    intensity = readUnit(block, "intensity", intensity);
    dust = readUnit(block, "dust", dust);
    dirt = readUnit(block, "dirt", dirt);
    moisture = readUnit(block, "moisture", moisture);
    rain = readUnit(block, "rain", rain);
    sun = readUnit(block, "sun", sun);
    oxidation = readUnit(block, "oxidation", oxidation);
    scratches = readUnit(block, "scratches", scratches);
    wear = readUnit(block, "wear", wear);
    variation = readUnit(block, "variation", variation);
    sanitize();
    return true;
}

void StadiumWeatherControls::sanitize() {
    auto clampUnit = [](float& v) {
        if (!std::isfinite(v)) v = 0.0f;
        v = std::clamp(v, 0.0f, 1.0f);
    };
    clampUnit(intensity);
    clampUnit(dust);
    clampUnit(dirt);
    clampUnit(moisture);
    clampUnit(rain);
    clampUnit(sun);
    clampUnit(oxidation);
    clampUnit(scratches);
    clampUnit(wear);
    clampUnit(variation);
}

glm::uvec3 StadiumWeatherControls::packedYZW() const {
    const uint32_t y = quantize(dust) |
                       (quantize(dirt) << 8u) |
                       (quantize(moisture) << 16u) |
                       (quantize(rain) << 24u);
    const uint32_t z = quantize(sun) |
                       (quantize(oxidation) << 8u) |
                       (quantize(scratches) << 16u) |
                       (quantize(wear) << 24u);
    const uint32_t w = quantize(intensity) |
                       (quantize(variation) << 8u) |
                       (enabled ? (1u << 16u) : (1u << 17u));
    return glm::uvec3(y, z, w);
}
