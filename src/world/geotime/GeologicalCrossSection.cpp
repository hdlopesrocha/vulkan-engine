#include "src/world/geotime/GeologicalCrossSection.hpp"

#include <algorithm>
#include <cmath>

namespace {
std::uint32_t packRgba(float r, float g, float b, float a = 1.0f) {
    auto channel = [](float value) {
        return static_cast<std::uint32_t>(
            std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return channel(r) | (channel(g) << 8u) | (channel(b) << 16u) |
           (channel(a) << 24u);
}

void depositColor(GeologicalDepositType type, float shade, float& r, float& g,
                  float& b) {
    switch (type) {
        case GeologicalDepositType::InitialSubstrate:
            r = 0.42f; g = 0.36f; b = 0.30f; break;
        case GeologicalDepositType::Sedimentary:
            r = 0.72f; g = 0.58f; b = 0.36f; break;
        case GeologicalDepositType::Alluvial:
            r = 0.68f; g = 0.60f; b = 0.42f; break;
        case GeologicalDepositType::Sand:
            r = 0.86f; g = 0.76f; b = 0.48f; break;
        case GeologicalDepositType::Gravel:
            r = 0.55f; g = 0.53f; b = 0.48f; break;
        case GeologicalDepositType::Volcanic:
            r = 0.30f; g = 0.25f; b = 0.28f; break;
        case GeologicalDepositType::GlacialTill:
            r = 0.55f; g = 0.59f; b = 0.62f; break;
        case GeologicalDepositType::CoastalSediment:
            r = 0.75f; g = 0.69f; b = 0.50f; break;
        case GeologicalDepositType::Weathered:
            r = 0.42f; g = 0.50f; b = 0.30f; break;
        default:
            r = 0.5f; g = 0.5f; b = 0.5f; break;
    }
    r = std::clamp(r * shade, 0.0f, 1.0f);
    g = std::clamp(g * shade, 0.0f, 1.0f);
    b = std::clamp(b * shade, 0.0f, 1.0f);
}
} // namespace

void GeologicalCrossSectionSettings::sanitize() {
    auto finite = [](float value, float fallback) {
        return std::isfinite(value) ? value : fallback;
    };
    startX = std::clamp(finite(startX, -3200.0f), -65536.0f, 65536.0f);
    startZ = std::clamp(finite(startZ, 0.0f), -65536.0f, 65536.0f);
    endX = std::clamp(finite(endX, 3200.0f), -65536.0f, 65536.0f);
    endZ = std::clamp(finite(endZ, 0.0f), -65536.0f, 65536.0f);
    minElevationMeters =
        std::clamp(finite(minElevationMeters, 0.0f), -65536.0f, 65536.0f);
    maxElevationMeters =
        std::clamp(finite(maxElevationMeters, 0.0f), -65536.0f, 65536.0f);
    widthPixels = std::clamp(widthPixels, 16, 2048);
    heightPixels = std::clamp(heightPixels, 16, 2048);
}

bool GeologicalCrossSection::render(
    const GeologicalState& state,
    const GeologicalCrossSectionSettings& settings,
    std::vector<std::uint32_t>& rgbaPixels) {
    rgbaPixels.clear();
    if (!state.valid()) return false;
    GeologicalCrossSectionSettings s = settings;
    s.sanitize();
    const glm::vec3 mn = state.bounds().getMin();
    const glm::vec3 mx = state.bounds().getMax();
    float minY = s.minElevationMeters;
    float maxY = s.maxElevationMeters;
    if (!(maxY > minY)) {
        minY = mn.y;
        maxY = mx.y;
    }
    if (!(maxY > minY + 1.0e-3f)) return false;
    const std::size_t pixelCount =
        static_cast<std::size_t>(s.widthPixels) *
        static_cast<std::size_t>(s.heightPixels);
    rgbaPixels.assign(pixelCount, packRgba(0.08f, 0.09f, 0.11f));

    const double lineDx = static_cast<double>(s.endX) - s.startX;
    const double lineDz = static_cast<double>(s.endZ) - s.startZ;
    const double lineLength = std::sqrt(lineDx * lineDx + lineDz * lineDz);
    if (!(lineLength > 1.0e-3)) return false;

    for (int py = 0; py < s.heightPixels; ++py) {
        const float v = 1.0f - (static_cast<float>(py) + 0.5f) /
                                  static_cast<float>(s.heightPixels);
        const float elevation = minY + (maxY - minY) * v;
        for (int px = 0; px < s.widthPixels; ++px) {
            const float u = (static_cast<float>(px) + 0.5f) /
                            static_cast<float>(s.widthPixels);
            const float x = static_cast<float>(s.startX + lineDx * u);
            const float z = static_cast<float>(s.startZ + lineDz * u);
            GeologicalSample surface;
            if (!state.sample(x, z, surface) || !surface.valid) continue;
            float r = 0.08f, g = 0.09f, b = 0.11f;
            bool water = false;
            const bool belowSurface = elevation <= surface.elevationMeters;
            if (belowSurface) {
                GeologicalLayerSample layer;
                if (state.sampleAtElevation(x, z, elevation, layer)) {
                    const float age = static_cast<float>(
                        std::clamp(layer.depositionAgeMa, 0.0, 100.0));
                    const float ageShade = 0.72f + 0.28f *
                        std::fmod(age * 0.37f, 1.0f);
                    const float depthShade =
                        0.82f + 0.18f *
                                    std::clamp((elevation - minY) /
                                                   (maxY - minY),
                                               0.0f, 1.0f);
                    depositColor(layer.depositType,
                                 ageShade * depthShade, r, g, b);
                    if (!layer.exposedAtSurface) {
                        r *= 0.92f; g *= 0.92f; b *= 0.92f;
                    }
                }
                const float fracture = state.fractureIntensityAt(x, z);
                if (s.showStructures && fracture > 0.58f) {
                    const float blend = (fracture - 0.58f) * 1.8f;
                    r = r * (1.0f - blend) + 0.62f * blend;
                    g = g * (1.0f - blend) + 0.18f * blend;
                    b = b * (1.0f - blend) + 0.16f * blend;
                }
            } else {
                // Water fills between surface and actual simulated sea level.
                if (s.showWater &&
                    elevation <= surface.seaLevelMeters &&
                    surface.seaLevelMeters > surface.elevationMeters) {
                    water = true;
                    r = 0.12f; g = 0.28f; b = 0.45f;
                } else {
                    r = 0.08f; g = 0.09f; b = 0.11f;
                }
            }
            if (s.showSurfaceLine &&
                std::abs(elevation - surface.elevationMeters) <=
                    (maxY - minY) /
                        static_cast<float>(s.heightPixels) * 1.4f) {
                r = 0.95f; g = 0.93f; b = 0.82f;
            }
            rgbaPixels[static_cast<std::size_t>(py) *
                           static_cast<std::size_t>(s.widthPixels) +
                       static_cast<std::size_t>(px)] =
                packRgba(r, g, b);
            (void)water;
            (void)mn;
        }
    }
    return true;
}

bool GeologicalCrossSection::sampleColumn(
    const GeologicalState& state, float x, float z,
    GeologicalColumnSample& out) {
    return state.sampleColumn(x, z, out, 512.0f);
}
