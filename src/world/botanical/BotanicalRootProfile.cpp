#include "src/world/botanical/BotanicalRootProfile.hpp"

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

bool readFloat(const geojson::Value& node, const char* key, float& out,
               const std::string& ctx, std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = ctx + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}

} // namespace

bool BotanicalRootProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (speciesId.empty()) return fail("root profile speciesId is empty");
    if (scientificName.empty())
        return fail("root profile scientificName is empty");
    if (model == BotanicalRootModel::Count)
        return fail("root model out of range");
    if (outerMaterialProfile.empty() || exposedMaterialProfile.empty())
        return fail("root material profiles must be set");
    const std::initializer_list<float> values = {
        lateralSpread, maxDepth, shallowFraction, structuralRadiusRatio, taper,
        tortuosity, lateralAngleDeg, branchingAngleDeg, gravitropism,
        hydrotropism, soilResistanceResponse, obstacleAvoidance,
        surfaceExposure, surfaceExposureSlopeThreshold, moistureSeek,
        fineRootDensity, fineClusterRadius, anchoringStrength, damageResponse,
        knotTendency};
    for (float v : values)
        if (!std::isfinite(v)) return fail("root profile non-finite value");
    if (lateralSpread <= 0.05f || lateralSpread > 4.0f || maxDepth <= 0.05f ||
        maxDepth > 3.0f || shallowFraction < 0.0f || shallowFraction > 1.0f ||
        structuralRadiusRatio <= 0.0f || structuralRadiusRatio > 2.0f ||
        taper <= 0.0f || taper > 1.2f || tortuosity < 0.0f ||
        tortuosity > 1.5f || primaryCount < 1 || primaryCount > 32 ||
        secondaryCount < 0 || secondaryCount > 16 || tertiaryCount < 0 ||
        tertiaryCount > 12 || fineRootDensity < 0.0f ||
        fineRootDensity > 1.0f || fineClusterRadius <= 0.0f ||
        fineClusterRadius > 1.0f)
        return fail("root profile parameter out of range");
    for (float s : stageScale)
        if (!std::isfinite(s) || s <= 0.0f || s > 3.0f)
            return fail("root stage scale invalid");
    return true;
}

void BotanicalRootProfile::applyToTreeParameters(
    tree::TreeParameters& parameters) const {
    // Root-layer edit only; structure/foliage/bark/features stay untouched.
    parameters.rootsEnabled = true;
    parameters.rootDepth = std::clamp(maxDepth, 0.05f, 2.5f);
    parameters.rootSpread = std::clamp(lateralSpread, 0.05f, 3.0f);
    parameters.rootDensity = std::clamp(
        0.35f + 0.11f * static_cast<float>(primaryCount), 0.05f, 1.0f);
    parameters.rootPrimaryCount = std::clamp(primaryCount, 1, 24);
    parameters.rootSecondaryDensity = std::clamp(
        static_cast<float>(secondaryCount) / 10.0f, 0.0f, 1.0f);
    parameters.rootFineDensity = std::clamp(fineRootDensity, 0.0f, 1.0f);
    parameters.rootSurfaceExposure = std::clamp(surfaceExposure, 0.0f, 1.0f);
    parameters.rootButtressFlare = std::clamp(anchoringStrength * 0.35f, 0.0f, 1.5f);
    parameters.rootButtressHeight = std::clamp(0.12f + anchoringStrength * 0.25f,
                                               0.05f, 0.8f);
    parameters.rootRadiusScale = std::clamp(structuralRadiusRatio, 0.05f, 1.5f);
    parameters.rootTwist = std::clamp(tortuosity, 0.0f, 1.5f);
    parameters.rootDownwardBias = std::clamp(gravitropism, 0.0f, 1.0f);
}

geojson::Value BotanicalRootProfile::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "speciesId", jstr(speciesId));
    documentJsonSetMember(obj, "scientificName", jstr(scientificName));
    documentJsonSetMember(obj, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    documentJsonSetMember(obj, "model", jstr(botanicalRootModelKey(model)));
    documentJsonSetMember(obj, "outerMaterialProfile",
                          jstr(outerMaterialProfile));
    documentJsonSetMember(obj, "exposedMaterialProfile",
                          jstr(exposedMaterialProfile));
    auto set = [&](const char* key, float v) {
        documentJsonSetMember(obj, key, jnum(v));
    };
    set("lateralSpread", lateralSpread); set("maxDepth", maxDepth);
    set("shallowFraction", shallowFraction);
    set("structuralRadiusRatio", structuralRadiusRatio);
    set("taper", taper); set("tortuosity", tortuosity);
    set("lateralAngleDeg", lateralAngleDeg);
    set("branchingAngleDeg", branchingAngleDeg);
    documentJsonSetMember(obj, "primaryCount", jnum(primaryCount));
    documentJsonSetMember(obj, "secondaryCount", jnum(secondaryCount));
    documentJsonSetMember(obj, "tertiaryCount", jnum(tertiaryCount));
    set("gravitropism", gravitropism); set("hydrotropism", hydrotropism);
    set("soilResistanceResponse", soilResistanceResponse);
    set("obstacleAvoidance", obstacleAvoidance);
    set("surfaceExposure", surfaceExposure);
    set("surfaceExposureSlopeThreshold", surfaceExposureSlopeThreshold);
    set("moistureSeek", moistureSeek);
    set("fineRootDensity", fineRootDensity);
    set("fineClusterRadius", fineClusterRadius);
    set("anchoringStrength", anchoringStrength);
    set("damageResponse", damageResponse);
    set("knotTendency", knotTendency);
    return obj;
}

bool BotanicalRootProfile::fromJson(const geojson::Value& node,
                                    std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "root profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "root profile speciesId missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "root profile scientificName missing";
        return false;
    }
    double legacy = static_cast<int>(legacySpecies);
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy)) {
        legacySpecies = static_cast<tree::TreeSpeciesId>(static_cast<int>(legacy));
    }
    std::string modelKey;
    if (!documentJsonReadString(node, "model", modelKey) ||
        !botanicalRootModelFromKey(modelKey.c_str(), model)) {
        if (error) *error = "root profile model invalid";
        return false;
    }
    if (!documentJsonReadString(node, "outerMaterialProfile",
                                outerMaterialProfile) ||
        !documentJsonReadString(node, "exposedMaterialProfile",
                                exposedMaterialProfile)) {
        if (error) *error = "root profile material profiles missing";
        return false;
    }
    const std::string ctx = "root." + speciesId;
    if (!readFloat(node, "lateralSpread", lateralSpread, ctx, error) ||
        !readFloat(node, "maxDepth", maxDepth, ctx, error) ||
        !readFloat(node, "shallowFraction", shallowFraction, ctx, error) ||
        !readFloat(node, "structuralRadiusRatio", structuralRadiusRatio, ctx, error) ||
        !readFloat(node, "taper", taper, ctx, error) ||
        !readFloat(node, "tortuosity", tortuosity, ctx, error) ||
        !readFloat(node, "lateralAngleDeg", lateralAngleDeg, ctx, error) ||
        !readFloat(node, "branchingAngleDeg", branchingAngleDeg, ctx, error) ||
        !readFloat(node, "gravitropism", gravitropism, ctx, error) ||
        !readFloat(node, "hydrotropism", hydrotropism, ctx, error) ||
        !readFloat(node, "soilResistanceResponse", soilResistanceResponse, ctx, error) ||
        !readFloat(node, "obstacleAvoidance", obstacleAvoidance, ctx, error) ||
        !readFloat(node, "surfaceExposure", surfaceExposure, ctx, error) ||
        !readFloat(node, "surfaceExposureSlopeThreshold",
                   surfaceExposureSlopeThreshold, ctx, error) ||
        !readFloat(node, "moistureSeek", moistureSeek, ctx, error) ||
        !readFloat(node, "fineRootDensity", fineRootDensity, ctx, error) ||
        !readFloat(node, "fineClusterRadius", fineClusterRadius, ctx, error) ||
        !readFloat(node, "anchoringStrength", anchoringStrength, ctx, error) ||
        !readFloat(node, "damageResponse", damageResponse, ctx, error) ||
        !readFloat(node, "knotTendency", knotTendency, ctx, error))
        return false;
    auto readInt = [&](const char* key, int& out) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number) {
            if (error) *error = ctx + "." + key + " must be integer";
            return false;
        }
        out = static_cast<int>(v->number);
        return true;
    };
    if (!readInt("primaryCount", primaryCount) ||
        !readInt("secondaryCount", secondaryCount) ||
        !readInt("tertiaryCount", tertiaryCount))
        return false;
    return validate(error);
}
