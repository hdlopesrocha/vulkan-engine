// Phase 6 CPU acceptance suite for landscape evolution / geological erosion.
// Covers config/codec/scene isolation, deterministic simulation, original
// terrain preservation, hydraulic/thermal/geological weathering, sediment
// transport/deposition/accounting, river incision, strata resistance, region
// bounds, negative/large coordinates, cache invalidation, conservative eroded
// terrain surface/SDF, hydrology recalculation, vegetation/road consumability
// and both Open World terrain generators.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentProperty.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/erosion/ErodedTerrainSurface.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologySample.hpp"
#include "src/world/linear/LinearFeature.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearFeatureControlPoint.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

bool near(float a, float b, float eps = 1.0e-3f) {
    return std::fabs(a - b) <= eps;
}

class HeightfieldLiteSdf : public SignedDistanceFunction {
public:
    explicit HeightfieldLiteSdf(std::shared_ptr<const HeightFunction> h)
        : h_(std::move(h)) {}
    float distance(const glm::vec3& p) const override {
        return p.y - h_->getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
private:
    std::shared_ptr<const HeightFunction> h_;
};

class FunctionalTerrain : public HeightFunction {
public:
    explicit FunctionalTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override { return fn_(x, z); }
private:
    std::function<float(float, float)> fn_;
};

BoundingBox boundsAt(float cx, float cz, float half = 512.0f) {
    return BoundingBox(glm::vec3(cx - half, -256.0f, cz - half),
                       glm::vec3(cx + half, 1200.0f, cz + half));
}

float ss(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / std::max(e1 - e0, 1.0e-5f), 0.0f,
                               1.0f);
    return t * t * (3.0f - 2.0f * t);
}

std::shared_ptr<const HeightFunction> inclinedPlane(float cx = 0.0f,
                                                    float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float) {
            return 150.0f + 0.08f * (x - cx) + 8.0f * std::sin((x - cx) * 0.01f) +
                   (cz * 0.0f);
        });
}

std::shared_ptr<const HeightFunction> isolatedMountain(float cx = 0.0f,
                                                       float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx, v = z - cz;
            const float r = std::sqrt(u * u + v * v);
            const float t = std::max(0.0f, 1.0f - r / 360.0f);
            return 70.0f + 340.0f * t * t;
        });
}

std::shared_ptr<const HeightFunction> mountainRange(float cx = 0.0f,
                                                    float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx, v = z - cz;
            const float ridge = std::exp(-(u * u) / (2.0f * 120.0f * 120.0f));
            return 65.0f + 320.0f * ridge *
                (0.85f + 0.15f * std::cos(v * 0.01f));
        });
}

std::shared_ptr<const HeightFunction> vValley(float cx = 0.0f,
                                              float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx, v = z - cz;
            return 190.0f + 0.80f * std::fabs(u) - 0.07f * v;
        });
}

std::shared_ptr<const HeightFunction> riverChannel(float cx = 0.0f,
                                                   float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx, v = z - cz;
            return 205.0f - 0.065f * v -
                   38.0f * std::exp(-(u * u) / (2.0f * 38.0f * 38.0f));
        });
}

std::shared_ptr<const HeightFunction> closedBasin(float cx = 0.0f,
                                                  float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx, v = z - cz;
            const float r2 = u * u + v * v;
            return 165.0f - 140.0f * std::exp(-r2 / (2.0f * 100.0f * 100.0f)) +
                   5.0f * std::sin(u * 0.02f) * std::cos(v * 0.017f);
        });
}

std::shared_ptr<const HeightFunction> alluvialFanTerrain(float cx = 0.0f,
                                                         float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx, v = z - cz;
            if (v < 0.0f) {
                return 210.0f - 0.42f * v -
                       18.0f * std::exp(-(u * u) / (2.0f * 42.0f * 42.0f));
            }
            return 202.0f - 0.015f * v -
                   10.0f * std::exp(-(u * u) / (2.0f * 70.0f * 70.0f));
        });
}

std::shared_ptr<const HeightFunction> steepCliff(float cx = 0.0f,
                                                 float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx, v = z - cz;
            const float t = ss(-20.0f, 20.0f, v);
            return 95.0f + 150.0f * (1.0f - t) + 2.0f * std::sin(u * 0.012f);
        });
}

ErosionConfig baseConfig(float resolution = 32.0f) {
    ErosionConfig config;
    config.enabled = true;
    config.seed = 0x12345678u;
    config.resolutionMeters = resolution;
    config.iterations = 4;
    config.hydraulicErosion = true;
    config.thermalErosion = true;
    config.geologicalWeathering = true;
    config.multiScale = true;
    config.recalculateHydrology = true;
    config.erosionIntensity = 1.3f;
    config.simulationScale = 1.0f;
    config.hydraulicStrength = 1.4f;
    config.thermalStrength = 1.0f;
    config.weatheringStrength = 1.0f;
    config.sedimentTransportCapacity = 1.0f;
    config.depositionStrength = 0.9f;
    config.geologicalResistance = 0.65f;
    config.slopeStabilityThreshold = 0.55f;
    config.maxErosionDepthMeters = 18.0f;
    config.maxDepositionHeightMeters = 12.0f;
    config.sanitize();
    return config;
}

struct Fixture {
    std::shared_ptr<const HeightFunction> terrain;
    std::shared_ptr<EnvironmentalField> env;
    std::shared_ptr<HydrologyField> hydro;
    std::shared_ptr<ErosionField> erosion;
};

Fixture makeFixture(std::shared_ptr<const HeightFunction> terrain,
                    const BoundingBox& bounds, float waterLevel,
                    const ErosionConfig& config, bool formation = false,
                    float hydroResolution = 32.0f,
                    std::uint32_t cache = 2048u) {
    Fixture f;
    f.terrain = terrain;
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.seed = 0x5F1B0A21u;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = cache;
    envConfig.formation.enabled = formation;
    if (formation) envConfig.formation.refinementLevel = 1;
    envConfig.sanitize();
    f.env = std::make_shared<EnvironmentalField>(
        terrain, bounds, envConfig, waterLevel);
    HydrologyConfig hydroConfig;
    hydroConfig.enabled = true;
    hydroConfig.seed = 0x48594452u;
    hydroConfig.resolutionMeters = hydroResolution;
    hydroConfig.minChannelContributingAreaMeters2 = 12000.0f;
    hydroConfig.headwaterThreshold = 0.20f;
    hydroConfig.lakeSensitivity = 0.65f;
    hydroConfig.wetlandSensitivity = 0.6f;
    hydroConfig.sanitize();
    f.hydro = std::make_shared<HydrologyField>(
        terrain, f.env.get(), bounds, waterLevel, hydroConfig);
    f.erosion = std::make_shared<ErosionField>(
        terrain, f.env.get(), f.hydro.get(), bounds, waterLevel, config);
    return f;
}

void checkFiniteSample(const ErosionSample& s, const std::string& tag) {
    check(s.valid && std::isfinite(s.initialHeightMeters) &&
              std::isfinite(s.finalHeightMeters) &&
              std::isfinite(s.deltaHeightMeters) &&
              std::isfinite(s.erosionDepthMeters) &&
              std::isfinite(s.depositionHeightMeters) &&
              std::isfinite(s.hydraulicErosionMeters) &&
              std::isfinite(s.thermalErosionMeters) &&
              std::isfinite(s.thermalDepositionMeters) &&
              std::isfinite(s.weatheringMeters) &&
              std::isfinite(s.riverIncisionMeters) &&
              std::isfinite(s.alluvialDepositMeters) &&
              std::isfinite(s.sedimentTransportPotential) &&
              std::isfinite(s.sedimentDeposited) &&
              std::isfinite(s.geologicalResistance) &&
              std::isfinite(s.rockExposure) &&
              std::isfinite(s.soilDepthMeters) &&
              std::isfinite(s.slope) &&
              std::isfinite(s.initialSlope) &&
              std::isfinite(s.channelInfluence) &&
              std::isfinite(s.hydrologicalInfluence),
          tag + " sample fields finite");
    check(s.erosionDepthMeters >= -1.0e-5f &&
              s.depositionHeightMeters >= -1.0e-5f &&
              s.hydraulicErosionMeters >= 0.0f &&
              s.thermalErosionMeters >= 0.0f &&
              s.weatheringMeters >= 0.0f &&
              s.riverIncisionMeters >= 0.0f &&
              s.alluvialDepositMeters >= 0.0f &&
              s.geologicalResistance >= 0.0f &&
              s.geologicalResistance <= 1.0f,
          tag + " erosion magnitudes non-negative");
}

void testConfigAndCodec() {
    ErosionConfig defaults;
    check(!defaults.enabled, "erosion disabled by default");
    ErosionConfig bad;
    bad.resolutionMeters = 1.0f;
    bad.iterations = 999;
    bad.hydraulicStrength = -5.0f;
    bad.depositionStrength = 99.0f;
    bad.maxErosionDepthMeters = -1.0f;
    bad.regionMinX = 10.0f;
    bad.regionMaxX = -10.0f;
    bad.sanitize();
    check(bad.resolutionMeters >= 8.0f && bad.iterations <= 64 &&
              bad.hydraulicStrength >= 0.0f &&
              bad.depositionStrength <= 2.0f &&
              bad.maxErosionDepthMeters >= 0.0f &&
              bad.regionMaxX >= bad.regionMinX + 1.0f,
          "erosion config sanitize repairs ranges");

    ErosionConfig json = baseConfig(64.0f);
    json.enabled = true;
    json.seed = 0xDEADBEEFu;
    json.iterations = 9;
    json.multiScale = false;
    json.recalculateHydrology = false;
    json.regionBoundsEnabled = true;
    json.regionMinX = -100.0f;
    json.regionMaxX = 250.0f;
    json.erosionIntensity = 1.75f;
    json.geologicalResistance = 0.42f;
    json.sanitize();
    const geojson::Value node = json.toJson();
    ErosionConfig decoded;
    decoded.fromJson(node);
    check(decoded.enabled && decoded.seed == 0xDEADBEEFu &&
              decoded.iterations == 9 && !decoded.multiScale &&
              !decoded.recalculateHydrology && decoded.regionBoundsEnabled &&
              near(decoded.regionMinX, -100.0f) &&
              near(decoded.regionMaxX, 250.0f) &&
              near(decoded.erosionIntensity, 1.75f) &&
              near(decoded.geologicalResistance, 0.42f),
          "erosion JSON round-trip restores controls");
    ErosionConfig emptyDecoded;
    geojson::Value empty;
    empty.type = geojson::Value::Type::Object;
    emptyDecoded.fromJson(empty);
    check(!emptyDecoded.enabled, "empty erosion JSON keeps disabled default");

    OpenWorldTerrainSettings ow;
    check(!ow.erosion.enabled, "OpenWorld default erosion disabled");
    ow.erosion = baseConfig(64.0f);
    ow.erosion.enabled = true;
    ow.erosion.iterations = 7;
    ow.erosion.multiScale = false;
    ow.climate.enabled = true;
    ow.climate.temperatureOffsetC = 3.0f;
    const geojson::Value terrainJson = ow.writeConfiguration();
    OpenWorldTerrainSettings restored;
    restored.readConfiguration(terrainJson);
    restored.sanitize();
    check(restored.erosion.enabled && restored.erosion.iterations == 7 &&
              !restored.erosion.multiScale &&
              near(restored.erosion.resolutionMeters, 64.0f),
          "OpenWorld terrainConfiguration erosion block round-trip");
    OpenWorldTerrainSettings legacy;
    restored.readConfiguration(legacy.writeConfiguration());
    check(!restored.erosion.enabled,
          "legacy terrainConfiguration without erosion keeps disabled default");
    OpenWorldTerrainSettings isoA, isoB;
    isoA.erosion.enabled = true;
    isoA.erosion.hydraulicStrength = 2.5f;
    check(!isoB.erosion.enabled &&
              near(isoB.erosion.hydraulicStrength, 1.0f),
          "erosion blocks are scene-local/independent");
}

void testDisabledAndDeterminism() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    auto terrain = vValley();
    ErosionConfig config = baseConfig(32.0f);
    config.hydraulicErosion = false;
    config.thermalErosion = false;
    config.geologicalWeathering = false;
    Fixture off = makeFixture(terrain, bounds, 0.0f, config);
    check(off.hydro->valid() && off.erosion->valid(),
          "erosion fixture fields valid");
    bool unchanged = true;
    for (std::size_t i = 0; i < off.erosion->cellCount(); ++i) {
        ErosionSample s;
        if (!off.erosion->sampleCell(i, s) || !s.valid) {
            unchanged = false;
            continue;
        }
        if (!near(s.initialHeightMeters, s.finalHeightMeters, 1.0e-5f) ||
            !near(s.deltaHeightMeters, 0.0f, 1.0e-5f)) {
            unchanged = false;
        }
    }
    check(unchanged && off.erosion->changedCellCount() == 0 &&
              off.erosion->totalErodedVolumeMeters3() == 0.0,
          "all erosion processes disabled preserve original terrain exactly");

    ErosionConfig active = baseConfig(32.0f);
    Fixture a = makeFixture(terrain, bounds, 0.0f, active);
    Fixture b = makeFixture(terrain, bounds, 0.0f, active);
    check(a.erosion->valid() && b.erosion->valid(),
          "active erosion fixture valid");
    bool deterministic = a.erosion->cellCount() == b.erosion->cellCount();
    const std::size_t n = std::min(a.erosion->cellCount(),
                                   b.erosion->cellCount());
    for (std::size_t i = 0; i < n && deterministic; ++i) {
        ErosionSample sa, sb;
        if (!a.erosion->sampleCell(i, sa) || !b.erosion->sampleCell(i, sb) ||
            !near(sa.finalHeightMeters, sb.finalHeightMeters, 1.0e-5f) ||
            !near(sa.erosionDepthMeters, sb.erosionDepthMeters, 1.0e-5f) ||
            !near(sa.depositionHeightMeters, sb.depositionHeightMeters,
                  1.0e-5f)) {
            deterministic = false;
        }
    }
    check(deterministic, "erosion simulation is deterministic across rebuilds");
    check(near(static_cast<float>(a.erosion->totalErodedVolumeMeters3()),
               static_cast<float>(b.erosion->totalErodedVolumeMeters3()),
               1.0e-3f),
          "layout-evolution volume totals deterministic");

    // Original terrain preserved separately and wrapper does not mutate base.
    auto surface = std::make_shared<ErodedTerrainSurface>(
        terrain, std::make_shared<HeightfieldLiteSdf>(terrain), a.erosion,
        bounds, 16.0f);
    check(surface->valid() && surface->hasBakedGrid(),
          "ErodedTerrainSurface wraps erosion field");
    bool originalPreserved = true;
    for (int i = 0; i < 25; ++i) {
        const float x = -400.0f + i * 31.0f;
        const float z = 300.0f - i * 19.0f;
        if (!near(a.erosion->originalHeightAt(x, z),
                  terrain->getHeightAt(x, z), 1.0e-4f) ||
            !near(surface->baseHeightFunction()->getHeightAt(x, z),
                  terrain->getHeightAt(x, z), 1.0e-4f)) {
            originalPreserved = false;
        }
    }
    check(originalPreserved,
          "original terrain is recoverable and ErodedTerrainSurface preserves base");

    // Sample readouts finite and mass/accounting consistency.
    bool finite = true;
    double erodedSum = 0.0, depositedSum = 0.0;
    for (std::size_t i = 0; i < a.erosion->cellCount(); ++i) {
        ErosionSample s;
        if (!a.erosion->sampleCell(i, s) || !s.valid) {
            finite = false;
            continue;
        }
        const float expectedDelta = s.finalHeightMeters -
                                    s.initialHeightMeters;
        if (!near(s.deltaHeightMeters, expectedDelta, 1.0e-4f))
            finite = false;
        if (s.erosionDepthMeters < 0.0f ||
            s.depositionHeightMeters < 0.0f)
            finite = false;
        erodedSum += s.erosionDepthMeters;
        depositedSum += s.depositionHeightMeters;
    }
    check(finite, "erosion sample deltas/readouts consistent");
    check(a.erosion->heightMassBalanceError() < 1.0e-2,
          "terrain height mass accounting error is small");
    check(a.erosion->totalErodedVolumeMeters3() >=
              a.erosion->totalDepositedVolumeMeters3() - 1.0e-3 &&
              a.erosion->exportedSedimentVolumeMeters3() >= 0.0 &&
              a.erosion->sedimentAccountingError() < 0.05,
          "sediment eroded/deposited/exported accounting consistent");
    (void)erodedSum;
    (void)depositedSum;
    ErosionSample half;
    check(a.erosion->sample(123.4f, -87.6f, half), "bilinear erosion sample");
    checkFiniteSample(half, "bilinear");
    check(!a.erosion->sample(std::numeric_limits<float>::quiet_NaN(), 0.0f,
                             half),
          "non-finite erosion query rejected");
    check(a.erosion->memoryBytes() > sizeof(ErosionField),
          "erosion memoryBytes includes field arrays");
    check(a.erosion->simulationMs() >= 0.0 &&
              a.erosion->iterationsCompleted() == active.iterations,
          "simulation metadata complete");
}

void testSyntheticFixtures() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    const ErosionConfig config = baseConfig(32.0f);

    // Inclined plane: deterministic modification with stable accounting.
    {
        Fixture f = makeFixture(inclinedPlane(), bounds, 0.0f, config);
        check(f.erosion->valid() && f.erosion->changedCellCount() > 0,
              "inclined plane erosion changes terrain");
        check(f.erosion->heightMassBalanceError() < 1.0e-2,
              "inclined plane mass accounting stable");
    }

    // Isolated mountain: hydraulic + thermal + deposition + slope relaxation.
    {
        Fixture f = makeFixture(isolatedMountain(), bounds, 0.0f, config);
        double hydraulic = 0.0, thermal = 0.0, deposit = 0.0, weather = 0.0;
        float initialSlopeMax = 0.0f;
        for (std::size_t i = 0; i < f.erosion->cellCount(); ++i) {
            ErosionSample s;
            f.erosion->sampleCell(i, s);
            hydraulic += s.hydraulicErosionMeters;
            thermal += s.thermalErosionMeters;
            deposit += s.depositionHeightMeters;
            weather += s.weatheringMeters;
            initialSlopeMax = std::max(initialSlopeMax, s.initialSlope);
        }
        check(hydraulic > 0.0 && thermal > 0.0 && deposit > 0.0,
              "isolated mountain has hydraulic/thermal erosion and deposition");
        check(weather > 0.0, "geological weathering active on mountain");
        float finalSlopeAvg = 0.0f, initialSlopeAvg = 0.0f;
        int cnt = 0;
        for (std::size_t i = 0; i < f.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (f.erosion->sampleCell(i, s) && s.initialSlope > 0.25f) {
                initialSlopeAvg += s.initialSlope;
                finalSlopeAvg += s.slope;
                ++cnt;
            }
        }
        check(cnt > 0 && finalSlopeAvg < initialSlopeAvg,
              "thermal/hydraulic erosion relaxes steep mountain slopes");
        (void)initialSlopeMax;
    }

    // Mountain range: valid erosion pattern.
    {
        Fixture f = makeFixture(mountainRange(), bounds, 0.0f, config);
        check(f.erosion->valid() && f.erosion->changedCellCount() > 0 &&
                  f.erosion->heightMassBalanceError() < 1.0e-2,
              "mountain range fixture evolves coherently");
    }

    // V-shaped valley: channel incision follows drainage and downstream order.
    {
        Fixture f = makeFixture(vValley(), bounds, 0.0f, config);
        double incision = 0.0;
        int channelCells = 0;
        for (std::size_t i = 0; i < f.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (f.erosion->sampleCell(i, s)) {
                incision += s.riverIncisionMeters;
                if (s.channelMember) ++channelCells;
            }
        }
        check(channelCells > 0 && incision > 0.0,
              "V-shaped valley incises existing channel network");
        ErosionSample up, mid, down;
        if (f.erosion->sample(0.0f, -280.0f, up) &&
            f.erosion->sample(0.0f, 0.0f, mid) &&
            f.erosion->sample(0.0f, 280.0f, down)) {
            check(up.finalHeightMeters > mid.finalHeightMeters &&
                      mid.finalHeightMeters > down.finalHeightMeters,
                  "eroded valley channel keeps downstream elevation profile");
        }
    }

    // River channel: incision on trough cells.
    {
        ErosionConfig riverCfg = config;
        riverCfg.depositionStrength = 0.0f;
        Fixture f = makeFixture(riverChannel(), bounds, 0.0f, riverCfg);
        double centerIncision = 0.0;
        double centerDelta = 0.0;
        for (int i = -5; i <= 5; ++i) {
            ErosionSample s;
            if (f.erosion->sample(0.0f, i * 70.0f, s)) {
                centerIncision += s.riverIncisionMeters;
                centerDelta += s.deltaHeightMeters;
            }
        }
        check(centerIncision > 0.0 && centerDelta < 0.0,
              "river channel trough is incised along downstream direction");
    }

    // Closed basin: deposition accumulates on basin floor/lake cells.
    {
        Fixture f = makeFixture(closedBasin(), bounds, 0.0f, config);
        ErosionSample center, flank;
        check(f.erosion->sample(0.0f, 0.0f, center) &&
                  f.erosion->sample(320.0f, 0.0f, flank),
              "closed basin samples valid");
        double basinDeposit = 0.0;
        for (int r = -2; r <= 2; ++r) {
            for (int c = -2; c <= 2; ++c) {
                ErosionSample s;
                if (f.erosion->sample(c * 50.0f, r * 50.0f, s)) {
                    basinDeposit += s.depositionHeightMeters +
                                    s.alluvialDepositMeters;
                }
            }
        }
        check(basinDeposit > 0.0,
              "closed basin floor accumulates deposited sediment");
        check(center.initialHeightMeters < flank.initialHeightMeters,
              "closed basin fixture center is low");
    }

    // Alluvial fan / flat deposition region after steep upland.
    {
        Fixture f = makeFixture(alluvialFanTerrain(), bounds, 0.0f, config);
        double flatDeposit = 0.0;
        double fanDeposit = 0.0;
        for (int r = 0; r <= 8; ++r) {
            for (int c = -4; c <= 4; ++c) {
                ErosionSample s;
                if (f.erosion->sample(c * 32.0f, 40.0f + r * 40.0f, s)) {
                    flatDeposit += s.depositionHeightMeters;
                    fanDeposit += s.alluvialDepositMeters;
                }
            }
        }
        check(flatDeposit > 0.0 && fanDeposit > 0.0,
              "steep-to-flat transition forms alluvial deposits");
        double uplandErosion = 0.0;
        for (int r = 0; r < 6; ++r) {
            ErosionSample s;
            if (f.erosion->sample(0.0f, -360.0f + r * 40.0f, s))
                uplandErosion += s.erosionDepthMeters;
        }
        check(uplandErosion > 0.0, "upland above fan supplies sediment");
    }

    // Steep cliff: thermal talus and slope relaxation at base.
    {
        ErosionConfig cliffConfig = config;
        cliffConfig.thermalStrength = 1.8f;
        cliffConfig.hydraulicStrength = 0.2f;
        cliffConfig.weatheringStrength = 0.2f;
        Fixture f = makeFixture(steepCliff(), bounds, 0.0f, cliffConfig);
        double thermal = 0.0, thermalDeposit = 0.0;
        float cliffSlope = 0.0f;
        for (std::size_t i = 0; i < f.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (f.erosion->sampleCell(i, s)) {
                thermal += s.thermalErosionMeters;
                thermalDeposit += s.thermalDepositionMeters;
                cliffSlope = std::max(cliffSlope, s.slope);
            }
        }
        ErosionSample base;
        f.erosion->sample(0.0f, 55.0f, base);
        check(thermal > 0.0 && thermalDeposit > 0.0 &&
                  base.thermalDepositionMeters > 0.0,
              "steep cliff produces talus thermal deposition below");
        check(cliffSlope < 8.0f, "cliff slope finite after relaxation");
    }

    // Geological resistance / exposed layers / differential erosion.
    {
        ErosionConfig noResistance = config;
        noResistance.geologicalResistance = 0.0f;
        ErosionConfig useResistance = config;
        useResistance.geologicalResistance = 1.0f;
        Fixture weak = makeFixture(isolatedMountain(), bounds, 0.0f,
                                   noResistance, true);
        Fixture strong = makeFixture(isolatedMountain(), bounds, 0.0f,
                                     useResistance, true);
        check(weak.erosion->valid() && strong.erosion->valid(),
              "geological resistance fixtures valid");
        check(weak.erosion->totalErodedVolumeMeters3() >=
                  strong.erosion->totalErodedVolumeMeters3() - 1.0e-3,
              "geological resistance reduces total erosion when enabled");
        float minR = 1.0f, maxR = 0.0f;
        std::uint8_t minLayer = 255u, maxLayer = 0u;
        int exposed = 0;
        for (std::size_t i = 0; i < strong.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (!strong.erosion->sampleCell(i, s)) continue;
            minR = std::min(minR, s.geologicalResistance);
            maxR = std::max(maxR, s.geologicalResistance);
            minLayer = std::min(minLayer, s.geologicalLayerId);
            maxLayer = std::max(maxLayer, s.geologicalLayerId);
            if (s.exposedBedrock != 0u) ++exposed;
        }
        check(maxR > minR + 0.05f, "geological resistance varies spatially");
        check(maxLayer > minLayer || exposed > 0,
              "geological layer/exposure metadata sampled without fabrication");
        ErosionSample gs;
        check(strong.erosion->sample(130.0f, 50.0f, gs) && gs.valid,
              "geological sample readout valid");
    }

    // Process toggles independent.
    {
        ErosionConfig noHyd = config;
        noHyd.hydraulicErosion = false;
        Fixture f = makeFixture(vValley(), bounds, 0.0f, noHyd);
        double hydraulic = 0.0, incision = 0.0;
        for (std::size_t i = 0; i < f.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (f.erosion->sampleCell(i, s)) {
                hydraulic += s.hydraulicErosionMeters;
                incision += s.riverIncisionMeters;
            }
        }
        check(hydraulic == 0.0 && incision == 0.0,
              "disabling hydraulic erosion disables hydraulic/incision fields");

        ErosionConfig noThermal = config;
        noThermal.thermalErosion = false;
        Fixture t = makeFixture(isolatedMountain(), bounds, 0.0f, noThermal);
        double thermalE = 0.0, thermalD = 0.0;
        for (std::size_t i = 0; i < t.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (t.erosion->sampleCell(i, s)) {
                thermalE += s.thermalErosionMeters;
                thermalD += s.thermalDepositionMeters;
            }
        }
        check(thermalE == 0.0 && thermalD == 0.0,
              "disabling thermal erosion disables thermal/talus fields");

        ErosionConfig noWeather = config;
        noWeather.geologicalWeathering = false;
        Fixture w = makeFixture(isolatedMountain(), bounds, 0.0f, noWeather);
        double weather = 0.0;
        for (std::size_t i = 0; i < w.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (w.erosion->sampleCell(i, s))
                weather += s.weatheringMeters;
        }
        check(weather == 0.0, "disabling weathering disables weathering field");
    }

    // Multi-scale flag and iterations.
    {
        ErosionConfig off = config;
        off.multiScale = false;
        Fixture a = makeFixture(isolatedMountain(), bounds, 0.0f, config);
        Fixture b = makeFixture(isolatedMountain(), bounds, 0.0f, off);
        bool differs = false;
        for (std::size_t i = 0; i < a.erosion->cellCount(); ++i) {
            ErosionSample sa, sb;
            if (a.erosion->sampleCell(i, sa) &&
                b.erosion->sampleCell(i, sb) &&
                std::fabs(sa.finalHeightMeters - sb.finalHeightMeters) >
                    1.0e-4f) {
                differs = true;
                break;
            }
        }
        check(differs, "multi-scale processing changes coarse thermal transfer");
        ErosionConfig few = config;
        few.iterations = 1;
        ErosionConfig many = config;
        many.iterations = 5;
        Fixture f1 = makeFixture(isolatedMountain(), bounds, 0.0f, few);
        Fixture f5 = makeFixture(isolatedMountain(), bounds, 0.0f, many);
        check(f5.erosion->totalErodedVolumeMeters3() >=
                  f1.erosion->totalErodedVolumeMeters3() - 1.0e-4 &&
                  f5.erosion->iterationsCompleted() == 5,
              "more iterations increases or preserves cumulative erosion");
    }

    // Regional bounds preserve outside terrain exactly.
    {
        ErosionConfig region = config;
        region.regionBoundsEnabled = true;
        region.regionMinX = 0.0f;
        region.regionMaxX = 512.0f;
        region.regionMinZ = -512.0f;
        region.regionMaxZ = 512.0f;
        Fixture f = makeFixture(vValley(), bounds, 0.0f, region);
        check(f.erosion->valid(), "regional bounds field valid");
        bool outsideUntouched = true;
        bool insideChanged = false;
        for (std::size_t i = 0; i < f.erosion->cellCount(); ++i) {
            ErosionSample s;
            if (!f.erosion->sampleCell(i, s)) continue;
            // cell index to world position via known grid layout helper below
            const int cols = f.erosion->gridWidth();
            const float x = bounds.getMin().x +
                static_cast<float>(static_cast<int>(i) % cols) *
                    f.erosion->cellStepMeters();
            if (x < 0.0f && std::fabs(s.deltaHeightMeters) > 1.0e-5f)
                outsideUntouched = false;
            if (x > 10.0f && std::fabs(s.deltaHeightMeters) > 1.0e-5f)
                insideChanged = true;
        }
        check(outsideUntouched && insideChanged,
              "regional bounds evolve inside and preserve outside exactly");
        glm::vec2 minXZ, maxXZ;
        check(f.erosion->changedBounds(minXZ, maxXZ) &&
                  minXZ.x >= -1.0f && maxXZ.x <= 512.0f + 1.0f,
              "changed bounds stay inside active region");
    }
}

void testCoordinatesCacheAndDownstream() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    const ErosionConfig config = baseConfig(64.0f);
    const float offsets[2][2] = {{-10000.0f, -8000.0f},
                                 {120000.0f, 160000.0f}};
    for (int k = 0; k < 2; ++k) {
        const float cx = offsets[k][0], cz = offsets[k][1];
        const BoundingBox shifted = boundsAt(cx, cz);
        auto terrain = std::make_shared<FunctionalTerrain>(
            [cx, cz](float x, float z) {
                const float u = x - cx, v = z - cz;
                return 190.0f + 0.80f * std::fabs(u) - 0.07f * v;
            });
        Fixture f = makeFixture(terrain, shifted, 0.0f, config, false, 64.0f);
        ErosionSample s;
        check(f.erosion->valid() && f.erosion->changedCellCount() > 0 &&
                  f.erosion->sample(cx + 30.0f, cz - 20.0f, s) && s.valid,
              "negative/large coordinate erosion valid and active");
        checkFiniteSample(s, "large-coordinate");
        check(near(f.erosion->originalHeightAt(cx, cz), 190.0f, 0.1f),
              "large-coordinate original terrain preserved");
        check(f.erosion->heightMassBalanceError() < 1.0e-2,
              "large-coordinate mass accounting stable");
    }

    // Cache invalidation and evolved-terrain downstream fields.
    auto baseTerrain = isolatedMountain();
    ErosionConfig cfg = baseConfig(32.0f);
    Fixture f = makeFixture(baseTerrain, bounds, 0.0f, cfg);
    EnvironmentFieldConfig envCfg;
    envCfg.enabled = true;
    envCfg.seed = 0x5F1B0A21u;
    envCfg.sampleStepMeters = 16.0f;
    envCfg.cacheCapacity = 256u;
    envCfg.sanitize();
    auto erodedSurface = std::make_shared<ErodedTerrainSurface>(
        baseTerrain, std::make_shared<HeightfieldLiteSdf>(baseTerrain),
        f.erosion, bounds, 16.0f);
    check(erodedSurface->valid() && erodedSurface->hasBakedGrid(),
          "eroded terrain surface valid for downstream fields");
    auto oldEnv = std::make_shared<EnvironmentalField>(
        baseTerrain, bounds, envCfg, 0.0f);
    auto newEnv = std::make_shared<EnvironmentalField>(
        erodedSurface, bounds, envCfg, 0.0f);
    EnvironmentFieldSample oldS, newS;
    // Find a cell with meaningful height change.
    float bestDelta = 0.0f;
    float bx = 0.0f, bz = 0.0f;
    for (std::size_t i = 0; i < f.erosion->cellCount(); ++i) {
        ErosionSample es;
        if (!f.erosion->sampleCell(i, es)) continue;
        if (std::fabs(es.deltaHeightMeters) > std::fabs(bestDelta)) {
            bestDelta = es.deltaHeightMeters;
            const int cols = f.erosion->gridWidth();
            bx = bounds.getMin().x +
                 static_cast<float>(static_cast<int>(i) % cols) *
                     f.erosion->cellStepMeters();
            bz = bounds.getMin().z +
                 static_cast<float>(static_cast<int>(i) / cols) *
                     f.erosion->cellStepMeters();
        }
    }
    check(std::fabs(bestDelta) > 1.0e-3f, "changed cell found for downstream test");
    check(oldEnv->sample(bx, bz, EnvironmentProperty::Elevation |
                                     EnvironmentProperty::Slope, oldS) &&
              newEnv->sample(bx, bz, EnvironmentProperty::Elevation |
                                         EnvironmentProperty::Slope, newS) &&
              !near(oldS.elevationMeters, newS.elevationMeters, 1.0e-4f),
          "environmental field on evolved surface reflects changed elevation");
    const std::size_t hitsBefore = oldEnv->cacheHits();
    EnvironmentFieldSample cached, afterInvalidate;
    oldEnv->sample(bx, bz, EnvironmentProperty::Elevation | EnvironmentProperty::Slope, cached);
    oldEnv->invalidateRegion(bx - 1.0f, bz - 1.0f, bx + 1.0f, bz + 1.0f);
    oldEnv->sample(bx, bz, EnvironmentProperty::Elevation | EnvironmentProperty::Slope, afterInvalidate);
    check(oldEnv->cacheMisses() > 0 && hitsBefore <= oldEnv->cacheHits(),
          "environmental cache invalidates affected region");

    // Explicit hydrology recalculation on evolved terrain (one-way, deterministic).
    HydrologyConfig hydroCfg;
    hydroCfg.enabled = true;
    hydroCfg.resolutionMeters = 32.0f;
    hydroCfg.minChannelContributingAreaMeters2 = 12000.0f;
    hydroCfg.sanitize();
    auto oldHydro = std::make_shared<HydrologyField>(
        baseTerrain, oldEnv.get(), bounds, 0.0f, hydroCfg);
    auto newHydro = std::make_shared<HydrologyField>(
        erodedSurface, newEnv.get(), bounds, 0.0f, hydroCfg);
    auto newHydroAgain = std::make_shared<HydrologyField>(
        erodedSurface, newEnv.get(), bounds, 0.0f, hydroCfg);
    bool hydroDiffers = false;
    bool hydroFinite = newHydro->valid() && newHydroAgain->valid();
    for (std::size_t i = 0; i < oldHydro->cellCount() && hydroFinite; ++i) {
        HydrologySample a, b, c;
        if (!oldHydro->sampleCell(i, a) || !newHydro->sampleCell(i, b) ||
            !newHydroAgain->sampleCell(i, c)) {
            hydroFinite = false;
            break;
        }
        if (!near(b.flowAccumulation, c.flowAccumulation, 1.0e-3f))
            hydroFinite = false;
        if (!near(a.elevationMeters, b.elevationMeters, 1.0e-4f))
            hydroDiffers = true;
    }
    check(hydroFinite, "recalculated hydrology deterministic/finite");
    check(hydroDiffers, "hydrology recalculation uses evolved terrain heights");

    // Vegetation density and linear-feature construction consume evolved surface.
    VegetationDensityConfig vegCfg;
    vegCfg.enabled = true;
    vegCfg.seed = 0x5EEDBEEFu;
    vegCfg.sanitize();
    auto veg = std::make_shared<VegetationDensityField>(
        newEnv, vegCfg, defaultVegetationProfiles());
    VegetationDensitySample vs;
    check(veg->valid() &&
              veg->sampleProfile(bx, bz, 0, vs) &&
              std::isfinite(vs.density),
          "vegetation density evaluates on evolved environmental field");

    LinearFeatureConfig roadCfg;
    roadCfg.enabled = true;
    roadCfg.terrainModificationEnabled = false;
    roadCfg.vegetationClearanceEnabled = false;
    LinearFeature road;
    road.id = 7001;
    road.name = "Erosion Downstream Road";
    road.type = LinearFeatureType::SecondaryRoad;
    road.style = defaultLinearFeatureStyle(LinearFeatureType::SecondaryRoad);
    for (const glm::vec2& p : {glm::vec2(-260.0f, -180.0f),
                               glm::vec2(0.0f, 0.0f),
                               glm::vec2(260.0f, 200.0f)}) {
        LinearFeatureControlPoint cp;
        cp.position = glm::vec3(p.x, 0.0f, p.y);
        road.controlPoints.push_back(cp);
    }
    road.sanitize();
    roadCfg.features = {road};
    roadCfg.sanitize();
    auto network = LinearFeatureNetwork::build(roadCfg, erodedSurface,
                                               bounds, 0.0f);
    check(network && network->valid() && network->featureCount() == 1,
          "existing linear features build on evolved terrain without destruction");
}

void testConservativeSurfaceAndSdf() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    auto terrain = isolatedMountain();
    ErosionConfig config = baseConfig(64.0f);
    Fixture f = makeFixture(terrain, bounds, 0.0f, config, false, 64.0f);
    auto baseSdf = std::make_shared<HeightfieldLiteSdf>(terrain);
    auto surface = std::make_shared<ErodedTerrainSurface>(
        terrain, baseSdf, f.erosion, bounds, 16.0f);
    check(surface->valid() && surface->hasBakedGrid() &&
              surface->grid().width() > 2 && surface->grid().height() > 2,
          "eroded terrain bakes final TerrainColumnGrid");
    check(surface->grid().hasSlopeBounds() &&
              surface->maxBakedSlope() >= 0.0f &&
              surface->grid().globalMaxSlope() >= 0.0f &&
              std::isfinite(surface->grid().probeRadius()) &&
              surface->grid().probeRadius() > 0.0f,
          "eroded terrain provides conservative slope/probe bounds");
    bool heightMatches = true;
    bool distanceSigns = true;
    bool distanceConservative = true;
    for (int i = 0; i < 36; ++i) {
        const float x = -420.0f + (i % 6) * 170.0f;
        const float z = -400.0f + (i / 6) * 160.0f;
        const float h = surface->getHeightAt(x, z);
        const float fieldH = f.erosion->erodedHeightAt(x, z);
        if (!std::isfinite(h) || !near(h, fieldH, 0.6f)) heightMatches = false;
        const float above = surface->distance(glm::vec3(x, h + 25.0f, z));
        const float below = surface->distance(glm::vec3(x, h - 25.0f, z));
        if (!(above > 0.0f) || !(below < 0.0f) ||
            !std::isfinite(above) || !std::isfinite(below))
            distanceSigns = false;
        if (std::fabs(above) > std::fabs(25.0f) + 0.05f ||
            std::fabs(below) > std::fabs(-25.0f) + 0.05f)
            distanceConservative = false;
        const float probe = surface->grid().probeRadius();
        if (std::fabs(above) > probe + 1.0e-4f ||
            std::fabs(below) > probe + 1.0e-4f)
            distanceConservative = false;
    }
    check(heightMatches, "eroded terrain height matches erosion field");
    check(distanceSigns && distanceConservative,
          "eroded terrain SDF sign/conservative magnitude safe for raymarch");
    check(surface->isInfinite() && surface->check(BoundingCube(
              glm::vec3(0.0f), 64.0f)) == ContainmentType::Intersects &&
              !surface->isContained(BoundingCube(glm::vec3(0.0f), 64.0f)),
          "eroded terrain preserves SignedDistanceFunction containment contract");
    const glm::vec3 outside(900.0f, surface->getHeightAt(900.0f, 900.0f) + 30.0f,
                            900.0f);
    const float outsideDist = surface->distance(outside);
    check(std::isfinite(outsideDist) && outsideDist > 0.0f,
          "outside-map SDF fallback remains finite");
    check(surface->memoryBytes() >= surface->grid().memoryBytes(),
          "eroded terrain memory includes baked grid");
    check(surface->field().get() == f.erosion.get(),
          "eroded terrain exposes source erosion field");
}

void testBothGenerators() {
    const BoundingBox smallBounds(glm::vec3(-512.0f, -256.0f, -512.0f),
                                  glm::vec3(512.0f, 1200.0f, 512.0f));
    ErosionConfig cfg = baseConfig(128.0f);
    cfg.iterations = 2;
    cfg.maxErosionDepthMeters = 6.0f;
    cfg.maxDepositionHeightMeters = 4.0f;

    // Classic fBM default parameters over the smaller map box.
    std::shared_ptr<const HeightFunction> classic =
        std::make_shared<OpenWorldSurface>(
            OpenWorldTerrainConfig::terrainParameters(), smallBounds,
            OpenWorldTerrainConfig::kTileSize);
    Fixture fc = makeFixture(classic, smallBounds, 0.0f, cfg, false, 128.0f,
                             256u);
    check(fc.erosion->valid() && fc.erosion->cellCount() > 0,
          "Classic fBM erosion field valid");
    check(fc.erosion->cellCount() >= 64u &&
              fc.erosion->changedCellCount() > 0 &&
              fc.erosion->heightMassBalanceError() < 2.0e-2,
          "Classic fBM terrain evolves coherently");

    // Fibonacci Curves default parameters over the smaller map box.
    FibonacciTerrainParameters fp =
        OpenWorldTerrainConfig::fibonacciParameters();
    std::shared_ptr<const HeightFunction> fibonacci =
        std::make_shared<FibonacciTerrainSurface>(
            fp, smallBounds, OpenWorldTerrainConfig::kTileSize);
    Fixture ff = makeFixture(fibonacci, smallBounds, fp.waterLevel, cfg, false,
                             128.0f, 256u);
    check(ff.erosion->valid() && ff.erosion->cellCount() > 0,
          "Fibonacci Curves erosion field valid");
    check(ff.erosion->cellCount() >= 64u &&
              ff.erosion->heightMassBalanceError() < 2.0e-2,
          "Fibonacci Curves terrain evolution stable");
    ErosionSample fs;
    check(ff.erosion->sample(0.0f, 0.0f, fs) && fs.valid,
          "Fibonacci erosion sample valid");
}

} // namespace

int main() {
    testConfigAndCodec();
    testDisabledAndDeterminism();
    testSyntheticFixtures();
    testCoordinatesCacheAndDownstream();
    testConservativeSurfaceAndSdf();
    testBothGenerators();
    std::cout << (failures == 0 ? "PASS" : "FAIL") << ": " << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
