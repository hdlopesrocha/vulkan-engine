#version 450

// Analytic-SDF raymarched video test sphere. The Test scene forwards
// VideoSphere1/2/3 here (one fixed sphere of radius 40 at the origin); the
// fragment reconstructs the camera ray, folds the Albedo-derived height field
// into the sphere SDF:
//
//     F(p) = length(p - center) - radius - H(dir(p))
//
// where H is sampled on the undisplaced base sphere. The ray therefore hits a
// true displaced surface, the pattern stays locked to the sphere, and the
// silhouette changes (raised features extend it, negative scales carve it),
// unlike a normal-only bump. The hit position, depth and normal all come from
// the same field. The sphere uses one Albedo repeat per radius (40 m) on
// both colour and bump. The geometry march samples a stable filtered LOD so
// texel/compression static cannot fold into needles; the shading normal and
// colour share the displayed screen-space LOD, so video slot n always bumps
// with video n.
//
// The march is LOD-coherent: the exact height interval bounds the search to
// the front half of the displaced shell, four height samples are batched per
// iteration so their fetch latency overlaps, and the step budget matches the
// sampled geometry LOD instead of resolving detail far below it.

#include "../../includes/SceneBindings.glsl"
#include "../../includes/Locations.glsl"
#include "../../includes/TextureMapping.glsl"

layout(set = 1, binding = 0) uniform sampler2DArray videoArray;
layout(set = 1, binding = 1) uniform sampler2DArray videoDerivedArray;
#include "../../includes/VideoBump.glsl"

layout(push_constant) uniform VideoTestPush {
    vec4 viewport;  // xy = target extent
    vec4 sphere;    // xyz = centre, w = radius
    ivec4 params;   // x = video slot, y = material index
} pc;

layout(location = 0) out vec4 outColor;

vec3 videoTestNormal(vec3 p) {
    const vec3 d = p - pc.sphere.xyz;
    const float len = length(d);
    return len > 1e-5 ? d / len : vec3(0.0, 1.0, 0.0);
}

// Bump UV and base SDF distance for one ray sample. The world position is
// projected onto the base sphere first, so the pattern stays locked to the
// sphere instead of sliding with the displaced hit point. The dominant
// projection axis is selected directly from |dir|: the triplanar weights only
// pick an axis, so the per-sample weight pipeline is unnecessary.
vec2 videoTestBumpUV(vec3 p, in VideoBumpParams bump, out float baseDist) {
    const vec3 d = p - pc.sphere.xyz;
    const float len = length(d);
    const vec3 dir = len > 1e-5 ? d / len : vec3(0.0, 1.0, 0.0);
    baseDist = len - pc.sphere.w;
    const vec3 basePoint = pc.sphere.xyz + dir * pc.sphere.w;
    return videoBumpProjectedUV(videoBumpDominantAxis(dir), basePoint, dir,
                                bump.invSpatialScale);
}

// Height field anchored to the base sphere, sampled with an explicit LOD.
float videoTestHeight(vec3 p, in VideoBumpParams bump, int slot, float albedoLod) {
    if (!bump.enabled) return 0.0;
    float baseDist;
    const vec2 uv = videoTestBumpUV(p, bump, baseDist);
    const vec3 albedo = textureLod(videoArray, vec3(uv, float(slot)), albedoLod).rgb;
    return videoBumpHeightFromAlbedo(albedo, bump);
}

// Displaced field F(p) = baseSDF(p) - H(proj(p)) at one ray position.
float videoTestField(vec3 p, in VideoBumpParams bump, int slot, float albedoLod) {
    if (!bump.enabled) return length(p - pc.sphere.xyz) - pc.sphere.w;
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
    // adds its clamped [-1,1] before the signed amplitude. The bound radius and
    // the empty inner radius both follow from this interval.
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

    // Outer bound: no surface exists beyond radius + the largest positive
    // height. The small shell keeps t0 strictly outside the undisplaced
    // surface when bump is disabled, so fPrev stays positive.
    const float outerRadius = pc.sphere.w + max(hMax, 0.0) + 1e-3;
    const vec3 oc = ro - pc.sphere.xyz;
    const float b = dot(oc, rd);
    const float c = dot(oc, oc) - outerRadius * outerRadius;
    const float disc = b * b - c;
    if (disc < 0.0) discard;
    const float sqrtDisc = sqrt(disc);
    const float t0 = max(-b - sqrtDisc, 0.0);
    float tEnd = -b + sqrtDisc;
    if (tEnd < t0) discard;

    // Inside radius + hMin the field is negative for every possible height, so
    // the first crossing must happen before this inner sphere is entered.
    // When hMin carves through the centre there is no inner boundary and the
    // march continues to the outer exit.
    const float innerRadius = pc.sphere.w + hMin;
    if (bump.enabled && innerRadius > 1e-4) {
        const float cInner = dot(oc, oc) - innerRadius * innerRadius;
        const float discInner = b * b - cInner;
        if (discInner > 0.0) {
            const float tInner = -b - sqrt(discInner);
            if (tInner > t0) tEnd = min(tEnd, tInner);
        }
    }
    if (tEnd <= t0) discard;

    // The closest-approach truncation is only conservative for rays that reach
    // the minimum surface radius (R + hMin): the inner-sphere cutoff above then
    // already ends the march at or before the closest approach. Negative
    // carving makes the displaced surface non-convex, so a ray that only grazes
    // the outer shell can pass outside a raised front lobe and still hit a
    // raised back-side lobe after the closest approach. Those rays keep the
    // full outer-sphere chord.
    if (bump.enabled && innerRadius > 1e-4 &&
        dot(oc, oc) - b * b <= innerRadius * innerRadius) {
        const float tClosest = -b;
        if (tClosest > t0) tEnd = min(tEnd, tClosest);
    }
    if (tEnd <= t0) discard;

    // Fixed four-sample batches: the four height fetches are issued before any
    // of their results is consumed, so their latency overlaps; the first
    // crossing inside the batch is selected afterwards. The 32-sample budget is
    // matched to the stable geometry LOD (the shell/inner bounds above keep the
    // step below a geometry texel for rays through the shell; grazing rays keep
    // the full chord) plus 4 bisections for the final depth. Without bump there
    // are no fetches, so the dense march stays.
    const int kSamples = bump.enabled ? 32 : 256;
    const int kRefine = bump.enabled ? 4 : 8;
    const float stepT = (tEnd - t0) / float(kSamples);
    float tPrev = t0;
    float fPrev = videoTestField(ro + rd * t0, bump, slot, geometryLod);
    float tHit = 0.0;
    bool hit = false;
    if (fPrev <= 0.0) {
        // Camera already inside the displaced surface; no front intersection.
        discard;
    }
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
            fA = length(pA - pc.sphere.xyz) - pc.sphere.w;
            fB = length(pB - pc.sphere.xyz) - pc.sphere.w;
            fC = length(pC - pc.sphere.xyz) - pc.sphere.w;
            fD = length(pD - pc.sphere.xyz) - pc.sphere.w;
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
    const vec3 baseN = videoTestNormal(hitPos);
    const vec3 basePoint = pc.sphere.xyz + baseN * pc.sphere.w;

    // Colour / roughness use the same base-sphere position and world-space
    // scale as the height field (one Albedo repeat per Spatial Scale). The
    // colour's screen-space mip becomes the bump mip: slot n is shaded from
    // exactly the video n texels that are displayed.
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
    const float heightAtHit = videoTestHeight(basePoint, bump, slot, detailLod);

    // Tangent-plane normal of the radial height field. The height is anchored
    // to the base sphere, so central differences of H along the base tangent
    // frame give stable bump slopes without per-texel noise. The span covers
    // ~two texels of the displayed mip, clamped to 2%/10% of the Spatial Scale.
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

    // Same ambient height modulation as the shared video bump model, using the
    // height field already evaluated at the hit.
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
