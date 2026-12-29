#ifndef PLANETARY_ATMOSPHERE_GLSL
#define PLANETARY_ATMOSPHERE_GLSL

// Phase 4 planet-scale atmosphere geometry and space/horizon helpers.
// Requires the canonical SkyUniform `sky` plus Atmosphere.glsl/AtmosphereLut.glsl
// (for atmospherePhysicalSky / LUT sampling). Geometry is evaluated in a
// camera-local spherical frame: the planet centre sits at distance R + camera
// altitude along local nadir, so large horizontal world coordinates do not
// lose precision and the flat terrain renderer does not need a curved world.
//
// The active shell uses SkyUniform::atmospherePlanet:
//   x scaleMode (0 local, 1 planet), y planet radius m, z top altitude m,
//   w cloud atmospheric attenuation; and atmosphereOptics for visibility haze.

const float PLANETARY_PI = 3.14159265358979323846;

bool planetaryModeActive() {
    return sky.atmosphereEnabled != 0u && sky.atmosphereModel.x >= 0.5 &&
           sky.atmospherePlanet.x >= 0.5;
}

float planetaryRadiusMeters() {
    return max(sky.atmospherePlanet.y, 1000.0);
}

float planetaryTopAltitudeMeters() {
    float r = planetaryRadiusMeters();
    return clamp(sky.atmospherePlanet.z, 100.0, r * 0.5);
}

float planetaryScaleHeight() {
    return max(sky.atmosphereHeight, 500.0);
}

// Analytic geometric horizon dip (radians) at altitude above the surface.
float planetaryHorizonDipRadians(float altitudeMeters) {
    float r = planetaryRadiusMeters();
    float h = max(altitudeMeters, 0.0);
    return acos(clamp(r / (r + h), 0.0, 1.0));
}

// Ray-sphere roots for the local spherical frame. Returns (near, far) or
// (-1, -1) when missed. `radius` is an absolute radius from the planet centre.
vec2 planetaryRaySphere(float altitudeMeters, vec3 dir, float radius) {
    float r = planetaryRadiusMeters();
    float r0 = r + max(altitudeMeters, -r * 0.5);
    float b = r0 * dir.y;
    float c = r0 * r0 - radius * radius;
    float disc = b * b - c;
    if (disc < 0.0) return vec2(-1.0);
    float s = sqrt(disc);
    return vec2(-b - s, -b + s);
}

struct PlanetRayInfo {
    float groundT;        // positive ground hit distance, <0 when missed
    float enterT;         // atmosphere segment start
    float exitT;          // atmosphere segment end
    float pathLength;     // exitT - enterT
    float column;         // relative exponential density integral (metres)
    float presence;       // scattering presence 0..1 from column
    vec3 transmittance;   // celestial/view transmittance through the segment
    bool hitsGround;
    bool hitsAtmosphere;
};

PlanetRayInfo planetaryRayInfo(float altitudeMeters, vec3 dir) {
    PlanetRayInfo info;
    info.groundT = -1.0;
    info.enterT = 0.0;
    info.exitT = 0.0;
    info.pathLength = 0.0;
    info.column = 0.0;
    info.presence = 0.0;
    info.transmittance = vec3(1.0);
    info.hitsGround = false;
    info.hitsAtmosphere = false;

    float R = planetaryRadiusMeters();
    float Htop = planetaryTopAltitudeMeters();
    float alt = max(altitudeMeters, 0.0);

    vec2 rg = planetaryRaySphere(alt, dir, R);
    if (rg.y > 1.0e-3) {
        float t = rg.x >= 0.0 ? rg.x : rg.y;
        if (t >= 0.0) {
            info.groundT = t;
            info.hitsGround = true;
        }
    }

    float t0 = 0.0;
    float t1 = 0.0;
    bool inAtmo = false;
    vec2 rt = planetaryRaySphere(alt, dir, R + Htop);
    if (alt < Htop) {
        if (rt.y > 1.0e-3) {
            t0 = 0.0;
            t1 = rt.y;
            inAtmo = true;
        }
    } else if (rt.y > 1.0e-3 && rt.x >= 0.0) {
        t0 = max(rt.x, 0.0);
        t1 = rt.y;
        inAtmo = true;
    }
    if (inAtmo && info.hitsGround && info.groundT < t1) {
        t1 = max(info.groundT, t0);
        if (t1 <= t0 + 1.0e-3) inAtmo = false;
    }
    if (!inAtmo) {
        return info;
    }
    info.hitsAtmosphere = true;
    info.enterT = t0;
    info.exitT = t1;
    info.pathLength = max(t1 - t0, 0.0);

    // Six-sample relative density column through the exponential atmosphere.
    float hScale = planetaryScaleHeight();
    const int kSamples = 6;
    float dt = info.pathLength / float(kSamples);
    float column = 0.0;
    float r0 = R + alt;
    for (int i = 0; i < kSamples; ++i) {
        float t = t0 + (float(i) + 0.5) * dt;
        vec3 p = vec3(0.0, r0, 0.0) + dir * t;
        float h = max(length(p) - R, 0.0);
        column += exp(-h / hScale) * dt;
    }
    info.column = min(max(column, 0.0), 1.0e8);
    info.presence = clamp(1.0 - exp(-info.column / max(0.18 * hScale, 1.0)),
                          0.0, 1.0);

    // Spectral transmittance through the column: Rayleigh + Mie (+ aerosol
    // visibility haze in planet mode) + a compact ozone approximation.
    vec3 beta = max(sky.scatterRayleigh, vec3(0.0)) +
                max(sky.scatterMie, vec3(0.0));
    float visKm = max(sky.atmosphereOptics.y, 0.5);
    float hazeExt = 0.09 * 3.912 / (visKm * 1000.0);
    beta += vec3(hazeExt);
    vec3 ozoneTau = vec3(0.65, 1.0, 0.30) *
                    (1.4e-6 * max(sky.atmosphereModel.y, 0.0) *
                     info.column * 0.25);
    vec3 tau = beta * info.column + ozoneTau;
    info.transmittance = exp(-clamp(tau, vec3(0.0), vec3(40.0)));
    return info;
}

// Planet surface colour seen from altitude/space (simple dark earth/haze tint
// derived from the existing authored sky/fog colours; no new palette).
vec3 planetarySurfaceColor(vec3 sunDir, float dayFactor) {
    float sunUp = clamp(sunDir.y * 1.4 + 0.1, 0.0, 1.0);
    vec3 dayCol = mix(sky.fogColor * 0.34, sky.horizonColor * 0.42, 0.5) *
                  (0.22 + 0.78 * sunUp);
    vec3 nightCol = max(sky.nightZenithColor, vec3(0.0)) *
                    clamp(sky.nightIntensity, 0.0, 1.0) * 0.45;
    return max(mix(nightCol, dayCol, dayFactor), vec3(0.0));
}

// Debug visualisations (sky pass modes 185..188):
//   0 boundary: red = ground hit, blue = atmosphere path, black = space;
//               white rim near the limb.
//   1 transmittance: RGB view transmittance.
//   2 horizon geometry: R = presence, G = ground hit, B = atmosphere hit.
//   3 space blend: R = space reveal (1-presence), G = presence, B = ground.
vec3 planetaryDebugView(float altitudeMeters, vec3 viewDir, int mode) {
    PlanetRayInfo info = planetaryRayInfo(altitudeMeters, normalize(viewDir));
    if (mode == 0) {
        if (info.hitsGround) {
            return vec3(1.0, 0.18, 0.05);
        }
        if (info.hitsAtmosphere) {
            return vec3(0.05, 0.25, 0.45) * (0.25 + 0.75 * info.presence) +
                   vec3(0.6) * smoothstep(0.85, 1.0, info.presence) * 0.25;
        }
        return vec3(0.01, 0.01, 0.02);
    }
    if (mode == 1) {
        return info.transmittance;
    }
    if (mode == 2) {
        return vec3(info.presence, info.hitsGround ? 1.0 : 0.0,
                    info.hitsAtmosphere ? 1.0 : 0.0);
    }
    return vec3(1.0 - info.presence, info.presence,
                info.hitsGround ? 1.0 : 0.0);
}

#endif // PLANETARY_ATMOSPHERE_GLSL
