#ifndef CELESTIAL_SPHERE_GLSL
#define CELESTIAL_SPHERE_GLSL

// ── Celestial sphere: real all-sky photo + a physically lit moon ───────────
//
// Shared by the on-screen sky (SkyRenderer.frag) and the equirectangular
// reflection probe (SkyRendererEquirect.frag), so both show the same sky.
//
// Star photo
//   The Milky Way / real stars come from an equirectangular photograph of the
//   whole celestial sphere (textures/sky/milkyway.jpg, ESO/S. Brunier). The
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
    if (sky.starMapEnabled == 0u) return starField(dir, mask);
    if (mask <= 0.001) return vec3(0.0);
    vec3 p = celestialMapDirection(normalize(dir));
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

    float mu = dot(dir, moonDir);
    float sinR = max(sin(sky.moonAngularRadius), 1.0e-6);
    float cosR = cos(sky.moonAngularRadius);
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
    float edge = 1.0 - smoothstep(sky.moonAngularRadius * 0.90, sky.moonAngularRadius, ang);

    // Lambertian lunar surface. A full moon (sun opposite the moon) lands on
    // n ~ sunDir and a new moon on n ~ -sunDir.
    float ndl = dot(n, sunDir);
    float lit = max(ndl, 0.0);

    // Albedo: bright highlands with darker maria and a fine regolith speckle.
    // Evaluated in the moon's local frame so the pattern is pinned to its face.
    float maria = smoothstep(-0.08, 0.22, fbm(n * 2.4 + vec3(11.3), 4, 0.55));
    vec3 albedo = mix(vec3(0.88, 0.87, 0.84), vec3(0.50, 0.50, 0.53), maria);
    float speckle = fbm(n * 17.0, 3, 0.5);
    albedo *= 0.90 + 0.10 * smoothstep(-0.25, 0.35, speckle);
    albedo *= sky.moonTint;

    // Earthshine: the Earth's disc (as seen from the Moon) lights the night
    // side blue-grey at a few percent of the sunlit surface.
    vec3 earthshine = albedo * sky.moonEarthshine * vec3(0.55, 0.70, 1.0);
    vec3 surface = albedo * lit + earthshine * (1.0 - lit);

    // Extinction along the observer's path reddens and dims the disc near the
    // horizon; overhead it is essentially white.
    vec3 radiance = surface * sky.moonBrightness * celestialTransmittance(dir);
    return radiance * (edge * horizon);
}

#endif // CELESTIAL_SPHERE_GLSL
