// Phase 15 CPU diagnostic map fixture over real persistent wildlife state.
// Writes 12 channel PPM maps + a summary JSON under logs/wildlife-ecosystem/maps.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalInitialCondition.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/wildlife/WildlifeConfig.hpp"
#include "src/world/wildlife/WildlifeDebugChannel.hpp"
#include "src/world/wildlife/WildlifeDebugMap.hpp"
#include "src/world/wildlife/WildlifeMetrics.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"

namespace {
class RollingTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 100.0f + 30.0f * std::sin(x / 180.0f) *
                            std::cos(z / 200.0f) +
               10.0f * std::sin((x + 0.5f * z) / 90.0f);
    }
    float distance(const glm::vec3& p) const override {
        return p.y - getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
};
void writePpm(const std::filesystem::path& path, int size,
              const std::vector<std::uint32_t>& pixels) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << size << " " << size << "\n255\n";
    for (std::uint32_t rgba : pixels) {
        const char bytes[3] = {
            static_cast<char>(rgba & 0xffu),
            static_cast<char>((rgba >> 8u) & 0xffu),
            static_cast<char>((rgba >> 16u) & 0xffu)};
        out.write(bytes, 3);
    }
}
} // namespace

int main(int argc, char** argv) {
    const std::string outputDir =
        argc > 1 ? argv[1] : "logs/wildlife-ecosystem/maps";
    std::filesystem::create_directories(outputDir);
    const float half = 256.0f;
    auto terrain = std::make_shared<RollingTerrain>();
    const BoundingBox bounds(glm::vec3(-half, -64.0f, -half),
                             glm::vec3(half, 420.0f, half));
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 4096u;
    auto environment = std::make_shared<EnvironmentalField>(
        terrain, bounds, envConfig, 0.0f);
    ClimateConfig climateConfig;
    climateConfig.enabled = true;
    climateConfig.resolutionMeters = 64.0f;
    climateConfig.precipitationMmPerYear = 950.0f;
    climateConfig.sanitize();
    auto climate = std::make_shared<ClimateField>(
        terrain, bounds, 0.0f, climateConfig, nullptr);
    environment->attachClimateField(climate);
    EcologicalEvolutionConfig ecfg;
    ecfg.enabled = true;
    ecfg.seed = 0xE14A51A7u;
    ecfg.preset = EcosystemPreset::TemperateMixedForest;
    ecfg.initialCondition = EcologicalInitialCondition::YoungWoodland;
    ecfg.resolutionMeters = 32.0f;
    ecfg.simulationYears = 8.0f;
    ecfg.timeStepYears = 4.0f;
    ecfg.maxSteps = 2;
    ecfg.hierarchicalSimulation = false;
    ecfg.maxOrganisms = 2400;
    ecfg.maxCohorts = 12000;
    ecfg.autoDisturbance = false;
    ecfg.sanitize();
    EcologicalWorld ecology;
    ecology.initialize(ecfg, environment, nullptr, nullptr,
                       defaultEcosystemSpeciesProfiles());
    ecology.simulate();

    WildlifeConfig wcfg;
    wcfg.enabled = true;
    wcfg.seed = 0x57494C44u;
    wcfg.resolutionMeters = 32.0f;
    wcfg.regionSizeMeters = 128.0f;
    wcfg.timeStepYears = 1.0 / 12.0;
    wcfg.initialSimulationYears = 3.0f;
    wcfg.populationDensity = 1.25f;
    wcfg.maxIndividuals = 700;
    wcfg.maxCohorts = 2000;
    wcfg.maxGroups = 128;
    wcfg.hierarchicalSimulation = false;
    wcfg.sanitize();
    WildlifeWorld world;
    if (!world.initialize(wcfg, environment, nullptr, &ecology,
                          defaultWildlifeSpeciesProfiles())) {
        std::cerr << "wildlife init failed: " << world.lastError()
                  << std::endl;
        return 1;
    }
    const int resolution = 128;
    const WildlifeMetrics metrics = world.computeMetrics();
    std::ostringstream json;
    json << "{\n  \"resolution\": " << resolution << ",\n";
    json << "  \"worldId\": \"" << world.worldId() << "\",\n";
    json << "  \"timeYears\": " << world.currentTimeYears() << ",\n";
    json << "  \"population\": " << metrics.totalPopulation << ",\n";
    json << "  \"individuals\": " << world.individualCount() << ",\n";
    json << "  \"cohorts\": " << world.cohortCount() << ",\n";
    json << "  \"groups\": " << world.groupCount() << ",\n";
    json << "  \"carcasses\": " << world.carcassCount() << ",\n";
    json << "  \"routes\": " << world.migrationRoutes().size() << ",\n";
    json << "  \"births\": " << metrics.births << ",\n";
    json << "  \"deaths\": " << metrics.deaths << ",\n";
    json << "  \"predationDeaths\": " << metrics.predationDeaths << ",\n";
    json << "  \"channels\": [\n";
    std::vector<std::uint32_t> pixels;
    for (int c = 0; c < static_cast<int>(kWildlifeDebugChannelCount); ++c) {
        const auto channel = static_cast<WildlifeDebugChannel>(c);
        if (!WildlifeDebugMap::render(world, channel, resolution, pixels)) {
            std::cerr << "map render failed: "
                      << wildlifeDebugChannelName(channel) << std::endl;
            return 1;
        }
        const std::string file = std::string("channel_") +
            std::to_string(c) + "_" + wildlifeDebugChannelName(channel) +
            ".ppm";
        for (char& ch : const_cast<std::string&>(file))
            if (ch == ' ' || ch == '/') ch = '_';
        writePpm(std::filesystem::path(outputDir) / file, resolution, pixels);
        json << "    {\"index\": " << c << ", \"name\": \""
             << wildlifeDebugChannelName(channel) << "\", \"file\": \""
             << file << "\"}";
        json << (c + 1 < static_cast<int>(kWildlifeDebugChannelCount) ? "," : "")
             << "\n";
    }
    json << "  ]\n}\n";
    std::ofstream summary(std::filesystem::path(outputDir) / "summary.json");
    summary << json.str();
    std::cout << json.str();
    return 0;
}
