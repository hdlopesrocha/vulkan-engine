#include "src/world/weather/document/MonthlyClimateSample.hpp"

#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value num(double v) {
    geojson::Value x; x.type = geojson::Value::Type::Number; x.number = v; return x;
}
bool readFloat(const geojson::Value& node, const char* key, float& out,
               bool required, std::string* error) {
    double number = 0.0;
    if (documentJsonReadNumber(node, key, number)) {
        out = static_cast<float>(number);
        return true;
    }
    if (required) {
        if (error) *error = std::string("monthly climate field '") + key +
                            "' is missing or not a number";
        return false;
    }
    return true;
}
} // namespace

bool MonthlyClimateSample::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (month < 1 || month > 12)
        return fail("monthly climate sample month must be 1..12");
    const float values[] = {
        averageTemperatureC, minTemperatureC, maxTemperatureC, precipitationMm,
        rainyDays, relativeHumidity, cloudCoverage, windSpeedMps,
        windDirectionDeg, stormProbability, snowProbability, frostProbability,
        visibilityKm};
    for (float v : values) if (!std::isfinite(v))
        return fail("monthly climate sample contains a non-finite value");
    if (minTemperatureC > averageTemperatureC + 1.0e-3f ||
        averageTemperatureC > maxTemperatureC + 1.0e-3f)
        return fail("monthly climate min/avg/max temperature ordering invalid");
    if (precipitationMm < 0.0f) return fail("monthly precipitation must be >= 0");
    if (rainyDays < 0.0f || rainyDays > 31.0f)
        return fail("monthly rainyDays must be 0..31");
    auto unit = [&](float v, const char* name) {
        if (v < 0.0f || v > 1.0f) {
            if (error) *error = std::string("monthly ") + name + " must be 0..1";
            return false;
        }
        return true;
    };
    if (!unit(relativeHumidity, "relativeHumidity") ||
        !unit(cloudCoverage, "cloudCoverage") ||
        !unit(stormProbability, "stormProbability") ||
        !unit(snowProbability, "snowProbability") ||
        !unit(frostProbability, "frostProbability"))
        return false;
    if (windSpeedMps < 0.0f || windSpeedMps > 150.0f)
        return fail("monthly windSpeedMps out of range");
    if (windDirectionDeg < 0.0f || windDirectionDeg > 360.0f)
        return fail("monthly windDirectionDeg must be 0..360");
    if (visibilityKm < 0.05f || visibilityKm > 1000.0f)
        return fail("monthly visibilityKm out of range");
    return true;
}

geojson::Value MonthlyClimateSample::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "month", num(month));
    documentJsonSetMember(out, "averageTemperatureC", num(averageTemperatureC));
    documentJsonSetMember(out, "minTemperatureC", num(minTemperatureC));
    documentJsonSetMember(out, "maxTemperatureC", num(maxTemperatureC));
    documentJsonSetMember(out, "precipitationMm", num(precipitationMm));
    documentJsonSetMember(out, "rainyDays", num(rainyDays));
    documentJsonSetMember(out, "relativeHumidity", num(relativeHumidity));
    documentJsonSetMember(out, "cloudCoverage", num(cloudCoverage));
    documentJsonSetMember(out, "windSpeedMps", num(windSpeedMps));
    documentJsonSetMember(out, "windDirectionDeg", num(windDirectionDeg));
    documentJsonSetMember(out, "stormProbability", num(stormProbability));
    documentJsonSetMember(out, "snowProbability", num(snowProbability));
    documentJsonSetMember(out, "frostProbability", num(frostProbability));
    documentJsonSetMember(out, "visibilityKm", num(visibilityKm));
    return out;
}

bool MonthlyClimateSample::fromJson(const geojson::Value& node,
                                    MonthlyClimateSample& out,
                                    std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "monthly climate sample must be a JSON object";
        return false;
    }
    MonthlyClimateSample loaded;
    double monthValue = 1.0;
    if (!documentJsonReadNumber(node, "month", monthValue) ||
        std::floor(monthValue) != monthValue) {
        if (error) *error = "monthly climate sample month is missing or invalid";
        return false;
    }
    loaded.month = static_cast<int>(monthValue);
    if (!readFloat(node, "averageTemperatureC", loaded.averageTemperatureC, true, error) ||
        !readFloat(node, "minTemperatureC", loaded.minTemperatureC, false, error) ||
        !readFloat(node, "maxTemperatureC", loaded.maxTemperatureC, false, error) ||
        !readFloat(node, "precipitationMm", loaded.precipitationMm, true, error) ||
        !readFloat(node, "rainyDays", loaded.rainyDays, true, error) ||
        !readFloat(node, "relativeHumidity", loaded.relativeHumidity, true, error) ||
        !readFloat(node, "cloudCoverage", loaded.cloudCoverage, true, error) ||
        !readFloat(node, "windSpeedMps", loaded.windSpeedMps, true, error) ||
        !readFloat(node, "windDirectionDeg", loaded.windDirectionDeg, true, error) ||
        !readFloat(node, "stormProbability", loaded.stormProbability, true, error) ||
        !readFloat(node, "snowProbability", loaded.snowProbability, true, error) ||
        !readFloat(node, "frostProbability", loaded.frostProbability, true, error) ||
        !readFloat(node, "visibilityKm", loaded.visibilityKm, true, error))
        return false;
    if (!documentJsonMember(node, "minTemperatureC"))
        loaded.minTemperatureC = loaded.averageTemperatureC;
    if (!documentJsonMember(node, "maxTemperatureC"))
        loaded.maxTemperatureC = loaded.averageTemperatureC;
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
