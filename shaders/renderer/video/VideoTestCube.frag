#version 450

// Analytic-SDF raymarched video cube. The Test scene forwards the original
// VideoCube (half extent 64 at the origin, Screen-blended material) and
// VideoCube1/2/3 (half extent 40 at the origin, Normal-blended materials) here;
// the fragment reconstructs the camera ray, folds the Albedo-derived height
// field into the box SDF:
//
//     F(p) = sdBox(p - center, halfExtent) - H(dir(p))
//
// where H is sampled on the undisplaced base cube surface. The ray therefore
// hits a true displaced surface, the pattern stays locked to each face, and the
// silhouette changes (raised features extend it, negative scales carve it),
// unlike a normal-only bump. The hit position, depth and normal all come from
// the same field. Colour and bump share the material Spatial Scale (10 m on the
// original demo cube, 40 m on the test materials). The geometry march uses a
// stable LOD (10% of the Spatial Scale) so texel/compression static cannot fold
// into needles, while the shading normal and the colour sample use the same
// screen-space LOD: the bump is shaded from exactly the mip that is displayed,
// so video slot n always bumps with video n.
//
// The march is LOD-coherent: the height interval bounds the search to the
// surface band around the box (the old march crossed the whole corner-radius
// chord), four height samples are batched per iteration so their fetch latency
// overlaps, and the step budget matches the sampled geometry LOD.

#include "../../includes/SceneBindings.glsl"
#include "../../includes/Locations.glsl"
#include "../../includes/TextureMapping.glsl"

layout(set = 1, binding = 0) uniform sampler2DArray videoArray;
layout(set = 1, binding = 1) uniform sampler2DArray videoDerivedArray;
#include "../../includes/VideoBump.glsl"

layout(push_constant) uniform VideoTestPush {
    vec4 viewport;  // xy = target extent
    vec4 box;       // xyz = centre, w = half extent (metres)
    ivec4 params;   // x = video slot, y = material index
} pc;

layout(location = 0) out vec4 outColor;

vec3 videoTestDir(vec3 p) {
    const vec3 d = p - pc.box.xyz;
    const float len = length(d);
    return len > 1e-5 ? d / len : vec3(0.0, 1.0, 0.0);
}

// Distance from the cube centre to the box surface along a unit direction.
float videoTestBoxDistance(vec3 dir) {
    const vec3 a = abs(dir);
    return pc.box.w / max(max(a.x, a.y), max(a.z, 1e-6));
}

// Outward box normal at the face/edge/corner hit by `dir`: every axis tied for
// the largest direction component contributes its sign.
vec3 videoTestBoxNormal(vec3 dir) {
    const vec3 a = abs(dir);
    const float m = max(max(a.x, a.y), a.z);
    vec3 n = vec3(0.0);
    if (a.x >= m - 1e-4) n.x = dir.x >= 0.0 ? 1.0 : -1.0;
    if (a.y >= m - 1e-4) n.y = dir.y >= 0.0 ? 1.0 : -1.0;
    if (a.z >= m - 1e-4) n.z = dir.z >= 0.0 ? 1.0 : -1.0;
    return dot(n, n) > 1e-8 ? normalize(n) : dir;
}

float videoTestSdBox(vec3 p) {
    const vec3 q = abs(p - pc.box.xyz) - vec3(pc.box.w);
    return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0);
}

// Ray interval [tNear, tFar] inside a cube of half extent `halfExtent` around
// pc.box.xyz. Invalid intervals come back with tFar < tNear.
void videoTestBoxSlab(float halfExtent, vec3 ro, vec3 invRd,
                      out float tNear, out float tFar) {
    const vec3 a = (pc.box.xyz - halfExtent - ro) * invRd;
    const vec3 b = (pc.box.xyz + halfExtent - ro) * invRd;
    const vec3 lo = min(a, b);
    const vec3 hi = max(a, b);
    tNear = max(max(lo.x, lo.y), lo.z);
    tFar = min(min(hi.x, hi.y), hi.z);
}

// Bump UV and base SDF distance for one ray sample. The world position is
// projected onto the undisplaced cube first, so the bump, colour UV and normal
// stay locked to the face instead of sliding with the displaced hit. The
// dominant projection axis comes straight from |baseN|: the triplanar weights
// only pick an axis, so the per-sample weight pipeline is unnecessary.
vec2 videoTestBumpUV(vec3 p, in VideoBumpParams bump, out float baseDist) {
    const vec3 dir = videoTestDir(p);
    baseDist = videoTestSdBox(p);
    const vec3 basePoint = pc.box.xyz + dir * videoTestBoxDistance(dir);
    const vec3 baseN = videoTestBoxNormal(dir);
    return videoBumpProjectedUV(videoBumpDominantAxis(baseN), basePoint, baseN,
                                bump.invSpatialScale);
}

// Height field anchored to the base cube, sampled with an explicit LOD.
float videoTestHeight(vec3 p, in VideoBumpParams bump, int slot, float albedoLod) {
    if (!bump.enabled) return 0.0;
    float baseDist;
    const vec2 uv = videoTestBumpUV(p, bump, baseDist);
    const vec3 albedo = textureLod(videoArray, vec3(uv, float(slot)), albedoLod).rgb;
    return videoBumpHeightFromAlbedo(albedo, bump);
}

// Displaced field F(p) = baseSDF(p) - H(proj(p)) at one ray position.
float videoTestField(vec3 p, in VideoBumpParams bump, int slot, float albedoLod) {
    if (!bump.enabled) return videoTestSdBox(p);
    float baseDist;
    const vec2 uv = videoTestBumpUV(p, bump, baseDist);
    const vec3 albedo = textureLod(videoArray, vec3(uv, float(slot)), albedoLod).rgb;
    return baseDist - videoBumpHeightFromAlbedo(albedo, bump);
}

void main() {
    const MaterialSurfaceNamed mat = materialSurfaceNamed(materials[pc.params.y]);
    const MaterialVideoBumpNamed bumpMat = materialVideoBumpNamed(materials[pc.params.y]);
    // Material-independent bump controls are decoded and clamped once; the
    // march and the normal reconstruction below never re-read the material.
    const VideoBumpParams bump = videoBumpParams(bumpMat);
    const int slot = pc.params.x;
    const float spatialScale = bump.spatialScale;
    // The geometry march samples a stable LOD averaging ~10% of the material
    // Spatial Scale (4 m at the 40 m test repeat): broad Albedo features drive
    // the displaced silhouette without texel/compression static folding into
    // micro-geometry. Shading uses the displayed colour LOD (detailLod below).
    const float videoSize = max(float(textureSize(videoArray, 0).x), 1.0);
    const float geometryLod = log2(max(0.10 * videoSize, 1.0));
    // Exact height range: extraction/transformation is in [0,1], Height Offset
    // adds its clamped [-1,1] before the signed amplitude.
    const float amplitude = bump.worldHeightScale * bump.strength;
    float hMin = 0.0;
    float hMax = 0.0;
    if (bump.enabled) {
        const float lo = amplitude * bump.heightOffset;
        const float hi = amplitude * (1.0 + bump.heightOffset);
        hMin = min(lo, hi);
        hMax = max(lo, hi);
    }

    // Camera ray from the same scene matrices the other scene passes use.
    const vec2 extent = max(pc.viewport.xy, vec2(1.0));
    const vec2 ndc = gl_FragCoord.xy / extent * 2.0 - 1.0;
    const vec4 farPoint = ubo.invViewProjection * vec4(ndc, 1.0, 1.0);
    if (abs(farPoint.w) < 1e-8) discard;
    const vec3 ro = ubo.viewPosition;
    const vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);

    // The displaced surface satisfies sdBox = H with H in [hMin, hMax], so
    // every possible hit lies inside the outer box (half extent + largest
    // positive height). Intersect that band instead of the whole corner-radius
    // chord; the +1e-3 shell keeps fPrev strictly positive on entry.
    const vec3 invRd = 1.0 / rd;
    float tOuterNear, tOuterFar;
    videoTestBoxSlab(pc.box.w + max(hMax, 0.0) + 1e-3, ro, invRd,
                     tOuterNear, tOuterFar);
    float tStart = max(tOuterNear, 0.0);
    float tStop = tOuterFar;
    if (tStop <= tStart) discard;

    // Keep the tight inner-box cutoff only for positive hMin, where the whole
    // search band lies outside the base box. With carving (hMin <= 0) the
    // displaced surface extends into the base box, so the conservative choice
    // is to march through to the outer box exit instead of trusting a bound
    // inside the box. The outer box bound above is exact for both signs.
    if (bump.enabled && hMin > 1e-4) {
        const float innerHalf = pc.box.w + hMin;
        if (innerHalf > 1e-4) {
            float tInnerNear, tInnerFar;
            videoTestBoxSlab(innerHalf, ro, invRd, tInnerNear, tInnerFar);
            if (tInnerFar >= tInnerNear && tInnerNear > tStart)
                tStop = min(tStop, tInnerNear);
        }
    }
    if (tStop <= tStart) discard;

    // Fixed four-sample batches: the four height fetches are issued before any
    // of their results is consumed, so their latency overlaps; the first
    // crossing inside the batch is selected afterwards. The 32-sample budget is
    // matched to the stable geometry LOD for raised shells; a carved cube can
    // use the whole outer chord, so its step is coarser than the LOD. Four
    // bisections refine the final depth. Without bump there are no fetches, so
    // the dense march stays.
    const int kSamples = bump.enabled ? 32 : 256;
    const int kRefine = bump.enabled ? 4 : 8;
    const float stepT = (tStop - tStart) / float(kSamples);
    float tPrev = tStart;
    float fPrev = videoTestField(ro + rd * tStart, bump, slot, geometryLod);
    float tHit = 0.0;
    bool hit = false;
    if (fPrev <= 0.0) discard;
    for (int i = 0; i < kSamples; i += 4) {
        const float tA = tPrev + stepT;
        const float tB = tPrev + 2.0 * stepT;
        const float tC = tPrev + 3.0 * stepT;
        const float tD = tPrev + 4.0 * stepT;
        const vec3 pA = ro + rd * tA;
        const vec3 pB = ro + rd * tB;
        const vec3 pC = ro + rd * tC;
        const vec3 pD = ro + rd * tD;
        float fA, fB, fC, fD;
        if (bump.enabled) {
            float dA, dB, dC, dD;
            const vec2 uvA = videoTestBumpUV(pA, bump, dA);
            const vec2 uvB = videoTestBumpUV(pB, bump, dB);
            const vec2 uvC = videoTestBumpUV(pC, bump, dC);
            const vec2 uvD = videoTestBumpUV(pD, bump, dD);
            const vec3 albedoA = textureLod(videoArray, vec3(uvA, float(slot)), geometryLod).rgb;
            const vec3 albedoB = textureLod(videoArray, vec3(uvB, float(slot)), geometryLod).rgb;
            const vec3 albedoC = textureLod(videoArray, vec3(uvC, float(slot)), geometryLod).rgb;
            const vec3 albedoD = textureLod(videoArray, vec3(uvD, float(slot)), geometryLod).rgb;
            fA = dA - videoBumpHeightFromAlbedo(albedoA, bump);
            fB = dB - videoBumpHeightFromAlbedo(albedoB, bump);
            fC = dC - videoBumpHeightFromAlbedo(albedoC, bump);
            fD = dD - videoBumpHeightFromAlbedo(albedoD, bump);
        } else {
            fA = videoTestSdBox(pA);
            fB = videoTestSdBox(pB);
            fC = videoTestSdBox(pC);
            fD = videoTestSdBox(pD);
        }
        float a = 0.0;
        float bb = 0.0;
        if (fA <= 0.0) {
            a = tPrev;
            bb = tA;
        } else if (fB <= 0.0) {
            a = tA;
            bb = tB;
        } else if (fC <= 0.0) {
            a = tB;
            bb = tC;
        } else if (fD <= 0.0) {
            a = tC;
            bb = tD;
        } else {
            tPrev = tD;
            continue;
        }
        for (int k = 0; k < kRefine; ++k) {
            const float m = 0.5 * (a + bb);
            const float fm = videoTestField(ro + rd * m, bump, slot, geometryLod);
            if (fm > 0.0) a = m; else bb = m;
        }
        tHit = 0.5 * (a + bb);
        hit = true;
        break;
    }
    if (!hit) discard;

    const vec3 hitPos = ro + rd * tHit;
    const vec3 hitDir = videoTestDir(hitPos);
    const vec3 baseN = videoTestBoxNormal(hitDir);
    const vec3 basePoint = pc.box.xyz + hitDir * videoTestBoxDistance(hitDir);

    // Colour / roughness use the same base-cube position and world-space scale
    // as the height field. The colour's screen-space mip becomes the bump mip:
    // slot n is shaded from exactly the video n texels that are displayed, so a
    // filtered-away detail level can no longer read as a different clip.
    const vec2 colourScale = vec2(1.0 / spatialScale);
    vec2 uvX, uvY, uvZ;
    vec3 w;
    computeMaterialUVs(TEXTURE_MAPPING_TRIPLANAR, pc.params.y, basePoint, baseN,
                       colourScale, ubo.triplanarThreshold,
                       ubo.triplanarExponent, uvX, uvY, uvZ, w);
    const vec2 uv = dominantMappingUV(w, uvX, uvY, uvZ);
    const float detailLod = clamp(
        textureQueryLod(videoArray, uv).x,
        0.0, geometryLod);
    const float heightAtHit = videoTestHeight(hitPos, bump, slot, detailLod);

    // Tangent-plane normal of the radial height field on the cube face. The
    // span covers ~two texels of the displayed mip, clamped to 2%/10% of the
    // Spatial Scale so close-up detail stays stable and distant slopes do not
    // alias.
    const vec3 tangentAxis = abs(baseN.y) < 0.99 ? vec3(0.0, 1.0, 0.0)
                                                 : vec3(1.0, 0.0, 0.0);
    const vec3 tangent = normalize(cross(tangentAxis, baseN));
    const vec3 bitangent = cross(baseN, tangent);
    const float texelWorld = spatialScale * exp2(detailLod) / videoSize;
    const float eps = clamp(2.0 * texelWorld, 0.02 * spatialScale,
                            0.10 * spatialScale);
    const float hTp = videoTestHeight(basePoint + tangent * eps, bump, slot, detailLod);
    const float hTm = videoTestHeight(basePoint - tangent * eps, bump, slot, detailLod);
    const float hBp = videoTestHeight(basePoint + bitangent * eps, bump, slot, detailLod);
    const float hBm = videoTestHeight(basePoint - bitangent * eps, bump, slot, detailLod);
    const float dHdu = (hTp - hTm) / (2.0 * eps);
    const float dHdv = (hBp - hBm) / (2.0 * eps);
    vec3 N = normalize(baseN - tangent * dHdu - bitangent * dHdv);

    const vec3 albedo = texture(videoArray, vec3(uv, float(slot))).rgb;
    const float roughness = clamp(
        textureLod(videoDerivedArray, vec3(uv, float(slot)), 0.0).a,
        0.0, 1.0);

    // Same ambient height modulation as the shared video bump model.
    const float normalizedHeight = bump.enabled && abs(amplitude) > 1e-6
        ? heightAtHit / amplitude : 0.0;
    const float heightTerm = bump.enabled
        ? mix(0.85, 1.0, clamp(normalizedHeight, 0.0, 1.0)) : 1.0;

    const vec3 L = normalize(-ubo.lightDirection);
    const float ndl = max(dot(N, L), 0.0);
    const vec3 V = normalize(ubo.viewPosition - hitPos);
    const vec3 H = normalize(L + V);
    const float specPower = mix(max(mat.shininess, 1.0), 1.0,
                                roughness * mat.roughnessFactor);
    const float specular = pow(max(dot(N, H), 0.0), specPower) * mat.specularStrength;
    const vec3 lit = albedo * (mat.ambientFactor * heightTerm + ubo.lightColor * ndl) +
                     ubo.lightColor * specular;

    const vec4 clip = ubo.viewProjection * vec4(hitPos, 1.0);
    gl_FragDepth = clip.z / clip.w;
    outColor = vec4(lit, (float(mat.blendMode) + 1.0) / 32.0);
}
