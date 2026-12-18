
#include "../ssbo/Material.glsl"
#include "../types/MaterialNamed.glsl"
#include "../ubo/SkyUniform.glsl"
#include "../ubo/UniformObject.glsl"
#include "../ssbo/WaterParams.glsl"
#include "../types/WaterParamsNamed.glsl"
#include "../ubo/WaterRenderUBO.glsl"
// UBO layout must match the CPU-side UniformObject (std140-like):
// mat4 viewProjection; vec4 viewPos; vec4 lightDir; vec4 lightColor;
// Canonical scene UBO (set=0 binding=0): the shared struct IS the block
// layout — no packed/named-view split.
layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};


layout(std430, set = 0, binding = 5) readonly buffer Materials {
    Material materials[];
};

#include "BrushMap.glsl"
// Scene-wide procedural material profile table (set 0 binding 45).
#include "../ssbo/ProceduralMaterialTable.glsl"
// Procedural Texture Lab composition table (set 0 binding 46).
#include "../ssbo/ProceduralLabTable.glsl"


MaterialNamed materialNamed(Material m) {
    MaterialNamed n;
    n.skipEnvMap = m.materialFlags.x > 0.5;
    n.ambientFactor = m.materialFlags.z;
    n.mappingEnabled = m.mappingParams.x > 0.5;
    n.tessLevel = m.mappingParams.y;
    n.invertHeight = m.mappingParams.z > 0.5;
    n.tessHeightScale = m.mappingParams.w;
    n.specularStrength = m.specularParams.x;
    n.shininess = m.specularParams.y;
    n.bumpMixScale = m.specularParams.z;
    n.bumpMixBias = m.specularParams.w;
    n.flipNormalY = m.normalParams.x > 0.5;
    n.swapNormalXZ = m.normalParams.y > 0.5;
    n.invertWidth = m.normalParams.z > 0.5;
    n.surfaceMappingMode = int(m.normalParams.w + 0.5);
    n.minLevel = m.tessLevelParams.x;
    n.maxLevel = m.tessLevelParams.y;
    n.reflectionStrength = m.tessLevelParams.z;
    n.roughnessFactor = m.roughnessAOParams.x;
    n.aoFactor = m.roughnessAOParams.y;
    n.useAO = m.roughnessAOParams.z > 0.5;
    n.bumpMixTransition = m.roughnessAOParams.w;
    n.kind = int(m.layerParams.x + 0.5);
    n.textureIndex = int(m.layerParams.y + (m.layerParams.y >= 0.0 ? 0.5 : -0.5));
    n.blendMode = int(m.layerParams.w + 0.5);
    n.mappingOrigin = m.mappingOrigin;
    n.displacementAmplitude = m.displacementParams.x;
    n.displacementFrequency = m.displacementParams.y;
    n.displacementOffset = m.displacementParams.z;
    n.displacementStrength = m.displacementParams.w;
    // The two reserved floats keep the packed Material at one extra vec4:
    // tessLevelParams.w = displacement bounds (0 = auto),
    // layerParams.z      = displacement texture layer (-1 = material's own).
    n.displacementBounds = m.tessLevelParams.w;
    n.displacementTexture = int(m.layerParams.z + (m.layerParams.z >= 0.0 ? 0.5 : -0.5));
    n.displacementPattern = int(m.patternParams.x + 0.5);
    n.voronoiGeometric = m.materialFlags.y > 0.5;
    n.displacementPatternOperation = int(m.materialFlags.w + 0.5);
    n.displacementPatternDisplacement = m.patternParams.y;
    n.displacementPatternRepeat = m.patternParams.z;
    n.displacementSegmentTime = m.patternParams.w;
    n.displacementSegmentVelocity = m.segmentParams.xyz;
    n.displacementSegmentIntensity = m.segmentParams.w;
    n.displacementPatternRadius = m.patternShapeParams.x;
    n.displacementPatternHeight = m.patternShapeParams.y;
    n.displacementPatternTopRadius = m.patternShapeParams.z;
    n.displacementPatternVariation = m.patternShapeParams.w;
    n.displacementPatternAxis = m.patternOrientationParams.xyz;
    n.displacementPatternAxisMode = int(m.patternOrientationParams.w + 0.5);
    n.displacementPatternCaps = m.patternOptionsParams.x > 0.5;
    n.displacementPatternTarget = int(m.patternBlendParams.x + 0.5);
    n.displacementPatternBlend = m.patternBlendParams.y;
    n.displacementPatternBlendEasing = m.patternBlendParams.z;
    n.displacementPatternBlendRamp = m.patternBlendParams.w;
    n.displacementPatternBlendRampOffset = m.patternOptionsParams.y;
    n.displacementPatternBlendRampLength = m.patternOptionsParams.z;
    n.displacementPatternTargetRadius = m.patternTargetShapeParams.x;
    n.displacementPatternTargetHeight = m.patternTargetShapeParams.y;
    n.displacementPatternTargetTopRadius = m.patternTargetShapeParams.z;
    // Reserved patternOptionsParams.w / patternTargetShapeParams.w carry the
    // CPU-precomputed conservative secondary SDF / displacement bounds.
    n.patternDisplacementLip = max(m.patternOptionsParams.w, 1.0e-4);
    n.secondaryCsgLip = max(m.patternTargetShapeParams.w, 1.0e-4);
    // Video bump/carving: ids match VideoBumpExtractionMode and
    // VideoBumpTransform; metres for worldHeightScale/spatialScale.
    n.videoBumpEnabled = m.videoBumpParams0.x > 0.5;
    n.videoBumpExtraction = int(m.videoBumpParams0.y + 0.5);
    n.videoBumpTransform = int(m.videoBumpParams0.z + 0.5);
    n.videoBumpPower = m.videoBumpParams0.w;
    n.videoBumpSmoothstepEdge0 = m.videoBumpParams1.x;
    n.videoBumpSmoothstepEdge1 = m.videoBumpParams1.y;
    n.videoBumpThreshold = m.videoBumpParams1.z;
    n.videoBumpHeightOffset = m.videoBumpParams1.w;
    n.videoBumpLevelsMin = m.videoBumpParams2.x;
    n.videoBumpLevelsMax = m.videoBumpParams2.y;
    n.videoBumpContrast = m.videoBumpParams2.z;
    n.videoBumpStrength = m.videoBumpParams2.w;
    n.videoBumpWorldHeightScale = m.videoBumpParams3.x;
    n.videoBumpSpatialScale = m.videoBumpParams3.y;
    return n;
}

// Per-draw model matrices for indirect rendering
// Models SSBO removed — shaders use identity models

// Dedicated UBO for skysphere parameters. Bound separately so sky shaders
// can read a small, focused uniform block instead of the large scene UBO.
// The cloud block extends the same UBO (no new descriptor binding).
// Canonical sky/cloud block (set=0 binding=6): the shared struct IS the
// block layout — no packed/named-view split.
layout(std140, set = 0, binding = 6) uniform SkyUBOBlock {
    SkyUniform sky;
};

// Canonical water render block (set=0 binding=10): the shared struct IS the
// block layout — no packed/named-view split.
layout(std140, set = 0, binding = 10) uniform WaterRenderBlock {
    WaterRenderUBO waterRenderUBO;
};



layout(std430, set = 0, binding = 7) readonly buffer WaterParamsBlock {
    WaterParams waterParams[];
};

// waterParamsNamed() lives with WaterParamsNamed (src/core/types/WaterParamsNamed.glsl)
// so stages that cannot include this file can still decode the packed block.
