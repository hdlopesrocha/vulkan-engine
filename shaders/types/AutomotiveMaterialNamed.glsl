#ifndef AUTOMOTIVE_MATERIAL_NAMED_GLSL
#define AUTOMOTIVE_MATERIAL_NAMED_GLSL

// Automotive material range reserved in the scene Material table
// (mirrors src/geometry/materials/SceneMaterialTable.hpp).
//   287..291  static studio surface slots (floor/cyclorama/plinth)
//   292..547  dynamic vehicle material slots (up to 256 per stamped scene)
const int AUTOMOTIVE_MATERIAL_BASE = 287;
const int AUTOMOTIVE_MATERIAL_END = 548;

bool isAutomotiveMaterialBase(int base) {
    return base >= AUTOMOTIVE_MATERIAL_BASE && base < AUTOMOTIVE_MATERIAL_END;
}

// Named view over the four appended vec4 blocks of Material. The values are
// authored per material slot (VehicleMaterial -> CPU -> Material SSBO); the
// octree node stores only the material index, so no per-node duplication.
struct AutomotiveMaterial {
    vec3 albedo;
    float metallic;
    float roughness;
    float clearcoat;
    float clearcoatRoughness;
    float f0;
    float transmission;
    float opacity;
    float thickness;
    float microVariation;
    vec3 emission;
    float emissionIntensity;
};

AutomotiveMaterial decodeAutomotiveMaterial(Material m) {
    AutomotiveMaterial a;
    // Automotive slots reuse the videoBumpParams block of the unchanged
    // 320-byte Material record (see MaterialManager::toGPU).
    a.albedo = clamp(m.videoBumpParams0.rgb, 0.0, 1.0);
    a.metallic = clamp(m.videoBumpParams0.a, 0.0, 1.0);
    a.roughness = clamp(m.videoBumpParams1.x, 0.02, 1.0);
    a.clearcoat = clamp(m.videoBumpParams1.y, 0.0, 1.0);
    a.clearcoatRoughness = clamp(m.videoBumpParams1.z, 0.02, 1.0);
    a.f0 = clamp(m.videoBumpParams1.w, 0.0, 0.16);
    a.transmission = clamp(m.videoBumpParams2.x, 0.0, 1.0);
    a.opacity = clamp(m.videoBumpParams2.y, 0.05, 1.0);
    a.thickness = max(m.videoBumpParams2.z, 0.0);
    a.microVariation = clamp(m.videoBumpParams2.w, 0.0, 1.0);
    a.emission = max(m.videoBumpParams3.rgb, vec3(0.0));
    a.emissionIntensity = max(m.videoBumpParams3.a, 0.0);
    return a;
}

#endif // AUTOMOTIVE_MATERIAL_NAMED_GLSL
