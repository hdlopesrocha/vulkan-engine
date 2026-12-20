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
vec3 solidIndirectDiffuse(vec3 p, vec3 n, vec3 albedo, float ao) {
    if (ubo.diffuseGIEnabled == 0u) return vec3(0.0);
    if (max(max(albedo.r, albedo.g), albedo.b) <= 1.0e-4) return vec3(0.0);

    const int samples = clamp(int(ubo.diffuseGISamples), 1, RM_GI_MAX_SAMPLES);
    const int steps = clamp(int(ubo.diffuseGISteps), 8, RM_GI_MAX_STEPS);
    const float distance = max(ubo.diffuseGIDistance, 0.0);
    const float intensity = max(ubo.diffuseGIIntensity, 0.0);
    if (intensity <= 0.0 || distance <= 0.0) return vec3(0.0);

    vec3 nn = normalize(n);
    vec3 up = abs(nn.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, nn));
    vec3 bitangent = cross(nn, tangent);

    // Bias scaled like the shadow origin (and with the same 4x epsilon lift):
    // the primary hit can be accepted up to rmHitEpsilon() outside the
    // trilinear zero set, so a single-epsilon lift could still sample inside
    // and self-hit. Four hit-epsilons clear the accepted residual band.
    float hitEps = max(rmInheritedLodSize * 2.0e-3, 1.0e-4);
    float bias = max(hitEps * 4.0, fragDisplacementBound * 0.05);

    // Per-pixel rotation hides the low sample count as noise instead of bands.
    float rotation = fract(52.9829189 * fract(dot(gl_FragCoord.xy,
                                                  vec2(0.06711056, 0.00583715))));
    vec3 toSun = normalize(-ubo.lightDirection);
    vec3 sum = vec3(0.0);
    // GI belongs to the current visible solid layer. The layer weight bounds
    // the maximum pixel change if the whole bounce contribution is rejected.
    // This aggregate skip is not a ray-generation site, so it does not bump
    // the per-ray counters; each bounce ray performs the mandatory test inside
    // rmMarchIndirectRay.
    float giWeight = rmLayerRemainingT * rmShadeOpacity;
    const bool transportContribution = rmTransportContribution();
    const float transportContributionEps = transportContribution
        ? rmTransportContributionEpsilon() : 0.0;
    if (transportContribution && !isnan(giWeight) &&
        giWeight <= transportContributionEps) {
#ifndef OCTREE_NO_TRANSPORT_DEBUG
        if (rmTransportDebugActive()) ++rmTransportRejections;
#endif
        return vec3(0.0);
    }
    if (rvmEnabled()) {
        uint giW = rvmLoadWord(rvmPixelIndex());
        uint giMask = rvmWordMask(giW);
        if ((giMask & (1u << RV_CLASS_GI)) != 0u) return vec3(0.0);
        if (rmTransportRejectWeight(giWeight))
            return vec3(0.0);
    }
    // Both loop bounds are runtime values: the driver must not unroll the
    // samples x steps body into the already-large octree fragment.
    for (int i = 0; i < samples; ++i) {
        // Cosine-weighted direction: stratified sqrt(u1) radius, golden-angle
        // azimuth plus the per-pixel rotation.
        float u1 = (float(i) + 0.5) / float(samples);
        float u2 = fract(float(i) * 0.61803398875 + rotation);
        float r = sqrt(u1);
        float phi = 6.28318530718 * u2;
        vec3 dir = normalize(tangent * (r * cos(phi)) +
                             bitangent * (r * sin(phi)) +
                             nn * sqrt(max(1.0 - u1, 0.0)));

        vec3 origin = p + nn * bias + dir * (bias * 0.5);
        vec3 hitPos;
        uint hitNode;
        vec3 hitNormal;
        uint hitRootDummy = 0u;
        const bool staticHit = rmMarchIndirectRay(
            origin, dir, distance, steps, giWeight, RV_CLASS_GI, 0.0, true,
            false, hitPos, hitNode, hitRootDummy, hitNormal);
        const float staticT = staticHit ? dot(hitPos - origin, dir) : distance;
        const RmDynHit dynGi = rmDynamicIntersect(
            origin, dir, 0.0, staticT, 48, false);
        if (dynGi.hit && dynGi.t < staticT) {
            vec3 dn = normalize(dynGi.normal);
            if (dot(dn, dir) > 0.0) dn = -dn;
            vec3 dynAlb = rmDynamicAlbedoAt(dynGi.body,
                                            origin + dir * dynGi.t);
            float dNdl = max(dot(dn, toSun), 0.0);
            sum += dynAlb * (ubo.lightColor * dNdl + vec3(0.12, 0.12, 0.12));
            if (ubo.moonLight.directionEnabled.w > 0.5) {
                vec3 toMoon = -normalize(ubo.moonLight.directionEnabled.xyz);
                sum += dynAlb * ubo.moonLight.colorShadow.rgb *
                       max(dot(dn, toMoon), 0.0);
            }
            continue;
        }
        if (!staticHit) continue;
        int hitBrush = rmCachedBrush(hitNode);
        if (!brushIsValid(hitBrush)) continue;

        vec3 hn = (dot(hitNormal, hitNormal) > 1.0e-12)
            ? normalize(hitNormal) : vec3(0.0, 1.0, 0.0);
        if (dot(hn, dir) > 0.0) hn = -hn;

        vec3 hitAlbedo = rmIndirectAlbedo(hitNode, hitBrush, hitPos, hn);
        MaterialSurfaceNamed hitMat = materialSurfaceNamed(materials[brushBaseIndex(hitBrush)]);
        float ndl = max(dot(hn, toSun), 0.0);
        // Outgoing radiance of the bounced surface: sun diffuse + ambient.
        sum += hitAlbedo * (ubo.lightColor * ndl + vec3(hitMat.ambientFactor));
        if (ubo.moonLight.directionEnabled.w > 0.5) {
            vec3 toMoon = -normalize(ubo.moonLight.directionEnabled.xyz);
            float ndlMoon = max(dot(hn, toMoon), 0.0);
            sum += hitAlbedo * ubo.moonLight.colorShadow.rgb * ndlMoon;
        }
    }

    vec3 indirect = albedo * (sum / float(samples)) * intensity * clamp(ao, 0.0, 1.0);
    return min(indirect, vec3(4.0));
}
#endif // OCTREE_NO_DIFFUSE_GI

#endif // OCTREE_RAYMARCH_GI_GLSL
