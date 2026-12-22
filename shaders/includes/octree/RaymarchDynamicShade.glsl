#ifndef OCTREE_RAYMARCH_DYNAMIC_SHADE_GLSL
#define OCTREE_RAYMARCH_DYNAMIC_SHADE_GLSL

#include "../lighting/SceneLighting.glsl"

// Shading for dynamic SDF bodies (brick wall/fragments, projectile sphere,
// debris). Shares the scene UBO lights and the octree SDF shadow march: the
// solidShadowTraceRange call inside the lighting loop also adds dynamic SDF
// occlusion, so fragments cast shadows on the octree floor, on each other and
// receive them from the rest of the scene. The metal projectile traces a
// secondary dynamic-SDF reflection ray before falling back to the procedural
// sky environment.

vec3 rmShadeDynamicHit(vec3 hitPos, vec3 normal, uint bodyIndex, int material,
                       vec3 rd) {
    if (bodyIndex >= min(rmDynParams.x, 512u)) return vec3(0.05, 0.05, 0.05);
    DynamicSdfBody body = rmDynBodies[bodyIndex];
    const uint type = body.meta.w;
    vec3 N = (dot(normal, normal) > 1.0e-12) ? normalize(normal)
                                             : vec3(0.0, 1.0, 0.0);
    if (dot(N, rd) > 0.0) N = -N;
    vec3 V = normalize(ubo.viewPosition - hitPos);
    vec3 albedo = rmDynamicAlbedoAt(bodyIndex, hitPos);
    float roughness = 0.82;
    float metallic = 0.0;
    float specStrength = 0.05;
    float envStrength = 0.04;
    bool castShadow = true;
    bool dustLike = false;

    if (type == RM_DYN_SPHERE) {
        albedo = vec3(0.34, 0.36, 0.40);
        roughness = 0.22;
        metallic = 0.88;
        specStrength = 0.95;
        envStrength = 0.82;
    } else if (type == RM_DYN_DUST) {
        dustLike = true;
        roughness = 1.0;
        specStrength = 0.0;
        envStrength = 0.0;
        castShadow = false;
    } else if (type == RM_DYN_CHIP) {
        roughness = 0.9;
        specStrength = 0.03;
        envStrength = 0.02;
    } else if (type == RM_DYN_BOX) {
        roughness = 0.85;
        specStrength = 0.04;
        envStrength = 0.04;
    } else if (type == RM_DYN_CAPSULE || type == RM_DYN_ELLIPSOID) {
        const uint style = body.meta.z;
        if (style == RM_CHAR_STYLE_SKIN) {
            // Subtle deterministic skin tone variation plus broad soft sheen;
            // the geometric detail stays analytic SDF without extra octree data.
            vec3 local = rmDynRotateInv(body.rot, hitPos - body.posType.xyz);
            float tone = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 37.0 + local.z * 19.0)),
                int(floor(local.y * 41.0 + local.z * 23.0)),
                body.meta.x ^ 0x51ed270bu));
            albedo *= 0.94 + 0.12 * tone;
            roughness = 0.62;
            metallic = 0.0;
            specStrength = 0.08;
            envStrength = 0.05;
        } else if (style == RM_CHAR_STYLE_SHIRT || style == RM_CHAR_STYLE_PANTS) {
            vec3 local = rmDynRotateInv(body.rot, hitPos - body.posType.xyz);
            float weave = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 191.0 + local.z * 97.0)),
                int(floor(local.y * 173.0 + local.z * 89.0)),
                body.meta.x ^ 0x9e3779b9u));
            albedo *= 0.93 + 0.14 * weave;
            roughness = 0.86;
            specStrength = 0.025;
            envStrength = 0.018;
        } else if (style == RM_CHAR_STYLE_SHOES) {
            roughness = 0.68;
            specStrength = 0.08;
            envStrength = 0.05;
        } else if (style == RM_CHAR_STYLE_HAIR) {
            roughness = 0.76;
            specStrength = 0.055;
            envStrength = 0.028;
        } else if (style == RM_CHAR_STYLE_EYE) {
            roughness = 0.22;
            metallic = 0.05;
            specStrength = 0.55;
            envStrength = 0.22;
        }
    } else if (type == RM_DYN_MORTAR_BLOCK) {
        // Damp lime mortar with coarse per-cell grain and a subtle surface
        // variation so the joints read as masonry rather than flat grey.
        float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(hitPos.x * 61.0 + hitPos.z * 47.0)),
            int(floor(hitPos.y * 59.0 + hitPos.z * 43.0)),
            body.meta.x ^ 0x2f1b3c4du));
        albedo *= 0.88 + 0.24 * grain;
        roughness = 0.94;
        specStrength = 0.02;
        envStrength = 0.015;
    } else if (type == RM_DYN_BRICK_BLOCK) {
        // Fired clay brick: deterministic per-brick tone variation plus fine
        // speckle/pore breakup, semi-matte with a slight grazing sheen.
        float tone = rmDynUnitHash(rmDynHashCell(
            int(body.meta.x & 0xFFFFu), int(body.meta.y & 0xFFFFu),
            body.meta.z ^ 0x85ebca6bu));
        albedo *= 0.86 + 0.28 * tone;
        float speckle = rmDynUnitHash(rmDynHashCell(
            int(floor(hitPos.x * 263.0 + hitPos.z * 149.0)),
            int(floor(hitPos.y * 257.0 + hitPos.z * 139.0)),
            body.meta.x ^ 0x7f4a7c15u));
        albedo *= 0.90 + 0.20 * speckle;
        roughness = 0.74 + 0.10 * (1.0 - tone);
        specStrength = 0.07;
        envStrength = 0.04;
    } else {
        // Brick/mortar: procedural colour variation and a subtle grain
        // normal/colour perturbation. The mortar classification comes from the
        // same shared wall SDF sample the trace used.
        if (material == 2) {
            albedo = vec3(0.54, 0.50, 0.44);
            roughness = 0.92;
            specStrength = 0.02;
            envStrength = 0.015;
        } else {
            albedo *= 0.92 + 0.16 * rmDynUnitHash(
                rmDynHashCell(int(floor(hitPos.x * 73.0)),
                              int(floor(hitPos.y * 71.0)),
                              body.meta.x ^ 0x2f1b3c4du));
            // Fine deterministic grain breaks up the flat per-brick tint.
            float grain = rmDynUnitHash(rmDynHashCell(
                int(floor(hitPos.x * 311.0 + hitPos.z * 173.0)),
                int(floor(hitPos.y * 307.0 + hitPos.z * 149.0)),
                body.meta.x ^ 0x7f4a7c15u));
            albedo *= 0.90 + 0.20 * grain;
            roughness = 0.78;
            specStrength = 0.06;
            envStrength = 0.035;
        }
    }

    vec3 toSun = normalize(-ubo.lightDirection);
    vec3 skyAmbient = mix(sky.horizonColor, sky.zenithColor, 0.45) *
                      (dustLike ? 0.65 : 0.50) +
                      vec3(0.10, 0.082, 0.062);
    vec3 color = albedo * skyAmbient;
    vec3 direct = vec3(0.0);
    vec3 specular = vec3(0.0);
    const uint directionalCount = ubo.lightCounts.x;
    const uint pointCount = ubo.lightCounts.y;
    const bool moonOn = ubo.moonLight.directionEnabled.w > 0.5;
    const uint lightCount = directionalCount + pointCount + (moonOn ? 1u : 0u);
    const bool shadowsOn = ubo.shadowsEnabled != 0u && castShadow;
    const uint prevSkip = rmDynamicShadowSkipBody;
    rmDynamicShadowSkipBody = bodyIndex;
    rmInheritedLodSize = 0.12;
    for (uint i = 0u; i < lightCount; ++i) {
        vec3 L;
        vec3 radiance;
        float shadowMaxT = 0.0;
        bool lightCasts = false;
        float softness = ubo.shadowSoftness;
        if (i < directionalCount) {
            DirectionalLightData light = ubo.directionalLights[i];
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            lightCasts = light.colorShadow.w > 0.5;
            shadowMaxT = (ubo.shadowMaxDistance > 0.0)
                ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
                : max(ubo.farPlane, 1.0);
        } else if (i == directionalCount && moonOn) {
            DirectionalLightData light = ubo.moonLight;
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            lightCasts = light.colorShadow.w > 0.5;
            softness = light.params.y;
            shadowMaxT = (ubo.shadowMaxDistance > 0.0)
                ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
                : max(ubo.farPlane, 1.0);
        } else {
            uint pointIndex = i - directionalCount - (moonOn ? 1u : 0u);
            if (pointIndex >= pointCount) continue;
            PointLightData light = ubo.pointLights[pointIndex];
            vec3 delta = light.positionRange.xyz - hitPos;
            float d2 = dot(delta, delta);
            if (d2 < 1.0e-8) continue;
            float dist = sqrt(d2);
            float range = light.positionRange.w;
            if (range > 0.0 && dist > range) continue;
            L = delta / dist;
            radiance = light.colorShadow.rgb *
                       sceneLightAttenuation(light.attenuation.xyz, dist);
            shadowMaxT = max(dist - 1.0e-3, 0.0);
            lightCasts = false; // point shadows stay with the static octree path
        }
        float ndl = max(dot(N, L), 0.0);
        if (ndl <= 0.0) continue;
        float visibility = 0.0;
        if (shadowsOn && lightCasts && shadowMaxT > 0.0 && i < directionalCount + 1u) {
            int hint = 0;
            visibility = solidShadowTraceRange(hitPos, N, L, shadowMaxT,
                                               RV_CLASS_SHADOW, 1.0, softness,
                                               hint);
        } else if (shadowsOn && lightCasts &&
                   type != RM_DYN_CHIP && type != RM_DYN_DUST) {
            visibility = rmDynamicOccluded(
                hitPos + N * 0.004 + L * 0.002, L, shadowMaxT, bodyIndex)
                ? 1.0 : 0.0;
        }
        float lit = 1.0 - visibility;
        float dustAtten = dustLike ? 0.55 : 1.0;
        direct += albedo * radiance * ndl * lit * dustAtten;
        vec3 H = normalize(L + V);
        float ndh = max(dot(N, H), 0.0);
        float shininess = mix(220.0, 8.0, clamp(roughness, 0.0, 1.0));
        float spec = pow(ndh, shininess) * specStrength * ndl * lit;
        specular += radiance * spec;
    }
    rmDynamicShadowSkipBody = prevSkip;

    // Environment reflection (procedural sky), plus a real secondary dynamic
    // SDF reflection on the metallic projectile so fragments visibly mirror in
    // the sphere when one is nearby.
    vec3 reflDir = reflect(-V, N);
    vec3 env = proceduralSkyGradient(reflDir, sky.horizonColor,
                                     sky.zenithColor, sky.exponent);
    if (type == RM_DYN_SPHERE && ubo.reflectionsEnabled != 0u) {
        vec3 rOrigin = hitPos + N * 0.006;
        RmDynHit refl = rmDynamicIntersect(rOrigin, reflDir, 0.0, 18.0, 72, false);
        if (refl.hit && refl.body != bodyIndex) {
            vec3 rh = rOrigin + reflDir * refl.t;
            vec3 rn = normalize(refl.normal);
            if (dot(rn, reflDir) > 0.0) rn = -rn;
            vec3 rAlb = rmDynamicAlbedoAt(refl.body, rh);
            float rSun = max(dot(rn, toSun), 0.0);
            vec3 rCol = rAlb * (ubo.lightColor * rSun * 0.85 + skyAmbient);
            env = mix(env, rCol, 0.82);
        }
    }
    float cosTheta = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - cosTheta, 5.0);
    float envFresnel = mix(fresnel, 1.0, metallic) * envStrength;
    color += direct + specular + env * envFresnel;
    if (dustLike) {
        // Soft dusty lift so the puffs read as airborne dust rather than
        // polished stone; deterministic noise avoids flat spheres.
        float h = rmDynUnitHash(body.meta.x);
        color = mix(color, color * 1.04 + vec3(0.02, 0.016, 0.012),
                    0.25 + 0.25 * h);
    }
    return max(color, vec3(0.0));
}

#endif // OCTREE_RAYMARCH_DYNAMIC_SHADE_GLSL
