#ifndef MATERIAL_SURFACE_NAMED_GLSL
#define MATERIAL_SURFACE_NAMED_GLSL

// Named view over the packed Material's surface-shading, layer and blending
// fields (flags, specular, bump-mix, roughness/AO, reflection strength and
// material kind/layer/blend mode). Decoded by materialSurfaceNamed().
#include "../ssbo/Material.glsl"

struct MaterialSurfaceNamed {
    bool skipEnvMap;
    float ambientFactor;
    float specularStrength;
    float shininess;
    float bumpMixScale;       // per-texture height scale for bump-driven mixing
    float bumpMixBias;        // per-texture height bias
    float bumpMixTransition;  // per-texture transition width
    float reflectionStrength;
    float roughnessFactor;
    float aoFactor;
    bool useAO;
    // Material kind (0 = texture, 1 = video, 2 = water, 3 = foliage), texture
    // layer/slot (-1 = the material's own layer) and blend mode (0 = normal,
    // 1..19 = shader blend modes). The coordinate technique is per vertex
    // (Vertex::textureType).
    int kind;
    int textureIndex;
    int blendMode;
    float surfaceOpacity;
};

MaterialSurfaceNamed materialSurfaceNamed(Material m) {
    MaterialSurfaceNamed n;
    n.skipEnvMap = m.materialFlags.x > 0.5;
    n.ambientFactor = m.materialFlags.z;
    n.specularStrength = m.specularParams.x;
    n.shininess = m.specularParams.y;
    n.bumpMixScale = m.specularParams.z;
    n.bumpMixBias = m.specularParams.w;
    n.bumpMixTransition = m.roughnessAOParams.w;
    n.reflectionStrength = m.tessLevelParams.z;
    n.roughnessFactor = m.roughnessAOParams.x;
    n.aoFactor = m.roughnessAOParams.y;
    n.useAO = m.roughnessAOParams.z > 0.5;
    n.kind = int(m.layerParams.x + 0.5);
    n.textureIndex = int(m.layerParams.y + (m.layerParams.y >= 0.0 ? 0.5 : -0.5));
    n.blendMode = int(m.layerParams.w + 0.5);
    // videoBumpParams3.z carries the per-material coverage multiplier
    // (0 = transparent, 1 = opaque); legacy zeroed buffers decode to 0, so
    // treat an exact zero as opaque unless explicitly authored below 0.001.
    n.surfaceOpacity = m.videoBumpParams3.z <= 0.0 ? 1.0 : clamp(m.videoBumpParams3.z, 0.0, 1.0);
    return n;
}

#endif // MATERIAL_SURFACE_NAMED_GLSL
