#include "src/world/weather/document/WeatherAuroraConfig.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value num(double v) {
    geojson::Value x; x.type = geojson::Value::Type::Number; x.number = v; return x;
}
geojson::Value str(const std::string& s) {
    geojson::Value x; x.type = geojson::Value::Type::String; x.string = s; return x;
}
geojson::Value boolean(bool v) {
    geojson::Value x; x.type = geojson::Value::Type::Bool; x.boolean = v; return x;
}
geojson::Value vec3(const glm::vec3& v) {
    geojson::Value out; out.type = geojson::Value::Type::Array;
    for (int i = 0; i < 3; ++i) out.array.push_back(num(v[i]));
    return out;
}
bool readVec3(const geojson::Value* node, glm::vec3& out) {
    if (!node || !node->isArray() || node->array.size() < 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (!documentJsonIsFiniteNumber(node->array[static_cast<size_t>(i)]))
            return false;
        out[i] = static_cast<float>(node->array[static_cast<size_t>(i)].number);
    }
    return true;
}
std::string auroraTypeSlug(AuroraType type) {
    switch (type) {
        case AuroraType::Ifs: return "ifs";
        case AuroraType::RidgedNoise: return "ridged-noise";
        case AuroraType::Plasma: return "plasma-curtain";
        case AuroraType::PlasmaVortex: return "plasma-vortex";
        case AuroraType::VerticalVolumetric: return "vertical-volumetric";
        case AuroraType::Count: break;
    }
    return "ifs";
}
bool parseAuroraType(const std::string& raw, AuroraType& out) {
    std::string s;
    s.reserve(raw.size());
    for (unsigned char c : raw) {
        if (c == ' ' || c == '_' || c == '-') continue;
        s.push_back(static_cast<char>(std::tolower(c)));
    }
    if (s == "ifs" || s == "fractal" || s == "ifsfractal" || s == "0") {
        out = AuroraType::Ifs; return true;
    }
    if (s == "ridged" || s == "noise" || s == "ridgednoise" || s == "1") {
        out = AuroraType::RidgedNoise; return true;
    }
    if (s == "plasma" || s == "curtain" || s == "plasmacurtain" || s == "2") {
        out = AuroraType::Plasma; return true;
    }
    if (s == "vortex" || s == "swirl" || s == "plasmavortex" || s == "3") {
        out = AuroraType::PlasmaVortex; return true;
    }
    if (s == "vertical" || s == "volumetric" || s == "verticalvolumetric" || s == "4") {
        out = AuroraType::VerticalVolumetric; return true;
    }
    return false;
}
} // namespace

bool WeatherAuroraConfig::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (!std::isfinite(propensity) || propensity < 0.0f || propensity > 1.0f)
        return fail("aurora.propensity must be 0..1");
    if (!std::isfinite(geomagneticLatitudeDeg) || geomagneticLatitudeDeg < -90.0f ||
        geomagneticLatitudeDeg > 90.0f)
        return fail("aurora.geomagneticLatitudeDeg out of range");
    if (!std::isfinite(minimumSunElevationDeg) || minimumSunElevationDeg > 10.0f ||
        minimumSunElevationDeg < -30.0f)
        return fail("aurora.minimumSunElevationDeg out of range");
    if (!std::isfinite(activity.baseLevel) || !std::isfinite(activity.maximumLevel) ||
        activity.baseLevel < 0.0f || activity.baseLevel > 1.0f ||
        activity.maximumLevel < activity.baseLevel || activity.maximumLevel > 1.0f)
        return fail("aurora activity base/maximum level invalid");
    if (!std::isfinite(activity.eventProbability) ||
        activity.eventProbability < 0.0f || activity.eventProbability > 1.0f)
        return fail("aurora.activity.eventProbability must be 0..1");
    if (!std::isfinite(activity.minDurationMinutes) ||
        !std::isfinite(activity.maxDurationMinutes) ||
        activity.minDurationMinutes < 1.0f ||
        activity.maxDurationMinutes < activity.minDurationMinutes ||
        activity.maxDurationMinutes > 24.0f * 60.0f)
        return fail("aurora activity duration range invalid");
    if (!std::isfinite(visibility.minimumDarkness) ||
        visibility.minimumDarkness < 0.0f || visibility.minimumDarkness > 1.0f)
        return fail("aurora.visibility.minimumDarkness must be 0..1");
    if (static_cast<int>(appearance.type) < 0 ||
        static_cast<int>(appearance.type) >= kAuroraTypeCount)
        return fail("aurora appearance type invalid");
    const float values[] = {appearance.intensity, appearance.speed,
                            appearance.coverage, appearance.height,
                            appearance.twist, appearance.glow};
    for (float v : values) if (!std::isfinite(v))
        return fail("aurora appearance contains a non-finite value");
    if (appearance.intensity < 0.0f || appearance.intensity > 5.0f ||
        appearance.speed < 0.0f || appearance.speed > 10.0f ||
        appearance.coverage < 0.0f || appearance.coverage > 1.0f ||
        appearance.height < 0.05f || appearance.height > 1.0f ||
        appearance.twist < 0.0f || appearance.twist > 4.0f ||
        appearance.glow < 0.0f || appearance.glow > 1.0f)
        return fail("aurora appearance value out of range");
    if (appearance.iterations < 8 || appearance.iterations > 48)
        return fail("aurora appearance iterations must be 8..48");
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(appearance.colorLow[i]) ||
            !std::isfinite(appearance.colorHigh[i]) ||
            appearance.colorLow[i] < 0.0f || appearance.colorHigh[i] < 0.0f)
            return fail("aurora appearance colours must be finite non-negative");
    }
    return true;
}

geojson::Value WeatherAuroraConfig::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "enabled", boolean(enabled));
    documentJsonSetMember(out, "propensity", num(propensity));
    documentJsonSetMember(out, "geomagneticLatitudeDeg", num(geomagneticLatitudeDeg));
    documentJsonSetMember(out, "minimumSunElevationDeg", num(minimumSunElevationDeg));
    geojson::Value act; act.type = geojson::Value::Type::Object;
    documentJsonSetMember(act, "baseLevel", num(activity.baseLevel));
    documentJsonSetMember(act, "maximumLevel", num(activity.maximumLevel));
    documentJsonSetMember(act, "eventProbability", num(activity.eventProbability));
    documentJsonSetMember(act, "minimumDurationMinutes", num(activity.minDurationMinutes));
    documentJsonSetMember(act, "maximumDurationMinutes", num(activity.maxDurationMinutes));
    documentJsonSetMember(out, "activity", act);
    geojson::Value vis; vis.type = geojson::Value::Type::Object;
    documentJsonSetMember(vis, "cloudAttenuation", boolean(visibility.cloudAttenuation));
    documentJsonSetMember(vis, "atmosphericAttenuation",
                       boolean(visibility.atmosphericAttenuation));
    documentJsonSetMember(vis, "minimumDarkness", num(visibility.minimumDarkness));
    documentJsonSetMember(out, "visibility", vis);
    geojson::Value app; app.type = geojson::Value::Type::Object;
    documentJsonSetMember(app, "type", str(auroraTypeSlug(appearance.type)));
    documentJsonSetMember(app, "intensity", num(appearance.intensity));
    documentJsonSetMember(app, "speed", num(appearance.speed));
    documentJsonSetMember(app, "coverage", num(appearance.coverage));
    documentJsonSetMember(app, "height", num(appearance.height));
    documentJsonSetMember(app, "twist", num(appearance.twist));
    documentJsonSetMember(app, "iterations", num(appearance.iterations));
    documentJsonSetMember(app, "glow", num(appearance.glow));
    documentJsonSetMember(app, "colorLow", vec3(appearance.colorLow));
    documentJsonSetMember(app, "colorHigh", vec3(appearance.colorHigh));
    documentJsonSetMember(out, "appearance", app);
    return out;
}

bool WeatherAuroraConfig::fromJson(const geojson::Value& node,
                                   WeatherAuroraConfig& out,
                                   std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "aurora must be a JSON object";
        return false;
    }
    WeatherAuroraConfig loaded;
    documentJsonReadBool(node, "enabled", loaded.enabled);
    auto readNumber = [&](const geojson::Value& obj, const char* key, double& dst) -> bool {
        double v = 0.0;
        if (documentJsonReadNumber(obj, key, v)) { dst = v; return true; }
        if (documentJsonMember(obj, key)) {
            if (error) *error = std::string("aurora field '") + key +
                                "' must be a number";
            return false;
        }
        return true;
    };
    double number = 0.0;
    if (!readNumber(node, "propensity", number)) return false;
    loaded.propensity = static_cast<float>(number);
    if (!readNumber(node, "geomagneticLatitudeDeg", number)) return false;
    loaded.geomagneticLatitudeDeg = static_cast<float>(number);
    if (!readNumber(node, "minimumSunElevationDeg", number)) return false;
    loaded.minimumSunElevationDeg = static_cast<float>(number);
    if (const geojson::Value* act = documentJsonMember(node, "activity")) {
        if (!act->isObject()) {
            if (error) *error = "aurora.activity must be an object";
            return false;
        }
        if (!readNumber(*act, "baseLevel", number)) return false;
        loaded.activity.baseLevel = static_cast<float>(number);
        if (!readNumber(*act, "maximumLevel", number)) return false;
        loaded.activity.maximumLevel = static_cast<float>(number);
        if (!readNumber(*act, "eventProbability", number)) return false;
        loaded.activity.eventProbability = static_cast<float>(number);
        if (!readNumber(*act, "minimumDurationMinutes", number)) return false;
        loaded.activity.minDurationMinutes = static_cast<float>(number);
        if (!readNumber(*act, "maximumDurationMinutes", number)) return false;
        loaded.activity.maxDurationMinutes = static_cast<float>(number);
    }
    if (const geojson::Value* vis = documentJsonMember(node, "visibility")) {
        if (!vis->isObject()) {
            if (error) *error = "aurora.visibility must be an object";
            return false;
        }
        documentJsonReadBool(*vis, "cloudAttenuation", loaded.visibility.cloudAttenuation);
        documentJsonReadBool(*vis, "atmosphericAttenuation",
                          loaded.visibility.atmosphericAttenuation);
        if (!readNumber(*vis, "minimumDarkness", number)) return false;
        loaded.visibility.minimumDarkness = static_cast<float>(number);
    }
    if (const geojson::Value* app = documentJsonMember(node, "appearance")) {
        if (!app->isObject()) {
            if (error) *error = "aurora.appearance must be an object";
            return false;
        }
        std::string typeName;
        if (documentJsonReadString(*app, "type", typeName)) {
            if (!parseAuroraType(typeName, loaded.appearance.type)) {
                if (error) *error = "aurora.appearance.type invalid: " + typeName;
                return false;
            }
        }
        if (!readNumber(*app, "intensity", number)) return false;
        loaded.appearance.intensity = static_cast<float>(number);
        if (!readNumber(*app, "speed", number)) return false;
        loaded.appearance.speed = static_cast<float>(number);
        if (!readNumber(*app, "coverage", number)) return false;
        loaded.appearance.coverage = static_cast<float>(number);
        if (!readNumber(*app, "height", number)) return false;
        loaded.appearance.height = static_cast<float>(number);
        if (!readNumber(*app, "twist", number)) return false;
        loaded.appearance.twist = static_cast<float>(number);
        if (!readNumber(*app, "glow", number)) return false;
        loaded.appearance.glow = static_cast<float>(number);
        double iterations = 32.0;
        if (documentJsonReadNumber(*app, "iterations", iterations) &&
            std::floor(iterations) == iterations)
            loaded.appearance.iterations = static_cast<int>(iterations);
        else if (documentJsonMember(*app, "iterations")) {
            if (error) *error = "aurora.appearance.iterations must be an integer";
            return false;
        }
        if (const geojson::Value* lo = documentJsonMember(*app, "colorLow")) {
            if (!readVec3(lo, loaded.appearance.colorLow)) {
                if (error) *error = "aurora.appearance.colorLow must be a vec3";
                return false;
            }
        }
        if (const geojson::Value* hi = documentJsonMember(*app, "colorHigh")) {
            if (!readVec3(hi, loaded.appearance.colorHigh)) {
                if (error) *error = "aurora.appearance.colorHigh must be a vec3";
                return false;
            }
        }
    }
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
