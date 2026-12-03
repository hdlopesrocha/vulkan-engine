// Mathematical validation for the atmospheric model in
// shaders/includes/weather/Atmosphere.glsl.
//
// The functions below are a line-by-line C++ mirror of the GLSL entry points
// (same closed forms, same clamps, same float precision). GLSL has no
// <cmath>, so the shader spells the same expressions with exp/clamp/mix; the
// mirror exists to exercise edge cases that a renderer cannot assert on
// (NaN, underflow, monotonicity, huge distances) without a readback harness.
//
// The shader itself is covered by scripts/test_atmosphere.sh (compile +
// validation-clean headless runs + pixel A/B), so a drift between this mirror
// and the shader shows up as an integration failure there.
//
// Build/run: scripts/test_atmosphere_math.sh  (no external dependencies).

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

namespace atm {

constexpr double PI = 3.14159265358979323846;
constexpr float MAX_OPTICAL_DEPTH = 40.0f;

struct Params {
    float fogDensity = 0.0f;
    float fogDistanceDensity = 0.0f;
    float fogHeightFalloff = 0.0f;
    float fogReferenceAltitude = 0.0f;
    float atmosphereHeight = 8000.0f;
    float scatterR = 5.8e-6f, scatterG = 13.5e-6f, scatterB = 33.1e-6f;
    float mieR = 4.0e-6f, mieG = 4.0e-6f, mieB = 4.0e-6f;
    float mieG_ = 0.76f;
    float fogMaxDistance = 30000.0f;
};

// ── GLSL mirrors ────────────────────────────────────────────────────────────

// (1 - exp(-x)) / x with the Taylor branch used in the shader.
float decayShape(float x) {
    float ax = std::fabs(x);
    if (ax < 1.0e-3f) {
        return 1.0f - 0.5f * x + x * x * (1.0f / 6.0f) - x * x * x * (1.0f / 24.0f);
    }
    return (1.0f - std::exp(-x)) / x;
}

float rayIntegral(float originY, float dirY, float length, float refAlt, float falloff) {
    if (length <= 0.0f) return 0.0f;
    float f = falloff > 0.0f ? falloff : 0.0f;
    if (f < 1.0e-9f) return length;
    float base = std::exp(std::fmax(-60.0f, std::fmin(60.0f, -f * (originY - refAlt))));
    float x = f * dirY * length;
    float value = base * length * decayShape(x);
    if (std::isnan(value) || std::isinf(value)) return 1.0e24f;
    return value > 0.0f ? value : 0.0f;
}

struct RGB {
    float r = 0.0f, g = 0.0f, b = 0.0f;
    RGB operator+(const RGB& o) const { return {r + o.r, g + o.g, b + o.b}; }
    RGB operator*(float s) const { return {r * s, g * s, b * s}; }
};

RGB viewOpticalDepth(const Params& p, float originY, float dirY, float distance) {
    float L = distance > 0.0f ? distance : 0.0f;
    float hFog = rayIntegral(originY, dirY, L, p.fogReferenceAltitude, p.fogHeightFalloff);
    float tauFog = (p.fogDensity > 0.0f ? p.fogDensity : 0.0f) * hFog;
    float capped = std::fmin(L, std::fmax(p.fogMaxDistance, 0.0f));
    float tauDist = (p.fogDistanceDensity > 0.0f ? p.fogDistanceDensity : 0.0f) * capped;
    float hAtm = rayIntegral(originY, dirY, capped, 0.0f, 1.0f / std::fmax(p.atmosphereHeight, 1.0f));
    RGB tau;
    tau.r = std::fmin(MAX_OPTICAL_DEPTH, tauFog + tauDist + p.scatterR * hAtm);
    tau.g = std::fmin(MAX_OPTICAL_DEPTH, tauFog + tauDist + p.scatterG * hAtm);
    tau.b = std::fmin(MAX_OPTICAL_DEPTH, tauFog + tauDist + p.scatterB * hAtm);
    return tau;
}

RGB transmittance(const Params& p, float originY, float dirY, float distance) {
    RGB t = viewOpticalDepth(p, originY, dirY, distance);
    return {std::exp(-t.r), std::exp(-t.g), std::exp(-t.b)};
}

float rayleighPhase(float mu) { return (3.0f / (16.0f * static_cast<float>(PI))) * (1.0f + mu * mu); }

float miePhase(float mu, float g) {
    float gg = std::fmax(-0.95f, std::fmin(0.95f, g));
    float g2 = gg * gg;
    float denom = std::pow(std::fmax(1.0f + g2 - 2.0f * gg * mu, 1.0e-4f), 1.5f);
    // 1/(4*pi): the physical normalisation the shader uses.
    return (1.0f - g2) / std::fmax(denom, 1.0e-4f) * 0.07957747154594767f;
}

float densityAt(const Params& p, float y) {
    float e = -p.fogHeightFalloff * (y - p.fogReferenceAltitude);
    e = std::fmax(-60.0f, std::fmin(60.0f, e));
    float d = (p.fogDensity > 0.0f ? p.fogDensity : 0.0f) * std::exp(e);
    if (std::isnan(d) || std::isinf(d)) return 0.0f;
    return d;
}

// Cloud sun-transmittance model: exp(-k) with the shader's k = shadow * 1.6.
float cloudTransmittanceFromShadow(float shadow) {
    return std::exp(-std::fmax(shadow, 0.0f) * 1.6f);
}

// Sun-projected cloud shadow offset (metres) for a cloud at altitude h above
// a receiver, along sun direction `sunDirTo` (unit, toward the sun).
void cloudShadowOffset(float sunX, float sunY, float sunZ, float h,
                       float& outX, float& outZ) {
    if (sunY < 1.0e-4f || h <= 0.0f) {
        outX = outZ = 0.0f;
        return;
    }
    float invY = 1.0f / std::fmax(sunY, 1.0e-4f);
    outX = sunX * h * invY;
    outZ = sunZ * h * invY;
}

// ── Test harness ────────────────────────────────────────────────────────────

int failures = 0;
int checks = 0;

void check(bool cond, const char* what) {
    ++checks;
    if (!cond) {
        ++failures;
        std::printf("  FAIL: %s\n", what);
    }
}

void checkNear(float got, float want, float tol, const char* what) {
    ++checks;
    if (!(std::fabs(got - want) <= tol)) {
        ++failures;
        std::printf("  FAIL: %s (got %.9g want %.9g tol %.3g)\n", what, got, want, tol);
    }
}

bool finite01(float v) { return std::isfinite(v) && v >= 0.0f && v <= 1.0f; }

void section(const char* name) { std::printf("\n[%s]\n", name); }

// Deterministic LCG so the fuzz sweep is reproducible.
struct Lcg {
    unsigned long long s = 0x9E3779B97F4A7C15ull;
    float next() {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<float>((s >> 40) & 0xFFFFFF) / 16777215.0f;
    }
};

} // namespace atm

using namespace atm;

int main() {
    std::printf("Atmospheric model mathematical validation\n");
    std::printf("=========================================\n");

    // ── 1. Decay shape / ray integral ───────────────────────────────────────
    section("height-integral closed form");
    checkNear(decayShape(0.0f), 1.0f, 1e-6f, "shape(0) == 1");
    // Continuity across the Taylor branch boundary.
    checkNear(decayShape(1.0e-3f), decayShape(1.0001e-3f), 2e-4f, "shape continuous at branch");
    checkNear(decayShape(-1.0e-3f), decayShape(-1.0001e-3f), 2e-4f, "shape continuous at branch (neg)");
    // analytic: integral of exp(-a t) over [0,L] == (1-exp(-aL))/a
    {
        Params p; p.fogHeightFalloff = 0.01f; p.fogDensity = 1.0f;
        float got = rayIntegral(0.0f, 1.0f, 123.0f, 0.0f, p.fogHeightFalloff);
        float want = (1.0f - std::exp(-0.01f * 123.0f)) / 0.01f;
        checkNear(got, want, 1e-2f, "ray integral matches analytic (rising ray)");
        got = rayIntegral(0.0f, -1.0f, 123.0f, 0.0f, p.fogHeightFalloff);
        want = (1.0f - std::exp(0.01f * 123.0f)) / -0.01f;
        checkNear(got, want, 1e-2f, "ray integral matches analytic (falling ray)");
    }
    // Homogeneous limit.
    checkNear(rayIntegral(500.0f, 0.0f, 1000.0f, 0.0f, 0.0f), 1000.0f, 1e-3f,
              "zero falloff == homogeneous length");
    // Vertical up converges (finite) for a very long ray.
    {
        float v = rayIntegral(0.0f, 1.0f, 1.0e7f, 0.0f, 1.0f / 600.0f);
        check(std::isfinite(v), "10000 km upward ray integral is finite");
        checkNear(v, 600.0f, 1.0f, "upward ray converges to the scale height");
    }

    // ── 2. Density profile ─────────────────────────────────────────────────
    section("density profile");
    {
        Params p; p.fogDensity = 0.001f; p.fogHeightFalloff = 1.0f / 500.0f;
        checkNear(densityAt(p, 0.0f), 0.001f, 1e-9f, "density at reference altitude == authored");
        checkNear(densityAt(p, 500.0f), 0.001f * std::exp(-1.0f), 1e-9f, "density at one e-fold == /e");
        check(densityAt(p, 1000.0f) < densityAt(p, 500.0f), "density decreases with altitude");
        // Altitude, not camera position: 200 m ABOVE the reference is thinner,
        // 200 m BELOW it is denser.
        check(densityAt(p, 200.0f) < densityAt(p, 0.0f), "density above reference is thinner");
        check(densityAt(p, -200.0f) > densityAt(p, 0.0f), "density below reference is denser");
        // Monotonic in altitude across the whole range.
        float prev = std::numeric_limits<float>::infinity();
        bool mono = true;
        for (int y = -2000; y <= 12000; y += 100) {
            float d = densityAt(p, static_cast<float>(y));
            if (!(d <= prev)) mono = false;
            prev = d;
        }
        check(mono, "density strictly non-increasing with altitude");
    }

    // ── 3. Transmittance range + monotonicity ──────────────────────────────
    section("transmittance");
    {
        Params p; p.fogDensity = 2.0e-4f; p.fogDistanceDensity = 1.0e-6f;
        p.fogHeightFalloff = 1.0f / 400.0f; p.fogMaxDistance = 30000.0f;

        RGB t0 = transmittance(p, 10.0f, 0.0f, 0.0f);
        checkNear(t0.r, 1.0f, 1e-6f, "zero distance == full transmittance");

        float prevLum = 2.0f;
        bool mono = true;
        for (float L = 1.0f; L <= 30000.0f; L *= 1.7f) {
            RGB t = transmittance(p, 10.0f, 0.0f, L);
            check(finite01(t.r) && finite01(t.g) && finite01(t.b), "transmittance in [0,1]");
            float lum = 0.2126f * t.r + 0.7152f * t.g + 0.0722f * t.b;
            if (!(lum <= prevLum + 1e-6f)) mono = false;
            prevLum = lum;
        }
        check(mono, "transmittance decreases with travelled distance");

        Params dense = p; dense.fogDensity *= 10.0f;
        RGB a = transmittance(p, 10.0f, 0.0f, 2000.0f);
        RGB b = transmittance(dense, 10.0f, 0.0f, 2000.0f);
        check(b.r < a.r && b.g < a.g && b.b < a.b, "more density == less transmittance");
    }

    // ── 4. Edge cases ──────────────────────────────────────────────────────
    section("edge cases");
    {
        // Zero fog: pure atmosphere remains (Rayleigh), so compare against a
        // no-atmosphere baseline for the fog part only.
        Params p; p.fogDensity = 0.0f; p.fogDistanceDensity = 0.0f;
        p.scatterR = p.scatterG = p.scatterB = 0.0f;
        p.mieR = p.mieG = p.mieB = 0.0f;
        RGB t = transmittance(p, 0.0f, 0.0f, 10000.0f);
        checkNear(t.r, 1.0f, 1e-7f, "zero density -> T == 1");
        checkNear(t.g, 1.0f, 1e-7f, "zero density -> T == 1 (g)");
        checkNear(t.b, 1.0f, 1e-7f, "zero density -> T == 1 (b)");

        // Absurd density: must saturate, never NaN.
        Params huge = p; huge.fogDensity = 1.0e6f;
        RGB th = transmittance(huge, 0.0f, -0.2f, 1.0e6f);
        check(finite01(th.r) && finite01(th.g) && finite01(th.b), "absurd density stays finite");
        check(th.r < 1e-4f, "absurd density is opaque");

        // Camera far below / above the reference altitude.
        Params q; q.fogDensity = 1.0e-4f; q.fogHeightFalloff = 1.0f / 300.0f;
        q.scatterR = q.scatterG = q.scatterB = 0.0f;
        q.mieR = q.mieG = q.mieB = 0.0f;
        RGB below = transmittance(q, -5000.0f, 0.0f, 100.0f);
        RGB atRef = transmittance(q, 0.0f, 0.0f, 100.0f);
        RGB above = transmittance(q, 5000.0f, 0.0f, 100.0f);
        check(below.r < atRef.r, "camera below the reference altitude is hazier");
        check(atRef.r < above.r, "camera above the reference altitude is clearer");
        check(finite01(below.r) && finite01(above.r), "extreme camera altitudes stay finite");

        // Nearly horizontal vs vertical rays through a ground layer.
        RGB horiz = transmittance(q, 10.0f, 1.0e-6f, 5000.0f);
        RGB vert = transmittance(q, 10.0f, 1.0f, 5000.0f);
        check(horiz.r < vert.r, "horizontal ray is hazier than a vertical one");

        // Vertical down from above the layer: the ground fog is opaque in the
        // limit, but must still be a valid transmittance in [0,1].
        RGB down = transmittance(q, 10.0f, -1.0f, 100000.0f);
        check(finite01(down.r) && finite01(down.g) && finite01(down.b), "100 km downward ray finite");

        // Ray length 0 and negative.
        check(finite01(transmittance(q, 0.0f, 0.0f, -5.0f).r), "negative distance clamps to 0");
    }

    // ── 5. Phase functions ─────────────────────────────────────────────────
    section("phase functions");
    {
        // Rayleigh integrates to 1 over the sphere: 2*pi*int_{-1}^{1} p(mu) dmu.
        double sum = 0.0;
        const int N = 20000;
        for (int i = 0; i < N; ++i) {
            double mu = -1.0 + 2.0 * (i + 0.5) / N;
            sum += rayleighPhase(static_cast<float>(mu)) * (2.0 / N);
        }
        double norm = sum * 2.0 * PI;
        checkNear(static_cast<float>(norm), 1.0f, 5e-3f, "Rayleigh phase normalises to 1");

        // HG normalises to 1 for several g.
        for (float g : {0.0f, 0.3f, 0.76f, -0.5f}) {
            double s = 0.0;
            for (int i = 0; i < N; ++i) {
                double mu = -1.0 + 2.0 * (i + 0.5) / N;
                s += miePhase(static_cast<float>(mu), g) * (2.0 / N);
            }
            checkNear(static_cast<float>(s * 2.0 * PI), 1.0f, 5e-3f, "HG phase normalises to 1");
        }
        // Forward scattering: g > 0 must increase with mu.
        bool mono = true;
        float prev = -1.0f;
        for (int i = 0; i <= 200; ++i) {
            float mu = -1.0f + 2.0f * i / 200.0f;
            float v = miePhase(mu, 0.76f);
            check(std::isfinite(v) && v >= 0.0f, "HG phase finite and non-negative");
            if (!(v >= prev - 1e-6f)) mono = false;
            prev = v;
        }
        check(mono, "HG phase is monotone increasing for g > 0");
        // All angles finite, including the extreme g clamps.
        for (float mu : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
            check(std::isfinite(miePhase(mu, 0.95f)), "HG finite at g=0.95");
            check(std::isfinite(miePhase(mu, -0.95f)), "HG finite at g=-0.95");
        }
    }

    // ── 6. Cloud shadow transmittance ──────────────────────────────────────
    section("cloud shadow transmittance");
    {
        checkNear(cloudTransmittanceFromShadow(0.0f), 1.0f, 1e-7f,
                  "no cloud coverage == full transmission");
        bool mono = true;
        float prev = 2.0f;
        for (float s = 0.0f; s <= 1.0f; s += 0.05f) {
            float t = cloudTransmittanceFromShadow(s);
            check(finite01(t), "cloud transmittance in [0,1]");
            if (!(t <= prev + 1e-7f)) mono = false;
            prev = t;
        }
        check(mono, "increasing cloud opacity reduces sun transmission");
        check(cloudTransmittanceFromShadow(10.0f) >= 0.0f, "extreme shadow stays >= 0");
        check(std::isfinite(cloudTransmittanceFromShadow(-1.0f)), "negative shadow clamped finite");

        // Sun-direction projection: a low sun casts a longer horizontal offset.
        float x1, z1, x2, z2;
        cloudShadowOffset(0.5f, 0.5f, 0.0f, 1000.0f, x1, z1);
        cloudShadowOffset(0.5f, 0.2f, 0.0f, 1000.0f, x2, z2);
        checkNear(x1, 1000.0f, 1e-2f, "45 deg sun offset == cloud altitude");
        check(x2 > x1, "lower sun projects the shadow further");
        checkNear(z1, 0.0f, 1e-6f, "no offset perpendicular to the sun azimuth");
        // Symmetry: opposite azimuth mirrors the offset.
        float x3, z3;
        cloudShadowOffset(-0.5f, 0.5f, 0.0f, 1000.0f, x3, z3);
        checkNear(x3, -x1, 1e-2f, "opposite sun azimuth mirrors the projection");
        // Below the horizon there is no projection (avoids divide blow-up).
        cloudShadowOffset(0.9f, -0.1f, 0.0f, 1000.0f, x3, z3);
        checkNear(x3, 0.0f, 1e-6f, "sun below the horizon does not project");
    }

    // ── 7. Fuzz: anything the renderer can hand the shader ──────────────────
    section("randomised stability sweep");
    {
        Lcg rng;
        bool allFinite = true;
        bool allInRange = true;
        int bad = 0;
        for (int i = 0; i < 20000; ++i) {
            Params p;
            p.fogDensity = rng.next() * 0.05f;
            p.fogDistanceDensity = rng.next() * 0.01f;
            p.fogHeightFalloff = rng.next() * 0.02f;
            p.fogReferenceAltitude = rng.next() * 4000.0f - 1000.0f;
            p.atmosphereHeight = 500.0f + rng.next() * 20000.0f;
            p.scatterR = rng.next() * 1e-4f;
            p.scatterG = rng.next() * 1e-4f;
            p.scatterB = rng.next() * 1e-4f;
            p.mieR = rng.next() * 1e-4f;
            p.mieG = rng.next() * 1e-4f;
            p.mieB = rng.next() * 1e-4f;
            p.fogMaxDistance = 1.0f + rng.next() * 200000.0f;
            float originY = rng.next() * 20000.0f - 5000.0f;
            float dirY = rng.next() * 2.0f - 1.0f;
            float L = rng.next() * 200000.0f;
            RGB t = transmittance(p, originY, dirY, L);
            if (!std::isfinite(t.r) || !std::isfinite(t.g) || !std::isfinite(t.b)) {
                allFinite = false;
                ++bad;
            }
            if (!finite01(t.r) || !finite01(t.g) || !finite01(t.b)) {
                allInRange = false;
                ++bad;
            }
        }
        check(allFinite, "20000 random configurations produce finite transmittance");
        check(allInRange, "20000 random configurations stay in [0,1]");
        check(bad == 0, "no out-of-range samples");
    }

    // ── Summary ────────────────────────────────────────────────────────────
    std::printf("\n-----------------------------------------\n");
    std::printf("%d checks, %d failures\n", checks, failures);
    if (failures == 0) {
        std::printf("PASS: atmospheric mathematics validated.\n");
        return 0;
    }
    std::printf("FAIL: %d checks failed.\n", failures);
    return 1;
}
