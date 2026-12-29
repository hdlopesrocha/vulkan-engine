// Phase 12 geological time diagnostic map/cross-section fixture. Runs a real
// preset timeline and writes all 18 geological debug channels as PPM maps, a
// vertical cross-section PPM, cross-section JSON (actual columns/layers),
// manifest and summary JSON under --output.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/world/geotime/GeologicalCrossSection.hpp"
#include "src/world/geotime/GeologicalDebugChannel.hpp"
#include "src/world/geotime/GeologicalDebugMap.hpp"
#include "src/world/geotime/GeologicalPreset.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"

namespace {

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint32_t>& rgba) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    std::vector<std::uint8_t> rgb(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3u);
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        rgb[i * 3u + 0u] = static_cast<std::uint8_t>(rgba[i] & 0xffu);
        rgb[i * 3u + 1u] = static_cast<std::uint8_t>((rgba[i] >> 8u) & 0xffu);
        rgb[i * 3u + 2u] = static_cast<std::uint8_t>((rgba[i] >> 16u) & 0xffu);
    }
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

const char* channelStem(GeologicalDebugChannel channel) {
    switch (channel) {
        case GeologicalDebugChannel::Elevation: return "elevation";
        case GeologicalDebugChannel::TectonicUplift: return "tectonic_uplift";
        case GeologicalDebugChannel::TectonicSubsidence:
            return "tectonic_subsidence";
        case GeologicalDebugChannel::Folding: return "folding";
        case GeologicalDebugChannel::Faulting: return "faulting";
        case GeologicalDebugChannel::ErosionDepth: return "erosion_depth";
        case GeologicalDebugChannel::DepositionThickness:
            return "deposition_thickness";
        case GeologicalDebugChannel::SedimentThickness:
            return "sediment_thickness";
        case GeologicalDebugChannel::Weathering: return "weathering";
        case GeologicalDebugChannel::StrataAge: return "strata_age";
        case GeologicalDebugChannel::SurfaceMaterial: return "surface_material";
        case GeologicalDebugChannel::GlacierExtent: return "glacier_extent";
        case GeologicalDebugChannel::GlacierThickness:
            return "glacier_thickness";
        case GeologicalDebugChannel::CoastalErosion: return "coastal_erosion";
        case GeologicalDebugChannel::CoastalDeposition:
            return "coastal_deposition";
        case GeologicalDebugChannel::VolcanicDeposit: return "volcanic_deposit";
        case GeologicalDebugChannel::SeaLevelShoreline:
            return "sea_level_shoreline";
        case GeologicalDebugChannel::Resistance: return "resistance";
        default: return "unknown";
    }
}

class DebugTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 380.0f + 820.0f * std::sin(x * 0.0007f) *
                            std::cos(z * 0.0008f) +
               260.0f * std::sin((x + z) * 0.0012f) +
               160.0f * std::sin((x - z) * 0.0021f);
    }
};

} // namespace

int main(int argc, char** argv) {
    std::string presetKey = "glacial-alpine-landscape";
    std::string outputDirectory;
    int size = 256;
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
        std::cerr << "usage: geological_time_debug_maps --output DIR "
                     "[--preset KEY] [--size N]\n";
        return 2;
    }
    size = std::clamp(size, 64, 1024);
    std::filesystem::create_directories(outputDirectory);
    const GeologicalPreset preset = geologicalPresetFromKey(presetKey.c_str());
    GeologicalTimelineConfig config;
    config.enabled = true;
    config.seed = 0x51A7F00Du;
    config.startAgeMa = 20.0;
    config.endAgeMa = 0.0;
    config.resolutionMeters = 128.0f;
    config.waterLevelMeters = 0.0f;
    applyGeologicalPreset(config, preset);
    config.resolutionMeters = 128.0f;
    config.waterLevelMeters = 0.0f;
    config.sanitize();

    const BoundingBox bounds(glm::vec3(-4096.0f, -512.0f, -4096.0f),
                             glm::vec3(4096.0f, 3200.0f, 4096.0f));
    auto terrain = std::make_shared<DebugTerrain>();
    GeologicalSimulationInputs inputs;
    GeologicalTimeMachine machine;
    const auto start = std::chrono::steady_clock::now();
    if (!machine.initialize(config, terrain, bounds, inputs) ||
        !machine.simulate()) {
        std::cerr << "geological map simulation failed: " << machine.lastError()
                  << "\n";
        return 1;
    }
    const double simulationMs = std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - start)
                                   .count();
    GeologicalEvolutionResult result = machine.result();
    if (!result.valid || !result.finalState) {
        std::cerr << "geological map result invalid\n";
        return 1;
    }
    const GeologicalState& state = *result.finalState;
    const int channelCount =
        static_cast<int>(kGeologicalDebugChannelCount);
    std::ostringstream manifest;
    manifest << "{\n"
             << "  \"preset\": \"" << geologicalPresetName(preset) << "\",\n"
             << "  \"presetKey\": \"" << geologicalPresetKey(preset) << "\",\n"
             << "  \"mapSize\": " << size << ",\n"
             << "  \"simulationResolutionMeters\": "
             << config.resolutionMeters << ",\n"
             << "  \"simulationMs\": " << simulationMs << ",\n"
             << "  \"stateMemoryBytes\": " << state.memoryBytes() << ",\n"
             << "  \"layers\": " << state.layers().size() << ",\n"
             << "  \"events\": " << result.completedEvents << ",\n"
             << "  \"finalAgeMa\": " << state.currentAgeMa() << ",\n"
             << "  \"finalSeaLevelMeters\": " << state.seaLevelMeters()
             << ",\n  \"channels\": [\n";
    std::ofstream summary(outputDirectory + "/summary.json");
    for (int c = 0; c < channelCount; ++c) {
        const auto channel = static_cast<GeologicalDebugChannel>(c);
        std::vector<std::uint32_t> pixels;
        bool ok = GeologicalDebugMap::render(state, channel, size, pixels);
        std::size_t nonzero = 0u;
        for (std::uint32_t pixel : pixels)
            if ((pixel & 0x00ffffffu) != 0u) ++nonzero;
        const std::string stem = channelStem(channel);
        if (ok) writePpm(outputDirectory + "/" + stem + ".ppm", size, size,
                         pixels);
        manifest << "    {\"channel\": \"" << stem << "\", \"name\": \""
                 << geologicalDebugChannelName(channel)
                 << "\", \"ok\": " << (ok ? "true" : "false")
                 << ", \"nonzeroPixels\": " << nonzero << "}"
                 << (c + 1 < channelCount ? "," : "") << "\n";
        summary << stem << " " << (ok ? 1 : 0) << " " << nonzero << " "
                << pixels.size() << "\n";
    }
    manifest << "  ],\n";

    GeologicalCrossSectionSettings crossSettings;
    crossSettings.startX = -3800.0f;
    crossSettings.startZ = 0.0f;
    crossSettings.endX = 3800.0f;
    crossSettings.endZ = 0.0f;
    crossSettings.minElevationMeters = -200.0f;
    crossSettings.maxElevationMeters = 2600.0f;
    crossSettings.widthPixels = 512;
    crossSettings.heightPixels = 192;
    std::vector<std::uint32_t> crossPixels;
    const auto crossStart = std::chrono::steady_clock::now();
    const bool crossOk = GeologicalCrossSection::render(
        state, crossSettings, crossPixels);
    const double crossMs = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - crossStart)
                               .count();
    if (crossOk)
        writePpm(outputDirectory + "/cross_section.ppm",
                 crossSettings.widthPixels, crossSettings.heightPixels,
                 crossPixels);
    manifest << "  \"crossSection\": {\"ok\": "
             << (crossOk ? "true" : "false") << ", \"width\": "
             << crossSettings.widthPixels << ", \"height\": "
             << crossSettings.heightPixels << ", \"ms\": " << crossMs
             << "},\n";

    // Actual cross-section profile data for report figures/tests.
    std::ofstream crossJson(outputDirectory + "/cross_section.json");
    crossJson << std::fixed << std::setprecision(4);
    crossJson << "{\n  \"preset\": \"" << geologicalPresetKey(preset)
              << "\",\n  \"startX\": " << crossSettings.startX
              << ",\n  \"endX\": " << crossSettings.endX
              << ",\n  \"z\": " << crossSettings.startZ
              << ",\n  \"minElevation\": " << crossSettings.minElevationMeters
              << ",\n  \"maxElevation\": "
              << crossSettings.maxElevationMeters
              << ",\n  \"columns\": [\n";
    const int columns = 49;
    int emittedColumns = 0;
    for (int i = 0; i < columns; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(columns - 1);
        const float x = crossSettings.startX +
                        (crossSettings.endX - crossSettings.startX) * t;
        GeologicalColumnSample column;
        if (!state.sampleColumn(x, crossSettings.startZ, column, 1200.0f))
            continue;
        if (emittedColumns > 0) crossJson << ",\n";
        crossJson << "    {\"x\": " << x
                  << ", \"surface\": " << column.surfaceElevationMeters
                  << ", \"seaLevel\": " << column.seaLevelMeters
                  << ", \"layers\": [";
        std::size_t emittedLayers = 0u;
        for (const GeologicalLayerSample& layer : column.layers) {
            if (layer.bottomElevationMeters <
                    crossSettings.minElevationMeters - 500.0f &&
                emittedLayers > 0) {
                continue;
            }
            if (emittedLayers > 0) crossJson << ", ";
            crossJson << "{\"type\": \""
                      << geologicalDepositTypeKey(layer.depositType)
                      << "\", \"top\": " << layer.topElevationMeters
                      << ", \"bottom\": " << layer.bottomElevationMeters
                      << ", \"ageMa\": " << layer.depositionAgeMa
                      << ", \"material\": " << static_cast<int>(layer.material)
                      << "}";
            ++emittedLayers;
        }
        crossJson << "]}";
        ++emittedColumns;
    }
    crossJson << "\n  ]\n}\n";
    manifest << "  \"crossSectionColumns\": " << emittedColumns << "\n}\n";
    summary << "cross_section " << (crossOk ? 1 : 0) << " "
            << crossPixels.size() << " " << emittedColumns << "\n";
    std::ofstream manifestOut(outputDirectory + "/manifest.json");
    manifestOut << manifest.str();
    std::cout << "preset=" << geologicalPresetName(preset)
              << " channels=" << channelCount << " size=" << size
              << " simulationMs=" << simulationMs
              << " layers=" << state.layers().size()
              << " crossSection=" << (crossOk ? "ok" : "fail") << "\n";
    return 0;
}
