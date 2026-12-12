#version 450

// Analytic-SDF raymarched video test sphere. The Test scene forwards
// VideoSphere1/2/3 here (one fixed sphere of radius 40 at the origin); the
// fragment reconstructs the camera ray, folds the Albedo-derived height field
// into the sphere SDF:
//
//     F(p) = length(p - center) - radius - H(p)
//
// and intersects that displaced implicit surface. The hit point therefore
// changes the actual silhouette (raised features extend it, negative scales
// carve it), unlike a normal-only bump. The hit position, depth and normal all
// come from the same field. The sphere uses triplanar 0.1 UVs (one 10 m Albedo
// repeat, matching the default Spatial Scale).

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
    vec4 uvScale;   // xy = triplanar UV scale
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

float videoTestHeight(vec3 p, vec3 n, MaterialNamed mat) {
    if (!videoTestBumpActive(mat)) return 0.0;
    const vec3 w = computeMappingTriplanarWeights(
        n, ubo.triplanarThreshold, ubo.triplanarExponent);
    const int axis = videoBumpDominantAxis(w);
    return videoBumpHeightForRay(videoArray, pc.params.x,
                                 TEXTURE_MAPPING_TRIPLANAR, axis, p, n, mat);
}

void main() {
    const MaterialNamed mat = materialNamed(materials[pc.params.y]);
    const bool bumpActive = videoTestBumpActive(mat);
    const float worldScale = clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0);
    const float strength = clamp(mat.videoBumpStrength, 0.0, 4.0);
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

    // Camera ray from the same scene matrices the raster passes use.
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
    // skipped; 256 samples resolve the default 10 m feature band even at the
    // maximum 100 m signed amplitude.
    const int kSteps = 256;
    const int kRefine = 8;
    float tPrev = t0;
    float fPrev = length(ro + rd * t0 - pc.sphere.xyz) - pc.sphere.w -
                  videoTestHeight(ro + rd * t0,
                                  videoTestNormal(ro + rd * t0), mat);
    float tHit = 0.0;
    bool hit = false;
    if (fPrev <= 0.0) {
        // Camera already inside the displaced surface; no front intersection.
        discard;
    }
    for (int i = 1; i <= kSteps; ++i) {
        const float t = mix(t0, tEnd, float(i) / float(kSteps));
        const vec3 p = ro + rd * t;
        const vec3 n = videoTestNormal(p);
        const float f = length(p - pc.sphere.xyz) - pc.sphere.w -
                        videoTestHeight(p, n, mat);
        if (f <= 0.0) {
            float a = tPrev;
            float bb = t;
            for (int k = 0; k < kRefine; ++k) {
                const float m = 0.5 * (a + bb);
                const vec3 pm = ro + rd * m;
                const vec3 nm = videoTestNormal(pm);
                const float fm = length(pm - pc.sphere.xyz) - pc.sphere.w -
                                 videoTestHeight(pm, nm, mat);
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
    const float heightAtHit = videoTestHeight(hitPos, baseN, mat);

    // Normal of the displaced sphere: the exact implicit-surface gradient is
    // d(length(p - c)) - grad(H) = baseNormal - grad(H). Estimate grad(H) with
    // the regular-tetrahedron stencil so the shading normal follows the actual
    // bump slopes instead of the (noisy) derivative of the base-sphere term.
    const vec3 kTetra[4] = vec3[4](
        vec3( 0.57735026919,  0.57735026919,  0.57735026919),
        vec3( 0.57735026919, -0.57735026919, -0.57735026919),
        vec3(-0.57735026919,  0.57735026919, -0.57735026919),
        vec3(-0.57735026919, -0.57735026919,  0.57735026919));
    // Match the raster shader's 10%-of-spatial-scale derivative span: it
    // averages compression/texel noise so the broad Albedo pattern drives the
    // shading normal instead of per-texel static.
    const float h = max(0.10 * clamp(mat.videoBumpSpatialScale, 0.1, 1000.0), 0.01);
    vec3 gradHeight = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        const vec3 q = hitPos + kTetra[i] * h;
        const float hq = videoTestHeight(q, videoTestNormal(q), mat);
        gradHeight += (hq - heightAtHit) * kTetra[i];
    }
    gradHeight *= 3.0 / (4.0 * h);
    vec3 N = baseN - gradHeight;
    if (dot(N, N) < 1e-12) N = baseN;
    N = normalize(N);

    // Colour / roughness at the hit position with the material's triplanar
    // mapping (0.1 = 10 m repeat on the video test shapes).
    vec2 uvX, uvY, uvZ;
    vec3 w;
    computeMaterialUVs(TEXTURE_MAPPING_TRIPLANAR, pc.params.y, hitPos, N,
                       pc.uvScale.xy, ubo.triplanarThreshold,
                       ubo.triplanarExponent, uvX, uvY, uvZ, w);
    const vec2 uv = dominantMappingUV(w, uvX, uvY, uvZ);
    const vec3 albedo = texture(videoArray, vec3(uv, float(pc.params.x))).rgb;
    const float roughness = clamp(
        textureLod(videoDerivedArray, vec3(uv, float(pc.params.x)), 0.0).a,
        0.0, 1.0);

    // Same ambient height modulation as the raster video shader, using the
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
