#ifndef OCTREE_RAYMARCH_AO_GLSL
#define OCTREE_RAYMARCH_AO_GLSL

// SDF displacement ambient occlusion operation for a marched solid hit.
#include "RaymarchPrelude.glsl"
#include "RaymarchField.glsl"
#include "RaymarchHitRing.glsl"

// SDF ambient occlusion of the displaced surface. Four hemisphere probes on a
// rotated tangent basis sample the SAME field the camera march uses; a probe
// that lands close to or inside the surface contributes occlusion. A plane
// (field ~= distance) contributes nothing because the probe threshold is
// below the geometric distance along a tilted ray, so only real displaced
// overhangs / peaks darken the crevices. This is multiplied with the material
// AO texture; it is not a replacement for it.
float rmSdfAO(uint rootNode, uint hitNode, vec3 p, vec3 n, int material,
              float radius) {
    if (ubo.ambientOcclusionEnabled == 0u || ubo.displacementAOEnabled == 0u ||
        !rmFieldDisplacementActive(material) || !(radius > 0.0)) return 1.0;

    vec3 up = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(up, n));
    vec3 b = cross(n, t);

    float occ = 0.0;
    float thresh = radius * 0.35;
    for (int i = 0; i < 4; ++i) {
        float ang = (float(i) + 0.5) * 1.57079632679;
        vec3 dir = normalize(n * 0.8 +
                             (cos(ang) * t + sin(ang) * b) * 0.6);
        vec3 q = p + dir * radius;
        bool nonSurface;
        uint id = rmFindNodeFromStack(rootNode, hitNode, q, nonSurface);
        if (id == RM_INVALID_NODE || nonSurface) continue;
        int probeMat = rmRingMaterial(id);
        float bBase, bMax;
        float f = rmField(id, q, probeMat, false, bBase, bMax);
        if (!rmIsFinite(f)) continue;
        float o = clamp((thresh - f) / thresh, 0.0, 1.0);
        occ += o * o;
    }
    return clamp(1.0 - 0.5 * occ, 0.0, 1.0);
}

#endif // RAYMARCHAO_GLSL
