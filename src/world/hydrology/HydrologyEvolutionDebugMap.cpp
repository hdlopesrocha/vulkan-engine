#include "src/world/hydrology/HydrologyEvolutionDebugMap.hpp"

#include <algorithm>
#include <cmath>

namespace {
std::uint32_t pack(float r, float g, float b) {
    auto c = [](float value) {
        return static_cast<std::uint32_t>(
            std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return c(r) | (c(g) << 8u) | (c(b) << 16u) | 0xff000000u;
}
std::uint32_t heat(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return pack(std::min(1.0f, t * 2.0f),
                std::min(1.0f, std::abs(t - 0.5f) * 2.0f),
                std::min(1.0f, (1.0f - t) * 2.0f));
}
std::uint32_t provenanceColor(GeologicalClass value) {
    switch (value) {
        case GeologicalClass::ExposedRock: return pack(0.55f, 0.55f, 0.60f);
        case GeologicalClass::Sedimentary: return pack(0.72f, 0.58f, 0.36f);
        case GeologicalClass::Soil: return pack(0.42f, 0.50f, 0.30f);
        case GeologicalClass::Sand: return pack(0.86f, 0.76f, 0.48f);
        case GeologicalClass::Gravel: return pack(0.55f, 0.53f, 0.48f);
        case GeologicalClass::AlluvialDeposit: return pack(0.68f, 0.60f, 0.42f);
        default: return pack(0.35f, 0.38f, 0.42f);
    }
}
} // namespace

bool HydrologyEvolutionDebugMap::render(
    const HydrologyEvolutionField& field,
    HydrologyEvolutionDebugChannel channel, int resolution,
    std::vector<std::uint32_t>& rgbaPixels) {
    rgbaPixels.clear();
    if (!field.valid()) return false;
    const int size = std::clamp(resolution, 8, 1024);
    const glm::vec3 mn = field.bounds().getMin();
    const glm::vec3 mx = field.bounds().getMax();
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
            HydrologyEvolutionSample s;
            std::uint32_t color = pack(0.04f, 0.05f, 0.06f);
            if (field.sample(x, z, s) && s.valid) {
                switch (channel) {
                    case HydrologyEvolutionDebugChannel::RiverDischarge:
                        color = s.channel
                            ? heat(std::clamp(s.dischargeProxy / 5.0f, 0.0f,
                                              1.0f))
                            : s.floodplain
                                  ? pack(0.20f, 0.28f, 0.38f)
                                  : pack(0.08f, 0.10f, 0.12f);
                        break;
                    case HydrologyEvolutionDebugChannel::ChannelMigration:
                        color = heat(std::clamp(
                            s.channelMigrationMeters /
                                std::max(field.cellStepMeters() * 2.0f, 1.0f),
                            0.0f, 1.0f));
                        if (s.channel) color = pack(0.15f, 0.45f, 0.85f);
                        break;
                    case HydrologyEvolutionDebugChannel::FloodExtent:
                        color = s.floodExtent > 0.01f
                            ? heat(std::clamp(s.floodDepthMeters / 3.0f,
                                              0.0f, 1.0f))
                            : pack(0.10f, 0.12f, 0.10f);
                        if (s.channel) color = pack(0.05f, 0.25f, 0.85f);
                        break;
                    case HydrologyEvolutionDebugChannel::SedimentConcentration:
                        color = s.sedimentConcentration > 0.001f
                            ? heat(std::clamp(s.sedimentConcentration /
                                                  2.0f, 0.0f, 1.0f))
                            : pack(0.08f, 0.09f, 0.10f);
                        break;
                    case HydrologyEvolutionDebugChannel::Deposition:
                        color = heat(std::clamp(
                            s.depositionHeightMeters / 4.0f, 0.0f, 1.0f));
                        break;
                    case HydrologyEvolutionDebugChannel::Erosion:
                        color = heat(std::clamp(
                            s.erosionDepthMeters / 4.0f, 0.0f, 1.0f));
                        break;
                    case HydrologyEvolutionDebugChannel::Groundwater:
                        if (s.saturatedSoil > 0.45f)
                            color = pack(0.10f, 0.35f, 0.72f);
                        else
                            color = heat(1.0f - std::clamp(
                                s.groundwaterDepthMeters /
                                    std::max(field.cellStepMeters() * 1.5f,
                                             1.0f),
                                0.0f, 1.0f));
                        break;
                    case HydrologyEvolutionDebugChannel::LakeDepth:
                        color = s.lakeDepthMeters > 0.01f
                            ? pack(0.08f, 0.25f + 0.35f *
                                              std::clamp(s.lakeDepthMeters /
                                                             8.0f,
                                                         0.0f, 1.0f),
                                   0.72f)
                            : pack(0.07f, 0.09f, 0.11f);
                        break;
                    case HydrologyEvolutionDebugChannel::DeltaEvolution:
                        color = s.delta
                            ? heat(std::clamp(s.deltaThicknessMeters / 3.0f,
                                              0.0f, 1.0f))
                            : s.channel
                                  ? pack(0.20f, 0.55f, 0.80f)
                                  : pack(0.07f, 0.09f, 0.11f);
                        if (s.delta) {
                            // Highlight active prograding lobe rims.
                            color = pack(0.55f + 0.35f *
                                                     std::clamp(
                                                         s.deltaProgradationMeters /
                                                             10.0f,
                                                         0.0f, 1.0f),
                                         0.62f, 0.30f);
                        }
                        break;
                    case HydrologyEvolutionDebugChannel::Wetlands:
                        color = s.wetland
                            ? pack(0.12f, 0.48f + 0.30f *
                                              s.wetlandSuitability,
                                   0.28f)
                            : heat(s.wetlandSuitability);
                        break;
                    case HydrologyEvolutionDebugChannel::Waterfalls:
                        color = s.waterfall
                            ? pack(0.90f, 0.92f, 0.98f)
                            : (s.channel ? pack(0.20f, 0.34f, 0.55f)
                                         : pack(0.07f, 0.09f, 0.11f));
                        break;
                    case HydrologyEvolutionDebugChannel::AlluvialProvenance:
                        color = s.alluvialThicknessMeters > 0.02f
                            ? provenanceColor(s.provenanceClass)
                            : pack(0.09f, 0.10f, 0.12f);
                        if (s.channel) color = pack(0.18f, 0.42f, 0.68f);
                        break;
                    default:
                        break;
                }
            }
            rgbaPixels[static_cast<std::size_t>(row) *
                           static_cast<std::size_t>(size) +
                       static_cast<std::size_t>(col)] = color;
        }
    }
    return true;
}
