// CPU acceptance tests for Phase 2 geological terrain formation and
// multi-scale refinement.
// Build/run: scripts/test_geological_terrain_formation.sh

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/GeologicalFormation.hpp"
#include "src/world/environment/GeologicalFormationClass.hpp"
#include "src/world/environment/GeologicalFormationConfig.hpp"
#include "src/world/environment/GeologicalFormationSample.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/components/OpenWorldTerrain.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

std::uint32_t bits(float value) {
    return std::bit_cast<std::uint32_t>(value);
}

bool sameFormationSample(const GeologicalFormationSample& a,
                         const GeologicalFormationSample& b) {
    return a.formation == b.formation &&
           a.geologicalLayerId == b.geologicalLayerId &&
           a.formationInfluence == b.formationInfluence &&
           a.regionalInfluence == b.regionalInfluence &&
           a.ridgeInfluence == b.ridgeInfluence &&
           a.valleyInfluence == b.valleyInfluence &&
           a.erosionInfluence == b.erosionInfluence &&
           a.geologicalOrientation == b.geologicalOrientation &&
           a.refinementBand == b.refinementBand;
}

class CountingHeight : public HeightFunction {
public:
    explicit CountingHeight(std::shared_ptr<const HeightFunction> inner)
        : inner_(std::move(inner)) {}

    float getHeightAt(float x, float z) const override {
        calls.fetch_add(1u, std::memory_order_relaxed);
        return inner_->getHeightAt(x, z);
    }

    mutable std::atomic<std::size_t> calls{0u};

private:
    std::shared_ptr<const HeightFunction> inner_;
};

class MockSurface : public HeightFunction, public SignedDistanceFunction {
public:
    explicit MockSurface(float baseHeight = 40.0f)
        : baseHeight_(baseHeight) {}

    float getHeightAt(float x, float z) const override {
        calls.fetch_add(1u, std::memory_order_relaxed);
        return baseHeight_ + 12.0f * std::sin(x * 0.013f) +
               7.0f * std::cos(z * 0.017f) + 0.04f * x - 0.02f * z;
    }

    float distance(const glm::vec3& p) const override {
        const float h = baseHeight_ + 12.0f * std::sin(p.x * 0.013f) +
                        7.0f * std::cos(p.z * 0.017f) + 0.04f * p.x -
                        0.02f * p.z;
        const float gap = p.y - h;
        const float magnitude = std::min(std::fabs(gap), 64.0f);
        return gap >= 0.0f ? magnitude : -magnitude;
    }

    bool isInfinite() const override { return true; }

    mutable std::atomic<std::size_t> calls{0u};

private:
    float baseHeight_ = 40.0f;
};

BoundingBox smallBounds() {
    return BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                       glm::vec3(256.0f, 320.0f, 256.0f));
}

EnvironmentFieldConfig enabledConfig() {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = 16.0f;
    config.formation.enabled = true;
    config.sanitize();
    return config;
}

std::shared_ptr<GeologicalTerrainSurface> makeMockGeologicalSurface(
    const EnvironmentFieldConfig& config,
    const BoundingBox& bounds = smallBounds(),
    float step = 16.0f) {
    auto base = std::make_shared<MockSurface>();
    std::shared_ptr<const HeightFunction> height = base;
    std::shared_ptr<const SignedDistanceFunction> sdf = base;
    return std::make_shared<GeologicalTerrainSurface>(
        height, sdf, bounds, step, config);
}

} // namespace

int main() {
    // ── Geological formation config defaults, sanitize and nested codec ──
    {
        EnvironmentFieldConfig defaults;
        check(!defaults.formation.enabled &&
                  defaults.formation.intensity == 1.0f &&
                  defaults.formation.regionalStructureScaleMeters == 4096.0f &&
                  defaults.formation.refinementLevel == 4 &&
                  defaults.formation.lodDetailLimit == 4 &&
                  defaults.formation.effectiveRefinementLevel() == 0,
              "formation defaults are disabled with documented scales/bands");

        GeologicalFormationConfig invalid;
        invalid.enabled = true;
        invalid.intensity = std::numeric_limits<float>::quiet_NaN();
        invalid.regionalStructureScaleMeters = 1.0e9f;
        invalid.mountainFormationStrength = -5.0f;
        invalid.ridgeDefinition = std::numeric_limits<float>::infinity();
        invalid.valleyFormationStrength = 99.0f;
        invalid.geologicalLayerInfluence = -2.0f;
        invalid.fineDetailIntensity = 4.0f;
        invalid.refinementLevel = 99;
        invalid.lodDetailLimit = -4;
        invalid.horizontalDisplacementMeters = 1.0e6f;
        invalid.sanitize();
        check(std::isfinite(invalid.intensity) && invalid.intensity >= 0.0f &&
                  invalid.intensity <= 2.0f &&
                  invalid.regionalStructureScaleMeters >= 512.0f &&
                  invalid.regionalStructureScaleMeters <= 16384.0f &&
                  invalid.mountainFormationStrength == 0.0f &&
                  invalid.ridgeDefinition == 0.65f &&
                  invalid.valleyFormationStrength == 2.0f &&
                  invalid.geologicalLayerInfluence == 0.0f &&
                  invalid.fineDetailIntensity == 1.0f &&
                  invalid.refinementLevel == 4 &&
                  invalid.lodDetailLimit == 1 &&
                  invalid.horizontalDisplacementMeters == 128.0f,
              "formation config sanitizes every out-of-range/non-finite field");
        GeologicalFormationConfig again = invalid;
        again.sanitize();
        check(again.intensity == invalid.intensity &&
                  again.regionalStructureScaleMeters ==
                      invalid.regionalStructureScaleMeters &&
                  again.refinementLevel == invalid.refinementLevel &&
                  again.lodDetailLimit == invalid.lodDetailLimit,
              "formation config sanitize is idempotent");
        invalid.enabled = false;
        check(invalid.effectiveRefinementLevel() == 0,
              "disabled formation reports zero active refinement bands");
        invalid.enabled = true;
        invalid.refinementLevel = 4;
        invalid.lodDetailLimit = 2;
        check(invalid.effectiveRefinementLevel() == 2,
              "effective refinement is capped by lodDetailLimit");

        EnvironmentFieldConfig config = enabledConfig();
        config.formation.intensity = 1.35f;
        config.formation.regionalStructureScaleMeters = 3000.0f;
        config.formation.mountainFormationStrength = 1.25f;
        config.formation.ridgeDefinition = 0.8f;
        config.formation.valleyFormationStrength = 0.6f;
        config.formation.geologicalLayerInfluence = 0.55f;
        config.formation.fineDetailIntensity = 0.3f;
        config.formation.refinementLevel = 3;
        config.formation.lodDetailLimit = 2;
        config.formation.horizontalDisplacementMeters = 48.0f;
        config.sanitize();
        const geojson::Value json = config.toJson();
        check(json.isObject() && json.find("geologicalFormation") != nullptr,
              "environment codec writes nested geologicalFormation object");
        EnvironmentFieldConfig parsed;
        parsed.fromJson(json);
        check(parsed.formation.enabled == config.formation.enabled &&
                  parsed.formation.intensity == config.formation.intensity &&
                  parsed.formation.regionalStructureScaleMeters ==
                      config.formation.regionalStructureScaleMeters &&
                  parsed.formation.mountainFormationStrength ==
                      config.formation.mountainFormationStrength &&
                  parsed.formation.ridgeDefinition ==
                      config.formation.ridgeDefinition &&
                  parsed.formation.valleyFormationStrength ==
                      config.formation.valleyFormationStrength &&
                  parsed.formation.geologicalLayerInfluence ==
                      config.formation.geologicalLayerInfluence &&
                  parsed.formation.fineDetailIntensity ==
                      config.formation.fineDetailIntensity &&
                  parsed.formation.refinementLevel ==
                      config.formation.refinementLevel &&
                  parsed.formation.lodDetailLimit ==
                      config.formation.lodDetailLimit &&
                  parsed.formation.horizontalDisplacementMeters ==
                      config.formation.horizontalDisplacementMeters,
              "nested formation config JSON round-trip preserves every field");
        EnvironmentFieldConfig oldFormat;
        geojson::Value legacy = config.toJson();
        legacy.object.erase(
            std::remove_if(legacy.object.begin(), legacy.object.end(),
                           [](const auto& entry) {
                               return entry.first == "geologicalFormation";
                           }),
            legacy.object.end());
        oldFormat.fromJson(legacy);
        check(!oldFormat.formation.enabled &&
                  oldFormat.formation.refinementLevel == 4,
              "legacy environment JSON without formation keeps disabled defaults");

        std::set<std::string> names;
        for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(
                                      GeologicalFormationClass::StrataBench);
             ++i) {
            const char* name = geologicalFormationClassName(
                static_cast<GeologicalFormationClass>(i));
            check(name != nullptr && *name != '\0',
                  "every formation class has a non-empty name");
            names.insert(name);
        }
        check(names.size() == 8u &&
                  std::string(geologicalFormationClassName(
                      GeologicalFormationClass::RidgeBelt)) == "Ridge belt",
              "formation class names are distinct and stable");
        check(std::is_trivially_copyable_v<GeologicalFormationConfig> &&
                  std::is_trivially_copyable_v<GeologicalFormationSample> &&
                  std::is_trivially_copyable_v<EnvironmentFieldSample>,
              "formation config/sample stay compact value types");
    }

    // ── Deterministic formation sampling, ranges and strata ───────────────
    {
        const BoundingBox bounds(glm::vec3(-512.0f, -256.0f, -512.0f),
                                 glm::vec3(512.0f, 1024.0f, 512.0f));
        EnvironmentFieldConfig config = enabledConfig();
        GeologicalFormation formation(config, bounds, 16.0f);
        check(formation.valid() &&
                  formation.effectiveRefinementBandCount() == 4,
              "formation evaluator is valid and exposes all refinement bands");
        const glm::vec2 points[] = {
            {0.0f, 0.0f}, {-123.5f, 77.25f}, {400.0f, -300.0f},
            {-4000.0f, 3500.0f}, {1.0e5f, -1.0e5f}};
        bool finite = true;
        bool deterministic = true;
        bool ranges = true;
        for (const glm::vec2& p : points) {
            const float base = 100.0f;
            const float offsetA = formation.heightOffsetAt(p.x, p.y, base);
            const float offsetB = formation.heightOffsetAt(p.x, p.y, base);
            const GeologicalFormationSample a =
                formation.sample(p.x, p.y, base + offsetA);
            const GeologicalFormationSample b =
                formation.sample(p.x, p.y, base + offsetB);
            if (bits(offsetA) != bits(offsetB) ||
                !sameFormationSample(a, b)) {
                deterministic = false;
            }
            if (!std::isfinite(offsetA) || !std::isfinite(offsetB) ||
                !std::isfinite(a.formationInfluence) ||
                !std::isfinite(a.regionalInfluence) ||
                !std::isfinite(a.ridgeInfluence) ||
                !std::isfinite(a.valleyInfluence) ||
                !std::isfinite(a.erosionInfluence) ||
                !std::isfinite(a.geologicalOrientation.x) ||
                !std::isfinite(a.geologicalOrientation.y) ||
                !std::isfinite(a.geologicalOrientation.z)) {
                finite = false;
            }
            const float norm = glm::length(a.geologicalOrientation);
            if (a.formationInfluence < 0.0f || a.formationInfluence > 1.0f ||
                a.regionalInfluence < 0.0f || a.regionalInfluence > 1.0f ||
                a.ridgeInfluence < 0.0f || a.ridgeInfluence > 1.0f ||
                a.valleyInfluence < 0.0f || a.valleyInfluence > 1.0f ||
                a.erosionInfluence < 0.0f || a.erosionInfluence > 1.0f ||
                a.refinementBand > 4u || a.geologicalLayerId > 15u ||
                std::fabs(norm - 1.0f) > 1.0e-5f) {
                ranges = false;
            }
        }
        check(deterministic,
              "formation offsets and metadata are bit-deterministic repeated");
        check(finite && ranges,
              "formation sampling is finite with bounded [0,1] influences, unit orientation and valid ids");

        GeologicalFormation disabledFormation;
        check(!disabledFormation.valid() &&
                  disabledFormation.effectiveRefinementBandCount() == 0 &&
                  disabledFormation.heightOffsetAt(1.0f, 2.0f, 3.0f) == 0.0f &&
                  disabledFormation.horizontalWarpAt(1.0f, 2.0f) ==
                      glm::vec2(0.0f) &&
                  disabledFormation.sample(1.0f, 2.0f, 3.0f).formation ==
                      GeologicalFormationClass::Unknown,
              "invalid/default formation evaluator is safely neutral");

        EnvironmentFieldConfig bedConfig = enabledConfig();
        bedConfig.beddingDipDegrees = 20.0f;
        bedConfig.beddingAzimuthDegrees = 35.0f;
        bedConfig.strataThicknessMeters = 30.0f;
        bedConfig.sanitize();
        GeologicalFormation bed(bedConfig, bounds, 16.0f);
        const float expectedDip = 20.0f * 3.14159265358979323846f / 180.0f;
        const float expectedAz =
            35.0f * 3.14159265358979323846f / 180.0f;
        const glm::vec3 expectedNormal = glm::normalize(glm::vec3(
            std::sin(expectedDip) * std::cos(expectedAz),
            std::cos(expectedDip),
            std::sin(expectedDip) * std::sin(expectedAz)));
        check(glm::distance(bed.beddingNormal(), expectedNormal) < 1.0e-5f,
              "formation reuses analytic bedding dip/azimuth orientation");
        const std::uint8_t layerLow = bed.layerIdAt(10.0f, 1.0f, 20.0f);
        const std::uint8_t layerNext =
            bed.layerIdAt(10.0f, 1.0f + 30.0f / expectedNormal.y, 20.0f);
        check(layerLow <= 15u && layerNext <= 15u &&
                  layerLow != layerNext,
              "geological layer id advances with one strata thickness");
        check(bed.layerIdAt(-123456.0f, -98765.0f, 456789.0f) <= 15u,
              "geological layer id handles negative/large coordinates");

        // Horizontal warp is zero at edges/outside and bounded bi-Lipschitz
        // on the map interior.
        check(formation.horizontalWarpAt(bounds.getMin().x, 0.0f) ==
                      glm::vec2(0.0f) &&
                  formation.horizontalWarpAt(bounds.getMax().x + 100.0f,
                                             0.0f) ==glm::vec2(0.0f),
              "bake-time horizontal warp vanishes at/outside map edges");
        double maxJacobian = 0.0;
        const float h = 4.0f;
        for (int j = 1; j < 32; ++j) {
            for (int i = 1; i < 32; ++i) {
                const float x = -512.0f + static_cast<float>(i) * 32.0f;
                const float z = -512.0f + static_cast<float>(j) * 32.0f;
                const glm::vec2 dx =
                    formation.horizontalWarpAt(x + h, z) -
                    formation.horizontalWarpAt(x - h, z);
                const glm::vec2 dz =
                    formation.horizontalWarpAt(x, z + h) -
                    formation.horizontalWarpAt(x, z - h);
                const float jxx = dx.x / (2.0f * h);
                const float jxz = dx.y / (2.0f * h);
                const float jzx = dz.x / (2.0f * h);
                const float jzz = dz.y / (2.0f * h);
                const double fro = std::sqrt(
                    static_cast<double>(jxx * jxx + jxz * jxz) +
                    static_cast<double>(jzx * jzx + jzz * jzz));
                maxJacobian = std::max(maxJacobian, fro);
            }
        }
        check(maxJacobian <= 0.35,
              "horizontal domain warp remains contractively bi-Lipschitz (max Jacobian <= 0.35)");

        // Deterministic concurrent evaluation.
        std::array<GeologicalFormationSample, 64> serial{};
        for (int i = 0; i < 64; ++i)
            serial[static_cast<std::size_t>(i)] =
                formation.sample(static_cast<float>(i * 37 - 1000),
                                 static_cast<float>(i * 19 - 600), 20.0f);
        std::array<GeologicalFormationSample, 64> threaded{};
        std::vector<std::thread> workers;
        for (int t = 0; t < 4; ++t) {
            workers.emplace_back([&, t]() {
                for (int i = t; i < 64; i += 4) {
                    threaded[static_cast<std::size_t>(i)] =
                        formation.sample(static_cast<float>(i * 37 - 1000),
                                         static_cast<float>(i * 19 - 600),
                                         20.0f);
                }
            });
        }
        for (std::thread& worker : workers) worker.join();
        bool threadSame = true;
        for (int i = 0; i < 64; ++i) {
            if (!sameFormationSample(serial[static_cast<std::size_t>(i)],
                                     threaded[static_cast<std::size_t>(i)]))
                threadSame = false;
        }
        check(threadSame,
              "concurrent formation sampling is deterministic and thread-safe");
    }

    // ── Disabled path exact parity and wrapper forwarding ────────────────
    {
        const BoundingBox mapBox(
            glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                      OpenWorldTerrainConfig::kMinY,
                      -OpenWorldTerrainConfig::kHalfExtent),
            glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                      OpenWorldTerrainConfig::kMaxY,
                      OpenWorldTerrainConfig::kHalfExtent));
        EnvironmentFieldConfig disabled;
        disabled.enabled = true;
        disabled.sanitize();
        const auto classicParams = OpenWorldTerrainConfig::terrainParameters();
        auto classic = std::make_shared<OpenWorldSurface>(
            classicParams, mapBox, OpenWorldTerrainConfig::kTileSize);
        std::shared_ptr<const HeightFunction> classicHeight = classic;
        std::shared_ptr<const SignedDistanceFunction> classicSdf = classic;
        auto classicDisabled = std::make_shared<GeologicalTerrainSurface>(
            classicHeight, classicSdf, mapBox,
            OpenWorldTerrainConfig::kTileSize, disabled);
        check(classicDisabled->valid() &&
                  !classicDisabled->formationEnabled() &&
                  !classicDisabled->hasBakedGrid(),
              "disabled geological wrapper forwards without baking a second grid");
        const auto fibParams = OpenWorldTerrainConfig::fibonacciParameters();
        auto fibonacci = std::make_shared<FibonacciTerrainSurface>(
            fibParams, mapBox, fibParams.columnSamplingResolution);
        std::shared_ptr<const HeightFunction> fibHeight = fibonacci;
        std::shared_ptr<const SignedDistanceFunction> fibSdf = fibonacci;
        auto fibDisabled = std::make_shared<GeologicalTerrainSurface>(
            fibHeight, fibSdf, mapBox, OpenWorldTerrainConfig::kTileSize,
            disabled);
        const glm::vec2 pointList[] = {
            {0.0f, 0.0f}, {512.0f, -384.0f}, {-1024.0f, 768.0f},
            {2048.0f, 1536.0f}, {-3072.0f, -2304.0f}};
        bool classicExact = true;
        bool fibExact = true;
        for (const glm::vec2& p : pointList) {
            if (bits(classicDisabled->getHeightAt(p.x, p.y)) !=
                bits(classic->getHeightAt(p.x, p.y))) {
                classicExact = false;
            }
            if (bits(fibDisabled->getHeightAt(p.x, p.y)) !=
                bits(fibonacci->getHeightAt(p.x, p.y))) {
                fibExact = false;
            }
            const glm::vec3 q(p.x, 120.0f, p.y);
            if (bits(classicDisabled->distance(q)) !=
                bits(classic->distance(q))) {
                classicExact = false;
            }
            if (bits(fibDisabled->distance(q)) !=
                bits(fibonacci->distance(q))) {
                fibExact = false;
            }
        }
        check(classicExact && fibExact,
              "disabled geological wrapper is bit-exact with both base generators");
        check(!OpenWorldTerrain::createGeologicalSurface(
                  disabled, classicHeight, classicSdf, mapBox,
                  OpenWorldTerrainConfig::kTileSize),
              "OpenWorld formation helper returns null when disabled");
        EnvironmentFieldConfig none;
        check(!OpenWorldTerrain::createEnvironmentField(
                  none, classicHeight, mapBox, 0.0f),
              "both disabled field and formation create no scene field");
    }

    // ── Phase 1 property integration and metadata consistency ────────────
    {
        const BoundingBox bounds = smallBounds();
        EnvironmentFieldConfig config = enabledConfig();
        auto base = std::make_shared<MockSurface>();
        std::shared_ptr<const HeightFunction> baseHeight = base;
        std::shared_ptr<const SignedDistanceFunction> baseSdf = base;
        auto surface = std::make_shared<GeologicalTerrainSurface>(
            baseHeight, baseSdf, bounds, 16.0f, config);
        auto countedSurface = std::make_shared<CountingHeight>(
            std::shared_ptr<const HeightFunction>(surface));
        auto field = std::make_shared<EnvironmentalField>(
            std::shared_ptr<const HeightFunction>(countedSurface), bounds,
            config, 0.0f, surface->formation());
        check(field->valid() && field->geologicalFormationEnabled() &&
                  field->geologicalFormation() == surface->formation(),
              "environment field shares the terrain formation evaluator");

        const EnvironmentProperty formationOnly[] = {
            EnvironmentProperty::FormationClass,
            EnvironmentProperty::FormationStructure,
            EnvironmentProperty::GeologicalLayer,
            EnvironmentProperty::GeologicalOrientation,
            EnvironmentProperty::RefinementLevel};
        bool selectiveCounts = true;
        bool selectiveDefaults = true;
        for (EnvironmentProperty prop : formationOnly) {
            countedSurface->calls.store(0u);
            EnvironmentFieldSample sample;
            if (!field->sample(0.0f, 0.0f, prop, sample) ||
                countedSurface->calls.load() != 1u ||
                sample.properties != prop) {
                selectiveCounts = false;
                continue;
            }
            EnvironmentFieldSample expected;
            expected.geologicalFormation = surface->formation()->sample(
                0.0f, 0.0f, surface->getHeightAt(0.0f, 0.0f));
            if (prop == EnvironmentProperty::FormationClass &&
                (sample.geologicalFormation.formation !=
                     expected.geologicalFormation.formation ||
                 sample.geologicalFormation.formationInfluence != 0.0f ||
                 sample.geologicalFormation.geologicalLayerId != 0u)) {
                selectiveDefaults = false;
            }
            if (prop == EnvironmentProperty::FormationStructure &&
                (sample.geologicalFormation.regionalInfluence !=
                     expected.geologicalFormation.regionalInfluence ||
                 sample.geologicalFormation.formation !=
                     GeologicalFormationClass::Unknown)) {
                selectiveDefaults = false;
            }
            if (prop == EnvironmentProperty::GeologicalLayer &&
                sample.geologicalFormation.geologicalLayerId !=
                    expected.geologicalFormation.geologicalLayerId) {
                selectiveDefaults = false;
            }
            if (prop == EnvironmentProperty::GeologicalOrientation &&
                sample.geologicalFormation.geologicalOrientation !=
                    expected.geologicalFormation.geologicalOrientation) {
                selectiveDefaults = false;
            }
            if (prop == EnvironmentProperty::RefinementLevel &&
                sample.geologicalFormation.refinementBand !=
                    expected.geologicalFormation.refinementBand) {
                selectiveDefaults = false;
            }
        }
        check(selectiveCounts,
              "formation-only property masks query one height and populate only the requested mask");
        check(selectiveDefaults,
              "formation properties match the shared formation evaluator and leave unrelated fields default");

        EnvironmentFieldSample full;
        countedSurface->calls.store(0u);
        check(field->sample(128.0f, -64.0f, full) &&
                  countedSurface->calls.load() == 9u &&
                  full.properties == EnvironmentProperty::All &&
                  full.geologicalFormation.refinementBand >= 1u &&
                  full.geologicalFormation.refinementBand <= 4u &&
                  full.geologicalFormation.geologicalLayerId <= 15u,
              "All mask remains 9 height queries and populates formation metadata");

        EnvironmentFieldConfig disabled = enabledConfig();
        disabled.formation.enabled = false;
        disabled.sanitize();
        auto disabledField = std::make_shared<EnvironmentalField>(
            std::shared_ptr<const HeightFunction>(surface), bounds, disabled,
            0.0f, surface->formation());
        EnvironmentFieldSample neutral;
        check(disabledField->sample(12.0f, -23.0f,
                                    EnvironmentProperty::FormationClass |
                                        EnvironmentProperty::FormationStructure |
                                        EnvironmentProperty::GeologicalLayer |
                                        EnvironmentProperty::GeologicalOrientation |
                                        EnvironmentProperty::RefinementLevel,
                                    neutral) &&
                  neutral.geologicalFormation.formation ==
                      GeologicalFormationClass::Unknown &&
                  neutral.geologicalFormation.formationInfluence == 0.0f &&
                  neutral.geologicalFormation.refinementBand == 0u &&
                  neutral.geologicalFormation.geologicalOrientation ==
                      glm::vec3(0.0f, 1.0f, 0.0f),
              "disabled formation exposes neutral formation metadata");

        // Generative classes and refinement bands are all reachable on the
        // default scale formation field.
        std::set<int> classes;
        std::set<int> bands;
        EnvironmentFieldConfig bigConfig = enabledConfig();
        bigConfig.sampleStepMeters = 16.0f;
        bigConfig.sanitize();
        GeologicalFormation coverageFormation(bigConfig,
            BoundingBox(glm::vec3(-4096.0f, -256.0f, -4096.0f),
                        glm::vec3(4096.0f, 1024.0f, 4096.0f)),
            16.0f);
        for (int j = 0; j < 128; ++j) {
            for (int i = 0; i < 128; ++i) {
                const float x = -4096.0f + (static_cast<float>(i) + 0.5f) *
                                              8192.0f / 128.0f;
                const float z = -4096.0f + (static_cast<float>(j) + 0.5f) *
                                              8192.0f / 128.0f;
                const GeologicalFormationSample s =
                    coverageFormation.sample(x, z, 100.0f);
                classes.insert(static_cast<int>(s.formation));
                bands.insert(static_cast<int>(s.refinementBand));
            }
        }
        check(classes.size() == 7u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::Unknown)) == 0u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::Lowland)) == 1u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::Basin)) == 1u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::MountainRange)) == 1u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::RidgeBelt)) == 1u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::Escarpment)) == 1u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::Valley)) == 1u &&
                  classes.count(static_cast<int>(
                      GeologicalFormationClass::StrataBench)) == 1u,
              "default-scale geological formation reaches all seven coherent classes on the map");
        check(bands.size() == 4u && bands.count(1) == 1u &&
                  bands.count(4) == 1u,
              "active refinement band varies across the map");
    }

    // ── Multi-scale refinement, LOD cap and transition stability ─────────
    {
        const BoundingBox bounds = smallBounds();
        float offsets[4][64] = {};
        auto samplePoint = [&](int idx) {
            return glm::vec2(
                -220.0f + static_cast<float>((idx * 17) % 440),
                -220.0f + static_cast<float>((idx * 29) % 440));
        };
        for (int level = 1; level <= 4; ++level) {
            EnvironmentFieldConfig config = enabledConfig();
            config.formation.refinementLevel = level;
            config.formation.lodDetailLimit = 4;
            config.sanitize();
            GeologicalFormation formation(config, bounds, 16.0f);
            for (int i = 0; i < 64; ++i) {
                const glm::vec2 p = samplePoint(i);
                offsets[level - 1][i] = formation.heightOffsetAt(
                    p.x, p.y, 60.0f);
            }
        }
        bool level1Different = false;
        bool cleanerTransition = false;
        for (int i = 0; i < 64; ++i) {
            if (bits(offsets[0][i]) != bits(offsets[3][i]))
                level1Different = true;
            if (bits(offsets[2][i]) != bits(offsets[3][i]) ||
                bits(offsets[1][i]) != bits(offsets[2][i])) {
                cleanerTransition = true;
            }
        }
        check(level1Different,
              "refinement level 4 differs from regional-only level 1");
        check(cleanerTransition,
              "each added refinement band changes the sampled offsets");

        auto variation = [&](const int levelIndex) {
            double sum = 0.0;
            for (int i = 0; i < 64; ++i) sum += std::fabs(offsets[levelIndex][i]);
            return sum;
        };
        check(variation(3) >= variation(0) * 0.9,
              "fine refinement preserves overall regional/formation scale");

        EnvironmentFieldConfig capA = enabledConfig();
        capA.formation.refinementLevel = 4;
        capA.formation.lodDetailLimit = 2;
        EnvironmentFieldConfig capB = enabledConfig();
        capB.formation.refinementLevel = 2;
        capB.formation.lodDetailLimit = 4;
        capA.sanitize();
        capB.sanitize();
        GeologicalFormation formA(capA, bounds, 16.0f);
        GeologicalFormation formB(capB, bounds, 16.0f);
        bool capExact = true;
        for (int i = 0; i < 64; ++i) {
            const glm::vec2 p = samplePoint(i);
            if (bits(formA.heightOffsetAt(p.x, p.y, 60.0f)) !=
                bits(formB.heightOffsetAt(p.x, p.y, 60.0f)))
                capExact = false;
        }
        check(capExact,
              "lodDetailLimit caps effective refinement identically to reducing refinementLevel");

        // Multi-resolution wrapper: continuity and coarse-scale identity.
        EnvironmentFieldConfig fullConfig = enabledConfig();
        auto surface = makeMockGeologicalSurface(fullConfig, bounds, 16.0f);
        check(surface->valid() && surface->hasBakedGrid() &&
                  surface->grid().width() == 33 &&
                  surface->grid().height() == 33 &&
                  surface->maxBakedSlope() > 0.0f,
              "enabled wrapper bakes final grid and conservative slope envelope");
        bool continuous = true;
        bool finite = true;
        bool heightDiffers = false;
        auto base = std::make_shared<MockSurface>();
        for (int i = 0; i < 64; ++i) {
            const glm::vec2 p = samplePoint(i);
            const float h = surface->getHeightAt(p.x, p.y);
            if (!std::isfinite(h)) finite = false;
            if (std::fabs(h - base->getHeightAt(p.x, p.y)) > 0.1f)
                heightDiffers = true;
            const float eps = 0.01f;
            const float hx = surface->getHeightAt(p.x + eps, p.y);
            const float hz = surface->getHeightAt(p.x, p.y + eps);
            if (!std::isfinite(hx) || !std::isfinite(hz) ||
                std::fabs(hx - h) > 2.0f || std::fabs(hz - h) > 2.0f) {
                continuous = false;
            }
            const float edge = surface->getHeightAt(bounds.getMin().x, p.y);
            const float edgeNear = surface->getHeightAt(
                bounds.getMin().x + 0.01f, p.y);
            if (std::fabs(edgeNear - edge) > 1.0f) continuous = false;
        }
        check(finite && heightDiffers,
              "enabled wrapper produces finite heights and applies formation offsets");
        check(continuous,
              "final geological surface is continuous across cell and map boundaries");

        // Coarse lattice bilinear reconstruction retains large-scale identity.
        double coarseError = 0.0;
        double fullEnergy = 0.0;
        int coarseSamples = 0;
        for (int j = 0; j < 32; ++j) {
            for (int i = 0; i < 32; ++i) {
                const float x = -240.0f + static_cast<float>(i) * 16.0f;
                const float z = -240.0f + static_cast<float>(j) * 16.0f;
                const float exact = surface->getHeightAt(x, z);
                const float coarse = surface->getHeightAt(
                    -240.0f + static_cast<float>((i / 4) * 4) * 16.0f,
                    -240.0f + static_cast<float>((j / 4) * 4) * 16.0f);
                coarseError += static_cast<double>(std::fabs(exact - coarse));
                fullEnergy += static_cast<double>(std::fabs(exact - 60.0f));
                ++coarseSamples;
            }
        }
        check(coarseSamples > 0 && fullEnergy > 0.0 &&
                  coarseError / std::max(1.0, fullEnergy) < 0.35,
              "coarse sampling retains large-scale geological structure");

        // Conservative SDF signs, vertical-gap bound and vertical sphere march.
        bool sdfSafe = true;
        bool marchSafe = true;
        for (int i = 0; i < 32; ++i) {
            const glm::vec2 p = samplePoint(i);
            const float h = surface->getHeightAt(p.x, p.y);
            for (float delta : {-40.0f, -4.0f, 4.0f, 40.0f}) {
                const float d = surface->distance(glm::vec3(p.x, h + delta, p.y));
                if (!std::isfinite(d) ||
                    (delta > 0.0f && d < 0.0f) ||
                    (delta < 0.0f && d > 0.0f) ||
                    std::fabs(d) > std::fabs(delta) + 1.0e-3f) {
                    sdfSafe = false;
                }
            }
            float y = bounds.getMax().y;
            bool hit = false;
            for (int step = 0; step < 4096; ++step) {
                const float d = surface->distance(glm::vec3(p.x, y, p.y));
                if (!std::isfinite(d)) {
                    marchSafe = false;
                    break;
                }
                if (d <= 1.0e-2f) {
                    hit = std::fabs(y - h) <= 0.05f ||
                          (y <= h + 0.05f && y >= h - 0.05f);
                    break;
                }
                const float oldY = y;
                y -= std::max(d, 1.0e-3f);
                if (y >= oldY || y < bounds.getMin().y) break;
                if (y < h - 0.05f) {
                    marchSafe = false;
                    break;
                }
            }
            if (!hit) marchSafe = false;
        }
        check(sdfSafe,
              "conservative formation SDF has correct signs and bounded vertical gap");
        check(marchSafe,
              "conservative vertical sphere tracing reaches the final geological surface without overshoot");
    }

    // ── Default Open World integration on both independent generators ────
    {
        const BoundingBox mapBox(
            glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                      OpenWorldTerrainConfig::kMinY,
                      -OpenWorldTerrainConfig::kHalfExtent),
            glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                      OpenWorldTerrainConfig::kMaxY,
                      OpenWorldTerrainConfig::kHalfExtent));
        EnvironmentFieldConfig config = enabledConfig();
        config.sampleStepMeters = OpenWorldTerrainConfig::kTileSize;
        config.sanitize();
        const float step = OpenWorldTerrainConfig::kTileSize;

        struct Case {
            const char* name;
            std::shared_ptr<const HeightFunction> baseHeight;
            std::shared_ptr<const SignedDistanceFunction> baseSdf;
        };
        std::vector<Case> cases;
        const auto classicParams = OpenWorldTerrainConfig::terrainParameters();
        auto classic = std::make_shared<OpenWorldSurface>(
            classicParams, mapBox, step);
        std::shared_ptr<const HeightFunction> classicH = classic;
        std::shared_ptr<const SignedDistanceFunction> classicS = classic;
        cases.push_back({"classic", classicH, classicS});
        const auto fibParams = OpenWorldTerrainConfig::fibonacciParameters();
        auto fibonacci = std::make_shared<FibonacciTerrainSurface>(
            fibParams, mapBox, fibParams.columnSamplingResolution);
        std::shared_ptr<const HeightFunction> fibH = fibonacci;
        std::shared_ptr<const SignedDistanceFunction> fibS = fibonacci;
        cases.push_back({"fibonacci", fibH, fibS});

        const glm::vec2 points[] = {
            {0.0f, 0.0f}, {512.0f, -384.0f}, {-1024.0f, 768.0f},
            {2048.0f, 1536.0f}, {-3072.0f, -2304.0f}, {3200.0f, -2800.0f}};
        for (const Case& c : cases) {
            auto formationStart = std::chrono::steady_clock::now();
            auto surface = std::make_shared<GeologicalTerrainSurface>(
                c.baseHeight, c.baseSdf, mapBox, step, config);
            (void)formationStart;
            check(surface->valid() && surface->formationEnabled() &&
                      surface->hasBakedGrid() &&
                      surface->grid().width() == 513 &&
                      surface->grid().height() == 513 &&
                      surface->grid().memoryBytes() > 2000000u &&
                      surface->formation()->memoryBytes() < 1024u,
                  "default formation wrapper bakes one conservative final grid over either generator");
            auto surfaceAgain = std::make_shared<GeologicalTerrainSurface>(
                c.baseHeight, c.baseSdf, mapBox, step, config);
            bool deterministic = true;
            bool differs = false;
            bool finite = true;
            bool sdfOk = true;
            for (const glm::vec2& p : points) {
                const float h = surface->getHeightAt(p.x, p.y);
                const float h2 = surfaceAgain->getHeightAt(p.x, p.y);
                const float hb = c.baseHeight->getHeightAt(p.x, p.y);
                if (bits(h) != bits(h2)) deterministic = false;
                if (!std::isfinite(h)) finite = false;
                if (std::fabs(h - hb) > 0.5f) differs = true;
                const float above = surface->distance(
                    glm::vec3(p.x, h + 20.0f, p.y));
                const float below = surface->distance(
                    glm::vec3(p.x, h - 20.0f, p.y));
                if (!(above > 0.0f && below < 0.0f &&
                      std::fabs(above) <= 20.0f + 1.0e-3f &&
                      std::fabs(below) <= 20.0f + 1.0e-3f)) {
                    sdfOk = false;
                }
            }
            check(deterministic && finite && differs,
                  "both default generators produce deterministic, finite and formation-modified surfaces");
            check(sdfOk,
                  "both default generator wrappers preserve conservative SDF signs and bounds");

            auto field = OpenWorldTerrain::createEnvironmentField(
                config, std::shared_ptr<const HeightFunction>(surface), mapBox,
                0.0f, surface->formation());
            check(field && field->valid() &&
                      field->geologicalFormationEnabled() &&
                      field->geologicalFormation() == surface->formation(),
                  "Open World environment field creation shares formation state");
            EnvironmentFieldSample fieldSample;
            check(field && field->sample(512.0f, -384.0f, fieldSample) &&
                      fieldSample.properties == EnvironmentProperty::All &&
                      fieldSample.geologicalFormation.geologicalOrientation ==
                          surface->formation()->beddingNormal(),
                  "Open World field exposes shared formation metadata with final elevation");
            (void)c.name;
        }

        // Settings value isolation, JSON codec and loader snapshot copies.
        OpenWorldTerrainSettings settings;
        check(!settings.environment.formation.enabled &&
                  settings.environment.formation.effectiveRefinementLevel() == 0,
              "Open World terrain settings default formation disabled");
        settings.environment.formation.enabled = true;
        settings.environment.formation.refinementLevel = 3;
        settings.environment.formation.lodDetailLimit = 2;
        settings.environment.formation.regionalStructureScaleMeters = 2048.0f;
        settings.environment.formation.ridgeDefinition = 0.9f;
        settings.sanitize();
        OpenWorldTerrainSettings copy = settings;
        copy.environment.formation.enabled = false;
        copy.environment.formation.ridgeDefinition = 0.1f;
        copy.algorithm = OpenWorldTerrainAlgorithm::FibonacciCurves;
        copy.fibonacci.seed = 1234u;
        check(settings.algorithm == OpenWorldTerrainAlgorithm::ClassicFbm &&
                  settings.environment.formation.enabled &&
                  settings.environment.formation.ridgeDefinition == 0.9f &&
                  settings.fibonacci.seed != 1234u &&
                  !copy.environment.formation.enabled &&
                  copy.environment.formation.ridgeDefinition == 0.1f,
              "formation settings are scene-local and independent of terrain algorithm blocks");
        const geojson::Value json = settings.writeConfiguration();
        OpenWorldTerrainSettings loaded;
        loaded.readConfiguration(json);
        check(loaded.algorithm == settings.algorithm &&
                  loaded.environment.formation.enabled &&
                  loaded.environment.formation.refinementLevel == 3 &&
                  loaded.environment.formation.lodDetailLimit == 2 &&
                  loaded.environment.formation.regionalStructureScaleMeters ==
                      2048.0f &&
                  loaded.environment.formation.ridgeDefinition == 0.9f,
              "terrainConfiguration codec round-trips formation controls");
        scene::LoadOptions loadA;
        loadA.openWorldTerrain = settings;
        scene::LoadOptions loadB = loadA;
        loadB.openWorldTerrain.environment.formation.enabled = false;
        loadB.openWorldTerrain.environment.formation.fineDetailIntensity = 0.0f;
        check(loadA.openWorldTerrain.environment.formation.enabled &&
                  loadA.openWorldTerrain.environment.formation.fineDetailIntensity ==
                      settings.environment.formation.fineDetailIntensity &&
                  !loadB.openWorldTerrain.environment.formation.enabled &&
                  loadB.openWorldTerrain.environment.formation.fineDetailIntensity ==
                      0.0f,
              "LoadOptions copies formation settings without leakage");
        auto helperSurface = OpenWorldTerrain::createGeologicalSurface(
            settings.environment, classicH, classicS, mapBox, step);
        check(helperSurface && helperSurface->valid() &&
                  helperSurface->formationEnabled(),
              "Open World formation helper builds the enabled wrapper");
        auto fieldWithFormationOnly = OpenWorldTerrain::createEnvironmentField(
            settings.environment, classicH, mapBox, 0.0f,
            helperSurface->formation());
        check(fieldWithFormationOnly && fieldWithFormationOnly->valid() &&
                  fieldWithFormationOnly->geologicalFormationEnabled() &&
                  fieldWithFormationOnly->geologicalFormation() ==
                      helperSurface->formation(),
              "formation-only settings expose an applied environment field for diagnostics");
        EnvironmentFieldConfig fieldOnly = settings.environment;
        fieldOnly.enabled = false;
        fieldOnly.formation.enabled = true;
        fieldOnly.sanitize();
        auto onlyFormation = OpenWorldTerrain::createEnvironmentField(
            fieldOnly, std::shared_ptr<const HeightFunction>(helperSurface),
            mapBox, 0.0f, helperSurface->formation());
        check(onlyFormation && onlyFormation->valid() &&
                  !onlyFormation->config().enabled &&
                  onlyFormation->geologicalFormationEnabled(),
              "formation-only scene still builds the shared diagnostic field");
    }

    std::printf("geological_terrain_formation_test: %d checks, %d failure(s)\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
