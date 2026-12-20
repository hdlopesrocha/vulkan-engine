#include "src/core/animation/AnimationSimulationConfig.hpp"

#include <cmath>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
void normalizeObject(geojson::Value& value) {
    if (!value.isObject()) {
        value = geojson::Value{};
        value.type = geojson::Value::Type::Object;
    }
}
uint64_t fnvStr(uint64_t h, const std::string& s) {
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    h ^= 0xffu; h *= 1099511628211ull;
    return h;
}
} // namespace

AnimationSimulationConfig::AnimationSimulationConfig() {
    normalizeObject(weather);
    normalizeObject(wind);
    normalizeObject(water);
    normalizeObject(clouds);
    normalizeObject(fog);
    normalizeObject(snow);
    normalizeObject(dayNight);
    normalizeObject(particles);
}

double AnimationSimulationConfig::effectiveFixedTimeStep(double frameDurationSeconds) const {
    if (fixedTimeStep > 0.0) return fixedTimeStep;
    if (frameDurationSeconds > 0.0) return frameDurationSeconds;
    return 1.0 / 30.0;
}

bool AnimationSimulationConfig::validate(std::string* error) const {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(fixedTimeStep) || fixedTimeStep < 0.0 ||
        fixedTimeStep > 1.0)
        return fail("simulation fixedTimeStep out of range");
    if (fixedTimeStep > 0.0 && fixedTimeStep < 1.0e-5)
        return fail("simulation fixedTimeStep too small");
    const geojson::Value* blocks[] = {
        &weather, &wind, &water, &clouds, &fog, &snow, &dayNight, &particles
    };
    for (const geojson::Value* block : blocks) {
        if (!block->isObject()) return fail("simulation blocks must be JSON objects");
    }
    return true;
}

uint64_t AnimationSimulationConfig::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : std::string("simulation")) { h ^= c; h *= 1099511628211ull; }
    auto mixBytes = [&](const void* data, size_t n) {
        const auto* p = static_cast<const unsigned char*>(data);
        for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    };
    mixBytes(&fixedTimeStep, sizeof(fixedTimeStep));
    mixBytes(&seed, sizeof(seed));
    const uint8_t flags = static_cast<uint8_t>((deterministic ? 1u : 0u) |
                                               (checkpointsEnabled ? 2u : 0u));
    mixBytes(&flags, 1u);
    for (const geojson::Value* v : {&weather, &wind, &water, &clouds, &fog,
                                    &snow, &dayNight, &particles})
        h = fnvStr(h, animationJsonString(*v));
    return h;
}

void AnimationSimulationConfig::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("fixedTimeStep"); w.number(fixedTimeStep);
    w.key("seed"); w.string(std::to_string(seed));
    w.key("deterministic"); w.boolean(deterministic);
    w.key("checkpointsEnabled"); w.boolean(checkpointsEnabled);
    w.key("weather"); animationWriteJson(w, weather);
    w.key("wind"); animationWriteJson(w, wind);
    w.key("water"); animationWriteJson(w, water);
    w.key("clouds"); animationWriteJson(w, clouds);
    w.key("fog"); animationWriteJson(w, fog);
    w.key("snow"); animationWriteJson(w, snow);
    w.key("dayNight"); animationWriteJson(w, dayNight);
    w.key("particles"); animationWriteJson(w, particles);
    w.endObject();
}

bool AnimationSimulationConfig::readJson(const geojson::Value& node,
                                         AnimationSimulationConfig& out,
                                         std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("simulation must be an object");
    AnimationSimulationConfig c;
    if (const auto* v = animationJsonMember(node, "fixedTimeStep")) {
        if (!animationJsonIsFiniteNumber(*v)) return fail("simulation fixedTimeStep invalid");
        c.fixedTimeStep = v->number;
    }
    if (const auto* v = animationJsonMember(node, "seed")) {
        if (v->type == geojson::Value::Type::String) {
            try { c.seed = std::stoull(v->string); }
            catch (...) { return fail("simulation seed invalid"); }
        } else if (animationJsonIsFiniteNumber(*v) && v->number >= 0.0)
            c.seed = static_cast<uint64_t>(v->number);
        else return fail("simulation seed invalid");
    }
    if (const auto* v = animationJsonMember(node, "deterministic");
        v && v->type == geojson::Value::Type::Bool)
        c.deterministic = v->boolean;
    if (const auto* v = animationJsonMember(node, "checkpointsEnabled");
        v && v->type == geojson::Value::Type::Bool)
        c.checkpointsEnabled = v->boolean;
    auto readBlock = [&](const char* key, geojson::Value& dst) {
        if (const auto* v = animationJsonMember(node, key)) {
            if (!v->isObject()) return false;
            dst = *v;
        }
        return true;
    };
    if (!readBlock("weather", c.weather) || !readBlock("wind", c.wind) ||
        !readBlock("water", c.water) || !readBlock("clouds", c.clouds) ||
        !readBlock("fog", c.fog) || !readBlock("snow", c.snow) ||
        !readBlock("dayNight", c.dayNight) || !readBlock("particles", c.particles))
        return fail("simulation blocks must be JSON objects");
    if (!c.validate(error)) return false;
    out = std::move(c);
    return true;
}
