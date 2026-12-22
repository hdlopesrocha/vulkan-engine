#include "src/world/weather/document/WeatherDistribution.hpp"

#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value num(double v) {
    geojson::Value x; x.type = geojson::Value::Type::Number; x.number = v; return x;
}
bool readNum(const geojson::Value& node, const char* key, float& out,
             bool required, std::string* error) {
    double v = 0.0;
    if (documentJsonReadNumber(node, key, v)) { out = static_cast<float>(v); return true; }
    if (required) {
        if (error) *error = std::string("weatherDistribution field '") + key +
                            "' is missing or not a number";
        return false;
    }
    return true;
}
} // namespace

float WeatherDistribution::probability(weather::Preset preset) const {
    const size_t index = static_cast<size_t>(preset);
    return index < presetProbabilities.size() ? presetProbabilities[index] : 0.0f;
}

float WeatherDistribution::probabilitySum() const {
    float sum = 0.0f;
    for (float p : presetProbabilities) sum += p;
    return sum;
}

bool WeatherDistribution::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    float sum = 0.0f;
    for (float p : presetProbabilities) {
        if (!std::isfinite(p) || p < 0.0f || p > 1.0f)
            return fail("weatherDistribution preset probability must be 0..1");
        sum += p;
    }
    if (sum <= 0.0f)
        return fail("weatherDistribution preset probabilities must sum to > 0");
    const float values[] = {
        minDurationMinutes, maxDurationMinutes, changeProbability,
        transitionSeconds, minRainIntensity, maxRainIntensity,
        minSnowIntensity, maxSnowIntensity, windGustStrength,
        humidityChange, temperatureVariationC};
    for (float v : values) if (!std::isfinite(v))
        return fail("weatherDistribution contains a non-finite value");
    if (minDurationMinutes < 1.0f || maxDurationMinutes < minDurationMinutes ||
        maxDurationMinutes > 60.0f * 24.0f * 31.0f)
        return fail("weatherDistribution duration range invalid");
    if (changeProbability < 0.0f || changeProbability > 1.0f)
        return fail("weatherDistribution changeProbability must be 0..1");
    if (transitionSeconds < 0.0f || transitionSeconds > 120.0f)
        return fail("weatherDistribution transitionSeconds out of range");
    if (minRainIntensity < 0.0f || maxRainIntensity < minRainIntensity ||
        maxRainIntensity > 4.0f)
        return fail("weatherDistribution rain intensity range invalid");
    if (minSnowIntensity < 0.0f || maxSnowIntensity < minSnowIntensity ||
        maxSnowIntensity > 4.0f)
        return fail("weatherDistribution snow intensity range invalid");
    if (windGustStrength < 0.0f || windGustStrength > 5.0f)
        return fail("weatherDistribution windGustStrength out of range");
    if (humidityChange < 0.0f || humidityChange > 1.0f)
        return fail("weatherDistribution humidityChange out of range");
    if (temperatureVariationC < 0.0f || temperatureVariationC > 30.0f)
        return fail("weatherDistribution temperatureVariationC out of range");
    return true;
}

geojson::Value WeatherDistribution::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    geojson::Value presets; presets.type = geojson::Value::Type::Object;
    for (int i = 0; i < weather::kPresetCount; ++i) {
        documentJsonSetMember(presets, weather::kPresetNames[i],
                           num(presetProbabilities[static_cast<size_t>(i)]));
    }
    documentJsonSetMember(out, "presets", presets);
    documentJsonSetMember(out, "minDurationMinutes", num(minDurationMinutes));
    documentJsonSetMember(out, "maxDurationMinutes", num(maxDurationMinutes));
    documentJsonSetMember(out, "changeProbability", num(changeProbability));
    documentJsonSetMember(out, "transitionSeconds", num(transitionSeconds));
    geojson::Value rain; rain.type = geojson::Value::Type::Array;
    rain.array.push_back(num(minRainIntensity));
    rain.array.push_back(num(maxRainIntensity));
    documentJsonSetMember(out, "rainIntensityRange", rain);
    geojson::Value snow; snow.type = geojson::Value::Type::Array;
    snow.array.push_back(num(minSnowIntensity));
    snow.array.push_back(num(maxSnowIntensity));
    documentJsonSetMember(out, "snowIntensityRange", snow);
    documentJsonSetMember(out, "windGustStrength", num(windGustStrength));
    documentJsonSetMember(out, "humidityChange", num(humidityChange));
    documentJsonSetMember(out, "temperatureVariationC", num(temperatureVariationC));
    return out;
}

bool WeatherDistribution::fromJson(const geojson::Value& node,
                                   WeatherDistribution& out,
                                   std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "weatherDistribution must be a JSON object";
        return false;
    }
    WeatherDistribution loaded;
    if (const geojson::Value* presets = documentJsonMember(node, "presets")) {
        if (!presets->isObject()) {
            if (error) *error = "weatherDistribution.presets must be an object";
            return false;
        }
        loaded.presetProbabilities.fill(0.0f);
        for (int i = 0; i < weather::kPresetCount; ++i) {
            double v = 0.0;
            if (!documentJsonReadNumber(*presets, weather::kPresetNames[i], v)) {
                if (error) *error = std::string("weatherDistribution missing preset '") +
                                    weather::kPresetNames[i] + "'";
                return false;
            }
            loaded.presetProbabilities[static_cast<size_t>(i)] =
                static_cast<float>(v);
        }
    }
    if (!readNum(node, "minDurationMinutes", loaded.minDurationMinutes, false, error) ||
        !readNum(node, "maxDurationMinutes", loaded.maxDurationMinutes, false, error) ||
        !readNum(node, "changeProbability", loaded.changeProbability, false, error) ||
        !readNum(node, "transitionSeconds", loaded.transitionSeconds, false, error) ||
        !readNum(node, "windGustStrength", loaded.windGustStrength, false, error) ||
        !readNum(node, "humidityChange", loaded.humidityChange, false, error) ||
        !readNum(node, "temperatureVariationC", loaded.temperatureVariationC, false, error))
        return false;
    auto readRange = [&](const char* key, float& lo, float& hi) -> bool {
        const geojson::Value* range = documentJsonMember(node, key);
        if (!range) return true;
        if (!range->isArray() || range->array.size() != 2 ||
            !documentJsonIsFiniteNumber(range->array[0]) ||
            !documentJsonIsFiniteNumber(range->array[1])) {
            if (error) *error = std::string("weatherDistribution.") + key +
                                " must be a two-number array";
            return false;
        }
        lo = static_cast<float>(range->array[0].number);
        hi = static_cast<float>(range->array[1].number);
        return true;
    };
    if (!readRange("rainIntensityRange", loaded.minRainIntensity,
                   loaded.maxRainIntensity) ||
        !readRange("snowIntensityRange", loaded.minSnowIntensity,
                   loaded.maxSnowIntensity))
        return false;
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
