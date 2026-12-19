#include "src/world/scenes/OpenWorldTerrainConfig.hpp"

OpenWorldSurface::Parameters OpenWorldTerrainConfig::terrainParameters() {
    OpenWorldSurface::Parameters parameters;
    parameters.amplitude = kTerrainAmplitude;
    parameters.frequency = kTerrainFrequency;
    parameters.offset = kTerrainOffset;
    parameters.octaves = kTerrainOctaves;
    parameters.gain = kTerrainGain;

    parameters.flattenOpenFields = true;
    parameters.waterLevel = kWaterLevel;
    parameters.flattenTargetOffset = kFlattenTargetOffset;
    parameters.flattenBiomeScale = kFlattenBiomeScale;
    parameters.flattenBiomeThreshold = kFlattenBiomeThreshold;
    parameters.flattenBiomeBlend = kFlattenBiomeBlend;

    parameters.ridgedMountains = true;
    parameters.ridgeAmplitude = kRidgeAmplitude;
    parameters.ridgeFrequency = kRidgeFrequency;
    parameters.ridgeOctaves = kRidgeOctaves;
    parameters.ridgeBiomeThreshold = kFlattenBiomeThreshold;
    parameters.ridgeBiomeBlend = kFlattenBiomeBlend;
    return parameters;
}

FibonacciTerrainParameters OpenWorldTerrainConfig::fibonacciParameters() {
    FibonacciTerrainParameters parameters;
    parameters.mapWidth = kMapSize;
    parameters.mapDepth = kMapSize;
    parameters.baseElevation = kTerrainOffset;
    parameters.waterLevel = kWaterLevel;
    parameters.flattenTargetOffset = kFlattenTargetOffset;
    parameters.flattenBiomeScale = kFlattenBiomeScale;
    parameters.flattenBiomeThreshold = kFlattenBiomeThreshold;
    parameters.flattenBiomeBlend = kFlattenBiomeBlend;
    parameters.columnSamplingResolution = kTileSize;
    return parameters;
}
