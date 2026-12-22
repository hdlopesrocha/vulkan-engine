#include "src/world/weather/document/WeatherStateJson.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jnum(double v) {
    geojson::Value out; out.type = geojson::Value::Type::Number; out.number = v; return out;
}
geojson::Value jbool(bool v) {
    geojson::Value out; out.type = geojson::Value::Type::Bool; out.boolean = v; return out;
}
geojson::Value jstr(const std::string& v) {
    geojson::Value out; out.type = geojson::Value::Type::String; out.string = v; return out;
}
geojson::Value jvec3(const glm::vec3& v) {
    geojson::Value out; out.type = geojson::Value::Type::Array;
    for (int i = 0; i < 3; ++i) out.array.push_back(jnum(v[i]));
    return out;
}
geojson::Value jobject() {
    geojson::Value out; out.type = geojson::Value::Type::Object; return out;
}
bool readVec3Field(const geojson::Value& obj, const char* key, glm::vec3& out,
                   std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!node->isArray() || node->array.size() < 3) {
        if (error) *error = std::string("weather palette field '") + key +
                            "' must be a 3-number array";
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!documentJsonIsFiniteNumber(node->array[static_cast<size_t>(i)])) {
            if (error) *error = std::string("weather palette field '") + key +
                                "' must contain finite numbers";
            return false;
        }
        out[i] = static_cast<float>(node->array[static_cast<size_t>(i)].number);
    }
    return true;
}
bool readNumField(const geojson::Value& obj, const char* key, float& out,
                  std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonIsFiniteNumber(*node)) {
        if (error) *error = std::string("weather palette field '") + key +
                            "' must be a finite number";
        return false;
    }
    out = static_cast<float>(node->number);
    return true;
}
bool readBoolField(const geojson::Value& obj, const char* key, bool& out,
                   std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (node->type != geojson::Value::Type::Bool) {
        if (error) *error = std::string("weather palette field '") + key +
                            "' must be a boolean";
        return false;
    }
    out = node->boolean;
    return true;
}

bool readGroup(const geojson::Value& root, const char* name,
               const geojson::Value*& out, std::string* error) {
    out = documentJsonMember(root, name);
    if (out && !out->isObject()) {
        if (error) *error = std::string("weather palette group '") + name +
                            "' must be an object";
        return false;
    }
    return true;
}

} // namespace

std::string weatherAuroraTypeSlug(AuroraType type) {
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

bool weatherAuroraTypeFromString(const std::string& text, AuroraType& out) {
    std::string key;
    for (unsigned char c : text) {
        if (c == ' ' || c == '_' || c == '-') continue;
        key.push_back(static_cast<char>(std::tolower(c)));
    }
    if (key == "ifs" || key == "fractal" || key == "ifsfractal" || key == "0") {
        out = AuroraType::Ifs; return true;
    }
    if (key == "ridged" || key == "noise" || key == "ridgednoise" || key == "1") {
        out = AuroraType::RidgedNoise; return true;
    }
    if (key == "plasma" || key == "curtain" || key == "plasmacurtain" || key == "2") {
        out = AuroraType::Plasma; return true;
    }
    if (key == "vortex" || key == "swirl" || key == "plasmavortex" || key == "3") {
        out = AuroraType::PlasmaVortex; return true;
    }
    if (key == "vertical" || key == "volumetric" || key == "verticalvolumetric" ||
        key == "4") {
        out = AuroraType::VerticalVolumetric; return true;
    }
    return false;
}

geojson::Value weatherStateToJson(const weather::State& s) {
    geojson::Value root = jobject();

    geojson::Value sun = jobject();
    documentJsonSetMember(sun, "color", jvec3(s.sunColor));
    documentJsonSetMember(sun, "intensity", jnum(s.sunIntensity));
    documentJsonSetMember(sun, "azimuthDeg", jnum(s.sunAzimuthDeg));
    documentJsonSetMember(sun, "elevationDeg", jnum(s.sunElevationDeg));
    documentJsonSetMember(root, "sun", sun);

    geojson::Value sky = jobject();
    documentJsonSetMember(sky, "horizon", jvec3(s.skyHorizon));
    documentJsonSetMember(sky, "zenith", jvec3(s.skyZenith));
    documentJsonSetMember(sky, "warmth", jnum(s.skyWarmth));
    documentJsonSetMember(sky, "exponent", jnum(s.skyExponent));
    documentJsonSetMember(sky, "sunFlare", jnum(s.sunFlare));
    documentJsonSetMember(root, "sky", sky);

    geojson::Value night = jobject();
    documentJsonSetMember(night, "horizon", jvec3(s.night.horizon));
    documentJsonSetMember(night, "zenith", jvec3(s.night.zenith));
    documentJsonSetMember(night, "intensity", jnum(s.night.intensity));
    documentJsonSetMember(root, "night", night);

    geojson::Value stars = jobject();
    documentJsonSetMember(stars, "intensity", jnum(s.stars.intensity));
    documentJsonSetMember(stars, "mapEnabled", jbool(s.stars.mapEnabled));
    documentJsonSetMember(stars, "mapIntensity", jnum(s.stars.mapIntensity));
    documentJsonSetMember(stars, "mapTiltDeg", jnum(s.stars.mapTiltDeg));
    documentJsonSetMember(stars, "mapYawDeg", jnum(s.stars.mapYawDeg));
    documentJsonSetMember(root, "stars", stars);

    geojson::Value moon = jobject();
    documentJsonSetMember(moon, "enabled", jbool(s.moon.enabled));
    documentJsonSetMember(moon, "azimuthDeg", jnum(s.moon.azimuthDeg));
    documentJsonSetMember(moon, "elevationDeg", jnum(s.moon.elevationDeg));
    documentJsonSetMember(moon, "distanceKm", jnum(s.moon.distanceKm));
    documentJsonSetMember(moon, "distanceVariationKm", jnum(s.moon.distanceVariationKm));
    documentJsonSetMember(moon, "autoOrbit", jbool(s.moon.autoOrbit));
    documentJsonSetMember(moon, "orbitPhaseDeg", jnum(s.moon.orbitPhaseDeg));
    documentJsonSetMember(moon, "orbitInclinationDeg", jnum(s.moon.orbitInclinationDeg));
    documentJsonSetMember(moon, "orbitSpeed", jnum(s.moon.orbitSpeed));
    documentJsonSetMember(moon, "brightness", jnum(s.moon.brightness));
    documentJsonSetMember(moon, "earthshine", jnum(s.moon.earthshine));
    documentJsonSetMember(moon, "tint", jvec3(s.moon.tint));
    documentJsonSetMember(moon, "illusionEnabled", jbool(s.moon.illusionEnabled));
    documentJsonSetMember(moon, "illusionMaxMagnification",
                       jnum(s.moon.illusionMaxMagnification));
    documentJsonSetMember(moon, "illusionHorizonInfluence",
                       jnum(s.moon.illusionHorizonInfluence));
    documentJsonSetMember(moon, "illusionCurve", jnum(s.moon.illusionCurve));
    documentJsonSetMember(moon, "atmosphericRefraction",
                       jbool(s.moon.atmosphericRefraction));
    documentJsonSetMember(moon, "atmosphericCompression",
                       jnum(s.moon.atmosphericCompression));
    documentJsonSetMember(moon, "haloEnabled", jbool(s.moon.haloEnabled));
    documentJsonSetMember(moon, "haloIntensity", jnum(s.moon.haloIntensity));
    documentJsonSetMember(moon, "haloRadiusDeg", jnum(s.moon.haloRadiusDeg));
    documentJsonSetMember(moon, "moonlightEnabled", jbool(s.moon.moonlightEnabled));
    documentJsonSetMember(moon, "moonlightIntensity", jnum(s.moon.moonlightIntensity));
    documentJsonSetMember(moon, "moonlightColor", jvec3(s.moon.moonlightColor));
    documentJsonSetMember(moon, "moonlightPhaseIntensity",
                       jbool(s.moon.moonlightPhaseIntensity));
    documentJsonSetMember(moon, "moonlightAtmosphericAttenuation",
                       jbool(s.moon.moonlightAtmosphericAttenuation));
    documentJsonSetMember(moon, "moonlightShadows", jbool(s.moon.moonlightShadows));
    documentJsonSetMember(moon, "moonlightShadowSoftness",
                       jnum(s.moon.moonlightShadowSoftness));
    documentJsonSetMember(root, "moon", moon);

    geojson::Value aurora = jobject();
    documentJsonSetMember(aurora, "enabled", jbool(s.aurora.enabled));
    documentJsonSetMember(aurora, "type", jstr(weatherAuroraTypeSlug(s.aurora.type)));
    documentJsonSetMember(aurora, "intensity", jnum(s.aurora.intensity));
    documentJsonSetMember(aurora, "speed", jnum(s.aurora.speed));
    documentJsonSetMember(aurora, "coverage", jnum(s.aurora.coverage));
    documentJsonSetMember(aurora, "height", jnum(s.aurora.height));
    documentJsonSetMember(aurora, "twist", jnum(s.aurora.twist));
    documentJsonSetMember(aurora, "iterations", jnum(s.aurora.iterations));
    documentJsonSetMember(aurora, "glow", jnum(s.aurora.glow));
    documentJsonSetMember(aurora, "colorLow", jvec3(s.aurora.colorLow));
    documentJsonSetMember(aurora, "colorHigh", jvec3(s.aurora.colorHigh));
    documentJsonSetMember(root, "aurora", aurora);

    geojson::Value clouds = jobject();
    documentJsonSetMember(clouds, "tint", jvec3(s.cloudTint));
    documentJsonSetMember(clouds, "exposure", jnum(s.cloudExposure));
    documentJsonSetMember(clouds, "densityScale", jnum(s.cloudDensityScale));
    documentJsonSetMember(clouds, "lowCoverage", jnum(s.lowCoverage));
    documentJsonSetMember(clouds, "midCoverage", jnum(s.midCoverage));
    documentJsonSetMember(clouds, "highCoverage", jnum(s.highCoverage));
    documentJsonSetMember(clouds, "lowDensity", jnum(s.lowDensity));
    documentJsonSetMember(clouds, "midDensity", jnum(s.midDensity));
    documentJsonSetMember(clouds, "highDensity", jnum(s.highDensity));
    documentJsonSetMember(clouds, "shadowStrength", jnum(s.cloudShadowStrength));
    documentJsonSetMember(clouds, "silverLining", jnum(s.cloudSilverLining));
    documentJsonSetMember(clouds, "ambientBoost", jnum(s.cloudAmbientBoost));
    documentJsonSetMember(clouds, "sunForwardG", jnum(s.cloudSunForwardG));
    documentJsonSetMember(root, "clouds", clouds);

    geojson::Value fog = jobject();
    documentJsonSetMember(fog, "color", jvec3(s.fogColor));
    documentJsonSetMember(fog, "density", jnum(s.fogDensity));
    documentJsonSetMember(fog, "distanceDensity", jnum(s.fogDistanceDensity));
    documentJsonSetMember(fog, "scatteringScale", jnum(s.scatteringScale));
    documentJsonSetMember(fog, "sunScattering", jnum(s.sunScattering));
    documentJsonSetMember(fog, "ambientTinting", jnum(s.ambientTinting));
    documentJsonSetMember(root, "fog", fog);

    geojson::Value water = jobject();
    documentJsonSetMember(water, "tint", jvec3(s.waterTint));
    documentJsonSetMember(water, "causticTint", jvec3(s.causticTint));
    documentJsonSetMember(water, "reflectionScale", jnum(s.waterReflectionScale));
    documentJsonSetMember(root, "water", water);

    geojson::Value wind = jobject();
    documentJsonSetMember(wind, "amplitude", jnum(s.windAmplitude));
    documentJsonSetMember(wind, "speed", jnum(s.windSpeed));
    documentJsonSetMember(root, "wind", wind);

    geojson::Value foliage = jobject();
    documentJsonSetMember(foliage, "tint", jvec3(s.foliageTint));
    documentJsonSetMember(foliage, "strength", jnum(s.foliageTintStrength));
    documentJsonSetMember(root, "foliage", foliage);

    geojson::Value snow = jobject();
    documentJsonSetMember(snow, "enabled", jbool(s.snow.enabled));
    documentJsonSetMember(snow, "amount", jnum(s.snow.amount));
    documentJsonSetMember(snow, "temperatureC", jnum(s.snow.temperatureC));
    documentJsonSetMember(snow, "lapseRateCPerKm", jnum(s.snow.lapseRateCPerKm));
    documentJsonSetMember(snow, "referenceAltitude", jnum(s.snow.referenceAltitude));
    documentJsonSetMember(snow, "maxHeight", jnum(s.snow.maxHeight));
    documentJsonSetMember(snow, "meltTempC", jnum(s.snow.meltTempC));
    documentJsonSetMember(snow, "freezeTempC", jnum(s.snow.freezeTempC));
    documentJsonSetMember(snow, "slopeStart", jnum(s.snow.slopeStart));
    documentJsonSetMember(snow, "slopeFull", jnum(s.snow.slopeFull));
    documentJsonSetMember(snow, "temperatureJitterC", jnum(s.snow.temperatureJitterC));
    documentJsonSetMember(snow, "noiseScale", jnum(s.snow.noiseScale));
    documentJsonSetMember(snow, "color", jvec3(s.snow.color));
    documentJsonSetMember(snow, "roughness", jnum(s.snow.roughness));
    documentJsonSetMember(root, "snow", snow);

    geojson::Value dust = jobject();
    documentJsonSetMember(dust, "enabled", jbool(s.dust.enabled));
    documentJsonSetMember(dust, "density", jnum(s.dust.density));
    documentJsonSetMember(dust, "coverage", jnum(s.dust.coverage));
    documentJsonSetMember(dust, "height", jnum(s.dust.height));
    documentJsonSetMember(dust, "baseHeight", jnum(s.dust.baseHeight));
    documentJsonSetMember(dust, "noiseScale", jnum(s.dust.noiseScale));
    documentJsonSetMember(dust, "octaves", jnum(s.dust.octaves));
    documentJsonSetMember(dust, "turbulence", jnum(s.dust.turbulence));
    documentJsonSetMember(dust, "domainWarp", jnum(s.dust.domainWarp));
    documentJsonSetMember(dust, "windResponse", jnum(s.dust.windResponse));
    documentJsonSetMember(dust, "speed", jnum(s.dust.speed));
    documentJsonSetMember(dust, "steps", jnum(s.dust.steps));
    documentJsonSetMember(dust, "maxDistance", jnum(s.dust.maxDistance));
    documentJsonSetMember(dust, "brightness", jnum(s.dust.brightness));
    documentJsonSetMember(dust, "color", jvec3(s.dust.color));
    documentJsonSetMember(root, "dust", dust);

    return root;
}

bool weatherStateFromJson(const geojson::Value& node,
                          weather::State& out,
                          std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "weather palette must be a JSON object";
        return false;
    }
    weather::State s;
    const geojson::Value* group = nullptr;
    if (!readGroup(node, "sun", group, error)) return false;
    if (group) {
        if (!readVec3Field(*group, "color", s.sunColor, error) ||
            !readNumField(*group, "intensity", s.sunIntensity, error) ||
            !readNumField(*group, "azimuthDeg", s.sunAzimuthDeg, error) ||
            !readNumField(*group, "elevationDeg", s.sunElevationDeg, error))
            return false;
    }
    if (!readGroup(node, "sky", group, error)) return false;
    if (group) {
        if (!readVec3Field(*group, "horizon", s.skyHorizon, error) ||
            !readVec3Field(*group, "zenith", s.skyZenith, error) ||
            !readNumField(*group, "warmth", s.skyWarmth, error) ||
            !readNumField(*group, "exponent", s.skyExponent, error) ||
            !readNumField(*group, "sunFlare", s.sunFlare, error))
            return false;
    }
    if (!readGroup(node, "night", group, error)) return false;
    if (group) {
        if (!readVec3Field(*group, "horizon", s.night.horizon, error) ||
            !readVec3Field(*group, "zenith", s.night.zenith, error) ||
            !readNumField(*group, "intensity", s.night.intensity, error))
            return false;
    }
    if (!readGroup(node, "stars", group, error)) return false;
    if (group) {
        if (!readNumField(*group, "intensity", s.stars.intensity, error) ||
            !readBoolField(*group, "mapEnabled", s.stars.mapEnabled, error) ||
            !readNumField(*group, "mapIntensity", s.stars.mapIntensity, error) ||
            !readNumField(*group, "mapTiltDeg", s.stars.mapTiltDeg, error) ||
            !readNumField(*group, "mapYawDeg", s.stars.mapYawDeg, error))
            return false;
    }
    if (!readGroup(node, "moon", group, error)) return false;
    if (group) {
        if (!readBoolField(*group, "enabled", s.moon.enabled, error) ||
            !readNumField(*group, "azimuthDeg", s.moon.azimuthDeg, error) ||
            !readNumField(*group, "elevationDeg", s.moon.elevationDeg, error) ||
            !readNumField(*group, "distanceKm", s.moon.distanceKm, error) ||
            !readNumField(*group, "distanceVariationKm", s.moon.distanceVariationKm, error) ||
            !readBoolField(*group, "autoOrbit", s.moon.autoOrbit, error) ||
            !readNumField(*group, "orbitPhaseDeg", s.moon.orbitPhaseDeg, error) ||
            !readNumField(*group, "orbitInclinationDeg", s.moon.orbitInclinationDeg, error) ||
            !readNumField(*group, "orbitSpeed", s.moon.orbitSpeed, error) ||
            !readNumField(*group, "brightness", s.moon.brightness, error) ||
            !readNumField(*group, "earthshine", s.moon.earthshine, error) ||
            !readVec3Field(*group, "tint", s.moon.tint, error) ||
            !readBoolField(*group, "illusionEnabled", s.moon.illusionEnabled, error) ||
            !readNumField(*group, "illusionMaxMagnification", s.moon.illusionMaxMagnification, error) ||
            !readNumField(*group, "illusionHorizonInfluence", s.moon.illusionHorizonInfluence, error) ||
            !readNumField(*group, "illusionCurve", s.moon.illusionCurve, error) ||
            !readBoolField(*group, "atmosphericRefraction", s.moon.atmosphericRefraction, error) ||
            !readNumField(*group, "atmosphericCompression", s.moon.atmosphericCompression, error) ||
            !readBoolField(*group, "haloEnabled", s.moon.haloEnabled, error) ||
            !readNumField(*group, "haloIntensity", s.moon.haloIntensity, error) ||
            !readNumField(*group, "haloRadiusDeg", s.moon.haloRadiusDeg, error) ||
            !readBoolField(*group, "moonlightEnabled", s.moon.moonlightEnabled, error) ||
            !readNumField(*group, "moonlightIntensity", s.moon.moonlightIntensity, error) ||
            !readVec3Field(*group, "moonlightColor", s.moon.moonlightColor, error) ||
            !readBoolField(*group, "moonlightPhaseIntensity", s.moon.moonlightPhaseIntensity, error) ||
            !readBoolField(*group, "moonlightAtmosphericAttenuation", s.moon.moonlightAtmosphericAttenuation, error) ||
            !readBoolField(*group, "moonlightShadows", s.moon.moonlightShadows, error) ||
            !readNumField(*group, "moonlightShadowSoftness", s.moon.moonlightShadowSoftness, error))
            return false;
    }
    if (!readGroup(node, "aurora", group, error)) return false;
    if (group) {
        if (!readBoolField(*group, "enabled", s.aurora.enabled, error) ||
            !readNumField(*group, "intensity", s.aurora.intensity, error) ||
            !readNumField(*group, "speed", s.aurora.speed, error) ||
            !readNumField(*group, "coverage", s.aurora.coverage, error) ||
            !readNumField(*group, "height", s.aurora.height, error) ||
            !readNumField(*group, "twist", s.aurora.twist, error) ||
            !readNumField(*group, "glow", s.aurora.glow, error) ||
            !readVec3Field(*group, "colorLow", s.aurora.colorLow, error) ||
            !readVec3Field(*group, "colorHigh", s.aurora.colorHigh, error))
            return false;
        std::string typeName;
        if (documentJsonReadString(*group, "type", typeName)) {
            if (!weatherAuroraTypeFromString(typeName, s.aurora.type)) {
                if (error) *error = "weather palette aurora.type invalid: " + typeName;
                return false;
            }
        }
        const geojson::Value* iter = documentJsonMember(*group, "iterations");
        if (iter) {
            if (!documentJsonIsFiniteNumber(*iter) ||
                std::floor(iter->number) != iter->number) {
                if (error) *error = "weather palette aurora.iterations must be an integer";
                return false;
            }
            s.aurora.iterations = static_cast<int>(iter->number);
        }
    }
    if (!readGroup(node, "clouds", group, error)) return false;
    if (group) {
        if (!readVec3Field(*group, "tint", s.cloudTint, error) ||
            !readNumField(*group, "exposure", s.cloudExposure, error) ||
            !readNumField(*group, "densityScale", s.cloudDensityScale, error) ||
            !readNumField(*group, "lowCoverage", s.lowCoverage, error) ||
            !readNumField(*group, "midCoverage", s.midCoverage, error) ||
            !readNumField(*group, "highCoverage", s.highCoverage, error) ||
            !readNumField(*group, "lowDensity", s.lowDensity, error) ||
            !readNumField(*group, "midDensity", s.midDensity, error) ||
            !readNumField(*group, "highDensity", s.highDensity, error) ||
            !readNumField(*group, "shadowStrength", s.cloudShadowStrength, error) ||
            !readNumField(*group, "silverLining", s.cloudSilverLining, error) ||
            !readNumField(*group, "ambientBoost", s.cloudAmbientBoost, error) ||
            !readNumField(*group, "sunForwardG", s.cloudSunForwardG, error))
            return false;
    }
    if (!readGroup(node, "fog", group, error)) return false;
    if (group) {
        if (!readVec3Field(*group, "color", s.fogColor, error) ||
            !readNumField(*group, "density", s.fogDensity, error) ||
            !readNumField(*group, "distanceDensity", s.fogDistanceDensity, error) ||
            !readNumField(*group, "scatteringScale", s.scatteringScale, error) ||
            !readNumField(*group, "sunScattering", s.sunScattering, error) ||
            !readNumField(*group, "ambientTinting", s.ambientTinting, error))
            return false;
    }
    if (!readGroup(node, "water", group, error)) return false;
    if (group) {
        if (!readVec3Field(*group, "tint", s.waterTint, error) ||
            !readVec3Field(*group, "causticTint", s.causticTint, error) ||
            !readNumField(*group, "reflectionScale", s.waterReflectionScale, error))
            return false;
    }
    if (!readGroup(node, "wind", group, error)) return false;
    if (group) {
        if (!readNumField(*group, "amplitude", s.windAmplitude, error) ||
            !readNumField(*group, "speed", s.windSpeed, error))
            return false;
    }
    if (!readGroup(node, "foliage", group, error)) return false;
    if (group) {
        if (!readVec3Field(*group, "tint", s.foliageTint, error) ||
            !readNumField(*group, "strength", s.foliageTintStrength, error))
            return false;
    }
    if (!readGroup(node, "snow", group, error)) return false;
    if (group) {
        if (!readBoolField(*group, "enabled", s.snow.enabled, error) ||
            !readNumField(*group, "amount", s.snow.amount, error) ||
            !readNumField(*group, "temperatureC", s.snow.temperatureC, error) ||
            !readNumField(*group, "lapseRateCPerKm", s.snow.lapseRateCPerKm, error) ||
            !readNumField(*group, "referenceAltitude", s.snow.referenceAltitude, error) ||
            !readNumField(*group, "maxHeight", s.snow.maxHeight, error) ||
            !readNumField(*group, "meltTempC", s.snow.meltTempC, error) ||
            !readNumField(*group, "freezeTempC", s.snow.freezeTempC, error) ||
            !readNumField(*group, "slopeStart", s.snow.slopeStart, error) ||
            !readNumField(*group, "slopeFull", s.snow.slopeFull, error) ||
            !readNumField(*group, "temperatureJitterC", s.snow.temperatureJitterC, error) ||
            !readNumField(*group, "noiseScale", s.snow.noiseScale, error) ||
            !readVec3Field(*group, "color", s.snow.color, error) ||
            !readNumField(*group, "roughness", s.snow.roughness, error))
            return false;
    }
    if (!readGroup(node, "dust", group, error)) return false;
    if (group) {
        if (!readBoolField(*group, "enabled", s.dust.enabled, error) ||
            !readNumField(*group, "density", s.dust.density, error) ||
            !readNumField(*group, "coverage", s.dust.coverage, error) ||
            !readNumField(*group, "height", s.dust.height, error) ||
            !readNumField(*group, "baseHeight", s.dust.baseHeight, error) ||
            !readNumField(*group, "noiseScale", s.dust.noiseScale, error) ||
            !readNumField(*group, "turbulence", s.dust.turbulence, error) ||
            !readNumField(*group, "domainWarp", s.dust.domainWarp, error) ||
            !readNumField(*group, "windResponse", s.dust.windResponse, error) ||
            !readNumField(*group, "speed", s.dust.speed, error) ||
            !readNumField(*group, "maxDistance", s.dust.maxDistance, error) ||
            !readNumField(*group, "brightness", s.dust.brightness, error) ||
            !readVec3Field(*group, "color", s.dust.color, error))
            return false;
        auto readInt = [&](const char* key, int& dst) -> bool {
            const geojson::Value* v = documentJsonMember(*group, key);
            if (!v) return true;
            if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number) {
                if (error) *error = std::string("weather palette dust.") + key +
                                    " must be an integer";
                return false;
            }
            dst = static_cast<int>(v->number);
            return true;
        };
        if (!readInt("octaves", s.dust.octaves) || !readInt("steps", s.dust.steps))
            return false;
    }
    std::string validationError;
    if (!weatherStateValidate(s, &validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = s;
    return true;
}

bool weatherStateValidate(const weather::State& s, std::string* error) {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    auto finiteVec = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    const float scalars[] = {
        s.sunIntensity, s.sunAzimuthDeg, s.sunElevationDeg, s.skyWarmth,
        s.skyExponent, s.sunFlare, s.night.intensity, s.stars.intensity,
        s.stars.mapIntensity, s.stars.mapTiltDeg, s.stars.mapYawDeg,
        s.cloudExposure, s.cloudDensityScale, s.lowCoverage, s.midCoverage,
        s.highCoverage, s.lowDensity, s.midDensity, s.highDensity,
        s.cloudShadowStrength, s.cloudSilverLining, s.cloudAmbientBoost,
        s.cloudSunForwardG, s.fogDensity, s.fogDistanceDensity,
        s.scatteringScale, s.sunScattering, s.ambientTinting,
        s.waterReflectionScale, s.windAmplitude, s.windSpeed,
        s.foliageTintStrength};
    for (float v : scalars) if (!std::isfinite(v))
        return fail("weather palette contains a non-finite scalar");
    const glm::vec3 vecs[] = {
        s.sunColor, s.skyHorizon, s.skyZenith, s.night.horizon, s.night.zenith,
        s.moon.tint, s.moon.moonlightColor, s.aurora.colorLow,
        s.aurora.colorHigh, s.cloudTint, s.fogColor, s.waterTint,
        s.causticTint, s.foliageTint, s.snow.color, s.dust.color};
    for (const glm::vec3& v : vecs) if (!finiteVec(v))
        return fail("weather palette contains a non-finite colour");
    if (s.sunIntensity < 0.0f || s.cloudExposure < 0.0f ||
        s.cloudDensityScale < 0.0f || s.fogDensity < 0.0f ||
        s.fogDistanceDensity < 0.0f || s.windAmplitude < 0.0f ||
        s.windSpeed < 0.0f || s.aurora.intensity < 0.0f ||
        s.aurora.speed < 0.0f)
        return fail("weather palette contains a negative intensity/speed/density");
    if (s.aurora.type < AuroraType::Ifs ||
        s.aurora.type >= AuroraType::Count)
        return fail("weather palette aurora type invalid");
    if (s.aurora.iterations < 8 || s.aurora.iterations > 48)
        return fail("weather palette aurora iterations out of range");
    if (s.aurora.coverage < 0.0f || s.aurora.coverage > 1.0f ||
        s.aurora.height < 0.05f || s.aurora.height > 1.0f ||
        s.aurora.glow < 0.0f || s.aurora.glow > 1.0f)
        return fail("weather palette aurora coverage/height/glow out of range");
    return true;
}
