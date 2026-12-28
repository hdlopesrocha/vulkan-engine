// Phase 8 CPU diagnostic map fixture for both Open World terrain generators.
// Builds Classic fBM / Fibonacci Curves and the spatial ClimateField, then
// writes 10 climate debug maps as PPM plus a JSON summary.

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
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

namespace {

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

std::array<std::uint8_t, 3> heat(float value) {
    const float t = clamp01(value);
    const auto r = static_cast<std::uint8_t>(
        clamp01(1.6f * t - 0.25f) * 255.0f);
    const auto g = static_cast<std::uint8_t>(
        clamp01(1.4f * (1.0f - std::fabs(2.0f * t - 1.0f))) * 255.0f);
    const auto b = static_cast<std::uint8_t>(
        clamp01(1.4f * (1.0f - t) - 0.25f) * 255.0f);
    return {r, g, b};
}

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint8_t>& rgb) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    float resolution = 64.0f;
    int size = 384;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) {
            algorithm = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            outputDirectory = argv[++i];
        } else if (arg == "--resolution" && i + 1 < argc) {
            resolution = std::stof(argv[++i]);
        } else if (arg == "--size" && i + 1 < argc) {
            size = std::atoi(argv[++i]);
        }
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: climate_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] [--resolution M] "
                     "[--size N]\n";
        return 2;
    }
    size = std::clamp(size, 64, 1024);
    std::filesystem::create_directories(outputDirectory);
    const bool fibonacci =
        algorithm == "fibonacci" || algorithm == "fibonacci-curves";
    const OpenWorldTerrainSettings defaults;
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const float waterLevel =
        fibonacci ? defaults.fibonacci.waterLevel
                  : defaults.classicFbm.waterLevel;

    const auto baseStart = std::chrono::steady_clock::now();
    std::shared_ptr<const HeightFunction> surface;
    if (fibonacci) {
        surface = std::make_shared<FibonacciTerrainSurface>(
            OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
            OpenWorldTerrainConfig::kTileSize);
    } else {
        surface = std::make_shared<OpenWorldSurface>(
            OpenWorldTerrainConfig::terrainParameters(), mapBox,
            OpenWorldTerrainConfig::kTileSize);
    }
    const double surfaceMs = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - baseStart)
                                 .count();

    ClimateConfig config;
    config.enabled = true;
    config.seed = 0x1234ABCDu;
    config.resolutionMeters = resolution;
    applyClimatePreset(ClimatePreset::Alpine, config);
    config.season = ClimateSeason::Winter;
    config.weatherState = ClimateWeatherState::Overcast;
    config.sanitize();
    const auto climateStart = std::chrono::steady_clock::now();
    ClimateField climate(surface, mapBox, waterLevel, config, nullptr);
    const double climateMs = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - climateStart)
                                 .count();
    if (!climate.valid()) {
        std::cerr << "climate field unavailable\n";
        return 1;
    }
    const ClimateQueryState query = climate.queryFromConfig();
    const glm::vec3 mn = mapBox.getMin();
    const glm::vec3 mx = mapBox.getMax();
    static constexpr int kCount = 10;
    static constexpr const char* kNames[kCount] = {
        "temperature", "precipitation", "wind_direction", "wind_intensity",
        "moisture", "snow_accumulation", "snowline", "rain_shadow",
        "seasonal_vegetation_response", "solar_exposure"};
    std::array<std::vector<std::uint8_t>, kCount> images;
    for (auto& img : images) img.assign(static_cast<std::size_t>(size) *
                                            static_cast<std::size_t>(size) * 3u,
                                        0u);
    std::array<std::size_t, kCount> nonzero{};
    double tempSum = 0.0, precipSum = 0.0, shadowSum = 0.0;
    double snowSum = 0.0, moistureSum = 0.0;
    const auto pixelStart = std::chrono::steady_clock::now();
    for (int py = 0; py < size; ++py) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(py) + 0.5f) / static_cast<float>(size);
        for (int px = 0; px < size; ++px) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(px) + 0.5f) / static_cast<float>(size);
            ClimateSample s;
            std::array<std::array<std::uint8_t, 3>, kCount> colors{};
            for (auto& c : colors) c = {18, 20, 24};
            if (climate.sample(x, z, query, s) && s.valid) {
                tempSum += s.temperatureC;
                precipSum += s.precipitationMmPerYear;
                shadowSum += s.rainShadow;
                snowSum += s.snowAccumulationMeters;
                moistureSum += s.moistureAvailability;
                colors[0] = heat(std::clamp((s.temperatureC + 25.0f) / 55.0f,
                                            0.0f, 1.0f));
                colors[1] = heat(std::clamp(
                    s.precipitationMmPerYear / 2200.0f, 0.0f, 1.0f));
                const auto dirR = static_cast<std::uint8_t>(
                    clamp01(s.windDirectionXZ.x * 0.5f + 0.5f) * 255.0f);
                const auto dirG = static_cast<std::uint8_t>(
                    clamp01(s.windExposure) * 140.0f);
                const auto dirB = static_cast<std::uint8_t>(
                    clamp01(s.windDirectionXZ.y * 0.5f + 0.5f) * 255.0f);
                colors[2] = {dirR, dirG, dirB};
                colors[3] = heat(std::clamp(s.windSpeedMps / 28.0f, 0.0f,
                                            1.0f));
                colors[4] = heat(s.moistureAvailability);
                colors[5] = heat(std::clamp(
                    s.snowAccumulationMeters / 1.5f, 0.0f, 1.0f));
                colors[6] = heat(std::clamp(
                    (s.snowlineElevationMeters + 2500.0f) / 5000.0f, 0.0f,
                    1.0f));
                colors[7] = heat(s.rainShadow);
                colors[8] = heat(s.seasonalVegetationFactor);
                colors[9] = heat(s.solarExposure);
            }
            const std::size_t base =
                (static_cast<std::size_t>(py) *
                     static_cast<std::size_t>(size) +
                 static_cast<std::size_t>(px)) *
                3u;
            for (int m = 0; m < kCount; ++m) {
                const auto& c = colors[static_cast<std::size_t>(m)];
                if (c[0] != 18 || c[1] != 20 || c[2] != 24)
                    ++nonzero[static_cast<std::size_t>(m)];
                images[static_cast<std::size_t>(m)][base + 0u] = c[0];
                images[static_cast<std::size_t>(m)][base + 1u] = c[1];
                images[static_cast<std::size_t>(m)][base + 2u] = c[2];
            }
        }
    }
    const double pixelMs = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - pixelStart)
                               .count();
    for (int m = 0; m < kCount; ++m) {
        writePpm(outputDirectory + "/" + kNames[m] + ".ppm", size, size,
                 images[static_cast<std::size_t>(m)]);
    }
    const double pixelCount = static_cast<double>(size) * size;
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"algorithm\": \"" << (fibonacci ? "fibonacci" : "classic")
         << "\",\n"
         << "  \"resolution_m\": " << resolution << ",\n"
         << "  \"map_size_px\": " << size << ",\n"
         << "  \"cells\": " << climate.cellCount() << ",\n"
         << "  \"grid\": [" << climate.gridWidth() << ", "
         << climate.gridHeight() << "],\n"
         << "  \"memory_bytes\": " << climate.memoryBytes() << ",\n"
         << "  \"surface_ms\": " << surfaceMs << ",\n"
         << "  \"climate_ms\": " << climateMs << ",\n"
         << "  \"debug_pixels_ms\": " << pixelMs << ",\n"
         << "  \"mean_temperature_c\": " << tempSum / pixelCount << ",\n"
         << "  \"mean_precipitation_mm\": " << precipSum / pixelCount
         << ",\n"
         << "  \"mean_rain_shadow\": " << shadowSum / pixelCount << ",\n"
         << "  \"mean_snow_accumulation_m\": " << snowSum / pixelCount
         << ",\n"
         << "  \"mean_moisture\": " << moistureSum / pixelCount << ",\n"
         << "  \"maps\": [\n";
    for (int m = 0; m < kCount; ++m) {
        json << "    {\"name\": \"" << kNames[m]
             << "\", \"file\": \"" << kNames[m]
             << ".ppm\", \"nonzero_pixels\": "
             << nonzero[static_cast<std::size_t>(m)] << "}"
             << (m + 1 < kCount ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    std::ofstream out(outputDirectory + "/summary.json");
    out << json.str();
    std::cout << json.str();
    return 0;
}
