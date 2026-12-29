#ifndef ATMOSPHERE_LUT_GLSL
#define ATMOSPHERE_LUT_GLSL

// ── Phase 9 precomputed atmosphere sampling (set=0 bindings 49/50) ──────────
//
// Binding 49: 64x32 RGBA32F transmittance LUT (view zenith x altitude).
// Binding 50: 32x24x24 RGBA32F sky-view LUT (relative azimuth x view
//             elevation x sun elevation). The CPU twin is
//             src/world/weather/AtmosphereLut.cpp; the coordinate mappings must
//             stay identical so CPU tests and GPU shading agree.
//
// The LUTs are regenerated only when AtmosphereSettings scattering/quality
// change (SkyRenderer::update). Per-pixel evaluation is therefore two/few
// texture fetches plus analytic altitude scaling, never a ray-march.

layout(set = 0, binding = 49) uniform sampler2D atmosphereTransmittanceLut;
layout(set = 0, binding = 50) uniform sampler3D atmosphereSkyLut;

const float ATMOSPHERE_LUT_PI = 3.14159265358979;
const float ATMOSPHERE_LUT_TOP = 100000.0; // fallback metres (default shell)

// Active top altitude from the packed planet configuration (fallback to the
// default 100 km when no atmosphere settings are attached). The CPU LUT bake
// uses the matching AtmosphereSettings::atmosphereThicknessKm.
float atmosphereLutTopMeters() {
    return (sky.atmospherePlanet.z > 100.0) ? sky.atmospherePlanet.z
                                            : ATMOSPHERE_LUT_TOP;
}
const float ATMOSPHERE_SUN_ANGULAR_RADIUS = 0.00465; // ~0.266 deg

float atmosphereLutSaturate(float v) {
    return clamp(v, 0.0, 1.0);
}

// Bilinear transmittance lookup for an observer at altitudeMeters looking with
// local zenith cosine cosZenith (1 = zenith, -1 = nadir).
vec3 atmosphereLutTransmittance(float altitudeMeters, float cosZenith) {
    float top = atmosphereLutTopMeters();
    float alt = clamp(altitudeMeters, 0.0, top);
    float zenith = acos(clamp(cosZenith, -1.0, 1.0));
    vec2 uv = vec2(zenith / ATMOSPHERE_LUT_PI,
                   sqrt(alt / top));
    return texture(atmosphereTransmittanceLut, uv).rgb;
}

vec3 atmosphereLutNormalize(vec3 v, vec3 fallback) {
    float l2 = dot(v, v);
    return l2 > 1.0e-12 ? v * inversesqrt(l2) : fallback;
}

// Sky-view LUT lookup without the altitude correction.
vec3 atmosphereLutSkyRaw(vec3 dir, vec3 sunDir) {
    vec3 d = atmosphereLutNormalize(dir, vec3(0.0, 1.0, 0.0));
    vec3 s = atmosphereLutNormalize(sunDir, vec3(0.0, 1.0, 0.0));
    float viewY = max(d.y, 0.0);
    float vCoord = sqrt(atmosphereLutSaturate(0.5 + 0.5 * viewY));
    float wCoord = sqrt(atmosphereLutSaturate(0.5 + 0.5 * s.y));
    float delta = atan(d.z, d.x) - atan(s.z, s.x);
    delta = atan(sin(delta), cos(delta));
    float uCoord = delta / (2.0 * ATMOSPHERE_LUT_PI) + 0.5;
    return texture(atmosphereSkyLut, vec3(uCoord, vCoord, wCoord)).rgb;
}

// Physically motivated sky radiance at a camera altitude. Mirrors
// AtmosphereLut::sampleSky: at ground level this is the exact baked LUT;
// higher altitudes thin the local density and raise relative blue
// transmittance (darker, deeper-blue high-altitude sky).
vec3 atmospherePhysicalSky(vec3 dir, vec3 sunDir, float cameraAltitudeMeters) {
    vec3 radiance = atmosphereLutSkyRaw(dir, sunDir);
    float alt = max(cameraAltitudeMeters, 0.0);
    float h01 = atmosphereLutSaturate(alt / 6000.0);
    float rho = exp(-clamp(alt / max(sky.atmosphereHeight, 1.0), 0.0, 30.0));
    float densityScale = (1.0 - h01) + h01 * (0.35 + 0.65 * rho);
    vec3 tUp = atmosphereLutTransmittance(alt, 1.0);
    vec3 tGround = atmosphereLutTransmittance(0.0, 1.0);
    vec3 ratio = tUp / max(tGround, vec3(0.05));
    return radiance * densityScale * mix(vec3(1.0), ratio, 0.10);
}

// Direct-sun transmittance for lighting consumers (solid/water/vegetation/
// clouds). Returns unit when the atmosphere/LUT model is disabled.
vec3 atmosphereLutSunTransmittance(vec3 sunDir, float cameraAltitudeMeters) {
    vec3 s = atmosphereLutNormalize(sunDir, vec3(0.0, 1.0, 0.0));
    return atmosphereLutTransmittance(cameraAltitudeMeters, s.y);
}

vec3 atmosphereSunAttenuation(vec3 sunDir, float altitudeMeters) {
    if (sky.atmosphereEnabled == 0u || sky.atmosphereModel.x < 0.5) return vec3(1.0);
    float strength = clamp(sky.atmosphereLighting.x, 0.0, 1.0);
    if (strength <= 0.001) return vec3(1.0);
    vec3 t = atmosphereLutSunTransmittance(sunDir, altitudeMeters);
    return mix(vec3(1.0), t, strength);
}

// Physically motivated ambient sky tint (analytic, no extra LUT fetch so it
// stays cheap in the large octree/solid shaders): cool blue by day, warm at
// low sun, dim cool blue at night. Luminance stays near 1 at noon so authored
// ambient exposure is preserved.
vec3 atmosphereAmbientTint(vec3 sunDir, float altitudeMeters) {
    // altitudeMeters is kept in the signature so callers share one contract.
    if (sky.atmosphereEnabled == 0u || sky.atmosphereModel.x < 0.5) return vec3(1.0);
    float strength = clamp(sky.atmosphereLighting.y, 0.0, 1.0);
    if (strength <= 0.001) return vec3(1.0);
    float day = smoothstep(-0.20, 0.20, sunDir.y);
    float high = smoothstep(0.02, 0.35, sunDir.y);
    vec3 dayTint = mix(vec3(1.03, 0.82, 0.64), vec3(0.74, 0.88, 1.0), high);
    vec3 nightTint = vec3(0.36, 0.46, 0.72);
    vec3 mixedTint = mix(nightTint, dayTint, day);
    float exposure = mix(0.45, 1.0, day);
    return mix(vec3(1.0), mixedTint * exposure, strength);
}

// Shared reflection/environment sky radiance for solid, water, GI and
// secondary-ray backgrounds. Physical mode samples the same LUT as the sky
// shader (without the sun disc so analytic specular lobes are not doubled);
// artistic mode keeps the legacy horizon/zenith gradient.
vec3 atmosphereSkyEnvironment(vec3 dir, vec3 sunDir, float altitudeMeters) {
    vec3 d = normalize(dir);
    vec3 s = normalize(sunDir);
    if (sky.atmosphereEnabled != 0u && sky.atmosphereModel.x >= 0.5) {
        vec3 day = atmospherePhysicalSky(d, s, altitudeMeters);
        // Below-horizon rays see darkened/hazed ground-side sky rather than
        // a sharp seam; keep the LUT horizon value scaled down smoothly.
        float groundFade = smoothstep(-0.08, 0.02, d.y);
        day *= mix(0.55, 1.0, groundFade);
        float dayFactor = smoothstep(-0.20, 0.20, s.y);
        float t = pow(clamp(d.y * 0.5 + 0.5, 0.0, 1.0), max(sky.exponent, 0.01));
        vec3 night = mix(sky.nightHorizonColor, sky.nightZenithColor, t) *
                     clamp(sky.nightIntensity, 0.0, 1.0);
        return mix(night, day, dayFactor);
    }
    float t = pow(clamp(d.y * 0.5 + 0.5, 0.0, 1.0), max(sky.exponent, 0.01));
    return mix(sky.horizonColor, sky.zenithColor, t);
}

// Physical sun disc radiance with LUT extinction and limb darkening. The
// caller adds it only when the physical sky model is active; the authored
// sunFlare glow remains available as an artistic bloom around it.
vec3 atmosphereSunDisc(vec3 viewDir, vec3 sunDir, vec3 lightColor,
                       float altitudeMeters) {
    if (sky.atmosphereEnabled == 0u || sky.atmosphereModel.x < 0.5) return vec3(0.0);
    vec3 d = normalize(viewDir);
    vec3 s = normalize(sunDir);
    float mu = clamp(dot(d, s), -1.0, 1.0);
    float cosR = cos(ATMOSPHERE_SUN_ANGULAR_RADIUS);
    if (mu < cosR - 0.00006) return vec3(0.0);
    float edge = smoothstep(cosR - 0.00004, cosR + 0.00001, mu);
    // mu_surface = cos(angular offset); approximate limb darkening from the
    // normalized offset inside the disc.
    float lim = sqrt(max(1.0 - clamp((mu - cosR) / max(1.0 - cosR, 1.0e-6), 0.0, 1.0), 0.0));
    float limb = 0.65 + 0.35 * lim;
    vec3 sunT = atmosphereLutSunTransmittance(s, altitudeMeters);
    // Exposed directly in linear display space: the disc is small and bright,
    // but capped so a default scene does not clip the whole horizon.
    return max(lightColor, vec3(0.0)) * sunT * (edge * limb * 3.0);
}

#endif // ATMOSPHERE_LUT_GLSL
