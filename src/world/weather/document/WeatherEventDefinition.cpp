#include "src/world/weather/document/WeatherEventDefinition.hpp"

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
bool readNum(const geojson::Value& node, const char* key, float& out,
             bool required, std::string* error) {
    double v = 0.0;
    if (documentJsonReadNumber(node, key, v)) { out = static_cast<float>(v); return true; }
    if (required) {
        if (error) *error = std::string("weather event field '") + key +
                            "' is missing or not a number";
        return false;
    }
    return true;
}
} // namespace

bool WeatherEventDefinition::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (static_cast<int>(type) < 0 || static_cast<int>(type) >= kWeatherEventTypeCount)
        return fail("weather event type invalid");
    if (!std::isfinite(probability) || probability < 0.0f || probability > 1.0f)
        return fail("weather event probability must be 0..1");
    const float values[] = {
        minDurationHours, maxDurationHours, temperatureOffsetC, humidityOffset,
        windScale, precipitationScale, cloudOffset, dustAmount, snowScale};
    for (float v : values) if (!std::isfinite(v))
        return fail("weather event contains a non-finite value");
    if (minDurationHours <= 0.0f || maxDurationHours < minDurationHours ||
        maxDurationHours > 24.0f * 366.0f)
        return fail("weather event duration range invalid");
    if (windScale < 0.0f || windScale > 10.0f || snowScale < 0.0f ||
        snowScale > 10.0f || precipitationScale < 0.0f ||
        precipitationScale > 10.0f)
        return fail("weather event multiplier out of range");
    if (humidityOffset < -1.0f || humidityOffset > 1.0f ||
        cloudOffset < -1.0f || cloudOffset > 1.0f)
        return fail("weather event humidity/cloud offset must be -1..1");
    if (temperatureOffsetC < -50.0f || temperatureOffsetC > 50.0f)
        return fail("weather event temperatureOffsetC out of range");
    if (dustAmount < 0.0f || dustAmount > 4.0f)
        return fail("weather event dustAmount out of range");
    return true;
}

geojson::Value WeatherEventDefinition::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "type", str(weatherEventTypeName(type)));
    documentJsonSetMember(out, "enabled", boolean(enabled));
    documentJsonSetMember(out, "probability", num(probability));
    documentJsonSetMember(out, "minDurationHours", num(minDurationHours));
    documentJsonSetMember(out, "maxDurationHours", num(maxDurationHours));
    documentJsonSetMember(out, "temperatureOffsetC", num(temperatureOffsetC));
    documentJsonSetMember(out, "humidityOffset", num(humidityOffset));
    documentJsonSetMember(out, "windScale", num(windScale));
    documentJsonSetMember(out, "precipitationScale", num(precipitationScale));
    documentJsonSetMember(out, "cloudOffset", num(cloudOffset));
    documentJsonSetMember(out, "dustAmount", num(dustAmount));
    documentJsonSetMember(out, "snowScale", num(snowScale));
    documentJsonSetMember(out, "lightning", boolean(lightning));
    documentJsonSetMember(out, "description", str(description));
    return out;
}

bool WeatherEventDefinition::fromJson(const geojson::Value& node,
                                      WeatherEventDefinition& out,
                                      std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "weather event entry must be a JSON object";
        return false;
    }
    WeatherEventDefinition loaded;
    std::string typeName;
    if (!documentJsonReadString(node, "type", typeName) ||
        !weatherEventTypeFromName(typeName, loaded.type)) {
        if (error) *error = "weather event type is missing or invalid";
        return false;
    }
    if (!documentJsonReadBool(node, "enabled", loaded.enabled))
        loaded.enabled = true;
    if (!readNum(node, "probability", loaded.probability, true, error) ||
        !readNum(node, "minDurationHours", loaded.minDurationHours, false, error) ||
        !readNum(node, "maxDurationHours", loaded.maxDurationHours, false, error) ||
        !readNum(node, "temperatureOffsetC", loaded.temperatureOffsetC, false, error) ||
        !readNum(node, "humidityOffset", loaded.humidityOffset, false, error) ||
        !readNum(node, "windScale", loaded.windScale, false, error) ||
        !readNum(node, "precipitationScale", loaded.precipitationScale, false, error) ||
        !readNum(node, "cloudOffset", loaded.cloudOffset, false, error) ||
        !readNum(node, "dustAmount", loaded.dustAmount, false, error) ||
        !readNum(node, "snowScale", loaded.snowScale, false, error))
        return false;
    documentJsonReadBool(node, "lightning", loaded.lightning);
    documentJsonReadString(node, "description", loaded.description);
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
