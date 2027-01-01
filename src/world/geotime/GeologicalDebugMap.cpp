#include "src/world/geotime/GeologicalDebugMap.hpp"

#include <algorithm>
#include <cmath>

namespace {
std::uint32_t pack(float r, float g, float b) {
    auto c = [](float value) {
        return static_cast<std::uint32_t>(
            std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return c(r) | (c(g) << 8u) | (c(b) << 16u) | (0xff000000u);
}

std::uint32_t heat(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return pack(std::min(1.0f, t * 2.0f),
                std::min(1.0f, std::abs(t - 0.5f) * 2.0f),
                std::min(1.0f, (1.0f - t) * 2.0f));
}

std::uint32_t materialColor(GeologicalDepositType type) {
    switch (type) {
        case GeologicalDepositType::InitialSubstrate: return pack(0.42f, 0.36f, 0.30f);
        case GeologicalDepositType::Sedimentary: return pack(0.72f, 0.58f, 0.36f);
        case GeologicalDepositType::Alluvial: return pack(0.68f, 0.60f, 0.42f);
        case GeologicalDepositType::Sand: return pack(0.86f, 0.76f, 0.48f);
        case GeologicalDepositType::Gravel: return pack(0.55f, 0.53f, 0.48f);
        case GeologicalDepositType::Volcanic: return pack(0.30f, 0.25f, 0.28f);
        case GeologicalDepositType::GlacialTill: return pack(0.55f, 0.59f, 0.62f);
        case GeologicalDepositType::CoastalSediment: return pack(0.75f, 0.69f, 0.50f);
        case GeologicalDepositType::Weathered: return pack(0.42f, 0.50f, 0.30f);
        default: return pack(0.5f, 0.5f, 0.5f);
    }
}
std::uint32_t rockColor(GeologicalRockType type) {
    switch (type) {
        case GeologicalRockType::Granite: return pack(0.72f, 0.48f, 0.42f);
        case GeologicalRockType::Limestone: return pack(0.80f, 0.78f, 0.68f);
        case GeologicalRockType::Sandstone: return pack(0.78f, 0.62f, 0.36f);
        case GeologicalRockType::Shale: return pack(0.34f, 0.38f, 0.36f);
        case GeologicalRockType::Basalt: return pack(0.22f, 0.22f, 0.26f);
        case GeologicalRockType::Metamorphic: return pack(0.48f, 0.46f, 0.58f);
        case GeologicalRockType::UnconsolidatedSediment:
            return pack(0.84f, 0.74f, 0.50f);
        default: return pack(0.5f, 0.5f, 0.5f);
    }
}
} // namespace

bool GeologicalDebugMap::render(const GeologicalState& state,
                                GeologicalDebugChannel channel, int resolution,
                                std::vector<std::uint32_t>& rgbaPixels) {
    rgbaPixels.clear();
    if (!state.valid()) return false;
    const int size = std::clamp(resolution, 8, 1024);
    const glm::vec3 mn = state.bounds().getMin();
    const glm::vec3 mx = state.bounds().getMax();
    const float width = mx.x - mn.x;
    const float depth = mx.z - mn.z;
    rgbaPixels.resize(static_cast<std::size_t>(size) *
                      static_cast<std::size_t>(size));
    for (int row = 0; row < size; ++row) {
        const float v = (static_cast<float>(row) + 0.5f) /
                        static_cast<float>(size);
        const float z = mn.z + depth * v;
        for (int col = 0; col < size; ++col) {
            const float u = (static_cast<float>(col) + 0.5f) /
                            static_cast<float>(size);
            const float x = mn.x + width * u;
            GeologicalSample sample;
            std::uint32_t color = pack(0.04f, 0.05f, 0.06f);
            if (state.sample(x, z, sample) && sample.valid) {
                const float hNorm = std::clamp(
                    (sample.elevationMeters - mn.y) / std::max(mx.y - mn.y, 1.0f),
                    0.0f, 1.0f);
                switch (channel) {
                    case GeologicalDebugChannel::Elevation:
                        color = heat(hNorm);
                        break;
                    case GeologicalDebugChannel::TectonicUplift:
                        color = heat(std::clamp(
                            sample.tectonicUpliftMeters / 1200.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::TectonicSubsidence:
                        color = heat(std::clamp(
                            sample.tectonicSubsidenceMeters / 800.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::Folding:
                        color = heat(std::clamp(
                            (sample.foldingMeters + 300.0f) / 600.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::Faulting:
                        color = heat(sample.fractureIntensity);
                        break;
                    case GeologicalDebugChannel::ErosionDepth:
                        color = heat(std::clamp(
                            sample.erosionDepthMeters / 40.0f, 0.0f, 1.0f));
                        break;
                    case GeologicalDebugChannel::DepositionThickness:
                        color = heat(std::clamp(
                            sample.depositionHeightMeters / 60.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::SedimentThickness:
                        color = heat(std::clamp(
                            sample.sedimentThicknessMeters / 240.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::Weathering:
                        color = heat(std::clamp(
                            sample.weatheringDepthMeters / 4.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::StrataAge: {
                        GeologicalColumnSample column;
                        float age = 0.0f;
                        if (state.sampleColumn(x, z, column, 64.0f) &&
                            !column.layers.empty()) {
                            age = static_cast<float>(
                                std::clamp(column.layers.front().depositionAgeMa,
                                           0.0, 60.0));
                        }
                        color = heat(age / 60.0f);
                        break;
                    }
                    case GeologicalDebugChannel::SurfaceMaterial:
                        color = materialColor(sample.surfaceDeposit);
                        break;
                    case GeologicalDebugChannel::GlacierExtent:
                        color = heat(sample.glacierExtent);
                        break;
                    case GeologicalDebugChannel::GlacierThickness:
                        color = heat(std::clamp(
                            sample.glacierThicknessMeters / 180.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::CoastalErosion:
                        color = heat(std::clamp(
                            sample.coastalErosionMeters / 12.0f, 0.0f, 1.0f));
                        break;
                    case GeologicalDebugChannel::CoastalDeposition:
                        color = heat(std::clamp(
                            sample.coastalDepositionMeters / 12.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::VolcanicDeposit:
                        color = heat(std::clamp(
                            sample.volcanicThicknessMeters / 120.0f, 0.0f,
                            1.0f));
                        break;
                    case GeologicalDebugChannel::SeaLevelShoreline:
                        if (sample.flooded) {
                            const float depthN = std::clamp(
                                sample.waterDepthMeters /
                                    std::max(state.seaLevelMeters() - mn.y,
                                             1.0f),
                                0.0f, 1.0f);
                            color = pack(0.08f, 0.25f + 0.3f * (1.0f - depthN),
                                         0.55f);
                        } else {
                            const float coast = std::exp(
                                -std::abs(sample.elevationMeters -
                                          sample.seaLevelMeters) /
                                180.0f);
                            color = pack(0.55f + 0.4f * coast,
                                         0.55f + 0.3f * coast,
                                         0.40f);
                        }
                        break;
                    case GeologicalDebugChannel::Resistance:
                        color = heat(sample.geologicalResistance);
                        break;
                    case GeologicalDebugChannel::BedrockRockType:
                        color = rockColor(sample.surfaceRockProperties.rockType);
                        break;
                    case GeologicalDebugChannel::Porosity:
                        color = heat(sample.surfaceRockProperties.porosity);
                        break;
                    case GeologicalDebugChannel::Permeability:
                        color = heat(sample.surfaceRockProperties.permeability);
                        break;
                    case GeologicalDebugChannel::WeatheringSusceptibility:
                        color = heat(sample.surfaceRockProperties
                                         .weatheringSusceptibility);
                        break;
                    case GeologicalDebugChannel::RiverIncision:
                        color = heat(std::clamp(
                            sample.riverIncisionMeters / 32.0f, 0.0f, 1.0f));
                        break;
                    case GeologicalDebugChannel::SoilDepth:
                        color = heat(std::clamp(
                            sample.soilDepthMeters / 6.0f, 0.0f, 1.0f));
                        break;
                    case GeologicalDebugChannel::Drainage:
                        color = heat(sample.surfaceRockProperties.drainage);
                        break;
                    default:
                        break;
                }
                // Actual surface grid overlay for material/sea-level channels
                // keeps the map informative even where values are nearly flat.
                if (channel == GeologicalDebugChannel::SurfaceMaterial ||
                    channel == GeologicalDebugChannel::SeaLevelShoreline) {
                    if (sample.flooded &&
                        channel == GeologicalDebugChannel::SurfaceMaterial) {
                        color = pack(0.08f, 0.22f, 0.42f);
                    }
                }
                (void)hNorm;
            }
            rgbaPixels[static_cast<std::size_t>(row) *
                           static_cast<std::size_t>(size) +
                       static_cast<std::size_t>(col)] = color;
        }
    }
    return true;
}
