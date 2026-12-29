#include "src/world/worldgen/WorldGenerationConfig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/core/io/DocumentJson.hpp"

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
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

void writeClassic(const OpenWorldSurface::Parameters& p,
                  geojson::Value& out) {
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

void writeFibonacci(const FibonacciTerrainParameters& p,
                    geojson::Value& out) {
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

} // namespace

void WorldGenerationConfig::sanitize() {
    genesis.sanitize();
    const int algo = static_cast<int>(algorithm);
    if (algo != static_cast<int>(OpenWorldTerrainAlgorithm::ClassicFbm) &&
        algo != static_cast<int>(OpenWorldTerrainAlgorithm::FibonacciCurves)) {
        algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    }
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
    geologicalTime.sanitize();
    hydrologicalEvolution.sanitize();
    surfaceFormation.sanitize();
    ecosystem.sanitize();
    ecologicalEvolution.sanitize();
    wildlife.sanitize();
    insectEcology.sanitize();
    waterLevelMeters = clampFinite(waterLevelMeters, 0.0f, -512.0f, 512.0f);
    terrainTileSize = clampFinite(terrainTileSize, 16.0f, 1.0f, 128.0f);
}

geojson::Value WorldGenerationConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    documentJsonSetMember(root, "worldGenesis", genesis.toJson());
    setString(root, "algorithm",
              algorithm == OpenWorldTerrainAlgorithm::FibonacciCurves
                  ? "fibonacci-curves"
                  : "classic-fbm");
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
    documentJsonSetMember(root, "linearFeatures", linearFeatures.toJson());
    documentJsonSetMember(root, "hydrology", hydrology.toJson());
    documentJsonSetMember(root, "climate", climate.toJson());
    documentJsonSetMember(root, "erosion", erosion.toJson());
    documentJsonSetMember(root, "geologicalTime", geologicalTime.toJson());
    documentJsonSetMember(root, "hydrologicalEvolution",
                          hydrologicalEvolution.toJson());
    documentJsonSetMember(root, "surfaceFormation", surfaceFormation.toJson());
    documentJsonSetMember(root, "ecosystem", ecosystem.toJson());
    documentJsonSetMember(root, "ecologicalEvolution",
                          ecologicalEvolution.toJson());
    documentJsonSetMember(root, "wildlife", wildlife.toJson());
    documentJsonSetMember(root, "insectEcology", insectEcology.toJson());
    geojson::Value boundsValue;
    boundsValue.type = geojson::Value::Type::Object;
    setNumber(boundsValue, "minX", bounds.getMin().x);
    setNumber(boundsValue, "minY", bounds.getMin().y);
    setNumber(boundsValue, "minZ", bounds.getMin().z);
    setNumber(boundsValue, "maxX", bounds.getMax().x);
    setNumber(boundsValue, "maxY", bounds.getMax().y);
    setNumber(boundsValue, "maxZ", bounds.getMax().z);
    documentJsonSetMember(root, "bounds", std::move(boundsValue));
    setNumber(root, "waterLevelMeters", waterLevelMeters);
    setNumber(root, "terrainTileSize", terrainTileSize);
    return root;
}
