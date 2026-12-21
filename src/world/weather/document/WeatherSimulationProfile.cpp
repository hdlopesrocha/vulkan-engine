#include "src/world/weather/document/WeatherSimulationProfile.hpp"

#include <cmath>
#include <string>

#include "src/world/scenes/document/SceneJson.hpp"

namespace {
geojson::Value num(double v) {
    geojson::Value x; x.type = geojson::Value::Type::Number; x.number = v; return x;
}
geojson::Value boolean(bool v) {
    geojson::Value x; x.type = geojson::Value::Type::Bool; x.boolean = v; return x;
}
} // namespace

bool WeatherSimulationProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (!std::isfinite(fixedStepSeconds) || fixedStepSeconds < 1.0f ||
        fixedStepSeconds > 3600.0f)
        return fail("simulation.fixedStepSeconds must be 1..3600");
    if (!std::isfinite(transitionSeconds) || transitionSeconds < 0.0f ||
        transitionSeconds > 120.0f)
        return fail("simulation.transitionSeconds must be 0..120");
    return true;
}

geojson::Value WeatherSimulationProfile::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    sceneJsonSetMember(out, "fixedStepSeconds", num(fixedStepSeconds));
    sceneJsonSetMember(out, "transitionSeconds", num(transitionSeconds));
    geojson::Value seed; seed.type = geojson::Value::Type::String;
    seed.string = std::to_string(defaultSeed);
    sceneJsonSetMember(out, "defaultSeed", seed);
    sceneJsonSetMember(out, "weatherAuto", boolean(weatherAuto));
    sceneJsonSetMember(out, "astronomyAuto", boolean(astronomyAuto));
    return out;
}

bool WeatherSimulationProfile::fromJson(const geojson::Value& node,
                                        WeatherSimulationProfile& out,
                                        std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "simulation must be a JSON object";
        return false;
    }
    WeatherSimulationProfile loaded;
    double value = 0.0;
    if (sceneJsonReadNumber(node, "fixedStepSeconds", value))
        loaded.fixedStepSeconds = static_cast<float>(value);
    else if (sceneJsonMember(node, "fixedStepSeconds")) {
        if (error) *error = "simulation.fixedStepSeconds must be a number";
        return false;
    }
    if (sceneJsonReadNumber(node, "transitionSeconds", value))
        loaded.transitionSeconds = static_cast<float>(value);
    else if (sceneJsonMember(node, "transitionSeconds")) {
        if (error) *error = "simulation.transitionSeconds must be a number";
        return false;
    }
    if (const geojson::Value* seedNode = sceneJsonMember(node, "defaultSeed")) {
        if (seedNode->type == geojson::Value::Type::String) {
            try {
                loaded.defaultSeed = std::stoull(seedNode->string);
            } catch (...) {
                if (error) *error = "simulation.defaultSeed invalid";
                return false;
            }
        } else if (sceneJsonIsFiniteNumber(*seedNode) && seedNode->number >= 0.0) {
            loaded.defaultSeed = static_cast<uint64_t>(seedNode->number);
        } else {
            if (error) *error = "simulation.defaultSeed invalid";
            return false;
        }
    }
    sceneJsonReadBool(node, "weatherAuto", loaded.weatherAuto);
    sceneJsonReadBool(node, "astronomyAuto", loaded.astronomyAuto);
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
