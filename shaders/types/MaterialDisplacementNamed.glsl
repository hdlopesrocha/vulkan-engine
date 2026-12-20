#ifndef MATERIAL_DISPLACEMENT_NAMED_GLSL
#define MATERIAL_DISPLACEMENT_NAMED_GLSL

// Named view over the packed Material's scalar true-displacement controls
// (amplitude/frequency/offset/strength/bounds/texture). Decoded from
// Material.displacementParams plus the reserved displacement bounds/texture
// slots by materialDisplacementNamed().
#include "../ssbo/Material.glsl"

struct MaterialDisplacementNamed {
    float displacementAmplitude;
    float displacementFrequency;
    float displacementOffset;
    float displacementStrength;
    float displacementBounds;   // 0 = use |amplitude| * strength
    int displacementTexture;    // -1 = material's own height layer
};

MaterialDisplacementNamed materialDisplacementNamed(Material m) {
    MaterialDisplacementNamed n;
    n.displacementAmplitude = m.displacementParams.x;
    n.displacementFrequency = m.displacementParams.y;
    n.displacementOffset = m.displacementParams.z;
    n.displacementStrength = m.displacementParams.w;
    // The two reserved floats keep the packed Material at one extra vec4:
    // tessLevelParams.w = displacement bounds (0 = auto),
    // layerParams.z      = displacement texture layer (-1 = material's own).
    n.displacementBounds = m.tessLevelParams.w;
    n.displacementTexture = int(m.layerParams.z + (m.layerParams.z >= 0.0 ? 0.5 : -0.5));
    return n;
}

#endif // MATERIAL_DISPLACEMENT_NAMED_GLSL
