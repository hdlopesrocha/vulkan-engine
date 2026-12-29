// Phase 11 CPU diagnostic map fixture for both Open World terrain generators.
// Runs the unified world generation coordinator and writes 13 documentation
// channels (geological regions, elevation, slope, climate, precipitation,
// watersheds, rivers, erosion, soil, materials, biomes, species density,
// stage/chunk boundaries), manifest JSON and summary JSON as PPM maps.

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

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/ecosystem/EcosystemBiome.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSample.hpp"
#include "src/world/ecosystem/EcosystemSpeciesSample.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"
#include "src/world/environment/SurfaceSubstrate.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/hydrology/HydrologySample.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/worldgen/WorldGenerationChunkGrid.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationDebugChannel.hpp"
#include "src/world/worldgen/WorldGenerationQuality.hpp"
#include "src/world/worldgen/WorldGenerationResult.hpp"

namespace {

float clamp01(float value) {
    if (!std::isfinite(value)) return 0.0f;
    return std::clamp(value, 0.0f, 1.0f);
}

std::array<std::uint8_t, 3> heat(float value) {
    const float t = clamp01(value);
    return {
        static_cast<std::uint8_t>(clamp01(1.6f * t - 0.25f) * 255.0f),
        static_cast<std::uint8_t>(
            clamp01(1.4f * (1.0f - std::fabs(2.0f * t - 1.0f))) * 255.0f),
        static_cast<std::uint8_t>(clamp01(1.4f * (1.0f - t) - 0.25f) * 255.0f)};
}

std::uint32_t mixHash(std::uint32_t value) {
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return value;
}

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint8_t>& rgb) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

const char* channelStem(WorldGenerationDebugChannel channel) {
    switch (channel) {
        case WorldGenerationDebugChannel::GeologicalRegions:
            return "geological_regions";
        case WorldGenerationDebugChannel::Elevation: return "elevation";
        case WorldGenerationDebugChannel::Slope: return "slope";
        case WorldGenerationDebugChannel::Climate: return "climate";
        case WorldGenerationDebugChannel::Precipitation:
            return "precipitation";
        case WorldGenerationDebugChannel::Watersheds: return "watersheds";
        case WorldGenerationDebugChannel::Rivers: return "rivers";
        case WorldGenerationDebugChannel::Erosion: return "erosion";
        case WorldGenerationDebugChannel::Soil: return "soil";
        case WorldGenerationDebugChannel::Materials: return "materials";
        case WorldGenerationDebugChannel::Biomes: return "biomes";
        case WorldGenerationDebugChannel::SpeciesDensity:
            return "species_density";
        case WorldGenerationDebugChannel::StageBoundaries:
            return "stage_boundaries";
        default: return "unknown";
    }
}

WorldGenerationConfig openWorldConfig(bool fibonacci) {
    OpenWorldTerrainSettings settings;
    settings.algorithm = fibonacci ? OpenWorldTerrainAlgorithm::FibonacciCurves
                                   : OpenWorldTerrainAlgorithm::ClassicFbm;
    settings.worldGenesis.enabled = true;
    settings.worldGenesis.seed = 0x51A7F00Du;
    settings.worldGenesis.quality = WorldGenerationQuality::Standard;
    settings.worldGenesis.chunkSizeMeters = 512.0f;
    settings.worldGenesis.enabledStages = kAllWorldGenerationStagesMask;
    settings.environment.enabled = true;
    settings.environment.sampleStepMeters = 64.0f;
    settings.environment.cacheCapacity = 8192u;
    settings.environment.formation.enabled = true;
    settings.environment.formation.refinementLevel = 2;
    settings.environment.formation.lodDetailLimit = 2;
    settings.environment.formation.intensity = 0.7f;
    settings.climate.enabled = true;
    applyClimatePreset(ClimatePreset::Temperate, settings.climate);
    settings.climate.enabled = true;
    settings.climate.season = ClimateSeason::Spring;
    settings.climate.weatherState = ClimateWeatherState::Clear;
    settings.climate.resolutionMeters = 128.0f;
    settings.hydrology.enabled = true;
    settings.hydrology.resolutionMeters = 128.0f;
    settings.hydrology.minChannelContributingAreaMeters2 = 250000.0f;
    settings.erosion.enabled = true;
    settings.erosion.resolutionMeters = 128.0f;
    settings.erosion.iterations = 2;
    settings.surfaceFormation.enabled = true;
    settings.surfaceFormation.resolutionMeters = 128.0f;
    settings.ecosystem.enabled = true;
    applyEcosystemPreset(EcosystemPreset::TemperateMixedForest,
                         settings.ecosystem);
    settings.ecosystem.enabled = true;
    settings.ecosystem.resolutionMeters = 128.0f;
    settings.ecosystem.simulationYears = 80.0f;
    settings.vegetationDensity.enabled = true;
    settings.linearFeatures.enabled = true;
    settings.sanitize();
    return settings.toWorldGenerationConfig();
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    int size = 384;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc)
            algorithm = argv[++i];
        else if (arg == "--output" && i + 1 < argc)
            outputDirectory = argv[++i];
        else if (arg == "--size" && i + 1 < argc)
            size = std::atoi(argv[++i]);
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: world_generation_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] [--size N]\n";
        return 2;
    }
    size = std::clamp(size, 64, 1024);
    std::filesystem::create_directories(outputDirectory);
    const bool fibonacci =
        algorithm == "fibonacci" || algorithm == "fibonacci-curves";
    const WorldGenerationConfig config = openWorldConfig(fibonacci);
    const auto start = std::chrono::steady_clock::now();
    WorldGenerationCoordinator coordinator;
    WorldGenerationResult result = coordinator.generate(config);
    const double generationMs = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - start)
                                    .count();
    if (!result.success || !result.data) {
        std::cerr << "world generation unavailable: " << result.error << "\n";
        return 1;
    }
    const WorldGenerationData& data = *result.data;
    const WorldGenerationManifest& manifest = data.manifest;
    const BoundingBox& bounds = config.bounds;
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    const int kCount = static_cast<int>(kWorldGenerationDebugChannelCount);
    std::vector<std::vector<std::uint8_t>> images;
    for (int m = 0; m < kCount; ++m) {
        images.emplace_back(static_cast<std::size_t>(size) *
                                static_cast<std::size_t>(size) * 3u,
                            0u);
    }
    std::vector<std::size_t> nonzero(static_cast<std::size_t>(kCount), 0u);
    static const std::array<std::array<std::uint8_t, 3>,
                            kEcosystemBiomeCount>
        biomeColors{{{196, 158, 88}, {72, 148, 78}, {42, 98, 78},
                     {150, 168, 186}, {186, 196, 88}, {150, 126, 74},
                     {54, 150, 176}, {64, 118, 150}, {198, 132, 76}}};
    static const std::array<std::array<std::uint8_t, 3>,
                            kSurfaceSubstrateCount>
        substrateColors{{{128, 128, 132}, {142, 138, 122},
                         {206, 188, 132}, {76, 152, 142},
                         {142, 108, 72}, {76, 136, 76}}};
    const float chunkSize = std::max(1.0f, config.genesis.chunkSizeMeters);
    const auto pixelStart = std::chrono::steady_clock::now();
    for (int py = 0; py < size; ++py) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(py) + 0.5f) / static_cast<float>(size);
        for (int px = 0; px < size; ++px) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(px) + 0.5f) / static_cast<float>(size);
            EnvironmentFieldSample env;
            std::array<std::array<std::uint8_t, 3>, 13> colors{};
            for (auto& c : colors) c = {16, 18, 22};
            const bool hasEnv = data.environmentField &&
                data.environmentField->sample(x, z,
                                              EnvironmentProperty::All, env);
            if (hasEnv) {
                ClimateSample climate;
                const bool hasClimate = data.climateField &&
                    data.climateField->sample(x, z, climate);
                HydrologySample hydro;
                const bool hasHydro = data.hydrologyField &&
                    data.hydrologyField->sample(x, z, hydro);
                ErosionSample erosion;
                const bool hasErosion = data.erosionField &&
                    data.erosionField->sample(x, z, erosion);
                SurfaceFormationSample surface;
                const bool hasSurface = data.surfaceFormationField &&
                    data.surfaceFormationField->sample(x, z, surface);
                EcosystemSample eco;
                const bool hasEco = data.ecosystemField &&
                    data.ecosystemField->sample(x, z, eco);
                switch (static_cast<int>(env.geologicalClass)) {
                    case 1: colors[0] = {142, 142, 146}; break;
                    case 2: colors[0] = {188, 160, 112}; break;
                    case 3: colors[0] = {132, 102, 70}; break;
                    case 4: colors[0] = {214, 196, 136}; break;
                    case 5: colors[0] = {160, 154, 142}; break;
                    case 6: colors[0] = {76, 160, 164}; break;
                    default: colors[0] = {52, 56, 62}; break;
                }
                colors[1] = heat(clamp01((env.elevationMeters + 64.0f) /
                                         1200.0f));
                colors[2] = heat(clamp01(env.slope / 1.2f));
                colors[3] = heat(hasClimate
                    ? clamp01((climate.temperatureC + 25.0f) / 55.0f)
                    : 0.5f);
                colors[4] = heat(hasClimate
                    ? clamp01(climate.precipitationMmPerYear / 2200.0f)
                    : 0.5f);
                if (hasHydro) {
                    const std::uint32_t h = mixHash(
                        hydro.watershedId * 2654435761u ^ 0x5bd1e995u);
                    colors[5] = {
                        static_cast<std::uint8_t>(48u + (h & 0x7fu)),
                        static_cast<std::uint8_t>(48u + ((h >> 8u) & 0x7fu)),
                        static_cast<std::uint8_t>(
                            48u + ((h >> 16u) & 0x7fu))};
                    if (hydro.channelMember) colors[5] = {220, 236, 255};
                    if (hydro.waterBody || hydro.lake || hydro.ocean)
                        colors[6] = {32, 92, 182};
                    else if (hydro.channelMember) {
                        const float w = clamp01(hydro.riverWidthMeters / 24.0f);
                        colors[6] = {
                            static_cast<std::uint8_t>(54.0f * w),
                            static_cast<std::uint8_t>(132.0f * w),
                            static_cast<std::uint8_t>(228.0f * w)};
                    } else {
                        const float g = clamp01(env.elevationMeters / 640.0f);
                        colors[6] = {
                            static_cast<std::uint8_t>(32 + 40 * g),
                            static_cast<std::uint8_t>(44 + 52 * g),
                            static_cast<std::uint8_t>(36 + 28 * g)};
                    }
                }
                if (hasErosion) {
                    const float t = clamp01(
                        (erosion.netHeightChangeMeters + 4.0f) / 8.0f);
                    colors[7] = {
                        static_cast<std::uint8_t>(60.0f + 190.0f * t),
                        static_cast<std::uint8_t>(
                            80.0f + 80.0f *
                                       (1.0f - std::fabs(2.0f * t - 1.0f))),
                        static_cast<std::uint8_t>(
                            210.0f * (1.0f - t) + 50.0f)};
                }
                if (hasSurface) {
                    colors[8] = {
                        static_cast<std::uint8_t>(
                            clamp01(surface.soilFertility) * 180.0f),
                        static_cast<std::uint8_t>(
                            clamp01(surface.moisture) * 200.0f),
                        static_cast<std::uint8_t>(
                            clamp01(surface.organicMatter) * 180.0f)};
                    float r = 0.0f, g = 0.0f, b = 0.0f;
                    for (std::size_t i = 0; i < kSurfaceSubstrateCount; ++i) {
                        const float w = surface.materialWeights[i];
                        r += w * substrateColors[i][0];
                        g += w * substrateColors[i][1];
                        b += w * substrateColors[i][2];
                    }
                    colors[9] = {
                        static_cast<std::uint8_t>(std::clamp(r, 0.0f, 255.0f)),
                        static_cast<std::uint8_t>(std::clamp(g, 0.0f, 255.0f)),
                        static_cast<std::uint8_t>(
                            std::clamp(b, 0.0f, 255.0f))};
                }
                if (hasEco) {
                    float r = 0.0f, g = 0.0f, b = 0.0f;
                    for (std::size_t i = 0; i < kEcosystemBiomeCount; ++i) {
                        const float w = eco.biomeWeights[i];
                        r += w * biomeColors[i][0];
                        g += w * biomeColors[i][1];
                        b += w * biomeColors[i][2];
                    }
                    colors[10] = {
                        static_cast<std::uint8_t>(std::clamp(r, 0.0f, 255.0f)),
                        static_cast<std::uint8_t>(std::clamp(g, 0.0f, 255.0f)),
                        static_cast<std::uint8_t>(
                            std::clamp(b, 0.0f, 255.0f))};
                }
                float density = 0.0f;
                if (data.ecosystemField) {
                    for (int f = 0; f < 3; ++f) {
                        EcosystemSpeciesSample s;
                        if (data.ecosystemField->sampleTreeFamily(x, z, f, s) &&
                            s.valid)
                            density = std::max(density, s.density);
                    }
                    EcosystemSpeciesSample gs;
                    if (data.ecosystemField->sampleGroundCover(x, z, gs) &&
                        gs.valid)
                        density = std::max(density, gs.density);
                }
                colors[11] = heat(density);
            }
            {
                const float lx = (x - mn.x) / chunkSize;
                const float lz = (z - mn.z) / chunkSize;
                const float fx = lx - std::floor(lx);
                const float fz = lz - std::floor(lz);
                const float edge = 0.025f;
                if (fx < edge || fx > 1.0f - edge || fz < edge ||
                    fz > 1.0f - edge) {
                    colors[12] = {240, 230, 160};
                } else {
                    const std::uint32_t h = mixHash(
                        static_cast<std::uint32_t>(std::floor(lx)) *
                            73856093u ^
                        static_cast<std::uint32_t>(std::floor(lz)) *
                            19349663u ^
                        0x51ed270bu);
                    colors[12] = {
                        static_cast<std::uint8_t>(36u + (h & 0x7fu)),
                        static_cast<std::uint8_t>(36u + ((h >> 8u) & 0x7fu)),
                        static_cast<std::uint8_t>(
                            36u + ((h >> 16u) & 0x7fu))};
                }
            }
            const std::size_t base =
                (static_cast<std::size_t>(py) *
                     static_cast<std::size_t>(size) +
                 static_cast<std::size_t>(px)) *
                3u;
            for (int m = 0; m < kCount; ++m) {
                const auto& c = colors[static_cast<std::size_t>(m)];
                if (c[0] != 16 || c[1] != 18 || c[2] != 22)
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
                     channelStem(static_cast<WorldGenerationDebugChannel>(m)) +
                     ".ppm",
                 size, size, images[static_cast<std::size_t>(m)]);
    }
    {
        std::ofstream manifestOut(outputDirectory + "/manifest.json");
        manifestOut << documentJsonString(manifest.toJson());
    }
    const double pixelCount = static_cast<double>(size) * size;
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"algorithm\": \"" << (fibonacci ? "fibonacci" : "classic")
         << "\",\n"
         << "  \"world_id\": \"" << manifest.worldId << "\",\n"
         << "  \"config_hash\": \"0x" << std::hex << std::setw(16)
         << std::setfill('0') << manifest.configHash << std::dec << "\",\n"
         << "  \"seed\": " << manifest.seed << ",\n"
         << "  \"generation_ms\": " << generationMs << ",\n"
         << "  \"memory_bytes\": " << data.memoryBytes() << ",\n"
         << "  \"map_size_px\": " << size << ",\n"
         << "  \"debug_pixels_ms\": " << pixelMs << ",\n"
         << "  \"mean_canopy\": "
         << (data.ecosystemField
                 ? data.ecosystemField->meanCanopyCoverage()
                 : 0.0f)
         << ",\n"
         << "  \"mean_erosion_changed_cells\": "
         << (data.erosionField ? data.erosionField->changedCellCount() : 0u)
         << ",\n"
         << "  \"maps\": [\n";
    for (int m = 0; m < kCount; ++m) {
        const auto channel = static_cast<WorldGenerationDebugChannel>(m);
        json << "    {\"name\": \"" << worldGenerationDebugChannelName(channel)
             << "\", \"file\": \"" << channelStem(channel)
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
