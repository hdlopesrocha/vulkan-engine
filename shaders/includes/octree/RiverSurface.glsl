#ifndef OCTREE_RIVER_SURFACE_GLSL
#define OCTREE_RIVER_SURFACE_GLSL

// Procedural painted-river surface shading helper.
//
// Lisbon and Madeira rivers are painted into the opaque terrain octree with
// RiverPaintBrush (src/geometry/brushes/brush/RiverPaintBrush.*): the terrain
// material index is preserved and the vertex HSV carries the reserved marker
// (-720, 4, 4) (negative hue outside [0,360] and S/V outside [0,1]). The solid
// shading hooks call riverSurfaceShade() when the marker is present so the
// base terrain material/texture (procedural or loaded) is shaded as usual and
// then composited with a continuous 3D flowing-water texture. Every positive
// blend of the marker with neutral (0, 0.5, 0.5) keeps a negative hue, so
// interpolated border vertices are detected too and never leak a colour tint.
// No geometry is carved and no transparent water layer is involved.
//
// Flow is derived from the terrain geometric normal: for a heightfield H(x,z)
// the outward normal is proportional to (-dH/dx, 1, -dH/dz), so geomN.xz
// points DOWNHILL. Several anisotropy-stretched 3D noise layers are advected
// along that direction with time (sky.windTime on the call side), scaled by
// slope; steeper reaches add foam/whitewater and stronger ripple perturbation.
// All coordinates are world-space (no UV tiling or seams), so the surface is
// deterministic and continuous across octree cells, LODs and distances.
//
// CPU mirrors/configuration: src/world/scenes/RiverSurfaceConfig.hpp/.cpp
// (marker constants, defaults, downhillDirection/slopeSteepness/flowSpeed and
// sceneConfiguration.riverPaint parsing). Keep the constants in sync.
//
// Pure functions only: this header declares no bindings/uniforms and requires
// no time UBO change (pass sky.windTime). The consumer hook is documented in
// shaders/includes/octree/API.md.

#include "../noise/Perlin.glsl"

// CPU mirror: RiverPaintBrush::markerHsv() / RiverSurfaceConfig defaults.
const float RIVER_SURFACE_MARKER_HUE = -720.0;
const float RIVER_SURFACE_MARKER_HUE_SPAN = 720.0;
const vec3 RIVER_SURFACE_HSV_MARKER = vec3(-720.0, 4.0, 4.0);
const float RIVER_SURFACE_HSV_VALID_MAX = 1.0;
const vec3 RIVER_SURFACE_DEFAULT_WATER_COLOR = vec3(0.045, 0.095, 0.115);
const float RIVER_SURFACE_DEFAULT_FLOW_SPEED = 2.4;
const float RIVER_SURFACE_DEFAULT_FOAM = 1.0;
const float RIVER_SURFACE_DEFAULT_WETNESS = 1.0;
const float RIVER_SURFACE_FALLBACK_BRIGHTNESS = 0.08;
const vec2 RIVER_SURFACE_FALLBACK_FLOW = vec2(0.0, 1.0);
const float RIVER_SURFACE_FLAT_EPS = 1.0e-4;
const float RIVER_SURFACE_MAX_SLOPE = 4.0;
const float RIVER_SURFACE_FLOW_MIN_FACTOR = 0.65;
const float RIVER_SURFACE_FLOW_MAX_FACTOR = 1.75;
const float RIVER_SURFACE_FLOW_SLOPE_START = 0.02;
const float RIVER_SURFACE_FLOW_SLOPE_END = 0.70;

struct RiverSurfaceResult {
    vec3 albedo;
    vec3 normal;
    float roughness;
    // Reflection Strength passed to the existing Fresnel mirror path: 0 =
    // physical Fresnel only, 1 = full mirror with a roughness-retained floor.
    float reflectionStrength;
    // Minimum direct-specular strength (existing shader multiplies it by the
    // material's specularParams.x); the hook takes max() with the base value.
    float specularStrength;
    float wetness;
    float foam;
};

// True for any HSV contaminated by the river marker, including partially
// interpolated border vertices. Valid authored tints use H in [0, 360] and
// S/V in [0, 1], so they never trigger this test. The marker itself has
// H = -720, so every positive linear blend with neutral has H < 0.
bool riverSurfaceMarkerPresent(vec3 hsv) {
    return hsv.x < 0.0 || hsv.x > 360.0 ||
           hsv.y > RIVER_SURFACE_HSV_VALID_MAX ||
           hsv.z > RIVER_SURFACE_HSV_VALID_MAX;
}

// Smooth 0..1 river coverage. Neutral (0, 0.5, 0.5) is 0; full marker
// (-720, 4, 4) is 1; a border blend is linear in hue and saturation/value and
// leaves a soft wet margin.
float riverSurfaceHsvMask(vec3 hsv) {
    float hueMask = clamp(-hsv.x / RIVER_SURFACE_MARKER_HUE_SPAN, 0.0, 1.0);
    float sv = max(hsv.y, hsv.z);
    float svMask = clamp(
        (sv - RIVER_SURFACE_HSV_VALID_MAX) /
            (RIVER_SURFACE_HSV_MARKER.y - RIVER_SURFACE_HSV_VALID_MAX),
        0.0, 1.0);
    return max(hueMask, svMask);
}

vec3 riverSurfaceSafeNormal(vec3 n, vec3 fallback) {
    float len2 = dot(n, n);
    if (!(len2 > 1.0e-12) || isnan(len2) || isinf(len2)) {
        float fb2 = dot(fallback, fallback);
        if (!(fb2 > 1.0e-12) || isnan(fb2) || isinf(fb2))
            return vec3(0.0, 1.0, 0.0);
        return fallback * inversesqrt(fb2);
    }
    return n * inversesqrt(len2);
}

// Horizontal projection of the terrain geometric normal; points downhill.
vec2 riverSurfaceDownhill(vec3 geomNormal) {
    vec2 d = geomNormal.xz;
    float len = length(d);
    if (len > RIVER_SURFACE_FLAT_EPS && !isnan(len) && !isinf(len))
        return d / len;
    return normalize(RIVER_SURFACE_FALLBACK_FLOW);
}

// Clamped tan(slope) = |n.xz| / max(|n.y|, 1e-3) in [0, 4].
float riverSurfaceSlope(vec3 geomNormal) {
    float horizontal = length(geomNormal.xz);
    float vertical = max(abs(geomNormal.y), 1.0e-3);
    float slope = horizontal / vertical;
    if (isnan(slope) || isinf(slope)) return 0.0;
    return clamp(slope, 0.0, RIVER_SURFACE_MAX_SLOPE);
}

float riverSurfaceFlowSpeed(vec3 geomNormal, float baseFlowSpeed) {
    float steep = smoothstep(RIVER_SURFACE_FLOW_SLOPE_START,
                             RIVER_SURFACE_FLOW_SLOPE_END,
                             riverSurfaceSlope(geomNormal));
    return max(baseFlowSpeed, 0.0) *
           mix(RIVER_SURFACE_FLOW_MIN_FACTOR,
               RIVER_SURFACE_FLOW_MAX_FACTOR, steep);
}

// Continuous 3D water height field: anisotropic noise stretched along the
// downhill flow direction, advected downstream by `advance` metres. Returns a
// scalar height; `bandOut` is the broad meander/flow band, `rippleOut` the
// elongated ripple layer and `sparkleOut` a fine glint layer.
float riverSurfaceHeightSample(vec3 p, vec2 flowDir, float advance,
                               out float bandOut, out float rippleOut,
                               out float sparkleOut) {
    vec2 crossDir = vec2(-flowDir.y, flowDir.x);
    float along = dot(p.xz, flowDir);
    float across = dot(p.xz, crossDir);
    // Static spatial meander: neighbouring flow lines wobble independently
    // while the time advection remains purely along flowDir.
    float warp = perlinNoise3D(
        vec3(across * 0.011, along * 0.007, p.y * 0.012 + 2.7));
    float acrossWarped = across + warp * 3.0;
    float y = p.y;

    // Broad flow bands stretched ~3x along the stream.
    float band = fbm(vec3(acrossWarped * 0.035,
                          (along - advance) * 0.012,
                          y * 0.030),
                     3, 0.55, 2.05);
    // Medium ripples/streaks stretched ~2.6x along the stream, faster than
    // the broad bands (shear between layers reads as flowing water).
    float ripple = perlinNoise3D(vec3(acrossWarped * 0.17,
                                      (along - advance * 1.45) * 0.065,
                                      y * 0.11));
    ripple += 0.5 * perlinNoise3D(vec3(acrossWarped * 0.37 + 4.1,
                                       (along - advance * 1.85) * 0.14,
                                       y * 0.23 - 1.9));
    ripple *= 0.6666667;
    // Fine ripple sparkle.
    float sparkle = perlinNoise3D(vec3(acrossWarped * 0.78 - 2.3,
                                       (along - advance * 2.15) * 0.34 + 5.2,
                                       y * 0.44 + 0.7));
    bandOut = band;
    rippleOut = ripple;
    sparkleOut = sparkle;
    return band * 0.50 + ripple * 0.34 + sparkle * 0.16;
}

// Composite a flowing procedural water layer over the base terrain shading.
// Inputs are the solid shader's current base albedo/normal/roughness and
// reflection strength, the geometric and base terrain normals, world hit
// position, view direction, scene time (sky.windTime), the river marker mask
// and the CPU-mirrored configuration values. Returns updated shading inputs
// for the existing light/shadow/GI/reflection path.
RiverSurfaceResult riverSurfaceShade(
    vec3 baseAlbedo, vec3 baseNormal, vec3 geomNormal, vec3 pos, vec3 viewDir,
    float baseRoughness, float baseReflectionStrength, float timeSeconds,
    float markerMask, vec3 waterColor, float baseFlowSpeed, float foamStrength,
    float wetnessStrength) {
    RiverSurfaceResult result;
    vec3 gn = riverSurfaceSafeNormal(geomNormal, vec3(0.0, 1.0, 0.0));
    vec3 bn = riverSurfaceSafeNormal(baseNormal, gn);
    result.albedo = baseAlbedo;
    result.normal = bn;
    result.roughness = clamp(baseRoughness, 0.0, 1.0);
    result.reflectionStrength = clamp(baseReflectionStrength, 0.0, 1.0);
    result.specularStrength = 0.0;
    result.wetness = 0.0;
    result.foam = 0.0;

    float mask = clamp(markerMask, 0.0, 1.0);
    if (mask <= 1.0e-4) return result;

    vec3 v = riverSurfaceSafeNormal(viewDir, gn);
    float grazing = 1.0 - clamp(dot(gn, v), 0.0, 1.0);
    float viewSheen = grazing * grazing;

    float time = (isnan(timeSeconds) || isinf(timeSeconds)) ? 0.0 : timeSeconds;
    float flowSpeed = riverSurfaceFlowSpeed(gn, baseFlowSpeed);
    float advance = time * flowSpeed;
    vec2 flowDir = riverSurfaceDownhill(gn);
    vec2 crossDir = vec2(-flowDir.y, flowDir.x);
    float slope = riverSurfaceSlope(gn);
    float steep = smoothstep(0.08, 0.85, slope);
    float foamScale = clamp(foamStrength, 0.0, 2.5);
    float wetScale = clamp(wetnessStrength, 0.0, 2.5);

    // Height + finite-difference ripple gradient (three samples total).
    float band, ripple, sparkle;
    float h0 = riverSurfaceHeightSample(pos, flowDir, advance,
                                        band, ripple, sparkle);
    const float eps = 0.5;
    float bandA, rippleA, sparkleA, bandB, rippleB, sparkleB;
    float hFlow = riverSurfaceHeightSample(
        pos + vec3(flowDir.x, 0.0, flowDir.y) * eps, flowDir, advance,
        bandA, rippleA, sparkleA);
    float hCross = riverSurfaceHeightSample(
        pos + vec3(crossDir.x, 0.0, crossDir.y) * eps, flowDir, advance,
        bandB, rippleB, sparkleB);
    vec2 gradient =
        (flowDir * ((hFlow - h0) / eps) + crossDir * ((hCross - h0) / eps));

    float band01 = clamp(0.5 + 0.5 * band, 0.0, 1.0);
    float ripple01 = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
    float sparkle01 = clamp(0.5 + 0.5 * sparkle, 0.0, 1.0);
    float core = smoothstep(0.22, 0.92, mask);
    float depthVariation =
        clamp(0.58 + 0.34 * band + 0.14 * ripple, 0.0, 1.0);
    float waterCoverage = clamp(core * mix(0.62, 1.0, depthVariation), 0.0, 1.0);

    float baseLuma = clamp(dot(baseAlbedo, vec3(0.299, 0.587, 0.114)), 0.0, 1.5);
    vec3 fallbackColor = max(
        waterColor, vec3(RIVER_SURFACE_FALLBACK_BRIGHTNESS * 0.55,
                         RIVER_SURFACE_FALLBACK_BRIGHTNESS * 0.85,
                         RIVER_SURFACE_FALLBACK_BRIGHTNESS));
    fallbackColor = clamp(fallbackColor, vec3(0.0), vec3(1.0));

    // Procedural water body: meandering flow bands + ripples preserve the
    // terrain's relative brightness detail instead of replacing it with a flat
    // colour.
    vec3 waterDetail = mix(vec3(0.68), vec3(1.24), band01);
    waterDetail *= mix(0.86, 1.14, ripple01);
    waterDetail *= mix(0.82, 1.18, clamp(baseLuma * 1.5, 0.0, 1.0));
    vec3 waterBody = fallbackColor * waterDetail;
    waterBody += vec3(0.035, 0.050, 0.055) * max(sparkle, 0.0) *
                 (0.4 + 0.6 * ripple01);

    // Shallow water is absorbed base terrain: the existing procedural texture
    // stays visible through the water column and slumps darker/redder as depth
    // increases.
    vec3 absorbedBase = baseAlbedo * vec3(0.22, 0.36, 0.43);
    absorbedBase *= mix(0.80, 1.18, ripple01);
    vec3 waterAlbedo = mix(absorbedBase, waterBody, waterCoverage);

    // Wet banks and shallow margins keep the underlying terrain texture
    // (darkened, slightly cool) instead of an opaque water ribbon.
    float edgeWet = clamp(mask * (1.0 - smoothstep(0.35, 0.95, mask)) *
                              wetScale,
                          0.0, 1.0);
    float margin = clamp((1.0 - core) * wetScale, 0.0, 1.0);
    vec3 wetBase = baseAlbedo *
                   mix(vec3(1.0), vec3(0.58, 0.65, 0.70),
                       clamp(0.55 + 0.45 * edgeWet, 0.0, 1.0));
    waterAlbedo = mix(waterAlbedo, wetBase, margin * 0.78);

    // Whitewater/foam on steeper reaches, driven by the moving ripple field.
    float foamTexture = smoothstep(
        0.35, 0.85, ripple01 * 0.60 + sparkle01 * 0.40 + steep * 0.15);
    float foamMask = clamp(steep * foamScale * foamTexture * 0.9 * core,
                           0.0, 1.0);
    vec3 foamColor = vec3(0.82, 0.88, 0.90) * (0.72 + 0.28 * sparkle01);
    waterAlbedo = mix(waterAlbedo, foamColor, foamMask);

    result.albedo = mix(baseAlbedo, waterAlbedo, mask);

    // Water normal: flatten terrain micro-normal toward the geometric slope
    // normal in deep water, add world-space ripple tilt, and keep the base
    // terrain normal in the shallow margin.
    float rippleAmp = mix(0.40, 1.0, steep) *
                      (0.70 + 0.30 * clamp(foamStrength, 0.0, 2.0));
    vec3 waterBaseN = riverSurfaceSafeNormal(mix(bn, gn, 0.55 + 0.35 * core),
                                             gn);
    vec3 perturbed = waterBaseN +
                     vec3(-gradient.x, 0.0, -gradient.y) * rippleAmp;
    vec3 waterN = riverSurfaceSafeNormal(perturbed, waterBaseN);
    result.normal = riverSurfaceSafeNormal(mix(bn, waterN, core * mask), gn);

    // Roughness: smooth reflective water with spatial variation; wet margins
    // stay glossier than dry terrain but rougher than the channel.
    float waterRough = mix(0.055, 0.20, ripple01);
    float marginRough = mix(baseRoughness, 0.16, 0.55 * wetScale * edgeWet);
    float combinedRough = mix(baseRoughness, waterRough, waterCoverage);
    combinedRough = mix(combinedRough, marginRough, margin * 0.65);
    result.roughness = clamp(mix(baseRoughness, combinedRough, mask), 0.0, 1.0);

    // Reflection strength: river surface receives the existing Fresnel sky
    // reflection path with a strong mirror amount.
    float waterReflection =
        clamp(0.58 + 0.24 * depthVariation + 0.10 * steep +
                  0.08 * smoothstep(0.0, 0.5, ripple01) + 0.10 * viewSheen,
              0.0, 0.90);
    float marginReflection =
        clamp(max(baseReflectionStrength, 0.32 * wetScale * edgeWet), 0.0, 0.90);
    float combinedReflection =
        mix(baseReflectionStrength, waterReflection, waterCoverage);
    combinedReflection = mix(combinedReflection, marginReflection, margin * 0.55);
    result.reflectionStrength =
        clamp(mix(baseReflectionStrength, combinedReflection, mask), 0.0, 1.0);
    result.specularStrength = clamp(mix(0.35, 0.95, core * waterCoverage +
                                                      edgeWet * 0.30),
                                    0.10, 1.0);
    result.wetness = clamp((margin + edgeWet) * wetScale, 0.0, 1.0);
    result.foam = foamMask;

    if (any(isnan(result.albedo)) || any(isinf(result.albedo)))
        result.albedo = baseAlbedo;
    if (any(isnan(result.normal)) || any(isinf(result.normal)))
        result.normal = bn;
    if (isnan(result.roughness) || isinf(result.roughness))
        result.roughness = clamp(baseRoughness, 0.0, 1.0);
    if (isnan(result.reflectionStrength) || isinf(result.reflectionStrength))
        result.reflectionStrength = clamp(baseReflectionStrength, 0.0, 1.0);
    return result;
}

// Convenience overload using the CPU-mirrored defaults; this is the call the
// minimal shading hook uses unless sceneConfiguration.riverPaint values are
// forwarded through a uniform extension.
RiverSurfaceResult riverSurfaceShadeDefault(
    vec3 baseAlbedo, vec3 baseNormal, vec3 geomNormal, vec3 pos, vec3 viewDir,
    float baseRoughness, float baseReflectionStrength, float timeSeconds,
    float markerMask) {
    return riverSurfaceShade(
        baseAlbedo, baseNormal, geomNormal, pos, viewDir, baseRoughness,
        baseReflectionStrength, timeSeconds, markerMask,
        RIVER_SURFACE_DEFAULT_WATER_COLOR,
        RIVER_SURFACE_DEFAULT_FLOW_SPEED, RIVER_SURFACE_DEFAULT_FOAM,
        RIVER_SURFACE_DEFAULT_WETNESS);
}

#endif // OCTREE_RIVER_SURFACE_GLSL
