// Common helper functions

#include "../types/MaterialMappingNamed.glsl"

// Sample height helper that respects per-material height interpretation
float sampleHeight(vec2 texCoords, int brushIndex) {
    vec2 tc = texCoords;
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertHeight) {
        tc.y = 1.0 - tc.y;
    }
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertWidth) {
        tc.x = 1.0 - tc.x;
    }
    float h = texture(heightArray, vec3(tc, float(brushLayer(brushIndex)))).r;
    return clamp(h, 0.0, 1.0);
}

// Explicit-LOD twin of sampleHeight(). The octree raymarch evaluates the
// tessellation displacement inside a divergent march loop, where implicit-LOD
// texture() has undefined derivatives; LOD 0 keeps the bump texel-exact.
float sampleHeightLod(vec2 texCoords, int brushIndex, float lod) {
    vec2 tc = texCoords;
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertHeight) {
        tc.y = 1.0 - tc.y;
    }
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertWidth) {
        tc.x = 1.0 - tc.x;
    }
    float h = textureLod(heightArray, vec3(tc, float(brushLayer(brushIndex))), lod).r;
    return clamp(h, 0.0, 1.0);
}

// Compute triplanar blend weights from a world normal using the global triplanar
// settings (threshold + exponent). Shared across materials so the abs + threshold
// + pow + normalize sequence runs only once per vertex/fragment.
vec3 computeTriplanarWeights(vec3 normal) {
    vec3 w = abs(normal);
    // apply threshold (dead-zone) and exponent (steepness)
    float t = ubo.triplanarThreshold; // threshold
    vec3 wt = max(vec3(0.0), w - vec3(t));
    float e = max(1.0, ubo.triplanarExponent);
    wt = pow(wt, vec3(e));
    float sum = wt.x + wt.y + wt.z + 1e-6;
    return wt / sum;
}

// Triplanar height sampling with precomputed blend weights (and the world normal
// used only for projection sign selection). `scale` is the per-vertex UV scale
// (Vertex::texCoord, painted by the scene's TextureCoordPainter).
float sampleHeightTriplanarW(vec3 worldPos, vec3 normal, vec3 w, int brushIndex, vec2 scale) {
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertHeight) {
        scale.y = -scale.y;
    }
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertWidth) {
        scale.x = -scale.x;
    }

    float hX = 0.0;
    float hY = 0.0;
    float hZ = 0.0;

    // UV math must match computeTriplanarUVs() in triplanar.glsl so height and albedo align
    if (w.x > 0.0) {
        vec2 uvX = (normal.x >= 0.0) ? vec2(-worldPos.z, -worldPos.y) : vec2(worldPos.z, -worldPos.y);
        hX = texture(heightArray, vec3(uvX * scale, float(brushLayer(brushIndex)))).r;
    }

    if (w.y > 0.0) {
        vec2 uvY = (normal.y >= 0.0) ? vec2(worldPos.x, worldPos.z) : vec2(worldPos.x, -worldPos.z);
        hY = texture(heightArray, vec3(uvY * scale, float(brushLayer(brushIndex)))).r;
    }

    if (w.z > 0.0) {
        vec2 uvZ = (normal.z >= 0.0) ? vec2(worldPos.x, -worldPos.y) : vec2(-worldPos.x, -worldPos.y);
        hZ = texture(heightArray, vec3(uvZ * scale, float(brushLayer(brushIndex)))).r;
    }

    float h = hX * w.x + hY * w.y + hZ * w.z;
    return clamp(h, 0.0, 1.0);
}

// Triplanar height sampling: blend height from world-space projected UVs.
// Convenience wrapper that computes the blend weights from the world normal.
float sampleHeightTriplanar(vec3 worldPos, vec3 normal, int brushIndex, vec2 scale) {
    return sampleHeightTriplanarW(worldPos, normal, computeTriplanarWeights(normal), brushIndex, scale);
}

// Explicit-LOD twin of sampleHeightTriplanarW() for non-uniform control flow
// (the octree raymarch bump). Identical UV math and weight blend; only the
// texture fetch differs.
float sampleHeightTriplanarWLod(vec3 worldPos, vec3 normal, vec3 w, int brushIndex, vec2 scale, float lod) {
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertHeight) {
        scale.y = -scale.y;
    }
    if (materialMappingNamed(materials[brushBaseIndex(brushIndex)]).invertWidth) {
        scale.x = -scale.x;
    }

    float hX = 0.0;
    float hY = 0.0;
    float hZ = 0.0;

    if (w.x > 0.0) {
        vec2 uvX = (normal.x >= 0.0) ? vec2(-worldPos.z, -worldPos.y) : vec2(worldPos.z, -worldPos.y);
        hX = textureLod(heightArray, vec3(uvX * scale, float(brushLayer(brushIndex))), lod).r;
    }
    if (w.y > 0.0) {
        vec2 uvY = (normal.y >= 0.0) ? vec2(worldPos.x, worldPos.z) : vec2(worldPos.x, -worldPos.z);
        hY = textureLod(heightArray, vec3(uvY * scale, float(brushLayer(brushIndex))), lod).r;
    }
    if (w.z > 0.0) {
        vec2 uvZ = (normal.z >= 0.0) ? vec2(worldPos.x, -worldPos.y) : vec2(-worldPos.x, -worldPos.y);
        hZ = textureLod(heightArray, vec3(uvZ * scale, float(brushLayer(brushIndex))), lod).r;
    }

    float h = hX * w.x + hY * w.y + hZ * w.z;
    return clamp(h, 0.0, 1.0);
}

// Cheap horizon/zenith environment gradient along a direction. Shared by the
// solid and water shading paths (reflection misses and refraction fallback).
vec3 proceduralSkyGradient(vec3 dir, vec3 horizon, vec3 zenith, float exponent) {
    float h = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    return mix(horizon, zenith, pow(h, max(exponent, 0.01)));
}
