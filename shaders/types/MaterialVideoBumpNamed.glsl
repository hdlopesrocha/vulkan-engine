#ifndef MATERIAL_VIDEO_BUMP_NAMED_GLSL
#define MATERIAL_VIDEO_BUMP_NAMED_GLSL

// Named view over the packed Material's Albus-derived video bump/carving
// fields (Video Textures widget). Decoded from Material.videoBumpParams0..3
// by materialVideoBumpNamed().
#include "../ssbo/Material.glsl"

struct MaterialVideoBumpNamed {
    bool videoBumpEnabled;
    int videoBumpExtraction;
    int videoBumpTransform;
    float videoBumpPower;
    float videoBumpSmoothstepEdge0;
    float videoBumpSmoothstepEdge1;
    float videoBumpThreshold;
    float videoBumpHeightOffset;
    float videoBumpLevelsMin;
    float videoBumpLevelsMax;
    float videoBumpContrast;
    float videoBumpStrength;
    float videoBumpWorldHeightScale;
    float videoBumpSpatialScale;
};

MaterialVideoBumpNamed materialVideoBumpNamed(Material m) {
    MaterialVideoBumpNamed n;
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

#endif // MATERIAL_VIDEO_BUMP_NAMED_GLSL
