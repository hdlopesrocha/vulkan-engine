#include "src/world/weather/document/WeatherSeasonalPhase.hpp"

#include <algorithm>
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
        if (error) *error = std::string("seasonal phase field '") + key +
                            "' is missing or not a number";
        return false;
    }
    return true;
}
int daysInMonthFor(int month, int year = 2024) {
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0))
        return 29;
    return days[std::clamp(month, 1, 12) - 1];
}
} // namespace

bool WeatherSeasonalPhase::containsDate(int month, int day) const {
    if (month < 1 || month > 12 || day < 1 || day > 31) return false;
    const int key = month * 100 + day;
    const int start = startMonth * 100 + startDay;
    const int end = endMonth * 100 + endDay;
    if (start <= end) return key >= start && key <= end;
    return key >= start || key <= end;
}

bool WeatherSeasonalPhase::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (name.empty()) return fail("seasonal phase name is empty");
    if (static_cast<int>(type) < 0 ||
        static_cast<int>(type) >= kWeatherSeasonPhaseTypeCount)
        return fail("seasonal phase type invalid");
    if (startMonth < 1 || startMonth > 12 || endMonth < 1 || endMonth > 12)
        return fail("seasonal phase month range invalid");
    if (startDay < 1 || startDay > daysInMonthFor(startMonth) ||
        endDay < 1 || endDay > daysInMonthFor(endMonth))
        return fail("seasonal phase day range invalid");
    if (paletteName.empty())
        return fail("seasonal phase palette reference is empty");
    const float values[] = {temperatureOffsetC, precipitationMultiplier,
                            humidityOffset, cloudOffset, windScale,
                            phaseTransitionDays, eventProbabilityScale};
    for (float v : values) if (!std::isfinite(v))
        return fail("seasonal phase contains a non-finite value");
    if (temperatureOffsetC < -40.0f || temperatureOffsetC > 40.0f)
        return fail("seasonal phase temperatureOffsetC out of range");
    if (precipitationMultiplier < 0.0f || precipitationMultiplier > 10.0f)
        return fail("seasonal phase precipitationMultiplier out of range");
    if (humidityOffset < -1.0f || humidityOffset > 1.0f)
        return fail("seasonal phase humidityOffset out of range");
    if (cloudOffset < -1.0f || cloudOffset > 1.0f)
        return fail("seasonal phase cloudOffset out of range");
    if (windScale < 0.0f || windScale > 10.0f)
        return fail("seasonal phase windScale out of range");
    if (phaseTransitionDays < 0.0f || phaseTransitionDays > 90.0f)
        return fail("seasonal phase phaseTransitionDays out of range");
    if (eventProbabilityScale < 0.0f || eventProbabilityScale > 10.0f)
        return fail("seasonal phase eventProbabilityScale out of range");
    if (hasWeatherDistribution) {
        std::string distError;
        if (!weatherDistribution.validate(&distError))
            return fail("seasonal phase weatherDistribution: " + distError);
    }
    return true;
}

geojson::Value WeatherSeasonalPhase::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "name", str(name));
    documentJsonSetMember(out, "type", str(weatherSeasonPhaseTypeName(type)));
    documentJsonSetMember(out, "startMonth", num(startMonth));
    documentJsonSetMember(out, "startDay", num(startDay));
    documentJsonSetMember(out, "endMonth", num(endMonth));
    documentJsonSetMember(out, "endDay", num(endDay));
    documentJsonSetMember(out, "palette", str(paletteName));
    documentJsonSetMember(out, "temperatureOffsetC", num(temperatureOffsetC));
    documentJsonSetMember(out, "precipitationMultiplier", num(precipitationMultiplier));
    documentJsonSetMember(out, "humidityOffset", num(humidityOffset));
    documentJsonSetMember(out, "cloudOffset", num(cloudOffset));
    documentJsonSetMember(out, "windScale", num(windScale));
    documentJsonSetMember(out, "phaseTransitionDays", num(phaseTransitionDays));
    documentJsonSetMember(out, "eventProbabilityScale", num(eventProbabilityScale));
    if (hasWeatherDistribution)
        documentJsonSetMember(out, "weatherDistribution", weatherDistribution.toJson());
    return out;
}

bool WeatherSeasonalPhase::fromJson(const geojson::Value& node,
                                    WeatherSeasonalPhase& out,
                                    std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "seasonal phase entry must be a JSON object";
        return false;
    }
    WeatherSeasonalPhase loaded;
    if (!documentJsonReadString(node, "name", loaded.name) || loaded.name.empty()) {
        if (error) *error = "seasonal phase name is missing";
        return false;
    }
    std::string typeName;
    if (!documentJsonReadString(node, "type", typeName) ||
        !weatherSeasonPhaseTypeFromName(typeName, loaded.type)) {
        if (error) *error = "seasonal phase type is missing or invalid";
        return false;
    }
    auto readInt = [&](const char* key, int& outValue) -> bool {
        double v = 0.0;
        if (!documentJsonReadNumber(node, key, v) || std::floor(v) != v) {
            if (error) *error = std::string("seasonal phase field '") + key +
                                "' must be an integer";
            return false;
        }
        outValue = static_cast<int>(v);
        return true;
    };
    if (!readInt("startMonth", loaded.startMonth) ||
        !readInt("startDay", loaded.startDay) ||
        !readInt("endMonth", loaded.endMonth) ||
        !readInt("endDay", loaded.endDay))
        return false;
    if (!documentJsonReadString(node, "palette", loaded.paletteName) ||
        loaded.paletteName.empty()) {
        if (error) *error = "seasonal phase palette reference is missing";
        return false;
    }
    if (!readNum(node, "temperatureOffsetC", loaded.temperatureOffsetC, false, error) ||
        !readNum(node, "precipitationMultiplier", loaded.precipitationMultiplier, false, error) ||
        !readNum(node, "humidityOffset", loaded.humidityOffset, false, error) ||
        !readNum(node, "cloudOffset", loaded.cloudOffset, false, error) ||
        !readNum(node, "windScale", loaded.windScale, false, error) ||
        !readNum(node, "phaseTransitionDays", loaded.phaseTransitionDays, false, error) ||
        !readNum(node, "eventProbabilityScale", loaded.eventProbabilityScale, false, error))
        return false;
    if (const geojson::Value* dist = documentJsonMember(node, "weatherDistribution")) {
        if (!WeatherDistribution::fromJson(*dist, loaded.weatherDistribution, error))
            return false;
        loaded.hasWeatherDistribution = true;
    }
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
