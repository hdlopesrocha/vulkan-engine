#ifndef MATERIAL_MAPPING_NAMED_GLSL
#define MATERIAL_MAPPING_NAMED_GLSL

// Named view over the packed Material's coordinate-mapping, projection and
// tessellation fields. Decoded from Material.mappingParams/normalParams/
// mappingOrigin/tessLevelParams.xy by materialMappingNamed().
#include "../ssbo/Material.glsl"

struct MaterialMappingNamed {
    bool mappingEnabled;
    float tessLevel;
    bool invertHeight;
    float tessHeightScale;
    bool flipNormalY;
    bool swapNormalXZ;
    bool invertWidth;
    // Per-material surface mapping selector: 0 = Triplanar, 1 = SDF
    // Surface-Following, 2 = Smoothed Geodesic Splines.
    int surfaceMappingMode;
    vec4 mappingOrigin;
    float minLevel;
    float maxLevel;
};

MaterialMappingNamed materialMappingNamed(Material m) {
    MaterialMappingNamed n;
    n.mappingEnabled = m.mappingParams.x > 0.5;
    n.tessLevel = m.mappingParams.y;
    n.invertHeight = m.mappingParams.z > 0.5;
    n.tessHeightScale = m.mappingParams.w;
    n.flipNormalY = m.normalParams.x > 0.5;
    n.swapNormalXZ = m.normalParams.y > 0.5;
    n.invertWidth = m.normalParams.z > 0.5;
    n.surfaceMappingMode = int(m.normalParams.w + 0.5);
    n.mappingOrigin = m.mappingOrigin;
    n.minLevel = m.tessLevelParams.x;
    n.maxLevel = m.tessLevelParams.y;
    return n;
}

#endif // MATERIAL_MAPPING_NAMED_GLSL
