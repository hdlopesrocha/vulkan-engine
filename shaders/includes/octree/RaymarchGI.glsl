#ifndef OCTREE_RAYMARCH_GI_GLSL
#define OCTREE_RAYMARCH_GI_GLSL

// One-bounce diffuse GI operation.
#include "RaymarchCompactTrace.glsl"

#ifndef OCTREE_NO_DIFFUSE_GI
// Cheap albedo fetch for a bounce hit. GI is indirect light: it does not need
// the hit ring / displacement reconstruction the primary path performs, but
// it does need the same mapping mode and per-node UV scale so the bounce
// colour follows the authored texture instead of a flat material colour.
vec3 rmIndirectAlbedo(uint node, int material, vec3 p, vec3 n) {
    if (!brushIsValid(material)) return vec3(0.0);
    int texType = int(rmNodes[node].hsv0.w + 0.5);
    vec2 uvScale = rmNodes[node].hsv1.xy;
    if (mappingUsesTriplanar(texType)) {
        const uint mode = surfaceMappingModeForMaterial(material);
        if (surfaceMappingModeSelected(mode)) {
            SurfaceMappingResult sm =
                surfaceMappingEvaluatePoint(p, n, mode);
            if (sm.valid > 0.5)
                return computeSurfaceMappedAlbedo(material, sm.uv * uvScale);
        }
    }
    vec2 uvX, uvY, uvZ;
    vec3 weights;
    computeMaterialUVs(texType, material, p, n, uvScale,
                       ubo.triplanarThreshold, ubo.triplanarExponent,
                       uvX, uvY, uvZ, weights);
    // computeTriplanarAlbedoUVs also consumes the one-hot weights of the
    // single-projection / Angular / Custom mapping modes.
    return computeTriplanarAlbedoUVs(weights, material, uvX, uvY, uvZ);
}

// Cosine-weighted hemisphere marching: the estimator for
//   L_o = (albedo / pi) * integral L_i * cos(theta) dOmega
// reduces to albedo * mean(L_i) because the sample pdf is cos(theta)/pi.
// A bounced surface is shaded with its albedo, the direct sun term (no shadow
// ray: a GI ray must not recurse into another secondary march) and its
// ambient factor. Misses return no bounce: the sky ambient is already part of
// the primary shading, so adding it here would double count it.
struct RmGiState {
    bool enabled;
    int samples;
    int steps;
    float distance;
    float intensity;
    float weight;
    float bias;
    float rotation;
    vec3 p;
    vec3 n;
    vec3 tangent;
    vec3 bitangent;
    vec3 toSun;
    vec3 albedo;
    float ao;
    vec3 sum;
};

RmGiState rmGiInit(vec3 p, vec3 n, vec3 albedo, float ao) {
    RmGiState g;
    g.enabled = false;
    g.samples = 0; g.steps = 0; g.distance = 0.0; g.intensity = 0.0;
    g.weight = 0.0; g.bias = 0.0; g.rotation = 0.0;
    g.p = p; g.n = n; g.tangent = vec3(1.0, 0.0, 0.0);
    g.bitangent = vec3(0.0, 0.0, 1.0); g.toSun = vec3(0.0, 1.0, 0.0);
    g.albedo = albedo; g.ao = ao; g.sum = vec3(0.0);
    if (ubo.diffuseGIEnabled == 0u) return g;
    if (max(max(albedo.r, albedo.g), albedo.b) <= 1.0e-4) return g;
    const int samples = clamp(int(ubo.diffuseGISamples), 1, RM_GI_MAX_SAMPLES);
    const int steps = clamp(int(ubo.diffuseGISteps), 8, RM_GI_MAX_STEPS);
    const float distance = max(ubo.diffuseGIDistance, 0.0);
    const float intensity = max(ubo.diffuseGIIntensity, 0.0);
    if (intensity <= 0.0 || distance <= 0.0) return g;
    vec3 nn = normalize(n);
    vec3 up = abs(nn.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    g.n = nn;
    g.tangent = normalize(cross(up, nn));
    g.bitangent = cross(nn, g.tangent);
    float hitEps = max(rmInheritedLodSize * 2.0e-3, 1.0e-4);
    g.bias = max(hitEps * 4.0, fragDisplacementBound * 0.05);
    g.rotation = fract(52.9829189 * fract(dot(gl_FragCoord.xy,
                                                vec2(0.06711056, 0.00583715))));
    g.toSun = normalize(-ubo.lightDirection);
    const float giWeight = rmLayerRemainingT * rmShadeOpacity;
    const bool transportContribution = rmTransportContribution();
    const float transportContributionEps = transportContribution
        ? rmTransportContributionEpsilon() : 0.0;
    if (transportContribution && !isnan(giWeight) &&
        giWeight <= transportContributionEps) {
#ifndef OCTREE_NO_TRANSPORT_DEBUG
        if (rmTransportDebugActive()) ++rmTransportRejections;
#endif
        return g;
    }
    if (rvmEnabled()) {
        uint giW = rvmLoadWord(rvmPixelIndex());
        uint giMask = rvmWordMask(giW);
        if ((giMask & (1u << RV_CLASS_GI)) != 0u) return g;
        if (rmTransportRejectWeight(giWeight)) return g;
    }
    g.enabled = true;
    g.samples = samples;
    g.steps = steps;
    g.distance = distance;
    g.intensity = intensity;
    g.weight = giWeight;
    return g;
}

void rmGiSampleRay(inout RmGiState g, int i, out vec3 origin, out vec3 dir) {
    float u1 = (float(i) + 0.5) / float(g.samples);
    float u2 = fract(float(i) * 0.61803398875 + g.rotation);
    float r = sqrt(u1);
    float phi = 6.28318530718 * u2;
    dir = normalize(g.tangent * (r * cos(phi)) +
                    g.bitangent * (r * sin(phi)) +
                    g.n * sqrt(max(1.0 - u1, 0.0)));
    origin = g.p + g.n * g.bias + dir * (g.bias * 0.5);
}

void rmGiAccumulate(inout RmGiState g, vec3 origin, vec3 dir,
                    bool staticHit, vec3 hitPos, uint hitNode, vec3 hitNormal) {
    const float staticT = staticHit ? dot(hitPos - origin, dir) : g.distance;
    const RmDynHit dynGi = rmDynamicIntersect(
        origin, dir, 0.0, staticT, 48, false);
    if (dynGi.hit && dynGi.t < staticT) {
        vec3 dn = normalize(dynGi.normal);
        if (dot(dn, dir) > 0.0) dn = -dn;
        vec3 dynAlb = rmDynamicAlbedoAt(dynGi.body,
                                        origin + dir * dynGi.t);
        float dNdl = max(dot(dn, g.toSun), 0.0);
        g.sum += dynAlb * (ubo.lightColor * dNdl + vec3(0.12, 0.12, 0.12));
        if (ubo.moonLight.directionEnabled.w > 0.5) {
            vec3 toMoon = -normalize(ubo.moonLight.directionEnabled.xyz);
            g.sum += dynAlb * ubo.moonLight.colorShadow.rgb *
                     max(dot(dn, toMoon), 0.0);
        }
        return;
    }
    if (!staticHit) return;
    int hitBrush = rmCachedBrush(hitNode);
    if (!brushIsValid(hitBrush)) return;
    vec3 hn = (dot(hitNormal, hitNormal) > 1.0e-12)
        ? normalize(hitNormal) : vec3(0.0, 1.0, 0.0);
    if (dot(hn, dir) > 0.0) hn = -hn;
    vec3 hitAlbedo = rmIndirectAlbedo(hitNode, hitBrush, hitPos, hn);
    MaterialSurfaceNamed hitMat = materialSurfaceNamed(materials[brushBaseIndex(hitBrush)]);
    float ndl = max(dot(hn, g.toSun), 0.0);
    g.sum += hitAlbedo * (ubo.lightColor * ndl + vec3(hitMat.ambientFactor));
    if (ubo.moonLight.directionEnabled.w > 0.5) {
        vec3 toMoon = -normalize(ubo.moonLight.directionEnabled.xyz);
        float ndlMoon = max(dot(hn, toMoon), 0.0);
        g.sum += hitAlbedo * ubo.moonLight.colorShadow.rgb * ndlMoon;
    }
}

vec3 rmGiFinish(RmGiState g) {
    if (!g.enabled || g.samples <= 0) return vec3(0.0);
    vec3 indirect = g.albedo * (g.sum / float(g.samples)) *
                    g.intensity * clamp(g.ao, 0.0, 1.0);
    return min(indirect, vec3(4.0));
}

#endif // OCTREE_NO_DIFFUSE_GI

#endif // OCTREE_RAYMARCH_GI_GLSL
