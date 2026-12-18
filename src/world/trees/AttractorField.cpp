#include "src/world/trees/AttractorField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

#include "src/core/math/WindFieldCpu.hpp"
#include "src/world/trees/TreeSpatialGrid.hpp"

namespace tree {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

std::uint64_t splitMix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

unsigned streamSeed(unsigned seed, unsigned salt) {
    return static_cast<unsigned>(
        splitMix64(static_cast<std::uint64_t>(seed) ^
                   (static_cast<std::uint64_t>(salt) << 32u)));
}

float scalarPerlin(const glm::vec3& p) {
    return std::clamp(WindFieldCpu::perlinNoise3D(p), -1.0f, 1.0f);
}

float scalarFbm(const glm::vec3& p, const TreeNoiseParameters& n) {
    const int octaves = std::clamp(n.octaves, 1, 8);
    const float lac = std::max(n.lacunarity, 1.01f);
    const float gain = std::clamp(n.persistence, 0.0f, 0.99f);
    const float s = static_cast<float>(n.seed % 100003u);
    const glm::vec3 offset(s * 0.1371f, s * 0.0733f, s * 0.0397f);
    glm::vec3 q = p * std::max(n.frequency, 1.0e-5f) + offset;
    float total = 0.0f;
    float norm = 0.0f;
    float amp = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        total += scalarPerlin(q) * amp;
        norm += amp;
        amp *= gain;
        q = q * lac + glm::vec3(11.3f, 5.7f, 17.9f);
    }
    return std::clamp(total / std::max(norm, 1.0e-5f), -1.0f, 1.0f);
}

float noiseScalar(const TreeNoiseParameters& n, const glm::vec3& p,
                  float channelSalt = 0.0f) {
    const float freq = std::max(n.frequency, 1.0e-5f);
    const float seed = static_cast<float>(n.seed % 100003u) +
                       static_cast<float>(n.seed % 997u) * 0.013f;
    const glm::vec3 offset(seed * 0.137f + channelSalt * 19.19f,
                           seed * 0.073f - channelSalt * 7.31f,
                           seed * 0.039f + channelSalt * 3.77f);
    const glm::vec3 q = p * freq + offset;
    switch (n.type) {
        case TreeNoiseType::Perlin:
            return scalarPerlin(q);
        case TreeNoiseType::Fbm:
            return scalarFbm(p + offset / freq, n);
        case TreeNoiseType::Directional: {
            const glm::vec3 d = glm::length(n.direction) > 1.0e-6f
                                    ? glm::normalize(n.direction)
                                    : glm::vec3(0.0f, 1.0f, 0.0f);
            return std::sin(glm::dot(p * freq, d) * kTwoPi +
                            seed * 0.731f + channelSalt * 1.7f);
        }
        default:
            return 0.0f;
    }
}

float noiseUnit(const TreeNoiseParameters& n, const glm::vec3& p,
                float channelSalt = 0.0f) {
    return std::clamp(0.5f + 0.5f * noiseScalar(n, p, channelSalt), 0.0f, 1.0f);
}

glm::vec3 displacePoint(const TreeParameters& params, const glm::vec3& p) {
    const AttractorDistributionParameters& d = params.distributionParams;
    if (d.displacementAmplitude <= 0.0f ||
        d.displacementNoise.type == TreeNoiseType::None) {
        return p;
    }
    const TreeNoiseParameters& n = d.displacementNoise;
    const float amp = d.displacementAmplitude;
    glm::vec3 offset(0.0f);
    if (n.type == TreeNoiseType::Directional) {
        const glm::vec3 dir = glm::length(n.direction) > 1.0e-6f
                                  ? glm::normalize(n.direction)
                                  : glm::vec3(0.0f, 1.0f, 0.0f);
        offset = dir * (amp * noiseScalar(n, p));
    } else if (d.independentDisplacementChannels) {
        offset = glm::vec3(noiseScalar(n, p, 0.0f),
                           noiseScalar(n, p, 1.0f),
                           noiseScalar(n, p, 2.0f)) * amp;
    } else {
        glm::vec3 dir = glm::length(n.direction) > 1.0e-6f
                            ? glm::normalize(n.direction)
                            : glm::vec3(0.577350269f);
        offset = dir * (amp * noiseScalar(n, p));
    }
    if (d.secondaryDisplacementFrequency > 0.0f) {
        TreeNoiseParameters second = n;
        second.frequency *= d.secondaryDisplacementFrequency;
        second.seed += 17u;
        if (n.type == TreeNoiseType::Directional) {
            const glm::vec3 dir = glm::length(n.direction) > 1.0e-6f
                                      ? glm::normalize(n.direction)
                                      : glm::vec3(0.0f, 1.0f, 0.0f);
            offset += dir * (amp * 0.5f * noiseScalar(second, p));
        } else if (d.independentDisplacementChannels) {
            offset += glm::vec3(noiseScalar(second, p, 0.0f),
                                noiseScalar(second, p, 1.0f),
                                noiseScalar(second, p, 2.0f)) * (amp * 0.5f);
        } else {
            const glm::vec3 dir = glm::length(n.direction) > 1.0e-6f
                                      ? glm::normalize(n.direction)
                                      : glm::vec3(0.577350269f);
            offset += dir * (amp * 0.5f * noiseScalar(second, p));
        }
    }
    return p + offset;
}

float envelopeVariationFactor(const TreeParameters& params, float t,
                              float theta) {
    if (params.crownEnvelopeVariation <= 0.0f) return 1.0f;
    return 1.0f + params.crownEnvelopeVariation * 0.30f *
                      std::sin(3.0f * theta + 2.7f * t +
                               static_cast<float>(params.seed % 97) * 0.31f);
}

struct CrownGeometry {
    glm::vec3 center;
    float rxz;
    float ry;
    float flattenZ;
    float rz;
};

CrownGeometry crownGeometry(const TreeParameters& p) {
    CrownGeometry g;
    g.rxz = std::max(p.crownRadiusXZ, 1.0e-3f);
    g.ry = std::max(p.crownRadiusY, 1.0e-3f);
    g.flattenZ = std::clamp(p.crownFlattenZ, 0.02f, 4.0f);
    g.rz = g.rxz * g.flattenZ;
    g.center = AttractorField::crownCenter(p);
    return g;
}

// Normalized radial/lateral envelope metric; <= 1 inside. Returns the radial
// fraction in x/z and the absolute y fraction.
bool insideEnvelope(const TreeParameters& p, const glm::vec3& point,
                    float* radialOut = nullptr, float* yFractionOut = nullptr) {
    const CrownGeometry g = crownGeometry(p);
    const glm::vec3 d = point - g.center;
    if (std::abs(d.y) > g.ry) return false;
    if (p.crownShape == CrownShape::Box) {
        if (std::abs(d.x) > g.rxz || std::abs(d.z) > g.rz) return false;
        if (radialOut) *radialOut = 0.0f;
        if (yFractionOut) *yFractionOut = std::abs(d.y) / g.ry;
        return true;
    }
    const float t = std::clamp((d.y + g.ry) / (2.0f * g.ry), 0.0f, 1.0f);
    const float theta = std::atan2(d.z, d.x);
    const float lateral = std::max(
        AttractorField::lateralFactor(p.crownShape, t) *
            envelopeVariationFactor(p, t, theta), 1.0e-3f);
    const float xr = d.x / (g.rxz * lateral);
    const float zr = d.z / (g.rz * lateral);
    const float radial2 = xr * xr + zr * zr;
    if (radial2 > 1.0f) return false;
    if (radialOut) *radialOut = std::sqrt(radial2);
    if (yFractionOut) *yFractionOut = std::abs(d.y) / g.ry;
    return true;
}

float envelopeSampleMetric(const TreeParameters& p, const glm::vec3& point,
                           bool inside) {
    if (!inside) return 0.0f;
    if (p.crownShape == CrownShape::Box) {
        const CrownGeometry g = crownGeometry(p);
        const glm::vec3 d = point - g.center;
        return std::max({std::abs(d.x) / g.rxz, std::abs(d.y) / g.ry,
                         std::abs(d.z) / g.rz});
    }
    const CrownGeometry g = crownGeometry(p);
    const glm::vec3 d = point - g.center;
    const float t = std::clamp((d.y + g.ry) / (2.0f * g.ry), 0.0f, 1.0f);
    const float theta = std::atan2(d.z, d.x);
    const float lateral = std::max(
        AttractorField::lateralFactor(p.crownShape, t) *
            envelopeVariationFactor(p, t, theta), 1.0e-3f);
    const float xr = d.x / (g.rxz * lateral);
    const float zr = d.z / (g.rz * lateral);
    const float radial = std::sqrt(xr * xr + zr * zr);
    return std::max(radial, std::abs(d.y) / g.ry);
}

float densityNoiseUnit(const TreeParameters& params, const glm::vec3& p) {
    const AttractorDistributionParameters& d = params.distributionParams;
    TreeNoiseParameters n = d.densityNoise;
    if (n.type == TreeNoiseType::None) {
        if (params.crownDistribution == AttractorDistribution::Perlin)
            n.type = TreeNoiseType::Perlin;
        else if (params.crownDistribution == AttractorDistribution::Fbm)
            n.type = TreeNoiseType::Fbm;
    }
    if (n.type == TreeNoiseType::None) return 0.5f;
    return noiseUnit(n, p);
}

bool densityStageEnabled(const TreeParameters& params) {
    const AttractorDistributionParameters& d = params.distributionParams;
    if (d.densityModulationEnabled) return true;
    if (params.crownDistribution == AttractorDistribution::Perlin ||
        params.crownDistribution == AttractorDistribution::Fbm) {
        return true;
    }
    return false;
}

float rawDensityProbability(const TreeParameters& params, const glm::vec3& p) {
    const TreeNoiseParameters& n = params.distributionParams.densityNoise;
    const float base = std::clamp(0.5f + n.bias, 0.0f, 1.0f);
    const float strength = std::clamp(n.strength, 0.0f, 2.0f);
    const float unit = densityNoiseUnit(params, p);
    return std::clamp(base + (unit - 0.5f) * strength, 0.0f, 1.0f);
}

bool passesMask(const TreeParameters& params, const glm::vec3& p) {
    const AttractorMask& m = params.distributionParams.mask;
    const CrownGeometry g = crownGeometry(params);
    if (m.useCrownEnvelope) {
        if (!insideEnvelope(params, p)) return false;
    }
    if (m.surfaceOnly) {
        if (AttractorField::crownSurfaceMetric(params, p) < m.surfaceThreshold)
            return false;
    }
    if (m.useHeight && (p.y < m.minHeight || p.y > m.maxHeight)) return false;
    if (m.useHorizontal) {
        const glm::vec2 dxz(p.x - g.center.x, p.z - g.center.z);
        const float r = glm::length(dxz);
        if (r < m.minRadius || r > m.maxRadius) return false;
    }
    if (m.useDirection) {
        const glm::vec3 d = p - g.center;
        if (glm::dot(d, d) > 1.0e-12f) {
            const glm::vec3 dir = glm::length(m.direction) > 1.0e-6f
                                      ? glm::normalize(m.direction)
                                      : glm::vec3(0.0f, 1.0f, 0.0f);
            const float cosA = glm::dot(glm::normalize(d), dir);
            if (cosA < m.minDirectionCos) return false;
        }
    }
    if (m.useLight) {
        const glm::vec3 d = p - g.center;
        float light = 0.0f;
        if (glm::dot(d, d) > 1.0e-12f) {
            const glm::vec3 lightDir = params.environment.enabled
                ? params.environment.sampleLight(p)
                : glm::vec3(0.0f);
            const float ll = glm::length(lightDir);
            if (ll > 1.0e-6f) {
                light = 0.5f + 0.5f *
                    glm::dot(glm::normalize(d), lightDir / ll);
            }
        }
        if (light < m.minLight) return false;
    }
    if (m.useEnvironment) {
        if (params.environment.moisture < m.minMoisture ||
            params.environment.soilQuality < m.minSoil) {
            return false;
        }
    }
    if (m.useProcedural) {
        TreeNoiseParameters n = m.proceduralNoise;
        if (n.type == TreeNoiseType::None) n.type = TreeNoiseType::Perlin;
        const float v = noiseUnit(n, p);
        const bool pass = m.invertProcedural ? (v <= m.proceduralThreshold)
                                             : (v >= m.proceduralThreshold);
        if (!pass) return false;
    }
    return true;
}

glm::vec3 sampleVolumePoint(const TreeParameters& params, std::mt19937& rng,
                            bool shell) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const CrownGeometry g = crownGeometry(params);
    const float shellInner = 1.0f -
        std::clamp(params.crownShellThickness, 0.0f, 0.95f);
    for (int attempt = 0; attempt < 4096; ++attempt) {
        const float x = (unit(rng) * 2.0f - 1.0f) * g.rxz;
        const float y = (unit(rng) * 2.0f - 1.0f) * g.ry;
        const float z = (unit(rng) * 2.0f - 1.0f) * g.rz;
        const glm::vec3 p = g.center + glm::vec3(x, y, z);
        float radial = 0.0f;
        float yFrac = 0.0f;
        if (!insideEnvelope(params, p, &radial, &yFrac)) continue;
        if (shell) {
            const float metric = envelopeSampleMetric(params, p, true);
            if (metric < shellInner) continue;
        }
        if (params.crownDensityDistribution != 0.0f) {
            const float t = std::clamp((y + g.ry) / (2.0f * g.ry), 0.0f, 1.0f);
            const float weight = std::clamp(
                1.0f + params.crownDensityDistribution * (2.0f * t - 1.0f),
                0.0f, 1.0f);
            if (unit(rng) > weight) continue;
        }
        return p;
    }
    return g.center + glm::vec3(0.0f, g.ry * 0.5f, 0.0f);
}

std::vector<glm::vec3> sampleStrategy(const TreeParameters& params,
                                      AttractorDistribution distribution,
                                      int count, unsigned seed) {
    std::vector<glm::vec3> out;
    if (count <= 0) return out;
    const AttractorDistributionParameters& d = params.distributionParams;
    const CrownGeometry g = crownGeometry(params);
    std::mt19937 rng(streamSeed(seed, static_cast<unsigned>(distribution) + 1u));
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    switch (distribution) {
        case AttractorDistribution::Shell:
            out.reserve(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i)
                out.push_back(sampleVolumePoint(params, rng, true));
            return out;
        case AttractorDistribution::UniformRandom:
        case AttractorDistribution::Volume:
        case AttractorDistribution::BlueNoise:
        case AttractorDistribution::Perlin:
        case AttractorDistribution::Fbm:
        default:
            out.reserve(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i)
                out.push_back(sampleVolumePoint(params, rng, false));
            return out;
        case AttractorDistribution::Stratified: {
            const int cells = std::clamp(d.stratifiedCells, 1, 16);
            const glm::vec3 lo = g.center - glm::vec3(g.rxz, g.ry, g.rz);
            const glm::vec3 size(2.0f * g.rxz / cells,
                                 2.0f * g.ry / cells,
                                 2.0f * g.rz / cells);
            out.reserve(static_cast<std::size_t>(count));
            const int totalCells = cells * cells * cells;
            int index = 0;
            int attempts = 0;
            while (static_cast<int>(out.size()) < count &&
                   attempts < count * 32 + totalCells * 4) {
                ++attempts;
                const int cell = index % totalCells;
                ++index;
                const int cx = cell % cells;
                const int cy = (cell / cells) % cells;
                const int cz = cell / (cells * cells);
                const float jitter = std::clamp(d.stratifiedJitter, 0.0f, 1.0f);
                glm::vec3 local(static_cast<float>(cx),
                                static_cast<float>(cy),
                                static_cast<float>(cz));
                local.x += 0.5f + (unit(rng) - 0.5f) * jitter;
                local.y += 0.5f + (unit(rng) - 0.5f) * jitter;
                local.z += 0.5f + (unit(rng) - 0.5f) * jitter;
                const glm::vec3 p = lo + local * size;
                if (insideEnvelope(params, p)) out.push_back(p);
            }
            while (static_cast<int>(out.size()) < count)
                out.push_back(sampleVolumePoint(params, rng, false));
            return out;
        }
        case AttractorDistribution::Clustered: {
            const int clusters = std::clamp(d.clusterCount, 1, 256);
            std::vector<glm::vec3> centers;
            std::vector<float> radii;
            centers.reserve(static_cast<std::size_t>(clusters));
            radii.reserve(static_cast<std::size_t>(clusters));
            const float baseRadius = std::max(d.clusterRadius, 1.0e-4f);
            for (int c = 0; c < clusters; ++c) {
                centers.push_back(sampleVolumePoint(params, rng, false));
                const float variation = std::clamp(d.clusterVariation, 0.0f, 0.95f);
                const float r = baseRadius *
                    (1.0f + variation * (unit(rng) * 2.0f - 1.0f));
                radii.push_back(std::max(r, 1.0e-4f));
            }
            out.reserve(static_cast<std::size_t>(count));
            const float density = std::clamp(d.clusterDensity, 0.0f, 1.0f);
            int attempts = 0;
            while (static_cast<int>(out.size()) < count &&
                   attempts < count * 40 + clusters * 8) {
                ++attempts;
                // Weighted cluster selection: lower density clusters contribute
                // fewer points while preserving deterministic stream use.
                const int c = static_cast<int>(unit(rng) *
                                               static_cast<float>(clusters)) % clusters;
                if (unit(rng) > 0.25f + 0.75f * density) continue;
                const glm::vec3 dir =
                    glm::normalize(glm::vec3(unit(rng) * 2.0f - 1.0f,
                                             unit(rng) * 2.0f - 1.0f,
                                             unit(rng) * 2.0f - 1.0f) +
                                   glm::vec3(1.0e-5f));
                const float r = radii[static_cast<std::size_t>(c)] *
                                std::cbrt(unit(rng));
                const glm::vec3 p = centers[static_cast<std::size_t>(c)] + dir * r;
                if (insideEnvelope(params, p)) out.push_back(p);
            }
            while (static_cast<int>(out.size()) < count)
                out.push_back(sampleVolumePoint(params, rng, false));
            return out;
        }
        case AttractorDistribution::Hybrid: {
            struct Entry {
                AttractorDistribution distribution;
                float weight;
            };
            const std::array<Entry, 8> entries{{
                {AttractorDistribution::Volume, d.hybridVolume},
                {AttractorDistribution::Shell, d.hybridShell},
                {AttractorDistribution::UniformRandom, d.hybridUniformRandom},
                {AttractorDistribution::BlueNoise, d.hybridBlueNoise},
                {AttractorDistribution::Stratified, d.hybridStratified},
                {AttractorDistribution::Perlin, d.hybridPerlin},
                {AttractorDistribution::Fbm, d.hybridFbm},
                {AttractorDistribution::Clustered, d.hybridClustered},
            }};
            float totalWeight = 0.0f;
            for (const Entry& e : entries)
                totalWeight += std::max(e.weight, 0.0f);
            if (!(totalWeight > 1.0e-6f)) {
                return sampleStrategy(params, AttractorDistribution::Volume,
                                      count, seed);
            }
            int assigned = 0;
            for (std::size_t i = 0; i < entries.size(); ++i) {
                const float weight = std::max(entries[i].weight, 0.0f);
                if (weight <= 0.0f) continue;
                int part = static_cast<int>(std::floor(
                    static_cast<float>(count) * weight / totalWeight));
                if (i + 1 == entries.size()) part = count - assigned;
                if (part <= 0) continue;
                const auto sub = sampleStrategy(
                    params, entries[i].distribution, part,
                    streamSeed(seed, static_cast<unsigned>(200u + i)));
                out.insert(out.end(), sub.begin(), sub.end());
                assigned += part;
            }
            if (static_cast<int>(out.size()) < count) {
                const auto extra = sampleStrategy(
                    params, AttractorDistribution::Volume,
                    count - static_cast<int>(out.size()), seed);
                out.insert(out.end(), extra.begin(), extra.end());
            }
            return out;
        }
    }
}

} // namespace

float AttractorField::lateralFactor(CrownShape shape, float t) {
    switch (shape) {
        case CrownShape::Cylinder:
            return 1.0f;
        case CrownShape::Cone:
            return 1.0f - t;
        case CrownShape::InvertedCone:
            return t;
        case CrownShape::Teardrop:
            return std::pow(std::sin(kPi * t), 0.7f);
        case CrownShape::Umbrella:
            return std::pow(std::clamp(t, 0.0f, 1.0f), 0.45f);
        case CrownShape::Ellipsoid:
        case CrownShape::Sphere:
        case CrownShape::Fan:
        default: {
            const float d = 2.0f * t - 1.0f;
            return std::sqrt(std::max(0.0f, 1.0f - d * d));
        }
    }
}

glm::vec3 AttractorField::crownCenter(const TreeParameters& params) {
    glm::vec3 c(params.crownAsymmetry.x * params.crownRadiusXZ,
                params.crownCenterY,
                params.crownAsymmetry.y * params.crownRadiusXZ);
    if (params.crownVariation > 0.0f) {
        const std::uint64_t h = static_cast<std::uint64_t>(
            static_cast<std::uint32_t>(params.seed));
        const float ox = ((static_cast<float>((h * 2654435761ull) & 0xffffu) /
                              65535.0f) - 0.5f) * 2.0f;
        const float oz = ((static_cast<float>((h * 2246822519ull) & 0xffffu) /
                              65535.0f) - 0.5f) * 2.0f;
        const float amount = 0.08f * params.crownVariation * params.crownRadiusXZ;
        c.x += ox * amount;
        c.z += oz * amount;
    }
    return c;
}

float AttractorField::crownSurfaceMetric(const TreeParameters& params,
                                         const glm::vec3& p) {
    const glm::vec3 center = crownCenter(params);
    const glm::vec3 d = p - center;
    const float rxz = std::max(params.crownRadiusXZ, 1.0e-4f);
    const float ry = std::max(params.crownRadiusY, 1.0e-4f);
    const float fz = std::clamp(params.crownFlattenZ, 0.02f, 4.0f);
    if (params.crownShape == CrownShape::Box) {
        const float rz = std::max(rxz * fz, 1.0e-4f);
        return std::max({std::abs(d.x) / rxz, std::abs(d.y) / ry,
                         std::abs(d.z) / rz});
    }
    const float t = std::clamp((d.y + ry) / (2.0f * ry), 0.0f, 1.0f);
    const float theta = std::atan2(d.z, d.x);
    const float lateral = std::max(
        lateralFactor(params.crownShape, t) *
            envelopeVariationFactor(params, t, theta), 1.0e-4f);
    const float maxR = rxz * lateral;
    const float dz = d.z / fz;
    return std::max(std::sqrt(d.x * d.x + dz * dz) / maxR,
                    std::abs(d.y) / ry);
}

glm::vec3 AttractorField::crownOutwardDirection(const TreeParameters& params,
                                                const glm::vec3& p) {
    const glm::vec3 center = crownCenter(params);
    const glm::vec3 d = p - center;
    const float rxz = std::max(params.crownRadiusXZ, 1.0e-4f);
    const float ry = std::max(params.crownRadiusY, 1.0e-4f);
    const float rz = std::max(rxz * std::clamp(params.crownFlattenZ, 0.02f, 1.0f),
                              1.0e-4f);
    glm::vec3 n(d.x / (rxz * rxz), d.y / (ry * ry), d.z / (rz * rz));
    float len2 = glm::dot(n, n);
    if (len2 <= 1.0e-8f) {
        n = glm::vec3(p.x, 0.0f, p.z);
        len2 = glm::dot(n, n);
    }
    if (len2 <= 1.0e-8f) return glm::vec3(0.0f, 1.0f, 0.0f);
    return n / std::sqrt(len2);
}

void AttractorField::populate(const TreeParameters& params, unsigned seed) {
    points.clear();
    lastStats = Stats{};

    const int requested = std::max(1, params.attractorCount);
    const AttractorDistributionParameters& d = params.distributionParams;
    const AttractorMask& mask = d.mask;
    const bool legacyMask = mask.useCrownEnvelope && !mask.surfaceOnly &&
                            !mask.useHeight && !mask.useHorizontal &&
                            !mask.useDirection && !mask.useLight &&
                            !mask.useEnvironment && !mask.useProcedural;
    const bool legacyDisplacement = d.displacementAmplitude <= 0.0f ||
                                    d.displacementNoise.type == TreeNoiseType::None;
    const bool legacy = (params.crownDistribution == AttractorDistribution::Volume ||
                         params.crownDistribution == AttractorDistribution::Shell) &&
                        !d.densityModulationEnabled && !d.targetAcceptedCount &&
                        d.candidateBudget == 0 && legacyDisplacement &&
                        legacyMask && params.crownAsymmetry == glm::vec2(0.0f) &&
                        params.crownEnvelopeVariation <= 0.0f &&
                        params.crownVariation <= 0.0f &&
                        params.crownDensityDistribution == 0.0f;

    if (legacy) {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const int target = requested;
        points.reserve(static_cast<std::size_t>(target));
        const CrownGeometry g = crownGeometry(params);
        const bool box = params.crownShape == CrownShape::Box;
        const bool shell = params.crownDistribution == AttractorDistribution::Shell;
        const float shellInner = 1.0f -
            std::clamp(params.crownShellThickness, 0.0f, 0.95f);
        int attempts = target * 60;
        while (static_cast<int>(points.size()) < target && attempts-- > 0) {
            const float x = (unit(rng) * 2.0f - 1.0f) * g.rxz;
            const float y = (unit(rng) * 2.0f - 1.0f) * g.ry;
            const float z = (unit(rng) * 2.0f - 1.0f) * g.rz;
            float metric = 0.0f;
            if (box) {
                metric = std::max({std::abs(x) / g.rxz, std::abs(y) / g.ry,
                                   std::abs(z) / g.rz});
            } else {
                const float t = glm::clamp((y + g.ry) / (2.0f * g.ry), 0.0f, 1.0f);
                const float lateral = std::max(
                    lateralFactor(params.crownShape, t), 1e-3f);
                const float xr = x / (g.rxz * lateral);
                const float zr = z / (g.rz * lateral);
                const float radial2 = xr * xr + zr * zr;
                if (radial2 > 1.0f) continue;
                metric = std::max(std::sqrt(radial2), std::abs(y) / g.ry);
            }
            if (shell && metric < shellInner) continue;
            Attractor a;
            a.position = g.center + glm::vec3(x, y, z);
            a.nearest = 0;
            a.alive = true;
            points.push_back(a);
        }
        lastStats.requested = target;
        lastStats.candidates = target;
        lastStats.accepted = static_cast<int>(points.size());
        return;
    }

    const bool targetMode = d.targetAcceptedCount;
    const int target = targetMode
        ? std::max(1, d.targetAccepted > 0 ? d.targetAccepted : requested)
        : requested;
    const bool densityActive = densityStageEnabled(params);
    int rawBudget = d.candidateBudget > 0 ? d.candidateBudget
        : (targetMode ? std::max(target * 8, target + 200)
                      : (densityActive ? std::max(target * 3, target + 100)
                                       : target));
    rawBudget = std::max(rawBudget, target);
    const int maxCandidates = targetMode ? rawBudget : std::max(1, rawBudget);

    const bool shellDistribution =
        params.crownDistribution == AttractorDistribution::Shell;
    (void)shellDistribution;

    std::vector<glm::vec3> raw;
    if (params.crownDistribution == AttractorDistribution::Hybrid) {
        raw = sampleStrategy(params, params.crownDistribution, maxCandidates, seed);
    } else {
        raw = sampleStrategy(params, params.crownDistribution, maxCandidates, seed);
    }

    // Position displacement is independent from density acceptance.
    for (glm::vec3& p : raw) p = displacePoint(params, p);

    std::vector<float> rawWeights(raw.size(), 1.0f);
    if (densityActive) {
        float sum = 0.0f;
        for (std::size_t i = 0; i < raw.size(); ++i) {
            rawWeights[i] = rawDensityProbability(params, raw[i]);
            sum += rawWeights[i];
        }
        const float mean = raw.empty() ? 0.5f
                                       : sum / static_cast<float>(raw.size());
        lastStats.densityMean = mean;
        if (d.normalizeDensity && d.densityNormalizationStrength > 0.0f &&
            mean > 1.0e-5f) {
            // Normalize to the configured mean acceptance rather than the
            // target/raw ratio: target mode stops at the requested count while
            // fixed-budget mode accepts a comparable fraction for both weak
            // and strong fields.
            const float desired = std::clamp(0.5f + d.densityNoise.bias,
                                             0.01f, 0.99f);
            const float strength = std::clamp(d.densityNormalizationStrength,
                                              0.0f, 1.0f);
            for (float& w : rawWeights) {
                const float adjusted = std::clamp(
                    desired + (w - mean) * 1.0f, 0.0f, 1.0f);
                w = w + (adjusted - w) * strength;
            }
        }
    }

    const int separationSeed = static_cast<int>(seed);
    (void)separationSeed;
    const CrownGeometry g = crownGeometry(params);
    float minSeparation = d.minimumSeparation;
    if (d.deriveMinimumSeparation) {
        const float volume = std::max(
            4.0f / 3.0f * kPi * g.rxz * g.rxz * g.ry * g.flattenZ, 1.0e-4f);
        minSeparation = 0.55f * std::cbrt(volume / static_cast<float>(target));
    }
    TreeSpatialGrid blueGrid;
    if (params.crownDistribution == AttractorDistribution::BlueNoise) {
        const float pad = std::max(minSeparation * 2.0f, 0.05f);
        blueGrid.reset(g.center - glm::vec3(g.rxz + pad, g.ry + pad, g.rz + pad),
                       g.center + glm::vec3(g.rxz + pad, g.ry + pad, g.rz + pad),
                       std::max(minSeparation, 1.0e-4f));
    }
    std::vector<glm::vec3> acceptedPositions;
    acceptedPositions.reserve(static_cast<std::size_t>(target));
    std::mt19937 acceptRng(streamSeed(seed, 991u));
    std::uniform_real_distribution<float> acceptUnit(0.0f, 1.0f);

    int processed = 0;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const glm::vec3 p = raw[i];
        ++processed;
        if (passesMask(params, p)) {
            if (densityActive) {
                const float prob = std::clamp(rawWeights[i], 0.0f, 1.0f);
                if (acceptUnit(acceptRng) > prob) {
                    ++lastStats.rejectedByDensity;
                    continue;
                }
            }
            if (params.crownDistribution == AttractorDistribution::BlueNoise &&
                minSeparation > 0.0f) {
                if (blueGrid.hasWithin(p, minSeparation, acceptedPositions)) {
                    ++lastStats.rejectedBySeparation;
                    continue;
                }
            }
            Attractor a;
            a.position = p;
            a.nearest = 0;
            a.alive = true;
            points.push_back(a);
            if (params.crownDistribution == AttractorDistribution::BlueNoise) {
                const std::uint32_t idx =
                    static_cast<std::uint32_t>(acceptedPositions.size());
                acceptedPositions.push_back(p);
                blueGrid.insert(idx, p);
            }
            if (targetMode && static_cast<int>(points.size()) >= target) break;
            if (!targetMode && processed >= maxCandidates) break;
        } else {
            ++lastStats.rejectedByMask;
        }
    }
    lastStats.requested = target;
    lastStats.candidates = processed;
    lastStats.accepted = static_cast<int>(points.size());
    lastStats.clusters = params.crownDistribution == AttractorDistribution::Clustered
        ? std::clamp(d.clusterCount, 1, 256) : 0;
}

} // namespace tree
