// Phase 16 CPU diagnostic map fixture over real persistent insect/soil/fungal
// state. Writes 14 channel PPM maps + summary JSON under logs/insect-ecology/maps.

#include <algorithm>
#include <cmath>
#include <cstdint>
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
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalInitialCondition.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/insects/InsectDebugChannel.hpp"
#include "src/world/insects/InsectDebugMap.hpp"
#include "src/world/insects/InsectEcologyConfig.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"
#include "src/world/insects/InsectMetrics.hpp"
#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"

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
        argc > 1 ? argv[1] : "logs/insect-ecology/maps";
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
    ecfg.preset = EcosystemPreset::Grassland;
    ecfg.initialCondition = EcologicalInitialCondition::PioneerGrassland;
    ecfg.resolutionMeters = 32.0f;
    ecfg.simulationYears = 6.0f;
    ecfg.timeStepYears = 1.0f / 8.0f;
    ecfg.maxSteps = 48;
    ecfg.hierarchicalSimulation = false;
    ecfg.maxOrganisms = 2400;
    ecfg.maxCohorts = 12000;
    ecfg.autoDisturbance = false;
    ecfg.sanitize();
    EcologicalWorld ecology;
    ecology.initialize(ecfg, environment, nullptr, nullptr,
                       defaultEcosystemSpeciesProfiles());
    ecology.simulateToStep(24);
    InsectEcologyConfig icfg;
    icfg.enabled = true;
    icfg.seed = 0x494E5345u;
    icfg.resolutionMeters = 32.0f;
    icfg.regionSizeMeters = 128.0f;
    icfg.timeStepYears = 1.0f / 8.0f;
    icfg.initialSimulationYears = 0.40f;
    icfg.pollinatorDensity = 1.25f;
    icfg.colonyDensity = 1.25f;
    icfg.maxIndividuals = 1400;
    icfg.maxColonies = 120;
    icfg.maxPopulations = 4000;
    icfg.maxNetworkNodes = 800;
    icfg.maxNetworkEdges = 2400;
    icfg.hierarchicalSimulation = false;
    icfg.sanitize();
    InsectEcologyWorld world;
    if (!world.initialize(icfg, environment, nullptr, &ecology,
                          defaultInvertebrateSpeciesProfiles())) {
        std::cerr << "insect ecology init failed: " << world.lastError()
                  << std::endl;
        return 1;
    }
    for (int i = 0; i < 4; ++i) {
        world.step();
        ecology.step();
    }
    const int resolution = 128;
    const InsectMetrics metrics = world.computeMetrics();
    std::ostringstream json;
    json << "{\n  \"resolution\": " << resolution << ",\n";
    json << "  \"worldId\": \"" << world.worldId() << "\",\n";
    json << "  \"timeYears\": " << world.currentTimeYears() << ",\n";
    json << "  \"individuals\": " << world.individualCount() << ",\n";
    json << "  \"colonies\": " << world.colonyCount() << ",\n";
    json << "  \"populations\": " << world.populationCount() << ",\n";
    json << "  \"totalPopulation\": " << world.totalInsectPopulation() << ",\n";
    json << "  \"networkNodes\": " << world.networkNodes().size() << ",\n";
    json << "  \"networkEdges\": " << world.networkEdges().size() << ",\n";
    json << "  \"pollinationSuccess\": " << metrics.pollinationSuccess << ",\n";
    json << "  \"decompositionKg\": " << metrics.decompositionKg << ",\n";
    json << "  \"channels\": [\n";
    std::vector<std::uint32_t> pixels;
    for (int c = 0; c < static_cast<int>(kInsectDebugChannelCount); ++c) {
        const auto channel = static_cast<InsectDebugChannel>(c);
        if (!InsectDebugMap::render(world, channel, resolution, pixels)) {
            std::cerr << "map render failed: "
                      << insectDebugChannelName(channel) << std::endl;
            return 1;
        }
        std::string file = std::string("channel_") + std::to_string(c) + "_" +
            insectDebugChannelName(channel) + ".ppm";
        for (char& ch : file)
            if (ch == ' ' || ch == '/') ch = '_';
        writePpm(std::filesystem::path(outputDir) / file, resolution, pixels);
        json << "    {\"index\": " << c << ", \"name\": \""
             << insectDebugChannelName(channel) << "\", \"file\": \""
             << file << "\"}";
        json << (c + 1 < static_cast<int>(kInsectDebugChannelCount) ? "," : "")
             << "\n";
    }
    json << "  ]\n}\n";
    std::ofstream summary(std::filesystem::path(outputDir) / "summary.json");
    summary << json.str();
    std::cout << json.str();
    return 0;
}
