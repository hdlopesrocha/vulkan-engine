// Phase 15 CPU benchmark for persistent wildlife and animal ecosystem:
// hierarchical/flat scaling, high-density 4096 m world, ecology-coupled
// feeding, snapshot/renderer batching/LOD/cache, metrics and serialization.
// CPU-only; no GPU resources or rendering work.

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
#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalInitialCondition.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/wildlife/WildlifeConfig.hpp"
#include "src/world/wildlife/WildlifeMetrics.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"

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
    applyClimatePreset(ClimatePreset::Temperate, climateConfig);
    climateConfig.enabled = true;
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
        ecfg.preset = EcosystemPreset::TemperateMixedForest;
        ecfg.initialCondition = EcologicalInitialCondition::YoungWoodland;
        ecfg.resolutionMeters = 64.0f;
        ecfg.simulationYears = 12.0f;
        ecfg.timeStepYears = 4.0f;
        ecfg.maxSteps = 3;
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
    std::size_t population = 0u;
    std::size_t individuals = 0u;
    std::size_t cohorts = 0u;
    std::size_t groups = 0u;
    std::size_t carcasses = 0u;
    std::size_t snapshotAnimals = 0u;
    std::uint32_t renderBodies = 0u;
    std::uint32_t renderVisible = 0u;
    std::size_t memoryBytes = 0u;
    std::size_t serializedBytes = 0u;
};
CaseResult runCase(const std::string& name, float halfExtent, float resolution,
                   bool hierarchical, float density, int maxIndividuals,
                   bool withEcology, int steps) {
    CaseResult r;
    r.name = name;
    Fixture f = makeFixture(halfExtent, withEcology);
    WildlifeConfig cfg;
    cfg.enabled = true;
    cfg.seed = 0x57494C44u;
    cfg.resolutionMeters = resolution;
    cfg.regionSizeMeters = 512.0f;
    cfg.timeStepYears = 1.0 / 12.0;
    cfg.populationDensity = density;
    cfg.maxIndividuals = maxIndividuals;
    cfg.maxCohorts = 4000;
    cfg.maxGroups = 256;
    cfg.hierarchicalSimulation = hierarchical;
    cfg.detailedRadiusMeters = 512.0f;
    cfg.cohortRadiusMeters = 1536.0f;
    cfg.detailCenterX = 0.0f;
    cfg.detailCenterZ = 0.0f;
    cfg.renderQuality = 2;
    cfg.maxRenderBodies = 1200;
    cfg.nearLodDistanceMeters = 120.0f;
    cfg.farLodDistanceMeters = 600.0f;
    cfg.sanitize();
    WildlifeWorld world;
    const auto initStart = Clock::now();
    r.success = world.initialize(cfg, f.environment, nullptr, f.ecology.get(),
                                 defaultWildlifeSpeciesProfiles());
    r.initMs = msSince(initStart);
    if (!r.success) return r;
    WildlifeMetrics m = world.computeMetrics();
    r.population = m.totalPopulation;
    r.individuals = world.individualCount();
    r.cohorts = world.cohortCount();
    r.groups = world.groupCount();
    const auto stepStart = Clock::now();
    for (int i = 0; i < steps; ++i) {
        if (!world.step()) { r.success = false; return r; }
    }
    r.stepMs = msSince(stepStart) / static_cast<double>(steps);
    m = world.computeMetrics();
    r.population = m.totalPopulation;
    r.individuals = world.individualCount();
    r.cohorts = world.cohortCount();
    r.groups = world.groupCount();
    r.carcasses = world.carcassCount();
    const auto metricStart = Clock::now();
    world.clearMetricsCache();
    (void)world.computeMetrics();
    r.metricsMs = msSince(metricStart);
    const auto snapStart = Clock::now();
    auto snapshot = world.createRenderSnapshot();
    r.snapshotMs = msSince(snapStart);
    r.snapshotAnimals = snapshot ? snapshot->animals().size() : 0u;
    if (snapshot && snapshot->valid() && !snapshot->animals().empty()) {
        const WildlifeRenderAnimal& first = snapshot->animals().front();
        const glm::vec3 target(first.position.x, first.elevationMeters,
                               first.position.y);
        const glm::vec3 cam = target + glm::vec3(0.0f, 4.0f, 160.0f);
        const glm::mat4 view = glm::lookAt(cam, target,
                                           glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 proj = glm::perspective(
            glm::radians(60.0f), 1.0f, 0.1f, 8000.0f);
        const glm::mat4 viewProj = proj * view;
        WildlifeRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        const auto renderStart = Clock::now();
        renderer.build(*snapshot, world.profiles(), viewProj, cam, bodies);
        r.rendererMs = msSince(renderStart);
        r.renderBodies = static_cast<std::uint32_t>(bodies.size());
        r.renderVisible = renderer.stats().visibleAnimals;
        const auto reuseStart = Clock::now();
        renderer.build(*snapshot, world.profiles(), viewProj, cam, bodies);
        r.rendererReuseMs = msSince(reuseStart);
    }
    const auto serStart = Clock::now();
    const std::string serialized = world.serialize();
    r.serializeMs = msSince(serStart);
    r.serializedBytes = serialized.size();
    WildlifeWorld restored;
    const auto deserStart = Clock::now();
    (void)restored.deserialize(serialized, f.environment, nullptr,
                               f.ecology.get(),
                               defaultWildlifeSpeciesProfiles());
    r.deserializeMs = msSince(deserStart);
    r.memoryBytes = world.memoryBytes();
    return r;
}
} // namespace

int main(int argc, char** argv) {
    std::vector<CaseResult> results;
    results.push_back(runCase("hierarchical_2048m", 1024.0f, 64.0f, true,
                              1.0f, 2000, false, 6));
    results.push_back(runCase("flat_2048m", 1024.0f, 64.0f, false, 1.0f,
                              2000, false, 6));
    results.push_back(runCase("hierarchical_4096m_dense", 2048.0f, 64.0f,
                              true, 2.0f, 2000, false, 6));
    results.push_back(runCase("ecology_coupled_512m", 256.0f, 32.0f, true,
                              1.0f, 800, true, 12));

    std::ostringstream json;
    json << std::fixed << std::setprecision(3);
    json << "{\n";
    json << "  \"phase\": \"Phase 15 Persistent Wildlife and Animal Ecosystem\",\n";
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
        json << "      \"population\": " << r.population << ",\n";
        json << "      \"individuals\": " << r.individuals << ",\n";
        json << "      \"cohorts\": " << r.cohorts << ",\n";
        json << "      \"groups\": " << r.groups << ",\n";
        json << "      \"carcasses\": " << r.carcasses << ",\n";
        json << "      \"snapshotAnimals\": " << r.snapshotAnimals << ",\n";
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
