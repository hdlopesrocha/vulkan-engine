#include "src/world/weather/document/WeatherStateJson.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "src/world/scenes/document/SceneJson.hpp"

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
    const geojson::Value* node = sceneJsonMember(obj, key);
    if (!node) return true;
    if (!node->isArray() || node->array.size() < 3) {
        if (error) *error = std::string("weather palette field '") + key +
                            "' must be a 3-number array";
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!sceneJsonIsFiniteNumber(node->array[static_cast<size_t>(i)])) {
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
    const geojson::Value* node = sceneJsonMember(obj, key);
    if (!node) return true;
    if (!sceneJsonIsFiniteNumber(*node)) {
        if (error) *error = std::string("weather palette field '") + key +
                            "' must be a finite number";
        return false;
    }
    out = static_cast<float>(node->number);
    return true;
}
bool readBoolField(const geojson::Value& obj, const char* key, bool& out,
                   std::string* error) {
    const geojson::Value* node = sceneJsonMember(obj, key);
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
    out = sceneJsonMember(root, name);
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
    sceneJsonSetMember(sun, "color", jvec3(s.sunColor));
    sceneJsonSetMember(sun, "intensity", jnum(s.sunIntensity));
    sceneJsonSetMember(sun, "azimuthDeg", jnum(s.sunAzimuthDeg));
    sceneJsonSetMember(sun, "elevationDeg", jnum(s.sunElevationDeg));
    sceneJsonSetMember(root, "sun", sun);

    geojson::Value sky = jobject();
    sceneJsonSetMember(sky, "horizon", jvec3(s.skyHorizon));
    sceneJsonSetMember(sky, "zenith", jvec3(s.skyZenith));
    sceneJsonSetMember(sky, "warmth", jnum(s.skyWarmth));
    sceneJsonSetMember(sky, "exponent", jnum(s.skyExponent));
    sceneJsonSetMember(sky, "sunFlare", jnum(s.sunFlare));
    sceneJsonSetMember(root, "sky", sky);

    geojson::Value night = jobject();
    sceneJsonSetMember(night, "horizon", jvec3(s.night.horizon));
    sceneJsonSetMember(night, "zenith", jvec3(s.night.zenith));
    sceneJsonSetMember(night, "intensity", jnum(s.night.intensity));
    sceneJsonSetMember(root, "night", night);

    geojson::Value stars = jobject();
    sceneJsonSetMember(stars, "intensity", jnum(s.stars.intensity));
    sceneJsonSetMember(stars, "mapEnabled", jbool(s.stars.mapEnabled));
    sceneJsonSetMember(stars, "mapIntensity", jnum(s.stars.mapIntensity));
    sceneJsonSetMember(stars, "mapTiltDeg", jnum(s.stars.mapTiltDeg));
    sceneJsonSetMember(stars, "mapYawDeg", jnum(s.stars.mapYawDeg));
    sceneJsonSetMember(root, "stars", stars);

    geojson::Value moon = jobject();
    sceneJsonSetMember(moon, "enabled", jbool(s.moon.enabled));
    sceneJsonSetMember(moon, "azimuthDeg", jnum(s.moon.azimuthDeg));
    sceneJsonSetMember(moon, "elevationDeg", jnum(s.moon.elevationDeg));
    sceneJsonSetMember(moon, "distanceKm", jnum(s.moon.distanceKm));
    sceneJsonSetMember(moon, "distanceVariationKm", jnum(s.moon.distanceVariationKm));
    sceneJsonSetMember(moon, "autoOrbit", jbool(s.moon.autoOrbit));
    sceneJsonSetMember(moon, "orbitPhaseDeg", jnum(s.moon.orbitPhaseDeg));
    sceneJsonSetMember(moon, "orbitInclinationDeg", jnum(s.moon.orbitInclinationDeg));
    sceneJsonSetMember(moon, "orbitSpeed", jnum(s.moon.orbitSpeed));
    sceneJsonSetMember(moon, "brightness", jnum(s.moon.brightness));
    sceneJsonSetMember(moon, "earthshine", jnum(s.moon.earthshine));
    sceneJsonSetMember(moon, "tint", jvec3(s.moon.tint));
    sceneJsonSetMember(moon, "illusionEnabled", jbool(s.moon.illusionEnabled));
    sceneJsonSetMember(moon, "illusionMaxMagnification",
                       jnum(s.moon.illusionMaxMagnification));
    sceneJsonSetMember(moon, "illusionHorizonInfluence",
                       jnum(s.moon.illusionHorizonInfluence));
    sceneJsonSetMember(moon, "illusionCurve", jnum(s.moon.illusionCurve));
    sceneJsonSetMember(moon, "atmosphericRefraction",
                       jbool(s.moon.atmosphericRefraction));
    sceneJsonSetMember(moon, "atmosphericCompression",
                       jnum(s.moon.atmosphericCompression));
    sceneJsonSetMember(moon, "haloEnabled", jbool(s.moon.haloEnabled));
    sceneJsonSetMember(moon, "haloIntensity", jnum(s.moon.haloIntensity));
    sceneJsonSetMember(moon, "haloRadiusDeg", jnum(s.moon.haloRadiusDeg));
    sceneJsonSetMember(moon, "moonlightEnabled", jbool(s.moon.moonlightEnabled));
    sceneJsonSetMember(moon, "moonlightIntensity", jnum(s.moon.moonlightIntensity));
    sceneJsonSetMember(moon, "moonlightColor", jvec3(s.moon.moonlightColor));
    sceneJsonSetMember(moon, "moonlightPhaseIntensity",
                       jbool(s.moon.moonlightPhaseIntensity));
    sceneJsonSetMember(moon, "moonlightAtmosphericAttenuation",
                       jbool(s.moon.moonlightAtmosphericAttenuation));
    sceneJsonSetMember(moon, "moonlightShadows", jbool(s.moon.moonlightShadows));
    sceneJsonSetMember(moon, "moonlightShadowSoftness",
                       jnum(s.moon.moonlightShadowSoftness));
    sceneJsonSetMember(root, "moon", moon);

    geojson::Value aurora = jobject();
    sceneJsonSetMember(aurora, "enabled", jbool(s.aurora.enabled));
    sceneJsonSetMember(aurora, "type", jstr(weatherAuroraTypeSlug(s.aurora.type)));
    sceneJsonSetMember(aurora, "intensity", jnum(s.aurora.intensity));
    sceneJsonSetMember(aurora, "speed", jnum(s.aurora.speed));
    sceneJsonSetMember(aurora, "coverage", jnum(s.aurora.coverage));
    sceneJsonSetMember(aurora, "height", jnum(s.aurora.height));
    sceneJsonSetMember(aurora, "twist", jnum(s.aurora.twist));
    sceneJsonSetMember(aurora, "iterations", jnum(s.aurora.iterations));
    sceneJsonSetMember(aurora, "glow", jnum(s.aurora.glow));
    sceneJsonSetMember(aurora, "colorLow", jvec3(s.aurora.colorLow));
    sceneJsonSetMember(aurora, "colorHigh", jvec3(s.aurora.colorHigh));
    sceneJsonSetMember(root, "aurora", aurora);

    geojson::Value clouds = jobject();
    sceneJsonSetMember(clouds, "tint", jvec3(s.cloudTint));
    sceneJsonSetMember(clouds, "exposure", jnum(s.cloudExposure));
    sceneJsonSetMember(clouds, "densityScale", jnum(s.cloudDensityScale));
    sceneJsonSetMember(clouds, "lowCoverage", jnum(s.lowCoverage));
    sceneJsonSetMember(clouds, "midCoverage", jnum(s.midCoverage));
    sceneJsonSetMember(clouds, "highCoverage", jnum(s.highCoverage));
    sceneJsonSetMember(clouds, "lowDensity", jnum(s.lowDensity));
    sceneJsonSetMember(clouds, "midDensity", jnum(s.midDensity));
    sceneJsonSetMember(clouds, "highDensity", jnum(s.highDensity));
    sceneJsonSetMember(clouds, "shadowStrength", jnum(s.cloudShadowStrength));
    sceneJsonSetMember(clouds, "silverLining", jnum(s.cloudSilverLining));
    sceneJsonSetMember(clouds, "ambientBoost", jnum(s.cloudAmbientBoost));
    sceneJsonSetMember(clouds, "sunForwardG", jnum(s.cloudSunForwardG));
    sceneJsonSetMember(root, "clouds", clouds);

    geojson::Value fog = jobject();
    sceneJsonSetMember(fog, "color", jvec3(s.fogColor));
    sceneJsonSetMember(fog, "density", jnum(s.fogDensity));
    sceneJsonSetMember(fog, "distanceDensity", jnum(s.fogDistanceDensity));
    sceneJsonSetMember(fog, "scatteringScale", jnum(s.scatteringScale));
    sceneJsonSetMember(fog, "sunScattering", jnum(s.sunScattering));
    sceneJsonSetMember(fog, "ambientTinting", jnum(s.ambientTinting));
    sceneJsonSetMember(root, "fog", fog);

    geojson::Value water = jobject();
    sceneJsonSetMember(water, "tint", jvec3(s.waterTint));
    sceneJsonSetMember(water, "causticTint", jvec3(s.causticTint));
    sceneJsonSetMember(water, "reflectionScale", jnum(s.waterReflectionScale));
    sceneJsonSetMember(root, "water", water);

    geojson::Value wind = jobject();
    sceneJsonSetMember(wind, "amplitude", jnum(s.windAmplitude));
    sceneJsonSetMember(wind, "speed", jnum(s.windSpeed));
    sceneJsonSetMember(root, "wind", wind);

    geojson::Value foliage = jobject();
    sceneJsonSetMember(foliage, "tint", jvec3(s.foliageTint));
    sceneJsonSetMember(foliage, "strength", jnum(s.foliageTintStrength));
    sceneJsonSetMember(root, "foliage", foliage);

    geojson::Value snow = jobject();
    sceneJsonSetMember(snow, "enabled", jbool(s.snow.enabled));
    sceneJsonSetMember(snow, "amount", jnum(s.snow.amount));
    sceneJsonSetMember(snow, "temperatureC", jnum(s.snow.temperatureC));
    sceneJsonSetMember(snow, "lapseRateCPerKm", jnum(s.snow.lapseRateCPerKm));
    sceneJsonSetMember(snow, "referenceAltitude", jnum(s.snow.referenceAltitude));
    sceneJsonSetMember(snow, "maxHeight", jnum(s.snow.maxHeight));
    sceneJsonSetMember(snow, "meltTempC", jnum(s.snow.meltTempC));
    sceneJsonSetMember(snow, "freezeTempC", jnum(s.snow.freezeTempC));
    sceneJsonSetMember(snow, "slopeStart", jnum(s.snow.slopeStart));
    sceneJsonSetMember(snow, "slopeFull", jnum(s.snow.slopeFull));
    sceneJsonSetMember(snow, "temperatureJitterC", jnum(s.snow.temperatureJitterC));
    sceneJsonSetMember(snow, "noiseScale", jnum(s.snow.noiseScale));
    sceneJsonSetMember(snow, "color", jvec3(s.snow.color));
    sceneJsonSetMember(snow, "roughness", jnum(s.snow.roughness));
    sceneJsonSetMember(root, "snow", snow);

    geojson::Value dust = jobject();
    sceneJsonSetMember(dust, "enabled", jbool(s.dust.enabled));
    sceneJsonSetMember(dust, "density", jnum(s.dust.density));
    sceneJsonSetMember(dust, "coverage", jnum(s.dust.coverage));
    sceneJsonSetMember(dust, "height", jnum(s.dust.height));
    sceneJsonSetMember(dust, "baseHeight", jnum(s.dust.baseHeight));
    sceneJsonSetMember(dust, "noiseScale", jnum(s.dust.noiseScale));
    sceneJsonSetMember(dust, "octaves", jnum(s.dust.octaves));
    sceneJsonSetMember(dust, "turbulence", jnum(s.dust.turbulence));
    sceneJsonSetMember(dust, "domainWarp", jnum(s.dust.domainWarp));
    sceneJsonSetMember(dust, "windResponse", jnum(s.dust.windResponse));
    sceneJsonSetMember(dust, "speed", jnum(s.dust.speed));
    sceneJsonSetMember(dust, "steps", jnum(s.dust.steps));
    sceneJsonSetMember(dust, "maxDistance", jnum(s.dust.maxDistance));
    sceneJsonSetMember(dust, "brightness", jnum(s.dust.brightness));
    sceneJsonSetMember(dust, "color", jvec3(s.dust.color));
    sceneJsonSetMember(root, "dust", dust);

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
        if (sceneJsonReadString(*group, "type", typeName)) {
            if (!weatherAuroraTypeFromString(typeName, s.aurora.type)) {
                if (error) *error = "weather palette aurora.type invalid: " + typeName;
                return false;
            }
        }
        const geojson::Value* iter = sceneJsonMember(*group, "iterations");
        if (iter) {
            if (!sceneJsonIsFiniteNumber(*iter) ||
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
            const geojson::Value* v = sceneJsonMember(*group, key);
            if (!v) return true;
            if (!sceneJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number) {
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
