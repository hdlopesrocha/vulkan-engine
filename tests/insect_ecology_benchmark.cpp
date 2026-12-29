// Phase 16 CPU benchmark for insect/pollinator/soil/fungal ecology:
// increasing population scales, increasing simulation intervals, hierarchical
// vs flat large world, coupled ecology, snapshot/renderer batching/cache,
// metrics and serialization. CPU-only; no GPU resources or rendering work.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/render/passes/insects/InsectRenderer.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalInitialCondition.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/insects/InsectEcologyConfig.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"
#include "src/world/insects/InsectMetrics.hpp"
#include "src/world/insects/InsectRenderSnapshot.hpp"
#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"

namespace {
using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}
long peakRssKiB() {
    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
    return usage.ru_maxrss;
}
std::string cpuModelName() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) return line.substr(colon + 1);
        }
    }
    return "unknown";
}
class RollingTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 120.0f + 50.0f * std::sin(x / 260.0f) *
                            std::cos(z / 300.0f) +
               20.0f * std::sin((x + 0.6f * z) / 140.0f) + 0.01f * x;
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
struct Fixture {
    std::shared_ptr<RollingTerrain> terrain;
    std::shared_ptr<EnvironmentalField> environment;
    std::shared_ptr<ClimateField> climate;
    std::unique_ptr<EcologicalWorld> ecology;
};
Fixture makeFixture(float halfExtent, bool withEcology) {
    Fixture f;
    f.terrain = std::make_shared<RollingTerrain>();
    const BoundingBox bounds(glm::vec3(-halfExtent, -128.0f, -halfExtent),
                             glm::vec3(halfExtent, 900.0f, halfExtent));
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 8192u;
    f.environment = std::make_shared<EnvironmentalField>(
        f.terrain, bounds, envConfig, 0.0f);
    ClimateConfig climateConfig;
    climateConfig.enabled = true;
    climateConfig.resolutionMeters = 64.0f;
    climateConfig.precipitationMmPerYear = 950.0f;
    climateConfig.sanitize();
    f.climate = std::make_shared<ClimateField>(
        f.terrain, bounds, 0.0f, climateConfig, nullptr);
    if (f.environment && f.environment->valid() && f.climate &&
        f.climate->valid())
        f.environment->attachClimateField(f.climate);
    if (withEcology) {
        EcologicalEvolutionConfig ecfg;
        ecfg.enabled = true;
        ecfg.seed = 0xE14A51A7u;
        ecfg.preset = EcosystemPreset::Grassland;
        ecfg.initialCondition = EcologicalInitialCondition::PioneerGrassland;
        ecfg.resolutionMeters = 64.0f;
        ecfg.simulationYears = 4.0f;
        ecfg.timeStepYears = 0.5f;
        ecfg.maxSteps = 8;
        ecfg.hierarchicalSimulation = false;
        ecfg.maxOrganisms = 1600;
        ecfg.maxCohorts = 8000;
        ecfg.autoDisturbance = false;
        ecfg.sanitize();
        f.ecology = std::make_unique<EcologicalWorld>();
        f.ecology->initialize(ecfg, f.environment, nullptr, nullptr,
                              defaultEcosystemSpeciesProfiles());
        f.ecology->simulate();
    }
    return f;
}
struct CaseResult {
    std::string name;
    bool success = false;
    double initMs = 0.0;
    double stepMs = 0.0;
    double snapshotMs = 0.0;
    double rendererMs = 0.0;
    double rendererReuseMs = 0.0;
    double serializeMs = 0.0;
    double deserializeMs = 0.0;
    double metricsMs = 0.0;
    std::size_t individuals = 0u;
    std::size_t colonies = 0u;
    std::size_t populations = 0u;
    std::size_t totalPopulation = 0u;
    std::size_t networkNodes = 0u;
    std::size_t networkEdges = 0u;
    std::size_t snapshotItems = 0u;
    std::uint32_t renderBodies = 0u;
    std::uint32_t renderVisible = 0u;
    std::size_t memoryBytes = 0u;
    std::size_t serializedBytes = 0u;
};
CaseResult runCase(const std::string& name, float halfExtent,
                   float resolution, bool hierarchical, float populationScale,
                   double timeStepYears, int steps, bool withEcology,
                   int maxIndividuals = 4000) {
    CaseResult r;
    r.name = name;
    Fixture f = makeFixture(halfExtent, withEcology);
    InsectEcologyConfig cfg;
    cfg.enabled = true;
    cfg.seed = 0x494E5345u;
    cfg.resolutionMeters = resolution;
    cfg.regionSizeMeters = 512.0f;
    cfg.timeStepYears = timeStepYears;
    cfg.initialSimulationYears = 0.25f;
    cfg.pollinatorDensity = populationScale;
    cfg.insectPopulationScale = populationScale;
    cfg.colonyDensity = populationScale;
    cfg.soilActivityScale = 1.0f;
    cfg.decompositionScale = 1.0f;
    cfg.herbivoryScale = 1.0f;
    cfg.fungalActivityScale = 1.0f;
    cfg.mycorrhizalNetworkScale = 1.0f;
    cfg.maxIndividuals = maxIndividuals;
    cfg.maxColonies = 200;
    cfg.maxPopulations = 12000;
    cfg.maxNetworkNodes = 2000;
    cfg.maxNetworkEdges = 6000;
    cfg.hierarchicalSimulation = hierarchical;
    cfg.detailedRadiusMeters = 512.0f;
    cfg.cohortRadiusMeters = 1536.0f;
    cfg.detailCenterX = 0.0f;
    cfg.detailCenterZ = 0.0f;
    cfg.renderQuality = 2;
    cfg.maxRenderBodies = 1000;
    cfg.nearLodDistanceMeters = 60.0f;
    cfg.farLodDistanceMeters = 300.0f;
    cfg.sanitize();
    InsectEcologyWorld world;
    const auto initStart = Clock::now();
    r.success = world.initialize(cfg, f.environment, nullptr,
                                 f.ecology.get(),
                                 defaultInvertebrateSpeciesProfiles());
    r.initMs = msSince(initStart);
    if (!r.success) return r;
    InsectMetrics m = world.computeMetrics();
    r.individuals = world.individualCount();
    r.colonies = world.colonyCount();
    r.populations = world.populationCount();
    r.totalPopulation = m.totalInsects;
    r.networkNodes = world.networkNodes().size();
    r.networkEdges = world.networkEdges().size();
    const auto stepStart = Clock::now();
    for (int i = 0; i < steps; ++i) {
        if (!world.step()) { r.success = false; return r; }
    }
    r.stepMs = msSince(stepStart) / static_cast<double>(steps);
    m = world.computeMetrics();
    r.individuals = world.individualCount();
    r.colonies = world.colonyCount();
    r.populations = world.populationCount();
    r.totalPopulation = m.totalInsects;
    r.networkNodes = world.networkNodes().size();
    r.networkEdges = world.networkEdges().size();
    const auto metricStart = Clock::now();
    world.clearMetricsCache();
    (void)world.computeMetrics();
    r.metricsMs = msSince(metricStart);
    const auto snapStart = Clock::now();
    auto snapshot = world.createRenderSnapshot();
    r.snapshotMs = msSince(snapStart);
    r.snapshotItems = snapshot ? snapshot->items().size() : 0u;
    if (snapshot && snapshot->valid() && !snapshot->items().empty()) {
        const InsectRenderItem& first = snapshot->items().front();
        const glm::vec3 target(first.position.x, first.elevationMeters,
                               first.position.y);
        const glm::vec3 cam = target + glm::vec3(0.0f, 4.0f, 80.0f);
        const glm::mat4 view = glm::lookAt(cam, target,
                                           glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 proj = glm::perspective(
            glm::radians(60.0f), 1.0f, 0.05f, 8000.0f);
        const glm::mat4 viewProj = proj * view;
        InsectRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        const auto renderStart = Clock::now();
        renderer.build(*snapshot, world.profiles(), viewProj, cam, bodies);
        r.rendererMs = msSince(renderStart);
        r.renderBodies = static_cast<std::uint32_t>(bodies.size());
        r.renderVisible = renderer.stats().visibleItems;
        const auto reuseStart = Clock::now();
        renderer.build(*snapshot, world.profiles(), viewProj, cam, bodies);
        r.rendererReuseMs = msSince(reuseStart);
    }
    const auto serStart = Clock::now();
    const std::string serialized = world.serialize();
    r.serializeMs = msSince(serStart);
    r.serializedBytes = serialized.size();
    InsectEcologyWorld restored;
    const auto deserStart = Clock::now();
    (void)restored.deserialize(serialized, f.environment, nullptr,
                               f.ecology.get(),
                               defaultInvertebrateSpeciesProfiles());
    r.deserializeMs = msSince(deserStart);
    r.memoryBytes = world.memoryBytes();
    return r;
}
} // namespace

int main(int argc, char** argv) {
    std::vector<CaseResult> results;
    results.push_back(runCase("density_0.5x_512m", 256.0f, 32.0f, false,
                              0.5f, 1.0 / 12.0, 8, false));
    results.push_back(runCase("density_1x_512m", 256.0f, 32.0f, false,
                              1.0f, 1.0 / 12.0, 8, false));
    results.push_back(runCase("density_2x_512m", 256.0f, 32.0f, false,
                              2.0f, 1.0 / 12.0, 8, false));
    results.push_back(runCase("density_4x_512m", 256.0f, 32.0f, false,
                              4.0f, 1.0 / 12.0, 8, false));
    results.push_back(runCase("interval_1_24yr", 256.0f, 32.0f, false, 1.0f,
                              1.0 / 24.0, 8, false));
    results.push_back(runCase("interval_1_12yr", 256.0f, 32.0f, false, 1.0f,
                              1.0 / 12.0, 8, false));
    results.push_back(runCase("interval_1_6yr", 256.0f, 32.0f, false, 1.0f,
                              1.0 / 6.0, 8, false));
    results.push_back(runCase("interval_1_2yr", 256.0f, 32.0f, false, 1.0f,
                              0.5, 8, false));
    results.push_back(runCase("hierarchical_2048m", 1024.0f, 64.0f, true,
                              1.0f, 1.0 / 12.0, 6, false, 3000));
    results.push_back(runCase("flat_2048m", 1024.0f, 64.0f, false, 1.0f,
                              1.0 / 12.0, 6, false, 3000));
    results.push_back(runCase("ecology_coupled_512m", 256.0f, 32.0f, true,
                              1.0f, 1.0 / 12.0, 8, true, 2000));

    std::ostringstream json;
    json << std::fixed << std::setprecision(3);
    json << "{\n";
    json << "  \"phase\": \"Phase 16 Insect Ecology, Pollination, Soil and Fungal Networks\",\n";
    json << "  \"cpu\": \"" << cpuModelName() << "\",\n";
    json << "  \"peakRssKiB\": " << peakRssKiB() << ",\n";
    json << "  \"cases\": [\n";
    for (std::size_t i = 0; i < results.size(); ++i) {
        const CaseResult& r = results[i];
        json << "    {\n";
        json << "      \"name\": \"" << r.name << "\",\n";
        json << "      \"success\": " << (r.success ? "true" : "false") << ",\n";
        json << "      \"initMs\": " << r.initMs << ",\n";
        json << "      \"stepMs\": " << r.stepMs << ",\n";
        json << "      \"snapshotMs\": " << r.snapshotMs << ",\n";
        json << "      \"rendererMs\": " << r.rendererMs << ",\n";
        json << "      \"rendererReuseMs\": " << r.rendererReuseMs << ",\n";
        json << "      \"serializeMs\": " << r.serializeMs << ",\n";
        json << "      \"deserializeMs\": " << r.deserializeMs << ",\n";
        json << "      \"metricsMs\": " << r.metricsMs << ",\n";
        json << "      \"individuals\": " << r.individuals << ",\n";
        json << "      \"colonies\": " << r.colonies << ",\n";
        json << "      \"populations\": " << r.populations << ",\n";
        json << "      \"totalPopulation\": " << r.totalPopulation << ",\n";
        json << "      \"networkNodes\": " << r.networkNodes << ",\n";
        json << "      \"networkEdges\": " << r.networkEdges << ",\n";
        json << "      \"snapshotItems\": " << r.snapshotItems << ",\n";
        json << "      \"renderBodies\": " << r.renderBodies << ",\n";
        json << "      \"renderVisible\": " << r.renderVisible << ",\n";
        json << "      \"memoryBytes\": " << r.memoryBytes << ",\n";
        json << "      \"serializedBytes\": " << r.serializedBytes << "\n";
        json << "    }" << (i + 1 < results.size() ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    const std::string text = json.str();
    std::cout << text;
    if (argc > 1) {
        std::ofstream out(argv[1]);
        out << text;
    }
    for (const CaseResult& r : results)
        if (!r.success) return 1;
    return 0;
}
