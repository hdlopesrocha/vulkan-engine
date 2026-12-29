#ifndef TERRAIN_FOG_GLSL
#define TERRAIN_FOG_GLSL

// ── Phase 9 terrain-aware local / valley fog (post composite binding 44) ──
//
// The 64x64 RGBA32F map is baked by AtmosphereFogMap from the existing Phase 8
// ClimateField:
//   R = terrain elevation (m)
//   G = local fog potential [0,1] (humidity/wetness/shelter/cold pooling)
//   B = relative humidity
//   A = moisture availability
//
// The post composite integrates a bounded number of taps (quality-dependent
// 1..6) along the camera-to-surface segment using an exponential layer above
// the sampled local terrain height. Valleys and low ground pool fog while
// exposed ridges remain clearer; shared cloud-wind drift moves the sampled
// pattern, and precipitation visibility/humidity/cold modulate its density.
// No terrain traversal or full-resolution volumetric march is added.

layout(set = 0, binding = 44) uniform sampler2D atmosphereFogMapTex;

float terrainFogHash(vec3 p) {
    return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453);
}

vec4 terrainFogSampleWorld(vec3 p) {
    if (sky.atmosphereFogMap.x < 0.5) return vec4(0.0);
    vec2 uv = vec2((p.x - sky.atmosphereFogMap.y) * sky.atmosphereFogMap.w,
                   (p.z - sky.atmosphereFogMap.z) * sky.atmosphereFogMapRect.x);
    return texture(atmosphereFogMapTex, clamp(uv, vec2(0.0), vec2(1.0)));
}

// Scalar local optical depth over [0, range]. The jitter is a deterministic
// per-pixel value (no temporal noise); the tap count is bounded by
// SkyUniform.atmosphereQualityParams.y (Low 1 .. Ultra 6).
float terrainFogOpticalDepth(vec3 origin, vec3 dir, float L, float jitter) {
    if (sky.atmosphereFogMap.x < 0.5 || sky.atmosphereFog.x <= 0.0) return 0.0;
    float range = min(max(L, 0.0), max(sky.atmosphereFog.z, 1.0));
    if (range <= 1.0e-3) return 0.0;
    int taps = int(clamp(sky.atmosphereQualityParams.y, 1.0, 6.0));
    float ds = range / float(taps);
    float vis = clamp(sky.precipitationParams.z, 0.05, 1.0);
    float visibilityBoost = 0.70 + 1.10 * (1.0 - vis);
    float cold = clamp((5.0 - sky.atmosphereFogMapRect.z) / 25.0, -0.25, 0.65);
    float weatherBoost = visibilityBoost * (1.0 + 0.45 * cold);
    // Shared-wind drift shifts the sampled climate/fog pattern; scaled so it
    // stays a pattern advection rather than jumping across the map.
    vec3 drift = vec3(sky.cloudWindDrift.x, 0.0, sky.cloudWindDrift.y) *
                 sky.atmosphereFog.w * 0.25;
    float heightMeters = max(sky.atmosphereFog.y, 1.0);
    float tau = 0.0;
    for (int i = 0; i < 6; ++i) {
        if (i >= taps) break;
        float f = (float(i) + jitter) / float(taps);
        vec3 p = origin + dir * (range * f) + drift;
        vec4 m = terrainFogSampleWorld(p);
        float above = max(p.y - m.x, 0.0);
        float layer = exp(-above / heightMeters);
        float humidityBoost = sky.climateSnow.x > 0.5
            ? (0.80 + 0.40 * clamp(sky.climateSnowMelt.w, 0.0, 1.0))
            : 1.0;
        float density = sky.atmosphereFog.x * clamp(m.y, 0.0, 1.0) *
                        layer * humidityBoost * weatherBoost;
        tau += density * ds;
    }
    return max(tau, 0.0);
}

// Applies the additional local fog optical depth with the same in-scatter
// radiance model as the global atmosphere pass so the layers agree.
vec3 applyTerrainFog(vec3 color, vec3 origin, vec3 dir, float L,
                     vec3 skyRadiance, vec3 sunDir, float cloudTrans,
                     float dayFactor) {
    if (sky.atmosphereEnabled == 0u || sky.atmosphereFogMap.x < 0.5 ||
        sky.atmosphereFog.x <= 0.0) return color;
    float jitter = terrainFogHash(vec3(gl_FragCoord.xy * 0.53, 5.7));
    float tau = terrainFogOpticalDepth(origin, dir, L, jitter);
    if (!(tau > 1.0e-5)) return color;
    vec3 transmittance = exp(-vec3(tau) * vec3(0.96, 1.0, 1.04));
    vec3 inScatter = atmosphereInscatter(dir, normalize(sunDir), origin,
                                         skyRadiance, clamp(cloudTrans, 0.0, 1.0),
                                         dayFactor);
    vec3 result = color * transmittance +
                  inScatter * (vec3(1.0) - transmittance);
    if (any(isnan(result)) || any(isinf(result))) return color;
    return max(result, vec3(0.0));
}

#endif // TERRAIN_FOG_GLSL
