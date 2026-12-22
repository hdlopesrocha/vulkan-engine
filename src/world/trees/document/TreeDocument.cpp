#include "src/world/trees/document/TreeDocument.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"

namespace {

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
    return o;
}

bool parametersFromJson(const geojson::Value* node, tree::TreeParameters& p,
                        const std::string& ctx, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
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
            cluster.halfZ <= 0.0f || !std::isfinite(cluster.tint))
            return fail("skeleton contains an invalid foliage cluster");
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
        append(clusterArray, std::move(entry));
    }
    documentJsonSetMember(skeleton, "clusters", clusterArray);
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
    double version = kFormatVersion;
    if (const geojson::Value* v = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number ||
            v->number < 1.0) {
            if (error) *error = "tree version is invalid";
            return false;
        }
        version = v->number;
    }
    if (version > kFormatVersion) {
        if (error) *error = "tree version " +
                            std::to_string(static_cast<int>(version)) +
                            " is newer than supported (max " +
                            std::to_string(kFormatVersion) + ")";
        return false;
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
                            loaded.parameters, "tree.parameters", error))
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
        if (!entry.isArray() || entry.array.size() != 7) {
            if (error) *error = "tree.skeleton.nodes[" + std::to_string(i) + "] must have 7 values";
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
            loaded.clusters.push_back(c);
        }
    }
    *this = std::move(loaded);
    return true;
}

bool TreeDocument::saveToFile(const std::string& path, std::string* error) const {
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
    handler.generator.field.clear();
    tree::TreeGenerator::Stats stats;
    stats.nodes = static_cast<int>(nodes.size());
    stats.segments = nodes.empty() ? 0 : static_cast<int>(nodes.size()) - 1;
    stats.foliageClusters = static_cast<int>(clusters.size());
    for (const tree::TreeNode& node : nodes) {
        stats.maxDepth = std::max(stats.maxDepth, node.depth);
        stats.maxBranchOrder = std::max(stats.maxBranchOrder, node.branchOrder);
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
    model.dimensions["worldHeight"] = worldHeight;
    model.dimensions["branchCapsules"] = static_cast<double>(nodes.size());
    model.dimensions["foliageClusters"] = static_cast<double>(clusters.size());

    const int leafBase = (hasFoliage && foliage.parameters.materialIndex >= 0)
        ? std::min(foliage.parameters.materialIndex,
                   static_cast<int>(kProceduralTextureBaseCount) - 1)
        : 3;
    geojson::Value materials = jobject();
    auto addMaterial = [&](const char* materialName, int base, float h, float s,
                           float v) {
        geojson::Value m = jobject();
        documentJsonSetMember(m, "base", jnum(base));
        documentJsonSetMember(m, "procedural", jbool(true));
        documentJsonSetMember(m, "hsv", documentJsonVec3(glm::vec3(h, s, v)));
        documentJsonSetMember(materials, materialName, m);
    };
    addMaterial("bark", trunkMaterial < 0 ? 30 : trunkMaterial, 0.0f, 0.5f, 0.5f);
    addMaterial("leaves", leafBase, 0.0f, 0.5f, 0.5f);
    model.materials = materials;

    float maxY = 0.01f;
    float maxXZ = 0.01f;
    glm::vec3 minP(1.0e30f), maxP(-1.0e30f);
    for (const tree::TreeNode& node : nodes) {
        maxY = std::max(maxY, node.position.y);
        maxXZ = std::max(maxXZ, std::max(std::abs(node.position.x),
                                         std::abs(node.position.z)));
        minP = glm::min(minP, node.position);
        maxP = glm::max(maxP, node.position);
    }
    for (const tree::FoliageCluster& c : clusters) {
        maxY = std::max(maxY, c.center.y + c.halfY);
        maxXZ = std::max(maxXZ, std::max(std::abs(c.center.x) + c.halfX,
                                         std::abs(c.center.z) + c.halfZ));
    }
    const float scale = worldHeight / maxY;
    const float tile = std::clamp(worldHeight * 0.05f, 0.35f, 1.70f);

    model.comments = {
        "Trunk, limbs and twigs: tapered capsules along the authored skeleton segments, generated from the .vktree node chain.",
        "Foliage masses: ellipsoid leaf-cluster proxy volumes placed from the referenced .vkfoliage cluster snapshot.",
        "Impostor solids: conservative trunk capsule and crown ellipsoid proxies for the far billboard atlas."};

    auto makeShapeVec = [](double x, double y, double z) {
        geojson::Value arr = jarray();
        append(arr, jnum(x));
        append(arr, jnum(y));
        append(arr, jnum(z));
        return arr;
    };
    for (size_t i = 1; i < nodes.size(); ++i) {
        const tree::TreeNode& child = nodes[i];
        if (child.parent < 0) continue;
        const tree::TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
        geojson::Value shape = jobject();
        documentJsonSetMember(shape, "type", jstr("taperedCapsule"));
        documentJsonSetMember(shape, "a", makeShapeVec(parent.position.x * scale,
                                                      parent.position.y * scale,
                                                      parent.position.z * scale));
        documentJsonSetMember(shape, "b", makeShapeVec(child.position.x * scale,
                                                      child.position.y * scale,
                                                      child.position.z * scale));
        documentJsonSetMember(shape, "r1", jnum(std::max(parent.radius * scale, 0.01f)));
        documentJsonSetMember(shape, "r2", jnum(std::max(child.radius * scale, 0.01f)));
        geojson::Value op = jobject();
        documentJsonSetMember(op, "op", jstr("add"));
        documentJsonSetMember(op, "group", jstr("branches"));
        documentJsonSetMember(op, "comment", jstr("Branch capsule"));
        documentJsonSetMember(op, "shape", shape);
        documentJsonSetMember(op, "material", jstr("bark"));
        documentJsonSetMember(op, "tile", jnum(tile));
        model.operations.push_back(op);
    }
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
        geojson::Value op = jobject();
        documentJsonSetMember(op, "op", jstr("add"));
        documentJsonSetMember(op, "group", jstr("foliage"));
        documentJsonSetMember(op, "comment", jstr("Leaf cluster proxy volume"));
        documentJsonSetMember(op, "shape", shape);
        documentJsonSetMember(op, "material", jstr("leaves"));
        documentJsonSetMember(op, "tile", jnum(tile));
        model.operations.push_back(op);
    }

    const float half = std::max(maxXZ * scale * 2.0f, worldHeight) + 2.0f;
    model.rootOffset = glm::vec3(-half, -0.1f, -half);
    model.rootLength = 2.0f * half;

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
    }
    documentJsonSetMember(impostor, "solids", solids);
    model.impostor = impostor;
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
