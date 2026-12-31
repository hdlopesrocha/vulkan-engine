#include "src/world/trees/document/TreeDocument.hpp"

#include <algorithm>
#include <cerrno>
#include <sys/stat.h>
#include <cmath>
#include <filesystem>
#include <array>
#include <fstream>
#include <limits>
#include <sstream>
#include <string_view>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"

namespace {

// A document without an explicit version retains legacy v2 semantics. Never
// initialize this from kFormatVersion or old versionless files would be
// misclassified as the current v3 schema.
constexpr int kLegacyImplicitFormatVersion = 2;

geojson::Value jobject() {
    geojson::Value value;
    value.type = geojson::Value::Type::Object;
    return value;
}

geojson::Value jarray() {
    geojson::Value value;
    value.type = geojson::Value::Type::Array;
    return value;
}

geojson::Value jstr(const std::string& text) {
    geojson::Value value;
    value.type = geojson::Value::Type::String;
    value.string = text;
    return value;
}

geojson::Value jnum(double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    return node;
}

geojson::Value jbool(bool value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Bool;
    node.boolean = value;
    return node;
}

geojson::Value jvec2(const glm::vec2& v) {
    geojson::Value arr = jarray();
    arr.array.push_back(jnum(v.x));
    arr.array.push_back(jnum(v.y));
    return arr;
}

void append(geojson::Value& array, geojson::Value value) {
    array.array.push_back(std::move(value));
}

bool getNum(const geojson::Value& obj, const char* key, double& out) {
    return documentJsonReadNumber(obj, key, out);
}

bool requireNum(const geojson::Value& obj, const char* key, double& out,
                const std::string& ctx, std::string* error) {
    if (!getNum(obj, key, out) || !std::isfinite(out)) {
        if (error) *error = ctx + " missing/invalid '" + key + "'";
        return false;
    }
    return true;
}

bool requireInt(const geojson::Value& obj, const char* key, int& out,
                const std::string& ctx, std::string* error) {
    double value = 0.0;
    if (!requireNum(obj, key, value, ctx, error) ||
        std::floor(value) != value) {
        if (error) *error = ctx + "." + key + " must be an integer";
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

bool requireUInt(const geojson::Value& obj, const char* key, uint32_t& out,
                 const std::string& ctx, std::string* error) {
    double value = 0.0;
    if (!requireNum(obj, key, value, ctx, error) || value < 0.0 ||
        std::floor(value) != value) {
        if (error) *error = ctx + "." + key + " must be a uint32";
        return false;
    }
    out = static_cast<uint32_t>(value);
    return true;
}

bool requireFloat(const geojson::Value& obj, const char* key, float& out,
                  const std::string& ctx, std::string* error) {
    double value = 0.0;
    if (!requireNum(obj, key, value, ctx, error)) return false;
    out = static_cast<float>(value);
    return true;
}

bool requireBool(const geojson::Value& obj, const char* key, bool& out,
                 const std::string& ctx, std::string* error) {
    if (!documentJsonReadBool(obj, key, out)) {
        if (error) *error = ctx + " missing/invalid bool '" + key + "'";
        return false;
    }
    return true;
}

bool requireVec3(const geojson::Value& obj, const char* key, glm::vec3& out,
                 const std::string& ctx, std::string* error) {
    if (!documentJsonReadVec3(documentJsonMember(obj, key), out)) {
        if (error) *error = ctx + "." + key + " must be a vec3";
        return false;
    }
    return true;
}

bool optionalFloat(const geojson::Value& obj, const char* key, float& out,
                   const std::string& ctx, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonIsFiniteNumber(*node)) {
        if (error) *error = ctx + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(node->number);
    return true;
}

bool optionalInt(const geojson::Value& obj, const char* key, int& out,
                 const std::string& ctx, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonIsFiniteNumber(*node) ||
        std::floor(node->number) != node->number) {
        if (error) *error = ctx + "." + key + " must be an integer";
        return false;
    }
    out = static_cast<int>(node->number);
    return true;
}

bool optionalBool(const geojson::Value& obj, const char* key, bool& out,
                  const std::string& ctx, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (node->type != geojson::Value::Type::Bool) {
        if (error) *error = ctx + "." + key + " must be a bool";
        return false;
    }
    out = node->boolean;
    return true;
}

bool optionalVec3(const geojson::Value& obj, const char* key, glm::vec3& out,
                  const std::string& ctx, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonReadVec3(node, out)) {
        if (error) *error = ctx + "." + key + " must be a vec3";
        return false;
    }
    return true;
}

geojson::Value noiseToJson(const tree::TreeNoiseParameters& n) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "type", jnum(static_cast<int>(n.type)));
    documentJsonSetMember(o, "frequency", jnum(n.frequency));
    documentJsonSetMember(o, "amplitude", jnum(n.amplitude));
    documentJsonSetMember(o, "octaves", jnum(n.octaves));
    documentJsonSetMember(o, "lacunarity", jnum(n.lacunarity));
    documentJsonSetMember(o, "persistence", jnum(n.persistence));
    documentJsonSetMember(o, "bias", jnum(n.bias));
    documentJsonSetMember(o, "strength", jnum(n.strength));
    documentJsonSetMember(o, "seed", jnum(n.seed));
    documentJsonSetMember(o, "direction", documentJsonVec3(n.direction));
    documentJsonSetMember(o, "normalize", jbool(n.normalize));
    return o;
}

bool noiseFromJson(const geojson::Value* node, tree::TreeNoiseParameters& n,
                   const std::string& ctx, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    int type = 0;
    if (!requireInt(*node, "type", type, ctx, error) ||
        !requireFloat(*node, "frequency", n.frequency, ctx, error) ||
        !requireFloat(*node, "amplitude", n.amplitude, ctx, error) ||
        !requireInt(*node, "octaves", n.octaves, ctx, error) ||
        !requireFloat(*node, "lacunarity", n.lacunarity, ctx, error) ||
        !requireFloat(*node, "persistence", n.persistence, ctx, error) ||
        !requireFloat(*node, "bias", n.bias, ctx, error) ||
        !requireFloat(*node, "strength", n.strength, ctx, error) ||
        !requireUInt(*node, "seed", n.seed, ctx, error) ||
        !requireVec3(*node, "direction", n.direction, ctx, error) ||
        !requireBool(*node, "normalize", n.normalize, ctx, error))
        return false;
    n.type = static_cast<tree::TreeNoiseType>(type);
    return true;
}

geojson::Value maskToJson(const tree::AttractorMask& m) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "useCrownEnvelope", jbool(m.useCrownEnvelope));
    documentJsonSetMember(o, "surfaceOnly", jbool(m.surfaceOnly));
    documentJsonSetMember(o, "surfaceThreshold", jnum(m.surfaceThreshold));
    documentJsonSetMember(o, "useHeight", jbool(m.useHeight));
    documentJsonSetMember(o, "minHeight", jnum(m.minHeight));
    documentJsonSetMember(o, "maxHeight", jnum(m.maxHeight));
    documentJsonSetMember(o, "useHorizontal", jbool(m.useHorizontal));
    documentJsonSetMember(o, "minRadius", jnum(m.minRadius));
    documentJsonSetMember(o, "maxRadius", jnum(m.maxRadius));
    documentJsonSetMember(o, "useDirection", jbool(m.useDirection));
    documentJsonSetMember(o, "direction", documentJsonVec3(m.direction));
    documentJsonSetMember(o, "minDirectionCos", jnum(m.minDirectionCos));
    documentJsonSetMember(o, "useLight", jbool(m.useLight));
    documentJsonSetMember(o, "minLight", jnum(m.minLight));
    documentJsonSetMember(o, "useEnvironment", jbool(m.useEnvironment));
    documentJsonSetMember(o, "minMoisture", jnum(m.minMoisture));
    documentJsonSetMember(o, "minSoil", jnum(m.minSoil));
    documentJsonSetMember(o, "useProcedural", jbool(m.useProcedural));
    documentJsonSetMember(o, "proceduralNoise", noiseToJson(m.proceduralNoise));
    documentJsonSetMember(o, "proceduralThreshold", jnum(m.proceduralThreshold));
    documentJsonSetMember(o, "invertProcedural", jbool(m.invertProcedural));
    return o;
}

bool maskFromJson(const geojson::Value* node, tree::AttractorMask& m,
                  const std::string& ctx, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    if (!requireBool(*node, "useCrownEnvelope", m.useCrownEnvelope, ctx, error) ||
        !requireBool(*node, "surfaceOnly", m.surfaceOnly, ctx, error) ||
        !requireFloat(*node, "surfaceThreshold", m.surfaceThreshold, ctx, error) ||
        !requireBool(*node, "useHeight", m.useHeight, ctx, error) ||
        !requireFloat(*node, "minHeight", m.minHeight, ctx, error) ||
        !requireFloat(*node, "maxHeight", m.maxHeight, ctx, error) ||
        !requireBool(*node, "useHorizontal", m.useHorizontal, ctx, error) ||
        !requireFloat(*node, "minRadius", m.minRadius, ctx, error) ||
        !requireFloat(*node, "maxRadius", m.maxRadius, ctx, error) ||
        !requireBool(*node, "useDirection", m.useDirection, ctx, error) ||
        !requireVec3(*node, "direction", m.direction, ctx, error) ||
        !requireFloat(*node, "minDirectionCos", m.minDirectionCos, ctx, error) ||
        !requireBool(*node, "useLight", m.useLight, ctx, error) ||
        !requireFloat(*node, "minLight", m.minLight, ctx, error) ||
        !requireBool(*node, "useEnvironment", m.useEnvironment, ctx, error) ||
        !requireFloat(*node, "minMoisture", m.minMoisture, ctx, error) ||
        !requireFloat(*node, "minSoil", m.minSoil, ctx, error) ||
        !requireBool(*node, "useProcedural", m.useProcedural, ctx, error) ||
        !noiseFromJson(documentJsonMember(*node, "proceduralNoise"),
                       m.proceduralNoise, ctx + ".proceduralNoise", error) ||
        !requireFloat(*node, "proceduralThreshold", m.proceduralThreshold, ctx, error) ||
        !requireBool(*node, "invertProcedural", m.invertProcedural, ctx, error))
        return false;
    return true;
}

geojson::Value distributionToJson(const tree::AttractorDistributionParameters& d) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "deriveMinimumSeparation", jbool(d.deriveMinimumSeparation));
    documentJsonSetMember(o, "minimumSeparation", jnum(d.minimumSeparation));
    documentJsonSetMember(o, "blueNoiseAttempts", jnum(d.blueNoiseAttempts));
    documentJsonSetMember(o, "stratifiedCells", jnum(d.stratifiedCells));
    documentJsonSetMember(o, "stratifiedJitter", jnum(d.stratifiedJitter));
    documentJsonSetMember(o, "clusterCount", jnum(d.clusterCount));
    documentJsonSetMember(o, "clusterRadius", jnum(d.clusterRadius));
    documentJsonSetMember(o, "clusterDensity", jnum(d.clusterDensity));
    documentJsonSetMember(o, "clusterVariation", jnum(d.clusterVariation));
    documentJsonSetMember(o, "hybridVolume", jnum(d.hybridVolume));
    documentJsonSetMember(o, "hybridShell", jnum(d.hybridShell));
    documentJsonSetMember(o, "hybridUniformRandom", jnum(d.hybridUniformRandom));
    documentJsonSetMember(o, "hybridBlueNoise", jnum(d.hybridBlueNoise));
    documentJsonSetMember(o, "hybridStratified", jnum(d.hybridStratified));
    documentJsonSetMember(o, "hybridPerlin", jnum(d.hybridPerlin));
    documentJsonSetMember(o, "hybridFbm", jnum(d.hybridFbm));
    documentJsonSetMember(o, "hybridClustered", jnum(d.hybridClustered));
    documentJsonSetMember(o, "densityModulationEnabled", jbool(d.densityModulationEnabled));
    documentJsonSetMember(o, "densityNoise", noiseToJson(d.densityNoise));
    documentJsonSetMember(o, "densityNormalizationStrength", jnum(d.densityNormalizationStrength));
    documentJsonSetMember(o, "normalizeDensity", jbool(d.normalizeDensity));
    documentJsonSetMember(o, "targetAcceptedCount", jbool(d.targetAcceptedCount));
    documentJsonSetMember(o, "targetAccepted", jnum(d.targetAccepted));
    documentJsonSetMember(o, "candidateBudget", jnum(d.candidateBudget));
    documentJsonSetMember(o, "displacementNoise", noiseToJson(d.displacementNoise));
    documentJsonSetMember(o, "displacementAmplitude", jnum(d.displacementAmplitude));
    documentJsonSetMember(o, "independentDisplacementChannels", jbool(d.independentDisplacementChannels));
    documentJsonSetMember(o, "secondaryDisplacementFrequency", jnum(d.secondaryDisplacementFrequency));
    documentJsonSetMember(o, "mask", maskToJson(d.mask));
    return o;
}

bool distributionFromJson(const geojson::Value* node,
                          tree::AttractorDistributionParameters& d,
                          const std::string& ctx, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    if (!requireBool(*node, "deriveMinimumSeparation", d.deriveMinimumSeparation, ctx, error) ||
        !requireFloat(*node, "minimumSeparation", d.minimumSeparation, ctx, error) ||
        !requireInt(*node, "blueNoiseAttempts", d.blueNoiseAttempts, ctx, error) ||
        !requireInt(*node, "stratifiedCells", d.stratifiedCells, ctx, error) ||
        !requireFloat(*node, "stratifiedJitter", d.stratifiedJitter, ctx, error) ||
        !requireInt(*node, "clusterCount", d.clusterCount, ctx, error) ||
        !requireFloat(*node, "clusterRadius", d.clusterRadius, ctx, error) ||
        !requireFloat(*node, "clusterDensity", d.clusterDensity, ctx, error) ||
        !requireFloat(*node, "clusterVariation", d.clusterVariation, ctx, error) ||
        !requireFloat(*node, "hybridVolume", d.hybridVolume, ctx, error) ||
        !requireFloat(*node, "hybridShell", d.hybridShell, ctx, error) ||
        !requireFloat(*node, "hybridUniformRandom", d.hybridUniformRandom, ctx, error) ||
        !requireFloat(*node, "hybridBlueNoise", d.hybridBlueNoise, ctx, error) ||
        !requireFloat(*node, "hybridStratified", d.hybridStratified, ctx, error) ||
        !requireFloat(*node, "hybridPerlin", d.hybridPerlin, ctx, error) ||
        !requireFloat(*node, "hybridFbm", d.hybridFbm, ctx, error) ||
        !requireFloat(*node, "hybridClustered", d.hybridClustered, ctx, error) ||
        !requireBool(*node, "densityModulationEnabled", d.densityModulationEnabled, ctx, error) ||
        !noiseFromJson(documentJsonMember(*node, "densityNoise"), d.densityNoise,
                       ctx + ".densityNoise", error) ||
        !requireFloat(*node, "densityNormalizationStrength", d.densityNormalizationStrength, ctx, error) ||
        !requireBool(*node, "normalizeDensity", d.normalizeDensity, ctx, error) ||
        !requireBool(*node, "targetAcceptedCount", d.targetAcceptedCount, ctx, error) ||
        !requireInt(*node, "targetAccepted", d.targetAccepted, ctx, error) ||
        !requireInt(*node, "candidateBudget", d.candidateBudget, ctx, error) ||
        !noiseFromJson(documentJsonMember(*node, "displacementNoise"), d.displacementNoise,
                       ctx + ".displacementNoise", error) ||
        !requireFloat(*node, "displacementAmplitude", d.displacementAmplitude, ctx, error) ||
        !requireBool(*node, "independentDisplacementChannels", d.independentDisplacementChannels, ctx, error) ||
        !requireFloat(*node, "secondaryDisplacementFrequency", d.secondaryDisplacementFrequency, ctx, error) ||
        !maskFromJson(documentJsonMember(*node, "mask"), d.mask, ctx + ".mask", error))
        return false;
    return true;
}

geojson::Value growthToJson(const tree::TreeGrowthParameters& g) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "strategy", jnum(static_cast<int>(g.strategy)));
    documentJsonSetMember(o, "influenceRadius", jnum(g.influenceRadius));
    documentJsonSetMember(o, "killRadius", jnum(g.killRadius));
    documentJsonSetMember(o, "segmentLength", jnum(g.segmentLength));
    documentJsonSetMember(o, "upwardBias", jnum(g.upwardBias));
    documentJsonSetMember(o, "direction", documentJsonVec3(g.direction));
    documentJsonSetMember(o, "speciesDirection", documentJsonVec3(g.speciesDirection));
    documentJsonSetMember(o, "attractorWeight", jnum(g.attractorWeight));
    documentJsonSetMember(o, "directionalWeight", jnum(g.directionalWeight));
    documentJsonSetMember(o, "speciesDirectionWeight", jnum(g.speciesDirectionWeight));
    documentJsonSetMember(o, "gravity", jnum(g.gravity));
    documentJsonSetMember(o, "phototropism", jnum(g.phototropism));
    documentJsonSetMember(o, "competitionWeight", jnum(g.competitionWeight));
    documentJsonSetMember(o, "environmentalSensitivity", jnum(g.environmentalSensitivity));
    return o;
}

bool growthFromJson(const geojson::Value* node, tree::TreeGrowthParameters& g,
                    const std::string& ctx, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    int strategy = 0;
    if (!requireInt(*node, "strategy", strategy, ctx, error) ||
        !requireFloat(*node, "influenceRadius", g.influenceRadius, ctx, error) ||
        !requireFloat(*node, "killRadius", g.killRadius, ctx, error) ||
        !requireFloat(*node, "segmentLength", g.segmentLength, ctx, error) ||
        !requireFloat(*node, "upwardBias", g.upwardBias, ctx, error) ||
        !requireVec3(*node, "direction", g.direction, ctx, error) ||
        !requireVec3(*node, "speciesDirection", g.speciesDirection, ctx, error) ||
        !requireFloat(*node, "attractorWeight", g.attractorWeight, ctx, error) ||
        !requireFloat(*node, "directionalWeight", g.directionalWeight, ctx, error) ||
        !requireFloat(*node, "speciesDirectionWeight", g.speciesDirectionWeight, ctx, error) ||
        !requireFloat(*node, "gravity", g.gravity, ctx, error) ||
        !requireFloat(*node, "phototropism", g.phototropism, ctx, error) ||
        !requireFloat(*node, "competitionWeight", g.competitionWeight, ctx, error) ||
        !requireFloat(*node, "environmentalSensitivity", g.environmentalSensitivity, ctx, error))
        return false;
    g.strategy = static_cast<tree::TreeGrowthStrategy>(strategy);
    return true;
}

geojson::Value environmentToJson(const tree::TreeGrowthEnvironment& e) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "enabled", jbool(e.enabled));
    documentJsonSetMember(o, "lightDirection", documentJsonVec3(e.lightDirection));
    documentJsonSetMember(o, "lightIntensity", jnum(e.lightIntensity));
    documentJsonSetMember(o, "lightVariation", jnum(e.lightVariation));
    documentJsonSetMember(o, "lightSeed", jnum(e.lightSeed));
    documentJsonSetMember(o, "windDirection", documentJsonVec3(e.windDirection));
    documentJsonSetMember(o, "windIntensity", jnum(e.windIntensity));
    documentJsonSetMember(o, "windVariation", jnum(e.windVariation));
    documentJsonSetMember(o, "moisture", jnum(e.moisture));
    documentJsonSetMember(o, "soilQuality", jnum(e.soilQuality));
    documentJsonSetMember(o, "availableSpace", jnum(e.availableSpace));
    documentJsonSetMember(o, "neighbourDensity", jnum(e.neighbourDensity));
    documentJsonSetMember(o, "terrainNormal", documentJsonVec3(e.terrainNormal));
    return o;
}

bool environmentFromJson(const geojson::Value* node, tree::TreeGrowthEnvironment& e,
                         const std::string& ctx, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    return requireBool(*node, "enabled", e.enabled, ctx, error) &&
           requireVec3(*node, "lightDirection", e.lightDirection, ctx, error) &&
           requireFloat(*node, "lightIntensity", e.lightIntensity, ctx, error) &&
           requireFloat(*node, "lightVariation", e.lightVariation, ctx, error) &&
           requireFloat(*node, "lightSeed", e.lightSeed, ctx, error) &&
           requireVec3(*node, "windDirection", e.windDirection, ctx, error) &&
           requireFloat(*node, "windIntensity", e.windIntensity, ctx, error) &&
           requireFloat(*node, "windVariation", e.windVariation, ctx, error) &&
           requireFloat(*node, "moisture", e.moisture, ctx, error) &&
           requireFloat(*node, "soilQuality", e.soilQuality, ctx, error) &&
           requireFloat(*node, "availableSpace", e.availableSpace, ctx, error) &&
           requireFloat(*node, "neighbourDensity", e.neighbourDensity, ctx, error) &&
           requireVec3(*node, "terrainNormal", e.terrainNormal, ctx, error);
}

geojson::Value branchingToJson(const tree::BranchingProfile& b) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "maxBranchOrder", jnum(b.maxBranchOrder));
    documentJsonSetMember(o, "branchingFrequency", jnum(b.branchingFrequency));
    documentJsonSetMember(o, "branchAngleDeg", jnum(b.branchAngleDeg));
    documentJsonSetMember(o, "branchAngleVariationDeg", jnum(b.branchAngleVariationDeg));
    documentJsonSetMember(o, "branchCurvature", jnum(b.branchCurvature));
    documentJsonSetMember(o, "branchLengthScale", jnum(b.branchLengthScale));
    documentJsonSetMember(o, "branchLengthVariation", jnum(b.branchLengthVariation));
    documentJsonSetMember(o, "apicalDominance", jnum(b.apicalDominance));
    documentJsonSetMember(o, "lateralBranching", jnum(b.lateralBranching));
    documentJsonSetMember(o, "orderDistributionBias", jnum(b.orderDistributionBias));
    documentJsonSetMember(o, "splitProbability", jnum(b.splitProbability));
    return o;
}

bool branchingFromJson(const geojson::Value* node, tree::BranchingProfile& b,
                       const std::string& ctx, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    return requireInt(*node, "maxBranchOrder", b.maxBranchOrder, ctx, error) &&
           requireFloat(*node, "branchingFrequency", b.branchingFrequency, ctx, error) &&
           requireFloat(*node, "branchAngleDeg", b.branchAngleDeg, ctx, error) &&
           requireFloat(*node, "branchAngleVariationDeg", b.branchAngleVariationDeg, ctx, error) &&
           requireFloat(*node, "branchCurvature", b.branchCurvature, ctx, error) &&
           requireFloat(*node, "branchLengthScale", b.branchLengthScale, ctx, error) &&
           requireFloat(*node, "branchLengthVariation", b.branchLengthVariation, ctx, error) &&
           requireFloat(*node, "apicalDominance", b.apicalDominance, ctx, error) &&
           requireFloat(*node, "lateralBranching", b.lateralBranching, ctx, error) &&
           requireFloat(*node, "orderDistributionBias", b.orderDistributionBias, ctx, error) &&
           requireFloat(*node, "splitProbability", b.splitProbability, ctx, error);
}

const char* materialSlotName(size_t index) {
    switch (index) {
        case 0: return "trunkBark";
        case 1: return "branchBark";
        case 2: return "rootBark";
        case 3: return "exposedRoot";
        case 4: return "deadwood";
        default: return "detailWood";
    }
}

std::string& materialSlot(BotanicalMaterialBinding& binding,
                          size_t index) {
    switch (index) {
        case 0: return binding.trunkBark;
        case 1: return binding.branchBark;
        case 2: return binding.rootBark;
        case 3: return binding.exposedRoot;
        case 4: return binding.deadwood;
        default: return binding.detailWood;
    }
}

const std::string& materialSlot(const BotanicalMaterialBinding& binding,
                                size_t index) {
    switch (index) {
        case 0: return binding.trunkBark;
        case 1: return binding.branchBark;
        case 2: return binding.rootBark;
        case 3: return binding.exposedRoot;
        case 4: return binding.deadwood;
        default: return binding.detailWood;
    }
}

size_t materialSlotIndex(std::string_view key) {
    for (size_t i = 0; i < 6; ++i) {
        if (key == materialSlotName(i)) return i;
    }
    return 6;
}

geojson::Value materialsToJson(const BotanicalMaterialBinding& binding) {
    geojson::Value object = jobject();
    documentJsonSetMember(object, "trunkBark", jstr(binding.trunkBark));
    documentJsonSetMember(object, "branchBark", jstr(binding.branchBark));
    documentJsonSetMember(object, "rootBark", jstr(binding.rootBark));
    documentJsonSetMember(object, "exposedRoot", jstr(binding.exposedRoot));
    documentJsonSetMember(object, "deadwood", jstr(binding.deadwood));
    documentJsonSetMember(object, "detailWood", jstr(binding.detailWood));
    return object;
}

bool validateMaterialBindingWithPath(
    const BotanicalMaterialBinding& binding, const std::string& ctx,
    std::string* error) {
    if (binding.empty()) return true;
    std::string catalogError;
    if (BotanicalMaterialCatalog::validateBinding(binding, &catalogError)) {
        return true;
    }
    if (catalogError.rfind("binding must populate all six slots", 0) == 0) {
        for (size_t i = 0; i < 6; ++i) {
            if (materialSlot(binding, i).empty()) {
                if (error) {
                    *error = ctx + "." + materialSlotName(i) + ": " +
                             catalogError;
                }
                return false;
            }
        }
    }
    // Catalog slot-specific errors begin with "<slot>: <detail>" or
    // "<slot> must use organ ...". Always attach the exact slot JSON path.
    for (size_t i = 0; i < 6; ++i) {
        const std::string slot = materialSlotName(i);
        if (catalogError.rfind(slot, 0) != 0 ||
            catalogError.size() <= slot.size()) {
            continue;
        }
        const char separator = catalogError[slot.size()];
        if (separator != ':' && separator != ' ') continue;
        std::string detail = catalogError.substr(slot.size() + 1);
        while (!detail.empty() && detail.front() == ' ') detail.erase(0, 1);
        if (error) *error = ctx + "." + slot + ": " + detail;
        return false;
    }
    if (error) *error = ctx + ": " + catalogError;
    return false;
}

bool materialsFromJson(const geojson::Value* node, const std::string& ctx,
                       BotanicalMaterialBinding& out,
                       std::string* error) {
    if (!node) {
        if (error) *error = ctx + ": missing required object for v3";
        return false;
    }
    if (!node->isObject()) {
        if (error) *error = ctx + ": must be an object";
        return false;
    }
    struct SlotState {
        bool present = false;
        std::string value;
    };
    std::array<SlotState, 6> slots;
    for (const auto& [key, value] : node->object) {
        const size_t index = materialSlotIndex(key);
        if (index >= 6) {
            if (error) {
                *error = ctx + "." + key + ": unknown material slot property";
            }
            return false;
        }
        if (slots[index].present) {
            if (error) {
                *error = ctx + "." + key + ": duplicate material slot property";
            }
            return false;
        }
        if (value.type != geojson::Value::Type::String) {
            if (error) {
                *error = ctx + "." + key + ": must be a string";
            }
            return false;
        }
        slots[index].present = true;
        slots[index].value = value.string;
    }
    for (size_t i = 0; i < 6; ++i) {
        if (!slots[i].present) {
            if (error) {
                *error = ctx + "." + materialSlotName(i) +
                         ": missing required string property";
            }
            return false;
        }
    }
    BotanicalMaterialBinding parsed;
    for (size_t i = 0; i < 6; ++i) {
        materialSlot(parsed, i) = slots[i].value;
    }
    if (!validateMaterialBindingWithPath(parsed, ctx, error)) return false;
    out = std::move(parsed);
    return true;
}

geojson::Value parametersToJson(const tree::TreeParameters& p) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "species", jnum(static_cast<int>(p.species)));
    documentJsonSetMember(o, "ageStage", jnum(static_cast<int>(p.ageStage)));
    documentJsonSetMember(o, "generationLod", jnum(static_cast<int>(p.generationLod)));
    documentJsonSetMember(o, "crownShape", jnum(static_cast<int>(p.crownShape)));
    documentJsonSetMember(o, "crownDistribution", jnum(static_cast<int>(p.crownDistribution)));
    documentJsonSetMember(o, "distributionParams", distributionToJson(p.distributionParams));
    documentJsonSetMember(o, "crownCenterY", jnum(p.crownCenterY));
    documentJsonSetMember(o, "crownRadiusXZ", jnum(p.crownRadiusXZ));
    documentJsonSetMember(o, "crownRadiusY", jnum(p.crownRadiusY));
    documentJsonSetMember(o, "crownFlattenZ", jnum(p.crownFlattenZ));
    documentJsonSetMember(o, "crownShellThickness", jnum(p.crownShellThickness));
    documentJsonSetMember(o, "crownAsymmetry", jvec2(p.crownAsymmetry));
    documentJsonSetMember(o, "crownEnvelopeVariation", jnum(p.crownEnvelopeVariation));
    documentJsonSetMember(o, "crownDensityDistribution", jnum(p.crownDensityDistribution));
    documentJsonSetMember(o, "attractorCount", jnum(p.attractorCount));
    documentJsonSetMember(o, "seed", jnum(p.seed));
    documentJsonSetMember(o, "influenceRadius", jnum(p.influenceRadius));
    documentJsonSetMember(o, "killRadius", jnum(p.killRadius));
    documentJsonSetMember(o, "segmentLength", jnum(p.segmentLength));
    documentJsonSetMember(o, "upwardBias", jnum(p.upwardBias));
    documentJsonSetMember(o, "maxIterations", jnum(p.maxIterations));
    documentJsonSetMember(o, "maxNodes", jnum(p.maxNodes));
    documentJsonSetMember(o, "growth", growthToJson(p.growth));
    documentJsonSetMember(o, "environment", environmentToJson(p.environment));
    documentJsonSetMember(o, "branching", branchingToJson(p.branching));
    documentJsonSetMember(o, "trunkInitialHeight", jnum(p.trunkInitialHeight));
    documentJsonSetMember(o, "trunkCurvature", jnum(p.trunkCurvature));
    documentJsonSetMember(o, "trunkAsymmetry", jnum(p.trunkAsymmetry));
    documentJsonSetMember(o, "trunkBranchingHeight", jnum(p.trunkBranchingHeight));
    documentJsonSetMember(o, "trunkIrregularity", jnum(p.trunkIrregularity));
    documentJsonSetMember(o, "taperFunction", jnum(static_cast<int>(p.taperFunction)));
    documentJsonSetMember(o, "rootRadius", jnum(p.rootRadius));
    documentJsonSetMember(o, "taper", jnum(p.taper));
    documentJsonSetMember(o, "taperRate", jnum(p.taperRate));
    documentJsonSetMember(o, "pipeExponent", jnum(p.pipeExponent));
    documentJsonSetMember(o, "minRadius", jnum(p.minRadius));
    geojson::Value scale = jarray();
    for (float value : p.branchOrderRadiusScale) append(scale, jnum(value));
    documentJsonSetMember(o, "branchOrderRadiusScale", scale);
    documentJsonSetMember(o, "radiusVariation", jnum(p.radiusVariation));
    documentJsonSetMember(o, "individualVariation", jnum(p.individualVariation));
    documentJsonSetMember(o, "crownVariation", jnum(p.crownVariation));
    documentJsonSetMember(o, "branchVariation", jnum(p.branchVariation));
    documentJsonSetMember(o, "foliageVariation", jnum(p.foliageVariation));
    documentJsonSetMember(o, "meshMinSize", jnum(p.meshMinSize));
    documentJsonSetMember(o, "emitLight", jbool(p.emitLight));
    documentJsonSetMember(o, "lightColor", documentJsonVec3(p.lightColor));
    documentJsonSetMember(o, "lightIntensity", jnum(p.lightIntensity));
    documentJsonSetMember(o, "lightRange", jnum(p.lightRange));
    documentJsonSetMember(o, "lightGlow", jnum(p.lightGlow));
    documentJsonSetMember(o, "season", jnum(static_cast<int>(p.season)));
    documentJsonSetMember(o, "trunkBaseFlare", jnum(p.trunkBaseFlare));
    documentJsonSetMember(o, "trunkFlareHeight", jnum(p.trunkFlareHeight));
    documentJsonSetMember(o, "trunkTwist", jnum(p.trunkTwist));
    documentJsonSetMember(o, "trunkCrossSectionIrregularity",
                          jnum(p.trunkCrossSectionIrregularity));
    documentJsonSetMember(o, "trunkButtressCount", jnum(p.trunkButtressCount));
    documentJsonSetMember(o, "trunkHollowFraction", jnum(p.trunkHollowFraction));
    documentJsonSetMember(o, "trunkCavityFraction", jnum(p.trunkCavityFraction));
    documentJsonSetMember(o, "trunkKnotTendency", jnum(p.trunkKnotTendency));
    documentJsonSetMember(o, "deadBranchFraction", jnum(p.deadBranchFraction));
    documentJsonSetMember(o, "brokenBranchFraction", jnum(p.brokenBranchFraction));
    documentJsonSetMember(o, "trunkClusteredStems", jnum(p.trunkClusteredStems));
    documentJsonSetMember(o, "barkType", jnum(static_cast<int>(p.barkType)));
    documentJsonSetMember(o, "barkRoughness", jnum(p.barkRoughness));
    documentJsonSetMember(o, "barkFissureDepth", jnum(p.barkFissureDepth));
    documentJsonSetMember(o, "barkFissureFrequency", jnum(p.barkFissureFrequency));
    documentJsonSetMember(o, "barkCorkThickness", jnum(p.barkCorkThickness));
    documentJsonSetMember(o, "barkPeeling", jnum(p.barkPeeling));
    documentJsonSetMember(o, "barkPlateScale", jnum(p.barkPlateScale));
    documentJsonSetMember(o, "barkPrimaryColor", documentJsonVec3(p.barkPrimaryColor));
    documentJsonSetMember(o, "barkSecondaryColor", documentJsonVec3(p.barkSecondaryColor));
    documentJsonSetMember(o, "barkMaterialBase", jnum(p.barkMaterialBase));
    documentJsonSetMember(o, "rootsEnabled", jbool(p.rootsEnabled));
    documentJsonSetMember(o, "rootArchitecture",
                          jnum(static_cast<int>(p.rootArchitecture)));
    documentJsonSetMember(o, "rootMode", jnum(static_cast<int>(p.rootMode)));
    documentJsonSetMember(o, "rootDepth", jnum(p.rootDepth));
    documentJsonSetMember(o, "rootSpread", jnum(p.rootSpread));
    documentJsonSetMember(o, "rootDensity", jnum(p.rootDensity));
    documentJsonSetMember(o, "rootPrimaryCount", jnum(p.rootPrimaryCount));
    documentJsonSetMember(o, "rootSecondaryDensity", jnum(p.rootSecondaryDensity));
    documentJsonSetMember(o, "rootFineDensity", jnum(p.rootFineDensity));
    documentJsonSetMember(o, "rootSurfaceExposure", jnum(p.rootSurfaceExposure));
    documentJsonSetMember(o, "rootButtressFlare", jnum(p.rootButtressFlare));
    documentJsonSetMember(o, "rootButtressHeight", jnum(p.rootButtressHeight));
    documentJsonSetMember(o, "rootRadiusScale", jnum(p.rootRadiusScale));
    documentJsonSetMember(o, "rootTwist", jnum(p.rootTwist));
    documentJsonSetMember(o, "rootDownwardBias", jnum(p.rootDownwardBias));
    documentJsonSetMember(o, "flowersEnabled", jbool(p.flowersEnabled));
    documentJsonSetMember(o, "fruitsEnabled", jbool(p.fruitsEnabled));
    documentJsonSetMember(o, "flowerType", jnum(static_cast<int>(p.flowerType)));
    documentJsonSetMember(o, "fruitType", jnum(static_cast<int>(p.fruitType)));
    documentJsonSetMember(o, "flowerColor", documentJsonVec3(p.flowerColor));
    documentJsonSetMember(o, "fruitColor", documentJsonVec3(p.fruitColor));
    documentJsonSetMember(o, "flowerSize", jnum(p.flowerSize));
    documentJsonSetMember(o, "fruitSize", jnum(p.fruitSize));
    documentJsonSetMember(o, "flowerDensity", jnum(p.flowerDensity));
    documentJsonSetMember(o, "fruitDensity", jnum(p.fruitDensity));
    documentJsonSetMember(o, "maxFeatures", jnum(p.maxFeatures));
    documentJsonSetMember(o, "featureClusterRadius", jnum(p.featureClusterRadius));
    documentJsonSetMember(o, "featureHeightFraction", jnum(p.featureHeightFraction));
    documentJsonSetMember(o, "flowerSeason", jnum(static_cast<int>(p.flowerSeason)));
    documentJsonSetMember(o, "fruitSeason", jnum(static_cast<int>(p.fruitSeason)));
    documentJsonSetMember(o, "fruitPersists", jbool(p.fruitPersists));
    documentJsonSetMember(o, "featureMatureStage", jnum(p.featureMatureStage));
    documentJsonSetMember(o, "variationIntensity", jnum(p.variationIntensity));
    documentJsonSetMember(o, "materials", materialsToJson(p.materials));
    return o;
}

bool parametersFromJson(const geojson::Value* node, tree::TreeParameters& p,
                        int sourceVersion, const std::string& ctx,
                        std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    p.materials = BotanicalMaterialBinding{};
    int species = 0, ageStage = 0, generationLod = 0, crownShape = 0,
        crownDistribution = 0, taperFunction = 0;
    if (!requireInt(*node, "species", species, ctx, error) ||
        !requireInt(*node, "ageStage", ageStage, ctx, error) ||
        !requireInt(*node, "generationLod", generationLod, ctx, error) ||
        !requireInt(*node, "crownShape", crownShape, ctx, error) ||
        !requireInt(*node, "crownDistribution", crownDistribution, ctx, error) ||
        !distributionFromJson(documentJsonMember(*node, "distributionParams"),
                             p.distributionParams, ctx + ".distributionParams", error) ||
        !requireFloat(*node, "crownCenterY", p.crownCenterY, ctx, error) ||
        !requireFloat(*node, "crownRadiusXZ", p.crownRadiusXZ, ctx, error) ||
        !requireFloat(*node, "crownRadiusY", p.crownRadiusY, ctx, error) ||
        !requireFloat(*node, "crownFlattenZ", p.crownFlattenZ, ctx, error) ||
        !requireFloat(*node, "crownShellThickness", p.crownShellThickness, ctx, error) ||
        !requireFloat(*node, "crownEnvelopeVariation", p.crownEnvelopeVariation, ctx, error) ||
        !requireFloat(*node, "crownDensityDistribution", p.crownDensityDistribution, ctx, error) ||
        !requireInt(*node, "attractorCount", p.attractorCount, ctx, error) ||
        !requireInt(*node, "seed", p.seed, ctx, error) ||
        !requireFloat(*node, "influenceRadius", p.influenceRadius, ctx, error) ||
        !requireFloat(*node, "killRadius", p.killRadius, ctx, error) ||
        !requireFloat(*node, "segmentLength", p.segmentLength, ctx, error) ||
        !requireFloat(*node, "upwardBias", p.upwardBias, ctx, error) ||
        !requireInt(*node, "maxIterations", p.maxIterations, ctx, error) ||
        !requireInt(*node, "maxNodes", p.maxNodes, ctx, error) ||
        !growthFromJson(documentJsonMember(*node, "growth"), p.growth,
                        ctx + ".growth", error) ||
        !environmentFromJson(documentJsonMember(*node, "environment"),
                             p.environment, ctx + ".environment", error) ||
        !branchingFromJson(documentJsonMember(*node, "branching"), p.branching,
                           ctx + ".branching", error) ||
        !requireFloat(*node, "trunkInitialHeight", p.trunkInitialHeight, ctx, error) ||
        !requireFloat(*node, "trunkCurvature", p.trunkCurvature, ctx, error) ||
        !requireFloat(*node, "trunkAsymmetry", p.trunkAsymmetry, ctx, error) ||
        !requireFloat(*node, "trunkBranchingHeight", p.trunkBranchingHeight, ctx, error) ||
        !requireFloat(*node, "trunkIrregularity", p.trunkIrregularity, ctx, error) ||
        !requireInt(*node, "taperFunction", taperFunction, ctx, error) ||
        !requireFloat(*node, "rootRadius", p.rootRadius, ctx, error) ||
        !requireFloat(*node, "taper", p.taper, ctx, error) ||
        !requireFloat(*node, "taperRate", p.taperRate, ctx, error) ||
        !requireFloat(*node, "pipeExponent", p.pipeExponent, ctx, error) ||
        !requireFloat(*node, "minRadius", p.minRadius, ctx, error) ||
        !requireFloat(*node, "radiusVariation", p.radiusVariation, ctx, error) ||
        !requireFloat(*node, "individualVariation", p.individualVariation, ctx, error) ||
        !requireFloat(*node, "crownVariation", p.crownVariation, ctx, error) ||
        !requireFloat(*node, "branchVariation", p.branchVariation, ctx, error) ||
        !requireFloat(*node, "foliageVariation", p.foliageVariation, ctx, error) ||
        !requireFloat(*node, "meshMinSize", p.meshMinSize, ctx, error) ||
        !requireBool(*node, "emitLight", p.emitLight, ctx, error) ||
        !requireVec3(*node, "lightColor", p.lightColor, ctx, error) ||
        !requireFloat(*node, "lightIntensity", p.lightIntensity, ctx, error) ||
        !requireFloat(*node, "lightRange", p.lightRange, ctx, error) ||
        !requireFloat(*node, "lightGlow", p.lightGlow, ctx, error))
        return false;
    int season = static_cast<int>(p.season);
    int barkType = static_cast<int>(p.barkType);
    int rootArchitecture = static_cast<int>(p.rootArchitecture);
    int rootMode = static_cast<int>(p.rootMode);
    int flowerType = static_cast<int>(p.flowerType);
    int fruitType = static_cast<int>(p.fruitType);
    int flowerSeason = static_cast<int>(p.flowerSeason);
    int fruitSeason = static_cast<int>(p.fruitSeason);
    if (!optionalInt(*node, "season", season, ctx, error) ||
        !optionalFloat(*node, "trunkBaseFlare", p.trunkBaseFlare, ctx, error) ||
        !optionalFloat(*node, "trunkFlareHeight", p.trunkFlareHeight, ctx, error) ||
        !optionalFloat(*node, "trunkTwist", p.trunkTwist, ctx, error) ||
        !optionalFloat(*node, "trunkCrossSectionIrregularity",
                       p.trunkCrossSectionIrregularity, ctx, error) ||
        !optionalInt(*node, "trunkButtressCount", p.trunkButtressCount, ctx, error) ||
        !optionalFloat(*node, "trunkHollowFraction", p.trunkHollowFraction, ctx, error) ||
        !optionalFloat(*node, "trunkCavityFraction", p.trunkCavityFraction, ctx, error) ||
        !optionalFloat(*node, "trunkKnotTendency", p.trunkKnotTendency, ctx, error) ||
        !optionalFloat(*node, "deadBranchFraction", p.deadBranchFraction, ctx, error) ||
        !optionalFloat(*node, "brokenBranchFraction", p.brokenBranchFraction, ctx, error) ||
        !optionalInt(*node, "trunkClusteredStems", p.trunkClusteredStems, ctx, error) ||
        !optionalInt(*node, "barkType", barkType, ctx, error) ||
        !optionalFloat(*node, "barkRoughness", p.barkRoughness, ctx, error) ||
        !optionalFloat(*node, "barkFissureDepth", p.barkFissureDepth, ctx, error) ||
        !optionalFloat(*node, "barkFissureFrequency", p.barkFissureFrequency, ctx, error) ||
        !optionalFloat(*node, "barkCorkThickness", p.barkCorkThickness, ctx, error) ||
        !optionalFloat(*node, "barkPeeling", p.barkPeeling, ctx, error) ||
        !optionalFloat(*node, "barkPlateScale", p.barkPlateScale, ctx, error) ||
        !optionalVec3(*node, "barkPrimaryColor", p.barkPrimaryColor, ctx, error) ||
        !optionalVec3(*node, "barkSecondaryColor", p.barkSecondaryColor, ctx, error) ||
        !optionalInt(*node, "barkMaterialBase", p.barkMaterialBase, ctx, error) ||
        !optionalBool(*node, "rootsEnabled", p.rootsEnabled, ctx, error) ||
        !optionalInt(*node, "rootArchitecture", rootArchitecture, ctx, error) ||
        !optionalInt(*node, "rootMode", rootMode, ctx, error) ||
        !optionalFloat(*node, "rootDepth", p.rootDepth, ctx, error) ||
        !optionalFloat(*node, "rootSpread", p.rootSpread, ctx, error) ||
        !optionalFloat(*node, "rootDensity", p.rootDensity, ctx, error) ||
        !optionalInt(*node, "rootPrimaryCount", p.rootPrimaryCount, ctx, error) ||
        !optionalFloat(*node, "rootSecondaryDensity", p.rootSecondaryDensity, ctx, error) ||
        !optionalFloat(*node, "rootFineDensity", p.rootFineDensity, ctx, error) ||
        !optionalFloat(*node, "rootSurfaceExposure", p.rootSurfaceExposure, ctx, error) ||
        !optionalFloat(*node, "rootButtressFlare", p.rootButtressFlare, ctx, error) ||
        !optionalFloat(*node, "rootButtressHeight", p.rootButtressHeight, ctx, error) ||
        !optionalFloat(*node, "rootRadiusScale", p.rootRadiusScale, ctx, error) ||
        !optionalFloat(*node, "rootTwist", p.rootTwist, ctx, error) ||
        !optionalFloat(*node, "rootDownwardBias", p.rootDownwardBias, ctx, error) ||
        !optionalBool(*node, "flowersEnabled", p.flowersEnabled, ctx, error) ||
        !optionalBool(*node, "fruitsEnabled", p.fruitsEnabled, ctx, error) ||
        !optionalInt(*node, "flowerType", flowerType, ctx, error) ||
        !optionalInt(*node, "fruitType", fruitType, ctx, error) ||
        !optionalVec3(*node, "flowerColor", p.flowerColor, ctx, error) ||
        !optionalVec3(*node, "fruitColor", p.fruitColor, ctx, error) ||
        !optionalFloat(*node, "flowerSize", p.flowerSize, ctx, error) ||
        !optionalFloat(*node, "fruitSize", p.fruitSize, ctx, error) ||
        !optionalFloat(*node, "flowerDensity", p.flowerDensity, ctx, error) ||
        !optionalFloat(*node, "fruitDensity", p.fruitDensity, ctx, error) ||
        !optionalInt(*node, "maxFeatures", p.maxFeatures, ctx, error) ||
        !optionalFloat(*node, "featureClusterRadius", p.featureClusterRadius, ctx, error) ||
        !optionalFloat(*node, "featureHeightFraction", p.featureHeightFraction, ctx, error) ||
        !optionalInt(*node, "flowerSeason", flowerSeason, ctx, error) ||
        !optionalInt(*node, "fruitSeason", fruitSeason, ctx, error) ||
        !optionalBool(*node, "fruitPersists", p.fruitPersists, ctx, error) ||
        !optionalInt(*node, "featureMatureStage", p.featureMatureStage, ctx, error) ||
        !optionalFloat(*node, "variationIntensity", p.variationIntensity, ctx, error))
        return false;
    p.season = static_cast<tree::TreeSeason>(season);
    p.barkType = static_cast<tree::BarkType>(barkType);
    p.rootArchitecture = static_cast<tree::RootArchitecture>(rootArchitecture);
    p.rootMode = static_cast<tree::RootMode>(rootMode);
    p.flowerType = static_cast<tree::BotanicalFeatureType>(flowerType);
    p.fruitType = static_cast<tree::BotanicalFeatureType>(fruitType);
    p.flowerSeason = static_cast<tree::TreeSeason>(flowerSeason);
    p.fruitSeason = static_cast<tree::TreeSeason>(fruitSeason);
    const geojson::Value* asym = documentJsonMember(*node, "crownAsymmetry");
    if (asym && asym->isArray() && asym->array.size() == 2 &&
        documentJsonIsFiniteNumber(asym->array[0]) &&
        documentJsonIsFiniteNumber(asym->array[1])) {
        p.crownAsymmetry = glm::vec2(static_cast<float>(asym->array[0].number),
                                     static_cast<float>(asym->array[1].number));
    } else {
        if (error) *error = ctx + ".crownAsymmetry must be a vec2";
        return false;
    }
    const geojson::Value* scale = documentJsonMember(*node, "branchOrderRadiusScale");
    if (!scale || !scale->isArray() || scale->array.size() != 8) {
        if (error) *error = ctx + ".branchOrderRadiusScale must have 8 values";
        return false;
    }
    for (size_t i = 0; i < scale->array.size(); ++i) {
        if (!documentJsonIsFiniteNumber(scale->array[i])) {
            if (error) *error = ctx + ".branchOrderRadiusScale must be finite";
            return false;
        }
        p.branchOrderRadiusScale[i] = static_cast<float>(scale->array[i].number);
    }
    p.species = static_cast<tree::TreeSpeciesId>(species);
    p.ageStage = static_cast<tree::TreeAgeStage>(ageStage);
    p.generationLod = static_cast<tree::TreeGenerationLod>(generationLod);
    p.crownShape = static_cast<tree::CrownShape>(crownShape);
    p.crownDistribution = static_cast<tree::AttractorDistribution>(crownDistribution);
    p.taperFunction = static_cast<tree::TaperFunction>(taperFunction);
    if (sourceVersion == TreeDocument::kFormatVersion) {
        if (!materialsFromJson(documentJsonMember(*node, "materials"),
                               ctx + ".materials", p.materials, error)) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool TreeDocument::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (formatVersion != kFormatVersion) return fail("tree version unsupported");
    if (name.empty()) return fail("metadata.name is empty");
    if (treeType.empty()) return fail("treeType is empty");
    if (layerName.empty()) return fail("layerName is empty");
    if (family.empty()) return fail("family is empty");
    if (!std::isfinite(worldHeight) || worldHeight <= 0.0f)
        return fail("worldHeight must be positive");
    if (trunkMaterial < 0 ||
        static_cast<uint32_t>(trunkMaterial) >= kProceduralTextureBaseCount)
        return fail("trunkMaterial base index out of range");
    for (int base : placementMaterials) {
        if (base == -1) continue; // optional family-slot sentinel
        if (base < 0 || static_cast<uint32_t>(base) >= kProceduralTextureBaseCount)
            return fail("placementMaterials base index out of range");
    }
    if (!validateMaterialBindingWithPath(parameters.materials,
                                         "tree.parameters.materials", error)) {
        return false;
    }
    if (foliagePath.empty()) return fail("foliage reference is empty");
    if (!hasFoliage) return fail("referenced foliage document is not loaded");
    for (const tree::TreeNode& node : nodes) {
        if (!std::isfinite(node.position.x) || !std::isfinite(node.position.y) ||
            !std::isfinite(node.position.z) || !std::isfinite(node.radius) ||
            node.radius < 0.0f)
            return fail("skeleton contains an invalid node");
    }
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].parent >= static_cast<int>(i))
            return fail("skeleton parent index is not acyclic");
    }
    if (nodes.size() < 2) return fail("skeleton must have at least two nodes");
    for (const tree::FoliageCluster& cluster : clusters) {
        if (!std::isfinite(cluster.center.x) || !std::isfinite(cluster.center.y) ||
            !std::isfinite(cluster.center.z) || !std::isfinite(cluster.halfX) ||
            !std::isfinite(cluster.halfY) || !std::isfinite(cluster.halfZ) ||
            cluster.halfX <= 0.0f || cluster.halfY <= 0.0f ||
            cluster.halfZ <= 0.0f || !std::isfinite(cluster.tint) ||
            !std::isfinite(cluster.ageTint) || !std::isfinite(cluster.sunTint) ||
            !std::isfinite(cluster.color.x) || !std::isfinite(cluster.color.y) ||
            !std::isfinite(cluster.color.z))
            return fail("skeleton contains an invalid foliage cluster");
        if (cluster.season < -1 ||
            cluster.season >= static_cast<int>(tree::TreeSeason::Count))
            return fail("foliage cluster season out of range");
        if (cluster.leafShape < -1 ||
            cluster.leafShape >= static_cast<int>(tree::FoliageShape::Count))
            return fail("foliage cluster leafShape out of range");
    }
    for (size_t i = 0; i < roots.size(); ++i) {
        const tree::RootNode& r = roots[i];
        if (!std::isfinite(r.position.x) || !std::isfinite(r.position.y) ||
            !std::isfinite(r.position.z) || !std::isfinite(r.radius) ||
            r.radius <= 0.0f)
            return fail("root skeleton contains an invalid node");
        if (i == 0 && r.parent != -1)
            return fail("root skeleton attachment node must be a root");
        if (r.parent >= static_cast<int>(i) ||
            (i > 0 && r.parent < 0))
            return fail("root skeleton parent index is not acyclic");
    }
    for (const tree::BotanicalFeature& f : features) {
        if (!std::isfinite(f.center.x) || !std::isfinite(f.center.y) ||
            !std::isfinite(f.center.z) || !std::isfinite(f.axisX.x) ||
            !std::isfinite(f.axisY.y) || !std::isfinite(f.axisZ.z) ||
            !std::isfinite(f.halfX) || !std::isfinite(f.halfY) ||
            !std::isfinite(f.halfZ) || f.halfX <= 0.0f || f.halfY <= 0.0f ||
            f.halfZ <= 0.0f || !std::isfinite(f.color.x) ||
            !std::isfinite(f.color.y) || !std::isfinite(f.color.z))
            return fail("botanical feature is invalid");
        if (static_cast<int>(f.type) < 0 ||
            static_cast<int>(f.type) >=
                static_cast<int>(tree::BotanicalFeatureType::Count))
            return fail("botanical feature type out of range");
        if (static_cast<int>(f.season) < 0 ||
            static_cast<int>(f.season) >= static_cast<int>(tree::TreeSeason::Count))
            return fail("botanical feature season out of range");
    }
    for (const tree::TreeCavity& c : cavities) {
        if (!std::isfinite(c.center.x) || !std::isfinite(c.center.y) ||
            !std::isfinite(c.center.z) || !std::isfinite(c.radii.x) ||
            !std::isfinite(c.radii.y) || !std::isfinite(c.radii.z) ||
            c.radii.x <= 0.0f || c.radii.y <= 0.0f || c.radii.z <= 0.0f)
            return fail("cavity record is invalid");
        if (!nodes.empty() &&
            (c.trunkNode < 0 ||
             c.trunkNode >= static_cast<int>(nodes.size())))
            return fail("cavity trunk node index out of range");
    }
    for (const tree::TreeSegment& d : detailSegments) {
        if (!std::isfinite(d.start.x) || !std::isfinite(d.start.y) ||
            !std::isfinite(d.start.z) || !std::isfinite(d.end.x) ||
            !std::isfinite(d.end.y) || !std::isfinite(d.end.z) ||
            !std::isfinite(d.r1) || !std::isfinite(d.r2) ||
            d.r1 <= 0.0f || d.r2 <= 0.0f)
            return fail("trunk detail segment is invalid");
        if (static_cast<int>(d.kind) < 0 ||
            static_cast<int>(d.kind) >=
                static_cast<int>(tree::TreeSegmentKind::ExposedRoot) + 1)
            return fail("detail segment kind out of range");
    }
    return true;
}

std::string TreeDocument::serialize() const {
    geojson::Value root = jobject();
    documentJsonSetMember(root, "format", jstr(kFormatIdentifier));
    documentJsonSetMember(root, "version", jnum(kFormatVersion));
    geojson::Value meta = jobject();
    documentJsonSetMember(meta, "name", jstr(name));
    if (!description.empty()) documentJsonSetMember(meta, "description", jstr(description));
    documentJsonSetMember(meta, "engineVersion", jstr(engineVersion));
    documentJsonSetMember(root, "metadata", meta);
    documentJsonSetMember(root, "treeType", jstr(treeType));
    documentJsonSetMember(root, "layerName", jstr(layerName));
    documentJsonSetMember(root, "family", jstr(family));
    documentJsonSetMember(root, "worldHeight", jnum(worldHeight));
    documentJsonSetMember(root, "trunkMaterial", jnum(trunkMaterial));
    geojson::Value bases = jarray();
    for (int base : placementMaterials) append(bases, jnum(base));
    documentJsonSetMember(root, "placementMaterials", bases);
    geojson::Value impostor = jobject();
    documentJsonSetMember(impostor, "seed", jnum(impostorSeed));
    documentJsonSetMember(impostor, "handoffDistance", jnum(impostorHandoffDistance));
    documentJsonSetMember(impostor, "fallbackTint", documentJsonVec3(impostorFallbackTint));
    documentJsonSetMember(root, "impostor", impostor);
    documentJsonSetMember(root, "foliage", jstr(foliagePath));
    if (!modelPath.empty()) documentJsonSetMember(root, "model", jstr(modelPath));
    tree::TreeParameters params = parameters;
    params.foliage = hasFoliage ? foliage.parameters : params.foliage;
    documentJsonSetMember(root, "parameters", parametersToJson(params));

    geojson::Value botanical = jobject();
    documentJsonSetMember(botanical, "species", jnum(static_cast<int>(params.species)));
    documentJsonSetMember(botanical, "speciesName",
                          jstr(tree::treeSpeciesName(params.species)));
    documentJsonSetMember(botanical, "latinName",
                          jstr(tree::treeSpeciesLatinName(params.species)));
    documentJsonSetMember(botanical, "ageStage", jnum(static_cast<int>(params.ageStage)));
    documentJsonSetMember(botanical, "ageStageName",
                          jstr(tree::treeAgeStageName(params.ageStage)));
    documentJsonSetMember(botanical, "season", jnum(static_cast<int>(params.season)));
    documentJsonSetMember(botanical, "seasonName",
                          jstr(tree::treeSeasonName(params.season)));
    documentJsonSetMember(botanical, "seed", jnum(params.seed));
    documentJsonSetMember(botanical, "variationIntensity",
                          jnum(params.variationIntensity));
    documentJsonSetMember(botanical, "barkType", jnum(static_cast<int>(params.barkType)));
    documentJsonSetMember(botanical, "barkTypeName",
                          jstr(tree::barkTypeName(params.barkType)));
    documentJsonSetMember(botanical, "rootArchitecture",
                          jnum(static_cast<int>(params.rootArchitecture)));
    documentJsonSetMember(botanical, "rootArchitectureName",
                          jstr(tree::rootArchitectureName(params.rootArchitecture)));
    documentJsonSetMember(botanical, "rootMode", jnum(static_cast<int>(params.rootMode)));
    documentJsonSetMember(botanical, "rootModeName",
                          jstr(tree::rootModeName(params.rootMode)));
    documentJsonSetMember(botanical, "roots", jnum(static_cast<double>(roots.size())));
    documentJsonSetMember(botanical, "features",
                          jnum(static_cast<double>(features.size())));
    documentJsonSetMember(botanical, "cavities",
                          jnum(static_cast<double>(cavities.size())));
    documentJsonSetMember(botanical, "detailSegments",
                          jnum(static_cast<double>(detailSegments.size())));
    documentJsonSetMember(root, "botanical", botanical);

    geojson::Value skeleton = jobject();
    geojson::Value nodeArray = jarray();
    for (const tree::TreeNode& node : nodes) {
        geojson::Value entry = jarray();
        append(entry, jnum(node.position.x));
        append(entry, jnum(node.position.y));
        append(entry, jnum(node.position.z));
        append(entry, jnum(node.radius));
        append(entry, jnum(node.parent));
        append(entry, jnum(node.depth));
        append(entry, jnum(node.branchOrder));
        append(entry, jnum(node.dead ? 1 : 0));
        append(entry, jnum(node.broken ? 1 : 0));
        append(nodeArray, std::move(entry));
    }
    documentJsonSetMember(skeleton, "nodes", nodeArray);
    geojson::Value clusterArray = jarray();
    for (const tree::FoliageCluster& c : clusters) {
        geojson::Value entry = jobject();
        documentJsonSetMember(entry, "center", documentJsonVec3(c.center));
        documentJsonSetMember(entry, "axisX", documentJsonVec3(c.axisX));
        documentJsonSetMember(entry, "axisY", documentJsonVec3(c.axisY));
        documentJsonSetMember(entry, "axisZ", documentJsonVec3(c.axisZ));
        geojson::Value half = jarray();
        append(half, jnum(c.halfX));
        append(half, jnum(c.halfY));
        append(half, jnum(c.halfZ));
        documentJsonSetMember(entry, "half", half);
        documentJsonSetMember(entry, "tint", jnum(c.tint));
        documentJsonSetMember(entry, "ageTint", jnum(c.ageTint));
        documentJsonSetMember(entry, "sunTint", jnum(c.sunTint));
        documentJsonSetMember(entry, "season", jnum(c.season));
        documentJsonSetMember(entry, "leafShape", jnum(c.leafShape));
        documentJsonSetMember(entry, "color", documentJsonVec3(c.color));
        append(clusterArray, std::move(entry));
    }
    documentJsonSetMember(skeleton, "clusters", clusterArray);
    geojson::Value rootArray = jarray();
    for (const tree::RootNode& r : roots) {
        geojson::Value entry = jobject();
        documentJsonSetMember(entry, "position", documentJsonVec3(r.position));
        documentJsonSetMember(entry, "radius", jnum(r.radius));
        documentJsonSetMember(entry, "parent", jnum(r.parent));
        documentJsonSetMember(entry, "depth", jnum(r.depth));
        documentJsonSetMember(entry, "branchOrder", jnum(r.branchOrder));
        documentJsonSetMember(entry, "exposed", jbool(r.exposed));
        append(rootArray, std::move(entry));
    }
    documentJsonSetMember(skeleton, "roots", rootArray);
    geojson::Value featureArray = jarray();
    for (const tree::BotanicalFeature& f : features) {
        geojson::Value entry = jobject();
        documentJsonSetMember(entry, "type", jnum(static_cast<int>(f.type)));
        documentJsonSetMember(entry, "center", documentJsonVec3(f.center));
        documentJsonSetMember(entry, "axisX", documentJsonVec3(f.axisX));
        documentJsonSetMember(entry, "axisY", documentJsonVec3(f.axisY));
        documentJsonSetMember(entry, "axisZ", documentJsonVec3(f.axisZ));
        geojson::Value half = jarray();
        append(half, jnum(f.halfX));
        append(half, jnum(f.halfY));
        append(half, jnum(f.halfZ));
        documentJsonSetMember(entry, "half", half);
        documentJsonSetMember(entry, "color", documentJsonVec3(f.color));
        documentJsonSetMember(entry, "season", jnum(static_cast<int>(f.season)));
        documentJsonSetMember(entry, "mature", jbool(f.mature));
        documentJsonSetMember(entry, "isFlower", jbool(f.isFlower));
        append(featureArray, std::move(entry));
    }
    documentJsonSetMember(skeleton, "features", featureArray);
    geojson::Value cavityArray = jarray();
    for (const tree::TreeCavity& c : cavities) {
        geojson::Value entry = jobject();
        documentJsonSetMember(entry, "center", documentJsonVec3(c.center));
        documentJsonSetMember(entry, "radii", documentJsonVec3(c.radii));
        documentJsonSetMember(entry, "hollow", jbool(c.hollow));
        documentJsonSetMember(entry, "trunkNode", jnum(c.trunkNode));
        append(cavityArray, std::move(entry));
    }
    documentJsonSetMember(skeleton, "cavities", cavityArray);
    geojson::Value detailArray = jarray();
    for (const tree::TreeSegment& d : detailSegments) {
        geojson::Value entry = jobject();
        documentJsonSetMember(entry, "start", documentJsonVec3(d.start));
        documentJsonSetMember(entry, "end", documentJsonVec3(d.end));
        documentJsonSetMember(entry, "r1", jnum(d.r1));
        documentJsonSetMember(entry, "r2", jnum(d.r2));
        documentJsonSetMember(entry, "depth", jnum(d.depth));
        documentJsonSetMember(entry, "branchOrder", jnum(d.branchOrder));
        documentJsonSetMember(entry, "kind", jnum(static_cast<int>(d.kind)));
        documentJsonSetMember(entry, "dead", jbool(d.dead));
        documentJsonSetMember(entry, "exposed", jbool(d.exposed));
        append(detailArray, std::move(entry));
    }
    documentJsonSetMember(skeleton, "detailSegments", detailArray);
    documentJsonSetMember(root, "skeleton", skeleton);
    return documentJsonString(root);
}

bool TreeDocument::deserialize(const std::string& json, std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "tree root must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized tree format";
        return false;
    }
    int effectiveVersion = kLegacyImplicitFormatVersion;
    if (const geojson::Value* v = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*v) ||
            std::floor(v->number) != v->number || v->number < 1.0) {
            if (error) *error = "tree version is invalid";
            return false;
        }
        if (v->number > static_cast<double>(kFormatVersion)) {
            std::string versionText;
            if (v->number <= static_cast<double>(std::numeric_limits<int>::max())) {
                versionText = std::to_string(static_cast<int>(v->number));
            } else {
                std::ostringstream text;
                text << v->number;
                versionText = text.str();
            }
            if (error) *error = "tree version " + versionText +
                                " is newer than supported (max " +
                                std::to_string(kFormatVersion) + ")";
            return false;
        }
        effectiveVersion = static_cast<int>(v->number);
    }
    TreeDocument loaded;
    if (const geojson::Value* meta = documentJsonMember(root, "metadata");
        meta && meta->isObject()) {
        documentJsonReadString(*meta, "name", loaded.name);
        documentJsonReadString(*meta, "description", loaded.description);
        documentJsonReadString(*meta, "engineVersion", loaded.engineVersion);
    }
    const std::string ctx = "tree";
    if (!documentJsonReadString(root, "treeType", loaded.treeType) ||
        !documentJsonReadString(root, "layerName", loaded.layerName) ||
        !documentJsonReadString(root, "family", loaded.family) ||
        !requireFloat(root, "worldHeight", loaded.worldHeight, ctx, error) ||
        !requireInt(root, "trunkMaterial", loaded.trunkMaterial, ctx, error))
        return false;
    if (const geojson::Value* bases = documentJsonMember(root, "placementMaterials")) {
        if (!bases->isArray()) {
            if (error) *error = "tree.placementMaterials must be an array";
            return false;
        }
        for (const geojson::Value& item : bases->array) {
            if (!documentJsonIsFiniteNumber(item) || std::floor(item.number) != item.number) {
                if (error) *error = "tree.placementMaterials entries must be integers";
                return false;
            }
            loaded.placementMaterials.push_back(static_cast<int>(item.number));
        }
    }
    if (const geojson::Value* imp = documentJsonMember(root, "impostor");
        imp && imp->isObject()) {
        double number = 0.0;
        if (documentJsonReadNumber(*imp, "seed", number) && number >= 0.0)
            loaded.impostorSeed = static_cast<uint32_t>(number);
        if (documentJsonReadNumber(*imp, "handoffDistance", number) && number >= 0.0)
            loaded.impostorHandoffDistance = static_cast<float>(number);
        documentJsonReadVec3(documentJsonMember(*imp, "fallbackTint"),
                             loaded.impostorFallbackTint);
    }
    if (!documentJsonReadString(root, "foliage", loaded.foliagePath) ||
        loaded.foliagePath.empty()) {
        if (error) *error = "tree.foliage reference is required";
        return false;
    }
    if (const geojson::Value* model = documentJsonMember(root, "model");
        model && model->type == geojson::Value::Type::String)
        loaded.modelPath = model->string;
    if (!parametersFromJson(documentJsonMember(root, "parameters"),
                            loaded.parameters, effectiveVersion,
                            "tree.parameters", error))
        return false;
    const geojson::Value* skeleton = documentJsonMember(root, "skeleton");
    if (!skeleton || !skeleton->isObject()) {
        if (error) *error = "tree: missing skeleton object";
        return false;
    }
    const geojson::Value* nodeArray = documentJsonMember(*skeleton, "nodes");
    if (!nodeArray || !nodeArray->isArray()) {
        if (error) *error = "tree.skeleton.nodes must be an array";
        return false;
    }
    for (size_t i = 0; i < nodeArray->array.size(); ++i) {
        const geojson::Value& entry = nodeArray->array[i];
        if (!entry.isArray() ||
            (entry.array.size() != 7 && entry.array.size() != 9)) {
            if (error) *error = "tree.skeleton.nodes[" + std::to_string(i) +
                                "] must have 7 or 9 values";
            return false;
        }
        for (const geojson::Value& value : entry.array) {
            if (!documentJsonIsFiniteNumber(value)) {
                if (error) *error = "tree.skeleton node values must be finite";
                return false;
            }
        }
        tree::TreeNode node;
        node.position = glm::vec3(static_cast<float>(entry.array[0].number),
                                  static_cast<float>(entry.array[1].number),
                                  static_cast<float>(entry.array[2].number));
        node.radius = static_cast<float>(entry.array[3].number);
        node.parent = static_cast<int>(entry.array[4].number);
        node.depth = static_cast<int>(entry.array[5].number);
        node.branchOrder = static_cast<int>(entry.array[6].number);
        if (entry.array.size() == 9) {
            node.dead = entry.array[7].number != 0.0;
            node.broken = entry.array[8].number != 0.0;
        }
        loaded.nodes.push_back(node);
    }
    if (const geojson::Value* clusterArray = documentJsonMember(*skeleton, "clusters")) {
        if (!clusterArray->isArray()) {
            if (error) *error = "tree.skeleton.clusters must be an array";
            return false;
        }
        for (size_t i = 0; i < clusterArray->array.size(); ++i) {
            const geojson::Value& entry = clusterArray->array[i];
            const std::string cctx = "tree.skeleton.clusters[" + std::to_string(i) + "]";
            if (!entry.isObject()) {
                if (error) *error = cctx + " must be an object";
                return false;
            }
            tree::FoliageCluster c;
            if (!requireVec3(entry, "center", c.center, cctx, error) ||
                !requireVec3(entry, "axisX", c.axisX, cctx, error) ||
                !requireVec3(entry, "axisY", c.axisY, cctx, error) ||
                !requireVec3(entry, "axisZ", c.axisZ, cctx, error) ||
                !requireFloat(entry, "tint", c.tint, cctx, error))
                return false;
            const geojson::Value* half = documentJsonMember(entry, "half");
            if (!half || !half->isArray() || half->array.size() != 3 ||
                !documentJsonIsFiniteNumber(half->array[0]) ||
                !documentJsonIsFiniteNumber(half->array[1]) ||
                !documentJsonIsFiniteNumber(half->array[2])) {
                if (error) *error = cctx + ".half must be a 3-number array";
                return false;
            }
            c.halfX = static_cast<float>(half->array[0].number);
            c.halfY = static_cast<float>(half->array[1].number);
            c.halfZ = static_cast<float>(half->array[2].number);
            if (!optionalFloat(entry, "ageTint", c.ageTint, cctx, error) ||
                !optionalFloat(entry, "sunTint", c.sunTint, cctx, error) ||
                !optionalInt(entry, "season", c.season, cctx, error) ||
                !optionalInt(entry, "leafShape", c.leafShape, cctx, error) ||
                !optionalVec3(entry, "color", c.color, cctx, error))
                return false;
            loaded.clusters.push_back(c);
        }
    }
    if (const geojson::Value* rootsNode = documentJsonMember(*skeleton, "roots")) {
        if (!rootsNode->isArray()) {
            if (error) *error = "tree.skeleton.roots must be an array";
            return false;
        }
        for (size_t i = 0; i < rootsNode->array.size(); ++i) {
            const geojson::Value& entry = rootsNode->array[i];
            const std::string rctx = "tree.skeleton.roots[" + std::to_string(i) + "]";
            if (!entry.isObject()) {
                if (error) *error = rctx + " must be an object";
                return false;
            }
            tree::RootNode r;
            if (!requireVec3(entry, "position", r.position, rctx, error) ||
                !requireFloat(entry, "radius", r.radius, rctx, error) ||
                !requireInt(entry, "parent", r.parent, rctx, error) ||
                !requireInt(entry, "depth", r.depth, rctx, error) ||
                !requireInt(entry, "branchOrder", r.branchOrder, rctx, error) ||
                !requireBool(entry, "exposed", r.exposed, rctx, error))
                return false;
            loaded.roots.push_back(r);
        }
    }
    if (const geojson::Value* featureNode = documentJsonMember(*skeleton, "features")) {
        if (!featureNode->isArray()) {
            if (error) *error = "tree.skeleton.features must be an array";
            return false;
        }
        for (size_t i = 0; i < featureNode->array.size(); ++i) {
            const geojson::Value& entry = featureNode->array[i];
            const std::string fctx = "tree.skeleton.features[" + std::to_string(i) + "]";
            if (!entry.isObject()) {
                if (error) *error = fctx + " must be an object";
                return false;
            }
            tree::BotanicalFeature f;
            int type = 0, season = 0;
            if (!requireInt(entry, "type", type, fctx, error) ||
                !requireVec3(entry, "center", f.center, fctx, error) ||
                !requireVec3(entry, "axisX", f.axisX, fctx, error) ||
                !requireVec3(entry, "axisY", f.axisY, fctx, error) ||
                !requireVec3(entry, "axisZ", f.axisZ, fctx, error) ||
                !requireVec3(entry, "color", f.color, fctx, error) ||
                !requireInt(entry, "season", season, fctx, error) ||
                !requireBool(entry, "mature", f.mature, fctx, error) ||
                !requireBool(entry, "isFlower", f.isFlower, fctx, error))
                return false;
            const geojson::Value* half = documentJsonMember(entry, "half");
            if (!half || !half->isArray() || half->array.size() != 3 ||
                !documentJsonIsFiniteNumber(half->array[0]) ||
                !documentJsonIsFiniteNumber(half->array[1]) ||
                !documentJsonIsFiniteNumber(half->array[2])) {
                if (error) *error = fctx + ".half must be a 3-number array";
                return false;
            }
            f.type = static_cast<tree::BotanicalFeatureType>(type);
            f.season = static_cast<tree::TreeSeason>(season);
            f.halfX = static_cast<float>(half->array[0].number);
            f.halfY = static_cast<float>(half->array[1].number);
            f.halfZ = static_cast<float>(half->array[2].number);
            loaded.features.push_back(f);
        }
    }
    if (const geojson::Value* cavityNode = documentJsonMember(*skeleton, "cavities")) {
        if (!cavityNode->isArray()) {
            if (error) *error = "tree.skeleton.cavities must be an array";
            return false;
        }
        for (size_t i = 0; i < cavityNode->array.size(); ++i) {
            const geojson::Value& entry = cavityNode->array[i];
            const std::string cctx = "tree.skeleton.cavities[" + std::to_string(i) + "]";
            if (!entry.isObject()) {
                if (error) *error = cctx + " must be an object";
                return false;
            }
            tree::TreeCavity c;
            if (!requireVec3(entry, "center", c.center, cctx, error) ||
                !requireVec3(entry, "radii", c.radii, cctx, error) ||
                !requireBool(entry, "hollow", c.hollow, cctx, error) ||
                !requireInt(entry, "trunkNode", c.trunkNode, cctx, error))
                return false;
            loaded.cavities.push_back(c);
        }
    }
    if (const geojson::Value* detailNode =
            documentJsonMember(*skeleton, "detailSegments")) {
        if (!detailNode->isArray()) {
            if (error) *error = "tree.skeleton.detailSegments must be an array";
            return false;
        }
        for (size_t i = 0; i < detailNode->array.size(); ++i) {
            const geojson::Value& entry = detailNode->array[i];
            const std::string dctx =
                "tree.skeleton.detailSegments[" + std::to_string(i) + "]";
            if (!entry.isObject()) {
                if (error) *error = dctx + " must be an object";
                return false;
            }
            tree::TreeSegment d;
            int kind = 0;
            if (!requireVec3(entry, "start", d.start, dctx, error) ||
                !requireVec3(entry, "end", d.end, dctx, error) ||
                !requireFloat(entry, "r1", d.r1, dctx, error) ||
                !requireFloat(entry, "r2", d.r2, dctx, error) ||
                !requireInt(entry, "depth", d.depth, dctx, error) ||
                !requireInt(entry, "branchOrder", d.branchOrder, dctx, error) ||
                !requireInt(entry, "kind", kind, dctx, error) ||
                !requireBool(entry, "dead", d.dead, dctx, error) ||
                !requireBool(entry, "exposed", d.exposed, dctx, error))
                return false;
            d.kind = static_cast<tree::TreeSegmentKind>(kind);
            loaded.detailSegments.push_back(d);
        }
    }
    loaded.formatVersion = kFormatVersion;
    *this = std::move(loaded);
    return true;
}

bool TreeDocument::saveToFile(const std::string& path, std::string* error) const {
    if (!validate(error)) return false;
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open tree file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.put('\n');
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing tree file: " + path;
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(temp, path, ec);
            if (ec) {
                if (error) *error = "failed to replace tree file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool TreeDocument::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open tree file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    TreeDocument loaded;
    if (!loaded.deserialize(contents.str(), error)) return false;
    namespace fs = std::filesystem;
    auto exists = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_regular_file(p, ec) && !ec;
    };
    fs::path foliageFile(loaded.foliagePath);
    if (!foliageFile.is_absolute() && !exists(foliageFile)) {
        const fs::path treeDir = fs::path(path).parent_path();
        if (!treeDir.empty()) {
            const fs::path relative = treeDir / foliageFile;
            if (exists(relative)) foliageFile = relative;
        }
        if (!exists(foliageFile) && !treeDir.empty()) {
            const fs::path assetRelative = treeDir.parent_path() / foliageFile;
            if (exists(assetRelative)) foliageFile = assetRelative;
        }
    }
    std::error_code canonicalEc;
    fs::path canonicalFoliage = fs::weakly_canonical(foliageFile, canonicalEc);
    if (canonicalEc) {
        canonicalEc.clear();
        canonicalFoliage = fs::absolute(foliageFile, canonicalEc);
        if (canonicalEc) canonicalFoliage = foliageFile;
    }
    loaded.resolvedFoliagePath =
        canonicalFoliage.lexically_normal().generic_string();
#if defined(__linux__) || defined(__APPLE__)
    struct stat foliageStat {};
    if (::stat(foliageFile.c_str(), &foliageStat) == 0 &&
        S_ISREG(foliageStat.st_mode)) {
        loaded.resolvedFoliageSize =
            static_cast<std::uint64_t>(foliageStat.st_size);
#if defined(__APPLE__)
        const std::int64_t seconds = foliageStat.st_mtimespec.tv_sec;
        const std::int64_t nanoseconds = foliageStat.st_mtimespec.tv_nsec;
#else
        const std::int64_t seconds = foliageStat.st_mtim.tv_sec;
        const std::int64_t nanoseconds = foliageStat.st_mtim.tv_nsec;
#endif
        loaded.resolvedFoliageWriteTimeTicks =
            seconds * 1000000000ll + nanoseconds;
        loaded.hasResolvedFoliageMetadata = true;
    }
#else
    std::error_code sizeEc;
    std::error_code timeEc;
    const std::uintmax_t foliageSize = fs::file_size(foliageFile, sizeEc);
    const fs::file_time_type foliageMtime =
        fs::last_write_time(foliageFile, timeEc);
    if (!sizeEc && !timeEc) {
        loaded.resolvedFoliageSize = static_cast<std::uint64_t>(foliageSize);
        loaded.resolvedFoliageWriteTimeTicks =
            static_cast<std::int64_t>(foliageMtime.time_since_epoch().count());
        loaded.hasResolvedFoliageMetadata = true;
    }
#endif
    std::string foliageError;
    if (!loaded.foliage.loadFromFile(foliageFile.generic_string(), &foliageError)) {
        if (error) *error = "tree foliage '" + loaded.foliagePath + "': " + foliageError;
        return false;
    }
    loaded.hasFoliage = true;
    loaded.parameters.foliage = loaded.foliage.parameters;
    loaded.sourcePath = path;
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = "tree validation failed: " + validationError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

void TreeDocument::applyToHandler(tree::TreeHandler& handler) const {
    handler.params = parameters;
    if (hasFoliage) handler.params.foliage = foliage.parameters;
    handler.generator.params = handler.params;
    handler.generator.nodes = nodes;
    handler.generator.foliage = clusters;
    handler.generator.roots = roots;
    handler.generator.features = features;
    handler.generator.cavities = cavities;
    handler.generator.detailSegments = detailSegments;
    handler.generator.field.clear();
    tree::TreeGenerator::Stats stats;
    stats.nodes = static_cast<int>(nodes.size());
    stats.segments = nodes.empty() ? 0 : static_cast<int>(nodes.size()) - 1;
    stats.foliageClusters = static_cast<int>(clusters.size());
    stats.rootNodes = static_cast<int>(roots.size());
    stats.rootSegments = stats.rootNodes > 0 ? stats.rootNodes - 1 : 0;
    stats.features = static_cast<int>(features.size());
    stats.cavities = static_cast<int>(cavities.size());
    stats.trunkDetailSegments = static_cast<int>(detailSegments.size());
    for (const tree::TreeNode& node : nodes) {
        stats.maxDepth = std::max(stats.maxDepth, node.depth);
        stats.maxBranchOrder = std::max(stats.maxBranchOrder, node.branchOrder);
        if (node.dead) ++stats.deadBranches;
        if (node.broken) ++stats.brokenBranches;
    }
    handler.stats = stats;
}

tree::TreeHandler TreeDocument::buildHandler() const {
    tree::TreeHandler handler;
    applyToHandler(handler);
    return handler;
}

ModelDocument TreeDocument::toModel() const {
    ModelDocument model;
    model.name = name;
    model.description = description.empty()
        ? "Authored tree model generated from " + treeType + " (.vktree)."
        : description;
    model.createdUtc = "";
    model.modelType = treeType;
    model.simplifier = 0.05f;
    model.defaultPainterScale = 0.25f;
    model.defaultTile = 1.0f;

    const int barkBase = std::clamp(
        trunkMaterial >= 0 ? trunkMaterial : parameters.barkMaterialBase,
        0, static_cast<int>(kProceduralTextureBaseCount) - 1);
    const int barkDeepBase = std::clamp(parameters.barkMaterialBase,
        0, static_cast<int>(kProceduralTextureBaseCount) - 1);
    const int rootBase = std::clamp(barkDeepBase + 2, 0,
        static_cast<int>(kProceduralTextureBaseCount) - 1);
    const int exposedRootBase = std::clamp(barkDeepBase + 3, 0,
        static_cast<int>(kProceduralTextureBaseCount) - 1);
    const int leafBase = (hasFoliage && foliage.parameters.materialIndex >= 0)
        ? std::min(foliage.parameters.materialIndex,
                   static_cast<int>(kProceduralTextureBaseCount) - 1)
        : 3;
    const int flowerBase = 3;
    const int fruitBase = std::clamp(leafBase + 1, 0,
        static_cast<int>(kProceduralTextureBaseCount) - 1);

    geojson::Value materials = jobject();
    auto addMaterial = [&](const char* materialName, int base, float h, float s,
                           float v) {
        geojson::Value m = jobject();
        documentJsonSetMember(m, "base", jnum(base));
        documentJsonSetMember(m, "procedural", jbool(true));
        documentJsonSetMember(m, "hsv", documentJsonVec3(glm::vec3(h, s, v)));
        documentJsonSetMember(materials, materialName, m);
    };
    addMaterial("bark", barkBase, 0.08f, 0.42f, 0.48f);
    addMaterial("bark_deep", barkDeepBase, 0.06f, 0.48f, 0.34f);
    addMaterial("deadwood", barkDeepBase, 0.05f, 0.35f, 0.28f);
    addMaterial("roots", rootBase, 0.07f, 0.45f, 0.40f);
    addMaterial("exposedRoots", exposedRootBase, 0.07f, 0.45f, 0.46f);
    addMaterial("leaves", leafBase, 0.28f, 0.55f, 0.48f);
    addMaterial("leaves_autumn", leafBase, 0.09f, 0.68f, 0.55f);
    addMaterial("flowers", flowerBase, 0.12f, 0.35f, 0.85f);
    addMaterial("fruits", fruitBase, 0.05f, 0.62f, 0.50f);
    model.materials = materials;

    float maxY = 0.01f;
    float maxXZ = 0.01f;
    glm::vec3 rawMin(1.0e30f), rawMax(-1.0e30f);
    for (const tree::TreeNode& node : nodes) {
        maxY = std::max(maxY, node.position.y);
        maxXZ = std::max(maxXZ, std::max(std::abs(node.position.x),
                                         std::abs(node.position.z)));
        rawMin = glm::min(rawMin, node.position);
        rawMax = glm::max(rawMax, node.position);
    }
    for (const tree::FoliageCluster& c : clusters) {
        maxY = std::max(maxY, c.center.y + c.halfY);
        maxXZ = std::max(maxXZ, std::max(std::abs(c.center.x) + c.halfX,
                                         std::abs(c.center.z) + c.halfZ));
    }
    if (rawMin.x > rawMax.x) { rawMin = glm::vec3(0.0f); rawMax = glm::vec3(0.0f); }
    const float scale = worldHeight / std::max(maxY, 0.05f);
    const float tile = std::clamp(worldHeight * 0.05f, 0.35f, 1.70f);

    auto makeShapeVec = [](double x, double y, double z) {
        geojson::Value arr = jarray();
        append(arr, jnum(x));
        append(arr, jnum(y));
        append(arr, jnum(z));
        return arr;
    };
    auto appendOp = [&](const char* opKind, const char* group, const char* comment,
                        const char* material, geojson::Value shape, bool addTreePart,
                        const char* treePart = nullptr) {
        geojson::Value op = jobject();
        documentJsonSetMember(op, "op", jstr(opKind));
        documentJsonSetMember(op, "group", jstr(group));
        documentJsonSetMember(op, "comment", jstr(comment));
        if (addTreePart && treePart)
            documentJsonSetMember(op, "treePart", jstr(treePart));
        documentJsonSetMember(op, "shape", std::move(shape));
        documentJsonSetMember(op, "material", jstr(material));
        documentJsonSetMember(op, "tile", jnum(tile));
        model.operations.push_back(std::move(op));
    };
    auto pushCapsuleOp = [&](const glm::vec3& a, const glm::vec3& b, float r1,
                             float r2, const char* material, const char* group,
                             const char* comment, const char* treePart) {
        geojson::Value shape = jobject();
        documentJsonSetMember(shape, "type", jstr("taperedCapsule"));
        documentJsonSetMember(shape, "a", makeShapeVec(a.x * scale, a.y * scale,
                                                      a.z * scale));
        documentJsonSetMember(shape, "b", makeShapeVec(b.x * scale, b.y * scale,
                                                      b.z * scale));
        documentJsonSetMember(shape, "r1",
            jnum(std::max(static_cast<double>(r1) * scale, 0.01)));
        documentJsonSetMember(shape, "r2",
            jnum(std::max(static_cast<double>(r2) * scale, 0.01)));
        appendOp("add", group, comment, material, std::move(shape), true, treePart);
        rawMin = glm::min(rawMin, glm::min(a, b) -
            glm::vec3(std::max(r1, r2)));
        rawMax = glm::max(rawMax, glm::max(a, b) +
            glm::vec3(std::max(r1, r2)));
    };

    struct ReducedBranch {
        glm::vec3 a{0.0f};
        glm::vec3 b{0.0f};
        float r1 = 0.0f;
        float r2 = 0.0f;
        int order = 0;
        const char* kind = "branch";
    };
    std::vector<ReducedBranch> primitiveBranches;
    primitiveBranches.reserve(nodes.size() + detailSegments.size() + roots.size());
    int branchCapsules = 0;
    int deadwoodSegments = 0;
    int brokenSegments = 0;
    for (size_t i = 1; i < nodes.size(); ++i) {
        const tree::TreeNode& child = nodes[i];
        if (child.parent < 0 ||
            static_cast<size_t>(child.parent) >= nodes.size()) continue;
        const tree::TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
        const char* material = "bark";
        const char* group = "branches";
        const char* comment = "Branch capsule";
        const char* part = "branch";
        if (child.dead) {
            material = "deadwood"; group = "deadwood";
            comment = "Dead branch capsule"; part = "deadBranch";
            ++deadwoodSegments;
        } else if (child.broken) {
            material = "deadwood"; group = "brokenStubs";
            comment = "Broken limb stub capsule"; part = "brokenStub";
            ++brokenSegments;
        } else if (child.branchOrder == 0) {
            material = "bark"; group = "trunk";
            comment = "Trunk capsule"; part = "trunk";
        }
        pushCapsuleOp(parent.position, child.position, parent.radius,
                      child.radius, material, group, comment, part);
        primitiveBranches.push_back({parent.position, child.position,
                                     parent.radius, child.radius,
                                     child.branchOrder, part});
        ++branchCapsules;
    }
    int trunkDetailSegments = 0;
    for (const tree::TreeSegment& d : detailSegments) {
        const char* material = d.kind == tree::TreeSegmentKind::Buttress
            ? "bark_deep" : "bark_deep";
        const char* group = d.kind == tree::TreeSegmentKind::Knot
            ? "knots" : "trunkButtress";
        const char* comment = d.kind == tree::TreeSegmentKind::Knot
            ? "Knot/burl capsule" : "Buttress/flute capsule";
        const char* part = d.kind == tree::TreeSegmentKind::Knot ? "knot" : "buttress";
        pushCapsuleOp(d.start, d.end, d.r1, d.r2, material, group, comment, part);
        primitiveBranches.push_back({d.start, d.end, d.r1, d.r2, 0, part});
        ++trunkDetailSegments;
    }
    int rootSegments = 0;
    for (size_t i = 1; i < roots.size(); ++i) {
        const tree::RootNode& child = roots[i];
        if (child.parent < 0 ||
            static_cast<size_t>(child.parent) >= roots.size()) continue;
        const tree::RootNode& parent = roots[static_cast<size_t>(child.parent)];
        const char* material = child.exposed ? "exposedRoots" : "roots";
        const char* group = child.exposed ? "exposedRoots" : "roots";
        const char* comment = child.exposed ? "Exposed surface root capsule"
                                            : "Root capsule";
        const char* part = child.exposed ? "exposedRoot" : "root";
        pushCapsuleOp(parent.position, child.position, parent.radius,
                      child.radius, material, group, comment, part);
        primitiveBranches.push_back({parent.position, child.position,
                                     parent.radius, child.radius,
                                     child.branchOrder, part});
        ++rootSegments;
    }

    const char* leafMaterial = (parameters.season == tree::TreeSeason::Autumn)
        ? "leaves_autumn" : "leaves";
    for (const tree::FoliageCluster& c : clusters) {
        const float rx = std::max((std::abs(c.axisX.x) * c.halfX +
                                   std::abs(c.axisY.x) * c.halfY +
                                   std::abs(c.axisZ.x) * c.halfZ) * scale, 0.15f);
        const float ry = std::max((std::abs(c.axisX.y) * c.halfX +
                                   std::abs(c.axisY.y) * c.halfY +
                                   std::abs(c.axisZ.y) * c.halfZ) * scale, 0.15f);
        const float rz = std::max((std::abs(c.axisX.z) * c.halfX +
                                   std::abs(c.axisY.z) * c.halfY +
                                   std::abs(c.axisZ.z) * c.halfZ) * scale, 0.15f);
        geojson::Value shape = jobject();
        documentJsonSetMember(shape, "type", jstr("ellipsoid"));
        documentJsonSetMember(shape, "center", makeShapeVec(c.center.x * scale,
                                                           c.center.y * scale,
                                                           c.center.z * scale));
        documentJsonSetMember(shape, "radii", makeShapeVec(rx, ry, rz));
        appendOp("add", "foliage", "Leaf cluster proxy volume", leafMaterial,
                 std::move(shape), true, "foliage");
        rawMin = glm::min(rawMin, c.center - glm::vec3(c.halfX, c.halfY, c.halfZ));
        rawMax = glm::max(rawMax, c.center + glm::vec3(c.halfX, c.halfY, c.halfZ));
    }

    int flowerFeatures = 0;
    int fruitFeatures = 0;
    for (const tree::BotanicalFeature& f : features) {
        const float rx = std::max(f.halfX * scale, 0.02f);
        const float ry = std::max(f.halfY * scale, 0.02f);
        const float rz = std::max(f.halfZ * scale, 0.02f);
        geojson::Value shape = jobject();
        documentJsonSetMember(shape, "type", jstr("ellipsoid"));
        documentJsonSetMember(shape, "center", makeShapeVec(f.center.x * scale,
                                                           f.center.y * scale,
                                                           f.center.z * scale));
        documentJsonSetMember(shape, "radii", makeShapeVec(rx, ry, rz));
        const bool flower = f.isFlower || tree::botanicalFeatureIsFlower(f.type);
        const char* material = flower ? "flowers" : "fruits";
        const char* group = flower ? "flowers" : "fruits";
        std::string comment = std::string("Botanical feature: ") +
                              tree::botanicalFeatureTypeName(f.type);
        appendOp("add", group, comment.c_str(), material, std::move(shape), true,
                 flower ? "flower" : "fruit");
        if (flower) ++flowerFeatures; else ++fruitFeatures;
        rawMin = glm::min(rawMin, f.center -
            glm::vec3(f.halfX, f.halfY, f.halfZ));
        rawMax = glm::max(rawMax, f.center +
            glm::vec3(f.halfX, f.halfY, f.halfZ));
    }

    for (const tree::TreeCavity& c : cavities) {
        geojson::Value shape = jobject();
        documentJsonSetMember(shape, "type", jstr("ellipsoid"));
        documentJsonSetMember(shape, "center", makeShapeVec(c.center.x * scale,
                                                           c.center.y * scale,
                                                           c.center.z * scale));
        documentJsonSetMember(shape, "radii", makeShapeVec(
            std::max(c.radii.x * scale, 0.02f),
            std::max(c.radii.y * scale, 0.02f),
            std::max(c.radii.z * scale, 0.02f)));
        appendOp("cut", c.hollow ? "hollows" : "cavities",
                 c.hollow ? "Hollow trunk cut" : "Trunk/branch cavity cut",
                 "bark_deep", std::move(shape), true);
    }

    const int sdfPrimitiveCount = static_cast<int>(model.operations.size());

    model.comments = {
        "Trunk, limbs and twigs: tapered capsules along the authored skeleton segments, generated from the .vktree node chain.",
        "Trunk buttress/flute ribs and knots: supplementary bark capsules for non-uniform trunk sections.",
        "Roots: tapered capsules of the species root architecture, grouped as underground roots and exposed surface roots.",
        "Foliage masses: ellipsoid leaf-cluster proxy volumes from the precomputed foliage snapshot.",
        "Flowers and fruits: botanical feature ellipsoid proxies generated deterministically from the species phenology profile.",
        "Cavities/hollows: conservative cut ellipsoids for old/ancient trunk and branch damage.",
        "Impostor solids: conservative trunk capsule, crown ellipsoid and root occlusion proxies for the far billboard/shadow atlas."};

    // Deterministic reduced LOD representations (no mesh reconstruction).
    auto selectIndices = [](int count, double fraction, bool preserveExtremes) {
        std::vector<int> indices;
        if (count <= 0) return indices;
        int target = std::max(1, static_cast<int>(std::lround(
            static_cast<double>(count) * fraction)));
        target = std::min(target, count);
        if (target == count) {
            for (int i = 0; i < count; ++i) indices.push_back(i);
            return indices;
        }
        if (preserveExtremes) {
            for (int i = 0; i < count && static_cast<int>(indices.size()) < target; ++i) {
                if (i == 0 || i == count - 1) indices.push_back(i);
            }
        }
        if (indices.empty() && count > 0) indices.push_back(0);
        double step = static_cast<double>(count) /
                      static_cast<double>(std::max(1, target));
        int nextEven = 0;
        while (static_cast<int>(indices.size()) < target && nextEven < count) {
            int idx = static_cast<int>(std::floor(
                (static_cast<double>(nextEven) + 0.5) * step));
            idx = std::clamp(idx, 0, count - 1);
            if (std::find(indices.begin(), indices.end(), idx) == indices.end())
                indices.push_back(idx);
            ++nextEven;
        }
        for (int i = 0; static_cast<int>(indices.size()) < target && i < count; ++i) {
            if (std::find(indices.begin(), indices.end(), i) == indices.end())
                indices.push_back(i);
        }
        std::sort(indices.begin(), indices.end());
        return indices;
    };
    auto branchArray = [&](int maxOrder, bool includeDetails) {
        geojson::Value arr = jarray();
        for (const ReducedBranch& b : primitiveBranches) {
            const bool isDetail = std::string(b.kind) == "buttress" ||
                                  std::string(b.kind) == "knot";
            const bool isRoot = std::string(b.kind) == "root" ||
                                std::string(b.kind) == "exposedRoot";
            if (isDetail && !includeDetails) continue;
            if (maxOrder >= 0 && b.order > maxOrder) {
                if (!(b.order == 0 || std::string(b.kind) == "trunk"))
                    continue;
            }
            if (isRoot && maxOrder > 2) continue;
            if (isRoot && maxOrder >= 0 && b.order > std::max(1, maxOrder)) continue;
            geojson::Value e = jarray();
            append(e, jnum(b.a.x * scale)); append(e, jnum(b.a.y * scale));
            append(e, jnum(b.a.z * scale)); append(e, jnum(b.b.x * scale));
            append(e, jnum(b.b.y * scale)); append(e, jnum(b.b.z * scale));
            append(e, jnum(std::max(static_cast<double>(b.r1) * scale, 0.01)));
            append(e, jnum(std::max(static_cast<double>(b.r2) * scale, 0.01)));
            append(arr, std::move(e));
        }
        return arr;
    };
    auto foliageArray = [&](double fraction) {
        geojson::Value arr = jarray();
        const std::vector<int> indices = selectIndices(
            static_cast<int>(clusters.size()), fraction, true);
        for (int index : indices) {
            const tree::FoliageCluster& c = clusters[static_cast<size_t>(index)];
            const float rx = std::max((std::abs(c.axisX.x) * c.halfX +
                                       std::abs(c.axisY.x) * c.halfY +
                                       std::abs(c.axisZ.x) * c.halfZ) * scale, 0.15f);
            const float ry = std::max((std::abs(c.axisX.y) * c.halfX +
                                       std::abs(c.axisY.y) * c.halfY +
                                       std::abs(c.axisZ.y) * c.halfZ) * scale, 0.15f);
            const float rz = std::max((std::abs(c.axisX.z) * c.halfX +
                                       std::abs(c.axisY.z) * c.halfY +
                                       std::abs(c.axisZ.z) * c.halfZ) * scale, 0.15f);
            geojson::Value e = jarray();
            append(e, jnum(c.center.x * scale));
            append(e, jnum(c.center.y * scale));
            append(e, jnum(c.center.z * scale));
            append(e, jnum(rx)); append(e, jnum(ry)); append(e, jnum(rz));
            append(arr, std::move(e));
        }
        return arr;
    };
    auto featureArray = [&](double fraction) {
        geojson::Value arr = jarray();
        const std::vector<int> indices = selectIndices(
            static_cast<int>(features.size()), fraction, false);
        for (int index : indices) {
            const tree::BotanicalFeature& f = features[static_cast<size_t>(index)];
            geojson::Value e = jarray();
            append(e, jnum(f.center.x * scale));
            append(e, jnum(f.center.y * scale));
            append(e, jnum(f.center.z * scale));
            append(e, jnum(std::max(f.halfX * scale, 0.02f)));
            append(e, jnum(std::max(f.halfY * scale, 0.02f)));
            append(e, jnum(std::max(f.halfZ * scale, 0.02f)));
            append(e, jnum(static_cast<int>(f.type)));
            append(arr, std::move(e));
        }
        return arr;
    };
    auto boundsToJson = [&](const glm::vec3& lo, const glm::vec3& hi) {
        geojson::Value b = jobject();
        documentJsonSetMember(b, "min", makeShapeVec(lo.x * scale, lo.y * scale, lo.z * scale));
        documentJsonSetMember(b, "max", makeShapeVec(hi.x * scale, hi.y * scale, hi.z * scale));
        return b;
    };
    geojson::Value lods = jobject();
    auto addLod = [&](const char* key, double threshold, double smoothTransition,
                      const geojson::Value& branches, const geojson::Value& foliageArr,
                      const geojson::Value& featureArr, bool usesFullGeometry) {
        geojson::Value lod = jobject();
        documentJsonSetMember(lod, "threshold", jnum(threshold));
        documentJsonSetMember(lod, "smoothTransition", jnum(smoothTransition));
        documentJsonSetMember(lod, "usesModelOperations", jbool(usesFullGeometry));
        documentJsonSetMember(lod, "branchSegments", branches);
        documentJsonSetMember(lod, "foliage", foliageArr);
        documentJsonSetMember(lod, "features", featureArr);
        documentJsonSetMember(lod, "bounds", boundsToJson(rawMin, rawMax));
        documentJsonSetMember(lods, key, lod);
    };
    const double mediumThreshold = std::max(
        static_cast<double>(worldHeight) * 2.2, 12.0);
    const double coarseThreshold = std::max(
        static_cast<double>(worldHeight) * 4.8, 30.0);
    const double impostorThreshold = std::max(
        static_cast<double>(impostorHandoffDistance), coarseThreshold + 10.0);
    const double smooth = 0.15;
    geojson::Value fullBranches = jarray();
    {
        geojson::Value emptyFoliage = jarray();
        geojson::Value emptyFeatures = jarray();
        addLod("full", 0.0, smooth, branchArray(32, true),
               foliageArray(1.0), featureArray(1.0), true);
        (void)fullBranches;
        (void)emptyFoliage;
        (void)emptyFeatures;
    }
    addLod("medium", mediumThreshold, smooth, branchArray(3, true),
           foliageArray(0.6), featureArray(0.5), false);
    addLod("coarse", coarseThreshold, smooth, branchArray(1, false),
           foliageArray(0.3), featureArray(0.0), false);
    {
        geojson::Value lod = jobject();
        documentJsonSetMember(lod, "threshold", jnum(impostorThreshold));
        documentJsonSetMember(lod, "smoothTransition", jnum(smooth));
        documentJsonSetMember(lod, "usesImpostorSolids", jbool(true));
        geojson::Value noBranches = jarray();
        geojson::Value noFoliage = jarray();
        geojson::Value noFeatures = jarray();
        documentJsonSetMember(lod, "branchSegments", noBranches);
        documentJsonSetMember(lod, "foliage", noFoliage);
        documentJsonSetMember(lod, "features", noFeatures);
        documentJsonSetMember(lod, "bounds", boundsToJson(rawMin, rawMax));
        documentJsonSetMember(lods, "impostor", lod);
    }
    const int mediumBranches = static_cast<int>(
        branchArray(3, true).array.size());
    const int coarseBranches = static_cast<int>(
        branchArray(1, false).array.size());
    const int mediumFoliage = std::max(1, static_cast<int>(std::lround(
        clusters.size() * 0.6)));
    const int coarseFoliage = std::max(1, static_cast<int>(std::lround(
        clusters.size() * 0.3)));

    const float minY = rawMin.y * scale;
    const float margin = std::max(worldHeight * 0.15f, 1.5f);
    model.rootOffset = glm::vec3(
        std::min(rawMin.x * scale - margin, -std::max(maxXZ * scale * 2.0f, worldHeight) - 2.0f),
        std::min(minY - margin, -0.1f),
        std::min(rawMin.z * scale - margin, -std::max(maxXZ * scale * 2.0f, worldHeight) - 2.0f));
    const float spanX = std::max(rawMax.x - rawMin.x, maxXZ * 2.0f) * scale + 2.0f * margin;
    const float spanY = std::max(rawMax.y - rawMin.y, 0.1f) * scale + 2.0f * margin;
    const float spanZ = std::max(rawMax.z - rawMin.z, maxXZ * 2.0f) * scale + 2.0f * margin;
    model.rootLength = std::max({spanX, spanY, spanZ, worldHeight + 2.0f * margin});

    geojson::Value impostor = jobject();
    documentJsonSetMember(impostor, "seed", jnum(impostorSeed != 0u
        ? impostorSeed
        : static_cast<uint32_t>(std::max(1, parameters.seed)) * 2654435761u));
    documentJsonSetMember(impostor, "height", jnum(worldHeight));
    documentJsonSetMember(impostor, "fallbackTint", documentJsonVec3(impostorFallbackTint));
    documentJsonSetMember(impostor, "handoffDistance", jnum(impostorHandoffDistance));
    geojson::Value solids = jarray();
    {
        geojson::Value crown = jobject();
        documentJsonSetMember(crown, "type", jstr("ellipsoid"));
        const float cy = std::max(parameters.crownCenterY, 0.2f) * scale;
        const float rx = std::max(parameters.crownRadiusXZ * scale * 0.85f, 0.25f);
        const float ry = std::max(parameters.crownRadiusY * scale * 0.85f, 0.25f);
        documentJsonSetMember(crown, "center", makeShapeVec(0.0, cy, 0.0));
        documentJsonSetMember(crown, "radii", makeShapeVec(rx, ry, parameters.crownFlattenZ * rx));
        documentJsonSetMember(crown, "color", documentJsonVec3(glm::vec3(0.28f, 0.42f, 0.18f)));
        append(solids, crown);
        geojson::Value trunk = jobject();
        documentJsonSetMember(trunk, "type", jstr("capsule"));
        documentJsonSetMember(trunk, "a", makeShapeVec(0.0, 0.0, 0.0));
        const float trunkTop = std::min(worldHeight * 0.55f, maxY * scale * 0.55f);
        documentJsonSetMember(trunk, "b", makeShapeVec(0.0, std::max(trunkTop, 0.5f), 0.0));
        documentJsonSetMember(trunk, "r1", jnum(std::max(parameters.rootRadius * scale, 0.08f)));
        documentJsonSetMember(trunk, "r2", jnum(std::max(parameters.rootRadius * scale * 0.55f, 0.05f)));
        documentJsonSetMember(trunk, "color", documentJsonVec3(glm::vec3(0.30f, 0.24f, 0.18f)));
        append(solids, trunk);
        if (!roots.empty()) {
            geojson::Value rootSolid = jobject();
            documentJsonSetMember(rootSolid, "type", jstr("ellipsoid"));
            const float rootRadius = std::max(parameters.rootSpread * scale * 0.65f,
                                              parameters.rootRadius * scale * 2.0f);
            const float rootDepth = std::max(parameters.rootDepth * scale,
                                             parameters.rootRadius * scale);
            documentJsonSetMember(rootSolid, "center", makeShapeVec(
                0.0, -rootDepth * 0.42, 0.0));
            documentJsonSetMember(rootSolid, "radii", makeShapeVec(
                rootRadius, std::max(rootDepth * 0.75f, 0.15f), rootRadius));
            documentJsonSetMember(rootSolid, "color",
                documentJsonVec3(glm::vec3(0.24f, 0.19f, 0.13f)));
            append(solids, rootSolid);
        }
    }
    documentJsonSetMember(impostor, "solids", solids);
    model.impostor = impostor;

    const double estimatedMemory =
        static_cast<double>(nodes.size()) * 40.0 +
        static_cast<double>(clusters.size()) * 64.0 +
        static_cast<double>(roots.size()) * 36.0 +
        static_cast<double>(features.size()) * 96.0 +
        static_cast<double>(cavities.size()) * 48.0 +
        static_cast<double>(detailSegments.size()) * 48.0;
    const double estimatedGpu =
        static_cast<double>(sdfPrimitiveCount) * 96.0 +
        static_cast<double>(clusters.size()) * 80.0 +
        static_cast<double>(features.size()) * 64.0;

    model.dimensions["worldHeight"] = worldHeight;
    model.dimensions["branchCapsules"] = static_cast<double>(branchCapsules);
    model.dimensions["foliageClusters"] = static_cast<double>(clusters.size());
    model.dimensions["rootNodes"] = static_cast<double>(roots.size());
    model.dimensions["rootSegments"] = static_cast<double>(rootSegments);
    model.dimensions["trunkDetailSegments"] = static_cast<double>(trunkDetailSegments);
    model.dimensions["deadwoodSegments"] = static_cast<double>(deadwoodSegments);
    model.dimensions["brokenStubs"] = static_cast<double>(brokenSegments);
    model.dimensions["botanicalFeatures"] = static_cast<double>(features.size());
    model.dimensions["flowers"] = static_cast<double>(flowerFeatures);
    model.dimensions["fruits"] = static_cast<double>(fruitFeatures);
    model.dimensions["cavities"] = static_cast<double>(cavities.size());
    model.dimensions["sdfPrimitives"] = static_cast<double>(sdfPrimitiveCount);
    model.dimensions["lodMediumBranches"] = static_cast<double>(mediumBranches);
    model.dimensions["lodCoarseBranches"] = static_cast<double>(coarseBranches);
    model.dimensions["lodMediumFoliage"] = static_cast<double>(mediumFoliage);
    model.dimensions["lodCoarseFoliage"] = static_cast<double>(coarseFoliage);
    model.dimensions["estimatedMemoryBytes"] = estimatedMemory;
    model.dimensions["estimatedGpuBytes"] = estimatedGpu;

    geojson::Value extra = jobject();
    geojson::Value treeMeta = jobject();
    documentJsonSetMember(treeMeta, "speciesId", jnum(static_cast<int>(parameters.species)));
    documentJsonSetMember(treeMeta, "speciesName",
                          jstr(tree::treeSpeciesName(parameters.species)));
    documentJsonSetMember(treeMeta, "latinName",
                          jstr(tree::treeSpeciesLatinName(parameters.species)));
    documentJsonSetMember(treeMeta, "ageStage", jnum(static_cast<int>(parameters.ageStage)));
    documentJsonSetMember(treeMeta, "ageStageName",
                          jstr(tree::treeAgeStageName(parameters.ageStage)));
    documentJsonSetMember(treeMeta, "season", jnum(static_cast<int>(parameters.season)));
    documentJsonSetMember(treeMeta, "seasonName",
                          jstr(tree::treeSeasonName(parameters.season)));
    documentJsonSetMember(treeMeta, "seed", jnum(parameters.seed));
    documentJsonSetMember(treeMeta, "variationIntensity",
                          jnum(parameters.variationIntensity));
    geojson::Value barkMeta = jobject();
    documentJsonSetMember(barkMeta, "type", jnum(static_cast<int>(parameters.barkType)));
    documentJsonSetMember(barkMeta, "typeName", jstr(tree::barkTypeName(parameters.barkType)));
    documentJsonSetMember(barkMeta, "roughness", jnum(parameters.barkRoughness));
    documentJsonSetMember(barkMeta, "fissureDepth", jnum(parameters.barkFissureDepth));
    documentJsonSetMember(barkMeta, "fissureFrequency", jnum(parameters.barkFissureFrequency));
    documentJsonSetMember(barkMeta, "corkThickness", jnum(parameters.barkCorkThickness));
    documentJsonSetMember(barkMeta, "peeling", jnum(parameters.barkPeeling));
    documentJsonSetMember(barkMeta, "plateScale", jnum(parameters.barkPlateScale));
    documentJsonSetMember(barkMeta, "primaryColor", documentJsonVec3(parameters.barkPrimaryColor));
    documentJsonSetMember(barkMeta, "secondaryColor", documentJsonVec3(parameters.barkSecondaryColor));
    documentJsonSetMember(barkMeta, "materialBase", jnum(parameters.barkMaterialBase));
    documentJsonSetMember(treeMeta, "bark", barkMeta);
    geojson::Value rootMeta = jobject();
    documentJsonSetMember(rootMeta, "enabled", jbool(parameters.rootsEnabled));
    documentJsonSetMember(rootMeta, "architecture", jnum(static_cast<int>(parameters.rootArchitecture)));
    documentJsonSetMember(rootMeta, "architectureName", jstr(tree::rootArchitectureName(parameters.rootArchitecture)));
    documentJsonSetMember(rootMeta, "mode", jnum(static_cast<int>(parameters.rootMode)));
    documentJsonSetMember(rootMeta, "modeName", jstr(tree::rootModeName(parameters.rootMode)));
    documentJsonSetMember(rootMeta, "depth", jnum(parameters.rootDepth));
    documentJsonSetMember(rootMeta, "spread", jnum(parameters.rootSpread));
    documentJsonSetMember(rootMeta, "density", jnum(parameters.rootDensity));
    documentJsonSetMember(rootMeta, "exposedFraction", jnum(parameters.rootSurfaceExposure));
    documentJsonSetMember(treeMeta, "roots", rootMeta);
    geojson::Value featureMeta = jobject();
    documentJsonSetMember(featureMeta, "flowersEnabled", jbool(parameters.flowersEnabled));
    documentJsonSetMember(featureMeta, "fruitsEnabled", jbool(parameters.fruitsEnabled));
    documentJsonSetMember(featureMeta, "flowerType", jnum(static_cast<int>(parameters.flowerType)));
    documentJsonSetMember(featureMeta, "flowerTypeName", jstr(tree::botanicalFeatureTypeName(parameters.flowerType)));
    documentJsonSetMember(featureMeta, "fruitType", jnum(static_cast<int>(parameters.fruitType)));
    documentJsonSetMember(featureMeta, "fruitTypeName", jstr(tree::botanicalFeatureTypeName(parameters.fruitType)));
    documentJsonSetMember(featureMeta, "flowerSeason", jnum(static_cast<int>(parameters.flowerSeason)));
    documentJsonSetMember(featureMeta, "fruitSeason", jnum(static_cast<int>(parameters.fruitSeason)));
    documentJsonSetMember(treeMeta, "features", featureMeta);
    if (hasFoliage) {
        const tree::FoliageParameters& f = foliage.parameters;
        geojson::Value foliageMeta = jobject();
        documentJsonSetMember(foliageMeta, "shape", jnum(static_cast<int>(f.shape)));
        documentJsonSetMember(foliageMeta, "shapeName", jstr(tree::foliageShapeName(f.shape)));
        documentJsonSetMember(foliageMeta, "marginSerration", jnum(f.marginSerration));
        documentJsonSetMember(foliageMeta, "tipPointedness", jnum(f.tipPointedness));
        documentJsonSetMember(foliageMeta, "leafCurvature", jnum(f.leafCurvature));
        documentJsonSetMember(foliageMeta, "midribDepth", jnum(f.midribDepth));
        documentJsonSetMember(foliageMeta, "veinDensity", jnum(f.veinDensity));
        documentJsonSetMember(foliageMeta, "compoundLeaflets", jnum(f.compoundLeaflets));
        documentJsonSetMember(foliageMeta, "evergreen", jbool(f.evergreen));
        documentJsonSetMember(foliageMeta, "innerDensity", jnum(f.innerDensity));
        documentJsonSetMember(foliageMeta, "outerDensity", jnum(f.outerDensity));
        documentJsonSetMember(foliageMeta, "sunDensity", jnum(f.sunDensity));
        documentJsonSetMember(foliageMeta, "shadowDensity", jnum(f.shadowDensity));
        documentJsonSetMember(foliageMeta, "orientationTilt", jnum(f.orientationTilt));
        documentJsonSetMember(foliageMeta, "clusterOverlap", jnum(f.clusterOverlap));
        documentJsonSetMember(foliageMeta, "leafAttachAngleDeg", jnum(f.leafAttachAngleDeg));
        documentJsonSetMember(foliageMeta, "primaryColor", documentJsonVec3(f.primaryColor));
        documentJsonSetMember(foliageMeta, "secondaryColor", documentJsonVec3(f.secondaryColor));
        documentJsonSetMember(foliageMeta, "youngColor", documentJsonVec3(f.youngColor));
        documentJsonSetMember(foliageMeta, "oldColor", documentJsonVec3(f.oldColor));
        documentJsonSetMember(foliageMeta, "sunColor", documentJsonVec3(f.sunColor));
        documentJsonSetMember(foliageMeta, "shadowColor", documentJsonVec3(f.shadowColor));
        documentJsonSetMember(foliageMeta, "springColor", documentJsonVec3(f.springColor));
        documentJsonSetMember(foliageMeta, "autumnColor", documentJsonVec3(f.autumnColor));
        documentJsonSetMember(foliageMeta, "winterColor", documentJsonVec3(f.winterColor));
        documentJsonSetMember(treeMeta, "foliage", foliageMeta);
    }
    geojson::Value counts = jobject();
    documentJsonSetMember(counts, "nodes", jnum(static_cast<int>(nodes.size())));
    documentJsonSetMember(counts, "branches", jnum(branchCapsules));
    documentJsonSetMember(counts, "deadwood", jnum(deadwoodSegments));
    documentJsonSetMember(counts, "brokenStubs", jnum(brokenSegments));
    documentJsonSetMember(counts, "trunkDetails", jnum(trunkDetailSegments));
    documentJsonSetMember(counts, "roots", jnum(rootSegments));
    documentJsonSetMember(counts, "rootNodes", jnum(static_cast<int>(roots.size())));
    documentJsonSetMember(counts, "foliage", jnum(static_cast<int>(clusters.size())));
    documentJsonSetMember(counts, "flowers", jnum(flowerFeatures));
    documentJsonSetMember(counts, "fruits", jnum(fruitFeatures));
    documentJsonSetMember(counts, "features", jnum(static_cast<int>(features.size())));
    documentJsonSetMember(counts, "cavities", jnum(static_cast<int>(cavities.size())));
    documentJsonSetMember(counts, "sdfPrimitives", jnum(sdfPrimitiveCount));
    documentJsonSetMember(treeMeta, "counts", counts);
    documentJsonSetMember(treeMeta, "lods", lods);
    geojson::Value memory = jobject();
    documentJsonSetMember(memory, "cpuBytes", jnum(estimatedMemory));
    documentJsonSetMember(memory, "gpuBytes", jnum(estimatedGpu));
    documentJsonSetMember(treeMeta, "memory", memory);
    documentJsonSetMember(extra, "tree", treeMeta);
    model.extraFields = extra;
    return model;
}

TreeDocument TreeDocument::fromHandler(const tree::TreeHandler& handler,
                                       const std::string& treeType,
                                       const std::string& layerName,
                                       const std::string& family,
                                       float worldHeight, int trunkMaterial,
                                       const std::vector<int>& placementMaterials,
                                       const std::string& foliagePath) {
    TreeDocument doc;
    doc.name = treeType;
    doc.description = "Authored tree asset exported from the Tree Lab.";
    doc.treeType = treeType;
    doc.layerName = layerName;
    doc.family = family;
    doc.worldHeight = worldHeight;
    doc.trunkMaterial = trunkMaterial;
    doc.placementMaterials = placementMaterials;
    doc.foliagePath = foliagePath;
    doc.parameters = handler.params;
    doc.parameters.foliage = handler.params.foliage;
    doc.nodes = handler.generator.nodes;
    doc.clusters = handler.generator.foliage;
    doc.roots = handler.generator.roots;
    doc.features = handler.generator.features;
    doc.cavities = handler.generator.cavities;
    doc.detailSegments = handler.generator.detailSegments;
    doc.impostorSeed = static_cast<uint32_t>(std::max(1, handler.params.seed)) * 2654435761u;
    doc.impostorHandoffDistance = 120.0f;
    doc.impostorFallbackTint = glm::vec3(0.32f, 0.42f, 0.22f);
    FoliageDocument foliage;
    foliage.name = treeType + " Foliage";
    foliage.description = "Foliage parameters for " + treeType + ".";
    foliage.parameters = handler.params.foliage;
    doc.foliage = foliage;
    doc.hasFoliage = true;
    return doc;
}
