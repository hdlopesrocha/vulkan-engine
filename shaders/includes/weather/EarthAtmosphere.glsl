#ifndef EARTH_ATMOSPHERE_GLSL
#define EARTH_ATMOSPHERE_GLSL

// Physically motivated spherical Earth atmosphere for the planetary globe pass.
// Pure functions (no uniforms/textures): double-single camera-relative ray
// geometry, exponential Rayleigh/Mie/ozone layers, visibility haze, curved
// shell optical depth, wavelength-dependent transmittance, single scattering
// with Henyey-Greenstein Mie phase and a bounded practical multiple-scattering
// approximation. CPU twin: src/world/planetary/EarthAtmosphereModel.cpp.

const float EARTH_ATMO_PI = 3.14159265358979323846;

struct EarthDS {
    float hi;
    float lo;
};

EarthDS earthDs(float hi, float lo) {
    EarthDS r;
    r.hi = hi;
    r.lo = lo;
    return r;
}

EarthDS earthDsQuickTwoSum(float a, float b) {
    float s = a + b;
    float e = b - (s - a);
    return earthDs(s, e);
}

EarthDS earthDsTwoSum(float a, float b) {
    float s = a + b;
    float v = s - a;
    float e = (a - (s - v)) + (b - v);
    return earthDs(s, e);
}

EarthDS earthDsAdd(EarthDS a, EarthDS b) {
    EarthDS s = earthDsTwoSum(a.hi, b.hi);
    float lo = s.lo + a.lo + b.lo;
    return earthDsQuickTwoSum(s.hi, lo);
}

EarthDS earthDsNeg(EarthDS a) {
    return earthDs(-a.hi, -a.lo);
}

EarthDS earthDsSub(EarthDS a, EarthDS b) {
    return earthDsAdd(a, earthDsNeg(b));
}

void earthTwoProd(float a, float b, out float p, out float e) {
    p = a * b;
    // Dekker split (no reliance on optional fma); valid for the planetary
    // magnitudes used here (well below overflow).
    float ca = 4097.0 * a;
    float ah = ca - (ca - a);
    float al = a - ah;
    float cb = 4097.0 * b;
    float bh = cb - (cb - b);
    float bl = b - bh;
    e = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
}

EarthDS earthDsMul(EarthDS a, EarthDS b) {
    float p;
    float e;
    earthTwoProd(a.hi, b.hi, p, e);
    e += a.hi * b.lo + a.lo * b.hi;
    return earthDsQuickTwoSum(p, e);
}

EarthDS earthDsMulF(EarthDS a, float b) {
    float p;
    float e;
    earthTwoProd(a.hi, b, p, e);
    e += a.lo * b;
    return earthDsQuickTwoSum(p, e);
}

EarthDS earthDsDiv(EarthDS a, EarthDS b) {
    if (abs(b.hi) < 1.0e-30) return earthDs(0.0, 0.0);
    float q1 = a.hi / b.hi;
    EarthDS r = earthDsSub(a, earthDsMulF(b, q1));
    float q2 = r.hi / b.hi;
    return earthDsQuickTwoSum(q1, q2);
}

EarthDS earthDsSqrt(EarthDS a) {
    if (a.hi <= 0.0) {
        if (a.hi < 0.0 && a.hi + a.lo <= 0.0) return earthDs(0.0, 0.0);
        return earthDs(0.0, 0.0);
    }
    float s = sqrt(a.hi);
    EarthDS ss = earthDsMulF(earthDs(s, 0.0), s);
    EarthDS diff = earthDsSub(a, ss);
    float corr = diff.hi / max(2.0 * s, 1.0e-20);
    return earthDsQuickTwoSum(s, corr);
}

EarthDS earthDsDot2(vec3 aHi, vec3 aLo, vec3 bHi, vec3 bLo) {
    EarthDS sum = earthDs(0.0, 0.0);
    for (int i = 0; i < 3; ++i) {
        float p;
        float e;
        earthTwoProd(aHi[i], bHi[i], p, e);
        e += aHi[i] * bLo[i] + aLo[i] * bHi[i] + aLo[i] * bLo[i];
        sum = earthDsAdd(sum, earthDs(p, e));
    }
    return sum;
}

EarthDS earthDsDotDir(vec3 oHi, vec3 oLo, vec3 dir) {
    return earthDsDot2(oHi, oLo, dir, vec3(0.0));
}

// Stable sphere intersection in double-single precision. Returns false on a
// miss; tNear/tFar are oriented ray parameters (tNear may be negative when the
// origin is inside the sphere).
bool earthRaySphereDS(vec3 oHi, vec3 oLo, vec3 dir, float radius,
                      out float tNear, out float tFar) {
    EarthDS b = earthDsDotDir(oHi, oLo, dir);
    EarthDS oo = earthDsDot2(oHi, oLo, oHi, oLo);
    EarthDS rr = earthDsMulF(earthDs(radius, 0.0), radius);
    EarthDS c = earthDsSub(oo, rr);
    EarthDS disc = earthDsSub(earthDsMul(b, b), c);
    if (disc.hi < 0.0) {
        tNear = 0.0;
        tFar = 0.0;
        return false;
    }
    EarthDS s = earthDsSqrt(disc);
    EarthDS negB = earthDsNeg(b);
    EarthDS t0 = earthDsSub(negB, s);
    EarthDS t1 = earthDsAdd(negB, s);
    // Stable near root when the origin is outside the sphere: c / (-b + s)
    // avoids cancellation near the surface/horizon.
    if (c.hi > 0.0) {
        EarthDS denom = earthDsAdd(negB, s);
        if (denom.hi > 1.0e-20 && denom.hi > 0.0) {
            t0 = earthDsDiv(c, denom);
            t1 = denom;
        }
    }
    if (t1.hi < 0.0) {
        tNear = 0.0;
        tFar = 0.0;
        return false;
    }
    tNear = t0.hi;
    tFar = t1.hi;
    return true;
}

struct EarthAtmoMedium {
    float planetRadius;
    float topAltitude;
    float scaleRayleigh;
    float scaleMie;
    float ozoneCenter;
    float ozoneHalfWidth;
    vec3 betaRayleigh;
    vec3 betaMie;
    vec3 betaOzone;
    vec3 betaHaze;
    float mieG;
    float multiScatter;
    float skyExposure;
    float densityScale;
};

EarthAtmoMedium earthAtmoMedium(vec4 shape, vec4 shape2, vec4 betaR,
                                vec4 betaM, vec4 betaO, vec4 haze,
                                vec4 density) {
    EarthAtmoMedium m;
    m.planetRadius = shape.x;
    m.topAltitude = shape.y;
    m.scaleRayleigh = max(shape.z, 1.0);
    m.scaleMie = max(shape.w, 1.0);
    m.ozoneCenter = shape2.x;
    m.ozoneHalfWidth = max(shape2.y, 1.0);
    m.mieG = clamp(shape2.z, -0.95, 0.95);
    m.multiScatter = max(shape2.w, 0.0);
    m.betaRayleigh = max(betaR.rgb, vec3(0.0));
    m.betaMie = max(betaM.rgb, vec3(0.0));
    m.betaOzone = max(betaO.rgb, vec3(0.0));
    m.betaHaze = max(haze.rgb, vec3(0.0));
    m.skyExposure = max(betaR.w, 0.0);
    m.densityScale = max(density.x, 0.0);
    return m;
}

float earthAtmoRayleighDensity(float altitude, EarthAtmoMedium m) {
    float h = max(altitude, 0.0);
    return exp(-clamp(h / m.scaleRayleigh, 0.0, 60.0));
}

float earthAtmoMieDensity(float altitude, EarthAtmoMedium m) {
    float h = max(altitude, 0.0);
    return exp(-clamp(h / m.scaleMie, 0.0, 60.0));
}

float earthAtmoOzoneDensity(float altitude, EarthAtmoMedium m) {
    float z = (altitude - m.ozoneCenter) / m.ozoneHalfWidth;
    return exp(-clamp(z * z, 0.0, 60.0));
}

vec3 earthAtmoExtinctionAt(float altitude, EarthAtmoMedium m) {
    float rhoR = earthAtmoRayleighDensity(altitude, m);
    float rhoM = earthAtmoMieDensity(altitude, m);
    float rhoO = earthAtmoOzoneDensity(altitude, m);
    return m.betaRayleigh * rhoR + (m.betaMie + m.betaHaze) * rhoM +
           m.betaOzone * rhoO;
}

float earthAtmoRayleighPhase(float cosTheta) {
    float mu = clamp(cosTheta, -1.0, 1.0);
    return (3.0 / (16.0 * EARTH_ATMO_PI)) * (1.0 + mu * mu);
}

float earthAtmoMiePhase(float cosTheta, float g) {
    float gg = clamp(g, -0.95, 0.95);
    float g2 = gg * gg;
    float mu = clamp(cosTheta, -1.0, 1.0);
    float denom = pow(max(1.0 + g2 - 2.0 * gg * mu, 1.0e-4), 1.5);
    return (1.0 - g2) / max(denom, 1.0e-4) / (4.0 * EARTH_ATMO_PI);
}

// Shift a float point radially by the camera residual's radial component so
// altitude/optical-depth calculations keep double-derived precision.
vec3 earthApplyRadialResidual(vec3 p, vec3 residual, out float radius) {
    float r = length(p);
    if (r < 1.0e-3) {
        radius = r;
        return p;
    }
    vec3 up = p / r;
    float corr = dot(residual, up);
    radius = r + corr;
    return p + up * corr;
}

vec3 earthAtmoSunTransmittance(vec3 point, vec3 sunDir, EarthAtmoMedium m,
                               int steps) {
    float r = length(point);
    float R = m.planetRadius;
    float top = R + m.topAltitude;
    if (r < R - 0.5) return vec3(0.0);
    vec3 s = normalize(sunDir);
    // Solid-planet shadow.
    if (r < R + 0.5) {
        vec3 up = r > 1.0e-3 ? point / r : vec3(0.0, 1.0, 0.0);
        if (dot(up, s) <= 0.0) return vec3(0.0);
    } else {
        float b = dot(point, s);
        float c = r * r - R * R;
        float disc = b * b - c;
        if (disc >= 0.0) {
            float sq = sqrt(max(disc, 0.0));
            float tNear = -b - sq;
            if (tNear > 0.0) return vec3(0.0);
        }
    }
    if (r >= top) return vec3(1.0);
    float bTop = dot(point, s);
    float cTop = r * r - top * top;
    float dTop = bTop * bTop - cTop;
    if (dTop <= 0.0) return vec3(1.0);
    float tExit = -bTop + sqrt(max(dTop, 0.0));
    if (tExit <= 1.0e-4) return vec3(1.0);
    int count = clamp(steps, 1, 32);
    vec3 tau = vec3(0.0);
    // Quadratic spacing concentrates samples near the point (highest density
    // close to the ground) instead of aliasing the exponential profile.
    for (int i = 0; i < count; ++i) {
        float s0 = float(i) / float(count);
        float s1 = float(i + 1) / float(count);
        float t0 = tExit * s0 * s0;
        float t1 = tExit * s1 * s1;
        float tm = 0.5 * (t0 + t1);
        float dt = t1 - t0;
        vec3 p = point + s * tm;
        float alt = max(length(p) - R, 0.0);
        tau += earthAtmoExtinctionAt(alt, m) * dt;
    }
    return exp(-clamp(tau, vec3(0.0), vec3(60.0)));
}

// Coarse transmittance from the camera to a point along the ray (bounded
// fixed steps); used to haze distant clouds into the atmosphere.
vec3 earthAtmoTransmittanceSegment(vec3 oHi, vec3 oLo, vec3 dir,
                                   float tStart, float tEnd,
                                   EarthAtmoMedium m, int steps) {
    if (tEnd <= tStart + 1.0e-3) return vec3(1.0);
    int count = clamp(steps, 1, 8);
    float dt = (tEnd - tStart) / float(count);
    vec3 tau = vec3(0.0);
    for (int i = 0; i < 8; ++i) {
        if (i >= count) break;
        float tm = tStart + (float(i) + 0.5) * dt;
        vec3 raw = oHi + dir * tm;
        float radius = 0.0;
        vec3 p = earthApplyRadialResidual(raw, oLo, radius);
        float alt = max(radius - m.planetRadius, 0.0);
        tau += earthAtmoExtinctionAt(alt, m) * dt;
    }
    return exp(-clamp(tau, vec3(0.0), vec3(60.0)));
}

// Integrates single scattering along [tStart,tEnd] clipped to the atmosphere.
// Returns in-scattered radiance and the view transmittance to tEnd.
vec3 earthAtmoScatter(vec3 oHi, vec3 oLo, vec3 dir, vec3 sunDir,
                      vec3 sunColor, float sunIntensity, EarthAtmoMedium m,
                      float tStart, float tEnd, int viewSteps, int sunSteps,
                      out vec3 transmittanceOut) {
    transmittanceOut = vec3(1.0);
    if (tEnd <= tStart + 1.0e-4) return vec3(0.0);
    int count = clamp(viewSteps, 2, 48);
    int sunCount = clamp(sunSteps, 1, 24);
    float mu = dot(dir, sunDir);
    float phaseR = earthAtmoRayleighPhase(mu);
    float phaseM = earthAtmoMiePhase(mu, m.mieG);
    vec3 radiance = vec3(0.0);
    vec3 Tview = vec3(1.0);
    vec3 tauView = vec3(0.0);
    float refRadius = 0.0;
    vec3 refPoint = vec3(0.0);
    bool haveRef = false;
    // Split the view segment at closest approach to the planet and concentrate
    // samples there (quadratic warp): removes limb rings and resolves the
    // exponential density profile with bounded step counts.
    float tClosest = clamp(-dot(oHi, dir), tStart, tEnd);
    int nA = max(2, count / 2);
    int nB = max(2, count - nA);
    for (int pass = 0; pass < 2; ++pass) {
        int nSide = pass == 0 ? nA : nB;
        float sideStart = pass == 0 ? tStart : tClosest;
        float sideEnd = pass == 0 ? tClosest : tEnd;
        float sideLen = sideEnd - sideStart;
        if (sideLen <= 1.0e-4) continue;
        for (int i = 0; i < 24; ++i) {
            if (i >= nSide) break;
            float s0 = float(i) / float(nSide);
            float s1 = float(i + 1) / float(nSide);
            float m0;
            float m1;
            if (pass == 0) {
                m0 = 1.0 - (1.0 - s0) * (1.0 - s0);
                m1 = 1.0 - (1.0 - s1) * (1.0 - s1);
            } else {
                m0 = s0 * s0;
                m1 = s1 * s1;
            }
            float ta = sideStart + sideLen * m0;
            float tb = sideStart + sideLen * m1;
            float tm = 0.5 * (ta + tb);
            float ds = tb - ta;
            vec3 raw = oHi + dir * tm;
            float radius = 0.0;
            vec3 p = earthApplyRadialResidual(raw, oLo, radius);
            float alt = max(radius - m.planetRadius, 0.0);
            if (!haveRef) {
                refPoint = p;
                refRadius = radius;
                haveRef = true;
            }
            float rhoR = earthAtmoRayleighDensity(alt, m);
            float rhoM = earthAtmoMieDensity(alt, m);
            float rhoO = earthAtmoOzoneDensity(alt, m);
            vec3 sigma = m.betaRayleigh * rhoR +
                         (m.betaMie + m.betaHaze) * rhoM +
                         m.betaOzone * rhoO;
            vec3 Tstep = exp(-clamp(sigma * ds, vec3(0.0), vec3(60.0)));
            vec3 Tmid = Tview * exp(-clamp(sigma * (0.5 * ds), vec3(0.0), vec3(60.0)));
            vec3 Tsun = earthAtmoSunTransmittance(p, sunDir, m, sunCount);
            vec3 scatterCoeff = m.betaRayleigh * (rhoR * phaseR) +
                                (m.betaMie + m.betaHaze) * (rhoM * phaseM);
            radiance += Tmid * scatterCoeff * Tsun * ds;
            Tview *= Tstep;
            tauView += sigma * ds;
        }
    }
    if (m.multiScatter > 0.0 && haveRef) {
        vec3 Tsun = earthAtmoSunTransmittance(refPoint, sunDir, m, sunCount);
        float sunUp = max(dot(normalize(refPoint), sunDir), 0.0);
        float skyOpen = 1.0 - exp(-max(tauView.g, 0.0));
        vec3 ambient = vec3(0.35, 0.48, 0.65) *
            (m.multiScatter * 0.18 * (0.25 + 0.75 * sunUp) * skyOpen);
        radiance += Tsun * ambient;
    }
    transmittanceOut = Tview;
    // Earth display exposure for the single-scattering column (balanced
    // against the scene-lit surface so the surface remains readable beneath
    // the atmosphere while the limb/sky stays clearly visible).
    return max(radiance * max(sunColor, vec3(0.0)) * max(sunIntensity, 0.0) *
               max(m.skyExposure, 0.0) * 2.2, vec3(0.0));
}

#endif // EARTH_ATMOSPHERE_GLSL
