#version 450

#include "../../includes/Locations.glsl"

layout(location = VARY_POSWORLD) in vec3 fragPosWorld;
layout(location = VARY_NORMAL) in vec3 fragNormal;

#include "../../includes/SceneBindings.glsl"
#include "../../includes/weather/SkyView.glsl"
#include "../../includes/weather/Atmosphere.glsl"
#include "../../includes/weather/AtmosphereLut.glsl"
#include "../../includes/weather/PlanetaryAtmosphere.glsl"
#include "../../includes/DebugModes.glsl"
#include "../../includes/weather/Clouds.glsl"
#include "../../includes/weather/CelestialSphere.glsl"
#include "../../includes/weather/Aurora.glsl"

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

void main() {
    // Compute direction from camera to fragment (UBO exposes viewPos)
    vec3 viewDir = normalize(fragPosWorld - ubo.viewPosition);
    // Use the Y component for gradient (up = 1, down = -1)
    float t = clamp(viewDir.y * 0.5 + 0.5, 0.0, 1.0);

    // Read colors from Sky UBO (set by SkyWidget)
    vec3 horizonColor = sky.horizonColor;
    vec3 zenithColor = sky.zenithColor;

    // Warmth factor based on light elevation: when sun is low (lightDir.y near 0 or negative), increase warmth
    float userWarmth = clamp(sky.warmth, 0.0, 1.0);
    // Flip lightDir.y so positive elevation corresponds to sun above the horizon
    float sunElev = -clamp(ubo.lightElevation, -1.0, 1.0); // 1=overhead, 0=horizon, -1=below
    // Sun direction in world space (toward the sun).
    vec3 sunDir = -normalize(ubo.lightDirection);
    // compute a smooth factor in [0,1] where 1 means sun at horizon or below (warm sunsets)
    float sunFactor = clamp((1.0 - sunElev) * 0.75, 0.0, 1.0);
    sunFactor = pow(sunFactor, 1.5); // bias towards stronger effect when very low
    vec3 warmTint = vec3(1.0, 0.45, 0.2);
    horizonColor = mix(horizonColor, warmTint, sunFactor * userWarmth);

    // Slightly warm the zenith when sun is very low (creates dusk glow)
    float zenithWarm = smoothstep(0.0, 0.4, sunFactor) * 0.35 * userWarmth;
    zenithColor = mix(zenithColor, warmTint * 0.6, zenithWarm);

    // Apply exponent to control gradient falloff (allow widget override)
    float exponent = max(sky.exponent, 0.01);
    // Optionally bias exponent by sun elevation so sunsets have longer transition
    exponent *= mix(1.0, 1.6, pow(sunFactor, 0.8));
    float tt = pow(t, exponent);
    vec3 dayColor = mix(horizonColor, zenithColor, tt);

    // --- Night blending ---
    // Compute a smooth day factor from sun elevation (sunElev in [-1,1])
    float dayFactor = smoothstep(-0.2, 0.2, sunElev);
    // Physical scattering path: replace the authored day gradient with the
    // precomputed Rayleigh/Mie/ozone LUT; the night gradient, stars, Moon and
    // aurora remain the shared night-sky blocks.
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
    // Read night colors and intensity from Sky UBO
    vec3 nightHor = sky.nightHorizonColor;
    vec3 nightZen = sky.nightZenithColor;
    float nightIntensity = clamp(sky.nightIntensity, 0.0, 1.0);
    float starIntensity = clamp(sky.starIntensity, 0.0, 1.0);
    vec3 nightColor = mix(nightHor, nightZen, tt);

    // Blend final color between night and day based on dayFactor. Night
    // intensity scales the authored night gradient (1 = full colour, 0 = black);
    // it must not remove the night dome at the default value of 1.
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

    // Star field: a direction-space lattice (includes/weather/Stars.glsl), so the
    // pattern is anchored to the celestial sphere instead of the far-plane
    // world position. The old world-position hash re-rolled every pixel on
    // camera rotation and streaked at the horizon.
    float spaceReveal = planetMode ? (1.0 - planetRay.presence) : 0.0;
    float starMask = (1.0 - dayFactor * (1.0 - spaceReveal)) * starIntensity;
    vec3 stars = celestialStarMap(viewDir, starMask) *
                 celestialTint * planetVisible;
    // Aurora: IFS "flame" curtains (includes/weather/Aurora.glsl), night-only.
    // Added to the sky background before the cloud march so clouds occlude it.
    vec3 aurora = auroraRadiance(viewDir, 1.0 - dayFactor) *
                 celestialTint * planetVisible;
    // --- Sun flare/glow ---
    // --- Moon ---
    // Lit sphere at the authored direction: phase from the live sun, colour
    // extinguished by the same atmosphere the view ray crosses. Drawn before
    // the cloud march so clouds occlude it.
    vec3 moon = celestialMoon(viewDir, sky.moonDirection, sunDir);
    if (planetMode) {
        moon *= planetVisible * mix(vec3(1.0), celestialTint, 0.35);
    }
    // Project sun direction into view space (from camera)
    float sunDot = dot(viewDir, sunDir);
    // Sun flare: strong when looking at sun, fades with angle
    float sunFlare = clamp(sky.sunFlare, 0.0, 2.0); // z = user sun flare intensity
    float flare = pow(max(sunDot, 0.0), 800.0 * (1.0 - sunElev * 0.5)) * sunFlare * dayFactor;
    // Sun colour comes from the authored light (src/world/weather/season/time of day);
    // a low sun only adds a mild extra reddening on top of it.
    vec3 sunColor = mix(ubo.lightColor, ubo.lightColor * warmTint,
                        clamp(sunFactor * userWarmth * 0.5, 0.0, 1.0));
    // Sky background before clouds (gradient + stars + aurora + moon + sun disc).
    vec3 halo = celestialMoonHalo(viewDir);
    if (planetMode) halo *= planetVisible * celestialTint;
    vec3 lunarScatter = atmosphereLunarScatter(viewDir) * (1.0 - dayFactor);
    if (planetMode) lunarScatter *= planetRay.presence * planetVisible;
    // Physical sun disc (LUT extinction + limb darkening) replaces the
    // diffuse-only flare when the physical sky model is active; the authored
    // flare remains as a soft bloom around it.
    vec3 sunDisc = atmosphereSunDisc(viewDir, sunDir, sunColor, ubo.viewPosition.y);
    vec3 flareTerm = sunColor * flare;
    if (planetMode) {
        flareTerm *= planetVisible * planetRay.presence *
                     mix(vec3(1.0), celestialTint, 0.5);
        sunDisc *= planetVisible;
    }
    vec3 color = baseColor + stars + aurora + moon + halo + lunarScatter +
                 flareTerm + sunDisc;
    // Volumetric clouds: raymarched through the three altitude tiers from the
    // camera position. Slab intersection decides visibility, so this covers
    // every direction: from below, from above (cloud tops), from inside, and
    // at the horizon.
    // Cloud ray-cast quality (Settings: Raycast Pixel Size): one cloud ray
    // per NxN screen-pixel block (block center), so the clouds pixelate while
    // the sky gradient, stars and sun stay per-pixel. 1 = one ray per pixel.
    vec3 cloudViewDir = normalize(viewDir);
    if (sky.cloudRaycastPixelSize > 1.5) {
        vec2 blockPx = (floor(gl_FragCoord.xy / sky.cloudRaycastPixelSize) + 0.5)
                     * sky.cloudRaycastPixelSize;
        vec2 blockNdc = blockPx * sky.invScreenSize * 2.0 - 1.0;
        vec4 farH = ubo.invViewProjection * vec4(blockNdc, 1.0, 1.0);
        if (abs(farH.w) > 1e-8) {
            cloudViewDir = normalize(farH.xyz / farH.w - ubo.viewPosition);
        }
    }
    if (sky.cloudsEnabled != 0u) {
        vec4 clouds = raymarchClouds(ubo.viewPosition, cloudViewDir,
                                     normalize(sunDir), sunColor * dayFactor
                                     + vec3(0.02) * (1.0 - dayFactor),
                                     color, dayFactor, 0);
        color = color * clouds.a + clouds.rgb;
    }
    // SDF cloud inspection (§29): replaces the final sky color with the
    // selected volume diagnostic. The equirect probe always renders the
    // final image so reflections stay clean.
    int dbgMode = ubo.debugMode;
    if (dbgMode >= DEBUG_MODE_ATMOSPHERE_PLANET_BOUNDARY &&
        dbgMode <= DEBUG_MODE_ATMOSPHERE_PLANET_SPACE_BLEND) {
        int pmode = dbgMode - DEBUG_MODE_ATMOSPHERE_PLANET_BOUNDARY;
        outColor = vec4(planetaryDebugView(ubo.viewPosition.y, cloudViewDir,
                                           pmode), 1.0);
        return;
    }
    if (dbgMode >= DEBUG_MODE_CLOUD_LOD_FACTORS &&
        dbgMode <= DEBUG_MODE_CLOUD_LOD_HIERARCHY) {
        int lodMode = 24 + (dbgMode - DEBUG_MODE_CLOUD_LOD_FACTORS);
        outColor = vec4(cloudDebugView(ubo.viewPosition, cloudViewDir,
                                       normalize(sunDir), lodMode), 1.0);
        return;
    }
    if (dbgMode >= DEBUG_MODE_CLOUD_SHADOW_OPTICAL_DEPTH &&
        dbgMode <= DEBUG_MODE_CLOUD_SPATIAL_PRECIPITATION) {
        int envMode = 28 + (dbgMode - DEBUG_MODE_CLOUD_SHADOW_OPTICAL_DEPTH);
        outColor = vec4(cloudDebugView(ubo.viewPosition, cloudViewDir,
                                       normalize(sunDir), envMode), 1.0);
        return;
    }
    if (dbgMode == DEBUG_MODE_MOON_BOUNDARY) {
        outColor = vec4(celestialMoonBoundaryDebug(viewDir), 1.0);
        return;
    }
    if (dbgMode >= DEBUG_MODE_CLOUD_SDF && dbgMode <= DEBUG_MODE_CLOUD_SKIP) {
        vec3 dbgCol = cloudDebugView(ubo.viewPosition, cloudViewDir,
                                     normalize(sunDir), dbgMode - DEBUG_MODE_CLOUD_SDF + 1);
        outColor = vec4(dbgCol, 1.0);
        return;
    }
    if (dbgMode >= DEBUG_MODE_CLOUD_MORPH_COMPONENTS &&
        dbgMode <= DEBUG_MODE_CLOUD_SDF_CONSISTENCY) {
        int morphMode = 11 + (dbgMode - DEBUG_MODE_CLOUD_MORPH_COMPONENTS);
        vec3 dbgCol = cloudDebugView(ubo.viewPosition, cloudViewDir,
                                     normalize(sunDir), morphMode);
        outColor = vec4(dbgCol, 1.0);
        return;
    }
    if (dbgMode >= DEBUG_MODE_CLOUD_LIGHT_OPTICAL_DEPTH &&
        dbgMode <= DEBUG_MODE_CLOUD_LIGHT_FINAL) {
        int lightMode = 16 + (dbgMode - DEBUG_MODE_CLOUD_LIGHT_OPTICAL_DEPTH);
        vec3 dbgCol = cloudDebugView(ubo.viewPosition, cloudViewDir,
                                     normalize(sunDir), lightMode);
        outColor = vec4(dbgCol, 1.0);
        return;
    }
    outColor = vec4(color, 1.0);
}
