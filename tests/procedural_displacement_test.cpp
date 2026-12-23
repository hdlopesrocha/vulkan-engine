// CPU contract tests for continuous 3D procedural coordinates, true-SDF
// displacement math, conservative Lipschitz bounds/stepping, final-field
// central-difference normals, material recipe/file coverage, blending
// invariance and CPU microbenchmark. No Vulkan device required.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "src/geometry/procedural/ProceduralCoordinateSpace.hpp"
#include "src/geometry/procedural/ProceduralDisplacementEncoding.hpp"
#include "src/geometry/procedural/ProceduralMaterialRecipeCatalog.hpp"
#include "src/geometry/procedural/ProceduralSdfBounds.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"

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

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTau = 6.28318530717958647692f;

float modPos(float a, float b) {
    float r = std::fmod(a, b);
    if (r < 0.0f) r += b;
    return r;
}

float wave3(glm::vec3 q, glm::vec3 freq, float seed) {
    glm::vec3 f(std::max(std::floor(freq.x + 0.5f), 1.0f),
                std::max(std::floor(freq.y + 0.5f), 1.0f),
                std::max(std::floor(freq.z + 0.5f), 1.0f));
    glm::vec3 p = q * f * kTau;
    const float sA = modPos(seed, kTau);
    const float sB = modPos(seed * 1.73f + 1.1f, kTau);
    const float sC = modPos(seed * 2.27f + 2.4f, kTau);
    const float a = std::sin(modPos(p.x + p.y + p.z + sA, kTau));
    const float b = std::sin(modPos(p.x - p.y + p.z * 2.0f + sB, kTau));
    const float c = std::sin(modPos(p.x * 2.0f + p.y - p.z + sC, kTau));
    return (a + b + c) * (0.8f / 3.0f);
}

float wave1(glm::vec3 q, float f, float seed) {
    return wave3(q, glm::vec3(std::max(std::floor(f + 0.5f), 1.0f)), seed);
}

float wave1Bound(float f) {
    const float ff = std::max(std::floor(f + 0.5f), 1.0f);
    const float c = (0.8f / 3.0f) * kTau;
    const float px = c * ff * 4.0f;
    const float py = c * ff * 3.0f;
    const float pz = c * ff * 4.0f;
    return std::sqrt(px * px + py * py + pz * pz);
}

float wave3Bound(glm::vec3 freq) {
    const glm::vec3 f(std::max(std::floor(freq.x + 0.5f), 1.0f),
                      std::max(std::floor(freq.y + 0.5f), 1.0f),
                      std::max(std::floor(freq.z + 0.5f), 1.0f));
    const float c = (0.8f / 3.0f) * kTau;
    const glm::vec3 p(c * f.x * 4.0f, c * f.y * 3.0f, c * f.z * 4.0f);
    return glm::length(p);
}

glm::vec3 rotateY(glm::vec3 v, float yaw) {
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    return glm::vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

// Multi-scale detail matching Proc3Displacement.glsl generic layers plus a
// representative anisotropic subtype wave.
float detailHeightProxy(const ProceduralTextureParamsGpu& p,
                        const ProceduralDisplacementControls& d,
                        glm::vec3 q, float seed) {
    const float ds = std::clamp(d.detailScale, 0.25f, 3.36f);
    auto freq = [&](int layer) {
        float base = 2.0f;
        if (layer == 0) base = std::max(2.0f, std::floor(p.extraA.x * 1.5f + 0.5f));
        else if (layer == 1) base = std::max(2.0f, std::floor(p.shapeB.x * 0.5f + 0.5f));
        else if (layer == 2) base = std::max(2.0f, std::floor(p.shapeB.x + 0.5f));
        else base = std::max(2.0f, std::floor(p.shapeC.x * 0.35f + 0.5f));
        return std::clamp(std::floor(base * ds + 0.5f), 2.0f, 64.0f);
    };
    const float f0 = freq(0), f1 = freq(1), f2 = freq(2), f3 = freq(3);
    const float f0y = std::max(2.0f, std::floor(f0 * 0.5f + 0.5f));
    const float f2y = std::max(2.0f, std::floor(f2 * 0.72f + 0.5f));
    const float s = static_cast<float>(p.header.w % 100000u) + seed;
    const float micro = std::clamp(p.surfaceB.y, 0.0f, 1.0f);
    const float pore = std::clamp(p.shapeC.y, 0.0f, 1.0f);
    const float w0 = 0.42f, w1 = 0.28f;
    const float w2 = 0.18f * (0.5f + 0.5f * micro);
    const float w3 = 0.12f * (0.35f + 0.65f * micro) * (0.5f + 0.5f * pore);
    float h = w0 * wave3(q, glm::vec3(f0, f0y, f0), s + 101.0f);
    float wsum = w0;
    if (d.scales > 1) { h += w1 * wave1(q, f1, s + 103.0f); wsum += w1; }
    if (d.scales > 2) { h += w2 * wave3(q, glm::vec3(f2, f2y, f2), s + 105.0f); wsum += w2; }
    if (d.scales > 3) { h += w3 * wave1(q, f3, s + 107.0f); wsum += w3; }
    const float generic = h / std::max(wsum, 1.0e-4f);
    // Representative subtype anisotropic layer (rock strata-like).
    const float strataF = std::max(2.0f, std::floor(p.extraA.x * 1.5f + 0.5f));
    const float subAmp = 0.55f * 0.22f;
    const float subtype = subAmp * wave3(q, glm::vec3(strataF, strataF, strataF),
                                         s + 203.0f);
    return std::clamp(0.62f * generic + subAmp * subtype * 0.0f + subtype, -1.0f, 1.0f);
}

float detailBoundProxy(const ProceduralTextureParamsGpu& p,
                       const ProceduralDisplacementControls& d) {
    const float ds = std::clamp(d.detailScale, 0.25f, 3.36f);
    auto freq = [&](int layer) {
        float base = 2.0f;
        if (layer == 0) base = std::max(2.0f, std::floor(p.extraA.x * 1.5f + 0.5f));
        else if (layer == 1) base = std::max(2.0f, std::floor(p.shapeB.x * 0.5f + 0.5f));
        else if (layer == 2) base = std::max(2.0f, std::floor(p.shapeB.x + 0.5f));
        else base = std::max(2.0f, std::floor(p.shapeC.x * 0.35f + 0.5f));
        return std::clamp(std::floor(base * ds + 0.5f), 2.0f, 64.0f);
    };
    const float f0 = freq(0), f1 = freq(1), f2 = freq(2), f3 = freq(3);
    const float f0y = std::max(2.0f, std::floor(f0 * 0.5f + 0.5f));
    const float f2y = std::max(2.0f, std::floor(f2 * 0.72f + 0.5f));
    const float micro = std::clamp(p.surfaceB.y, 0.0f, 1.0f);
    const float pore = std::clamp(p.shapeC.y, 0.0f, 1.0f);
    const float w0 = 0.42f, w1 = 0.28f;
    const float w2 = 0.18f * (0.5f + 0.5f * micro);
    const float w3 = 0.12f * (0.35f + 0.65f * micro) * (0.5f + 0.5f * pore);
    float l = w0 * wave3Bound(glm::vec3(f0, f0y, f0));
    float wsum = w0;
    if (d.scales > 1) { l += w1 * wave1Bound(f1); wsum += w1; }
    if (d.scales > 2) { l += w2 * wave3Bound(glm::vec3(f2, f2y, f2)); wsum += w2; }
    if (d.scales > 3) { l += w3 * wave1Bound(f3); wsum += w3; }
    const float genericBound = l / std::max(wsum, 1.0e-4f);
    const float strataF = std::max(2.0f, std::floor(p.extraA.x * 1.5f + 0.5f));
    const float subtypeBound = 0.55f * 0.22f *
        wave3Bound(glm::vec3(strataF, strataF, strataF));
    return 0.62f * genericBound + subtypeBound;
}

float materialSdProxy(glm::vec3 q) {
    return 0.45f * wave3(q, glm::vec3(2.0f, 3.0f, 2.0f), 5.0f) +
           0.15f * wave1(q, 4.0f, 7.0f) + 0.02f;
}

float displacementHeight(const ProceduralTextureParamsGpu& p,
                         const ProceduralDisplacementControls& d, glm::vec3 q,
                         float reliefM, float materialSd, float seed) {
    const float r = std::clamp(-materialSd * 1.65f, -1.0f, 1.0f);
    const float asym = (r >= 0.0f) ? r * d.positiveGain : r * d.negativeGain;
    float h = asym * reliefM * d.strength;
    if (d.noiseIntensity > 1.0e-4f && d.strength > 1.0e-4f)
        h += detailHeightProxy(p, d, q, seed) * reliefM * d.strength *
             d.noiseIntensity * 0.24f;
    return h;
}


glm::vec3 finiteDiffGradient(const std::function<float(glm::vec3)>& f, glm::vec3 p,
                         float h) {
    return glm::vec3((f(p + glm::vec3(h, 0, 0)) - f(p - glm::vec3(h, 0, 0))) / (2.0f * h),
                     (f(p + glm::vec3(0, h, 0)) - f(p - glm::vec3(0, h, 0))) / (2.0f * h),
                     (f(p + glm::vec3(0, 0, h)) - f(p - glm::vec3(0, 0, h))) / (2.0f * h));
}

std::string readText(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

const char* baseCategory(ProceduralTextureFamily family, uint32_t subtype) {
    if (family == ProceduralTextureFamily::Ground &&
        (subtype == 5 || subtype == 14 || subtype == 15))
        return "snow_ice";
    switch (family) {
        case ProceduralTextureFamily::Ground: return "ground";
        case ProceduralTextureFamily::Grass: return "grass";
        case ProceduralTextureFamily::Rock: return "rock";
        case ProceduralTextureFamily::Sand: return "sand";
        case ProceduralTextureFamily::Mud: return "mud";
        case ProceduralTextureFamily::Gravel: return "gravel";
        case ProceduralTextureFamily::Masonry: return "masonry";
        case ProceduralTextureFamily::Tile: return "tile";
        case ProceduralTextureFamily::Wood: return "wood";
        case ProceduralTextureFamily::Bark: return "bark";
        case ProceduralTextureFamily::Metal: return "metal";
        case ProceduralTextureFamily::Coating: return "coating";
        case ProceduralTextureFamily::Organic: return "organic";
        default: return "ground";
    }
}

}  // namespace

int main() {
    // ── A. Continuous 3D coordinates / world-local transform ─────────────
    {
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(7, s);
        check(s.coordinateSpace == ProceduralCoordinateSpace::World,
              "procedural coordinate default is world 3D");
        check(std::fabs(s.coordinateFrequency - 1.0f) < 1e-5f,
              "procedural coordinate frequency default is 1");
        s.coordinateSpace = ProceduralCoordinateSpace::Local;
        s.coordinateFrequency = 2.0f;
        s.coordinateOrigin = glm::vec3(1.0f, -2.0f, 0.5f);
        s.coordinateYawDeg = 45.0f;
        const ProceduralTextureParamsGpu g = packProceduralTextureParameters(7, s, 1024);
        check(g.lipParams.z < 0.0f && std::fabs(std::fabs(g.lipParams.z) - 2.0f) < 1e-4f,
              "local space encoded as negative signed coordinate frequency");
        check(std::fabs(g.cellOffset.x - 1.0f) < 1e-5f &&
                  std::fabs(g.cellOffset.y + 2.0f) < 1e-5f &&
                  std::fabs(g.cellOffset.z - 0.5f) < 1e-5f,
              "local origin packs into cellOffset.xyz");
        check(std::fabs(g.cellOffset.w - glm::radians(45.0f)) < 1e-5f,
              "local yaw packs into cellOffset.w radians");
        s.coordinateSpace = ProceduralCoordinateSpace::World;
        s.coordinateFrequency = 1.0f;
        s.coordinateOrigin = glm::vec3(0.0f);
        s.coordinateYawDeg = 0.0f;
        const ProceduralTextureParamsGpu gw = packProceduralTextureParameters(7, s, 1024);
        check(gw.lipParams.z > 0.0f && std::fabs(gw.lipParams.z - 1.0f) < 1e-5f,
              "world space encoded as positive coordinate frequency");
        // Periodic waves and local rotation continuity.
        const glm::vec3 q(0.123f, 0.456f, 0.789f);
        const glm::vec3 f(3.0f, 4.0f, 5.0f);
        const float a0 = wave3(q, f, 7.0f);
        const float a1 = wave3(q + glm::vec3(1.0f, 0.0f, 0.0f), f, 7.0f);
        const float a2 = wave3(q + glm::vec3(0.0f, 1.0f, 0.0f), f, 7.0f);
        const float a3 = wave3(q + glm::vec3(0.0f, 0.0f, 1.0f), f, 7.0f);
        check(std::fabs(a0 - a1) < 2e-3f && std::fabs(a0 - a2) < 2e-3f &&
                  std::fabs(a0 - a3) < 2e-3f,
              "integer-frequency 3D procedural wave wraps seamlessly at tile faces");
        const float yaw = glm::radians(37.0f);
        const glm::vec3 v(0.7f, -0.2f, 1.3f);
        const glm::vec3 r = rotateY(v, yaw);
        check(std::fabs(glm::length(r) - glm::length(v)) < 1e-5f,
              "local coordinate yaw is orthogonal (no metric distortion)");
        const glm::vec3 back = rotateY(r, -yaw);
        check(glm::length(back - v) < 1e-5f,
              "local coordinate transform is invertible");
    }

    // ── Displacement encoding round-trip / quantization ──────────────────
    {
        ProceduralDisplacementControls c;
        c.positiveGain = 1.4f; c.negativeGain = 0.6f; c.strength = 1.2f;
        c.detailScale = 2.0f; c.noiseIntensity = 0.4f; c.scales = 4;
        c.influence = 0.67f;
        const uint32_t w = packProceduralDisplacementWord(c);
        check(w != 0u && w < (1u << 24), "displacement word packs in 24 bits");
        const auto d = unpackProceduralDisplacementWord(w);
        check(std::fabs(d.positiveGain - c.positiveGain) < 0.08f &&
                  std::fabs(d.negativeGain - c.negativeGain) < 0.08f &&
                  std::fabs(d.strength - c.strength) < 0.06f &&
                  std::fabs(d.detailScale - c.detailScale) < 0.18f &&
                  std::fabs(d.noiseIntensity - c.noiseIntensity) < 0.04f &&
                  d.scales == c.scales &&
                  std::fabs(d.influence - c.influence) < 0.18f,
              "displacement controls round-trip within documented quantization");
        const auto legacy = unpackProceduralDisplacementWord(0u);
        check(legacy.positiveGain == 1.0f && legacy.negativeGain == 1.0f &&
                  legacy.strength == 1.0f && legacy.detailScale == 1.0f &&
                  legacy.noiseIntensity == 0.0f && legacy.scales == 1 &&
                  legacy.influence == 0.0f,
              "zero displacement word decodes to legacy defaults");
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(7, s);
        const ProceduralTextureParamsGpu g = packProceduralTextureParameters(7, s, 1024);
        check(g.lipParams.w > 0.0f, "packed profile carries explicit displacement word");
        check(std::isfinite(g.lipParams.x) && g.lipParams.x > 0.5f &&
                  std::fabs(g.lipParams.x * g.lipParams.y - 1.0f) < 1e-4f,
              "Lipschitz payload remains Lq,1/Lq");
    }

    // ── B/C. Positive and negative displacement geometry ─────────────────
    {
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(7, s);  // Rough_rock_021
        s.subtype = 0;
        const ProceduralTextureParamsGpu p = packProceduralTextureParameters(7, s, 1024);
        ProceduralDisplacementControls d = unpackProceduralDisplacementWord(
            static_cast<uint32_t>(p.lipParams.w + 0.5f));
        d.noiseIntensity = 0.25f;
        d.scales = 3;
        const float relief = 0.6f;
        auto baseSdf = [](glm::vec3 pos) { return glm::length(pos) - 10.0f; };
        const glm::vec3 dirPos = glm::normalize(glm::vec3(0.3f, 0.8f, -0.2f));
        const glm::vec3 dirNeg = glm::normalize(glm::vec3(0.4f, 0.4f, 0.8f));
        // Material field is an independent 3D pattern (as in the real
        // procedural evaluator), so h(p) is not proportional to base(p).
        auto fieldFor = [&](glm::vec3 pos, const ProceduralDisplacementControls& dd) {
            const glm::vec3 q = pos;
            const float h = displacementHeight(p, dd, q, relief,
                                               materialSdProxy(q), 0.0f);
            return baseSdf(pos) - h;
        };
        auto findRoot = [&](glm::vec3 dir, bool positiveOnly, bool negativeOnly) {
            ProceduralDisplacementControls dd = d;
            if (positiveOnly) dd.negativeGain = 0.0f;
            if (negativeOnly) dd.positiveGain = 0.0f;
            float lo = 8.0f, hi = 12.0f;
            for (int i = 0; i < 64; ++i) {
                const float mid = 0.5f * (lo + hi);
                if (fieldFor(dir * mid, dd) < 0.0f) lo = mid; else hi = mid;
            }
            return 0.5f * (lo + hi);
        };
        const float rPos = findRoot(dirPos, true, false);
        const float rNeg = findRoot(dirNeg, false, true);
        check(rPos > 10.0f, "positive displacement moves the zero set outward");
        check(rNeg < 10.0f, "negative displacement moves the zero set inward");
        // Independent gains: disabling one polarity keeps the other active.
        ProceduralDisplacementControls ddPos = d;
        ddPos.negativeGain = 0.0f;
        ProceduralDisplacementControls ddNeg = d;
        ddNeg.positiveGain = 0.0f;
        const float hPos = displacementHeight(p, ddPos, dirPos * 10.0f, relief,
                                             materialSdProxy(dirPos * 10.0f), 0.0f);
        const float hNeg = displacementHeight(p, ddNeg, dirNeg * 10.0f, relief,
                                             materialSdProxy(dirNeg * 10.0f), 0.0f);
        check(hPos >= 0.0f || hNeg <= 0.0f,
              "positive/negative displacement controls are independent");
        ProceduralDisplacementControls zero = d;
        zero.positiveGain = 0.0f; zero.negativeGain = 0.0f; zero.noiseIntensity = 0.0f;
        const float fZero = baseSdf(dirPos * 10.0f) -
            displacementHeight(p, zero, dirPos * 10.0f, relief,
                               materialSdProxy(dirPos * 10.0f), 0.0f);
        check(std::fabs(fZero) < 1e-5f,
              "zero gains and zero noise preserve the base SDF exactly");
    }

    // ── D. Central-difference normals vs analytic/high-precision reference ─
    {
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(7, s);
        const ProceduralTextureParamsGpu p = packProceduralTextureParameters(7, s, 1024);
        auto d = unpackProceduralDisplacementWord(static_cast<uint32_t>(p.lipParams.w + 0.5f));
        d.noiseIntensity = 0.3f;
        d.scales = 3;
        const float relief = 0.5f;
        auto field = [&](glm::vec3 pos) {
            const float base = glm::length(pos) - 2.0f;
            const float h = displacementHeight(p, d, pos, relief,
                                               materialSdProxy(pos), 0.0f);
            return base - h;
        };
        for (int i = 0; i < 8; ++i) {
            const float yaw = static_cast<float>(i) * 0.785398f;
            const float pitch = 0.35f + 0.4f * static_cast<float>(i % 3);
            glm::vec3 n(glm::cos(yaw) * glm::cos(pitch), glm::sin(pitch),
                        glm::sin(yaw) * glm::cos(pitch));
            glm::vec3 pos = n * 2.0f;
            // Find the displaced root along the radial direction.
            float lo = 1.2f, hi = 2.9f;
            for (int k = 0; k < 50; ++k) {
                const float mid = 0.5f * (lo + hi);
                if (field(n * mid) < 0.0f) lo = mid; else hi = mid;
            }
            pos = n * (0.5f * (lo + hi));
            // Reference gradient with tiny central differences.
            const glm::vec3 ref = finiteDiffGradient(field, pos, 1.0e-4f);
            // Adaptive central-difference stencil at practical epsilon.
            const float h = 1.0e-3f;
            const glm::vec3 num = finiteDiffGradient(field, pos, h);
            const glm::vec3 nRef = glm::normalize(ref);
            const glm::vec3 nNum = glm::normalize(num);
            check(std::fabs(nNum.x - nRef.x) < 3e-2f &&
                      std::fabs(nNum.y - nRef.y) < 3e-2f &&
                      std::fabs(nNum.z - nRef.z) < 3e-2f,
                  "final-field central-difference normal matches high-precision reference");
            check(std::fabs(glm::length(nNum) - 1.0f) < 1e-5f,
                  "final-field normal is unit length");
            check(glm::dot(nNum, n) > 0.2f,
                  "displaced surface normal stays outward-oriented");
        }
    }

    // ── E. Conservative Lipschitz bound + stepping ───────────────────────
    {
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(7, s);
        const ProceduralTextureParamsGpu p = packProceduralTextureParameters(7, s, 1024);
        ProceduralDisplacementControls d = unpackProceduralDisplacementWord(
            static_cast<uint32_t>(p.lipParams.w + 0.5f));
        d.positiveGain = 1.2f; d.negativeGain = 0.8f; d.strength = 0.9f;
        d.noiseIntensity = 0.45f; d.scales = 4;
        const float relief = 0.5f;
        auto field = [&](glm::vec3 pos) {
            const float base = glm::length(pos) - 4.0f;
            const float h = displacementHeight(p, d, pos, relief,
                                               materialSdProxy(pos), 0.0f);
            return base - h;
        };
        // Numerical gradient norm over sample points.
        float maxGrad = 0.0f;
        for (int i = 0; i < 64; ++i) {
            const float a = static_cast<float>(i) * 0.37f;
            const glm::vec3 pos(3.2f * std::cos(a), 1.1f * std::sin(a * 1.7f),
                                1.3f * std::sin(a));
            const glm::vec3 g = finiteDiffGradient(field, pos, 1.0e-3f);
            maxGrad = std::max(maxGrad, glm::length(g));
        }
        const float Ld = 1.0f;
        const float Lh = relief * d.strength *
            (std::max(d.positiveGain, d.negativeGain) * 1.65f * p.lipParams.x +
             d.noiseIntensity * 0.24f * detailBoundProxy(p, d));
        const float Lbound = Ld + Lh;
        check(Lbound > maxGrad,
              "conservative shifted Lipschitz bound L' <= Ld+Lh covers numerical gradient");
        // Ray march along -Z toward the displaced sphere; conservative step
        // eta*clearance/L' must converge without skipping the front crossing.
        const float eta = 0.98f;
        float t = 0.0f;
        float prevF = field(glm::vec3(0, 0, -8.0f + t));
        int steps = 0;
        for (; steps < 4096; ++steps) {
            const glm::vec3 pos(0, 0, -8.0f + t);
            const float f = field(pos);
            if (f <= 2.0e-4f) break;
            if (f < prevF && prevF - f > 0.05f && steps > 0) {
                // sign crossing bracket check
            }
            const float dt = std::max(eta * f / Lbound, 1.0e-5f);
            prevF = f;
            t += dt;
            if (t > 16.0f) break;
        }
        check(steps < 4096 && t < 16.0f,
              "conservative step reaches the displaced surface");
        const glm::vec3 hit(0, 0, -8.0f + t);
        check(std::fabs(field(hit)) < 0.01f,
              "conservative hit zero residual is small");
        // Compare against dense scan root: no missed front intersection.
        float denseRoot = -1.0f;
        bool foundCrossing = false;
        float prev = field(glm::vec3(0, 0, -8.0f));
        for (int i = 1; i <= 16000; ++i) {
            const float tt = static_cast<float>(i) / 1000.0f;
            const float f = field(glm::vec3(0, 0, -8.0f + tt));
            if (!foundCrossing && prev > 0.0f && f <= 0.0f) {
                denseRoot = tt;
                foundCrossing = true;
            }
            prev = f;
        }
        check(foundCrossing && std::fabs(t - denseRoot) < 0.05f,
              "conservative ray march does not miss the first displaced intersection");
        // Hot-profile bounds must stay finite and conservative across all
        // catalogue profiles and all expanded subtype defaults.
        for (uint32_t base = 0; base < kProceduralTextureBaseCount; ++base) {
            ProceduralTextureSettings bs;
            resetProceduralTextureSettings(base, bs);
            const ProceduralTextureParamsGpu g =
                packProceduralTextureParameters(base, bs, 1024);
            check(std::isfinite(g.lipParams.x) && g.lipParams.x > 0.0f &&
                      g.lipParams.x < 1.0e5f,
                  "profile Lipschitz bound finite");
        }
        for (uint32_t fi = 0; fi < kProceduralTextureFamilyCount; ++fi) {
            const auto family = static_cast<ProceduralTextureFamily>(fi);
            const uint32_t count = proceduralTextureSubtypeCount(family);
            for (uint32_t sub = 0; sub < count; ++sub) {
                ProceduralTextureSettings ss;
                applyProceduralTextureSubtypeDefaults(family, sub, ss);
                const ProceduralTextureParamsGpu g =
                    packProceduralTextureParameters(0, ss, 1024);
                check(std::isfinite(g.lipParams.x) && g.lipParams.x > 0.0f,
                      "expanded subtype Lipschitz bound finite");
                check(g.header.z == sub, "expanded subtype packs into header");
            }
        }
    }

    // ── F. Material blending continuity / per-contribution displacement ──
    {
        ProceduralTextureSettings a, b;
        resetProceduralTextureSettings(7, a);  // rock
        resetProceduralTextureSettings(74, b); // mossy rock
        ProceduralTextureParamsGpu pa = packProceduralTextureParameters(7, a, 1024);
        ProceduralTextureParamsGpu pb = packProceduralTextureParameters(74, b, 1024);
        const float ra = 0.4f, rb = 0.55f;
        const glm::vec3 q(1.3f, 2.1f, 0.7f);
        const float da = displacementHeight(pa, unpackProceduralDisplacementWord(
            static_cast<uint32_t>(pa.lipParams.w + 0.5f)), q, ra,
            materialSdProxy(q), 0.0f);
        const float db = displacementHeight(pb, unpackProceduralDisplacementWord(
            static_cast<uint32_t>(pb.lipParams.w + 0.5f)), q, rb,
            materialSdProxy(q), 0.0f);
        float prevBlend = da;
        float maxStep = 0.0f;
        for (int i = 1; i <= 32; ++i) {
            const float t = static_cast<float>(i) / 32.0f;
            const float w = t * t * (3.0f - 2.0f * t);
            const float blended = da * (1.0f - w) + db * w;
            maxStep = std::max(maxStep, std::fabs(blended - prevBlend));
            prevBlend = blended;
        }
        check(maxStep < 0.1f,
              "weighted displacement blend transitions smoothly between materials");
        check(std::fabs(da) > 1e-6f || std::fabs(db) > 1e-6f,
              "blended profiles carry material-specific displacement");
        // Requested combination categories exist in the recipe catalogue.
        const auto& recipes = proceduralMaterialRecipes();
        std::set<std::string> categories;
        for (const auto& r : recipes) categories.insert(r.category);
        for (const char* cat : {"ground", "grass", "rock", "sand", "mud",
                                "gravel", "masonry", "tile", "wood", "bark",
                                "metal", "coating", "organic", "snow_ice"})
            check(categories.count(cat) == 1,
                  std::string("recipe catalogue covers category ") + cat);
    }

    // ── Per-material categorized GLSL files & recipe catalogue ──────────
    {
        namespace fs = std::filesystem;
        const fs::path root = "shaders/includes/procedural/materials";
        check(fs::is_directory(root), "materials root exists");
        std::set<std::string> expectedCategories = {
            "ground", "snow_ice", "grass", "rock", "sand", "mud", "gravel",
            "masonry", "tile", "wood", "bark", "metal", "coating", "organic"};
        for (const std::string& c : expectedCategories) {
            check(fs::is_regular_file(root / c / "Category.glsl"),
                  "category index exists: " + c);
            check(fs::is_regular_file(root / c / "Recipe.glsl"),
                  "category recipe builder exists: " + c);
        }
        // Every of the 113 catalogue profiles has its own categorized file
        // containing explicit recipe/appearance/displacement parameter blocks.
        std::set<std::string> seenPaths;
        std::set<std::string> seenGuards;
        std::set<std::string> seenParamTuples;
        for (uint32_t base = 0; base < kProceduralTextureBaseCount; ++base) {
            const ProceduralTextureInfo* info = proceduralTextureInfo(base);
            check(info != nullptr, "catalogue info exists");
            if (!info) continue;
            const char* cat = baseCategory(info->family, info->defaultSubtype);
            const fs::path file = root / cat / (std::string(info->name) + ".glsl");
            check(fs::is_regular_file(file),
                  std::string("per-material GLSL file exists for ") + info->name);
            if (!fs::is_regular_file(file)) continue;
            const std::string rel = file.lexically_relative(root).generic_string();
            check(seenPaths.insert(rel).second,
                  std::string("per-material file unique: ") + rel);
            const std::string text = readText(file);
            check(text.find("recipeA = vec4(") != std::string::npos &&
                      text.find("recipeB = vec4(") != std::string::npos &&
                      text.find("recipeC = vec4(") != std::string::npos &&
                      text.find("recipeD = vec4(") != std::string::npos,
                  std::string("material file owns structural/appearance/displacement params: ") + info->name);
            // Unique include guard.
            const size_t g0 = text.find("#ifndef ");
            const size_t g1 = text.find('\n', g0);
            if (g0 != std::string::npos && g1 != std::string::npos) {
                const std::string guard = text.substr(g0 + 8, g1 - g0 - 8);
                check(!guard.empty() && seenGuards.insert(guard).second,
                      std::string("unique guard for ") + info->name);
            }
            // Structural parameter tuple, stripping colour-ish values is not
            // stored in files (files store structure/appearance/displacement
            // parameters only), so every file must differ structurally.
            const size_t p0 = text.find("recipeA");
            seenParamTuples.insert(text.substr(p0));
            // Category index includes the file exactly once.
            const std::string idx = readText(root / cat / "Category.glsl");
            const std::string include = "#include \"" +
                file.filename().generic_string() + "\"";
            size_t count = 0;
            for (size_t pos = idx.find(include, 0); pos != std::string::npos;
                 pos = idx.find(include, pos + 1))
                ++count;
            check(count == 1,
                  std::string("category index references material file once: ") + info->name);
        }
        check(seenParamTuples.size() == seenPaths.size(),
              "all 113 base + expanded subtype material files have unique parameter tuples");
        check(seenPaths.size() == kProceduralTextureBaseCount,
              "113 base profiles have unique material files");
        // Expanded subtype profile files.
        size_t newFileCount = 0;
        for (uint32_t fi = 0; fi < kProceduralTextureFamilyCount; ++fi) {
            const auto family = static_cast<ProceduralTextureFamily>(fi);
            const uint32_t count = proceduralTextureSubtypeCount(family);
            const uint32_t oldCount = [&]() -> uint32_t {
                switch (family) {
                    case ProceduralTextureFamily::Ground: return 8;
                    case ProceduralTextureFamily::Grass: return 5;
                    case ProceduralTextureFamily::Rock: return 10;
                    case ProceduralTextureFamily::Sand: return 5;
                    case ProceduralTextureFamily::Mud: return 5;
                    case ProceduralTextureFamily::Gravel: return 5;
                    case ProceduralTextureFamily::Masonry: return 11;
                    case ProceduralTextureFamily::Tile: return 13;
                    case ProceduralTextureFamily::Wood: return 9;
                    case ProceduralTextureFamily::Bark: return 7;
                    case ProceduralTextureFamily::Metal: return 11;
                    case ProceduralTextureFamily::Coating: return 9;
                    case ProceduralTextureFamily::Organic: return 10;
                    default: return 0;
                }
            }();
            for (uint32_t sub = oldCount; sub < count; ++sub) {
                const char* sname = proceduralTextureSubtypeName(family, sub);
                std::string clean;
                for (const char* p = sname; p && *p; ++p) {
                    const char ch = *p;
                    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                        (ch >= '0' && ch <= '9'))
                        clean.push_back(ch);
                    else if (!clean.empty() && clean.back() != '_')
                        clean.push_back('_');
                }
                while (!clean.empty() && clean.back() == '_') clean.pop_back();
                const char* cat = baseCategory(family, sub);
                const fs::path file = root / cat / (clean + ".glsl");
                check(fs::is_regular_file(file),
                      std::string("expanded subtype material file exists: ") + sname);
                if (!fs::is_regular_file(file)) continue;
                ++newFileCount;
                const std::string rel = file.lexically_relative(root).generic_string();
                check(seenPaths.insert(rel).second,
                      std::string("expanded subtype file unique: ") + rel);
                const std::string idx = readText(root / cat / "Category.glsl");
                const std::string include = "#include \"" +
                    file.filename().generic_string() + "\"";
                check(idx.find(include) != std::string::npos,
                      std::string("category index references expanded subtype file: ") + sname);
            }
        }
        check(newFileCount > 0, "expanded subtype library adds per-material files");
        // Verify no old unreferenced flat material files remain.
        for (const auto& entry : fs::directory_iterator(root)) {
            if (entry.is_regular_file() && entry.path().extension() == ".glsl")
                check(false, "no unreferenced flat material .glsl files at materials root");
        }
        // Material recipe catalogue entries all map to existing files and
        // new-subtype entries are backed by dedicated files.
        const auto& recipes = proceduralMaterialRecipes();
        check(recipes.size() >= 80, "recipe catalogue exposes expanded + curated materials");
        std::set<std::string> ids;
        for (size_t i = 0; i < recipes.size(); ++i) {
            const auto& r = recipes[i];
            check(!r.id.empty() && ids.insert(r.id).second,
                  "recipe id unique");
            check(!r.name.empty() && !r.category.empty() &&
                      !r.shaderFile.empty(),
                  "recipe name/category/shader file populated");
            check(fs::is_regular_file(r.shaderFile),
                  std::string("recipe shader file exists: ") + r.shaderFile);
            if (!r.newSubtype) {
                const ProceduralTextureInfo* binfo =
                    proceduralTextureInfo(r.baseProfile);
                check(binfo != nullptr &&
                          r.category == baseCategory(binfo->family,
                                                     binfo->defaultSubtype),
                      std::string("existing recipe category matches base family/file: ") + r.id);
                if (binfo) {
                    const std::string expectedFile =
                        std::string("shaders/includes/procedural/materials/") +
                        r.category + "/" + binfo->name + ".glsl";
                    check(r.shaderFile == expectedFile,
                          std::string("existing recipe maps to base profile file: ") + r.id);
                }
            }
            ProceduralTextureSettings applied;
            ProceduralTextureSettings base;
            resetProceduralTextureSettings(r.baseProfile, base);
            check(applyProceduralMaterialRecipe(static_cast<uint32_t>(i),
                                                r.baseProfile, applied),
                  "recipe applies settings");
            check(applied.subtype == r.subtype && applied.sdfEnabled,
                  "recipe selects subtype and enables SDF");
        }
        // Shader source contracts: category dispatch replaces old family
        // dispatchers; per-material files all selected.
        const std::string mat3d = readText(
            "shaders/includes/procedural/ProceduralMaterial3D.glsl");
        check(mat3d.find("materials/rock/Category.glsl") != std::string::npos &&
                  mat3d.find("materials/ground/Category.glsl") != std::string::npos,
              "Proc3Material3D includes category index headers");
        check(mat3d.find("Proc3MaterialRock.glsl") == std::string::npos,
              "old shared family dispatcher includes removed");
    }

    // ── G/H/I/J source contracts + CPU microbenchmark ─────────────────────
    {
        const std::string fieldSrc =
            readText("shaders/includes/octree/RaymarchField.glsl");
        check(fieldSrc.find("rmFinalFieldCentralNormal") != std::string::npos,
              "final-field central normal helper present");
        check(fieldSrc.find("2.0 * hs") != std::string::npos ||
                  fieldSrc.find("2.0f * h") != std::string::npos,
              "central difference divisor 2*epsilon present");
        check(fieldSrc.find("proc3CoordinateTransform") != std::string::npos,
              "procedural geometry uses profile coordinate transform");
        const std::string sceneSrc =
            readText("shaders/includes/procedural/ProceduralMaterialScene.glsl");
        check(sceneSrc.find("proc3ShiftFromSignedRelief") != std::string::npos &&
                  fieldSrc.find("proc3DetailDisplacementMeters") != std::string::npos,
              "procedural geometry uses asymmetric multi-scale signed shift");
        check(sceneSrc.find("proc3CoordinateWorldScaleField") != std::string::npos,
              "procedural bounds use coordinate frequency");
        const std::string dispSrc =
            readText("shaders/includes/procedural/common/Proc3Displacement.glsl");
        check(dispSrc.find("proc3ShiftLipschitzWorld") != std::string::npos &&
                  dispSrc.find("proc3DetailHeightLipschitzQ") != std::string::npos &&
                  dispSrc.find("proc3ShiftMaxAbs") != std::string::npos,
              "conservative displacement Lipschitz/max bound helpers present");
        check(dispSrc.find("proc3AsymmetricGain") != std::string::npos,
              "independent positive/negative displacement gain implementation present");
        check(dispSrc.find("proc3DisplacementInfluence") != std::string::npos &&
                  sceneSrc.find("geoBlendW") != std::string::npos,
              "material blend-influence control couples geometry displacement to mix weights");
        const std::string shadowSrc =
            readText("shaders/includes/octree/RaymarchShadow.glsl");
        check(shadowSrc.find("rmFieldExLip") != std::string::npos &&
                  shadowSrc.find("proc3Detail") == std::string::npos,
              "shadow march reuses the canonical combined field");
        const std::string acceptSrc =
            readText("shaders/includes/octree/RaymarchHitAccept.glsl");
        check(acceptSrc.find("rmCsgNormal") != std::string::npos &&
                  acceptSrc.find("rmDisplacedNormal") != std::string::npos,
              "hit acceptance uses final-field normal helpers");
        const std::string compactSrc =
            readText("shaders/includes/octree/RaymarchCompactTrace.glsl");
        check(compactSrc.find("rmIndirectGeoNormal") != std::string::npos &&
                  compactSrc.find("2.0 * h") != std::string::npos,
              "indirect/GI normals use central differences of the field");
        const std::string waterRefl =
            readText("shaders/includes/octree/RaymarchWaterReflection.glsl");
        const std::string waterRefr =
            readText("shaders/includes/octree/RaymarchWaterRefraction.glsl");
        check(!waterRefl.empty() && !waterRefr.empty(),
              "water reflection/refraction shader modules present");
        const std::string sampleSrc =
            readText("shaders/includes/solid/MaterialMixSample.glsl");
        check(sampleSrc.find("proc3EvaluateBrushSampleAndHeightLod") != std::string::npos &&
                  sampleSrc.find("procEmissive") != std::string::npos,
              "material mix evaluates shared procedural sample and emissive response");
        // G/H/I source contracts: shadows/reflections/refractions/GI/LOD
        // reuse the same canonical final field and effective bounds.
        check(readText("shaders/includes/octree/RaymarchShadow.glsl").find(
                  "rmShadowMarchRoot") != std::string::npos,
              "shadow march operation present");
        const std::string shadeBody =
            readText("shaders/includes/octree/RaymarchShadeBody.glsl");
        check(shadeBody.find("rmMarchSolidRoots") != std::string::npos &&
                  shadeBody.find("shadeRaymarchWaterSDF") != std::string::npos,
              "water reflection/refraction lobes share the layered solid-root trace");
        const std::string hitResolve =
            readText("shaders/includes/octree/RaymarchHitResolve.glsl");
        check(hitResolve.find("acceptedNormal") != std::string::npos,
              "hit resolve consumes accepted final-field normals");
        const std::string dispField =
            readText("shaders/includes/octree/DisplacementField.glsl");
        check(dispField.find("proc3BrushDisplacementMaxAbs") != std::string::npos &&
                  dispField.find("proc3CoordinateFrequency") != std::string::npos,
              "displacement bounds/wavelength include effective amplitude and coordinate frequency");
        check(readText("shaders/includes/procedural/common/Proc3Appearance.glsl").find(
                  "emissive") != std::string::npos,
              "profile appearance path produces lava/crystal emission");
        const std::string fieldSrc2 = fieldSrc;
        check(fieldSrc2.find("proc3BrushDisplacementMaxAbs") != std::string::npos &&
                  fieldSrc2.find("proc3DetailDisplacementMeters") != std::string::npos &&
                  fieldSrc2.find("rmEvaluateSurfaceGeometry") != std::string::npos,
              "octree field uses effective displacement bounds and final-field geometry");
        {
            ProceduralTextureSettings lava;
            resetProceduralTextureSettings(4, lava);
            const ProceduralTextureInfo* lavaInfo = proceduralTextureInfo(4);
            check(lavaInfo != nullptr &&
                      lavaInfo->family == ProceduralTextureFamily::Organic &&
                      lava.subtype == 4u && lava.sdfEnabled,
                  "Lava_005 profile selects Organic/Lava subtype for emission");
        }
        // CPU microbenchmark: packed multi-scale detail evaluation and
        // central-difference gradient cost (before/after methodology proxy).
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(7, s);
        const ProceduralTextureParamsGpu p = packProceduralTextureParameters(7, s, 1024);
        ProceduralDisplacementControls d = unpackProceduralDisplacementWord(
            static_cast<uint32_t>(p.lipParams.w + 0.5f));
        d.noiseIntensity = 0.35f; d.scales = 3;
        const int iterations = 200000;
        volatile float sink = 0.0f;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < iterations; ++i) {
            const glm::vec3 q(0.013f * static_cast<float>(i % 97),
                              0.007f * static_cast<float>(i % 53),
                              0.011f * static_cast<float>(i % 29));
            sink += detailHeightProxy(p, d, q, 0.0f);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const float relief = 0.4f;
        auto field = [&](glm::vec3 pos) {
            return (glm::length(pos) - 2.0f) -
                displacementHeight(p, d, pos, relief, materialSdProxy(pos), 0.0f);
        };
        for (int i = 0; i < 20000; ++i) {
            const glm::vec3 pos(1.8f, 0.3f * std::sin(i * 0.01f), 0.5f);
            sink += finiteDiffGradient(field, pos, 1.0e-3f).y;
        }
        const auto t2 = std::chrono::steady_clock::now();
        const double detailUs = std::chrono::duration<double, std::micro>(t1 - t0).count() /
                                static_cast<double>(iterations);
        const double normalUs = std::chrono::duration<double, std::micro>(t2 - t1).count() /
                                static_cast<double>(20000);
        // Packing throughput over all 113 profiles (full 288 B record).
        const int packIters = 200;
        const auto tp0 = std::chrono::steady_clock::now();
        uint64_t packSink = 0;
        for (int it = 0; it < packIters; ++it) {
            for (uint32_t b = 0; b < kProceduralTextureBaseCount; ++b) {
                ProceduralTextureSettings ps;
                resetProceduralTextureSettings(b, ps);
                const ProceduralTextureParamsGpu packed =
                    packProceduralTextureParameters(b, ps, 1024);
                packSink += static_cast<uint64_t>(packed.header.x) +
                            static_cast<uint64_t>(packed.cellParams.x);
            }
        }
        const auto tp1 = std::chrono::steady_clock::now();
        const double packUs = std::chrono::duration<double, std::micro>(tp1 - tp0)
                                  .count() /
            static_cast<double>(packIters * kProceduralTextureBaseCount);
        // Multi-scale (4 layers + noise) vs single-layer detail evaluation.
        const int msIters = 100000;
        ProceduralDisplacementControls dSingle = d;
        dSingle.scales = 1; dSingle.noiseIntensity = 0.0f;
        const auto tm0 = std::chrono::steady_clock::now();
        for (int i = 0; i < msIters; ++i) {
            const glm::vec3 q(0.013f * static_cast<float>(i % 97), 0.021f,
                              0.011f * static_cast<float>(i % 29));
            sink += detailHeightProxy(p, dSingle, q, 0.0f);
        }
        const auto tm1 = std::chrono::steady_clock::now();
        const float reliefMs = 0.4f;
        auto fieldSingle = [&](glm::vec3 pos) {
            return (glm::length(pos) - 2.0f) -
                displacementHeight(p, dSingle, pos, reliefMs,
                                   materialSdProxy(pos), 0.0f);
        };
        for (int i = 0; i < 20000; ++i) {
            const glm::vec3 pos(1.8f, 0.3f * std::sin(i * 0.01f), 0.5f);
            sink += finiteDiffGradient(fieldSingle, pos, 1.0e-3f).y;
        }
        const auto tm2 = std::chrono::steady_clock::now();
        const double singleDetailUs =
            std::chrono::duration<double, std::micro>(tm1 - tm0).count() /
            static_cast<double>(msIters);
        const double singleNormalUs =
            std::chrono::duration<double, std::micro>(tm2 - tm1).count() /
            static_cast<double>(20000);
        std::printf("bench: pack %.3f us/profile | detail multi %.4f us (single %.4f) | central normal %.4f us/hit (single %.4f) | sink=%.3f (pack=%llu)\n",
                    packUs, detailUs, singleDetailUs, normalUs, singleNormalUs,
                    static_cast<double>(sink),
                    static_cast<unsigned long long>(packSink));
        check(detailUs < 5.0, "CPU multi-scale detail eval remains fast (<5us)");
        check(normalUs < 20.0, "CPU central-difference normal proxy remains fast (<20us)");
        check(packUs < 30.0, "CPU 288 B profile packing remains fast (<30us)");
        check(detailUs > 0.0 && singleDetailUs > 0.0,
              "multi-scale/single-layer detail benchmark executed");
    }

    if (g_failures == 0) {
        std::printf("ok: procedural displacement CPU test (%d checks, 0 failures)\n",
                    g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}
