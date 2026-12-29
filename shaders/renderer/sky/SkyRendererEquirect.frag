#version 450

#include "../../includes/Locations.glsl"

// Sky equirectangular map renderer.
// Renders the procedural sky dome to an equirectangular 2D texture.
// UV.x = longitude [0,2π], UV.y = latitude [0,π] (top = zenith, bottom = nadir).
// This texture is view-independent and can be sampled by any shader using
// a 3D direction converted to equirect UV coordinates.

#include "../../includes/SceneBindings.glsl"
#include "../../includes/weather/SkyView.glsl"
#include "../../includes/weather/Atmosphere.glsl"
#include "../../includes/weather/AtmosphereLut.glsl"
#include "../../includes/weather/PlanetaryAtmosphere.glsl"
#include "../../includes/DebugModes.glsl"
#include "../../includes/weather/Clouds.glsl"
#include "../../includes/weather/CelestialSphere.glsl"
#include "../../includes/weather/Aurora.glsl"

// Push constant with equirect target resolution
layout(push_constant) uniform PushConstants {
    vec2 resolution; // width, height of equirect target
} pc;

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

const float PI = 3.14159265358979323846;

void main() {
    // Convert fragment position to equirect UV [0,1]
    vec2 uv = gl_FragCoord.xy / pc.resolution;

    // Convert UV to spherical direction
    // theta: polar angle from zenith (0 at top, PI at bottom)
    // phi: azimuthal angle (-PI to PI)
    // The inverse mapping (direction → UV) used by WaterRenderer.frag and PostProcessRenderer.frag is:
    //   uv.x = atan(z, x) / (2*PI) + 0.5
    // So the matching forward mapping must be:
    //   phi = (uv.x - 0.5) * 2*PI
    float theta = uv.y * PI;
    float phi   = (uv.x - 0.5) * 2.0 * PI;

    // Spherical to Cartesian (Y-up)
    vec3 dir;
    dir.x = sin(theta) * cos(phi);
    dir.y = cos(theta);              // 1 at zenith (top), -1 at nadir (bottom)
    dir.z = sin(theta) * sin(phi);

    // === SKY COLOR (same logic as SkyRenderer.frag) ===
    vec3 viewDir = dir;
    float t = clamp(viewDir.y * 0.5 + 0.5, 0.0, 1.0);

    // Read colors from Sky UBO
    vec3 horizonColor = sky.horizonColor;
    vec3 zenithColor  = sky.zenithColor;

    // Warmth factor based on light elevation
    float userWarmth = clamp(sky.warmth, 0.0, 1.0);
    float sunElev = -clamp(ubo.lightElevation, -1.0, 1.0);
    float sunFactor = clamp((1.0 - sunElev) * 0.75, 0.0, 1.0);
    sunFactor = pow(sunFactor, 1.5);
    vec3 warmTint = vec3(1.0, 0.45, 0.2);
    horizonColor = mix(horizonColor, warmTint, sunFactor * userWarmth);

    // Slightly warm the zenith when sun is very low
    float zenithWarm = smoothstep(0.0, 0.4, sunFactor) * 0.35 * userWarmth;
    zenithColor = mix(zenithColor, warmTint * 0.6, zenithWarm);

    // Apply exponent to control gradient falloff
    float exponent = max(sky.exponent, 0.01);
    exponent *= mix(1.0, 1.6, pow(sunFactor, 0.8));
    float tt = pow(t, exponent);
    vec3 dayColor = mix(horizonColor, zenithColor, tt);
    vec3 sunDir = -normalize(ubo.lightDirection);
    bool planetMode = planetaryModeActive();
    PlanetRayInfo planetRay;
    planetRay.presence = 1.0;
    planetRay.transmittance = vec3(1.0);
    planetRay.hitsGround = false;
    planetRay.hitsAtmosphere = true;
    if (planetMode) {
        planetRay = planetaryRayInfo(max(ubo.viewPosition.y, 0.0), viewDir);
    }
    if (sky.atmosphereEnabled != 0u && sky.atmosphereModel.x >= 0.5) {
        dayColor = atmospherePhysicalSky(viewDir, sunDir, ubo.viewPosition.y);
    }
    if (planetMode) dayColor *= planetRay.presence;

    // --- Night blending ---
    float dayFactor = smoothstep(-0.2, 0.2, sunElev);
    vec3 nightHor = sky.nightHorizonColor;
    vec3 nightZen = sky.nightZenithColor;
    float nightIntensity = clamp(sky.nightIntensity, 0.0, 1.0);
    float starIntensity  = clamp(sky.starIntensity, 0.0, 1.0);
    vec3 nightColor = mix(nightHor, nightZen, tt);

    // Night intensity scales the authored night gradient (1 = full colour,
    // 0 = black); the previous inversion blanked the dome at the default 1.
    vec3 baseColor = mix(nightColor * nightIntensity, dayColor, dayFactor);
    vec3 celestialTint = planetMode ? planetRay.transmittance : vec3(1.0);
    float planetVisible = (planetMode && planetRay.hitsGround) ? 0.0 : 1.0;
    if (planetMode) {
        baseColor *= planetRay.presence;
        if (planetRay.hitsGround) {
            vec3 planetCol = planetarySurfaceColor(sunDir, dayFactor);
            baseColor = mix(planetCol, baseColor + dayColor * 0.25,
                            clamp(planetRay.presence * 0.55, 0.0, 1.0));
        }
    }

    // Star field: the SAME direction-space lattice as SkyRenderer.frag, so the
    // reflection probe and the on-screen sky put every star at the same
    // direction. (The old sin(dir.xz) hash dropped dir.y, collapsing the
    // pattern at the poles, and was aliased at a 1000x frequency.)
    float spaceReveal = planetMode ? (1.0 - planetRay.presence) : 0.0;
    float starMask = (1.0 - dayFactor * (1.0 - spaceReveal)) * starIntensity;
    vec3 stars = celestialStarMap(dir, starMask) *
                 celestialTint * planetVisible;
    // Aurora: the same IFS curtains as the on-screen sky, between the stars and
    // the moon so the reflection probe matches the visible sky.
    vec3 aurora = auroraRadiance(dir, 1.0 - dayFactor) *
                 celestialTint * planetVisible;

    // --- Sun flare/glow ---
    // Moon: same lit-sphere model and atmospheric extinction as the on-screen
    // sky, so reflections agree with the image behind the geometry.
    vec3 moon = celestialMoon(dir, sky.moonDirection, sunDir);
    if (planetMode) {
        moon *= planetVisible * mix(vec3(1.0), celestialTint, 0.35);
    }
    float sunDot = dot(viewDir, sunDir);
    float sunFlare = clamp(sky.sunFlare, 0.0, 2.0);
    float flare = pow(max(sunDot, 0.0), 800.0 * (1.0 - sunElev * 0.5)) * sunFlare * dayFactor;
    // Sun colour comes from the authored light (src/world/weather/season/time of day);
    // a low sun only adds a mild extra reddening on top of it.
    vec3 sunColor = mix(ubo.lightColor, ubo.lightColor * warmTint,
                        clamp(sunFactor * userWarmth * 0.5, 0.0, 1.0));

    vec3 halo = celestialMoonHalo(dir);
    if (planetMode) halo *= planetVisible * celestialTint;
    vec3 lunarScatter = atmosphereLunarScatter(dir) * (1.0 - dayFactor);
    if (planetMode) lunarScatter *= planetRay.presence * planetVisible;
    vec3 sunDisc = atmosphereSunDisc(dir, sunDir, sunColor, ubo.viewPosition.y);
    vec3 flareTerm = sunColor * flare;
    if (planetMode) {
        flareTerm *= planetVisible * planetRay.presence *
                     mix(vec3(1.0), celestialTint, 0.5);
        sunDisc *= planetVisible;
    }
    vec3 color = baseColor + stars + aurora + moon + halo + lunarScatter +
                 flareTerm + sunDisc;
    // Volumetric clouds in the reflection probe, marched from the camera like
    // the on-screen sky (camera-dependent: MyApp bypasses the H8 cache and
    // re-renders every frame while clouds are active). No direction guard:
    // slab intersection handles every direction, including downward views of
    // cloud tops when the camera flies above the slabs.
    if (sky.cloudsEnabled != 0u) {
        int halfSteps = int(clamp(sky.raymarchSteps * 0.5, 4.0, 12.0));
        vec4 clouds = raymarchClouds(ubo.viewPosition, normalize(viewDir),
                                     normalize(sunDir), sunColor * dayFactor
                                     + vec3(0.02) * (1.0 - dayFactor),
                                     color, dayFactor, halfSteps);
        color = color * clouds.a + clouds.rgb;
    }
    if (ubo.debugMode == DEBUG_MODE_MOON_BOUNDARY) {
        outColor = vec4(celestialMoonBoundaryDebug(dir), 1.0);
        return;
    }
    outColor = vec4(color, 1.0);
}
