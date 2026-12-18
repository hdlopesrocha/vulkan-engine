#include "src/core/math/TileablePerlinNoise.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {

constexpr double kPi = 3.14159265358979323846;

uint32_t hashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Unit gradient selected by the wrapped lattice cell. Wrapping (i mod period)
// is what makes the noise tile exactly.
void gradientAt(int32_t ix, int32_t iy, uint32_t period, uint32_t seed,
                float& gx, float& gy) {
    const uint32_t wx = static_cast<uint32_t>(((ix % static_cast<int32_t>(period)) +
                                               static_cast<int32_t>(period)) %
                                              static_cast<int32_t>(period));
    const uint32_t wy = static_cast<uint32_t>(((iy % static_cast<int32_t>(period)) +
                                               static_cast<int32_t>(period)) %
                                              static_cast<int32_t>(period));
    uint32_t h = hashU32(wx * 0x9e3779b9u ^ hashU32(wy * 0x85ebca6bu ^ seed));
    const double angle = (static_cast<double>(h) / 4294967296.0) * 2.0 * kPi;
    gx = static_cast<float>(std::cos(angle));
    gy = static_cast<float>(std::sin(angle));
}

float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

// Periodic 2D Perlin in [about -1, 1].
float perlin2(float x, float y, uint32_t period, uint32_t seed) {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const int32_t ix = static_cast<int32_t>(fx);
    const int32_t iy = static_cast<int32_t>(fy);
    const float tx = x - fx;
    const float ty = y - fy;

    float gx0, gy0, gx1, gy1;
    gradientAt(ix, iy, period, seed, gx0, gy0);
    gradientAt(ix + 1, iy, period, seed, gx1, gy1);
    float n00 = gx0 * tx + gy0 * ty;
    float n10 = gx1 * (tx - 1.0f) + gy1 * ty;

    gradientAt(ix, iy + 1, period, seed, gx0, gy0);
    gradientAt(ix + 1, iy + 1, period, seed, gx1, gy1);
    float n01 = gx0 * tx + gy0 * (ty - 1.0f);
    float n11 = gx1 * (tx - 1.0f) + gy1 * (ty - 1.0f);

    const float u = fade(tx);
    const float v = fade(ty);
    const float nx0 = n00 + (n10 - n00) * u;
    const float nx1 = n01 + (n11 - n01) * u;
    return nx0 + (nx1 - nx0) * v;
}

} // namespace

std::vector<uint8_t> TileablePerlinNoise::generate(
    const TileablePerlinNoiseSettings& settings) {
    const uint32_t resolution = std::max(2u, settings.resolution);
    const uint32_t octaves = std::clamp(settings.octaves, 1u, 8u);
    const float persistence = std::clamp(settings.persistence, 0.0f, 1.0f);
    const float lacunarity = std::max(1.0f, settings.lacunarity);

    std::vector<float> raw(static_cast<size_t>(resolution) * resolution, 0.0f);

    float amplitude = 1.0f;
    float totalAmplitude = 0.0f;
    for (uint32_t o = 0; o < octaves; ++o) {
        const float freqF = static_cast<float>(settings.baseFrequency) *
                            std::pow(lacunarity, static_cast<float>(o));
        const uint32_t period = std::max(1u, static_cast<uint32_t>(std::llround(freqF)));
        const uint32_t seed = hashU32(settings.seed + o * 0x9e3779b9u);
        const float inv = 1.0f / static_cast<float>(resolution);

        for (uint32_t y = 0; y < resolution; ++y) {
            for (uint32_t x = 0; x < resolution; ++x) {
                const float px = static_cast<float>(x) * inv;
                const float py = static_cast<float>(y) * inv;
                raw[static_cast<size_t>(y) * resolution + x] +=
                    perlin2(px * static_cast<float>(period),
                            py * static_cast<float>(period), period, seed) * amplitude;
            }
        }
        totalAmplitude += amplitude;
        amplitude *= persistence;
    }

    // Normalize the fBm sum to the full byte range. Scaling by the actual
    // min/max (instead of a theoretical amplitude) gives the shader a stable
    // mid-grey mean and uses the whole contrast range for every slice.
    float lo = raw.empty() ? 0.0f : raw[0];
    float hi = lo;
    for (float v : raw) {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    const float scale = (hi - lo) > 1.0e-8f ? 1.0f / (hi - lo) : 0.0f;

    std::vector<uint8_t> out(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        const float n = std::clamp((raw[i] - lo) * scale, 0.0f, 1.0f);
        out[i] = static_cast<uint8_t>(std::lround(n * 255.0f));
    }
    (void)totalAmplitude;
    return out;
}

TileablePerlinNoiseSettings TileablePerlinNoise::sliceSettings(
    const TileablePerlinNoiseSettings& settings, uint32_t index) {
    TileablePerlinNoiseSettings s = settings;
    s.seed = hashU32(settings.seed + index * 0x27d4eb2du + 1u);
    // Vary the base frequency per slice so the mixer can choose between broad
    // patches and fine breakup without extra shader work.
    s.baseFrequency = std::max(1u, settings.baseFrequency * (1u + index % 3u));
    s.octaves = std::clamp(settings.octaves + (index % 2u), 1u, 8u);
    return s;
}

std::vector<std::vector<uint8_t>> TileablePerlinNoise::generateSlices(
    const TileablePerlinNoiseSettings& settings, uint32_t sliceCount) {
    std::vector<std::vector<uint8_t>> slices;
    slices.reserve(sliceCount);
    for (uint32_t i = 0; i < sliceCount; ++i)
        slices.push_back(generate(sliceSettings(settings, i)));
    return slices;
}
