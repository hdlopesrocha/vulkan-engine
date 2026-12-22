#include "src/world/weather/document/DailyCycleSample.hpp"

#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value num(double v) {
    geojson::Value x; x.type = geojson::Value::Type::Number; x.number = v; return x;
}
geojson::Value str(const std::string& s) {
    geojson::Value x; x.type = geojson::Value::Type::String; x.string = s; return x;
}
bool readNum(const geojson::Value& node, const char* key, float& out,
             bool required, std::string* error) {
    double v = 0.0;
    if (documentJsonReadNumber(node, key, v)) { out = static_cast<float>(v); return true; }
    if (required) {
        if (error) *error = std::string("daily cycle field '") + key +
                            "' is missing or not a number";
        return false;
    }
    return true;
}
} // namespace

bool DailyCycleSample::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (static_cast<int>(phase) < 0 || static_cast<int>(phase) >= kDailyCyclePhaseCount)
        return fail("daily cycle phase invalid");
    const float values[] = {hour, temperatureOffsetC, humidityOffset,
                            windSpeedScale, cloudOffset, precipitationScale};
    for (float v : values) if (!std::isfinite(v))
        return fail("daily cycle sample contains a non-finite value");
    if (hour < 0.0f || hour >= 24.0f)
        return fail("daily cycle hour must be in [0,24)");
    if (windSpeedScale < 0.0f || windSpeedScale > 10.0f)
        return fail("daily cycle windSpeedScale out of range");
    if (cloudOffset < -1.0f || cloudOffset > 1.0f)
        return fail("daily cycle cloudOffset out of range");
    if (precipitationScale < 0.0f || precipitationScale > 10.0f)
        return fail("daily cycle precipitationScale out of range");
    if (humidityOffset < -1.0f || humidityOffset > 1.0f)
        return fail("daily cycle humidityOffset out of range");
    if (temperatureOffsetC < -40.0f || temperatureOffsetC > 40.0f)
        return fail("daily cycle temperatureOffsetC out of range");
    return true;
}

geojson::Value DailyCycleSample::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "phase", str(dailyCyclePhaseName(phase)));
    documentJsonSetMember(out, "hour", num(hour));
    documentJsonSetMember(out, "temperatureOffsetC", num(temperatureOffsetC));
    documentJsonSetMember(out, "humidityOffset", num(humidityOffset));
    documentJsonSetMember(out, "windSpeedScale", num(windSpeedScale));
    documentJsonSetMember(out, "cloudOffset", num(cloudOffset));
    documentJsonSetMember(out, "precipitationScale", num(precipitationScale));
    return out;
}

bool DailyCycleSample::fromJson(const geojson::Value& node,
                                DailyCycleSample& out,
                                std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "daily cycle sample must be a JSON object";
        return false;
    }
    DailyCycleSample loaded;
    std::string phaseName;
    if (!documentJsonReadString(node, "phase", phaseName) ||
        !dailyCyclePhaseFromName(phaseName, loaded.phase)) {
        if (error) *error = "daily cycle sample phase is missing or invalid";
        return false;
    }
    if (!readNum(node, "hour", loaded.hour, true, error) ||
        !readNum(node, "temperatureOffsetC", loaded.temperatureOffsetC, true, error) ||
        !readNum(node, "humidityOffset", loaded.humidityOffset, true, error) ||
        !readNum(node, "windSpeedScale", loaded.windSpeedScale, true, error) ||
        !readNum(node, "cloudOffset", loaded.cloudOffset, true, error) ||
        !readNum(node, "precipitationScale", loaded.precipitationScale, true, error))
        return false;
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
