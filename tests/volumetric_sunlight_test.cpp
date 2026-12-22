// CPU contract test for the volumetric sunlight settings/presets and the
// physically motivated phase/transmittance model. Mirrors the shader
// functions (Rayleigh, Henyey-Greenstein, dual-lobe Mie, Beer-Lambert,
// exponential height integration) so numerical properties are asserted
// without a GPU.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

#include "src/world/weather/VolumetricSunlightSettings.hpp"

namespace {
int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

constexpr double kPi = 3.14159265358979323846;

double rayleighPhase(double mu) {
    return (3.0 / (16.0 * kPi)) * (1.0 + mu * mu);
}

double hgPhase(double mu, double g) {
    g = std::clamp(g, -0.95, 0.95);
    const double g2 = g * g;
    const double denom = std::pow(std::max(1.0 + g2 - 2.0 * g * mu, 1.0e-4), 1.5);
    return (1.0 - g2) / std::max(denom, 1.0e-4) / (4.0 * kPi);
}

double dualLobe(double mu, double g, double fwd, double back) {
    const double wf = std::max(fwd, 0.0);
    const double wb = std::max(back, 0.0);
    return (wf * hgPhase(mu, g) + wb * hgPhase(-mu, g)) /
           std::max(wf + wb, 1.0e-6);
}

double integrateSphere(double (*fn)(double)) {
    // Gauss-Legendre-ish midpoints in cos(theta) and phi (N=256 x N=128).
    const int nMu = 512;
    const int nPhi = 128;
    double sum = 0.0;
    const double dmu = 2.0 / nMu;
    const double dphi = 2.0 * kPi / nPhi;
    for (int i = 0; i < nMu; ++i) {
        const double mu = -1.0 + (i + 0.5) * dmu;
        const double v = fn(mu);
        sum += v * dmu * dphi * nPhi;
    }
    return sum;
}

double g_hgG = 0.0;
double g_fwd = 1.0;
double g_back = 0.0;
double fnRayleigh(double mu) { return rayleighPhase(mu); }
double fnHG(double mu) { return hgPhase(mu, g_hgG); }
double fnDual(double mu) { return dualLobe(mu, g_hgG, g_fwd, g_back); }

double atmosphereDecayShape(double x) {
    const double ax = std::fabs(x);
    if (ax < 1.0e-3) return 1.0 - 0.5 * x + x * x / 6.0 - x * x * x / 24.0;
    return (1.0 - std::exp(-x)) / x;
}

double heightIntegral(double originY, double dirY, double length,
                      double refAlt, double falloff) {
    if (length <= 0.0) return 0.0;
    const double f = std::max(falloff, 0.0);
    if (f < 1.0e-9) return length;
    const double base = std::exp(std::clamp(-f * (originY - refAlt), -60.0, 60.0));
    return base * length * atmosphereDecayShape(f * dirY * length);
}
} // namespace

int main() {
    // ── Settings defaults, sanitisation and presets ───────────────────────
    {
        VolumetricSunlightSettings defaults;
        check(!defaults.enabled, "default volumetric sunlight is disabled");
        check(defaults.crepuscular, "default crepuscular enabled");
        check(defaults.samples >= 8 && defaults.samples <= 128,
              "default sample count in range");
        check(defaults.resolutionScale >= 0.25f &&
                  defaults.resolutionScale <= 1.0f,
              "default resolution scale in range");
    }
    {
        VolumetricSunlightSettings s;
        s.intensity = std::numeric_limits<float>::quiet_NaN();
        s.density = 999.0f;
        s.resolutionScale = 5.0f;
        s.samples = 9999;
        s.shadowSteps = -4;
        s.color = glm::vec3(-1.0f, 2.0f, std::nanf(""));
        s.debugView = static_cast<VolumetricDebugView>(99);
        sanitizeVolumetricSunlightSettings(s);
        check(std::isfinite(s.intensity) && s.intensity >= 0.0f &&
                  s.intensity <= 5.0f,
              "sanitize repairs non-finite intensity");
        check(s.density <= 0.2f && s.resolutionScale == 1.0f,
              "sanitize clamps density and resolution");
        check(s.samples == 128 && s.shadowSteps == 1,
              "sanitize clamps integer budgets");
        check(s.color.r == 0.0f && s.color.b == 1.0f,
              "sanitize clamps colour channels");
        check(s.debugView == VolumetricDebugView::Off,
              "sanitize rejects invalid debug view");
    }
    {
        VolumetricSunlightSettings s;
        for (int i = 0; i < kVolumetricSunlightPresetCount; ++i) {
            const auto preset = static_cast<VolumetricSunlightPreset>(i);
            applyVolumetricSunlightPreset(s, preset);
            check(volumetricSunlightPresetName(preset) != nullptr,
                  "preset has a stable name");
            check(std::isfinite(s.intensity) && std::isfinite(s.density) &&
                      s.samples >= 8 && s.samples <= 128 &&
                      s.resolutionScale >= 0.25f &&
                      s.resolutionScale <= 1.0f,
                  "preset produces finite in-range settings: " +
                      std::string(volumetricSunlightPresetName(preset)));
            if (preset == VolumetricSunlightPreset::Disabled) {
                check(!s.enabled, "Disabled preset clears master gate");
            } else {
                check(s.enabled, "active preset enables volumetric sunlight");
            }
            if (preset != VolumetricSunlightPreset::Count) {
                const uint64_t a = volumetricSunlightSettingsSignature(s);
                applyVolumetricSunlightPreset(s, preset);
                const uint64_t b = volumetricSunlightSettingsSignature(s);
                check(a == b, "preset application is deterministic");
            }
        }
        applyVolumetricSunlightPreset(s,
                                      VolumetricSunlightPreset::ForestSunbeams);
        const uint64_t original = volumetricSunlightSettingsSignature(s);
        s.shaftContrast += 0.01f;
        check(volumetricSunlightSettingsSignature(s) != original,
              "settings signature changes with field edits");
    }

    // ── Phase functions: normalised over the sphere ───────────────────────
    {
        const double rIntegral = integrateSphere(fnRayleigh);
        check(std::fabs(rIntegral - 1.0) < 0.02,
              "Rayleigh phase integrates to ~1 over sphere");
        g_hgG = 0.0;
        const double iso = integrateSphere(fnHG);
        check(std::fabs(iso - 1.0) < 0.02,
              "HG g=0 integrates to ~1 (isotropic 1/4pi)");
        g_hgG = 0.76;
        const double hg = integrateSphere(fnHG);
        check(std::fabs(hg - 1.0) < 0.02,
              "HG g=0.76 integrates to ~1 over sphere");
        check(hgPhase(1.0, 0.76) > hgPhase(0.0, 0.76) &&
                  hgPhase(0.0, 0.76) > hgPhase(-1.0, 0.76),
              "forward HG peak is largest toward the sun");
        g_hgG = 0.8;
        g_fwd = 1.0;
        g_back = 0.15;
        const double dual = integrateSphere(fnDual);
        check(std::fabs(dual - 1.0) < 0.02,
              "dual-lobe Mie phase integrates to ~1 over sphere");
        g_fwd = 0.0;
        g_back = 0.0;
        const double degenerate = dualLobe(0.3, 0.8, 0.0, 0.0);
        check(std::isfinite(degenerate), "zero-weight dual lobe stays finite");
    }

    // ── Beer-Lambert and exponential height integration ───────────────────
    {
        // Homogeneous transmittance: T(L) = exp(-sigma L), monotone in L and
        // sigma, T(0)=1, multiplicative composition.
        const double sigma = 0.02;
        const double t0 = std::exp(-sigma * 0.0);
        const double t1 = std::exp(-sigma * 10.0);
        const double t2 = std::exp(-sigma * 20.0);
        check(std::fabs(t0 - 1.0) < 1e-12, "Beer-Lambert T(0)=1");
        check(t2 < t1 && t1 < t0 && t2 > 0.0,
              "Beer-Lambert transmittance monotone decreasing");
        check(std::fabs(t2 - t1 * t1) < 1e-12,
              "Beer-Lambert multiplicative over segments");

        // Height integral matches numerical integration of rho(y).
        const double originY = 12.0, dirY = -0.4, length = 60.0,
                     refAlt = 0.0, falloff = 1.0 / 35.0;
        const double analytic = heightIntegral(originY, dirY, length,
                                               refAlt, falloff);
        double numeric = 0.0;
        const int n = 2000;
        for (int i = 0; i < n; ++i) {
            const double t = (i + 0.5) * length / n;
            const double y = originY + dirY * t;
            numeric += std::exp(-falloff * (y - refAlt)) * (length / n);
        }
        check(std::fabs(analytic - numeric) / std::max(numeric, 1e-9) < 1e-4,
              "closed-form height integral matches quadrature");
        const double horizontal = heightIntegral(originY, 0.0, length,
                                                 refAlt, falloff);
        check(std::fabs(horizontal -
                        std::exp(-falloff * (originY - refAlt)) * length) < 1e-9,
              "horizontal height integral equals density * length");
        const double homogeneous = heightIntegral(originY, dirY, length,
                                                  refAlt, 0.0);
        check(std::fabs(homogeneous - length) < 1e-12,
              "zero falloff reduces to homogeneous length");
    }

    // ── Exponential height extinction profile ─────────────────────────────
    {
        const float density = 0.002f;
        const float scaleH = 100.0f;
        const float refAlt = 5.0f;
        auto extinction = [&](float y) {
            return density * std::exp(std::clamp(
                -(y - refAlt) / scaleH, -60.0f, 60.0f));
        };
        check(extinction(refAlt) == density,
              "density applies at reference altitude");
        check(extinction(refAlt + scaleH) < extinction(refAlt) &&
                  extinction(refAlt - 10.0f) > extinction(refAlt),
              "height density decays above and grows below reference");
        const float opticalDepth = extinction(refAlt) * 100.0f;
        check(std::isfinite(std::exp(-opticalDepth)) &&
                  std::exp(-opticalDepth) > 0.0f,
              "optical-depth exponential finite");
    }

    // ── Temporal history confidence / disocclusion rule ───────────────────
    {
        auto historyAccepted = [](float prevDepth, float prevCamDist,
                                  float tolerance) {
            return std::fabs(prevDepth - prevCamDist) <=
                   tolerance * std::max(prevCamDist, 1.0f);
        };
        check(historyAccepted(10.0f, 10.02f, 0.05f),
              "history accepted within depth tolerance");
        check(!historyAccepted(10.0f, 14.0f, 0.05f),
              "history rejected at disocclusion depth jump");
        const float dx = 0.5f;
        check(std::exp(-dx * 30.0f) < 1.0f,
              "sun-motion decay reduces history weight");
    }

    if (g_failures == 0) {
        std::printf("PASS: volumetric sunlight CPU contract test (%d checks)\n",
                    g_checks);
        return 0;
    }
    std::printf("FAIL: %d of %d checks failed\n", g_failures, g_checks);
    return 1;
}
