#version 450

#include "../../ubo/WaterUBO.glsl"

#include "../../includes/Locations.glsl"
#include "../../includes/BlendModes.glsl"
#include "../../includes/DebugModes.glsl"
#include "../../includes/noise/Perlin.glsl"
#include "../../includes/weather/WindField.glsl"
#include "../../ubo/SkyUniform.glsl"
#include "../../ubo/MatrixLensFlareUniform.glsl"

// Wind debug clock (mainTime, seconds) + the atmosphere inputs and optional
// tree-emitter halo that the composite needs but the WaterUBO does not carry.
// Pushed per command buffer (64 B), so neither the sky UBO nor a new descriptor
// is involved for these.
layout(push_constant) uniform WindDebugPush {
    float windTime;        // offset  0
    vec3 sunDirection;     // offset 16  unit vector TOWARD the sun
    float dayFactor;       // offset 28  0 at night, 1 in full day
    vec4 emitterPositionRadius;  // offset 32  xyz world center, w halo radius (m)
    vec4 emitterColorIntensity;  // offset 48  rgb colour, w halo strength
    vec4 precipitation;          // offset 64  x rain intensity, y snow intensity, z lightning flash
    vec4 volumetricParams;       // offset 80  x active, y debug output, z cinematic tone map, w exposure
} windPush;

// Final compositing pass: Sky + Solid + Water + Brush
// Background pixels are filled with sky.
// Solid geometry pixels are used as-is.
// Water is composited on top using water alpha.
// Brush is composited on top with depth testing against both scene and water depth.
// Full composite order: sky -> solid -> vegetation -> brush -> water -> video ->
// generic SDF volume -> debug overlays -> wind debug overlay -> atmospheric SDF
// (7.5) -> tree-emitter halo (7.6) -> ground flying dust (7.7) -> atmosphere (8).

layout(set = 0, binding = 0) uniform sampler2D sceneColorTex;
layout(set = 0, binding = 1) uniform sampler2D sceneDepthTex;
layout(set = 0, binding = 2) uniform sampler2D waterColorTex;
layout(set = 0, binding = 3) uniform sampler2D brushColorTex;
layout(set = 0, binding = 4) uniform sampler2D brushDepthTex;

// Canonical water frame block (set=0 binding=5): the shared struct IS the
// block layout — no packed/named-view split.
layout(std140, set = 0, binding = 5) uniform WaterFrameBlock {
    WaterUBO ubo;
};

layout(set = 0, binding = 6) uniform sampler2D sceneSkyTex;
layout(set = 0, binding = 7) uniform sampler2D waterGeomDepthTex;
// Vegetation offscreen color + depth (decoupled from the solid pass so it can be
// rendered on a parallel async command buffer). Occlusion against solid geometry
// is resolved here by testing vegetation depth against the solid scene depth.
layout(set = 0, binding = 9) uniform sampler2D vegColorTex;
layout(set = 0, binding = 10) uniform sampler2D vegDepthTex;
// SDF debug cubes offscreen color + depth (own async command buffer / queue).
layout(set = 0, binding = 11) uniform sampler2D sdfColorTex;
layout(set = 0, binding = 12) uniform sampler2D sdfDepthTex;
// Mesh bounding boxes offscreen color + depth (own async command buffer / queue).
layout(set = 0, binding = 13) uniform sampler2D bboxColorTex;
layout(set = 0, binding = 14) uniform sampler2D bboxDepthTex;
// Water refraction/tint blur inputs (color attachments 1 and 2 of the water
// geometry pass):
//  body   = RGB refraction + tint body (pre-reflection), A = body weight
//           (coverage times the body's share of the final mix). Only this
//           body is blurred, so the reflection stays sharp.
//  column = R measured water depth (m), G = per-material blur radius (pixels,
//           0 = crisp), B/A unused.
layout(set = 0, binding = 15) uniform sampler2D waterBodyTex;
layout(set = 0, binding = 16) uniform sampler2D waterColumnTex;
// Generic SDF volume (fire/smoke/clouds) offscreen color (premultiplied-ish
// emission, A = opacity) + depth. Owned by SdfRenderer.
layout(set = 0, binding = 17) uniform sampler2D fireColorTex;
layout(set = 0, binding = 18) uniform sampler2D fireDepthTex;
// Video layer (Solid -> Water -> Video): rgb = video color, a = blend mode
// encoded as (mode + 1) / 32 (0 = no video on this pixel), plus its depth.
layout(set = 0, binding = 19) uniform sampler2D videoColorTex;
layout(set = 0, binding = 20) uniform sampler2D videoDepthTex;
// Shadow-aware volumetric sunlight output (RGB linear in-scatter, A luminance
// transmittance; debug views write their diagnostic colour into RGB).
layout(set = 0, binding = 22) uniform sampler2D volumetricTex;
// Matrix cinematic lens flare: sphere-only emissive source block + mask. The
// mask is rendered without glyphs so glyph pixels can never become flare
// sources; all flare terms are evaluated by this existing composite shader.
layout(std140, set = 0, binding = 42) uniform MatrixLensFlareBlock {
    MatrixLensFlareUniform matrixFlare;
};
layout(set = 0, binding = 43) uniform sampler2D matrixSourceMaskTex;

// ── Atmosphere ──────────────────────────────────────────────────────────────
// The canonical sky/cloud/atmosphere block, bound a second time here (same
// VkBuffer as the scene set's binding 6 — no extra upload). Needed because the
// post-process set is a different descriptor set layout from the scene set.
// Binding 21: the scene layout's free hole at 8 is deliberately not reused so
// the two layouts stay independently documented.
layout(std140, set = 0, binding = 21) uniform AtmosphereBlock {
    SkyUniform sky;
};

#include "../../includes/weather/Atmosphere.glsl"
#include "../../includes/weather/TerrainFog.glsl"
// Cloud sun transmittance (the same function terrain/vegetation use) for the
// fog in-scatter quadrature. Pulls the shared SDF/Perlin/WindField framework;
// binding 27 (wind field) is already part of this layout. The scene-UBO-based
// cloudShadowAt() wrapper is compiled out (this pass has no UniformObject).
#define CLOUDS_NO_SCENE_UBO
#include "../../includes/weather/Clouds.glsl"
// Adaptive bounded-medium integration (reuses Atmosphere.glsl + Clouds.glsl;
// no terrain traversal or new descriptor/binding is involved).
#include "../../includes/weather/MediumIntegration.glsl"
#include "../../includes/weather/AtmosphericSdf.glsl"
#include "../../includes/weather/Dust.glsl"

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

const float PI = 3.14159265358979;

vec2 dirToEquirectUV(vec3 dir) {
    vec2 uv;
    uv.x = atan(dir.z, dir.x) / (2.0 * PI) + 0.5;
    uv.y = acos(clamp(dir.y, -1.0, 1.0)) / PI;
    return uv;
}

// 5-stop heat ramp for a normalized scalar t in [0,1]:
// blue -> cyan -> green -> yellow -> red. Shared by the wind velocity heat
// volume and the velocity isosurface so both read the same speed scale.
vec3 windHeatRamp(float t) {
    t = clamp(t, 0.0, 1.0);
    return mix(vec3(0.1, 0.2, 0.9),
           mix(vec3(0.0, 0.9, 0.9),
           mix(vec3(0.1, 0.8, 0.2),
           mix(vec3(0.95, 0.85, 0.1), vec3(0.9, 0.1, 0.1),
               smoothstep(0.75, 1.0, t)),
               smoothstep(0.5, 0.75, t)),
               smoothstep(0.25, 0.5, t)),
               smoothstep(0.0, 0.25, t));
}

// Signed air compression of the shared wind field: compression = -div(v),
// positive where air converges (is squeezed), negative where it expands.
// Forward differences over eps metres; eps spans several metres so the
// resolved circulation (tornado inflow / updraft) dominates the
// high-frequency Perlin gust detail instead of being shredded by it.
float windCompression(vec3 p, float time) {
    const float eps = 2.5;
    vec3 v  = windSVF(p, time);
    vec3 vx = windSVF(p + vec3(eps, 0.0, 0.0), time);
    vec3 vy = windSVF(p + vec3(0.0, eps, 0.0), time);
    vec3 vz = windSVF(p + vec3(0.0, 0.0, eps), time);
    float div = (vx.x - v.x + vy.y - v.y + vz.z - v.z) / eps;
    return -div;
}

// ── Atmosphere helpers (post composite) ─────────────────────────────────────
// World position at an NDC depth for this pixel. Same reconstruction as the
// scene-depth ray above, factored so the fog distance can use the depth of
// whichever layer actually won the composite.
vec3 atmosphereWorldAt(vec2 ndc, float depth) {
    vec4 clip = vec4(ndc, depth, 1.0);
    vec4 w = ubo.invViewProjection * clip;
    return w.xyz / max(w.w, 1.0e-8);
}

// Cloud sun transmittance integrated along the fog segment [0, L] in N taps.
// This is the volumetric term: a ray that crosses a gap between clouds picks up
// sunlight, a ray under an overcast sky stays dark, so the fog in-scatter
// forms light shafts under cloud gaps. N is the quality tier
// (1 = single midpoint sample, 2..8 = stratified quadrature). Zero taps mean
// the Minimum graphics preset disabled atmospheric rays: skip the complete
// quadrature and keep only the analytic fog. The per-pixel jitter hides the
// banding of a coarse quadrature; it is a deterministic function of the pixel
// (no temporal noise, no flicker).
float atmosphereCloudTransmittance(vec3 origin, vec3 dir, float L, vec3 sunDir) {
    if (sky.volumetricShadowSteps < 0.5 ||
        sky.cloudsEnabled == 0u || sky.shadowStrength <= 0.001) return 1.0;
    int n = int(clamp(sky.volumetricShadowSteps, 1.0, 8.0));
    float jitter = fract(sdfHash(vec3(gl_FragCoord.xy * 0.71, 3.1)));
    float acc = 0.0;
    for (int i = 0; i < 8; ++i) {
        if (i >= n) break;
        float f = (float(i) + jitter) / float(n);
        vec3 p = origin + dir * (L * f);
        acc += cloudSunTransmittanceLite(p, sunDir);
    }
    return acc / float(n);
}

// Optional large-scale fog patchiness. A single low-frequency 3D noise sample
// at the segment midpoint scales the optical depth (0.2..2x): an
// approximation of a heterogeneous medium that keeps the closed-form
// transmittance and stays deterministic in world space (no swimming).
float atmosphereNoiseFactor(vec3 p) {
    float s = clamp(sky.fogNoiseStrength, 0.0, 0.8);
    if (s <= 0.001) return 1.0;
    float n = sdfNoise(p * (1.0 / 900.0));
    return 1.0 + (n * 2.0 - 1.0) * s;
}

// ── Matrix sphere-sourced cinematic lens flare ──────────────────────────────
// Deterministic optical layout evaluated in screen space from the projected
// sphere centre, the sphere-only source mask and the current camera. Ghosts
// lie on the source -> image-centre axis (mirrored through the centre), the
// anamorphic streak is horizontal, circular halos/starburst are restrained and
// weak chromatic dispersion offsets the R/B channels slightly. Never uses the
// sky sun-flare path and never samples glyphs.
float matrixFlareGlow(vec2 d, float haloR) {
    float r2 = dot(d, d);
    float hr2 = max(haloR * haloR, 1.0e-6);
    float core = exp(-r2 / (2.0 * hr2));
    float halo = 0.16 * exp(-r2 / (4.5 * hr2));
    return core + halo;
}

float matrixFlareStreak(vec2 d, float haloR, float streakLen) {
    float thickness = max(haloR * 0.042, 0.0010);
    float length = max(streakLen, 0.02);
    return exp(-abs(d.y) / thickness) * exp(-abs(d.x) / length);
}

float matrixFlareRing(vec2 d, float radius, float thickness) {
    float r = length(d);
    float rr = max(radius, 0.003);
    float ring = exp(-pow((r - rr) / max(thickness, 0.001), 2.0));
    float soft = exp(-r * r / (2.0 * rr * rr));
    return ring * 0.55 + soft * 0.45;
}

vec3 applyMatrixLensFlare(vec2 uv, vec3 finalColor, float sceneDepth) {
    if (matrixFlare.flareFlags.x < 0.5 || matrixFlare.flareFlags.z < 0.5)
        return finalColor;

    vec3 center = matrixFlare.sphereCenterRadius.xyz;
    float radius = max(matrixFlare.sphereCenterRadius.w, 0.001);
    vec4 clip = ubo.viewProjection * vec4(center, 1.0);
    if (clip.w <= 1.0e-4) return finalColor;
    vec2 srcUv = clip.xy / clip.w * 0.5 + 0.5;
    if (srcUv.x < 0.0 || srcUv.x > 1.0 || srcUv.y < 0.0 || srcUv.y > 1.0)
        return finalColor;

    // Occlusion against the scene: reconstruct the sphere front-shell depth
    // along the source ray and compare with the composed scene depth. If the
    // source is occluded by something closer, the configured strength attenuates
    // the flare.
    vec2 srcNdc = srcUv * 2.0 - 1.0;
    vec4 farPoint = ubo.invViewProjection * vec4(srcNdc, 1.0, 1.0);
    vec3 ro = ubo.viewPosition;
    vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);
    vec3 oc = ro - center;
    float rb = dot(oc, rd);
    float rc = dot(oc, oc) - radius * radius;
    float rh = rb * rb - rc;
    if (rh < 0.0) return finalColor;
    float tFront = -rb - sqrt(max(rh, 0.0));
    if (tFront <= 0.0) return finalColor;
    vec3 frontPoint = ro + rd * tFront;
    vec4 frontClip = ubo.viewProjection * vec4(frontPoint, 1.0);
    float frontDepth = frontClip.z / max(frontClip.w, 1.0e-4);
    float occluded = (sceneDepth < frontDepth - 0.006) ? 1.0 : 0.0;
    float occlusion = 1.0 - clamp(matrixFlare.flareFlags.y, 0.0, 1.0) * occluded;

    float projRadius = clamp(radius * abs(ubo.viewProjection[1][1]) /
                             max(clip.w, 1.0e-4) * 0.5, 0.004, 0.5);
    // Perspective/distance response: closer or longer-lens cameras enlarge the
    // projected sphere source and scale the optical halo/streak/ghosts.
    float perspective = clamp(projRadius / 0.30, 0.5, 2.0);
    float sampleStep = min(projRadius * 0.35, 0.05);
    float sourceMask = 0.0;
    sourceMask = max(sourceMask, texture(matrixSourceMaskTex, clamp(srcUv, vec2(0.0), vec2(1.0))).r);
    sourceMask = max(sourceMask, texture(matrixSourceMaskTex, clamp(srcUv + vec2(sampleStep, 0.0), vec2(0.0), vec2(1.0))).r);
    sourceMask = max(sourceMask, texture(matrixSourceMaskTex, clamp(srcUv - vec2(sampleStep, 0.0), vec2(0.0), vec2(1.0))).r);
    sourceMask = max(sourceMask, texture(matrixSourceMaskTex, clamp(srcUv + vec2(0.0, sampleStep), vec2(0.0), vec2(1.0))).r);
    sourceMask = max(sourceMask, texture(matrixSourceMaskTex, clamp(srcUv - vec2(0.0, sampleStep), vec2(0.0), vec2(1.0))).r);

    float threshold = clamp(matrixFlare.flareShape0.x, 0.0, 0.999);
    float energy = clamp((sourceMask - threshold) / max(1.0 - threshold, 1.0e-3), 0.0, 1.0);
    if (energy <= 1.0e-4) return finalColor;

    float intensity = max(matrixFlare.emissionColorIntensity.w, 0.0) *
                      max(matrixFlare.flareFlags.z > 0.5 ? 1.0 : 0.0, 0.0);
    intensity = max(intensity, 0.0) * clamp(perspective, 0.75, 1.25);
    float haloR = max(matrixFlare.flareShape0.y * perspective, 0.005);
    float streakIntensity = max(matrixFlare.flareShape0.z, 0.0);
    float streakLength = max(matrixFlare.flareShape0.w * perspective, 0.02);
    float ghostIntensity = max(matrixFlare.flareShape1.x, 0.0);
    int ghostCount = clamp(int(matrixFlare.flareShape1.y + 0.5), 0, 8);
    float chroma = clamp(matrixFlare.flareShape1.z, 0.0, 2.0);
    float starburst = max(matrixFlare.flareShape1.w, 0.0);

    vec3 flareTint = matrixFlare.emissionColorIntensity.rgb;
    float aspect = ubo.screenSize.x / max(ubo.screenSize.y, 1.0);
    vec2 d = (uv - srcUv) * vec2(aspect, 1.0);
    vec2 ca = vec2(chroma * haloR * 0.12, 0.0);

    float glowR = matrixFlareGlow(d + ca, haloR);
    float glowG = matrixFlareGlow(d, haloR);
    float glowB = matrixFlareGlow(d - ca, haloR);
    vec3 flare = flareTint * vec3(glowR, glowG, glowB) * 0.44;

    float streakR = matrixFlareStreak(d + ca, haloR, streakLength);
    float streakG = matrixFlareStreak(d, haloR, streakLength);
    float streakB = matrixFlareStreak(d - ca, haloR, streakLength);
    vec3 streakTint = mix(flareTint, vec3(0.58, 1.0, 0.68), 0.35);
    flare += streakTint * vec3(streakR, streakG, streakB) * (streakIntensity * 0.60);

    float ringR = matrixFlareRing(d + ca, haloR * 1.18, haloR * 0.16);
    float ringG = matrixFlareRing(d, haloR * 1.18, haloR * 0.16);
    float ringB = matrixFlareRing(d - ca, haloR * 1.18, haloR * 0.16);
    flare += flareTint * vec3(ringR, ringG, ringB) * 0.18;

    float angle = atan(d.y, d.x);
    float spikes = pow(abs(cos(angle * 4.0 + 0.3927)), 30.0) +
                   0.55 * pow(abs(cos(angle * 8.0 + 0.1963)), 44.0);
    float star = spikes * exp(-length(d) / max(haloR * 1.35, 0.01));
    flare += mix(flareTint, vec3(0.86, 1.0, 0.90), 0.35) *
             star * (starburst * 0.35);

    vec2 imageCentre = vec2(0.5);
    for (int i = 0; i < 8; ++i) {
        if (i >= ghostCount) break;
        float fi = float(i);
        float t = (fi + 1.0) / (float(ghostCount) + 1.0);
        vec2 ghostUv = mix(srcUv, 2.0 * imageCentre - srcUv, t);
        vec2 dg = (uv - ghostUv) * vec2(aspect, 1.0);
        float gr = haloR * (0.20 + 0.24 * fract(fi * 0.6180339 + 0.17));
        vec2 cg = vec2(chroma * gr * 0.10, 0.0);
        float gR = matrixFlareRing(dg + cg, gr, gr * 0.28) +
                   0.35 * exp(-dot(dg + cg, dg + cg) / (2.0 * gr * gr));
        float gG = matrixFlareRing(dg, gr, gr * 0.28) +
                   0.35 * exp(-dot(dg, dg) / (2.0 * gr * gr));
        float gB = matrixFlareRing(dg - cg, gr, gr * 0.28) +
                   0.35 * exp(-dot(dg - cg, dg - cg) / (2.0 * gr * gr));
        vec3 ghostTint = mix(vec3(0.28, 1.0, 0.46), vec3(0.18, 0.80, 1.0),
                             fract(fi * 0.431 + 0.21));
        ghostTint *= 0.70 + 0.30 * max(flareTint.g, 0.5);
        flare += ghostTint * vec3(gR, gG, gB) * (ghostIntensity * 0.42);
    }

    flare *= intensity * energy * occlusion;
    return finalColor + max(flare, vec3(0.0));
}

void main() {
    vec2 uv = gl_FragCoord.xy / ubo.screenSize;

    vec4 sceneColor = texture(sceneColorTex, uv);
    float sceneDepth = texture(sceneDepthTex, uv).r;
    // The octree trace stores far-plane hits one ULP below 1.0
    // (RM_MAX_HIT_DEPTH) so the split-shading pinned depth test accepts them
    // while misses stay at 1.0. Restore the historical 1.0 sky/far sentinel
    // for every post-process depth branch (atmosphere/occlusion) here.
    if (sceneDepth > 0.9999999) sceneDepth = 1.0;

    vec2 ndc = uv * 2.0 - 1.0;
    vec4 clipPos = vec4(ndc, sceneDepth, 1.0);
    vec4 worldPos = ubo.invViewProjection * clipPos;
    worldPos /= worldPos.w;
    vec3 viewDir = normalize(worldPos.xyz - ubo.viewPosition);

    vec2 skyUV = dirToEquirectUV(viewDir);
    vec3 skyColor = texture(sceneSkyTex, skyUV).rgb;

    // 1. Sky background
    vec3 baseColor = skyColor;
    // 2. Solid geometry (alpha > 0)
    float isSolid = sceneColor.a;
    baseColor = mix(baseColor, sceneColor.rgb, isSolid);

    // 2.5 Vegetation offscreen (decoupled from the solid pass). Composite it over
    // the solid, but hide fragments the solid geometry occludes (a solid surface
    // in front of the vegetation). The vegetation depth is also tracked as an
    // obstacle for the water/brush occlusion tests below.
    // M12 (perf report 22): when the veg targets are downscaled, take the
    // CLOSEST of the 2x2 depth taps. A single bilinear tap averages the
    // vegetation depth with the clear value (1.0) at silhouettes, reporting
    // the vegetation farther than it is and eroding thin grass edges against
    // the solid; the minimum keeps the near value (same safe direction as the
    // water-geometry-depth test below). At full resolution the flag is off and
    // the single tap is used unchanged.
    float vegDepth;
    float vegCoverage;
    if (ubo.vegetationScaled > 0.5) {
        vec2 vtexel = 1.0 / vec2(textureSize(vegDepthTex, 0));
        vec2 suv00 = clamp(uv + vec2(-vtexel.x, -vtexel.y), vec2(0.0), vec2(1.0));
        vec2 suv10 = clamp(uv + vec2( vtexel.x, -vtexel.y), vec2(0.0), vec2(1.0));
        vec2 suv01 = clamp(uv + vec2(-vtexel.x,  vtexel.y), vec2(0.0), vec2(1.0));
        vec2 suv11 = clamp(uv + vec2( vtexel.x,  vtexel.y), vec2(0.0), vec2(1.0));
        float vd00 = textureLod(vegDepthTex, suv00, 0.0).r;
        float vd10 = textureLod(vegDepthTex, suv10, 0.0).r;
        float vd01 = textureLod(vegDepthTex, suv01, 0.0).r;
        float vd11 = textureLod(vegDepthTex, suv11, 0.0).r;
        // Closest tap supplies both depth and COVERAGE. The target is cleared
        // to alpha 0, so a bilinear alpha averages a thin billboard's 1.0 with
        // the surrounding empty texels and fades it out (the billboard side
        // visibly lost density with distance while the larger impostor quads
        // survived). Taking the coverage from the same tap the depth came from
        // preserves the silhouette; the colour stays bilinear below for smooth
        // gradients.
        float bestDepth = vd00;
        vec2 bestUV = suv00;
        if (vd10 < bestDepth) { bestDepth = vd10; bestUV = suv10; }
        if (vd01 < bestDepth) { bestDepth = vd01; bestUV = suv01; }
        if (vd11 < bestDepth) { bestDepth = vd11; bestUV = suv11; }
        vegDepth = bestDepth;
        vegCoverage = textureLod(vegColorTex, bestUV, 0.0).a;
    } else {
        vegDepth = texture(vegDepthTex, uv).r;
        vegCoverage = textureLod(vegColorTex, uv, 0.0).a;
    }
    bool vegPresent = (vegDepth < 1.0);
    float obstacleDepth = sceneDepth;
    if (vegPresent) {
        obstacleDepth = min(obstacleDepth, vegDepth);
        vec4 vegColor = textureLod(vegColorTex, uv, 0.0);
        if (vegCoverage > 0.0 && !(sceneDepth < vegDepth)) {
            // The veg target stores premultiplied color (SRC_ALPHA blending so
            // overlapping flame planes saturate instead of blowing out to
            // white). Un-premultiply here; grass writes alpha 1 and is
            // unaffected. max() guards the divide (coverage > 0 above).
            baseColor = mix(baseColor, vegColor.rgb / max(vegCoverage, 1e-3), vegCoverage);
        }
    }
    // 3. Brush geometry overlay, composited BEFORE water: the water blend
    // below then covers whatever the brush wrote when the water surface is in
    // front of it, and leaves it visible when the brush is in front (its depth
    // joins the water's occluder test). Depth-tested against the scene
    // geometry here (solid + vegetation) — the water surface is deliberately
    // not an occluder at this point, that decision belongs to the water block.
    vec4 brushColor = texture(brushColorTex, uv);
    float brushDepth = 1.0;
    bool brushPresent = false;
    if (brushColor.a > 0.0) {
        // M9: explicit LOD (divergent flow, same argument as the other taps).
        brushDepth = textureLod(brushDepthTex, uv, 0.0).r;
        brushPresent = brushDepth < obstacleDepth;
        if (brushPresent) {
            baseColor = mix(baseColor, brushColor.rgb, ubo.brushAlpha);
        }
    }

    // 4. Water on top (of solid + vegetation + brush)
    vec4 waterColor = texture(waterColorTex, uv);
    float waterAlpha = waterColor.a;
    // Depth-guided water blur, performed here in the final pass. Only the
    // REFRACTION + TINT body (waterBodyTex.rgb) is blurred and re-inserted
    // with its stored weight (waterBodyTex.a = coverage * body share of the
    // mix), so the reflection lobe, specular highlights, caustics and foam
    // stay sharp. The per-material blur radius (waterColumnTex.g, computed by
    // the water shader from the measured depth and the layer's blur params)
    // sets the disc size, and a bilateral depth weight keeps the blur from
    // smearing across depth edges.
    // H4: waterBlurEnabled is false when no layer needs this blur, i.e. the
    // water pass bound the single-attachment variant and never wrote the
    // body/column targets. The whole block is then skipped so no body/column
    // fetch is executed; the alpha/occlusion path below is unaffected.
    if (waterAlpha > 0.0 && ubo.waterBlurEnabled > 0.5) {
        vec4 bodyCenter = textureLod(waterBodyTex, uv, 0.0);
        vec2 columnCenter = textureLod(waterColumnTex, uv, 0.0).rg;
        float blurPx = columnCenter.g;
        if (blurPx > 0.5 && bodyCenter.a > 1e-4) {
            vec2 texel = ubo.invScreenSize;
            // 9-tap disc: center + 4 axis at r + 4 diagonal at 0.7r.
            const vec2 kOffs[8] = vec2[8](
                vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
                vec2( 0.7,  0.7), vec2(-0.7,  0.7), vec2( 0.7, -0.7), vec2(-0.7, -0.7));
            vec3 accBody = bodyCenter.rgb * bodyCenter.a;
            float wsum = bodyCenter.a;
            for (int i = 0; i < 8; ++i) {
                vec2 suv = clamp(uv + kOffs[i] * texel * blurPx, vec2(0.001), vec2(0.999));
                vec4 s = textureLod(waterBodyTex, suv, 0.0);
                float columnS = textureLod(waterColumnTex, suv, 0.0).r;
                // Bilateral depth weight: preserve depth edges (shoreline).
                float depthW = exp(-abs(columnS - columnCenter.r) * 0.5);
                float w = s.a * depthW;
                accBody += s.rgb * w;
                wsum += w;
            }
            vec3 blurredBody = accBody / max(wsum, 1e-4);
            // Replace only the body's share of the composed pixel: the
            // reflection and surface terms in waterColor are untouched.
            waterColor.rgb = max(waterColor.rgb + bodyCenter.a * (blurredBody - bodyCenter.rgb),
                                 vec3(0.0));
        }
    }
    // Occlusion against solids (and vegetation): the water pass no longer samples
    // the solid depth texture (so it can be recorded/rendered independently of the
    // solid pass), so the depth test against solid geometry is resolved here
    // instead. If a solid surface (or vegetation) is in front of the water
    // surface, hide the water fragment.
    // The water geometry depth target may be smaller than the screen
    // (Settings::waterRenderScale), so a single bilinear tap would interpolate
    // across the water/clear edge and report the water FARTHER than it is -
    // which would hide water that is actually in front of the obstacle. Take the
    // CLOSEST of the 2x2 taps instead: the closer depth keeps the water, the
    // safe direction. Skipped where there is no water at all, so non-water
    // pixels pay nothing.
    // Only valid when the water pass actually wrote its geometry-depth target:
    // the single-attachment (body/column-less) variant that Minimal binds never
    // writes it, so this test compared against whatever the target last held
    // and hid the water entirely - black water in Minimal, correct in Maximum,
    // which is the signature that led here. waterBlurEnabled is exactly "the
    // aux attachments were written this frame" (H4).
    // Rasterized water-surface depth (valid only when the aux attachments
    // were written this frame). Kept in scope so the SDF composite below can
    // depth-test against the VISIBLE water surface in addition to
    // solids/vegetation.
    float waterSurfaceDepth = 1.0;
    if (waterAlpha > 0.0 && ubo.waterBlurEnabled > 0.5) {
        vec2 wtexel = 1.0 / vec2(textureSize(waterGeomDepthTex, 0));
        // M9: explicit LOD (divergent flow — implicit derivatives are
        // undefined here and go wrong exactly at water silhouettes).
        float wd00 = textureLod(waterGeomDepthTex, clamp(uv + vec2(-wtexel.x, -wtexel.y), vec2(0.0), vec2(1.0)), 0.0).r;
        float wd10 = textureLod(waterGeomDepthTex, clamp(uv + vec2( wtexel.x, -wtexel.y), vec2(0.0), vec2(1.0)), 0.0).r;
        float wd01 = textureLod(waterGeomDepthTex, clamp(uv + vec2(-wtexel.x,  wtexel.y), vec2(0.0), vec2(1.0)), 0.0).r;
        float wd11 = textureLod(waterGeomDepthTex, clamp(uv + vec2( wtexel.x,  wtexel.y), vec2(0.0), vec2(1.0)), 0.0).r;
        float waterGeomDepth = min(min(wd00, wd10), min(wd01, wd11));
        // Occluders in front of the water surface: solid + vegetation depth and
        // the brush overlay (composited before this block). A brush fragment in
        // front of the water keeps the water off that pixel, so the brush stays
        // visible; where the water surface is in front, the water blends over
        // the brush instead (underwater brush seen through the surface).
        float waterOccluder = obstacleDepth;
        if (brushPresent) waterOccluder = min(waterOccluder, brushDepth);
        if (waterGeomDepth < 1.0 && waterOccluder < waterGeomDepth) {
            waterAlpha = 0.0;
        } else if (waterGeomDepth < 1.0) {
            // Water remains visible: its surface is a valid occluder for the
            // SDF composite below (grass behind water must stay hidden).
            waterSurfaceDepth = waterGeomDepth;
        }
    }
    vec3 afterWater = mix(baseColor, waterColor.rgb, waterAlpha);

    // 4b. Video layer: composited after solid + water (Solid -> Water -> Video).
    // The video pass writes the material's albedo in rgb and its blend mode in
    // alpha (encoded as (mode + 1) / 32; 0 = no video). Every mode from
    // BlendModes.glsl (Darken .. Luminosity) is applied against the composed
    // scene color, and the video depth is occluded by the solid/vegetation
    // obstacle depth like the other offscreen overlays.
    vec3 finalColor = afterWater;
    {
        const vec4 videoSample = texture(videoColorTex, uv);
        const int videoMode = int(round(videoSample.a * 32.0)) - 1;
        if (videoMode >= 0) {
            const float videoDepth = texture(videoDepthTex, uv).r;
            if (videoDepth < 1.0 && !(obstacleDepth < videoDepth)) {
                finalColor = blendModeColor(videoMode, finalColor, clamp(videoSample.rgb, 0.0, 1.0));
            }
        }
    }

    // (The brush overlay was composited in step 3, before water: see the
    // depth-ordered composite note there.)

    // 5. Generic SDF volume (fire): emissive accumulation composited by depth.
    // The volume target stores front-to-back accumulation whose rgb is
    // already transmittance-weighted, so the correct OVER is
    // dst*(1-a) + src (a plain mix() would dim the fire twice).
    // Occluder depth includes the visible water surface: SDF grass (and every
    // generic SDF) behind water must not composite over it. The brush overlay
    // is a depth participant too (composited in step 3), so an SDF volume
    // behind the brush stays behind it.
    float sdfObstacleDepth = min(obstacleDepth, waterSurfaceDepth);
    if (brushPresent) sdfObstacleDepth = min(sdfObstacleDepth, brushDepth);
    float fireDepth = texture(fireDepthTex, uv).r;
    if (fireDepth < 1.0 && !(sdfObstacleDepth < fireDepth)) {
        vec4 fireColor = textureLod(fireColorTex, uv, 0.0);
        float fa = clamp(fireColor.a, 0.0, 1.0);
        if (fa > 0.0) {
            finalColor = finalColor * (1.0 - fa) + fireColor.rgb;
        }
    }

    // 6. Debug overlays (SDF cubes + mesh bounding boxes) — composited after the
    // brush so they sit on top, but still occluded by solid + vegetation + water
    // geometry. Both render to their own offscreen depth; we hide a debug
    // fragment that is behind the current obstacle (solid/vegetation/water)
    // surface.
    float sdfDepth = texture(sdfDepthTex, uv).r;
    if (sdfDepth < 1.0 && !(sdfObstacleDepth < sdfDepth)) {
        // M9: explicit LOD (divergent flow, same argument as above).
        vec4 sdfColor = textureLod(sdfColorTex, uv, 0.0);
        if (sdfColor.a > 0.0) {
            finalColor = mix(finalColor, sdfColor.rgb, sdfColor.a);
        }
    }
    float bboxDepth = texture(bboxDepthTex, uv).r;
    if (bboxDepth < 1.0 && !(obstacleDepth < bboxDepth)) {
        // M9: explicit LOD (divergent flow, same argument as above).
        vec4 bboxColor = textureLod(bboxColorTex, uv, 0.0);
        if (bboxColor.a > 0.0) {
            finalColor = mix(finalColor, bboxColor.rgb, bboxColor.a);
        }
    }

    // 7. Wind debug raymarch overlay (ray marching widget, Wind Debug).
    // Modes: 1 = velocity heat volume, 2 = velocity isosurface,
    // 3 = air-compression heat volume, 4 = normalized direction volume.
    // The volume modes accumulate front-to-back emission along the view ray
    // and are clipped at the solid scene depth, so the field reads as a 3D
    // heat map inside the scene instead of a flat screen overlay. Fully
    // gated: identical output when the mode is 0 (off).
    const float windMode = windField.counts.y;
    if (windMode > 0.5) {
        // View ray through the volume. No derivatives used by the field
        // sampling itself, so divergent flow is safe without explicit LOD.
        vec3 wdir = (dot(viewDir, viewDir) > 1e-12) ? normalize(viewDir) : vec3(0.0, 0.0, 1.0);
        vec3 wpos0 = ubo.viewPosition;
        // March at most 400 m of air, but stop the volume at the solid scene
        // surface so foreground geometry is not tinted (sky keeps 400 m).
        float windMaxT = 400.0;
        if (sceneDepth < 1.0) {
            float sceneDist = length(worldPos.xyz - wpos0);
            if (sceneDist > 0.0) windMaxT = min(windMaxT, sceneDist);
        }

        if (windMode < 1.5) {
            // 7a. Velocity heat volume: density ∝ speed, heat color 0..40 m/s
            // (blue = calm, red = storm force). Front-to-back over-composite.
            const int steps = 28;
            float stepLen = windMaxT / float(steps);
            vec3 acc = vec3(0.0);
            float trans = 1.0;
            for (int wi = 0; wi < steps; ++wi) {
                vec3 sp = wpos0 + wdir * (stepLen * (float(wi) + 0.5));
                float ws = length(windSVF(sp, windPush.windTime));
                // isnan guard: a poisoned sample must not blank the overlay.
                if (!isnan(ws)) {
                    float a = 1.0 - exp(-ws * 1.5e-4 * stepLen);
                    acc += windHeatRamp(ws / 40.0) * a * trans;
                    trans *= 1.0 - a;
                    if (trans < 0.02) break;
                }
            }
            finalColor = finalColor * trans + acc;
        } else if (windMode < 2.5) {
            // 7b. Velocity isosurface: SDF d(p) = iso - |wind|, rooted by
            // fixed march + bisection. Renders the surface where the wind
            // speed equals the iso by speed (heat) and direction.
            float iso = max(windField.counts.z, 0.0);
            float prevT = 0.0;
            float prevD = iso - length(windSVF(wpos0, windPush.windTime));
            bool hitS = false;
            vec3 hitP = wpos0;
            for (int wi = 1; wi <= 48; ++wi) {
                float tS = 400.0 * float(wi) / 48.0;
                vec3 sp = wpos0 + wdir * tS;
                vec3 wv = windSVF(sp, windPush.windTime);
                float dS = iso - (isnan(length(wv)) ? 1e5 : length(wv));
                if (prevD > 0.0 && dS <= 0.0) {
                    // Bisection refine: 6 halvings on the bracket.
                    float ta = prevT;
                    float tb = tS;
                    for (int bi = 0; bi < 6; ++bi) {
                        float tm = 0.5 * (ta + tb);
                        vec3 pm = wpos0 + wdir * tm;
                        float dm = iso - length(windSVF(pm, windPush.windTime));
                        if (dm > 0.0) {
                            ta = tm;
                        } else {
                            tb = tm;
                        }
                    }
                    hitP = wpos0 + wdir * (0.5 * (ta + tb));
                    hitS = true;
                    break;
                }
                prevT = tS;
                prevD = dS;
            }
            if (hitS) {
                vec3 hv = windSVF(hitP, windPush.windTime);
                float hs = length(hv);
                vec3 dirCol = (hs > 1e-4) ? (hv / max(hs, 1e-4)) * 0.5 + 0.5 : vec3(0.5);
                finalColor = mix(finalColor,
                    mix(windHeatRamp(hs / 40.0), dirCol, 0.5), 0.8);
            }
        } else if (windMode < 3.5) {
            // 7c. Air-compression heat volume: signed -div(v) from the
            // analytic field. Red = converging (compressed) air, blue =
            // expanding air; neutral air contributes no opacity. 1 s^-1 is
            // full saturation (tornado inflow sits around 0.8 s^-1).
            const int steps = 24;
            const float kRange = 1.0; // s^-1 at full saturation
            float stepLen = windMaxT / float(steps);
            vec3 acc = vec3(0.0);
            float trans = 1.0;
            for (int wi = 0; wi < steps; ++wi) {
                vec3 sp = wpos0 + wdir * (stepLen * (float(wi) + 0.5));
                float c = windCompression(sp, windPush.windTime);
                if (!isnan(c)) {
                    float cm = clamp(abs(c) / kRange, 0.0, 1.0);
                    float a = 1.0 - exp(-abs(c) * 4.0e-3 * stepLen);
                    vec3 col = (c >= 0.0)
                        ? mix(vec3(1.0, 0.9, 0.3), vec3(1.0, 0.1, 0.0), cm)
                        : mix(vec3(0.4, 1.0, 1.0), vec3(0.05, 0.15, 1.0), cm);
                    acc += col * a * trans;
                    trans *= 1.0 - a;
                    if (trans < 0.02) break;
                }
            }
            finalColor = finalColor * trans + acc;
        } else {
            // 7d. Normalized velocity direction volume: RGB = dir * 0.5 + 0.5
            // in world axes, density ∝ speed so calm air stays transparent.
            const int steps = 28;
            float stepLen = windMaxT / float(steps);
            vec3 acc = vec3(0.0);
            float trans = 1.0;
            for (int wi = 0; wi < steps; ++wi) {
                vec3 sp = wpos0 + wdir * (stepLen * (float(wi) + 0.5));
                vec3 wv = windSVF(sp, windPush.windTime);
                float ws = length(wv);
                if (!isnan(ws) && ws > 1e-4) {
                    float a = 1.0 - exp(-ws * 1.5e-4 * stepLen);
                    vec3 col = (wv / ws) * 0.5 + 0.5;
                    acc += col * (a * trans);
                    trans *= 1.0 - a;
                    if (trans < 0.02) break;
                }
            }
            finalColor = finalColor * trans + acc;
        }
    }

    // 7.5 Atmospheric SDF weather mode: raymarched repetitions of a brush SDF
    // composited before step 8's atmosphere/fog. Foreground solid /
    // vegetation / water / brush depth (sdfObstacleDepth) clips the ray, so
    // occluded shapes stay behind the scene while sky rays reach maxDistance.
    // Gated by sky.atmSdfMode.x: disabled mode costs one uniform compare.
    if (sky.atmSdfMode.x > 0.5) {
        vec3 sdfOrigin = ubo.viewPosition;
        vec3 sdfDir = (dot(viewDir, viewDir) > 1e-12) ? normalize(viewDir) : vec3(0,0,1);
        float sdfMaxT = max(sky.atmSdfLayout.z, 0.0);
        if (sdfObstacleDepth < 1.0) {
            vec3 occluderWorld = atmosphereWorldAt(ndc, sdfObstacleDepth);
            float occluderDist = length(occluderWorld - sdfOrigin);
            sdfMaxT = min(sdfMaxT, occluderDist);
        }
        vec3 sdfSun = windPush.sunDirection;
        float sdfSunLen = length(sdfSun);
        if (sdfSunLen > 1.0e-4) sdfSun /= sdfSunLen; else sdfSun = vec3(0.0,1.0,0.0);
        vec4 atmosphereSdf = raymarchAtmosphericSdf(sdfOrigin, sdfDir, sdfMaxT,
                                                    skyColor, finalColor, sdfSun,
                                                    clamp(windPush.dayFactor,0.0,1.0),
                                                    windPush.windTime);
        if (atmosphereSdf.a > 0.0) {
            finalColor = mix(finalColor, atmosphereSdf.rgb, atmosphereSdf.a);
        }
    }

    // 7.6 Tree light halo: additive soft glow around an emitter world point,
    // occluded softly by foreground solid/vegetation/water/brush depth.
    // Runs before step 8 so atmosphere/fog also applies to the glow.
    // Gated by intensity: disabled mode costs one compare.
    if (windPush.emitterColorIntensity.w > 1.0e-4) {
        vec3 emitterWorld = windPush.emitterPositionRadius.xyz;
        float radius = max(windPush.emitterPositionRadius.w, 1.0e-3);
        vec3 origin = ubo.viewPosition;
        vec3 toEmitter = emitterWorld - origin;
        float tEmitter = dot(toEmitter, viewDir);
        if (tEmitter > 0.0) {
            float perp2 = max(dot(toEmitter, toEmitter) - tEmitter * tEmitter, 0.0);
            float x2 = perp2 / (radius * radius);
            float core = exp(-1.8 * x2);
            float halo = 1.0 / (1.0 + 3.0 * x2);
            float glow = 0.55 * core + 0.45 * halo;
            float visibility = 1.0;
            if (sdfObstacleDepth < 1.0) {
                vec3 occluder = atmosphereWorldAt(ndc, sdfObstacleDepth);
                float occluderDist = length(occluder - origin);
                visibility = smoothstep(tEmitter - radius, tEmitter + 0.5 * radius, occluderDist);
            }
            finalColor += windPush.emitterColorIntensity.rgb *
                          (windPush.emitterColorIntensity.w * glow * visibility);
        }
    }

    // 7.7 Ground flying dust: procedural 3D-noise/FBM/turbulence volume.
    // Composited before step 8 so fog applies to the dust as well.
    // Gated by sky.dustMode.x: disabled mode costs one uniform compare.
    if (sky.dustMode.x > 0.5) {
        vec3 dustDir = normalize(viewDir);
        float dustMaxT = max(sky.dustMode.z, 0.0);
        if (sdfObstacleDepth < 1.0) {
            vec3 dustOccluder = atmosphereWorldAt(ndc, sdfObstacleDepth);
            dustMaxT = min(dustMaxT, length(dustOccluder - ubo.viewPosition));
        }
        vec3 dustSun = windPush.sunDirection;
        float dustSunLen = length(dustSun);
        if (dustSunLen > 1.0e-4) dustSun /= dustSunLen; else dustSun = vec3(0.0, 1.0, 0.0);
        vec4 dust = raymarchGroundDust(ubo.viewPosition, dustDir, dustMaxT,
                                       skyColor, dustSun,
                                       clamp(windPush.dayFactor, 0.0, 1.0),
                                       windPush.windTime);
        if (dust.a > 0.0) {
            finalColor = finalColor * (1.0 - dust.a) + dust.rgb;
        }
    }

    // 7.8 Matrix cinematic lens flare (sphere-only source mask, screen-space
    // optical components, integrated in this composite pass).
    if (matrixFlare.flareFlags.z > 0.5) {
        finalColor = applyMatrixLensFlare(uv, finalColor, sceneDepth);
    }

    // 8. Atmosphere: aerial perspective + cloud-shadowed volumetric in-scatter.
    // Applied exactly ONCE, here, on the fully composed scene colour (solid +
    // vegetation + brush + water + overlays, including the atmospheric SDF,
    // tree halo and ground dust), so no surface is fogged twice and
    // the cost is independent of how many materials are on screen.
    // Sky pixels (nothing at finite depth) are skipped: the sky probe already
    // contains its own Rayleigh/Mie gradient, sun disc and raymarched clouds,
    // and the in-scatter below is tied to that same sky radiance, so distant
    // geometry fades into it with no horizon seam.
    //
    // Unified ray transport (C): when the adaptive-medium bit is set, the
    // analytic full-ray step is replaced by the bounded adaptive segment
    // integrator from MediumIntegration.glsl. The segment budget, optical-depth
    // quantiles and cloud-shadow taps are all bounded; the default reference
    // path keeps applyAtmosphere()/atmosphereCloudTransmittance() untouched.
    const uint transportFlags = sceneUbo.rayTransport.x;
    const bool adaptiveMedium =
        (transportFlags & RM_MEDIUM_ADAPTIVE_FLAG) != 0u;
    float mediumUsedSteps = 0.0;
    float mediumTransmittance = 1.0;
    const bool volumetricActive = windPush.volumetricParams.x > 0.5;
    if (matrixFlare.flareFlags.z > 0.5) {
        // Matrix stage is isolated: background/shell/glyphs are composed in the
        // solid target and the sphere flare is added above; skip the analytic /
        // volumetric atmosphere so no sky, horizon or fog appears.
    } else if (volumetricActive) {
        // Shadow-aware volumetric pass: its in-scatter already includes the
        // atmosphere ambient/fog terms and scene/cloud-shadowed sunlight, so
        // it replaces the analytic step 8 (no double-counted fog). Its
        // transmittance attenuates the composed scene colour.
        vec4 vol = texture(volumetricTex, uv);
        if (windPush.volumetricParams.y > 0.5) {
            outColor = vec4(max(vol.rgb, vec3(0.0)), 1.0);
            return;
        }
        finalColor = finalColor * clamp(vol.a, 0.0, 1.0) +
                     max(vol.rgb, vec3(0.0));
    } else if (sky.atmosphereEnabled != 0u) {
        float atmDepth = min(obstacleDepth, waterSurfaceDepth);
        if (brushPresent) atmDepth = min(atmDepth, brushDepth);
        if (atmDepth < 1.0) {
            vec3 atmWorld = atmosphereWorldAt(ndc, atmDepth);
            vec3 atmOrigin = ubo.viewPosition;
            vec3 atmDelta = atmWorld - atmOrigin;
            float atmDist = length(atmDelta);
            // Guard the normalize: a zero/degenerate push (first frame before
            // the light is set up) must skip the atmosphere, not produce NaN.
            float sunLen = length(windPush.sunDirection);
            if (atmDist > 1.0e-3 && sunLen > 1.0e-4) {
                vec3 sunDir = windPush.sunDirection / sunLen;
                vec3 atmDir = atmDelta / atmDist;
                float dayF = clamp(windPush.dayFactor, 0.0, 1.0);
                if (adaptiveMedium) {
                    float mediumBudget = float(clamp(sceneUbo.rayTransport.y,
                                                     2u, 16u));
                    float mediumEps = ((transportFlags & 8u) != 0u)
                        ? clamp(sceneUbo.rayTransportParams.x, 0.0, 0.05)
                        : 1.0e-4;
                    finalColor = rmIntegrateAtmosphereAdaptive(
                        finalColor, atmOrigin, atmDir, atmDist, skyColor,
                        sunDir, dayF, mediumBudget, mediumEps,
                        mediumUsedSteps, mediumTransmittance);
                } else {
                    float cloudT = atmosphereCloudTransmittance(atmOrigin, atmDir,
                                                                atmDist, sunDir);
                    float noiseF = atmosphereNoiseFactor(
                        atmOrigin + atmDir * min(atmDist * 0.5, sky.fogMaxDistance));
                    finalColor = applyAtmosphere(finalColor, atmOrigin, atmDir, atmDist,
                                                 skyColor, sunDir, cloudT, dayF, noiseF);
                }
            }
        }
    }

    // 8.25 Phase 9 terrain-aware local/valley fog: bounded taps against the
    // climate fog map's terrain height and humidity/fog potential. Runs on top
    // of the global atmosphere (and after a volumetric pass, if active) for
    // finite-depth pixels only; skipped when no fog map is bound.
    if (matrixFlare.flareFlags.z < 0.5 &&
        sky.atmosphereEnabled != 0u &&
        sky.atmosphereFogMap.x > 0.5 && sky.atmosphereFog.x > 0.0) {
        float localDepth = min(obstacleDepth, waterSurfaceDepth);
        if (brushPresent) localDepth = min(localDepth, brushDepth);
        if (localDepth < 1.0) {
            vec3 localWorld = atmosphereWorldAt(ndc, localDepth);
            vec3 localOrigin = ubo.viewPosition;
            vec3 localDelta = localWorld - localOrigin;
            float localDist = length(localDelta);
            float sunLen = length(windPush.sunDirection);
            if (localDist > 1.0e-3 && sunLen > 1.0e-4) {
                vec3 sunDir = windPush.sunDirection / sunLen;
                vec3 localDir = localDelta / localDist;
                float cloudT = atmosphereCloudTransmittance(
                    localOrigin, localDir, min(localDist, sky.fogMaxDistance),
                    sunDir);
                finalColor = applyTerrainFog(
                    finalColor, localOrigin, localDir, localDist, skyColor,
                    sunDir, cloudT, clamp(windPush.dayFactor, 0.0, 1.0));
            }
        }
    }

    // 8.5 Climate precipitation and lightning overlay (GPU procedural effect,
    // no CPU particle simulation). Phase 9: perspective-correct depth-layered
    // rain/snow with wind tilt, drop/flake size, quality-scaled density, depth
    // occlusion against the composed scene and atmospheric visibility fade.
    {
        float rainAmount = clamp(max(windPush.precipitation.x, sky.precipitationFx.x), 0.0, 4.0);
        float snowAmount = clamp(windPush.precipitation.y, 0.0, 2.5);
        // Phase 6 spatial precipitation distribution: when dynamic weather is
        // active, sample the shared cloud weather field at the low-cloud
        // interaction point along the view ray. Legacy/disabled evolution
        // keeps the factor exactly 1 (uniform overlay).
        float localPrecipFactor = 1.0;
        if (sky.cloudDynamicsA.x > 0.5) {
            vec3 pdir = normalize(viewDir);
            vec3 probePos = ubo.viewPosition + pdir * 1200.0;
            float cloudY = sky.lowBaseHeight + sky.lowThickness * 0.35;
            if (abs(pdir.y) > 0.015) {
                float tCloud = (cloudY - ubo.viewPosition.y) / pdir.y;
                if (tCloud > 0.0 && tCloud < 40000.0) {
                    probePos = ubo.viewPosition + pdir * tCloud;
                }
            }
            CloudWeatherMod wmPrecip = cloudWeatherMods(probePos.xz, 0);
            localPrecipFactor = clamp(wmPrecip.precip, 0.0, 1.5);
        }
        rainAmount *= localPrecipFactor;
        snowAmount *= localPrecipFactor;
        float flash = clamp(max(windPush.precipitation.z, sky.lightningColorFlash.w), 0.0, 4.0);
        float boltWidth = clamp(windPush.precipitation.w, 0.2, 4.0);
        float t = windPush.windTime;
        vec2 screen = max(ubo.screenSize, vec2(1.0));
        vec2 p = gl_FragCoord.xy / screen.y;
        float precipDepth = min(obstacleDepth, waterSurfaceDepth);
        if (brushPresent) precipDepth = min(precipDepth, brushDepth);
        float precipDist = precipDepth < 1.0
            ? length(atmosphereWorldAt(ndc, precipDepth) - ubo.viewPosition)
            : 200.0;
        float qualityTier = clamp(sky.atmosphereQualityParams.x, 0.0, 3.0);
        int precipLayers = int(clamp(2.0 + qualityTier * 2.0, 2.0, 8.0));
        float densityScale = clamp(sky.atmosphereQualityParams.z, 0.25, 2.0);
        float dropSize = clamp(sky.precipitationParams.x, 0.2, 4.0);
        float windStrength = max(sky.precipitationParams.y, 0.0);
        float visibility = clamp(sky.precipitationParams.z, 0.05, 1.0);
        float visTau = max(
            sky.fogDensity * exp(-sky.fogHeightFalloff *
                (ubo.viewPosition.y - sky.fogReferenceAltitude)) +
            sky.fogDistanceDensity + sky.atmosphereFog.x * 0.35, 1.0e-5);
        vec3 windV = windSVF(ubo.viewPosition + viewDir * 12.0, t);
        vec2 manualDir = vec2(sin(sky.precipitationParams.w),
                              cos(sky.precipitationParams.w));
        vec2 windXZ = vec2(windV.x, windV.z) * 0.55 +
                      manualDir * (windStrength * 0.85);
        if (rainAmount > 0.001) {
            float density = clamp(sky.precipitationFx.y, 0.0, 1.5);
            float fallSpeed = clamp(sky.precipitationFx.z, 0.5, 30.0);
            float turb = clamp(sky.precipitationFx.w, 0.0, 1.5);
            float baseFreq = mix(22.0, 36.0, clamp(density / 1.5, 0.0, 1.0));
            const float refDepth = 8.0;
            float acc = 0.0;
            float windTilt = clamp(windXZ.x / max(fallSpeed, 0.5) * 0.55,
                                   -0.45, 0.45);
            for (int i = 0; i < 8; ++i) {
                if (i >= precipLayers) break;
                float fi = float(i);
                float depth = 2.2 * pow(30.0 / 2.2,
                    (fi + 0.5) / float(precipLayers));
                if (depth > precipDist) continue;
                float layerScale = depth / refDepth;
                float fallPhase = t * fallSpeed * baseFreq / refDepth * 0.34;
                vec2 cellUV = p * baseFreq * layerScale;
                cellUV.y -= fallPhase;
                cellUV.x -= t * windXZ.x * baseFreq / refDepth * 0.08;
                // Wind turbulence perturbs horizontal lanes organically.
                cellUV.x += sin(cellUV.y * 0.17 + fi * 1.9 + t * 2.1) *
                            turb * 0.18;
                vec2 cell = floor(cellUV);
                vec2 f = fract(cellUV) - 0.5;
                float h = sdfHash(vec3(cell, fi * 19.0 + 11.0));
                float h2 = sdfHash(vec3(cell, fi * 19.0 + 13.0));
                float threshold = mix(0.88, 0.44,
                    clamp(density * densityScale, 0.0, 1.2));
                if (h > threshold) {
                    float windTiltLayer = windTilt +
                        sin(t * 3.1 + fi * 1.3) * turb * 0.05;
                    float sx = f.x - f.y * windTiltLayer;
                    float width = mix(0.032, 0.070,
                        clamp((dropSize - 0.2) / 3.8, 0.0, 1.0) * 0.5 +
                        h2 * 0.3);
                    float streak = smoothstep(width, width * 0.15, abs(sx)) *
                                   smoothstep(0.48, 0.10, abs(f.y));
                    float fogAtt = exp(-depth * visTau * 1.25) *
                                   (0.30 + 0.70 * visibility);
                    float nearFade = smoothstep(0.0, 2.5, precipDist - depth);
                    acc += (0.45 + 0.55 * h2) * streak * fogAtt * nearFade;
                }
            }
            float a = clamp(acc * rainAmount * (0.16 + 0.07 * qualityTier),
                            0.0, 0.72);
            finalColor = mix(finalColor, vec3(0.60, 0.69, 0.80), a);
        }
        if (snowAmount > 0.001) {
            float density = clamp(sky.precipitationFx.y, 0.0, 1.5);
            float baseFreq = mix(30.0, 42.0, clamp(density / 1.5, 0.0, 1.0));
            const float refDepth = 8.0;
            float acc = 0.0;
            for (int i = 0; i < 8; ++i) {
                if (i >= precipLayers) break;
                float fi = float(i);
                float depth = 2.4 * pow(28.0 / 2.4,
                    (fi + 0.5) / float(precipLayers));
                if (depth > precipDist) continue;
                float layerScale = depth / refDepth;
                float fallPhase = t * 1.55 * baseFreq / refDepth * 0.30;
                vec2 cellUV = p * baseFreq * layerScale;
                cellUV.y -= fallPhase;
                cellUV.x -= t * windXZ.x * baseFreq / refDepth * 0.06;
                cellUV.x += sin(t * 0.8 + fi * 1.7 + depth * 0.11) *
                            0.65 / max(layerScale, 0.15);
                vec2 cell = floor(cellUV);
                vec2 f = fract(cellUV) - 0.5;
                float h = sdfHash(vec3(cell, fi * 23.0 + 31.0));
                float h2 = sdfHash(vec3(cell, fi * 23.0 + 37.0));
                float threshold = mix(0.86, 0.46,
                    clamp((density * 0.85 + 0.25) * densityScale, 0.0, 1.2));
                if (h > threshold) {
                    float radius = mix(0.055, 0.135,
                        clamp((dropSize - 0.2) / 3.8, 0.0, 1.0) * 0.6 +
                        h2 * 0.4);
                    vec2 sway = vec2(0.11 * sin(t * 1.2 + h * 6.0 + fi),
                                     0.07 * cos(t * 0.9 + h2 * 5.0));
                    vec2 d = f - sway;
                    // Slightly elliptical flakes at different apparent sizes.
                    float flake = smoothstep(radius, radius * 0.25,
                                             length(d * vec2(1.0, 1.08)));
                    float fogAtt = exp(-depth * visTau * 1.10) *
                                   (0.34 + 0.66 * visibility);
                    float nearFade = smoothstep(0.0, 2.5, precipDist - depth);
                    acc += (0.50 + 0.50 * h2) * flake * fogAtt * nearFade;
                }
            }
            float a = clamp(acc * snowAmount * (0.24 + 0.06 * qualityTier),
                            0.0, 0.68);
            vec3 snowTint = mix(vec3(0.92, 0.95, 1.0),
                max(skyColor, vec3(0.45)), 0.18 * windPush.dayFactor);
            finalColor = mix(finalColor, snowTint, a);
        }
        // Procedural branching lightning bolt + flash, drawn only against sky
        // pixels so terrain/buildings/vegetation occlude it; surfaces receive
        // the same flash through SkyUniform in their own shading.
        if (flash > 0.001 && sky.lightningParams.w > 0.5 && sceneDepth >= 0.999) {
            vec3 L = normalize(sky.lightningDirectionDistance.xyz);
            vec3 upHint = abs(L.y) > 0.98 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
            vec3 T = normalize(cross(upHint, L));
            vec3 B = normalize(cross(L, T));
            float fwd = dot(viewDir, L);
            if (fwd > 0.02) {
                vec2 bp = vec2(dot(viewDir, T), dot(viewDir, B)) / max(fwd, 0.05);
                float seed = sky.lightningParams.x * 97.0 + 3.7;
                float age01 = clamp(sky.lightningParams.y, 0.0, 1.0);
                float boltFade = 1.0 - smoothstep(0.85, 1.0, age01);
                float beam = 0.0;
                // Main channel: jagged vertical path from cloud base downward.
                const int SEG = 12;
                float vTop = 0.20;
                float vBot = -0.42;
                float prevX = bp.x;
                for (int s = 0; s < SEG; ++s) {
                    float f0 = float(s) / float(SEG);
                    float f1 = float(s + 1) / float(SEG);
                    float y0 = mix(vTop, vBot, f0);
                    float y1 = mix(vTop, vBot, f1);
                    float h0 = sdfHash(vec3(seed, float(s), 1.3)) - 0.5;
                    float h1 = sdfHash(vec3(seed, float(s + 1), 1.3)) - 0.5;
                    float x0 = h0 * 0.085 * (0.4 + f0);
                    float x1 = h1 * 0.085 * (0.4 + f1);
                    // Segment distance in tangent-plane angular coordinates.
                    vec2 a = vec2(x0, y0);
                    vec2 b = vec2(x1, y1);
                    vec2 pa = bp - a;
                    vec2 ba = b - a;
                    float tt = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
                    float dist = length(pa - ba * tt);
                    float w = 0.0045 * boltWidth + 0.004 * (1.0 - f0);
                    beam += smoothstep(w, 0.0, dist) * (0.55 + 0.45 * (1.0 - f0));
                    // Secondary branch forks from this segment start.
                    if (s > 1 && s < SEG - 2) {
                        float bh = sdfHash(vec3(seed, float(s), 7.1));
                        if (bh > 0.42) {
                            float dirSign = bh > 0.71 ? 1.0 : -1.0;
                            vec2 ba0 = vec2(x0, y0);
                            vec2 ba1 = vec2(x0 + dirSign * 0.07, y0 - 0.09);
                            vec2 bpa = bp - ba0;
                            vec2 bba = ba1 - ba0;
                            float btt = clamp(dot(bpa, bba) / max(dot(bba, bba), 1e-6), 0.0, 1.0);
                            float bdist = length(bpa - bba * btt);
                            float bw = 0.0026 * boltWidth;
                            float bfade = 0.55 + 0.35 * fract(bh * 13.7);
                            beam += smoothstep(bw, 0.0, bdist) * bfade * bfade;
                        }
                    }
                }
                // Soft atmospheric halo around the channel.
                float halo = 0.0;
                vec2 hdiff = bp - vec2(0.0, -0.10);
                halo = exp(-dot(hdiff, hdiff) * 140.0) * 0.35;
                float flicker = 0.55 + 0.45 * sin(age01 * 43.0 + seed);
                vec3 boltCol = max(sky.lightningColorFlash.rgb, vec3(0.0)) *
                               flash * boltFade;
                finalColor += boltCol * (beam * 3.2 + halo * 0.4 * flicker);
            }
        }
        if (flash > 0.001) {
            finalColor += max(sky.lightningColorFlash.rgb, vec3(0.65, 0.75, 0.95))
                        * flash * 0.055;
        }
    }

    // Moon scalar diagnostics (full-screen readouts of the shared derived
    // state already packed in SkyUniform; shadow contribution is emitted by
    // the solid shader and boundary overlay by the sky shader).
    int dbg = sceneUbo.debugMode;
    // Optional adaptive-medium diagnostic view: R = used segments / budget,
    // G = accumulated extinction, B = adaptive-path active indicator. A dark
    // red frame means the debug view is selected while the C flag/atmosphere
    // is inactive.
    if (dbg == DEBUG_MODE_TRANSPORT_MEDIUM) {
        if (!adaptiveMedium || sky.atmosphereEnabled == 0u) {
            outColor = vec4(0.25, 0.0, 0.0, 1.0);
            return;
        }
        float maxSteps = float(clamp(sceneUbo.rayTransport.y, 2u, 16u));
        float stepFrac = clamp(mediumUsedSteps / maxSteps, 0.0, 1.0);
        float extinct = clamp(1.0 - mediumTransmittance, 0.0, 1.0);
        outColor = vec4(stepFrac, extinct,
                        float(transportFlags & 15u) / 15.0, 1.0);
        return;
    }
    // Phase 9 atmosphere / weather diagnostic views.
    if (dbg >= DEBUG_MODE_ATMOSPHERE_SCATTERING &&
        dbg <= DEBUG_MODE_PRECIPITATION_DENSITY) {
        vec3 sunDir = normalize(windPush.sunDirection +
                                vec3(0.0, 1.0e-4, 0.0));
        vec3 origin = ubo.viewPosition;
        float viewL = (sceneDepth < 1.0)
            ? length(atmosphereWorldAt(ndc, sceneDepth) - origin)
            : max(sky.fogMaxDistance, 1.0);
        viewL = clamp(viewL, 0.0, max(sky.fogMaxDistance, 1.0));
        if (dbg == DEBUG_MODE_ATMOSPHERE_SCATTERING) {
            vec3 chroma = atmosphereScatterChromaticity(viewDir, sunDir, origin);
            vec3 tau = atmosphereViewOpticalDepth(origin, viewDir, viewL);
            float amount = 1.0 - exp(-max(tau.g, 0.0));
            outColor = vec4(clamp(chroma * amount, vec3(0.0), vec3(1.0)), 1.0);
            return;
        }
        if (dbg == DEBUG_MODE_ATMOSPHERE_EXTINCTION) {
            vec3 tau = atmosphereViewOpticalDepth(origin, viewDir, viewL);
            vec3 extinct = vec3(1.0) - exp(-tau);
            outColor = vec4(clamp(extinct, vec3(0.0), vec3(1.0)), 1.0);
            return;
        }
        if (dbg == DEBUG_MODE_ATMOSPHERE_FOG_DENSITY) {
            vec3 mid = origin + viewDir * min(viewL, 1500.0) * 0.5;
            vec4 mapSample = terrainFogSampleWorld(mid);
            float localDensity = 0.0;
            if (sky.atmosphereFogMap.x > 0.5) {
                float above = max(mid.y - mapSample.x, 0.0);
                localDensity = sky.atmosphereFog.x *
                    clamp(mapSample.y, 0.0, 1.0) *
                    exp(-above / max(sky.atmosphereFog.y, 1.0));
            }
            float globalDensity = atmosphereDensityAt(mid);
            outColor = vec4(
                clamp(mapSample.y, 0.0, 1.0),
                clamp(mapSample.x / 3000.0 + 0.5, 0.0, 1.0),
                clamp((globalDensity / max(sky.atmosphereFog.x, 1.0e-5)) * 0.15 +
                      localDensity * 1500.0, 0.0, 1.0),
                1.0);
            return;
        }
        // DEBUG_MODE_PRECIPITATION_DENSITY: R rain, G snow, B particle density.
        outColor = vec4(
            clamp(max(windPush.precipitation.x, sky.precipitationFx.x) / 4.0, 0.0, 1.0),
            clamp(windPush.precipitation.y / 2.5, 0.0, 1.0),
            clamp(sky.precipitationFx.y * sky.atmosphereQualityParams.z / 2.0, 0.0, 1.0),
            1.0);
        return;
    }
    if (dbg >= DEBUG_MODE_MOON_PHYSICAL_DIAMETER &&
        dbg <= DEBUG_MODE_MOON_HALO_CONTRIBUTION &&
        dbg != DEBUG_MODE_MOON_SHADOW_CONTRIBUTION) {
        vec3 moonDbg = vec3(0.0);
        if (dbg == DEBUG_MODE_MOON_PHYSICAL_DIAMETER) {
            moonDbg = vec3(clamp(sky.moonShadowParams.z, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOON_APPARENT_DIAMETER) {
            moonDbg = vec3(clamp(sky.moonShadowParams.w, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOON_MAGNIFICATION) {
            moonDbg = vec3(clamp((sky.moonApparentMagnification - 1.0) / 0.6, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOON_ELEVATION) {
            moonDbg = vec3(clamp(sky.moonHaloParams.w / 90.0, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOON_REFRACTION) {
            float arcmin = abs(sky.moonAtmosphereParams.y) * 180.0 / PI * 60.0;
            moonDbg = vec3(clamp(arcmin / 36.0, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOON_COMPRESSION) {
            moonDbg = vec3(clamp((1.0 - sky.moonAtmosphereParams.z) / 0.3, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOON_TRANSMITTANCE) {
            moonDbg = clamp(sky.moonTransmittance.rgb, vec3(0.0), vec3(1.0));
        } else if (dbg == DEBUG_MODE_MOON_ILLUMINATION) {
            moonDbg = vec3(clamp(sky.moonPhaseParams.x, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOONLIGHT_INTENSITY) {
            moonDbg = vec3(clamp(sky.moonPhaseParams.w / 0.75, 0.0, 1.0));
        } else if (dbg == DEBUG_MODE_MOONLIGHT_DIRECTION) {
            vec3 md = normalize(sky.moonDirection);
            moonDbg = md * 0.5 + 0.5;
        } else if (dbg == DEBUG_MODE_MOON_HALO_CONTRIBUTION) {
            moonDbg = vec3(celestialMoonHalo(normalize(viewDir)));
        }
        outColor = vec4(clamp(moonDbg, 0.0, 1.0), 1.0);
        return;
    }
    // Opt-in cinematic HDR presentation: finalColor is accumulated in linear
    // light; apply exposure and an ACES-style filmic shoulder only for scenes
    // that author initialEnvironment.cinematicToneMapping. Default scenes keep
    // the established display-referred output unchanged.
    if (windPush.volumetricParams.z > 0.5) {
        const float exposure = max(windPush.volumetricParams.w, 0.1);
        vec3 x = max(finalColor, vec3(0.0)) * exposure;
        // Narkowicz ACES filmic fit; preserves shadow detail and rolls bright
        // rim/specular highlights smoothly instead of clipping.
        x = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
        finalColor = clamp(x, vec3(0.0), vec3(1.0));
    }
    outColor = vec4(finalColor, 1.0);
}