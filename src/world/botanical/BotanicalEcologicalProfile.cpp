#include "src/world/botanical/BotanicalEcologicalProfile.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {

float rangeSuitability(float value, float min, float prefMin, float prefMax,
                       float max) {
    if (value <= min || value >= max) return 0.0f;
    if (value < prefMin)
        return (value - min) / std::max(1e-5f, prefMin - min);
    if (value <= prefMax) return 1.0f;
    return (max - value) / std::max(1e-5f, max - prefMax);
}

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

bool readF(const geojson::Value& node, const char* key, float& out,
           std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = std::string("eco profile.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}

} // namespace

bool BotanicalEcologicalProfile::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    if (speciesId.empty()) return fail("ecological profile speciesId is empty");
    if (scientificName.empty()) return fail("ecological profile scientificName is empty");
    if (stratum == BotanicalStratum::Count) return fail("ecological stratum invalid");
    if (regeneration == BotanicalRegenerationStrategy::Count)
        return fail("ecological regeneration strategy invalid");
    if (typicalBiome == BotanicalBiome::Count)
        return fail("ecological biome invalid");
    const std::initializer_list<float> values = {
        temperatureMinC, temperaturePreferredMinC, temperaturePreferredMaxC,
        temperatureMaxC, precipitationMinMm, precipitationPreferredMinMm,
        precipitationPreferredMaxMm, precipitationMaxMm, moistureMin,
        moisturePreferredMin, moisturePreferredMax, moistureMax, soilDepthMin,
        fertilityMin, lightMin, lightPreferredMin, lightPreferredMax,
        shadeTolerance, elevationMaxMeters, slopeMax, rockTolerance,
        disturbanceTolerance, droughtTolerance, waterProximityPreference,
        fireSensitivity, windThrowRisk, growthRate, maturityYears,
        matureHeightMeters, matureCrownRadiusMeters, baseDensity, clumping,
        litterProduction, resproutProbability, pioneerAffinity, climaxAffinity};
    for (float v : values)
        if (!std::isfinite(v)) return fail("ecological profile non-finite value");
    if (temperatureMaxC < temperatureMinC ||
        precipitationMaxMm < precipitationMinMm ||
        moistureMax < moistureMin || soilDepthMin < 0.0f ||
        slopeMax <= 0.0f || baseDensity < 0.0f || baseDensity > 1.5f ||
        growthRate < 0.0f || growthRate > 2.0f || maturityYears <= 0.0f ||
        matureHeightMeters <= 0.0f || matureCrownRadiusMeters <= 0.0f ||
        shadeTolerance < 0.0f || shadeTolerance > 1.0f ||
        droughtTolerance < 0.0f || droughtTolerance > 1.0f ||
        fireSensitivity < 0.0f || fireSensitivity > 1.0f ||
        windThrowRisk < 0.0f || windThrowRisk > 1.0f ||
        resproutProbability < 0.0f || resproutProbability > 1.0f)
        return fail("ecological profile parameter out of range");
    return true;
}

float BotanicalEcologicalProfile::suitability(
    const BotanicalHabitatSample& h) const {
    if (h.elevationMeters > elevationMaxMeters || h.slope > slopeMax ||
        h.soilDepth < soilDepthMin)
        return 0.0f;
    const float temp = rangeSuitability(
        h.temperatureC, temperatureMinC, temperaturePreferredMinC,
        temperaturePreferredMaxC, temperatureMaxC);
    const float precip = rangeSuitability(
        h.annualPrecipitationMm, precipitationMinMm, precipitationPreferredMinMm,
        precipitationPreferredMaxMm, precipitationMaxMm);
    const float moisture = rangeSuitability(
        h.soilMoisture, moistureMin, moisturePreferredMin, moisturePreferredMax,
        moistureMax);
    const float effectiveLight = std::clamp(
        h.solarExposure * (1.0f - h.canopyCoverage * 0.78f) +
            shadeTolerance * h.canopyCoverage * 0.55f,
        0.0f, 1.0f);
    const float light = rangeSuitability(
        effectiveLight, lightMin * 0.5f, lightPreferredMin, lightPreferredMax,
        1.0001f);
    const float rock = 1.0f - std::clamp(
        (h.rockCoverage - rockTolerance) /
            std::max(0.05f, 1.0f - rockTolerance), 0.0f, 1.0f);
    const float slope = 1.0f - std::clamp(
        h.slope / std::max(slopeMax, 1e-3f), 0.0f, 1.0f) * 0.35f;
    const float fertility = 1.0f - std::clamp(
        (fertilityMin - h.soilFertility) / std::max(fertilityMin, 0.05f),
        0.0f, 1.0f) * 0.5f;
    const float water = 1.0f - std::clamp(
        std::fabs(h.waterProximity - waterProximityPreference) * 0.65f -
            (waterProximityPreference > 0.5f ? 0.05f : 0.0f),
        0.0f, 1.0f);
    const float dist = 1.0f - std::clamp(
        (h.disturbance - disturbanceTolerance) /
            std::max(0.05f, 1.0f - disturbanceTolerance), 0.0f, 1.0f) * 0.65f;
    return std::clamp(temp * precip * moisture * light * rock * slope *
                          fertility * water * dist,
                      0.0f, 1.0f);
}

geojson::Value BotanicalEcologicalProfile::toJson() const {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "speciesId", jstr(speciesId));
    documentJsonSetMember(o, "scientificName", jstr(scientificName));
    documentJsonSetMember(o, "stratum", jnum(static_cast<int>(stratum)));
    documentJsonSetMember(o, "regeneration",
                          jnum(static_cast<int>(regeneration)));
    documentJsonSetMember(o, "typicalBiome",
                          jnum(static_cast<int>(typicalBiome)));
    auto f = [&](const char* key, float v) { documentJsonSetMember(o, key, jnum(v)); };
    f("temperatureMinC", temperatureMinC);
    f("temperaturePreferredMinC", temperaturePreferredMinC);
    f("temperaturePreferredMaxC", temperaturePreferredMaxC);
    f("temperatureMaxC", temperatureMaxC);
    f("precipitationMinMm", precipitationMinMm);
    f("precipitationPreferredMinMm", precipitationPreferredMinMm);
    f("precipitationPreferredMaxMm", precipitationPreferredMaxMm);
    f("precipitationMaxMm", precipitationMaxMm);
    f("moistureMin", moistureMin);
    f("moisturePreferredMin", moisturePreferredMin);
    f("moisturePreferredMax", moisturePreferredMax);
    f("moistureMax", moistureMax);
    f("soilDepthMin", soilDepthMin); f("fertilityMin", fertilityMin);
    f("lightMin", lightMin); f("lightPreferredMin", lightPreferredMin);
    f("lightPreferredMax", lightPreferredMax);
    f("shadeTolerance", shadeTolerance);
    f("elevationMaxMeters", elevationMaxMeters);
    f("slopeMax", slopeMax); f("rockTolerance", rockTolerance);
    f("disturbanceTolerance", disturbanceTolerance);
    f("droughtTolerance", droughtTolerance);
    f("waterProximityPreference", waterProximityPreference);
    f("fireSensitivity", fireSensitivity);
    f("windThrowRisk", windThrowRisk);
    f("growthRate", growthRate); f("maturityYears", maturityYears);
    f("matureHeightMeters", matureHeightMeters);
    f("matureCrownRadiusMeters", matureCrownRadiusMeters);
    f("baseDensity", baseDensity); f("clumping", clumping);
    f("litterProduction", litterProduction);
    f("resproutProbability", resproutProbability);
    f("pioneerAffinity", pioneerAffinity);
    f("climaxAffinity", climaxAffinity);
    return o;
}

bool BotanicalEcologicalProfile::fromJson(const geojson::Value& node,
                                          std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "ecological profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "ecological profile speciesId missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "ecological profile scientificName missing";
        return false;
    }
    auto readEnum = [&](const char* key, int& value, int count) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number ||
            v->number < 0.0 || v->number >= static_cast<double>(count)) {
            if (error) *error = std::string("ecological profile.") + key + " invalid";
            return false;
        }
        value = static_cast<int>(v->number);
        return true;
    };
    int stratumValue = static_cast<int>(stratum);
    int regenValue = static_cast<int>(regeneration);
    int biomeValue = static_cast<int>(typicalBiome);
    if (!readEnum("stratum", stratumValue, static_cast<int>(BotanicalStratum::Count)) ||
        !readEnum("regeneration", regenValue,
                  static_cast<int>(BotanicalRegenerationStrategy::Count)) ||
        !readEnum("typicalBiome", biomeValue, static_cast<int>(BotanicalBiome::Count)))
        return false;
    stratum = static_cast<BotanicalStratum>(stratumValue);
    regeneration = static_cast<BotanicalRegenerationStrategy>(regenValue);
    typicalBiome = static_cast<BotanicalBiome>(biomeValue);
    return readF(node, "temperatureMinC", temperatureMinC, error) &&
           readF(node, "temperaturePreferredMinC", temperaturePreferredMinC, error) &&
           readF(node, "temperaturePreferredMaxC", temperaturePreferredMaxC, error) &&
           readF(node, "temperatureMaxC", temperatureMaxC, error) &&
           readF(node, "precipitationMinMm", precipitationMinMm, error) &&
           readF(node, "precipitationPreferredMinMm", precipitationPreferredMinMm, error) &&
           readF(node, "precipitationPreferredMaxMm", precipitationPreferredMaxMm, error) &&
           readF(node, "precipitationMaxMm", precipitationMaxMm, error) &&
           readF(node, "moistureMin", moistureMin, error) &&
           readF(node, "moisturePreferredMin", moisturePreferredMin, error) &&
           readF(node, "moisturePreferredMax", moisturePreferredMax, error) &&
           readF(node, "moistureMax", moistureMax, error) &&
           readF(node, "soilDepthMin", soilDepthMin, error) &&
           readF(node, "fertilityMin", fertilityMin, error) &&
           readF(node, "lightMin", lightMin, error) &&
           readF(node, "lightPreferredMin", lightPreferredMin, error) &&
           readF(node, "lightPreferredMax", lightPreferredMax, error) &&
           readF(node, "shadeTolerance", shadeTolerance, error) &&
           readF(node, "elevationMaxMeters", elevationMaxMeters, error) &&
           readF(node, "slopeMax", slopeMax, error) &&
           readF(node, "rockTolerance", rockTolerance, error) &&
           readF(node, "disturbanceTolerance", disturbanceTolerance, error) &&
           readF(node, "droughtTolerance", droughtTolerance, error) &&
           readF(node, "waterProximityPreference", waterProximityPreference, error) &&
           readF(node, "fireSensitivity", fireSensitivity, error) &&
           readF(node, "windThrowRisk", windThrowRisk, error) &&
           readF(node, "growthRate", growthRate, error) &&
           readF(node, "maturityYears", maturityYears, error) &&
           readF(node, "matureHeightMeters", matureHeightMeters, error) &&
           readF(node, "matureCrownRadiusMeters", matureCrownRadiusMeters, error) &&
           readF(node, "baseDensity", baseDensity, error) &&
           readF(node, "clumping", clumping, error) &&
           readF(node, "litterProduction", litterProduction, error) &&
           readF(node, "resproutProbability", resproutProbability, error) &&
           readF(node, "pioneerAffinity", pioneerAffinity, error) &&
           readF(node, "climaxAffinity", climaxAffinity, error) &&
           validate(error);
}
