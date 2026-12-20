#include "src/core/animation/AnimationSimulationRuntime.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "src/core/animation/AnimationJson.hpp"

namespace {
double readNumEither(const geojson::Value& a, const char* keyA,
                     const geojson::Value& b, const char* keyB,
                     const geojson::Value& c, const char* keyC,
                     double fallback) {
    double out = fallback;
    if (animationJsonReadNumber(a, keyA, out)) return out;
    if (animationJsonReadNumber(b, keyB, out)) return out;
    if (animationJsonReadNumber(c, keyC, out)) return out;
    return fallback;
}
int parsePreset(const geojson::Value& object, int fallback) {
    const auto* v = animationJsonMember(object, "preset");
    if (!v) return fallback;
    if (v->type == geojson::Value::Type::String) {
        static const char* names[] = {"Clear", "Partly Cloudy", "PartlyCloudy", "Overcast",
                                      "Rain", "Storm", "Fog", "Snow"};
        static const int ids[] = {0, 1, 1, 2, 3, 4, 5, 6};
        for (int i = 0; i < 8; ++i)
            if (v->string == names[i]) return ids[i];
    }
    if (animationJsonIsFiniteNumber(*v))
        return std::clamp(static_cast<int>(std::llround(v->number)), 0, 6);
    return fallback;
}
int parseSeason(const geojson::Value& object, int fallback) {
    const auto* v = animationJsonMember(object, "season");
    if (!v) return fallback;
    if (v->type == geojson::Value::Type::String) {
        const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
        for (int i = 0; i < 4; ++i) if (v->string == names[i]) return i;
    }
    if (animationJsonIsFiniteNumber(*v))
        return std::clamp(static_cast<int>(std::llround(v->number)), 0, 3);
    return fallback;
}
int parseTimeOfDay(const geojson::Value& object, int fallback) {
    const auto* v = animationJsonMember(object, "timeOfDay");
    if (!v) return fallback;
    if (v->type == geojson::Value::Type::String) {
        const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
        for (int i = 0; i < 6; ++i) if (v->string == names[i]) return i;
        static const char* lower[] = {"dawn", "morning", "noon", "afternoon", "sunset", "night"};
        for (int i = 0; i < 6; ++i) if (v->string == lower[i]) return i;
    }
    if (animationJsonIsFiniteNumber(*v))
        return std::clamp(static_cast<int>(std::llround(v->number)), 0, 5);
    return fallback;
}
const char* presetName(int i) {
    static const char* names[] = {"Clear", "PartlyCloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
    return names[std::clamp(i, 0, 6)];
}
const char* seasonName(int i) {
    static const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
    return names[std::clamp(i, 0, 3)];
}
const char* timeName(int i) {
    static const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
    return names[std::clamp(i, 0, 5)];
}
double presetRain(int i) {
    switch (i) { case 3: return 0.55; case 4: return 1.0; case 5: return 0.15; default: return 0.0; }
}
double presetSnow(int i) { return i == 6 ? 0.8 : (i == 4 ? 0.1 : 0.0); }
double presetCloud(int i) {
    static const double v[] = {0.10, 0.45, 0.85, 0.92, 0.98, 0.70, 0.85};
    return v[std::clamp(i, 0, 6)];
}
double presetWindMul(int i) {
    static const double v[] = {0.6, 1.0, 1.25, 1.4, 1.9, 0.8, 1.3};
    return v[std::clamp(i, 0, 6)];
}
double timeDaylight(int i) {
    static const double v[] = {0.35, 0.80, 1.0, 0.90, 0.30, 0.05};
    return v[std::clamp(i, 0, 5)];
}
double timeElevation(int i) {
    static const double v[] = {5.0, 30.0, 75.0, 45.0, 8.0, -25.0};
    return v[std::clamp(i, 0, 5)];
}
double timeAzimuth(int i) {
    static const double v[] = {80.0, 110.0, 180.0, 225.0, 280.0, 350.0};
    return v[std::clamp(i, 0, 5)];
}
double seasonTemperatureOffset(int i) {
    static const double v[] = {8.0, 4.0, 0.0, -8.0};
    return v[std::clamp(i, 0, 3)];
}
double unitHash(uint64_t x) {
    x ^= x >> 33u; x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33u; x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33u;
    return static_cast<double>(x & 0xffffffull) / 16777215.0;
}
} // namespace

double AnimationSimulationRuntime::deterministicNoise(uint64_t seed, uint64_t step,
                                                      const std::string& channel) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : channel) { h ^= c; h *= 1099511628211ull; }
    h ^= seed + 0x9e3779b97f4a7c15ull; h *= 1099511628211ull;
    h ^= step; h *= 1099511628211ull;
    return unitHash(h) * 2.0 - 1.0;
}

void AnimationSimulationRuntime::configure(const AnimationSimulationConfig& config,
                                           double frameDurationSeconds,
                                           uint64_t fallbackSeed) {
    config_ = config;
    if (config_.weather.type != geojson::Value::Type::Object) {
        config_.weather = geojson::Value{};
        config_.weather.type = geojson::Value::Type::Object;
    }
    frameDurationSeconds_ = frameDurationSeconds > 0.0 ? frameDurationSeconds : 1.0 / 30.0;
    fixedTimeStep_ = config_.effectiveFixedTimeStep(frameDurationSeconds_);
    seed_ = config_.seed != 0 ? config_.seed : fallbackSeed;
    parseBaseConfig();
    reset();
}

void AnimationSimulationRuntime::parseBaseConfig() {
    static const geojson::Value empty = [] {
        geojson::Value v; v.type = geojson::Value::Type::Object; return v;
    }();
    weatherVariation_ = 0.08;
    animationJsonReadNumber(config_.weather, "variation", weatherVariation_);
    weatherVariation_ = std::clamp(weatherVariation_, 0.0, 1.0);

    const int preset = parsePreset(config_.weather, 1);
    const int season = parseSeason(config_.weather, 1);
    const int timeOfDay = parseTimeOfDay(config_.weather, 3);
    baseRain_ = readNumEither(config_.weather, "rain", config_.particles, "rain",
                              empty, "", presetRain(preset));
    baseSnow_ = readNumEither(config_.weather, "snow", config_.snow, "amount",
                              empty, "", presetSnow(preset));
    baseFogDensity_ = readNumEither(config_.fog, "density", config_.weather, "fogDensity",
                                    empty, "", 4.0e-5);
    baseCloudCoverage_ = readNumEither(config_.clouds, "coverage", config_.weather, "cloudCoverage",
                                       empty, "", presetCloud(preset));
    baseWindSpeed_ = readNumEither(config_.wind, "speed", config_.weather, "windSpeed",
                                   empty, "", 0.75 * presetWindMul(preset));
    baseWindAmplitude_ = readNumEither(config_.wind, "amplitude", config_.wind, "fbmAmplitude",
                                       config_.weather, "windAmplitude", 16.0 * presetWindMul(preset));
    baseWaterWave_ = readNumEither(config_.water, "waveAmplitude", config_.weather, "waterWaveAmplitude",
                                   empty, "", 1.0);
    baseTemperature_ = readNumEither(config_.weather, "temperatureC", config_.snow, "temperatureC",
                                     empty, "", 20.0 + seasonTemperatureOffset(season) -
                                     static_cast<double>(timeOfDay) * 2.0);

    double perDay = 0.0;
    animationJsonReadNumber(config_.dayNight, "secondsPerDay", perDay);
    bool enabled = perDay > 0.0;
    animationJsonReadBool(config_.dayNight, "enabled", enabled);
    dayNightEnabled_ = enabled && perDay > 0.0;
    dayNightSecondsPerDay_ = dayNightEnabled_ ? perDay : 0.0;
    double startHour = 12.0;
    if (!animationJsonReadNumber(config_.dayNight, "startHour", startHour))
        startHour = static_cast<double>(timeOfDay == 0 ? 6 : timeOfDay == 1 ? 9 :
                                        timeOfDay == 2 ? 12 : timeOfDay == 3 ? 15 :
                                        timeOfDay == 4 ? 18 : 23);
    dayNightStartHour_ = std::clamp(startHour, 0.0, 24.0);
    dayNightRate_ = 1.0;
    if (const auto* rate = animationJsonMember(config_.dayNight, "rate");
        rate && animationJsonIsFiniteNumber(*rate))
        dayNightRate_ = rate->number;

    state_.weatherPreset = presetName(preset);
    state_.presetIndex = preset;
    state_.season = seasonName(season);
    state_.seasonIndex = season;
    state_.timeOfDay = timeName(timeOfDay);
    state_.timeOfDayIndex = timeOfDay;
    state_.weatherEnabled = true;
    animationJsonReadBool(config_.weather, "enabled", state_.weatherEnabled);
}

void AnimationSimulationRuntime::reset() {
    state_ = AnimationSimulationState{};
    state_.fixedTimeStep = fixedTimeStep_;
    state_.seed = seed_;
    state_.weatherEnabled = true;
    state_.weatherPreset = presetName(parsePreset(config_.weather, 1));
    state_.presetIndex = parsePreset(config_.weather, 1);
    state_.season = seasonName(parseSeason(config_.weather, 1));
    state_.seasonIndex = parseSeason(config_.weather, 1);
    state_.timeOfDay = timeName(parseTimeOfDay(config_.weather, 3));
    state_.timeOfDayIndex = parseTimeOfDay(config_.weather, 3);
    animationJsonReadBool(config_.weather, "enabled", state_.weatherEnabled);
    state_.stepCount = 0;
    state_.simulationTime = 0.0;
    recomputeState();
}

void AnimationSimulationRuntime::recomputeState() {
    const double step = static_cast<double>(state_.stepCount);
    const double time = step * fixedTimeStep_;
    const double nWind = deterministicNoise(seed_, state_.stepCount, "wind");
    const double nCloud = deterministicNoise(seed_, state_.stepCount, "clouds");
    const double nFog = deterministicNoise(seed_, state_.stepCount, "fog");
    const double nRain = deterministicNoise(seed_, state_.stepCount, "rain");
    const double nSnow = deterministicNoise(seed_, state_.stepCount, "snow");
    const double nWater = deterministicNoise(seed_, state_.stepCount, "water");
    const double slow = 0.5 + 0.5 * std::sin(time * 0.37 + static_cast<double>(seed_ % 97) * 0.1);

    const bool enabled = state_.weatherEnabled;
    const double var = enabled ? weatherVariation_ : 0.0;
    const double precipitationScale = enabled ? 1.0 : 0.0;
    state_.rain = std::clamp(std::max(baseRain_, presetRain(state_.presetIndex) * 0.5) *
                             (1.0 + var * 0.5 * nRain) * precipitationScale, 0.0, 1.0);
    state_.snow = std::clamp(std::max(baseSnow_, presetSnow(state_.presetIndex) * 0.5) *
                             (1.0 + var * 0.5 * nSnow) * precipitationScale, 0.0, 1.0);
    state_.fogDensity = std::max(0.0, baseFogDensity_ * (1.0 + var * 0.5 * nFog));
    state_.cloudCoverage = std::clamp(std::max(baseCloudCoverage_, presetCloud(state_.presetIndex) * 0.4) *
                                      (1.0 + var * 0.5 * nCloud), 0.0, 1.0);
    state_.windSpeed = std::max(0.0, baseWindSpeed_ * (1.0 + var * nWind + 0.15 * slow * var));
    state_.windAmplitude = std::max(0.0, baseWindAmplitude_ * (1.0 + var * nWind));
    state_.waterWaveAmplitude = std::max(0.0, baseWaterWave_ * (1.0 + var * nWater));
    state_.temperatureC = baseTemperature_ + var * 4.0 * deterministicNoise(seed_, state_.stepCount, "temperature");

    double hour = dayNightStartHour_;
    if (dayNightEnabled_ && dayNightSecondsPerDay_ > 0.0) {
        const double days = time * dayNightRate_ / dayNightSecondsPerDay_;
        hour = std::fmod(dayNightStartHour_ + days * 24.0, 24.0);
        if (hour < 0.0) hour += 24.0;
    } else {
        hour = std::fmod(time / 3600.0 + static_cast<double>(state_.timeOfDayIndex) * 3.0 + 12.0, 24.0);
    }
    state_.dayPhase = hour / 24.0;
    const double sunAngle = (hour - 6.0) / 12.0 * 3.14159265358979323846;
    state_.daylight = dayNightEnabled_
        ? std::clamp(std::sin(sunAngle), 0.0, 1.0)
        : timeDaylight(state_.timeOfDayIndex);
    state_.sunElevationDeg = dayNightEnabled_
        ? std::clamp(std::sin(sunAngle) * 85.0, -30.0, 85.0)
        : timeElevation(state_.timeOfDayIndex);
    state_.sunAzimuthDeg = dayNightEnabled_
        ? std::fmod(hour / 24.0 * 360.0 + 180.0, 360.0)
        : timeAzimuth(state_.timeOfDayIndex);
    state_.simulationTime = time;
    state_.stepCount = state_.stepCount; // preserved

    // Populate extra channels from configured blocks so downstream systems can
    // consume a flat deterministic map without re-parsing project JSON.
    geojson::Value channels;
    channels.type = geojson::Value::Type::Object;
    auto setChannel = [&](const char* name, double value) {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = value;
        animationJsonSetMember(channels, name, std::move(v));
    };
    setChannel("rain", state_.rain);
    setChannel("snow", state_.snow);
    setChannel("fogDensity", state_.fogDensity);
    setChannel("cloudCoverage", state_.cloudCoverage);
    setChannel("windSpeed", state_.windSpeed);
    setChannel("windAmplitude", state_.windAmplitude);
    setChannel("waterWaveAmplitude", state_.waterWaveAmplitude);
    setChannel("temperatureC", state_.temperatureC);
    setChannel("daylight", state_.daylight);
    setChannel("dayPhase", state_.dayPhase);
    setChannel("sunElevationDeg", state_.sunElevationDeg);
    setChannel("sunAzimuthDeg", state_.sunAzimuthDeg);
    state_.channels = std::move(channels);
}

void AnimationSimulationRuntime::stepOnce() {
    ++state_.stepCount;
    recomputeState();
}

void AnimationSimulationRuntime::seekTo(double animationTimeSeconds) {
    const double target = std::max(0.0, animationTimeSeconds);
    uint64_t targetSteps = 0;
    if (fixedTimeStep_ > 0.0)
        targetSteps = static_cast<uint64_t>(std::floor((target + 1.0e-9) / fixedTimeStep_));
    state_.stepCount = targetSteps;
    recomputeState();
}

void AnimationSimulationRuntime::advanceTo(double animationTimeSeconds) {
    const double target = std::max(0.0, animationTimeSeconds);
    uint64_t targetSteps = 0;
    if (fixedTimeStep_ > 0.0)
        targetSteps = static_cast<uint64_t>(std::floor((target + 1.0e-9) / fixedTimeStep_));
    if (targetSteps < state_.stepCount) {
        state_.stepCount = targetSteps;
        recomputeState();
        return;
    }
    while (state_.stepCount < targetSteps) stepOnce();
}

void AnimationSimulationRuntime::applyWeatherOverride(bool enabled) {
    state_.weatherEnabled = enabled;
    recomputeState();
}

void AnimationSimulationRuntime::setWeatherPreset(const std::string& preset) {
    static const char* names[] = {"Clear", "PartlyCloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
    for (int i = 0; i < 7; ++i) {
        if (preset == names[i] || (preset == "Partly Cloudy" && i == 1)) {
            state_.presetIndex = i;
            state_.weatherPreset = names[i];
            break;
        }
    }
    recomputeState();
}

void AnimationSimulationRuntime::setSeason(const std::string& season) {
    const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
    for (int i = 0; i < 4; ++i) {
        if (season == names[i]) {
            state_.seasonIndex = i;
            state_.season = names[i];
            baseTemperature_ = 20.0 + seasonTemperatureOffset(i);
            break;
        }
    }
    recomputeState();
}

void AnimationSimulationRuntime::setTimeOfDay(const std::string& timeOfDay) {
    const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
    for (int i = 0; i < 6; ++i) {
        if (timeOfDay == names[i]) {
            state_.timeOfDayIndex = i;
            state_.timeOfDay = names[i];
            break;
        }
    }
    recomputeState();
}

bool AnimationSimulationRuntime::restoreState(const AnimationSimulationState& state) {
    if (state.fixedTimeStep > 0.0 &&
        std::fabs(state.fixedTimeStep - fixedTimeStep_) > 1e-12) return false;
    state_ = state;
    state_.seed = seed_;
    recomputeState();
    return true;
}
