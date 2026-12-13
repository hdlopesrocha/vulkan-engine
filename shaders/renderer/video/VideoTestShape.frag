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

bool videoTestBumpActive(MaterialNamed mat) {
    return mat.videoBumpEnabled &&
           clamp(mat.videoBumpStrength, 0.0, 4.0) > 0.0 &&
           abs(clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0)) > 1e-6;
}

float videoTestHeight(vec3 p, MaterialNamed mat, float albedoLod) {
    if (!videoTestBumpActive(mat)) return 0.0;
    // Anchor the height field to the undisplaced sphere: the world position is
    // projected onto the base sphere first. The bump pattern, colour UV and
    // normal therefore stay locked to the sphere instead of sliding with the
    // displaced hit point.
    const vec3 dir = videoTestNormal(p);
    const vec3 basePoint = pc.sphere.xyz + dir * pc.sphere.w;
    const vec3 w = computeMappingTriplanarWeights(
        dir, ubo.triplanarThreshold, ubo.triplanarExponent);
    const int axis = videoBumpDominantAxis(w);
    return videoBumpHeightForRayLod(videoArray, pc.params.x,
                                    TEXTURE_MAPPING_TRIPLANAR, axis, basePoint,
                                    dir, mat, albedoLod);
}

void main() {
    const MaterialNamed mat = materialNamed(materials[pc.params.y]);
    const bool bumpActive = videoTestBumpActive(mat);
    const float worldScale = clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0);
    const float strength = clamp(mat.videoBumpStrength, 0.0, 4.0);
    const float spatialScale = clamp(mat.videoBumpSpatialScale, 0.1, 1000.0);
    // The geometry march samples a stable LOD averaging ~10% of the material
    // Spatial Scale (4 m at the 40 m test repeat): broad Albedo features drive
    // the displaced silhouette without texel/compression static folding into
    // micro-geometry. Shading uses the displayed colour LOD (detailLod below).
    const float geometryLod = log2(max(0.10 * float(textureSize(videoArray, 0).x), 1.0));
    // Exact height range: extraction/transformation is in [0,1], Height Offset
    // adds its clamped [-1,1] before the signed amplitude. The bound radius and
    // the empty inner radius both follow from this interval.
    const float offsetN = clamp(mat.videoBumpHeightOffset, -1.0, 1.0);
    const float amplitude = worldScale * strength;
    float hMin = 0.0;
    float hMax = 0.0;
    if (bumpActive) {
        const float lo = amplitude * offsetN;
        const float hi = amplitude * (1.0 + offsetN);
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
    if (bumpActive && innerRadius > 1e-4) {
        const float cInner = dot(oc, oc) - innerRadius * innerRadius;
        const float discInner = b * b - cInner;
        if (discInner > 0.0) {
            const float tInner = -b - sqrt(discInner);
            if (tInner > t0) tEnd = min(tEnd, tInner);
        }
    }
    if (tEnd <= t0) discard;

    // Fixed world-space march with a final bisection. The outer/inner bounds
    // enclose the whole surface shell, so raised/carved features cannot be
    // skipped; 256 samples resolve the 40 m test-sphere feature band even at the
    // maximum 100 m signed amplitude.
    const int kSteps = 256;
    const int kRefine = 8;
    float tPrev = t0;
    float fPrev = length(ro + rd * t0 - pc.sphere.xyz) - pc.sphere.w -
                  videoTestHeight(ro + rd * t0, mat, geometryLod);
    float tHit = 0.0;
    bool hit = false;
    if (fPrev <= 0.0) {
        // Camera already inside the displaced surface; no front intersection.
        discard;
    }
    for (int i = 1; i <= kSteps; ++i) {
        const float t = mix(t0, tEnd, float(i) / float(kSteps));
        const vec3 p = ro + rd * t;
        const float f = length(p - pc.sphere.xyz) - pc.sphere.w -
                        videoTestHeight(p, mat, geometryLod);
        if (f <= 0.0) {
            float a = tPrev;
            float bb = t;
            for (int k = 0; k < kRefine; ++k) {
                const float m = 0.5 * (a + bb);
                const vec3 pm = ro + rd * m;
                const float fm = length(pm - pc.sphere.xyz) - pc.sphere.w -
                                 videoTestHeight(pm, mat, geometryLod);
                if (fm > 0.0) a = m; else bb = m;
            }
            tHit = 0.5 * (a + bb);
            hit = true;
            break;
        }
        tPrev = t;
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
    const float heightAtHit = videoTestHeight(basePoint, mat, detailLod);

    // Tangent-plane normal of the radial height field. The height is anchored
    // to the base sphere, so central differences of H along the base tangent
    // frame give stable bump slopes without per-texel noise. The span covers
    // ~two texels of the displayed mip, clamped to 2%/10% of the Spatial Scale.
    const vec3 tangentAxis = abs(baseN.y) < 0.99 ? vec3(0.0, 1.0, 0.0)
                                                 : vec3(1.0, 0.0, 0.0);
    const vec3 tangent = normalize(cross(tangentAxis, baseN));
    const vec3 bitangent = cross(baseN, tangent);
    const float texelWorld = spatialScale * exp2(detailLod) /
        max(float(textureSize(videoArray, 0).x), 1.0);
    const float eps = clamp(2.0 * texelWorld, 0.02 * spatialScale,
                            0.10 * spatialScale);
    const float hTp = videoTestHeight(basePoint + tangent * eps, mat, detailLod);
    const float hTm = videoTestHeight(basePoint - tangent * eps, mat, detailLod);
    const float hBp = videoTestHeight(basePoint + bitangent * eps, mat, detailLod);
    const float hBm = videoTestHeight(basePoint - bitangent * eps, mat, detailLod);
    const float dHdu = (hTp - hTm) / (2.0 * eps);
    const float dHdv = (hBp - hBm) / (2.0 * eps);
    vec3 N = normalize(baseN - tangent * dHdu - bitangent * dHdv);

    const vec3 albedo = texture(videoArray, vec3(uv, float(pc.params.x))).rgb;
    const float roughness = clamp(
        textureLod(videoDerivedArray, vec3(uv, float(pc.params.x)), 0.0).a,
        0.0, 1.0);

    // Same ambient height modulation as the shared video bump model, using the
    // height field already evaluated at the hit.
    const float normalizedHeight = bumpActive && abs(amplitude) > 1e-6
        ? heightAtHit / amplitude : 0.0;
    const float heightTerm = bumpActive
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
