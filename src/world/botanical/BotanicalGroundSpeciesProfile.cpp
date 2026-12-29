#include "src/world/botanical/BotanicalGroundSpeciesProfile.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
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

float ramp(float x, float a, float b, float c, float d) {
    if (x <= a || x >= d) return 0.0f;
    if (x < b) return (x - a) / std::max(1e-5f, b - a);
    if (x <= c) return 1.0f;
    return (d - x) / std::max(1e-5f, d - c);
}

bool readF(const geojson::Value& node, const char* key, float& out,
           std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = std::string("ground profile.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}

} // namespace

bool BotanicalGroundSpeciesProfile::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    if (id.empty()) return fail("ground profile id is empty");
    if (scientificName.empty()) return fail("ground profile scientificName is empty");
    if (commonName.empty()) return fail("ground profile commonName is empty");
    if (category == BotanicalGroundCategory::Count)
        return fail("ground profile category out of range");
    if (materialProfile.empty())
        return fail("ground profile materialProfile missing");
    const std::initializer_list<float> values = {
        heightMin, heightMax, spread, leafLength, leafWidth, leafAngleDeg, droop,
        flowerDiameter, flowerHeightFraction, moistureMin, moisturePreferredMin,
        moisturePreferredMax, moistureMax, sunMin, sunPreferredMin,
        sunPreferredMax, sunMax, shadeTolerance, soilDepthMin, rockTolerance,
        slopeMax, temperatureMinC, temperaturePreferredMinC,
        temperaturePreferredMaxC, temperatureMaxC, elevationMaxMeters,
        disturbanceTolerance, density, clumpRadius, clumpStrength,
        blueNoiseRadius, springScale, summerScale, autumnScale, winterScale,
        floweringStart, floweringEnd, droughtDryness, windFlexibility,
        windFrequency};
    for (float v : values)
        if (!std::isfinite(v)) return fail("ground profile contains non-finite value");
    if (heightMin <= 0.0f || heightMax < heightMin || spread <= 0.0f ||
        stemsPerClump < 1 || leafCount < 0 || leafLength <= 0.0f ||
        leafWidth <= 0.0f || flowerDiameter <= 0.0f || petals < 0 ||
        density < 0.0f || density > 1.5f || clumpRadius <= 0.0f ||
        clumpStrength < 0.0f || clumpStrength > 1.0f ||
        blueNoiseRadius < 0.0f || moistureMax < moistureMin ||
        sunMax < sunMin || temperatureMaxC < temperatureMinC ||
        slopeMax <= 0.0f || slopeMax > 2.0f || elevationMaxMeters <= 0.0f ||
        windFlexibility < 0.0f || windFlexibility > 1.0f)
        return fail("ground profile parameter out of range");
    for (float v : {springScale, summerScale, autumnScale, winterScale})
        if (v < 0.0f || v > 2.0f) return fail("ground seasonal scale out of range");
    if (floweringStart < 0.0f || floweringStart >= 1.0f ||
        floweringEnd < 0.0f || floweringEnd >= 1.0f)
        return fail("ground flowering window out of [0,1)");
    const glm::vec3 colors[] = {flowerColor, leafColor, dryColor, stemColor};
    for (const glm::vec3& c : colors)
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f)
                return fail("ground profile colour out of [0,1]");
    return true;
}

float BotanicalGroundSpeciesProfile::suitability(
    const BotanicalGroundEnvironment& e) const {
    if (e.slope > slopeMax || e.soilDepth < soilDepthMin ||
        e.elevationMeters > elevationMaxMeters ||
        e.rockCoverage > 1.0f - rockTolerance * 0.2f + 0.3f)
        return 0.0f;
    const float moisture = ramp(e.soilMoisture, moistureMin,
                                moisturePreferredMin, moisturePreferredMax,
                                moistureMax);
    // Canopy shade reduces effective light; shade-tolerant ferns/mosses get
    // an explicit tolerance boost while sun plants are suppressed.
    const float effectiveLight =
        std::clamp(e.sunExposure * (1.0f - e.canopyShade * 0.75f) +
                       shadeTolerance * e.canopyShade * 0.65f,
                   0.0f, 1.0f);
    const float light = ramp(effectiveLight, sunMin * 0.5f, sunPreferredMin,
                             sunPreferredMax, sunMax + 1e-4f);
    const float temp = ramp(e.temperatureC, temperatureMinC,
                            temperaturePreferredMinC,
                            temperaturePreferredMaxC, temperatureMaxC);
    const float rock = 1.0f - std::clamp(
        (e.rockCoverage - rockTolerance) /
            std::max(0.05f, 1.0f - rockTolerance), 0.0f, 1.0f);
    const float slope = 1.0f - std::clamp(e.slope / std::max(slopeMax, 1e-3f),
                                          0.0f, 1.0f) * 0.45f;
    const float depth = 1.0f - std::clamp(
        (soilDepthMin - e.soilDepth) / std::max(soilDepthMin, 0.05f),
        0.0f, 1.0f);
    const float fert = 1.0f - std::clamp(
        (0.25f - e.soilFertility) * 1.5f, 0.0f, 1.0f) * 0.25f;
    const float disturb = std::clamp(
        disturbanceTolerance + 0.15f - e.disturbance, 0.2f, 1.0f);
    const float shadeFactor = std::clamp(
        1.0f - 0.65f * e.canopyShade * (1.0f - shadeTolerance), 0.15f, 1.0f);
    return std::clamp(moisture * light * temp * rock * slope * depth * fert *
                          disturb * shadeFactor,
                      0.0f, 1.0f);
}

BotanicalGroundSeasonState BotanicalGroundSpeciesProfile::seasonalState(
    float yearProgress, float soilMoisture) const {
    BotanicalGroundSeasonState state;
    const float y = yearProgress - std::floor(yearProgress);
    // Blend seasonal growth scales across the year; spring/summer/autumn/
    // winter anchors.
    float scale = summerScale;
    if (y < 0.25f) {
        const float t = y / 0.25f;
        scale = springScale + (summerScale - springScale) * t;
    } else if (y < 0.55f) {
        scale = summerScale;
    } else if (y < 0.80f) {
        const float t = (y - 0.55f) / 0.25f;
        scale = summerScale + (autumnScale - summerScale) * t;
    } else {
        const float t = (y - 0.80f) / 0.20f;
        scale = autumnScale + (winterScale - autumnScale) * t;
    }
    const float moistureStress = std::clamp(
        (moisturePreferredMin - soilMoisture) /
            std::max(0.05f, moisturePreferredMin), 0.0f, 1.0f);
    const float summerHeat = std::max(0.0f, std::sin((y - 0.20f) * 6.2831853f));
    state.dryness = std::clamp(droughtDryness * moistureStress +
                                   (evergreen ? 0.15f : 0.28f) *
                                       summerHeat * moistureStress,
                               0.0f, 1.0f);
    state.growthScale = std::clamp(scale * (1.0f - 0.30f * state.dryness),
                                   0.0f, 1.5f);
    const bool inBloom = flowering && y >= floweringStart && y < floweringEnd;
    state.flowerVisibility = inBloom ? 1.0f : 0.0f;
    state.litterFall = evergreen ? 0.15f
                                 : std::clamp((y - 0.68f) / 0.18f, 0.0f, 1.0f) *
                                       (1.0f - std::clamp((y - 0.90f) / 0.10f,
                                                          0.0f, 1.0f));
    state.tint = glm::mix(leafColor, dryColor, state.dryness);
    return state;
}

geojson::Value BotanicalGroundSpeciesProfile::toJson() const {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "id", jstr(id));
    documentJsonSetMember(o, "scientificName", jstr(scientificName));
    documentJsonSetMember(o, "commonName", jstr(commonName));
    documentJsonSetMember(o, "synonym", jstr(synonym));
    documentJsonSetMember(o, "category", jstr(botanicalGroundCategoryKey(category)));
    documentJsonSetMember(o, "woody", jbool(woody));
    documentJsonSetMember(o, "evergreen", jbool(evergreen));
    auto f = [&](const char* key, float v) { documentJsonSetMember(o, key, jnum(v)); };
    f("heightMin", heightMin); f("heightMax", heightMax); f("spread", spread);
    documentJsonSetMember(o, "stemsPerClump", jnum(stemsPerClump));
    documentJsonSetMember(o, "leafCount", jnum(leafCount));
    f("leafLength", leafLength); f("leafWidth", leafWidth);
    f("leafAngleDeg", leafAngleDeg); f("droop", droop);
    documentJsonSetMember(o, "frondLike", jbool(frondLike));
    documentJsonSetMember(o, "scaleLike", jbool(scaleLike));
    documentJsonSetMember(o, "needleLike", jbool(needleLike));
    documentJsonSetMember(o, "flowering", jbool(flowering));
    documentJsonSetMember(o, "petals", jnum(petals));
    f("flowerDiameter", flowerDiameter);
    f("flowerHeightFraction", flowerHeightFraction);
    documentJsonSetMember(o, "flowerColor", documentJsonVec3(flowerColor));
    documentJsonSetMember(o, "leafColor", documentJsonVec3(leafColor));
    documentJsonSetMember(o, "dryColor", documentJsonVec3(dryColor));
    documentJsonSetMember(o, "stemColor", documentJsonVec3(stemColor));
    f("moistureMin", moistureMin);
    f("moisturePreferredMin", moisturePreferredMin);
    f("moisturePreferredMax", moisturePreferredMax);
    f("moistureMax", moistureMax);
    f("sunMin", sunMin); f("sunPreferredMin", sunPreferredMin);
    f("sunPreferredMax", sunPreferredMax); f("sunMax", sunMax);
    f("shadeTolerance", shadeTolerance); f("soilDepthMin", soilDepthMin);
    f("rockTolerance", rockTolerance); f("slopeMax", slopeMax);
    f("temperatureMinC", temperatureMinC);
    f("temperaturePreferredMinC", temperaturePreferredMinC);
    f("temperaturePreferredMaxC", temperaturePreferredMaxC);
    f("temperatureMaxC", temperatureMaxC);
    f("elevationMaxMeters", elevationMaxMeters);
    f("disturbanceTolerance", disturbanceTolerance);
    f("density", density); f("clumpRadius", clumpRadius);
    f("clumpStrength", clumpStrength); f("blueNoiseRadius", blueNoiseRadius);
    f("springScale", springScale); f("summerScale", summerScale);
    f("autumnScale", autumnScale); f("winterScale", winterScale);
    f("floweringStart", floweringStart); f("floweringEnd", floweringEnd);
    f("droughtDryness", droughtDryness);
    f("windFlexibility", windFlexibility);
    f("windFrequency", windFrequency);
    documentJsonSetMember(o, "lodMinDetail", jnum(lodMinDetail));
    documentJsonSetMember(o, "materialProfile", jstr(materialProfile));
    documentJsonSetMember(o, "flowerMaterialProfile", jstr(flowerMaterialProfile));
    return o;
}

bool BotanicalGroundSpeciesProfile::fromJson(const geojson::Value& node,
                                             std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "ground profile must be an object";
        return false;
    }
    documentJsonReadString(node, "id", id);
    documentJsonReadString(node, "scientificName", scientificName);
    documentJsonReadString(node, "commonName", commonName);
    documentJsonReadString(node, "synonym", synonym);
    std::string key;
    if (!documentJsonReadString(node, "category", key) ||
        !botanicalGroundCategoryFromKey(key.c_str(), category)) {
        if (error) *error = "ground profile category invalid";
        return false;
    }
    auto readBool = [&](const char* k, bool& out) -> bool {
        const geojson::Value* v = documentJsonMember(node, k);
        if (!v) return true;
        if (v->type != geojson::Value::Type::Bool) {
            if (error) *error = std::string("ground profile.") + k + " must be bool";
            return false;
        }
        out = v->boolean;
        return true;
    };
    if (!readBool("woody", woody) || !readBool("evergreen", evergreen) ||
        !readBool("frondLike", frondLike) || !readBool("scaleLike", scaleLike) ||
        !readBool("needleLike", needleLike) || !readBool("flowering", flowering))
        return false;
    auto readInt = [&](const char* k, int& out) -> bool {
        const geojson::Value* v = documentJsonMember(node, k);
        if (!v) return true;
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number) {
            if (error) *error = std::string("ground profile.") + k + " must be integer";
            return false;
        }
        out = static_cast<int>(v->number);
        return true;
    };
    auto readColor = [&](const char* k, glm::vec3& c) -> bool {
        const geojson::Value* v = documentJsonMember(node, k);
        if (!v) return true;
        if (!documentJsonReadVec3(v, c)) {
            if (error) *error = std::string("ground profile.") + k + " must be vec3";
            return false;
        }
        return true;
    };
    if (!readF(node, "heightMin", heightMin, error) ||
        !readF(node, "heightMax", heightMax, error) ||
        !readF(node, "spread", spread, error) ||
        !readInt("stemsPerClump", stemsPerClump) ||
        !readInt("leafCount", leafCount) ||
        !readF(node, "leafLength", leafLength, error) ||
        !readF(node, "leafWidth", leafWidth, error) ||
        !readF(node, "leafAngleDeg", leafAngleDeg, error) ||
        !readF(node, "droop", droop, error) ||
        !readInt("petals", petals) ||
        !readF(node, "flowerDiameter", flowerDiameter, error) ||
        !readF(node, "flowerHeightFraction", flowerHeightFraction, error) ||
        !readColor("flowerColor", flowerColor) ||
        !readColor("leafColor", leafColor) || !readColor("dryColor", dryColor) ||
        !readColor("stemColor", stemColor) ||
        !readF(node, "moistureMin", moistureMin, error) ||
        !readF(node, "moisturePreferredMin", moisturePreferredMin, error) ||
        !readF(node, "moisturePreferredMax", moisturePreferredMax, error) ||
        !readF(node, "moistureMax", moistureMax, error) ||
        !readF(node, "sunMin", sunMin, error) ||
        !readF(node, "sunPreferredMin", sunPreferredMin, error) ||
        !readF(node, "sunPreferredMax", sunPreferredMax, error) ||
        !readF(node, "sunMax", sunMax, error) ||
        !readF(node, "shadeTolerance", shadeTolerance, error) ||
        !readF(node, "soilDepthMin", soilDepthMin, error) ||
        !readF(node, "rockTolerance", rockTolerance, error) ||
        !readF(node, "slopeMax", slopeMax, error) ||
        !readF(node, "temperatureMinC", temperatureMinC, error) ||
        !readF(node, "temperaturePreferredMinC", temperaturePreferredMinC, error) ||
        !readF(node, "temperaturePreferredMaxC", temperaturePreferredMaxC, error) ||
        !readF(node, "temperatureMaxC", temperatureMaxC, error) ||
        !readF(node, "elevationMaxMeters", elevationMaxMeters, error) ||
        !readF(node, "disturbanceTolerance", disturbanceTolerance, error) ||
        !readF(node, "density", density, error) ||
        !readF(node, "clumpRadius", clumpRadius, error) ||
        !readF(node, "clumpStrength", clumpStrength, error) ||
        !readF(node, "blueNoiseRadius", blueNoiseRadius, error) ||
        !readF(node, "springScale", springScale, error) ||
        !readF(node, "summerScale", summerScale, error) ||
        !readF(node, "autumnScale", autumnScale, error) ||
        !readF(node, "winterScale", winterScale, error) ||
        !readF(node, "floweringStart", floweringStart, error) ||
        !readF(node, "floweringEnd", floweringEnd, error) ||
        !readF(node, "droughtDryness", droughtDryness, error) ||
        !readF(node, "windFlexibility", windFlexibility, error) ||
        !readF(node, "windFrequency", windFrequency, error) ||
        !readInt("lodMinDetail", lodMinDetail) ||
        !documentJsonReadString(node, "materialProfile", materialProfile) ||
        !documentJsonReadString(node, "flowerMaterialProfile",
                                flowerMaterialProfile))
        return false;
    return validate(error);
}
