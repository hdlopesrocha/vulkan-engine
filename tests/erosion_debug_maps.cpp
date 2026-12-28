// Phase 6 CPU diagnostic map fixture for both Open World terrain generators.
// Writes 14 landscape-evolution debug maps (PPM) plus summary JSON.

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
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

namespace {
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
std::array<std::uint8_t, 3> heat(float v) {
    const float t = clamp01(v);
    return {static_cast<std::uint8_t>(clamp01(1.6f * t - 0.25f) * 255.0f),
            static_cast<std::uint8_t>(
                clamp01(1.4f * (1.0f - std::fabs(2.0f * t - 1.0f))) * 255.0f),
            static_cast<std::uint8_t>(clamp01(1.4f * (1.0f - t) - 0.25f) * 255.0f)};
}
void writePpm(const std::string& path, int w, int h,
              const std::vector<std::uint8_t>& rgb) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}
} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    float resolution = 64.0f;
    int size = 256;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) algorithm = argv[++i];
        else if (arg == "--output" && i + 1 < argc) outputDirectory = argv[++i];
        else if (arg == "--resolution" && i + 1 < argc)
            resolution = std::stof(argv[++i]);
        else if (arg == "--size" && i + 1 < argc) size = std::atoi(argv[++i]);
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: erosion_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] [--resolution M] "
                     "[--size N]\n";
        return 2;
    }
    size = std::clamp(size, 64, 1024);
    std::filesystem::create_directories(outputDirectory);
    const bool fibonacci = algorithm == "fibonacci" ||
                           algorithm == "fibonacci-curves";
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const auto ss = std::chrono::steady_clock::now();
    std::shared_ptr<const HeightFunction> base;
    float waterLevel = 0.0f;
    if (fibonacci) {
        const auto params = OpenWorldTerrainConfig::fibonacciParameters();
        waterLevel = params.waterLevel;
        base = std::make_shared<FibonacciTerrainSurface>(
            params, mapBox, OpenWorldTerrainConfig::kTileSize);
    } else {
        const auto params = OpenWorldTerrainConfig::terrainParameters();
        waterLevel = params.waterLevel;
        base = std::make_shared<OpenWorldSurface>(
            params, mapBox, OpenWorldTerrainConfig::kTileSize);
    }
    const double surfaceMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - ss).count();
    EnvironmentFieldConfig envCfg;
    envCfg.enabled = true;
    envCfg.seed = 0x5F1B0A21u;
    envCfg.sampleStepMeters = 16.0f;
    envCfg.cacheCapacity = 4096u;
    envCfg.sanitize();
    const auto es = std::chrono::steady_clock::now();
    auto env = std::make_shared<EnvironmentalField>(
        base, mapBox, envCfg, waterLevel);
    const double envMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - es).count();
    HydrologyConfig hydroCfg;
    hydroCfg.enabled = true;
    hydroCfg.resolutionMeters = resolution;
    hydroCfg.minChannelContributingAreaMeters2 = 120000.0f;
    hydroCfg.sanitize();
    const auto hs = std::chrono::steady_clock::now();
    auto hydro = std::make_shared<HydrologyField>(
        base, env.get(), mapBox, waterLevel, hydroCfg);
    const double hydroMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - hs).count();
    ErosionConfig cfg;
    cfg.enabled = true;
    cfg.resolutionMeters = resolution;
    cfg.iterations = 4;
    cfg.hydraulicStrength = 1.4f;
    cfg.thermalStrength = 1.0f;
    cfg.weatheringStrength = 1.0f;
    cfg.sedimentTransportCapacity = 1.0f;
    cfg.depositionStrength = 0.9f;
    cfg.geologicalResistance = 0.65f;
    cfg.slopeStabilityThreshold = 0.55f;
    cfg.maxErosionDepthMeters = 18.0f;
    cfg.maxDepositionHeightMeters = 12.0f;
    cfg.sanitize();
    const auto ers = std::chrono::steady_clock::now();
    ErosionField erosion(base, env.get(), hydro.get(), mapBox, waterLevel,
                         cfg);
    const double erosionMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - ers).count();
    if (!erosion.valid()) {
        std::cerr << "erosion field unavailable\n";
        return 1;
    }
    static constexpr int kCount = 14;
    static constexpr const char* kNames[kCount] = {
        "original_elevation", "evolved_elevation", "erosion_depth",
        "deposition_height", "hydraulic_influence", "thermal_influence",
        "sediment_transport", "sediment_accumulation",
        "geological_resistance", "exposed_layers", "river_incision",
        "alluvial_deposits", "terrain_change", "resolution_region"};
    std::array<std::vector<std::uint8_t>, kCount> images;
    for (auto& img : images)
        img.assign(static_cast<std::size_t>(size) * size * 3u, 0u);
    std::array<std::size_t, kCount> nonzero{};
    const glm::vec3 mn = mapBox.getMin();
    const glm::vec3 mx = mapBox.getMax();
    double erodedSum = 0.0, depositedSum = 0.0;
    int changed = 0;
    const auto ps = std::chrono::steady_clock::now();
    for (int py = 0; py < size; ++py) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(py) + 0.5f) / static_cast<float>(size);
        for (int px = 0; px < size; ++px) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(px) + 0.5f) / static_cast<float>(size);
            ErosionSample s;
            std::array<std::array<std::uint8_t, 3>, kCount> colors{};
            for (auto& c : colors) c = {18, 20, 24};
            if (erosion.sample(x, z, s) && s.valid) {
                erodedSum += s.erosionDepthMeters;
                depositedSum += s.depositionHeightMeters;
                if (std::fabs(s.deltaHeightMeters) > 1.0e-4f) ++changed;
                colors[0] = heat(std::clamp(
                    (s.initialHeightMeters + 64.0f) / 768.0f, 0.0f, 1.0f));
                colors[1] = heat(std::clamp(
                    (s.finalHeightMeters + 64.0f) / 768.0f, 0.0f, 1.0f));
                colors[2] = heat(std::clamp(
                    s.erosionDepthMeters /
                        std::max(cfg.maxErosionDepthMeters, 0.1f) * 2.0f,
                    0.0f, 1.0f));
                colors[3] = heat(std::clamp(
                    s.depositionHeightMeters /
                        std::max(cfg.maxDepositionHeightMeters, 0.1f) * 2.5f,
                    0.0f, 1.0f));
                colors[4] = heat(std::clamp(
                    s.hydraulicErosionMeters /
                        std::max(cfg.maxErosionDepthMeters, 0.1f) * 2.5f,
                    0.0f, 1.0f));
                colors[5] = heat(std::clamp(
                    s.thermalErosionMeters /
                        std::max(cfg.maxErosionDepthMeters, 0.1f) * 2.5f,
                    0.0f, 1.0f));
                colors[6] = heat(std::clamp(
                    s.sedimentTransportPotential * 4.0f, 0.0f, 1.0f));
                colors[7] = heat(std::clamp(
                    s.sedimentDeposited * 3.0f, 0.0f, 1.0f));
                colors[8] = heat(s.geologicalResistance);
                const float hue =
                    static_cast<float>(s.geologicalLayerId & 15u) / 16.0f;
                colors[9] = {
                    static_cast<std::uint8_t>(
                        clamp01(0.5f + 0.5f * std::cos(6.28318f * hue)) *
                        255.0f),
                    static_cast<std::uint8_t>(
                        clamp01(0.5f + 0.5f * std::cos(6.28318f * (hue + 0.33f))) *
                        255.0f),
                    static_cast<std::uint8_t>(
                        clamp01(0.5f + 0.5f * std::cos(6.28318f * (hue + 0.67f))) *
                        255.0f)};
                colors[10] = heat(std::clamp(
                    s.riverIncisionMeters * 3.0f, 0.0f, 1.0f));
                colors[11] = heat(std::clamp(
                    s.alluvialDepositMeters * 3.0f, 0.0f, 1.0f));
                const float delta = s.deltaHeightMeters;
                if (delta < -1.0e-4f) {
                    colors[12] = {static_cast<std::uint8_t>(
                                      90.0f * clamp01(1.0f + delta * 0.8f)),
                                  30, 40};
                } else if (delta > 1.0e-4f) {
                    colors[12] = {70, 80, static_cast<std::uint8_t>(
                                            30.0f + 210.0f * clamp01(delta * 4.0f))};
                } else {
                    colors[12] = {28, 34, 38};
                }
                const int gc = static_cast<int>(
                    std::floor((x - mn.x) / std::max(resolution, 1.0f)));
                const int gr = static_cast<int>(
                    std::floor((z - mn.z) / std::max(resolution, 1.0f)));
                colors[13] = (((gc + gr) & 1) == 0)
                    ? std::array<std::uint8_t, 3>{42, 76, 68}
                    : std::array<std::uint8_t, 3>{52, 92, 80};
            }
            const std::size_t b = (static_cast<std::size_t>(py) * size +
                                   static_cast<std::size_t>(px)) * 3u;
            for (int m = 0; m < kCount; ++m) {
                const auto& c = colors[static_cast<std::size_t>(m)];
                if (c[0] != 18 || c[1] != 20 || c[2] != 24)
                    ++nonzero[static_cast<std::size_t>(m)];
                images[static_cast<std::size_t>(m)][b] = c[0];
                images[static_cast<std::size_t>(m)][b + 1] = c[1];
                images[static_cast<std::size_t>(m)][b + 2] = c[2];
            }
        }
    }
    const double pixelMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - ps).count();
    for (int m = 0; m < kCount; ++m)
        writePpm(outputDirectory + "/" + kNames[m] + ".ppm", size, size,
                 images[static_cast<std::size_t>(m)]);
    const double pixels = static_cast<double>(size) * size;
    std::ostringstream json;
    json << std::fixed << std::setprecision(3);
    json << "{\n"
         << "  \"algorithm\": \"" << (fibonacci ? "fibonacci" : "classic")
         << "\",\n  \"resolution_m\": " << resolution
         << ",\n  \"map_size_px\": " << size
         << ",\n  \"cells\": " << erosion.cellCount()
         << ",\n  \"memory_bytes\": " << erosion.memoryBytes()
         << ",\n  \"surface_ms\": " << surfaceMs
         << ",\n  \"environment_ms\": " << envMs
         << ",\n  \"hydrology_ms\": " << hydroMs
         << ",\n  \"erosion_ms\": " << erosionMs
         << ",\n  \"debug_pixels_ms\": " << pixelMs
         << ",\n  \"eroded_volume_m3\": " << erosion.totalErodedVolumeMeters3()
         << ",\n  \"deposited_volume_m3\": " << erosion.totalDepositedVolumeMeters3()
         << ",\n  \"exported_volume_m3\": " << erosion.exportedSedimentVolumeMeters3()
         << ",\n  \"accounting_error\": " << erosion.sedimentAccountingError()
         << ",\n  \"mean_erosion_depth_m\": " << erodedSum / pixels
         << ",\n  \"mean_deposition_height_m\": " << depositedSum / pixels
         << ",\n  \"changed_pixels\": " << changed
         << ",\n  \"maps\": [\n";
    for (int m = 0; m < kCount; ++m) {
        json << "    {\"name\": \"" << kNames[m] << "\", \"file\": \""
             << kNames[m] << ".ppm\", \"nonzero_pixels\": "
             << nonzero[static_cast<std::size_t>(m)] << "}"
             << (m + 1 < kCount ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    std::ofstream out(outputDirectory + "/summary.json");
    out << json.str();
    std::cout << json.str();
    return 0;
}
