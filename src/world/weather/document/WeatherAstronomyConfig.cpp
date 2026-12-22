#include "src/world/weather/document/WeatherAstronomyConfig.hpp"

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
} // namespace

double WeatherAstronomyConfig::effectiveLatitudeDeg() const {
    if (hemisphere == ClimateHemisphere::Northern) return std::abs(latitudeDeg);
    if (hemisphere == ClimateHemisphere::Southern) return -std::abs(latitudeDeg);
    return latitudeDeg;
}

bool WeatherAstronomyConfig::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (!std::isfinite(latitudeDeg) || latitudeDeg < -90.0 || latitudeDeg > 90.0)
        return fail("astronomy.latitudeDeg out of range (-90..90)");
    if (!std::isfinite(longitudeDeg) || longitudeDeg < -180.0 || longitudeDeg > 180.0)
        return fail("astronomy.longitudeDeg out of range (-180..180)");
    if (!std::isfinite(elevationMeters) || elevationMeters < -500.0 ||
        elevationMeters > 9000.0)
        return fail("astronomy.elevationMeters out of range (-500..9000)");
    if (static_cast<int>(hemisphere) < 0 ||
        static_cast<int>(hemisphere) >= kClimateHemisphereCount)
        return fail("astronomy.hemisphere invalid");
    const float values[] = {atmosphericRefractionDeg, civilTwilightDeg,
                            nauticalTwilightDeg, astronomicalTwilightDeg,
                            artificialDaylightHours};
    for (float v : values) if (!std::isfinite(v))
        return fail("astronomy contains a non-finite value");
    if (atmosphericRefractionDeg < 0.0f || atmosphericRefractionDeg > 5.0f)
        return fail("astronomy.atmosphericRefractionDeg out of range");
    if (civilTwilightDeg > 0.0f || civilTwilightDeg < -30.0f ||
        nauticalTwilightDeg > civilTwilightDeg ||
        astronomicalTwilightDeg > nauticalTwilightDeg ||
        astronomicalTwilightDeg < -40.0f)
        return fail("astronomy twilight thresholds must satisfy 0 >= civil >= nautical >= astronomical");
    if (artificialDaylightHours <= 0.0f || artificialDaylightHours > 24.0f)
        return fail("astronomy.artificialDaylightHours must be in (0,24]");
    return true;
}

geojson::Value WeatherAstronomyConfig::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "latitudeDeg", num(latitudeDeg));
    documentJsonSetMember(out, "longitudeDeg", num(longitudeDeg));
    documentJsonSetMember(out, "elevationMeters", num(elevationMeters));
    documentJsonSetMember(out, "hemisphere", str(climateHemisphereName(hemisphere)));
    documentJsonSetMember(out, "atmosphericRefractionDeg", num(atmosphericRefractionDeg));
    documentJsonSetMember(out, "civilTwilightDeg", num(civilTwilightDeg));
    documentJsonSetMember(out, "nauticalTwilightDeg", num(nauticalTwilightDeg));
    documentJsonSetMember(out, "astronomicalTwilightDeg", num(astronomicalTwilightDeg));
    geojson::Value artistic; artistic.type = geojson::Value::Type::Object;
    documentJsonSetMember(artistic, "enabled", boolean(artisticOverride));
    documentJsonSetMember(artistic, "daylightHours", num(artificialDaylightHours));
    documentJsonSetMember(out, "artisticOverride", artistic);
    return out;
}

bool WeatherAstronomyConfig::fromJson(const geojson::Value& node,
                                      WeatherAstronomyConfig& out,
                                      std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "astronomy must be a JSON object";
        return false;
    }
    WeatherAstronomyConfig loaded;
    auto readNumber = [&](const char* key, double& dst) -> bool {
        double v = 0.0;
        if (documentJsonReadNumber(node, key, v)) { dst = v; return true; }
        if (documentJsonMember(node, key)) {
            if (error) *error = std::string("astronomy.") + key + " must be a number";
            return false;
        }
        return true;
    };
    if (!readNumber("latitudeDeg", loaded.latitudeDeg) ||
        !readNumber("longitudeDeg", loaded.longitudeDeg) ||
        !readNumber("elevationMeters", loaded.elevationMeters))
        return false;
    std::string hemi;
    if (documentJsonReadString(node, "hemisphere", hemi)) {
        if (!climateHemisphereFromName(hemi, loaded.hemisphere)) {
            if (error) *error = "astronomy.hemisphere invalid: " + hemi;
            return false;
        }
    }
    auto readFloat = [&](const char* key, float& dst) -> bool {
        double v = 0.0;
        if (documentJsonReadNumber(node, key, v)) { dst = static_cast<float>(v); return true; }
        if (documentJsonMember(node, key)) {
            if (error) *error = std::string("astronomy.") + key + " must be a number";
            return false;
        }
        return true;
    };
    if (!readFloat("atmosphericRefractionDeg", loaded.atmosphericRefractionDeg) ||
        !readFloat("civilTwilightDeg", loaded.civilTwilightDeg) ||
        !readFloat("nauticalTwilightDeg", loaded.nauticalTwilightDeg) ||
        !readFloat("astronomicalTwilightDeg", loaded.astronomicalTwilightDeg))
        return false;
    if (const geojson::Value* artistic = documentJsonMember(node, "artisticOverride")) {
        if (!artistic->isObject()) {
            if (error) *error = "astronomy.artisticOverride must be an object";
            return false;
        }
        documentJsonReadBool(*artistic, "enabled", loaded.artisticOverride);
        double hours = 12.0;
        if (documentJsonReadNumber(*artistic, "daylightHours", hours))
            loaded.artificialDaylightHours = static_cast<float>(hours);
        else if (documentJsonMember(*artistic, "daylightHours")) {
            if (error) *error = "astronomy.artisticOverride.daylightHours must be a number";
            return false;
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
