#include "src/world/botanical/BotanicalAtmosphereSettings.hpp"

#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}
geojson::Value jbool(bool b) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = b;
    return v;
}
bool readF(const geojson::Value& node, const char* key, float& out,
           std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = std::string("atmosphere.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}
} // namespace

bool BotanicalAtmosphereSettings::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    for (float v : {density, heightFalloff, groundMist, valleyFog, valleyHeight,
                    spatialScale, temporalScale, hazeDensity,
                    scatteringStrength, anisotropy, shaftStrength,
                    particleDensity, canopyAttenuation, forestEdgeBoost,
                    moistureBoost, rainBoost, timeOfDay, cloudCover, rain,
                    humidity, seasonProgress, sunElevationDeg,
                    sunAzimuthDeg}) {
        if (!std::isfinite(v)) return fail("atmosphere non-finite setting");
    }
    if (density < 0.0f || density > 2.0f || heightFalloff < 0.001f ||
        heightFalloff > 2.0f || spatialScale <= 0.0001f ||
        temporalScale < 0.0f || valleyHeight <= 0.0f ||
        hazeDensity < 0.0f || hazeDensity > 0.1f ||
        scatteringStrength < 0.0f || scatteringStrength > 4.0f ||
        anisotropy < -0.9f || anisotropy > 0.9f ||
        shaftStrength < 0.0f || shaftStrength > 4.0f ||
        particleDensity < 0.0f || particleDensity > 2.0f ||
        cloudCover < 0.0f || cloudCover > 1.0f || rain < 0.0f ||
        rain > 1.0f || humidity < 0.0f || humidity > 1.0f ||
        seasonProgress < 0.0f || seasonProgress >= 1.0f)
        return fail("atmosphere setting out of physical range");
    for (const glm::vec3& c : {sunColor, fogColor}) {
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 8.0f)
                return fail("atmosphere colour invalid");
    }
    return true;
}

geojson::Value BotanicalAtmosphereSettings::toJson() const {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "enabled", jbool(enabled));
    auto f = [&](const char* k, float v) { documentJsonSetMember(o, k, jnum(v)); };
    f("density", density); f("heightFalloff", heightFalloff);
    f("groundMist", groundMist); f("valleyFog", valleyFog);
    f("valleyHeight", valleyHeight); f("spatialScale", spatialScale);
    f("temporalScale", temporalScale); f("hazeDensity", hazeDensity);
    f("scatteringStrength", scatteringStrength);
    f("anisotropy", anisotropy); f("shaftStrength", shaftStrength);
    f("particleDensity", particleDensity);
    f("canopyAttenuation", canopyAttenuation);
    f("forestEdgeBoost", forestEdgeBoost);
    f("moistureBoost", moistureBoost); f("rainBoost", rainBoost);
    f("timeOfDay", timeOfDay); f("cloudCover", cloudCover); f("rain", rain);
    f("humidity", humidity); f("seasonProgress", seasonProgress);
    f("sunElevationDeg", sunElevationDeg);
    f("sunAzimuthDeg", sunAzimuthDeg);
    documentJsonSetMember(o, "sunColor", documentJsonVec3(sunColor));
    documentJsonSetMember(o, "fogColor", documentJsonVec3(fogColor));
    return o;
}

bool BotanicalAtmosphereSettings::fromJson(const geojson::Value& node,
                                           std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "atmosphere settings must be an object";
        return false;
    }
    if (const geojson::Value* e = documentJsonMember(node, "enabled")) {
        if (e->type != geojson::Value::Type::Bool) {
            if (error) *error = "atmosphere.enabled must be bool";
            return false;
        }
        enabled = e->boolean;
    }
    auto readColor = [&](const char* k, glm::vec3& c) -> bool {
        const geojson::Value* v = documentJsonMember(node, k);
        if (!v) return true;
        if (!documentJsonReadVec3(v, c)) {
            if (error) *error = std::string("atmosphere.") + k + " must be vec3";
            return false;
        }
        return true;
    };
    return readF(node, "density", density, error) &&
           readF(node, "heightFalloff", heightFalloff, error) &&
           readF(node, "groundMist", groundMist, error) &&
           readF(node, "valleyFog", valleyFog, error) &&
           readF(node, "valleyHeight", valleyHeight, error) &&
           readF(node, "spatialScale", spatialScale, error) &&
           readF(node, "temporalScale", temporalScale, error) &&
           readF(node, "hazeDensity", hazeDensity, error) &&
           readF(node, "scatteringStrength", scatteringStrength, error) &&
           readF(node, "anisotropy", anisotropy, error) &&
           readF(node, "shaftStrength", shaftStrength, error) &&
           readF(node, "particleDensity", particleDensity, error) &&
           readF(node, "canopyAttenuation", canopyAttenuation, error) &&
           readF(node, "forestEdgeBoost", forestEdgeBoost, error) &&
           readF(node, "moistureBoost", moistureBoost, error) &&
           readF(node, "rainBoost", rainBoost, error) &&
           readF(node, "timeOfDay", timeOfDay, error) &&
           readF(node, "cloudCover", cloudCover, error) &&
           readF(node, "rain", rain, error) &&
           readF(node, "humidity", humidity, error) &&
           readF(node, "seasonProgress", seasonProgress, error) &&
           readF(node, "sunElevationDeg", sunElevationDeg, error) &&
           readF(node, "sunAzimuthDeg", sunAzimuthDeg, error) &&
           readColor("sunColor", sunColor) &&
           readColor("fogColor", fogColor) && validate(error);
}
