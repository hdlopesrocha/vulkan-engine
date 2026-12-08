#ifndef CELESTIAL_SPHERE_GLSL
#define CELESTIAL_SPHERE_GLSL

// ── Celestial sphere: real all-sky photo + a physically lit moon ───────────
//
// Shared by the on-screen sky (SkyRenderer.frag) and the equirectangular
// reflection probe (SkyRendererEquirect.frag), so both show the same sky.
//
// Star photo
//   The Milky Way / real stars come from an equirectangular photograph of the
//   whole celestial sphere (assets/textures/sky/milkyway.jpg, ESO/S. Brunier). The
//   image is a *galactic* panorama, so the direction is first rotated into the
//   photo's frame: `starMapTilt` inclines the galactic plane to the real
//   ~62.6° angle it has over a mid-latitude observer, and `starMapYaw` spins
//   the sky around the zenith. Sampling in direction space means the stars stay
//   pinned to the celestial sphere while the camera moves (no screen-space
//   shimmer, no poles, no seams). If the photo is unavailable, the procedural
//   lattice in Stars.glsl is used instead.
//
// Moon
//   The moon is a sphere of the authored angular radius, positioned at
//   `moonDirection`. Its phase is computed per pixel from the scene light
//   direction (Lambertian dot(surface normal, sun direction)), so moving the
//   sun produces the correct waxing/waning crescent without a separate phase
//   uniform. The visible lunar surface gets a subtle procedural maria/crater
//   albedo and a faint blue earth-shine on the night side.
//
// Atmospheric colour
//   Moonlight and starlight are extinguished along the same air-mass path the
//   observer looks through: Kasten & Young's relative airmass times the
//   authored Rayleigh/Mie coefficients and scale height. Near the horizon the
//   blue end is removed first, so the moon turns orange/red and dims; overhead
//   it stays neutral white. No day/night gate is applied to the moon — a
//   daytime moon is rendered exactly like a night one, just against a bright
//   sky, which is what makes it visible during the day.
//
// Requires: the SkyUniform block as `sky` (set=0 binding=6), the equirect star
// photo at binding 29, and Perlin noise from includes/noise/Perlin.glsl.

#include "../noise/Perlin.glsl"
#include "Stars.glsl"

layout(set = 0, binding = 29) uniform sampler2D skyStarMap;
// Real lunar maps (bindings 30/31/32). Albedo is sRGB, normal is linear, and
// the packed surface map stores R = roughness, G = AO, B = height. The
// upstream 1x1 fallbacks keep every binding valid when the assets are absent;
// moonTexturesEnabled then selects the procedural disc.
layout(set = 0, binding = 30) uniform sampler2D moonAlbedoMap;
layout(set = 0, binding = 31) uniform sampler2D moonNormalMap;
layout(set = 0, binding = 32) uniform sampler2D moonSurfaceMap;

const float CELESTIAL_PI = 3.14159265358979323846;

// Relative optical airmass (Kasten & Young 1989), clamped to the range the
// formula is meaningful in. 1 at the zenith, ~38 at the horizon.
float celestialAirmass(float elevationRadians) {
    float e = clamp(degrees(elevationRadians), 0.0, 90.0);
    float m = 1.0 / (sin(elevationRadians) + 0.50572 * pow(e + 6.07995, -1.6364));
    return clamp(m, 1.0, 40.0);
}

// Per-channel transmittance of the atmosphere between the observer and a
// celestial source in direction `dir`. Uses the SAME Rayleigh/Mie coefficients
// and scale height as the scene atmosphere (Atmosphere.glsl), but with a real
// air-mass rather than the artist fog slab: the moon at 2° elevation passes
// through ~28 air masses and loses almost all of its blue light.
vec3 celestialTransmittance(vec3 dir) {
    if (sky.atmosphereEnabled == 0u) return vec3(1.0);
    float m = celestialAirmass(max(dir.y, 0.0));
    float H = max(sky.atmosphereHeight, 1.0);
    vec3 beta = max(sky.scatterRayleigh, vec3(0.0)) + max(sky.scatterMie, vec3(0.0));
    vec3 tau = beta * (H * m);
    return exp(-clamp(tau, vec3(0.0), vec3(40.0)));
}

// ── Atmospheric lens ──────────────────────────────────────────────────────
// A low ray passes through a long air column; the same haze that reddens and
// dims the moon also bends the apparent sky. This is an artistic version of
// that refraction: the airmass and the authored fog density scale a small
// angular magnification near the horizon. It is applied to the Milky Way /
// star photo and to the moon disc, not to the sun.
float celestialHaze() {
    if (sky.atmosphereEnabled == 0u) return 0.0;
    const float densityHaze = max(sky.fogDensity, 0.0) * 1.2e4;
    const float distanceHaze = max(sky.fogDistanceDensity, 0.0) * 1.5e5;
    return clamp(densityHaze + distanceHaze, 0.0, 1.0);
}

float celestialMagnification(vec3 dir) {
    if (sky.atmosphereEnabled == 0u) return 1.0;
    const float elevation = clamp(dir.y, 0.0, 1.0);
    const float air = clamp((celestialAirmass(asin(elevation)) - 1.0) / 12.0,
                            0.0, 1.25);
    const float horizon = 1.0 - smoothstep(0.05, 0.55, elevation);
    return 1.0 + 0.30 * air * horizon * celestialHaze();
}

// Magnify the celestial sphere by sampling a smaller altitude for the same
// azimuth: source features subtend a larger angle near the horizon while the
// zenith stays fixed. The horizon itself stays at altitude 0, so the fade and
// the ground clip are unchanged.
vec3 celestialMagnifiedDirection(vec3 dir) {
    const float mag = celestialMagnification(dir);
    if (mag <= 1.001) return dir;
    const float y = clamp(dir.y, -1.0, 1.0);
    const float horizontal = sqrt(max(1.0 - y * y, 0.0));
    if (horizontal < 1.0e-5) return dir;
    const float sampledAltitude = asin(y) / mag;
    const float c = cos(sampledAltitude);
    const float s = sin(sampledAltitude);
    return normalize(vec3(dir.x / horizontal * c, s,
                          dir.z / horizontal * c));
}

// Direction in the star photo's frame (galactic equator horizontal in the
// source panorama, re-inclined here).
vec3 celestialMapDirection(vec3 dir) {
    float ct = cos(sky.starMapTilt);
    float st = sin(sky.starMapTilt);
    vec3 p = vec3(dir.x,
                  ct * dir.y + st * dir.z,
                  ct * dir.z - st * dir.y);
    float cy = cos(sky.starMapYaw);
    float sy = sin(sky.starMapYaw);
    return vec3(cy * p.x + sy * p.z, p.y, cy * p.z - sy * p.x);
}

// Equirectangular lookup of the real star photo. `mask` is the night factor
// times the authored star intensity.
vec3 celestialStarMap(vec3 dir, float mask) {
    const vec3 lensDir = celestialMagnifiedDirection(normalize(dir));
    if (sky.starMapEnabled == 0u) return starField(lensDir, mask);
    if (mask <= 0.001) return vec3(0.0);
    vec3 p = celestialMapDirection(lensDir);
    float u = atan(p.z, p.x) / (2.0 * CELESTIAL_PI) + 0.5;
    float v = acos(clamp(p.y, -1.0, 1.0)) / CELESTIAL_PI;
    vec3 c = texture(skyStarMap, vec2(u, v)).rgb;
    // The published panorama is contrast-stretched for print: lift the black
    // point so empty sky stays black instead of glowing grey.
    c = max(c - 0.003, vec3(0.0)) * 1.003;
    // Stars vanish below the horizon and are extinguished at it, exactly like
    // the moon's light path.
    float horizon = smoothstep(-0.02, 0.05, dir.y);
    return c * celestialTransmittance(dir) * (sky.starMapIntensity * mask * horizon);
}

// Moon radiance along `dir` (0 outside the disc). The sphere is lit by the
// scene light direction; the phase therefore follows the sun automatically.
vec3 celestialMoon(vec3 dir, vec3 moonDir, vec3 sunDir) {
    if (sky.moonEnabled == 0u) return vec3(0.0);
    // Keep the disc above the horizon: fade the whole body out as its centre
    // approaches 0° elevation. The airmass extinction already makes it very
    // faint there, so this only removes the below-horizon ghost.
    float horizon = smoothstep(-0.01, 0.01, moonDir.y);
    if (horizon <= 0.0) return vec3(0.0);

    // The atmosphere magnifies the disc near the horizon; the angular radius
    // grows with the same airmass/fog every other celestial term uses.
    const float moonMagnification = celestialMagnification(moonDir);
    const float angularRadius = sky.moonAngularRadius * moonMagnification;
    float mu = dot(dir, moonDir);
    float sinR = max(sin(angularRadius), 1.0e-6);
    float cosR = cos(angularRadius);
    if (mu < cosR) return vec3(0.0);

    // Local basis across the disc. |q| = 1 at the limb, 0 at its centre.
    vec3 reference = (abs(moonDir.y) > 0.99) ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(moonDir, reference));
    vec3 up = cross(right, moonDir);
    vec3 tangent = dir - moonDir * mu;
    vec2 q = vec2(dot(tangent, right), dot(tangent, up)) / sinR;
    if (dot(q, q) > 1.0) return vec3(0.0);
    float z = sqrt(max(1.0 - dot(q, q), 0.0));

    // Surface normal of the visible near hemisphere: it points back at the
    // observer (the basis vectors are tangent and -moonDir is toward the eye).
    vec3 n = right * q.x + up * q.y - moonDir * z;

    // Angular edge antialiasing (the disc is only a few pixels wide).
    float ang = acos(clamp(mu, -1.0, 1.0));
    float edge = 1.0 - smoothstep(angularRadius * 0.90, angularRadius, ang);

    // Albedo and relief first, then light the normal-mapped surface.
    vec3 albedo;
    float roughness = 1.0;
    float ao = 1.0;
    if (sky.moonTexturesEnabled != 0u) {
        // Map the visible near-side normal into the lunar equirectangular
        // frame (u = longitude, v = latitude; v=0 is the north pole). The
        // sub-Earth point is u=0.5, v=0.5, matching the LROC map centre.
        vec3 front = -moonDir;
        vec3 worldUp = vec3(0.0, 1.0, 0.0);
        vec3 north = worldUp - front * dot(worldUp, front);
        if (dot(north, north) < 1.0e-5) {
            vec3 alt = vec3(0.0, 0.0, 1.0);
            north = alt - front * dot(alt, front);
        }
        north = normalize(north);
        vec3 east = normalize(cross(north, front));
        float x = dot(n, east);
        float z = dot(n, front);
        // atan(0,0) is undefined exactly at the poles; choose 0 longitude
        // there (the map seam is not visible on the near side).
        float lon = (abs(x) + abs(z) > 1.0e-6) ? atan(x, z) : 0.0;
        float lat = asin(clamp(dot(n, north), -1.0, 1.0));
        vec2 uv = vec2(0.5 + lon / (2.0 * CELESTIAL_PI),
                       0.5 - lat / CELESTIAL_PI);

        vec3 surfaceMap = texture(moonSurfaceMap, uv).rgb;
        roughness = clamp(surfaceMap.r, 0.15, 1.0);
        ao = clamp(surfaceMap.g, 0.0, 1.0);
        // Height is used for a very subtle albedo variation; the normal map
        // carries the actual crater relief.
        albedo = texture(moonAlbedoMap, uv).rgb * (0.94 + 0.06 * surfaceMap.b);

        // Tangent-space normal map. The local sphere normal n is the base;
        // T=east, B=north; the map was generated with x=-dh/du, y=+dh/dv.
        vec3 T = cross(north, n);
        T = (dot(T, T) > 1.0e-8) ? normalize(T) : east;
        vec3 Bn = cross(n, T);
        vec3 nt = texture(moonNormalMap, uv).rgb * 2.0 - 1.0;
        n = normalize(n * nt.z + T * nt.x + Bn * nt.y);

        albedo *= sky.moonTint;
        // The LROC mosaic is natural-colour but reads warm/tan under the
        // engine's white sun; the lunar regolith is nearly neutral grey.
        float luma = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
        albedo = mix(vec3(luma), albedo, 0.42);
        albedo *= mix(1.0, ao, 0.65);
        albedo *= 1.55; // LROC mosaic is calibrated for display, not HDR.
    } else {
        // Procedural fallback: bright highlands with darker maria and a fine
        // regolith speckle, pinned to the moon's local frame.
        float maria = smoothstep(-0.08, 0.22, fbm(n * 2.4 + vec3(11.3), 4, 0.55));
        albedo = mix(vec3(0.88, 0.87, 0.84), vec3(0.50, 0.50, 0.53), maria);
        float speckle = fbm(n * 17.0, 3, 0.5);
        albedo *= 0.90 + 0.10 * smoothstep(-0.25, 0.35, speckle);
        albedo *= sky.moonTint;
    }

    // Lambertian + Lommel-Seeliger lighting on the final (normal-mapped)
    // normal. A full moon (sun opposite the moon) lands on n ~ sunDir and a
    // new moon on n ~ -sunDir.
    float ndl = max(dot(n, sunDir), 0.0);
    float muView = max(dot(n, -dir), 0.0);
    float ls = ndl / max(ndl + muView, 1.0e-4);
    float lit = clamp(mix(ndl, 2.0 * ls, 0.65), 0.0, 1.0);

    // Earthshine: the Earth's disc (as seen from the Moon) lights the night
    // side blue-grey at a few percent of the sunlit surface.
    vec3 earthshine = albedo * sky.moonEarthshine * vec3(0.55, 0.70, 1.0);
    vec3 surface = albedo * lit + earthshine * (1.0 - clamp(ndl, 0.0, 1.0));
    // A tiny broad regolith sheen; rough lunar material has almost no
    // specular. Guard the half-vector: at new moon sunDir ~ dir and
    // normalize(0) would inject NaNs into the sky.
    vec3 hv = sunDir - dir;
    float hlen2 = dot(hv, hv);
    float spec = 0.0;
    if (hlen2 > 1.0e-6 && ndl > 1.0e-4) {
        vec3 h = hv * inversesqrt(hlen2);
        float gloss = 1.0 - clamp(roughness, 0.15, 1.0);
        spec = pow(max(dot(n, h), 0.0), mix(96.0, 4.0, roughness)) *
               gloss * 0.03 * ao;
    }
    surface += vec3(spec);

    // Extinction along the observer's path reddens and dims the disc near the
    // horizon; overhead it is essentially white.
    vec3 radiance = surface * sky.moonBrightness * celestialTransmittance(dir);
    return radiance * (edge * horizon);
}

#endif // CELESTIAL_SPHERE_GLSL
