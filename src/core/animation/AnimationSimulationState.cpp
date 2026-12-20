#include "src/core/animation/AnimationSimulationState.hpp"

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
uint64_t mix(uint64_t h, const void* data, size_t n) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t mixStr(uint64_t h, const std::string& s) {
    h = mix(h, s.data(), s.size());
    const unsigned char sep = 0xffu;
    return mix(h, &sep, 1u);
}
} // namespace

AnimationSimulationState::AnimationSimulationState() {
    channels.type = geojson::Value::Type::Object;
}

double AnimationSimulationState::channel(const std::string& name, double fallback) const {
    const geojson::Value* v = animationJsonMember(channels, name.c_str());
    if (v && animationJsonIsFiniteNumber(*v)) return v->number;
    return fallback;
}

bool AnimationSimulationState::equals(const AnimationSimulationState& other,
                                      double eps) const {
    auto close = [eps](double a, double b) { return std::fabs(a - b) <= eps; };
    return stepCount == other.stepCount && seed == other.seed &&
        weatherEnabled == other.weatherEnabled &&
        weatherPreset == other.weatherPreset && season == other.season &&
        timeOfDay == other.timeOfDay && presetIndex == other.presetIndex &&
        seasonIndex == other.seasonIndex && timeOfDayIndex == other.timeOfDayIndex &&
        close(simulationTime, other.simulationTime) &&
        close(rain, other.rain) && close(snow, other.snow) &&
        close(fogDensity, other.fogDensity) && close(cloudCoverage, other.cloudCoverage) &&
        close(windSpeed, other.windSpeed) && close(windAmplitude, other.windAmplitude) &&
        close(waterWaveAmplitude, other.waterWaveAmplitude) &&
        close(temperatureC, other.temperatureC) && close(dayPhase, other.dayPhase) &&
        close(daylight, other.daylight) && close(sunElevationDeg, other.sunElevationDeg) &&
        close(sunAzimuthDeg, other.sunAzimuthDeg);
}

uint64_t AnimationSimulationState::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = mix(h, &simulationTime, sizeof(simulationTime));
    h = mix(h, &stepCount, sizeof(stepCount));
    h = mix(h, &seed, sizeof(seed));
    h = mixStr(h, weatherPreset);
    h = mixStr(h, season);
    h = mixStr(h, timeOfDay);
    for (double d : {rain, snow, fogDensity, cloudCoverage, windSpeed, windAmplitude,
                     waterWaveAmplitude, temperatureC, dayPhase, daylight,
                     sunElevationDeg, sunAzimuthDeg})
        h = mix(h, &d, sizeof(d));
    const uint8_t flag = weatherEnabled ? 1u : 0u;
    h = mix(h, &flag, 1u);
    return h;
}

void AnimationSimulationState::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("simulationTime"); w.number(simulationTime);
    w.key("fixedTimeStep"); w.number(fixedTimeStep);
    w.key("stepCount"); w.string(std::to_string(stepCount));
    w.key("seed"); w.string(std::to_string(seed));
    w.key("weatherEnabled"); w.boolean(weatherEnabled);
    w.key("weatherPreset"); w.string(weatherPreset);
    w.key("season"); w.string(season);
    w.key("timeOfDay"); w.string(timeOfDay);
    w.key("presetIndex"); w.integer(presetIndex);
    w.key("seasonIndex"); w.integer(seasonIndex);
    w.key("timeOfDayIndex"); w.integer(timeOfDayIndex);
    w.key("rain"); w.number(rain);
    w.key("snow"); w.number(snow);
    w.key("fogDensity"); w.number(fogDensity);
    w.key("cloudCoverage"); w.number(cloudCoverage);
    w.key("windSpeed"); w.number(windSpeed);
    w.key("windAmplitude"); w.number(windAmplitude);
    w.key("waterWaveAmplitude"); w.number(waterWaveAmplitude);
    w.key("temperatureC"); w.number(temperatureC);
    w.key("dayPhase"); w.number(dayPhase);
    w.key("daylight"); w.number(daylight);
    w.key("sunElevationDeg"); w.number(sunElevationDeg);
    w.key("sunAzimuthDeg"); w.number(sunAzimuthDeg);
    w.key("channels"); animationWriteJson(w, channels);
    w.endObject();
}

bool AnimationSimulationState::readJson(const geojson::Value& node,
                                        AnimationSimulationState& out,
                                        std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "simulation state must be an object";
        return false;
    }
    AnimationSimulationState s;
    animationJsonReadNumber(node, "simulationTime", s.simulationTime);
    animationJsonReadNumber(node, "fixedTimeStep", s.fixedTimeStep);
    if (const auto* v = animationJsonMember(node, "stepCount")) {
        if (v->type == geojson::Value::Type::String) {
            try { s.stepCount = std::stoull(v->string); } catch (...) { return false; }
        } else if (animationJsonIsFiniteNumber(*v) && v->number >= 0.0)
            s.stepCount = static_cast<uint64_t>(v->number);
    }
    if (const auto* v = animationJsonMember(node, "seed")) {
        if (v->type == geojson::Value::Type::String) {
            try { s.seed = std::stoull(v->string); } catch (...) { return false; }
        } else if (animationJsonIsFiniteNumber(*v) && v->number >= 0.0)
            s.seed = static_cast<uint64_t>(v->number);
    }
    animationJsonReadBool(node, "weatherEnabled", s.weatherEnabled);
    animationJsonReadString(node, "weatherPreset", s.weatherPreset);
    animationJsonReadString(node, "season", s.season);
    animationJsonReadString(node, "timeOfDay", s.timeOfDay);
    if (const auto* v = animationJsonMember(node, "presetIndex");
        v && animationJsonIsFiniteNumber(*v)) s.presetIndex = static_cast<int>(v->number);
    if (const auto* v = animationJsonMember(node, "seasonIndex");
        v && animationJsonIsFiniteNumber(*v)) s.seasonIndex = static_cast<int>(v->number);
    if (const auto* v = animationJsonMember(node, "timeOfDayIndex");
        v && animationJsonIsFiniteNumber(*v)) s.timeOfDayIndex = static_cast<int>(v->number);
    animationJsonReadNumber(node, "rain", s.rain);
    animationJsonReadNumber(node, "snow", s.snow);
    animationJsonReadNumber(node, "fogDensity", s.fogDensity);
    animationJsonReadNumber(node, "cloudCoverage", s.cloudCoverage);
    animationJsonReadNumber(node, "windSpeed", s.windSpeed);
    animationJsonReadNumber(node, "windAmplitude", s.windAmplitude);
    animationJsonReadNumber(node, "waterWaveAmplitude", s.waterWaveAmplitude);
    animationJsonReadNumber(node, "temperatureC", s.temperatureC);
    animationJsonReadNumber(node, "dayPhase", s.dayPhase);
    animationJsonReadNumber(node, "daylight", s.daylight);
    animationJsonReadNumber(node, "sunElevationDeg", s.sunElevationDeg);
    animationJsonReadNumber(node, "sunAzimuthDeg", s.sunAzimuthDeg);
    if (const auto* v = animationJsonMember(node, "channels"); v && v->isObject())
        s.channels = *v;
    out = std::move(s);
    return true;
}
