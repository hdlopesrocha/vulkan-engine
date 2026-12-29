// Phase 10 CPU diagnostic map fixture for both Open World terrain generators.
// Builds Classic fBM / Fibonacci Curves, the environmental field, climate
// field and deterministic ecosystem field, then writes the 12 documented
// ecosystem debug channels as PPM plus a JSON summary.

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
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/ecosystem/EcosystemBiome.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemDebugChannel.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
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

std::array<std::uint8_t, 3> byteColor(float r, float g, float b) {
    return {static_cast<std::uint8_t>(clamp01(r) * 255.0f),
            static_cast<std::uint8_t>(clamp01(g) * 255.0f),
            static_cast<std::uint8_t>(clamp01(b) * 255.0f)};
}

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint8_t>& rgb) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

const char* channelFileStem(EcosystemDebugChannel channel) {
    switch (channel) {
        case EcosystemDebugChannel::SpeciesSuitability:
            return "species_suitability";
        case EcosystemDebugChannel::BiomeComposition:
            return "biome_composition";
        case EcosystemDebugChannel::SpeciesDensity:
            return "species_density";
        case EcosystemDebugChannel::CanopyCoverage:
            return "canopy_coverage";
        case EcosystemDebugChannel::CompetitionPressure:
            return "competition_pressure";
        case EcosystemDebugChannel::SoilRootInfluence:
            return "soil_root_influence";
        case EcosystemDebugChannel::SuccessionStage:
            return "succession_stage";
        case EcosystemDebugChannel::DisturbanceHistory:
            return "disturbance_history";
        case EcosystemDebugChannel::ForestFloor:
            return "forest_floor";
        case EcosystemDebugChannel::GroundCover:
            return "ground_cover";
        case EcosystemDebugChannel::SeasonalResponse:
            return "seasonal_response";
        case EcosystemDebugChannel::SpeciesRichness:
            return "species_richness";
        default:
            return "unknown";
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    std::string presetName = "Temperate Mixed Forest";
    std::string speciesId = "temperate_broadleaf_oak";
    float resolution = 128.0f;
    float simulationYears = -1.0f;
    int size = 384;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) {
            algorithm = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            outputDirectory = argv[++i];
        } else if (arg == "--preset" && i + 1 < argc) {
            presetName = argv[++i];
        } else if (arg == "--species" && i + 1 < argc) {
            speciesId = argv[++i];
        } else if (arg == "--resolution" && i + 1 < argc) {
            resolution = std::stof(argv[++i]);
        } else if (arg == "--years" && i + 1 < argc) {
            simulationYears = std::stof(argv[++i]);
        } else if (arg == "--size" && i + 1 < argc) {
            size = std::atoi(argv[++i]);
        }
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: ecosystem_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] "
                     "[--preset NAME] [--species ID] [--resolution M] "
                     "[--years Y] [--size N]\n";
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

    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.seed = 0xEC0510u;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 8192u;
    envConfig.sanitize();
    const auto envStart = std::chrono::steady_clock::now();
    auto environment = std::make_shared<EnvironmentalField>(
        surface, mapBox, envConfig, waterLevel);
    const double environmentMs = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() -
                                     envStart)
                                     .count();

    ClimateConfig climateConfig;
    climateConfig.enabled = true;
    climateConfig.seed = 0x1234ABCDu;
    climateConfig.resolutionMeters = 64.0f;
    applyClimatePreset(ClimatePreset::Temperate, climateConfig);
    climateConfig.season = ClimateSeason::Spring;
    climateConfig.weatherState = ClimateWeatherState::Clear;
    climateConfig.sanitize();
    const auto climateStart = std::chrono::steady_clock::now();
    auto climate = std::make_shared<ClimateField>(
        surface, mapBox, waterLevel, climateConfig, nullptr);
    const double climateMs = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - climateStart)
                                 .count();
    if (!environment || !environment->valid() || !climate ||
        !climate->valid()) {
        std::cerr << "environment or climate field unavailable\n";
        return 1;
    }
    environment->attachClimateField(climate);

    EcosystemConfig ecoConfig;
    ecoConfig.enabled = true;
    ecoConfig.seed = 0x1234ABCDu;
    ecoConfig.resolutionMeters = resolution;
    ecoConfig.preset = ecosystemPresetFromName(presetName.c_str());
    applyEcosystemPreset(ecoConfig.preset, ecoConfig);
    if (simulationYears >= 0.0f) ecoConfig.simulationYears = simulationYears;
    ecoConfig.sanitize();
    const auto ecoStart = std::chrono::steady_clock::now();
    EcosystemField ecosystem(environment, ecoConfig);
    const double ecosystemMs = std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - ecoStart)
                                   .count();
    if (!ecosystem.valid()) {
        std::cerr << "ecosystem field unavailable\n";
        return 1;
    }
    const std::size_t speciesIndex =
        ecosystemSpeciesIndexById(speciesId.c_str());
    if (speciesIndex >= ecosystem.profiles().size()) {
        std::cerr << "unknown species: " << speciesId << "\n";
        return 1;
    }

    const int kCount = static_cast<int>(kEcosystemDebugChannelCount);
    static const std::array<std::uint8_t, 3> biomeColors[] = {
        {196, 158, 88},  {72, 148, 78},  {42, 98, 78},
        {150, 168, 186}, {186, 196, 88}, {150, 126, 74},
        {54, 150, 176},  {64, 118, 150}, {198, 132, 76}};
    std::vector<std::vector<std::uint8_t>> images;
    images.reserve(static_cast<std::size_t>(kCount));
    for (int m = 0; m < kCount; ++m) {
        images.emplace_back(
            static_cast<std::size_t>(size) * static_cast<std::size_t>(size) *
                3u,
            0u);
    }
    std::vector<std::size_t> nonzero(static_cast<std::size_t>(kCount), 0u);
    const glm::vec3 mn = mapBox.getMin();
    const glm::vec3 mx = mapBox.getMax();
    double canopySum = 0.0, diversitySum = 0.0, successionSum = 0.0;
    double grassSum = 0.0, rootSum = 0.0;
    const auto pixelStart = std::chrono::steady_clock::now();
    for (int py = 0; py < size; ++py) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(py) + 0.5f) / static_cast<float>(size);
        for (int px = 0; px < size; ++px) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(px) + 0.5f) / static_cast<float>(size);
            EcosystemSample sample;
            EcosystemSpeciesSample species;
            const bool hasSample = ecosystem.sample(x, z, sample);
            const bool hasSpecies =
                ecosystem.sampleSpecies(x, z, speciesIndex, species);
            std::array<std::array<std::uint8_t, 3>, 12> colors{};
            for (auto& c : colors) c = {18, 20, 24};
            if (hasSample && sample.valid) {
                canopySum += sample.canopyCoverage;
                diversitySum += sample.speciesDiversity;
                successionSum += sample.successionProgress;
                grassSum += sample.grassCoverage;
                rootSum += sample.rootCohesion;
                colors[0] = heat(hasSpecies && species.valid
                                     ? species.nicheSuitability
                                     : sample.dominantSpeciesSuitability);
                float r = 0.0f, g = 0.0f, b = 0.0f;
                for (std::size_t i = 0; i < kEcosystemBiomeCount; ++i) {
                    const float w = sample.biomeWeights[i];
                    r += w * biomeColors[i][0];
                    g += w * biomeColors[i][1];
                    b += w * biomeColors[i][2];
                }
                colors[1] = byteColor(r / 255.0f, g / 255.0f, b / 255.0f);
                colors[2] = heat(hasSpecies && species.valid
                                     ? species.density
                                     : 0.0f);
                colors[3] = heat(sample.canopyCoverage);
                colors[4] = heat(sample.competitionPressure);
                colors[5] = byteColor(sample.rootCohesion,
                                      sample.organicSoil,
                                      sample.runoffReduction);
                colors[6] = heat(sample.successionProgress / 5.0f);
                colors[7] = heat(sample.disturbanceHistory);
                colors[8] = byteColor(sample.leafLitterCoverage,
                                      std::max(sample.mossCoverage,
                                               sample.fernCoverage),
                                      sample.deadwoodCoverage);
                colors[9] = byteColor(sample.shrubCoverage,
                                      sample.grassCoverage,
                                      sample.groundCoverage);
                colors[10] = byteColor(sample.seasonalGroundFactor,
                                       1.0f - sample.droughtStress,
                                       1.0f - sample.deciduousLeafLoss);
                colors[11] = heat(sample.speciesDiversity);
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
        writePpm(outputDirectory + "/" +
                     channelFileStem(
                         static_cast<EcosystemDebugChannel>(m)) +
                     ".ppm",
                 size, size, images[static_cast<std::size_t>(m)]);
    }
    const double pixelCount = static_cast<double>(size) * size;
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"algorithm\": \"" << (fibonacci ? "fibonacci" : "classic")
         << "\",\n"
         << "  \"preset\": \"" << ecosystemPresetName(ecoConfig.preset)
         << "\",\n"
         << "  \"species_profile\": \"" << ecosystem.profiles()[speciesIndex].id
         << "\",\n"
         << "  \"resolution_m\": " << resolution << ",\n"
         << "  \"simulation_years\": " << ecoConfig.simulationYears << ",\n"
         << "  \"map_size_px\": " << size << ",\n"
         << "  \"cells\": " << ecosystem.cellCount() << ",\n"
         << "  \"grid\": [" << ecosystem.gridWidth() << ", "
         << ecosystem.gridHeight() << "],\n"
         << "  \"memory_bytes\": " << ecosystem.memoryBytes() << ",\n"
         << "  \"surface_ms\": " << surfaceMs << ",\n"
         << "  \"environment_ms\": " << environmentMs << ",\n"
         << "  \"climate_ms\": " << climateMs << ",\n"
         << "  \"ecosystem_ms\": " << ecosystemMs << ",\n"
         << "  \"debug_pixels_ms\": " << pixelMs << ",\n"
         << "  \"mean_canopy\": " << canopySum / pixelCount << ",\n"
         << "  \"mean_diversity\": " << diversitySum / pixelCount << ",\n"
         << "  \"mean_succession\": " << successionSum / pixelCount << ",\n"
         << "  \"mean_grass\": " << grassSum / pixelCount << ",\n"
         << "  \"mean_root\": " << rootSum / pixelCount << ",\n"
         << "  \"maps\": [\n";
    for (int m = 0; m < kCount; ++m) {
        const auto channel = static_cast<EcosystemDebugChannel>(m);
        json << "    {\"name\": \"" << ecosystemDebugChannelName(channel)
             << "\", \"file\": \"" << channelFileStem(channel)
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
