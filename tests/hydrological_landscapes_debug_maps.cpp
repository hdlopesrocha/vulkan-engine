// Phase 13 dynamic hydrological landscape diagnostic map fixture: runs real
// synthetic-landscape evolution presets and writes 12 CPU channel maps
// (PPM), history/channel/lake/delta/sediment summary and manifest JSON.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"
#include "src/world/hydrology/HydrologyEvolutionDebugChannel.hpp"
#include "src/world/hydrology/HydrologyEvolutionDebugMap.hpp"
#include "src/world/hydrology/HydrologyEvolutionInput.hpp"
#include "src/world/hydrology/HydrologyEvolutionSimulator.hpp"
#include "src/world/hydrology/HydrologyLandscapePreset.hpp"

namespace {

class Terrain : public HeightFunction, public SignedDistanceFunction {
public:
    explicit Terrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override { return fn_(x, z); }
    float distance(const glm::vec3& p) const override {
        return p.y - getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }

private:
    std::function<float(float, float)> fn_;
};

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint32_t>& rgba) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    std::vector<std::uint8_t> rgb(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3u);
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        rgb[i * 3u] = static_cast<std::uint8_t>(rgba[i] & 0xffu);
        rgb[i * 3u + 1u] = static_cast<std::uint8_t>((rgba[i] >> 8u) & 0xffu);
        rgb[i * 3u + 2u] = static_cast<std::uint8_t>((rgba[i] >> 16u) & 0xffu);
    }
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

const char* channelStem(HydrologyEvolutionDebugChannel channel) {
    switch (channel) {
        case HydrologyEvolutionDebugChannel::RiverDischarge:
            return "river_discharge";
        case HydrologyEvolutionDebugChannel::ChannelMigration:
            return "channel_migration";
        case HydrologyEvolutionDebugChannel::FloodExtent:
            return "flood_extent";
        case HydrologyEvolutionDebugChannel::SedimentConcentration:
            return "sediment_concentration";
        case HydrologyEvolutionDebugChannel::Deposition:
            return "deposition";
        case HydrologyEvolutionDebugChannel::Erosion: return "erosion";
        case HydrologyEvolutionDebugChannel::Groundwater: return "groundwater";
        case HydrologyEvolutionDebugChannel::LakeDepth: return "lake_depth";
        case HydrologyEvolutionDebugChannel::DeltaEvolution:
            return "delta_evolution";
        case HydrologyEvolutionDebugChannel::Wetlands: return "wetlands";
        case HydrologyEvolutionDebugChannel::Waterfalls: return "waterfalls";
        case HydrologyEvolutionDebugChannel::AlluvialProvenance:
            return "alluvial_provenance";
        default: return "unknown";
    }
}

float meanderHeight(float x, float z) {
    const float cx = 65.0f * std::sin(z * 0.035f);
    return 200.0f + 0.42f * std::abs(x - cx) - 0.045f * z +
           2.5f * std::sin(z * 0.06f);
}
float cliffHeight(float x, float z) {
    const float step = z < 0.0f ? 95.0f : 0.0f;
    const float ramp = (z >= -16.0f && z < 16.0f)
        ? 95.0f * (0.5f - 0.5f * std::sin(z / 16.0f * 1.5707963f))
        : step;
    return 20.0f + 0.05f * (z + 256.0f) + ramp + 0.25f * std::abs(x);
}
float bowlHeight(float x, float z) {
    const float r2 = x * x + z * z;
    return 180.0f - 110.0f * std::exp(-r2 / (2.0f * 130.0f * 130.0f));
}
float coastalHeight(float x, float z) {
    const float along = std::clamp((z + 256.0f) / 512.0f, 0.0f, 1.0f);
    return 150.0f * (1.0f - along) - 12.0f + 0.22f * std::abs(x) -
           0.03f * z;
}

} // namespace

int main(int argc, char** argv) {
    std::string presetKey = "meandering-plain";
    std::string outputDirectory;
    int size = 384;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--preset" && i + 1 < argc)
            presetKey = argv[++i];
        else if (arg == "--output" && i + 1 < argc)
            outputDirectory = argv[++i];
        else if (arg == "--size" && i + 1 < argc)
            size = std::atoi(argv[++i]);
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: hydrological_landscapes_debug_maps --output DIR "
                     "[--preset KEY] [--size N]\n";
        return 2;
    }
    size = std::clamp(size, 64, 1024);
    std::filesystem::create_directories(outputDirectory);
    const HydrologyLandscapePreset preset =
        hydrologyLandscapePresetFromKey(presetKey.c_str());
    std::function<float(float, float)> fn = meanderHeight;
    if (preset == HydrologyLandscapePreset::MountainValley ||
        preset == HydrologyLandscapePreset::AridCanyon) {
        fn = cliffHeight;
    } else if (preset == HydrologyLandscapePreset::SedimentaryBasin) {
        fn = bowlHeight;
    } else if (preset == HydrologyLandscapePreset::RiverDelta ||
               preset == HydrologyLandscapePreset::CoastalShelf) {
        fn = coastalHeight;
    }
    auto terrain = std::make_shared<Terrain>(fn);
    const BoundingBox bounds(glm::vec3(-256.0f, -128.0f, -256.0f),
                             glm::vec3(256.0f, 800.0f, 256.0f));
    HydrologyEvolutionConfig config;
    applyHydrologyLandscapePreset(config, preset);
    config.enabled = true;
    config.seed = 0x51A7F00Du;
    config.resolutionMeters = 16.0f;
    config.channelSampleSpacingMeters = 8.0f;
    config.simulationYears = 200.0;
    config.timeStepYears = 25.0;
    config.maxSteps = 8;
    config.sanitize();
    HydrologyEvolutionInput input;
    input.waterLevelMeters = 0.0f;
    input.hydrologyConfig.enabled = true;
    input.hydrologyConfig.resolutionMeters = 16.0f;
    input.hydrologyConfig.minChannelContributingAreaMeters2 = 1800.0f;
    input.hydrologyConfig.headwaterThreshold = 0.2f;
    input.hydrologyConfig.lakeSensitivity = 0.7f;
    input.hydrologyConfig.wetlandSensitivity = 0.7f;
    input.hydrologyConfig.sanitize();
    input.environmentConfig.enabled = true;
    input.environmentConfig.sampleStepMeters = 8.0f;
    input.environmentConfig.cacheCapacity = 256u;
    input.erosionConfig.enabled = true;
    input.erosionConfig.resolutionMeters = 16.0f;
    input.erosionConfig.iterations = 1;
    input.erosionConfig.sanitize();
    input.climateConfig.precipitationMmPerYear = 1100.0f;
    input.climateConfig.sanitize();

    HydrologyEvolutionSimulator simulator;
    const auto start = std::chrono::steady_clock::now();
    if (!simulator.initialize(config, terrain, bounds, input) ||
        !simulator.simulate()) {
        std::cerr << "simulation failed: " << simulator.lastError() << "\n";
        return 1;
    }
    const double simulationMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start)
        .count();
    HydrologyEvolutionResult result = simulator.result();
    if (!result.valid || !result.field) {
        std::cerr << "invalid result\n";
        return 1;
    }
    const HydrologyEvolutionField& field = *result.field;
    const int channels = static_cast<int>(kHydrologyEvolutionDebugChannelCount);
    std::ostringstream manifest;
    manifest << "{\n  \"preset\": \"" << hydrologyLandscapePresetName(preset)
             << "\",\n  \"presetKey\": \"" << hydrologyLandscapePresetKey(preset)
             << "\",\n  \"mapSize\": " << size
             << ",\n  \"resolutionMeters\": " << config.resolutionMeters
             << ",\n  \"simulationMs\": " << simulationMs
             << ",\n  \"stateMemoryBytes\": " << field.memoryBytes()
             << ",\n  \"steps\": " << result.completedSteps
             << ",\n  \"channels\": " << field.channels().size()
             << ",\n  \"lakes\": " << field.lakes().size()
             << ",\n  \"deltas\": " << field.deltas().size()
             << ",\n  \"waterfalls\": " << field.waterfalls().size()
             << ",\n  \"erodedVolumeMeters3\": "
             << field.sedimentBudget().erodedVolumeMeters3
             << ",\n  \"depositedVolumeMeters3\": "
             << field.sedimentBudget().depositedVolumeMeters3
             << ",\n  \"balanceErrorMeters3\": "
             << field.sedimentBudget().balanceErrorMeters3
             << ",\n  \"mapChannels\": [\n";
    std::ofstream summary(outputDirectory + "/summary.json");
    for (int c = 0; c < channels; ++c) {
        const auto channel =
            static_cast<HydrologyEvolutionDebugChannel>(c);
        std::vector<std::uint32_t> pixels;
        const bool ok = HydrologyEvolutionDebugMap::render(
            field, channel, size, pixels);
        std::size_t nonzero = 0u;
        for (std::uint32_t pixel : pixels)
            if ((pixel & 0x00ffffffu) != 0u) ++nonzero;
        const std::string stem = channelStem(channel);
        if (ok) writePpm(outputDirectory + "/" + stem + ".ppm", size, size,
                         pixels);
        manifest << "    {\"channel\": \"" << stem << "\", \"name\": \""
                 << hydrologyEvolutionDebugChannelName(channel)
                 << "\", \"ok\": " << (ok ? "true" : "false")
                 << ", \"nonzeroPixels\": " << nonzero << "}"
                 << (c + 1 < channels ? "," : "") << "\n";
        summary << stem << " " << (ok ? 1 : 0) << " " << nonzero << " "
                << pixels.size() << "\n";
    }
    manifest << "  ],\n  \"history\": [\n";
    for (std::size_t i = 0; i < field.history().size(); ++i) {
        const HydrologyEvolutionHistoryEntry& h = field.history()[i];
        manifest << "    {\"step\": " << h.step
                 << ", \"timeYears\": " << h.timeYears
                 << ", \"floodAreaSquareMeters\": "
                 << h.floodAreaSquareMeters
                 << ", \"wetlandAreaSquareMeters\": "
                 << h.wetlandAreaSquareMeters
                 << ", \"deltaAreaSquareMeters\": "
                 << h.deltaAreaSquareMeters
                 << ", \"lakeAreaSquareMeters\": "
                 << h.lakeAreaSquareMeters
                 << ", \"maxMigrationMeters\": "
                 << h.maxChannelMigrationMeters
                 << ", \"activeWaterfalls\": " << h.activeWaterfallCount
                 << "}" << (i + 1 < field.history().size() ? "," : "")
                 << "\n";
    }
    manifest << "  ]\n}\n";
    std::ofstream manifestOut(outputDirectory + "/manifest.json");
    manifestOut << manifest.str();
    std::cout << "preset=" << hydrologyLandscapePresetName(preset)
              << " channels=" << channels << " size=" << size
              << " simulationMs=" << simulationMs
              << " network=" << field.channels().size()
              << " lakes=" << field.lakes().size()
              << " deltas=" << field.deltas().size()
              << " waterfalls=" << field.waterfalls().size() << "\n";
    return 0;
}
