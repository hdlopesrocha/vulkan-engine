#include "src/world/scenes/OpenWorldTerrainSettings.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

} // namespace

OpenWorldTerrainSettings::OpenWorldTerrainSettings()
    : algorithm(OpenWorldTerrainAlgorithm::ClassicFbm),
      classicFbm(OpenWorldTerrainConfig::terrainParameters()),
      fibonacci(OpenWorldTerrainConfig::fibonacciParameters()) {}

void OpenWorldTerrainSettings::sanitize() {
    const int algo = static_cast<int>(algorithm);
    if (algo != static_cast<int>(OpenWorldTerrainAlgorithm::ClassicFbm) &&
        algo != static_cast<int>(OpenWorldTerrainAlgorithm::FibonacciCurves)) {
        algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    }

    // Classic fBM: safeguard invalid numeric inputs while preserving every
    // valid default value and the existing field construction.
    classicFbm.amplitude =
        clampFinite(classicFbm.amplitude, 512.0f, 0.0f, 16384.0f);
    classicFbm.frequency =
        clampFinite(classicFbm.frequency, 1.0f / 4096.0f, 1.0e-9f, 1.0f);
    classicFbm.offset =
        clampFinite(classicFbm.offset, -16.0f, -4096.0f, 4096.0f);
    classicFbm.octaves = std::clamp(classicFbm.octaves, 1, 32);
    classicFbm.gain = clampFinite(classicFbm.gain, 0.5f, 0.0f, 1.0f);
    classicFbm.inflation =
        clampFinite(classicFbm.inflation, 0.1f, 0.0f, 4.0f);
    classicFbm.smoothness =
        clampFinite(classicFbm.smoothness, 0.3f, 0.0f, 4.0f);
    const int shape = static_cast<int>(classicFbm.baseShape);
    if (shape != static_cast<int>(OpenWorldSurface::BaseShape::Sphere) &&
        shape !=
            static_cast<int>(OpenWorldSurface::BaseShape::CappedCylinder)) {
        classicFbm.baseShape = OpenWorldSurface::BaseShape::CappedCylinder;
    }
    classicFbm.waterLevel =
        clampFinite(classicFbm.waterLevel, 0.0f, -512.0f, 512.0f);
    classicFbm.flattenTargetOffset =
        clampFinite(classicFbm.flattenTargetOffset, 0.25f, -256.0f, 256.0f);
    classicFbm.flattenBiomeScale =
        clampFinite(classicFbm.flattenBiomeScale, 1.0f / 1400.0f,
                    1.0f / 100000.0f, 1.0f / 50.0f);
    classicFbm.flattenBiomeThreshold =
        clampFinite(classicFbm.flattenBiomeThreshold, 0.52f, 0.0f, 1.0f);
    classicFbm.flattenBiomeBlend =
        clampFinite(classicFbm.flattenBiomeBlend, 0.12f, 0.001f, 0.5f);
    classicFbm.flattenBiomeSeed =
        finiteOr(classicFbm.flattenBiomeSeed, 19.0f);
    classicFbm.flattenEdgeSoftness =
        clampFinite(classicFbm.flattenEdgeSoftness, 12.0f, 0.1f, 500.0f);
    classicFbm.ridgeAmplitude =
        clampFinite(classicFbm.ridgeAmplitude, 520.0f, 0.0f, 4096.0f);
    classicFbm.ridgeFrequency =
        clampFinite(classicFbm.ridgeFrequency, 1.0f / 900.0f, 1.0e-9f, 1.0f);
    classicFbm.ridgeOctaves = std::clamp(classicFbm.ridgeOctaves, 1, 8);
    classicFbm.ridgeLacunarity =
        clampFinite(classicFbm.ridgeLacunarity, 2.03f, 1.05f, 8.0f);
    classicFbm.ridgePersistence =
        clampFinite(classicFbm.ridgePersistence, 0.52f, 0.0f, 0.95f);
    classicFbm.ridgeWarpAmplitude =
        clampFinite(classicFbm.ridgeWarpAmplitude, 0.38f, 0.0f, 4.0f);
    classicFbm.ridgeWarpFrequency =
        clampFinite(classicFbm.ridgeWarpFrequency, 1.0f / 2300.0f,
                    1.0e-9f, 1.0f);
    classicFbm.ridgeCarveThreshold =
        clampFinite(classicFbm.ridgeCarveThreshold, 0.22f, 0.0f, 0.95f);
    classicFbm.ridgeErosionStrength =
        clampFinite(classicFbm.ridgeErosionStrength, 0.72f, 0.0f, 1.5f);
    classicFbm.ridgeBiomeThreshold =
        clampFinite(classicFbm.ridgeBiomeThreshold, 0.52f, 0.0f, 1.0f);
    classicFbm.ridgeBiomeBlend =
        clampFinite(classicFbm.ridgeBiomeBlend, 0.12f, 0.001f, 0.5f);
    classicFbm.ridgeSeed = finiteOr(classicFbm.ridgeSeed, 7.0f);

    fibonacci = fibonacci.validated();
    environment.sanitize();
    vegetationDensity.sanitize();
    linearFeatures.sanitize();
    hydrology.sanitize();
    climate.sanitize();
    erosion.sanitize();
    ecosystem.sanitize();
    ecologicalEvolution.sanitize();
    wildlife.sanitize();
    insectEcology.sanitize();
    worldGenesis.sanitize();
    surfaceFormation.sanitize();
    geologicalTime.sanitize();
    hydrologicalEvolution.sanitize();
}

// ── `.vkscene` terrainConfiguration codec ────────────────────────────────
namespace {

const char* algorithmName(OpenWorldTerrainAlgorithm algorithm) {
    return algorithm == OpenWorldTerrainAlgorithm::FibonacciCurves
               ? "fibonacci-curves"
               : "classic-fbm";
}

const char* baseShapeName(OpenWorldSurface::BaseShape shape) {
    return shape == OpenWorldSurface::BaseShape::Sphere ? "sphere"
                                                        : "capped-cylinder";
}

const char* ridgeProfileName(FibonacciRidgeProfile profile) {
    switch (profile) {
        case FibonacciRidgeProfile::SharpCrest: return "sharp-crest";
        case FibonacciRidgeProfile::BroadShoulder: return "broad-shoulder";
        default: return "gaussian";
    }
}

void setNumber(geojson::Value& object, const char* key, double value) {
    geojson::Value number;
    number.type = geojson::Value::Type::Number;
    number.number = value;
    documentJsonSetMember(object, key, std::move(number));
}

void setBool(geojson::Value& object, const char* key, bool value) {
    geojson::Value flag;
    flag.type = geojson::Value::Type::Bool;
    flag.boolean = value;
    documentJsonSetMember(object, key, std::move(flag));
}

void setString(geojson::Value& object, const char* key, const char* value) {
    geojson::Value text;
    text.type = geojson::Value::Type::String;
    text.string = value;
    documentJsonSetMember(object, key, std::move(text));
}

// Returns true when the member is a finite number, writing it to out.
bool readNumber(const geojson::Value& object, const char* key, double& out) {
    return documentJsonReadNumber(object, key, out);
}

void readFloatField(const geojson::Value& object, const char* key, float& field) {
    double value = 0.0;
    if (readNumber(object, key, value)) field = static_cast<float>(value);
}

void readIntField(const geojson::Value& object, const char* key, int& field) {
    double value = 0.0;
    if (readNumber(object, key, value)) field = static_cast<int>(std::llround(value));
}

void readUintField(const geojson::Value& object, const char* key,
                   std::uint32_t& field) {
    double value = 0.0;
    if (readNumber(object, key, value) && value >= 0.0)
        field = static_cast<std::uint32_t>(std::llround(value));
}

void readBoolField(const geojson::Value& object, const char* key, bool& field) {
    bool value = field;
    if (documentJsonReadBool(object, key, value)) field = value;
}

void writeClassic(const OpenWorldSurface::Parameters& p, geojson::Value& out) {
    setNumber(out, "amplitude", p.amplitude);
    setNumber(out, "frequency", p.frequency);
    setNumber(out, "offset", p.offset);
    setNumber(out, "octaves", p.octaves);
    setNumber(out, "gain", p.gain);
    setNumber(out, "inflation", p.inflation);
    setNumber(out, "smoothness", p.smoothness);
    setString(out, "baseShape", baseShapeName(p.baseShape));
    setBool(out, "flattenOpenFields", p.flattenOpenFields);
    setNumber(out, "waterLevel", p.waterLevel);
    setNumber(out, "flattenTargetOffset", p.flattenTargetOffset);
    setNumber(out, "flattenBiomeScale", p.flattenBiomeScale);
    setNumber(out, "flattenBiomeThreshold", p.flattenBiomeThreshold);
    setNumber(out, "flattenBiomeBlend", p.flattenBiomeBlend);
    setNumber(out, "flattenBiomeSeed", p.flattenBiomeSeed);
    setNumber(out, "flattenEdgeSoftness", p.flattenEdgeSoftness);
    setBool(out, "ridgedMountains", p.ridgedMountains);
    setNumber(out, "ridgeAmplitude", p.ridgeAmplitude);
    setNumber(out, "ridgeFrequency", p.ridgeFrequency);
    setNumber(out, "ridgeOctaves", p.ridgeOctaves);
    setNumber(out, "ridgeLacunarity", p.ridgeLacunarity);
    setNumber(out, "ridgePersistence", p.ridgePersistence);
    setNumber(out, "ridgeWarpAmplitude", p.ridgeWarpAmplitude);
    setNumber(out, "ridgeWarpFrequency", p.ridgeWarpFrequency);
    setNumber(out, "ridgeCarveThreshold", p.ridgeCarveThreshold);
    setNumber(out, "ridgeErosionStrength", p.ridgeErosionStrength);
    setNumber(out, "ridgeBiomeThreshold", p.ridgeBiomeThreshold);
    setNumber(out, "ridgeBiomeBlend", p.ridgeBiomeBlend);
    setNumber(out, "ridgeSeed", p.ridgeSeed);
}

void writeFibonacci(const FibonacciTerrainParameters& p, geojson::Value& out) {
    setNumber(out, "seed", static_cast<double>(p.seed));
    setNumber(out, "baseElevation", p.baseElevation);
    setNumber(out, "maxHeight", p.maxHeight);
    setNumber(out, "amplitude", p.amplitude);
    setNumber(out, "mapWidth", p.mapWidth);
    setNumber(out, "mapDepth", p.mapDepth);
    setNumber(out, "globalScale", p.globalScale);
    setNumber(out, "curveDensity", p.curveDensity);
    setNumber(out, "primaryCurveDensity", p.primaryCurveDensity);
    setNumber(out, "primaryLength", p.primaryLength);
    setNumber(out, "primaryRidgeWidth", p.primaryRidgeWidth);
    setNumber(out, "primaryRidgeAmplitude", p.primaryRidgeAmplitude);
    setNumber(out, "curvatureStrength", p.curvatureStrength);
    setNumber(out, "curvatureFrequency", p.curvatureFrequency);
    setNumber(out, "angularPhase", p.angularPhase);
    setNumber(out, "curveVariation", p.curveVariation);
    setNumber(out, "hierarchyDepth", p.hierarchyDepth);
    setNumber(out, "fibonacciLevels", p.fibonacciLevels);
    setNumber(out, "scaleNormalization", p.scaleNormalization);
    setNumber(out, "lengthScale", p.lengthScale);
    setNumber(out, "widthScale", p.widthScale);
    setNumber(out, "amplitudeScale", p.amplitudeScale);
    setNumber(out, "hierarchicalDensity", p.hierarchicalDensity);
    setNumber(out, "branchDensity", p.branchDensity);
    setNumber(out, "branchAngle", p.branchAngle);
    setNumber(out, "goldenAngleInfluence", p.goldenAngleInfluence);
    setNumber(out, "branchVariation", p.branchVariation);
    setNumber(out, "childLengthScale", p.childLengthScale);
    setNumber(out, "childWidthScale", p.childWidthScale);
    setNumber(out, "childAmplitudeScale", p.childAmplitudeScale);
    setNumber(out, "branchCurvatureVariation", p.branchCurvatureVariation);
    setString(out, "ridgeProfile", ridgeProfileName(p.ridgeProfile));
    setNumber(out, "ridgeSharpness", p.ridgeSharpness);
    setNumber(out, "ridgeShoulderWidth", p.ridgeShoulderWidth);
    setNumber(out, "valleyDepth", p.valleyDepth);
    setNumber(out, "valleyWidth", p.valleyWidth);
    setNumber(out, "compositionSmoothing", p.compositionSmoothing);
    setNumber(out, "maxHeightContribution", p.maxHeightContribution);
    setNumber(out, "minimumFeatureWidth", p.minimumFeatureWidth);
    setNumber(out, "curveDetailLevel", p.curveDetailLevel);
    setNumber(out, "columnSamplingResolution", p.columnSamplingResolution);
    setNumber(out, "waterLevel", p.waterLevel);
    setNumber(out, "flattenTargetOffset", p.flattenTargetOffset);
    setNumber(out, "flattenBiomeScale", p.flattenBiomeScale);
    setNumber(out, "flattenBiomeThreshold", p.flattenBiomeThreshold);
    setNumber(out, "flattenBiomeBlend", p.flattenBiomeBlend);
    setNumber(out, "flattenBiomeSeed", p.flattenBiomeSeed);
    setNumber(out, "flattenEdgeSoftness", p.flattenEdgeSoftness);
    setNumber(out, "biomeInfluence", p.biomeInfluence);
}

void readClassic(const geojson::Value& node, OpenWorldSurface::Parameters& p) {
    readFloatField(node, "amplitude", p.amplitude);
    readFloatField(node, "frequency", p.frequency);
    readFloatField(node, "offset", p.offset);
    readIntField(node, "octaves", p.octaves);
    readFloatField(node, "gain", p.gain);
    readFloatField(node, "inflation", p.inflation);
    readFloatField(node, "smoothness", p.smoothness);
    std::string shape;
    if (documentJsonReadString(node, "baseShape", shape)) {
        if (shape == "sphere") p.baseShape = OpenWorldSurface::BaseShape::Sphere;
        else if (shape == "capped-cylinder" || shape == "capped_cylinder")
            p.baseShape = OpenWorldSurface::BaseShape::CappedCylinder;
    } else {
        double value = 0.0;
        if (readNumber(node, "baseShape", value)) {
            p.baseShape = static_cast<int>(std::llround(value)) == 0
                              ? OpenWorldSurface::BaseShape::Sphere
                              : OpenWorldSurface::BaseShape::CappedCylinder;
        }
    }
    readBoolField(node, "flattenOpenFields", p.flattenOpenFields);
    readFloatField(node, "waterLevel", p.waterLevel);
    readFloatField(node, "flattenTargetOffset", p.flattenTargetOffset);
    readFloatField(node, "flattenBiomeScale", p.flattenBiomeScale);
    readFloatField(node, "flattenBiomeThreshold", p.flattenBiomeThreshold);
    readFloatField(node, "flattenBiomeBlend", p.flattenBiomeBlend);
    readFloatField(node, "flattenBiomeSeed", p.flattenBiomeSeed);
    readFloatField(node, "flattenEdgeSoftness", p.flattenEdgeSoftness);
    readBoolField(node, "ridgedMountains", p.ridgedMountains);
    readFloatField(node, "ridgeAmplitude", p.ridgeAmplitude);
    readFloatField(node, "ridgeFrequency", p.ridgeFrequency);
    readIntField(node, "ridgeOctaves", p.ridgeOctaves);
    readFloatField(node, "ridgeLacunarity", p.ridgeLacunarity);
    readFloatField(node, "ridgePersistence", p.ridgePersistence);
    readFloatField(node, "ridgeWarpAmplitude", p.ridgeWarpAmplitude);
    readFloatField(node, "ridgeWarpFrequency", p.ridgeWarpFrequency);
    readFloatField(node, "ridgeCarveThreshold", p.ridgeCarveThreshold);
    readFloatField(node, "ridgeErosionStrength", p.ridgeErosionStrength);
    readFloatField(node, "ridgeBiomeThreshold", p.ridgeBiomeThreshold);
    readFloatField(node, "ridgeBiomeBlend", p.ridgeBiomeBlend);
    readFloatField(node, "ridgeSeed", p.ridgeSeed);
}

void readFibonacci(const geojson::Value& node, FibonacciTerrainParameters& p) {
    readUintField(node, "seed", p.seed);
    readFloatField(node, "baseElevation", p.baseElevation);
    readFloatField(node, "maxHeight", p.maxHeight);
    readFloatField(node, "amplitude", p.amplitude);
    readFloatField(node, "mapWidth", p.mapWidth);
    readFloatField(node, "mapDepth", p.mapDepth);
    readFloatField(node, "globalScale", p.globalScale);
    readFloatField(node, "curveDensity", p.curveDensity);
    readFloatField(node, "primaryCurveDensity", p.primaryCurveDensity);
    readFloatField(node, "primaryLength", p.primaryLength);
    readFloatField(node, "primaryRidgeWidth", p.primaryRidgeWidth);
    readFloatField(node, "primaryRidgeAmplitude", p.primaryRidgeAmplitude);
    readFloatField(node, "curvatureStrength", p.curvatureStrength);
    readFloatField(node, "curvatureFrequency", p.curvatureFrequency);
    readFloatField(node, "angularPhase", p.angularPhase);
    readFloatField(node, "curveVariation", p.curveVariation);
    readIntField(node, "hierarchyDepth", p.hierarchyDepth);
    readIntField(node, "fibonacciLevels", p.fibonacciLevels);
    readFloatField(node, "scaleNormalization", p.scaleNormalization);
    readFloatField(node, "lengthScale", p.lengthScale);
    readFloatField(node, "widthScale", p.widthScale);
    readFloatField(node, "amplitudeScale", p.amplitudeScale);
    readFloatField(node, "hierarchicalDensity", p.hierarchicalDensity);
    readFloatField(node, "branchDensity", p.branchDensity);
    readFloatField(node, "branchAngle", p.branchAngle);
    readFloatField(node, "goldenAngleInfluence", p.goldenAngleInfluence);
    readFloatField(node, "branchVariation", p.branchVariation);
    readFloatField(node, "childLengthScale", p.childLengthScale);
    readFloatField(node, "childWidthScale", p.childWidthScale);
    readFloatField(node, "childAmplitudeScale", p.childAmplitudeScale);
    readFloatField(node, "branchCurvatureVariation", p.branchCurvatureVariation);
    std::string profile;
    if (documentJsonReadString(node, "ridgeProfile", profile)) {
        if (profile == "sharp-crest" || profile == "sharpcrest")
            p.ridgeProfile = FibonacciRidgeProfile::SharpCrest;
        else if (profile == "broad-shoulder" || profile == "broadshoulder")
            p.ridgeProfile = FibonacciRidgeProfile::BroadShoulder;
        else if (profile == "gaussian")
            p.ridgeProfile = FibonacciRidgeProfile::Gaussian;
    } else {
        double value = 0.0;
        if (readNumber(node, "ridgeProfile", value)) {
            const int raw = static_cast<int>(std::llround(value));
            if (raw >= 0 && raw <= 2)
                p.ridgeProfile = static_cast<FibonacciRidgeProfile>(raw);
        }
    }
    readFloatField(node, "ridgeSharpness", p.ridgeSharpness);
    readFloatField(node, "ridgeShoulderWidth", p.ridgeShoulderWidth);
    readFloatField(node, "valleyDepth", p.valleyDepth);
    readFloatField(node, "valleyWidth", p.valleyWidth);
    readFloatField(node, "compositionSmoothing", p.compositionSmoothing);
    readFloatField(node, "maxHeightContribution", p.maxHeightContribution);
    readFloatField(node, "minimumFeatureWidth", p.minimumFeatureWidth);
    readIntField(node, "curveDetailLevel", p.curveDetailLevel);
    readFloatField(node, "columnSamplingResolution", p.columnSamplingResolution);
    readFloatField(node, "waterLevel", p.waterLevel);
    readFloatField(node, "flattenTargetOffset", p.flattenTargetOffset);
    readFloatField(node, "flattenBiomeScale", p.flattenBiomeScale);
    readFloatField(node, "flattenBiomeThreshold", p.flattenBiomeThreshold);
    readFloatField(node, "flattenBiomeBlend", p.flattenBiomeBlend);
    readFloatField(node, "flattenBiomeSeed", p.flattenBiomeSeed);
    readFloatField(node, "flattenEdgeSoftness", p.flattenEdgeSoftness);
    readFloatField(node, "biomeInfluence", p.biomeInfluence);
}

} // namespace

void OpenWorldTerrainSettings::readConfiguration(const geojson::Value& node) {
    if (!node.isObject()) return;
    std::string name;
    if (documentJsonReadString(node, "algorithm", name)) {
        algorithm = (name == "fibonacci-curves" || name == "fibonacci" ||
                     name == "fibonacci_curves")
                        ? OpenWorldTerrainAlgorithm::FibonacciCurves
                        : OpenWorldTerrainAlgorithm::ClassicFbm;
    }
    if (const geojson::Value* classic = node.find("classicFbm");
        classic && classic->isObject()) {
        readClassic(*classic, classicFbm);
    }
    if (const geojson::Value* fib = node.find("fibonacci");
        fib && fib->isObject()) {
        readFibonacci(*fib, fibonacci);
    }
    if (const geojson::Value* env = node.find("environmentField");
        env && env->isObject()) {
        environment.fromJson(*env);
    }
    if (const geojson::Value* veg = node.find("vegetationDensity");
        veg && veg->isObject()) {
        vegetationDensity.fromJson(*veg);
    }
    if (const geojson::Value* linear = node.find("linearFeatures");
        linear && linear->isObject()) {
        linearFeatures.fromJson(*linear);
    }
    if (const geojson::Value* hydro = node.find("hydrology");
        hydro && hydro->isObject()) {
        hydrology.fromJson(*hydro);
    }
    if (const geojson::Value* climateNode = node.find("climate");
        climateNode && climateNode->isObject()) {
        climate.fromJson(*climateNode);
    }
    if (const geojson::Value* erosionNode = node.find("erosion");
        erosionNode && erosionNode->isObject()) {
        erosion.fromJson(*erosionNode);
    }
    if (const geojson::Value* ecosystemNode = node.find("ecosystem");
        ecosystemNode && ecosystemNode->isObject()) {
        ecosystem.fromJson(*ecosystemNode);
    }
    if (const geojson::Value* ecologyNode = node.find("ecologicalEvolution");
        ecologyNode && ecologyNode->isObject()) {
        ecologicalEvolution.fromJson(*ecologyNode);
    }
    if (const geojson::Value* wildlifeNode = node.find("wildlife");
        wildlifeNode && wildlifeNode->isObject()) {
        wildlife.fromJson(*wildlifeNode);
    }
    if (const geojson::Value* insectNode = node.find("insectEcology");
        insectNode && insectNode->isObject()) {
        insectEcology.fromJson(*insectNode);
    }
    if (const geojson::Value* genesisNode = node.find("worldGenesis");
        genesisNode && genesisNode->isObject()) {
        worldGenesis.fromJson(*genesisNode);
    }
    if (const geojson::Value* surfaceNode = node.find("surfaceFormation");
        surfaceNode && surfaceNode->isObject()) {
        surfaceFormation.fromJson(*surfaceNode);
    }
    if (const geojson::Value* timeNode = node.find("geologicalTime");
        timeNode && timeNode->isObject()) {
        geologicalTime.fromJson(*timeNode);
    }
    if (const geojson::Value* hydroEvo = node.find("hydrologicalEvolution");
        hydroEvo && hydroEvo->isObject()) {
        hydrologicalEvolution.fromJson(*hydroEvo);
    }
    sanitize();
}

geojson::Value OpenWorldTerrainSettings::writeConfiguration() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setString(root, "algorithm", algorithmName(algorithm));
    geojson::Value classic;
    classic.type = geojson::Value::Type::Object;
    writeClassic(classicFbm, classic);
    documentJsonSetMember(root, "classicFbm", std::move(classic));
    geojson::Value fib;
    fib.type = geojson::Value::Type::Object;
    writeFibonacci(fibonacci, fib);
    documentJsonSetMember(root, "fibonacci", std::move(fib));
    documentJsonSetMember(root, "environmentField", environment.toJson());
    documentJsonSetMember(root, "vegetationDensity",
                          vegetationDensity.toJson());
    documentJsonSetMember(root, "linearFeatures",
                          linearFeatures.toJson());
    documentJsonSetMember(root, "hydrology", hydrology.toJson());
    documentJsonSetMember(root, "climate", climate.toJson());
    documentJsonSetMember(root, "erosion", erosion.toJson());
    documentJsonSetMember(root, "ecosystem", ecosystem.toJson());
    documentJsonSetMember(root, "ecologicalEvolution",
                          ecologicalEvolution.toJson());
    documentJsonSetMember(root, "wildlife", wildlife.toJson());
    documentJsonSetMember(root, "insectEcology", insectEcology.toJson());
    documentJsonSetMember(root, "worldGenesis", worldGenesis.toJson());
    documentJsonSetMember(root, "surfaceFormation", surfaceFormation.toJson());
    documentJsonSetMember(root, "geologicalTime", geologicalTime.toJson());
    documentJsonSetMember(root, "hydrologicalEvolution",
                          hydrologicalEvolution.toJson());
    return root;
}

WorldGenerationConfig OpenWorldTerrainSettings::toWorldGenerationConfig() const {
    WorldGenerationConfig config;
    config.genesis = worldGenesis;
    config.genesis.worldSizeMeters = OpenWorldTerrainConfig::kMapSize;
    config.algorithm = algorithm;
    config.classicFbm = classicFbm;
    config.fibonacci = fibonacci;
    config.environment = environment;
    config.vegetationDensity = vegetationDensity;
    config.linearFeatures = linearFeatures;
    config.hydrology = hydrology;
    config.climate = climate;
    config.erosion = erosion;
    config.surfaceFormation = surfaceFormation;
    config.geologicalTime = geologicalTime;
    config.hydrologicalEvolution = hydrologicalEvolution;
    config.ecosystem = ecosystem;
    config.ecologicalEvolution = ecologicalEvolution;
    config.wildlife = wildlife;
    config.insectEcology = insectEcology;
    config.bounds = BoundingBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    if (algorithm == OpenWorldTerrainAlgorithm::FibonacciCurves)
        config.waterLevelMeters = fibonacci.waterLevel;
    else
        config.waterLevelMeters = classicFbm.waterLevel;
    config.terrainTileSize = OpenWorldTerrainConfig::kTileSize;
    config.geologicalTime.waterLevelMeters = config.waterLevelMeters;
    config.sanitize();
    return config;
}
