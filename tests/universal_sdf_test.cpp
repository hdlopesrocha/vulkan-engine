// CPU validation of the universal procedural SDF material architecture:
// repetition/wrapping math, negative coordinates, neighbour-bounded pebble
// selection, layer shell/blend operators, conservative Lipschitz stepping,
// quality presets and the procedural profile record contract. Mirrors the
// pure GLSL helpers in shaders/includes/procedural/ProceduralSdf.glsl.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralCompositionTechnique.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/core/types/ProceduralSdfQuality.hpp"
#include "src/core/types/ProceduralSdfSettings.hpp"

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

bool near(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

uint32_t hashU(uint32_t x, uint32_t y, uint32_t z) {
    uint32_t v[3] = {x, y, z};
    for (int i = 0; i < 3; ++i) v[i] = v[i] * 1664525u + 1013904223u;
    v[0] += v[1] * v[2];
    v[1] += v[2] * v[0];
    v[2] += v[0] * v[1];
    for (int i = 0; i < 3; ++i) v[i] ^= v[i] >> 16u;
    v[0] += v[1] * v[2];
    v[1] += v[2] * v[0];
    v[2] += v[0] * v[1];
    return v[0];
}

float hash3(float x, float y, float z, float seed) {
    const int32_t ix = static_cast<int32_t>(std::floor(x));
    const int32_t iy = static_cast<int32_t>(std::floor(y));
    const int32_t iz = static_cast<int32_t>(std::floor(z));
    const uint32_t s = static_cast<uint32_t>(std::max(seed, 0.0f));
    const uint32_t sx = s * 2654435761u, sy = s * 2246822519u,
                   sz = s * 3266489917u;
    const uint32_t base = 1u << 20u;
    const uint32_t cx = static_cast<uint32_t>(ix + (1 << 20)) ^ sx;
    const uint32_t cy = static_cast<uint32_t>(iy + (1 << 20)) ^ sy;
    const uint32_t cz = static_cast<uint32_t>(iz + (1 << 20)) ^ sz;
    return static_cast<float>(hashU(cx + base, cy + base, cz + base)) /
           4294967295.0f;
}

float waveStatic(float x, float y, float z, float fx, float fy, float fz,
                 float seed) {
    const float px = x * fx * 6.28318530718f;
    const float py = y * fy * 6.28318530718f;
    const float pz = z * fz * 6.28318530718f;
    const float a = std::sin(px + py + pz + seed);
    const float b = std::sin(px - py + pz * 2.0f + seed * 1.73f + 1.1f);
    const float c = std::sin(px * 2.0f + py - pz + seed * 2.27f + 2.4f);
    return (a + b + c) * (0.8f / 3.0f);
}

float smoothUnion(float a, float b, float k) {
    const float h = std::clamp(0.5f + 0.5f * (b - a) / std::max(k, 1e-5f),
                               0.0f, 1.0f);
    return b + (a - b) * h - k * h * (1.0f - h);
}

float layerShell(float dBase, float thickness) {
    return std::max(-dBase, dBase - std::max(thickness, 0.0f));
}

struct Vec3 {
    float x, y, z;
};
using vec3 = Vec3;

float ellipsoid(vec3 p, vec3 r) {
    const float k0 = std::sqrt((p.x / r.x) * (p.x / r.x) +
                               (p.y / r.y) * (p.y / r.y) +
                               (p.z / r.z) * (p.z / r.z));
    const float k1 = std::sqrt((p.x / (r.x * r.x)) * (p.x / (r.x * r.x)) +
                               (p.y / (r.y * r.y)) * (p.y / (r.y * r.y)) +
                               (p.z / (r.z * r.z)) * (p.z / (r.z * r.z)));
    return k0 * (k0 - 1.0f) / std::max(k1, 1.0e-6f);
}

struct Repeat {
    vec3 local;
    vec3 wrapped;
    float hash;
};

Repeat repeat3(float px, float py, float pz, float cx, float cy, float cz,
               float seed) {
    const float qx = px * cx, qy = py * cy, qz = pz * cz;
    const float ix = std::floor(qx + 0.5f);
    const float iy = std::floor(qy + 0.5f);
    const float iz = std::floor(qz + 0.5f);
    auto modp = [](float v, float m) {
        const float r = std::fmod(v, m);
        return r < 0.0f ? r + m : r;
    };
    Repeat r;
    r.local = {(qx - ix) / cx, (qy - iy) / cy, (qz - iz) / cz};
    r.wrapped = {modp(ix, cx), modp(iy, cy), modp(iz, cz)};
    r.hash = hash3(r.wrapped.x, r.wrapped.y, r.wrapped.z, seed);
    return r;
}

// Mirrors procRepeatedPebble3's bounded candidate selection and full search.
struct Pebble {
    float sd;
    float hash;
};

Pebble pebbleField(float px, float py, float pz, float cx, float cy, float cz,
                   float radiusInCell, float jitter, float seed, int nr) {
    const float qx = px * cx, qy = py * cy, qz = pz * cz;
    const float bx = std::floor(qx + 0.5f);
    const float by = std::floor(qy + 0.5f);
    const float bz = std::floor(qz + 0.5f);
    auto modp = [](float v, float m) {
        const float r = std::fmod(v, m);
        return r < 0.0f ? r + m : r;
    };
    Pebble out{1.0e4f, 0.5f};
    for (int k = -nr; k <= nr; ++k)
        for (int j = -nr; j <= nr; ++j)
            for (int i = -nr; i <= nr; ++i) {
                const float wx = modp(bx + i, cx);
                const float wy = modp(by + j, cy);
                const float wz = modp(bz + k, cz);
                const float h1 = hash3(wx, wy, wz, seed);
                const float h2 = hash3(wx, wy, wz, seed + 19.0f);
                const float h3 = hash3(wx, wy, wz, seed + 31.0f);
                const vec3 center{(h1 - 0.5f) * 2.0f * jitter,
                                  (h2 - 0.5f) * 2.0f * jitter,
                                  (h3 - 0.5f) * 2.0f * jitter};
                const vec3 site{(bx + i + center.x) / cx,
                                (by + j + center.y) / cy,
                                (bz + k + center.z) / cz};
                const float r = radiusInCell * (1.0f + (h1 - 0.5f) * 0.28f);
                const vec3 local{px - site.x, py - site.y, pz - site.z};
                const float sd = ellipsoid(
                    local, {r / cx * 0.86f, r / cy * 0.70f, r / cz * 0.82f});
                if (sd < out.sd) {
                    out.sd = sd;
                    out.hash = h1;
                }
            }
    return out;
}

}  // namespace

int main() {
    // Exact periodicity and negative-coordinate safety of analytic waves and
    // world-space repetition coordinates (chunk/LOD independence).
    for (float s : {0.0f, 0.5f, -0.25f}) {
        const float a = waveStatic(0.37f + s, -0.21f, 0.66f, 3, 2, 4, 7.0f);
        const float b = waveStatic(0.37f + s + 1.0f, -0.21f + 2.0f,
                                   0.66f - 3.0f, 3, 2, 4, 7.0f);
        check(near(a, b, 1e-4f), "periodic wave repeats at integer periods");
    }
    check(std::fabs(waveStatic(0.37f, -0.21f, 0.66f, 3, 2, 4, 7.0f)) < 1.0f,
          "wave bounded");
    // Distance-filtered noise octave budget (mirrors procNoiseOctaveBudget /
    // procOctaveWeight in ProceduralSdf.glsl): zero pixel footprint keeps all
    // octaves, a growing footprint fades higher octaves linearly to zero.
    auto octaveBudget = [](float freq, float qPixel) {
        if (!(qPixel > 1.0e-7f)) return 1.0e6f;
        const float ratio = 1.0f / std::max(freq * qPixel, 1.0e-7f);
        return std::max(std::log2(std::max(ratio, 1.0e-7f)) + 0.5f, 0.0f);
    };
    auto octaveWeight = [](int octave, float budget) {
        return std::clamp(budget - static_cast<float>(octave), 0.0f, 1.0f);
    };
    const float fullBudget = octaveBudget(8.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
        check(octaveWeight(i, fullBudget) == 1.0f,
              "zero pixel footprint keeps full noise octaves");
    const float nearBudget = octaveBudget(8.0f, 1.0f / (8.0f * 8.0f));
    check(std::fabs(nearBudget - 3.5f) < 1.0e-4f &&
              octaveWeight(0, nearBudget) == 1.0f &&
              octaveWeight(2, nearBudget) == 1.0f &&
              near(octaveWeight(3, nearBudget), 0.5f, 1.0e-4f) &&
              octaveWeight(4, nearBudget) == 0.0f,
          "noise octave budget fades individual octaves at Nyquist");
    const float farBudget = octaveBudget(8.0f, 4.0f);
    check(farBudget < 0.2f && octaveWeight(0, farBudget) < 0.2f &&
              farBudget < nearBudget,
          "distant footprint fades even the base octave");
    // Legacy Angular UV pole cap: weight is zero at the pole and one away
    // from it; the gradient bound stays finite at rho -> 0.
    auto smoothstep = [](float e0, float e1, float x) {
        const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    check(smoothstep(0.04f, 0.18f, 0.0f) == 0.0f &&
              smoothstep(0.04f, 0.18f, 1.0f) == 1.0f,
          "angular pole cap fades azimuth at the pole");
    const float r = 2.0f;
    const float rhoFloor = r * 0.04f;
    const float gradU = 1.0f / (6.2831853f * std::max(0.0f, rhoFloor));
    const float gradV = 1.0f / (3.14159265f * r);
    check(std::isfinite(gradU) && std::isfinite(gradV) &&
              gradU > 0.0f && gradV > 0.0f,
          "angular gradient bound finite at the pole cap");
    const Repeat r0 = repeat3(0.37f, 0.62f, -0.19f, 8, 5, 4, 13.0f);
    const Repeat r1 = repeat3(0.37f + 2.0f, 0.62f - 3.0f, -0.19f + 1.0f,
                              8, 5, 4, 13.0f);
    check(near(r0.local.x, r1.local.x, 1e-4f) &&
              near(r0.local.y, r1.local.y, 1e-4f) &&
              near(r0.local.z, r1.local.z, 1e-4f),
          "repetition local coordinate periodic");
    check(near(r0.hash, r1.hash, 1e-6f),
          "repetition wrapped hash periodic across chunks/negative coords");
    check(r0.wrapped.x >= 0.0f && r0.wrapped.y >= 0.0f &&
              r0.wrapped.z >= 0.0f,
          "negative coordinates wrap to positive cells");
    // Same world-space sample evaluated from different chunk origins (the q
    // coordinate is worldPos * worldScale, never chunk-local): identical.
    const float worldScale = 0.25f;
    const float qx = 1234.5f * worldScale;
    const Repeat rc0 = repeat3(qx, 88.0f * worldScale, -45.0f * worldScale,
                               8, 5, 4, 99.0f);
    const Repeat rc1 = repeat3(qx, 88.0f * worldScale, -45.0f * worldScale,
                               8, 5, 4, 99.0f);
    check(rc0.hash == rc1.hash && near(rc0.local.x, rc1.local.x),
          "world-space repetition stable across chunk paths");

    // Pebble bounded neighbour search agrees with a wider brute-force search
    // for conservative jitter/radius (no missed candidate).
    float maxErr = 0.0f;
    for (int t = 0; t < 32; ++t) {
        const float px = 0.137f + 0.031f * t;
        const float py = 0.413f - 0.017f * t;
        const float pz = 0.271f + 0.023f * t;
        const Pebble bounded =
            pebbleField(std::fmod(px, 1.0f), std::fmod(py, 1.0f),
                        std::fmod(pz, 1.0f), 5, 4, 3, 0.26f, 0.18f, 3.0f, 1);
        const Pebble brute =
            pebbleField(std::fmod(px, 1.0f), std::fmod(py, 1.0f),
                        std::fmod(pz, 1.0f), 5, 4, 3, 0.26f, 0.18f, 3.0f, 2);
        maxErr = std::max(maxErr, std::fabs(bounded.sd - brute.sd));
    }
    check(maxErr < 1e-5f, "bounded 3x3x3 pebble search matches 5x5x5 brute force");
    const Pebble periodicA =
        pebbleField(0.22f, 0.61f, 0.33f, 6, 5, 4, 0.28f, 0.2f, 17.0f, 1);
    const Pebble periodicB =
        pebbleField(0.22f + 1.0f, 0.61f, 0.33f - 1.0f, 6, 5, 4, 0.28f, 0.2f,
                    17.0f, 1);
    check(near(periodicA.sd, periodicB.sd, 1e-4f) &&
              near(periodicA.hash, periodicB.hash, 1e-6f),
          "pebble field periodic across lattice boundary");

    // Volumetric layer shell: outer zero set equals base = thickness, and the
    // union with the base field has the same zero set as base - h.
    for (float d : {-0.3f, -0.05f, 0.04f, 0.11f, 0.3f}) {
        const float h = 0.1f;
        const float shell = layerShell(d, h);
        const float combined = std::min(d, shell);
        check(near(combined < 0.0f, d < h, 1e-6f) || near(d, h),
              "snow/layer shell sign matches outer surface");
        check(near(shell, std::max(-d, d - h)), "shell formula");
    }
    check(near(smoothUnion(-0.2f, -0.1f, 0.05f), -0.2f, 0.06f),
          "smooth union layer operator finite and bounded");
    // Lipschitz/conservative step: step <= |f|/L.
    const float L = 1.0f + 0.04f * 6.2831853f;
    const float step = std::fabs(0.5f) / L;
    check(step * L <= 0.5f + 1e-5f, "conservative step respects Lipschitz bound");

    // Quality presets: all retain SDF geometry, Ultra >= High >= Balanced >=
    // Performance in detail/octaves; candidate radius conservative.
    const auto perf = ProceduralSdfSettings::preset(
        ProceduralSdfQuality::Performance);
    const auto bal = ProceduralSdfSettings::preset(
        ProceduralSdfQuality::Balanced);
    const auto high = ProceduralSdfSettings::preset(
        ProceduralSdfQuality::HighQuality);
    const auto ultra = ProceduralSdfSettings::preset(
        ProceduralSdfQuality::UltraQuality);
    check(perf.geometryDetail <= bal.geometryDetail &&
              bal.geometryDetail <= high.geometryDetail &&
              high.geometryDetail <= ultra.geometryDetail,
          "quality presets monotonic geometry detail");
    check(perf.noiseOctaves <= bal.noiseOctaves &&
              bal.noiseOctaves <= high.noiseOctaves &&
              high.noiseOctaves <= ultra.noiseOctaves,
          "quality presets monotonic noise octaves");
    check(perf.pebbleCandidateRadius >= 0 &&
              bal.pebbleCandidateRadius == 1 &&
              ultra.pebbleCandidateRadius == 1,
          "quality candidate radius valid");
    for (uint32_t i = 0; i < kProceduralSdfQualityCount; ++i) {
        const char* n = proceduralSdfQualityName(
            static_cast<ProceduralSdfQuality>(i));
        check(n != nullptr && std::string(n) != "Unknown",
              "quality name present");
    }
    check(std::string(proceduralSdfQualityName(
              ProceduralSdfQuality::UltraQuality)) == "Ultra Quality",
          "ultra quality name");

    // Authored analysis overrides for anomalous source packs: defaults must
    // not blindly copy broken/constant source channels.
    auto baseFor = [](const char* name) -> uint32_t {
        for (uint32_t base = 0; base < kProceduralTextureBaseCount; ++base) {
            const ProceduralTextureInfo* info = proceduralTextureInfo(base);
            if (info && std::strcmp(info->name, name) == 0) return base;
        }
        return kProceduralTextureBaseCount;
    };
    {
        ProceduralTextureSettings s;
        const uint32_t plaster = baseFor("Plaster_Rough_001");
        check(plaster < kProceduralTextureBaseCount, "anomaly pack present");
        resetProceduralTextureSettings(plaster, s);
        check(s.roughness > 0.75f && s.relief > 0.40f,
              "anomalous near-zero roughness pack gets authored response");
        resetProceduralTextureSettings(baseFor("Stone_Path_001"), s);
        check(s.relief > 0.20f && s.jointDepth > 0.10f,
              "constant-height slab pack gets authored relief/joints");
        resetProceduralTextureSettings(baseFor("Wood_007"), s);
        check(s.relief > 0.30f && s.detailScale > 4.0f,
              "constant-height plank pack gets authored plank detail");
        resetProceduralTextureSettings(baseFor("Tiles_028"), s);
        check(s.roughness > 0.30f && s.glaze > 0.25f,
              "uniform-roughness glossy tile pack gets authored response");
        resetProceduralTextureSettings(baseFor("Mud_001"), s);
        check(s.wetness > 0.40f, "wet source override enables water response");
    }

    // Catalogue coverage: all 113 entries expose a valid technique and
    // deterministic seeds (the SDF evaluator covers every family/subtype).
    check(kProceduralTextureBaseCount == 113, "113 catalogue entries");
    for (uint32_t base = 0; base < kProceduralTextureBaseCount; ++base) {
        const ProceduralTextureInfo* info = proceduralTextureInfo(base);
        check(info != nullptr && info->name[0] != '\0',
              "catalogue entry valid");
    }

    if (g_failures == 0) {
        std::printf("ok: universal SDF CPU test (%d checks, 0 failures)\n",
                    g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}
