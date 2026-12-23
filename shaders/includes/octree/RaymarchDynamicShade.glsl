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

// Henyey-Greenstein phase for light scattering through airborne dust puffs.
float rmDynDustPhase(float cosTheta, float g) {
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * cosTheta, 1.0e-4);
    return (1.0 - g2) / (4.0 * 3.14159265 * denom * sqrt(denom));
}

vec3 rmShadeDynamicHit(vec3 hitPos, vec3 normal, uint bodyIndex, int material,
                       vec3 rd) {
    if (bodyIndex >= min(rmDynParams.x, 2048u)) return vec3(0.05, 0.05, 0.05);
    DynamicSdfBody body = rmDynBodies[bodyIndex];
    const uint type = body.meta.w;
    float detailAo = 1.0;
    float wearMask = 0.0;
    rmDynamicSurfaceDetail(bodyIndex, hitPos, detailAo, wearMask);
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
    float subsurfaceWrap = 0.0;
    float subsurfaceStrength = 0.0;
    vec3 subsurfaceColor = vec3(0.0);
    float microNormalStrength = 0.0;

    if (type == RM_DYN_SPHERE) {
        albedo = vec3(0.34, 0.36, 0.40);
        roughness = 0.20;
        metallic = 0.90;
        specStrength = 1.00;
        envStrength = 0.88;
    } else if (type == RM_DYN_DUST) {
        dustLike = true;
        roughness = 1.0;
        specStrength = 0.0;
        envStrength = 0.0;
        castShadow = false;
        detailAo = 1.0;
    } else if (type == RM_DYN_CHIP) {
        roughness = 0.86 + 0.08 * (1.0 - wearMask);
        specStrength = 0.04 + 0.04 * wearMask;
        envStrength = 0.025;
    } else if (type == RM_DYN_BOX) {
        roughness = 0.85;
        specStrength = 0.04;
        envStrength = 0.04;
    } else if (rmDynIsCharacterType(type)) {
        const uint style = body.meta.z;
        const vec3 local = rmDynRotateInv(body.rot, hitPos - body.posType.xyz);
        const float seed = float(body.meta.x & 0xFFFFu) * 0.0113;
        if (style == RM_CHAR_STYLE_SKIN || style == RM_CHAR_STYLE_SKIN_EPIDERMIS ||
            style == RM_CHAR_STYLE_SKIN_DERMIS) {
            const float tone = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 37.0 + local.z * 19.0)),
                int(floor(local.y * 41.0 + local.z * 23.0)),
                body.meta.x ^ 0x51ed270bu));
            const float pores = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 910.0 + local.z * 670.0)),
                int(floor(local.y * 880.0 + local.z * 610.0)),
                body.meta.x ^ 0x51ed270bu));
            const float folds = 0.5 + 0.5 * sin(local.y * 260.0 +
                                                local.x * 90.0 + seed);
            albedo *= 0.93 + 0.12 * tone;
            albedo *= 0.96 + 0.07 * (1.0 - smoothstep(0.72, 1.0, pores));
            albedo *= 1.0 - 0.05 * folds * folds;
            if (style == RM_CHAR_STYLE_SKIN_DERMIS) {
                albedo = mix(albedo, vec3(0.62, 0.28, 0.24), 0.35);
            }
            roughness = clamp(0.54 + 0.12 * pores - 0.05 * folds, 0.32, 0.82);
            metallic = 0.0;
            specStrength = 0.10;
            envStrength = 0.055;
            subsurfaceWrap = 0.55;
            subsurfaceStrength = 0.35;
            subsurfaceColor = vec3(0.78, 0.24, 0.16);
            microNormalStrength = 0.055;
        } else if (style == RM_CHAR_STYLE_SHIRT || style == RM_CHAR_STYLE_PANTS) {
            const float weave = rmDynUnitHash(rmDynHashCell(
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
            const float strand = 0.5 + 0.5 * sin(local.x * 900.0 +
                                                  local.y * 310.0 + seed);
            albedo *= 0.85 + 0.30 * strand;
            roughness = 0.70;
            specStrength = 0.075;
            envStrength = 0.035;
            microNormalStrength = 0.08;
        } else if (style == RM_CHAR_STYLE_EYE) {
            roughness = 0.22;
            metallic = 0.05;
            specStrength = 0.55;
            envStrength = 0.22;
        } else if (style == RM_CHAR_STYLE_EYE_SCLERA) {
            albedo *= 0.94 + 0.08 * rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 120.0)), int(floor(local.y * 120.0)),
                body.meta.x ^ 0x2f1b3c4du));
            roughness = 0.16;
            specStrength = 0.70;
            envStrength = 0.30;
        } else if (style == RM_CHAR_STYLE_EYE_IRIS) {
            const float radial = 0.5 + 0.5 * sin(atan(local.y, local.x) * 26.0 +
                                                 seed);
            albedo = mix(vec3(0.16, 0.24, 0.34), vec3(0.42, 0.34, 0.20), radial);
            roughness = 0.14;
            specStrength = 0.75;
            envStrength = 0.34;
        } else if (style == RM_CHAR_STYLE_EYE_PUPIL) {
            roughness = 0.10;
            specStrength = 0.85;
            envStrength = 0.40;
        } else if (style == RM_CHAR_STYLE_BONE) {
            const float trabec = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 420.0)), int(floor(local.y * 380.0)),
                body.meta.x ^ 0x7f4a7c15u));
            albedo *= 0.88 + 0.20 * trabec;
            roughness = 0.52 + 0.16 * (1.0 - trabec);
            specStrength = 0.16;
            envStrength = 0.08;
            subsurfaceWrap = 0.25;
            subsurfaceStrength = 0.16;
            subsurfaceColor = vec3(0.86, 0.62, 0.42);
            microNormalStrength = 0.04;
        } else if (style == RM_CHAR_STYLE_MUSCLE) {
            const float fibre = 0.5 + 0.5 * sin(local.y * 520.0 +
                                                local.x * 120.0 + seed);
            albedo *= 0.82 + 0.30 * fibre;
            roughness = 0.40 + 0.12 * (1.0 - fibre);
            specStrength = 0.22;
            envStrength = 0.10;
            subsurfaceWrap = 0.35;
            subsurfaceStrength = 0.28;
            subsurfaceColor = vec3(0.72, 0.12, 0.08);
            microNormalStrength = 0.06;
        } else if (style == RM_CHAR_STYLE_TENDON) {
            const float fibre = 0.5 + 0.5 * sin(local.y * 640.0 +
                                                local.x * 70.0 + seed);
            albedo *= 0.82 + 0.26 * fibre;
            roughness = 0.34 + 0.10 * fibre;
            specStrength = 0.30;
            envStrength = 0.14;
            microNormalStrength = 0.04;
        } else if (style == RM_CHAR_STYLE_FASCIA ||
                   style == RM_CHAR_STYLE_LIGAMENT) {
            const float fibre = 0.5 + 0.5 * sin(local.y * 560.0 +
                                                local.x * 60.0 + seed);
            albedo *= 0.86 + 0.20 * fibre;
            roughness = 0.50 + 0.10 * fibre;
            specStrength = 0.20;
            envStrength = 0.10;
            subsurfaceWrap = 0.20;
            subsurfaceStrength = 0.14;
            subsurfaceColor = vec3(0.80, 0.74, 0.60);
        } else if (style == RM_CHAR_STYLE_FAT ||
                   style == RM_CHAR_STYLE_VISCERAL_FAT) {
            const float lobule = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 170.0 + local.z * 110.0)),
                int(floor(local.y * 160.0 + local.z * 100.0)),
                body.meta.x ^ 0x27d4eb2fu));
            albedo *= 0.86 + 0.24 * lobule;
            roughness = 0.46;
            specStrength = 0.22;
            envStrength = 0.10;
            subsurfaceWrap = 0.50;
            subsurfaceStrength = 0.32;
            subsurfaceColor = vec3(0.92, 0.66, 0.30);
            if (style == RM_CHAR_STYLE_VISCERAL_FAT) {
                albedo = mix(albedo, vec3(0.72, 0.42, 0.26), 0.40);
                roughness = 0.58;
            }
        } else if (style == RM_CHAR_STYLE_TEETH) {
            albedo *= 0.94 + 0.08 * rmDynUnitHash(rmDynHashCell(
                int(floor(local.y * 300.0)), 7, body.meta.x ^ 0x11u));
            roughness = 0.16;
            specStrength = 0.72;
            envStrength = 0.30;
        } else if (style == RM_CHAR_STYLE_GUMS || style == RM_CHAR_STYLE_MUCOSA ||
                   style == RM_CHAR_STYLE_TONGUE) {
            const float bumps = 0.5 + 0.5 * sin(local.x * 700.0 + local.y * 620.0 +
                                                seed);
            albedo *= 0.88 + 0.18 * bumps;
            roughness = 0.24;
            specStrength = 0.48;
            envStrength = 0.20;
            subsurfaceWrap = 0.45;
            subsurfaceStrength = 0.30;
            subsurfaceColor = vec3(0.78, 0.20, 0.20);
            if (style == RM_CHAR_STYLE_TONGUE) {
                albedo *= 0.92;
                microNormalStrength = 0.05;
            }
        } else if (style == RM_CHAR_STYLE_NAIL) {
            albedo *= 0.94 + 0.10 * sin(local.y * 430.0 + seed) * 0.5;
            roughness = 0.18;
            specStrength = 0.62;
            envStrength = 0.26;
            microNormalStrength = 0.02;
        } else if (style == RM_CHAR_STYLE_CARTILAGE) {
            albedo *= 0.92 + 0.12 * rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 260.0)), int(floor(local.y * 240.0)),
                body.meta.x ^ 0x55u));
            roughness = 0.26;
            specStrength = 0.42;
            envStrength = 0.18;
            subsurfaceWrap = 0.30;
            subsurfaceStrength = 0.20;
            subsurfaceColor = vec3(0.70, 0.82, 0.84);
        }
    } else if (type == RM_DYN_MORTAR_BLOCK || type == RM_DYN_MORTAR_LATTICE) {
        // Damp lime mortar with coarse per-cell grain and recessed-joint
        // cavity occlusion so joints read as masonry rather than flat grey.
        float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(hitPos.x * 61.0 + hitPos.z * 47.0)),
            int(floor(hitPos.y * 59.0 + hitPos.z * 43.0)),
            body.meta.x ^ 0x2f1b3c4du));
        albedo *= 0.86 + 0.26 * grain;
        albedo *= 1.0 - 0.10 * wearMask;
        roughness = 0.94;
        specStrength = 0.025 + 0.025 * wearMask;
        envStrength = 0.018;
        detailAo *= 0.82;
    } else if (type == RM_DYN_BRICK_BLOCK) {
        // Fired clay brick: deterministic per-brick tone variation plus fine
        // speckle/pore breakup, semi-matte with a subtle grazing sheen and
        // pale exposed fracture-edge highlights on detached bricks.
        const int col = int(body.meta.y & 0xFFFFu);
        const int row = int((body.meta.y >> 16u) & 0xFFFFu);
        const uint brickSeed = body.meta.x ^ (body.meta.y * 0x9e3779b1u);
        float tone = rmDynUnitHash(rmDynHashCell(col, row, body.meta.x));
        float speckle = rmDynUnitHash(rmDynHashCell(
            int(floor(hitPos.x * 263.0 + hitPos.z * 149.0)),
            int(floor(hitPos.y * 257.0 + hitPos.z * 139.0)),
            body.meta.x ^ 0x7f4a7c15u));
        albedo *= 0.90 + 0.20 * tone;
        albedo *= 0.86 + 0.28 * speckle;
        albedo = mix(albedo, albedo * 1.20 + vec3(0.035, 0.024, 0.016),
                     wearMask * 0.65);
        roughness = clamp(0.64 + 0.19 * (0.5 + 0.5 * speckle) + 0.10 * wearMask,
                          0.48, 0.96);
        specStrength = 0.075 + 0.055 * wearMask;
        envStrength = 0.040 + 0.025 * wearMask;
        detailAo *= 1.0 - 0.06 * wearMask;
    } else {
        // Brick/mortar: procedural colour variation and a subtle grain
        // normal/colour perturbation. The mortar classification comes from the
        // same shared wall SDF sample the trace used.
        if (material == 2) {
            albedo = vec3(0.54, 0.50, 0.44);
            albedo *= 0.90 + 0.18 * rmDynUnitHash(
                rmDynHashCell(int(floor(hitPos.x * 127.0 + hitPos.z * 71.0)),
                              int(floor(hitPos.y * 113.0 + hitPos.z * 59.0)),
                              body.meta.x ^ 0x2f1b3c4du));
            roughness = 0.92;
            specStrength = 0.025 + 0.02 * wearMask;
            envStrength = 0.016;
            detailAo *= 0.84;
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
            albedo = mix(albedo, albedo * 1.18 + vec3(0.03, 0.022, 0.015),
                         wearMask * 0.55);
            roughness = 0.72 + 0.12 * (1.0 - grain) + 0.08 * wearMask;
            specStrength = 0.065 + 0.05 * wearMask;
            envStrength = 0.036 + 0.02 * wearMask;
        }
    }

    if (microNormalStrength > 0.0) {
        const vec3 localM = rmDynRotateInv(body.rot, hitPos - body.posType.xyz);
        const vec3 micro = vec3(sin(localM.y * 900.0 + localM.z * 300.0),
                                sin(localM.z * 820.0 + localM.x * 260.0),
                                sin(localM.x * 860.0 + localM.y * 280.0));
        N = normalize(N + micro * microNormalStrength);
    }
    vec3 toSun = normalize(-ubo.lightDirection);
    // Ground contact darkening (bricks/fragments resting on the floor) and
    // analytic cavity/edge occlusion give ambient contact shading without an
    // extra ray-march pass; directional shadows remain ray-marched SDF casts.
    const float floorContact = smoothstep(0.0, 0.28, hitPos.y);
    if (!dustLike) detailAo *= mix(0.56, 1.0, floorContact);
    detailAo = clamp(detailAo, 0.30, 1.0);
    const float upFacing = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyAmbient = mix(sky.horizonColor, sky.zenithColor, mix(0.35, 0.75, upFacing)) *
                      (dustLike ? 0.72 : 0.55) +
                      vec3(0.11, 0.088, 0.064);
    // Warm floor bounce fills the underside of falling bricks and mortar.
    skyAmbient += vec3(0.12, 0.082, 0.050) * clamp(-N.y, 0.0, 1.0) * (1.0 - floorContact);
    vec3 color = albedo * skyAmbient * detailAo;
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
        if (dustLike) {
            // Airborne dust scatters light forward through the cloud; the
            // Henyey-Greenstein lobe makes backlit puffs glow near the rim.
            const float phase = rmDynDustPhase(clamp(dot(-L, V), -1.0, 1.0), 0.62);
            const float scatter = 0.72 * phase + 0.16;
            direct += albedo * radiance * scatter * lit;
            specular += radiance * phase * 0.12 * lit;
            continue;
        }
        direct += albedo * radiance * ndl * lit;
        if (subsurfaceStrength > 0.0) {
            const float wrapNdl = max((dot(N, L) + subsurfaceWrap) /
                                      (1.0 + subsurfaceWrap), 0.0);
            const float ss = max(wrapNdl - ndl, 0.0) * subsurfaceStrength;
            direct += subsurfaceColor * radiance * ss * lit;
        }
        vec3 H = normalize(L + V);
        float ndh = max(dot(N, H), 0.0);
        float vdh = max(dot(V, H), 0.0);
        float shininess = mix(260.0, 7.0, clamp(roughness, 0.0, 1.0));
        float specNorm = (shininess + 2.0) / (8.0 * 3.14159265);
        float fresnelSpec = 0.04 + 0.96 * pow(1.0 - vdh, 5.0);
        float spec = pow(ndh, shininess) * specNorm * specStrength * fresnelSpec *
                     ndl * lit;
        // Exposed fracture/edge surfaces carry a subtle broad highlight.
        const float fractureSpec = pow(ndh, 22.0) * wearMask * 0.12 * ndl * lit;
        specular += radiance * (spec + fractureSpec);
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
    float envFresnel = mix(fresnel, 1.0, metallic) * envStrength * detailAo;
    // Grazing rim response separates silhouettes from the background even
    // where the back rim light is partially occluded.
    vec3 rimAmbient = mix(sky.horizonColor, sky.zenithColor, 0.4) *
                      pow(1.0 - cosTheta, 3.5) * (dustLike ? 0.0 : 0.16);
    color += direct * mix(0.88, 1.0, detailAo) + specular + env * envFresnel +
             rimAmbient * albedo;
    if (dustLike) {
        // Soft dusty lift so the puffs read as airborne dust rather than
        // polished stone; deterministic noise avoids flat spheres.
        float h = rmDynUnitHash(body.meta.x);
        color = mix(color, color * 1.05 + vec3(0.025, 0.020, 0.014),
                    0.25 + 0.25 * h);
    }
    return max(color, vec3(0.0));
}

#endif // OCTREE_RAYMARCH_DYNAMIC_SHADE_GLSL
