// CPU acceptance tests for the Phase 1 Geological and Environmental Field Core.
// Build/run: scripts/test_environment_field.sh

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/components/OpenWorldTerrain.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"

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

void near(float a, float b, float tolerance, const char* what) {
    ++checks;
    if (!(std::isfinite(a) && std::isfinite(b) &&
          std::fabs(a - b) <= tolerance)) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s (%.9g vs %.9g, tol %.9g)\n",
                     what, a, b, tolerance);
    }
}

bool sameSample(const EnvironmentFieldSample& a,
                const EnvironmentFieldSample& b) {
    return a.elevationMeters == b.elevationMeters &&
           a.slope == b.slope &&
           a.normal.x == b.normal.x && a.normal.y == b.normal.y &&
           a.normal.z == b.normal.z &&
           a.aspectRadians == b.aspectRadians &&
           a.curvaturePerMeter == b.curvaturePerMeter &&
           a.ridgeScore == b.ridgeScore &&
           a.valleyScore == b.valleyScore &&
           a.geologicalClass == b.geologicalClass &&
           a.rockExposure == b.rockExposure &&
           a.lithologyId == b.lithologyId &&
           a.rockHardness == b.rockHardness &&
           a.soilClass == b.soilClass &&
           a.soilDepthMeters == b.soilDepthMeters &&
           a.moisture == b.moisture &&
           a.geologicalFormation == b.geologicalFormation &&
           a.properties == b.properties;
}

class MockHeightFunction : public HeightFunction {
public:
    using Function = std::function<float(float, float)>;

    explicit MockHeightFunction(Function function)
        : function_(std::move(function)) {}

    float getHeightAt(float x, float z) const override {
        calls.fetch_add(1u, std::memory_order_relaxed);
        return function_(x, z);
    }

    std::size_t callCount() const {
        return calls.load(std::memory_order_relaxed);
    }
    void resetCalls() const {
        calls.store(0u, std::memory_order_relaxed);
    }

private:
    Function function_;
    mutable std::atomic<std::size_t> calls{0u};
};

class MutableHeightFunction : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        return offset + 0.1f * x + 0.05f * z;
    }

    float offset = 10.0f;
};

BoundingBox testBounds() {
    return BoundingBox(glm::vec3(-512.0f, -256.0f, -512.0f),
                       glm::vec3(512.0f, 1024.0f, 512.0f));
}

EnvironmentFieldConfig testConfig() {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x1234ABCDu;
    config.sampleStepMeters = 16.0f;
    config.curvatureReferencePerMeter = 0.01f;
    config.sanitize();
    return config;
}

std::shared_ptr<EnvironmentalField> makeField(
    const std::shared_ptr<HeightFunction>& function,
    const EnvironmentFieldConfig& config,
    float waterLevel = 0.0f,
    const BoundingBox& bounds = testBounds()) {
    return std::make_shared<EnvironmentalField>(
        std::shared_ptr<const HeightFunction>(function), bounds, config,
        waterLevel);
}

} // namespace

int main() {
    // ── Config, property mask and enum mapping contract ──────────────────
    {
        EnvironmentFieldConfig defaults;
        check(!defaults.enabled && defaults.seed == 0x5F1B0A21u &&
                  defaults.sampleStepMeters == 16.0f &&
                  defaults.cacheCapacity == 0u,
              "environment field defaults are disabled, deterministic, uncached");
        defaults.sanitize();
        EnvironmentFieldConfig again = defaults;
        again.sanitize();
        check(defaults.sampleStepMeters == again.sampleStepMeters &&
                  defaults.exposedRockNormalY == again.exposedRockNormalY &&
                  defaults.seed == again.seed,
              "environment config sanitize is idempotent");

        EnvironmentFieldConfig invalid;
        invalid.sampleStepMeters = std::numeric_limits<float>::quiet_NaN();
        invalid.exposedRockNormalY = 99.0f;
        invalid.soilNormalY = -5.0f;
        invalid.maxSoilDepthMeters = 1.0e9f;
        invalid.sandBandMeters = -20.0f;
        invalid.gravelBandMeters = std::numeric_limits<float>::infinity();
        invalid.alluvialBandMeters = 1.0e9f;
        invalid.curvatureReferencePerMeter = 0.0f;
        invalid.beddingDipDegrees = 800.0f;
        invalid.beddingAzimuthDegrees = 720.0f;
        invalid.strataThicknessMeters = 0.0f;
        invalid.cacheCapacity = 1'000'000u;
        invalid.sanitize();
        check(std::isfinite(invalid.sampleStepMeters) &&
                  invalid.sampleStepMeters >= 1.0f &&
                  invalid.sampleStepMeters <= 128.0f &&
                  std::isfinite(invalid.exposedRockNormalY) &&
                  invalid.exposedRockNormalY >= 0.05f &&
                  invalid.exposedRockNormalY <= 0.97f &&
                  std::isfinite(invalid.soilNormalY) &&
                  invalid.soilNormalY >= invalid.exposedRockNormalY + 0.01f &&
                  invalid.soilNormalY <= 0.999f &&
                  invalid.maxSoilDepthMeters >= 0.1f &&
                  invalid.maxSoilDepthMeters <= 10.0f &&
                  invalid.sandBandMeters == 0.0f &&
                  invalid.gravelBandMeters == 3.0f &&
                  invalid.alluvialBandMeters == 256.0f &&
                  invalid.curvatureReferencePerMeter >= 1.0e-5f &&
                  invalid.beddingDipDegrees == 80.0f &&
                  std::fabs(invalid.beddingAzimuthDegrees) <= 180.0f &&
                  invalid.strataThicknessMeters >= 2.0f &&
                  invalid.strataThicknessMeters <= 256.0f &&
                  invalid.cacheCapacity == 65536u,
              "environment config sanitizes all invalid finite/range fields");

        EnvironmentFieldConfig config;
        config.enabled = true;
        config.seed = 424242u;
        config.sampleStepMeters = 12.0f;
        config.exposedRockNormalY = 0.81f;
        config.soilNormalY = 0.95f;
        config.maxSoilDepthMeters = 3.25f;
        config.sandBandMeters = 7.5f;
        config.gravelBandMeters = 2.5f;
        config.alluvialBandMeters = 16.0f;
        config.curvatureReferencePerMeter = 0.0075f;
        config.beddingDipDegrees = 18.0f;
        config.beddingAzimuthDegrees = -35.0f;
        config.strataThicknessMeters = 32.0f;
        config.cacheCapacity = 128u;
        config.sanitize();
        const geojson::Value json = config.toJson();
        check(json.isObject() && json.find("environmentField") == nullptr,
              "environment config writes a JSON object");
        EnvironmentFieldConfig parsed;
        parsed.fromJson(json);
        check(parsed.enabled == config.enabled && parsed.seed == config.seed &&
                  parsed.sampleStepMeters == config.sampleStepMeters &&
                  parsed.exposedRockNormalY == config.exposedRockNormalY &&
                  parsed.soilNormalY == config.soilNormalY &&
                  parsed.maxSoilDepthMeters == config.maxSoilDepthMeters &&
                  parsed.sandBandMeters == config.sandBandMeters &&
                  parsed.gravelBandMeters == config.gravelBandMeters &&
                  parsed.alluvialBandMeters == config.alluvialBandMeters &&
                  parsed.curvatureReferencePerMeter ==
                      config.curvatureReferencePerMeter &&
                  parsed.beddingDipDegrees == config.beddingDipDegrees &&
                  parsed.beddingAzimuthDegrees == config.beddingAzimuthDegrees &&
                  parsed.strataThicknessMeters == config.strataThicknessMeters &&
                  parsed.cacheCapacity == config.cacheCapacity,
              "environment config JSON round-trip preserves all fields");
        check((EnvironmentProperty::Elevation | EnvironmentProperty::Slope) ==
                  static_cast<EnvironmentProperty>(
                      static_cast<std::uint32_t>(EnvironmentProperty::Elevation) |
                      static_cast<std::uint32_t>(EnvironmentProperty::Slope)),
              "environment property bitmask OR works");
        check(hasEnvironmentProperty(
                  EnvironmentProperty::Elevation | EnvironmentProperty::Moisture,
                  EnvironmentProperty::Moisture) &&
                  !hasEnvironmentProperty(EnvironmentProperty::Elevation,
                                          EnvironmentProperty::Moisture),
              "environment property membership works");
        std::set<std::string> names;
        std::set<std::string> keys;
        for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(
                                      GeologicalClass::AlluvialDeposit); ++i) {
            const auto value = static_cast<GeologicalClass>(i);
            names.insert(geologicalClassName(value));
            keys.insert(geologicalMaterialKey(value));
            check(geologicalClassName(value) != nullptr &&
                      *geologicalClassName(value) != '\0' &&
                      geologicalMaterialKey(value) != nullptr,
                  "geological class name/key non-empty");
        }
        check(names.size() == 7u && keys.size() == 7u &&
                  keys.count("rock.exposed") == 1u &&
                  keys.count("rock.sedimentary") == 1u &&
                  keys.count("alluvium") == 1u,
              "geological class semantic keys are distinct and stable");
        std::set<std::string> soilNames;
        std::set<std::string> soilKeys;
        for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(
                                      SoilClass::Loam); ++i) {
            const auto value = static_cast<SoilClass>(i);
            soilNames.insert(soilClassName(value));
            soilKeys.insert(soilMaterialKey(value));
            check(soilClassName(value) != nullptr &&
                      soilMaterialKey(value) != nullptr,
                  "soil class name/key non-empty");
        }
        check(soilNames.size() == 6u && soilKeys.size() == 6u,
              "soil class semantic keys are distinct");
        check(std::is_trivially_copyable_v<EnvironmentFieldConfig> &&
                  std::is_trivially_copyable_v<EnvironmentFieldSample> &&
                  std::is_standard_layout_v<EnvironmentFieldSample>,
              "config and sample remain compact value types for future GPU packing");
    }

    // ── Analytic height functions: slope, normal, aspect, curvature ──────
    {
        auto flatSource = std::make_shared<MockHeightFunction>(
            [](float, float) { return 10.0f; });
        auto flatField = makeField(flatSource, testConfig());
        EnvironmentFieldSample flat;
        check(flatField->valid() &&
                  flatField->sample(12.5f, -7.25f, flat) &&
                  flat.properties == EnvironmentProperty::All,
              "flat terrain field samples all implemented properties");
        check(flat.elevationMeters == 10.0f, "elevation matches flat terrain");
        near(flat.slope, 0.0f, 1.0e-7f, "flat slope is zero");
        near(flat.normal.x, 0.0f, 1.0e-7f, "flat normal x");
        near(flat.normal.y, 1.0f, 1.0e-7f, "flat normal y");
        near(flat.normal.z, 0.0f, 1.0e-7f, "flat normal z");
        near(flat.aspectRadians, 0.0f, 1.0e-7f, "flat aspect is zero");
        near(flat.curvaturePerMeter, 0.0f, 1.0e-7f, "flat curvature is zero");
        near(flat.ridgeScore, 0.0f, 1.0e-7f, "flat ridge score zero");
        near(flat.valleyScore, 0.0f, 1.0e-7f, "flat valley score zero");
        check(flat.lithologyId <= 7u && flat.rockHardness >= 0.25f &&
                  flat.rockHardness <= 0.95f &&
                  flat.soilDepthMeters > 0.0f &&
                  flat.moisture >= 0.0f && flat.moisture <= 1.0f,
              "flat terrain outputs stay in documented ranges");

        auto planeXSource = std::make_shared<MockHeightFunction>(
            [](float x, float) { return 0.5f * x + 2.0f; });
        auto planeXField = makeField(planeXSource, testConfig());
        EnvironmentFieldSample planeX;
        check(planeXField->sample(0.0f, 0.0f, planeX),
              "planeX samples");
        near(planeX.elevationMeters, 2.0f, 1.0e-6f, "planeX elevation");
        near(planeX.slope, 0.5f, 1.0e-6f, "planeX slope");
        const float invNorm = 1.0f / std::sqrt(1.25f);
        near(planeX.normal.x, -0.5f * invNorm, 1.0e-5f, "planeX normal x");
        near(planeX.normal.y, invNorm, 1.0e-5f, "planeX normal y");
        near(planeX.normal.z, 0.0f, 1.0e-6f, "planeX normal z");
        near(planeX.aspectRadians, 3.14159265f, 1.0e-4f,
             "planeX downhill aspect points to -X");
        near(planeX.curvaturePerMeter, 0.0f, 1.0e-6f,
             "linear plane curvature is zero");

        auto planeZSource = std::make_shared<MockHeightFunction>(
            [](float, float z) { return -0.25f * z + 1.0f; });
        auto planeZField = makeField(planeZSource, testConfig());
        EnvironmentFieldSample planeZ;
        check(planeZField->sample(0.0f, 0.0f, planeZ),
              "planeZ samples");
        near(planeZ.slope, 0.25f, 1.0e-6f, "planeZ slope");
        near(planeZ.normal.z, 0.25f / std::sqrt(1.0625f), 1.0e-5f,
             "planeZ normal z");
        near(planeZ.aspectRadians, 1.57079633f, 1.0e-4f,
             "planeZ downhill aspect points to +Z");

        auto bowlSource = std::make_shared<MockHeightFunction>(
            [](float x, float z) {
                return 0.001f * (x * x + z * z) + 5.0f;
            });
        auto bowlField = makeField(bowlSource, testConfig());
        EnvironmentFieldSample bowl;
        check(bowlField->sample(100.0f, 50.0f, bowl), "bowl samples");
        const float expectedGx = 0.2f;
        const float expectedGz = 0.1f;
        const float expectedSlope =
            std::sqrt(expectedGx * expectedGx + expectedGz * expectedGz);
        near(bowl.slope, expectedSlope, 1.0e-5f, "bowl analytic slope");
        near(bowl.normal.x, -expectedGx / std::sqrt(1.05f), 1.0e-5f,
             "bowl normal x");
        near(bowl.normal.y, 1.0f / std::sqrt(1.05f), 1.0e-5f,
             "bowl normal y");
        near(bowl.normal.z, -expectedGz / std::sqrt(1.05f), 1.0e-5f,
             "bowl normal z");
        const float expectedCurvature =
            (0.002f * (1.0f + expectedGz * expectedGz) +
             0.002f * (1.0f + expectedGx * expectedGx)) /
            (2.0f * std::pow(1.05f, 1.5f));
        near(bowl.curvaturePerMeter, expectedCurvature, 1.0e-6f,
             "bowl analytic mean curvature");
        check(bowl.valleyScore > 0.0f && bowl.ridgeScore == 0.0f,
              "concave bowl yields valley score, not ridge score");

        auto hillSource = std::make_shared<MockHeightFunction>(
            [](float x, float z) {
                return -0.001f * (x * x + z * z) + 100.0f;
            });
        auto hillField = makeField(hillSource, testConfig());
        EnvironmentFieldSample hill;
        check(hillField->sample(100.0f, 50.0f, hill), "hill samples");
        check(hill.curvaturePerMeter < 0.0f && hill.ridgeScore > 0.0f &&
                  hill.valleyScore == 0.0f,
              "convex hill yields negative curvature and ridge score");
    }

    // ── Selective property evaluation ────────────────────────────────────
    {
        auto config = testConfig();
        config.cacheCapacity = 0u;
        auto run = [&](EnvironmentProperty mask, std::size_t& calls,
                       EnvironmentFieldSample& out) {
            auto source = std::make_shared<MockHeightFunction>(
                [](float x, float z) {
                    return 0.001f * (x * x + z * z) + 0.2f * x;
                });
            auto field = makeField(source, config);
            source->resetCalls();
            const bool ok = field->sample(32.0f, -16.0f, mask, out);
            calls = source->callCount();
            return ok;
        };
        std::size_t calls = 0;
        EnvironmentFieldSample sample;
        check(run(EnvironmentProperty::None, calls, sample) &&
                  calls == 0u &&
                  sample.properties == EnvironmentProperty::None &&
                  sample.elevationMeters == 0.0f,
              "None mask performs no terrain queries");
        check(run(EnvironmentProperty::Elevation, calls, sample) &&
                  calls == 1u &&
                  sample.properties == EnvironmentProperty::Elevation &&
                  sample.elevationMeters != 0.0f && sample.slope == 0.0f &&
                  sample.geologicalClass == GeologicalClass::Unknown,
              "Elevation-only mask queries height once and computes only elevation");
        check(run(EnvironmentProperty::Slope, calls, sample) &&
                  calls == 5u &&
                  sample.properties == EnvironmentProperty::Slope &&
                  sample.slope > 0.0f && sample.elevationMeters == 0.0f &&
                  sample.curvaturePerMeter == 0.0f,
              "Slope-only mask uses central differences and leaves other fields default");
        check(run(EnvironmentProperty::Orientation, calls, sample) &&
                  calls == 5u &&
                  sample.properties == EnvironmentProperty::Orientation &&
                  sample.normal.y > 0.0f && sample.slope == 0.0f,
              "Orientation-only mask computes normal/aspect with 5 height queries");
        check(run(EnvironmentProperty::Slope | EnvironmentProperty::Orientation,
                  calls, sample) &&
                  calls == 5u &&
                  sample.slope > 0.0f && sample.normal.y > 0.0f,
              "Slope+Orientation share the same 5 height queries");
        check(run(EnvironmentProperty::Curvature, calls, sample) &&
                  calls == 9u &&
                  sample.properties == EnvironmentProperty::Curvature &&
                  sample.curvaturePerMeter != 0.0f &&
                  sample.normal.y == 1.0f && sample.slope == 0.0f,
              "Curvature-only mask queries 9 vertices for mixed second derivative");
        check(run(EnvironmentProperty::RidgeValley, calls, sample) &&
                  calls == 9u &&
                  (sample.ridgeScore > 0.0f || sample.valleyScore > 0.0f) &&
                  sample.curvaturePerMeter == 0.0f,
              "RidgeValley-only mask reuses curvature work and leaves curvature default");
        check(run(EnvironmentProperty::Lithology | EnvironmentProperty::RockHardness,
                  calls, sample) &&
                  calls == 1u &&
                  sample.lithologyId <= 7u &&
                  sample.rockHardness >= 0.25f &&
                  sample.geologicalClass == GeologicalClass::Unknown &&
                  sample.moisture == 0.0f,
              "Lithology+Hardness need only elevation for strata analytically");
        check(run(EnvironmentProperty::GeologicalClass, calls, sample) &&
                  calls == 9u &&
                  sample.geologicalClass != GeologicalClass::Unknown &&
                  sample.soilDepthMeters == 0.0f &&
                  sample.moisture == 0.0f &&
                  sample.rockExposure == 0.0f,
              "GeologicalClass computes internal dependencies without filling unrelated outputs");
        check(run(EnvironmentProperty::SoilClass, calls, sample) &&
                  calls == 9u &&
                  sample.geologicalClass == GeologicalClass::Unknown &&
                  static_cast<std::uint8_t>(sample.soilClass) <
                      static_cast<std::uint8_t>(SoilClass::Count),
              "SoilClass computes internal dependencies selectively");
        check(run(EnvironmentProperty::Moisture, calls, sample) &&
                  calls == 9u &&
                  sample.moisture >= 0.0f && sample.moisture <= 1.0f &&
                  sample.geologicalClass == GeologicalClass::Unknown,
              "Moisture-only mask computes terrain/soil dependencies selectively");
        check(run(EnvironmentProperty::All, calls, sample) &&
                  calls == 9u &&
                  sample.properties == EnvironmentProperty::All,
              "All mask shares maximum 9 terrain queries");
    }

    // ── Geological / soil classification rules ───────────────────────────
    {
        auto classify = [](std::shared_ptr<HeightFunction> source,
                           const EnvironmentFieldConfig& config,
                           float waterLevel = 0.0f) {
            auto field = makeField(source, config, waterLevel);
            EnvironmentFieldSample sample;
            const bool ok = field->sample(0.0f, 0.0f, sample);
            return std::pair<bool, EnvironmentFieldSample>{ok, sample};
        };
        const auto config = testConfig();

        auto steep = classify(
            std::make_shared<MockHeightFunction>(
                [](float x, float) { return 3.0f * x; }),
            config);
        check(steep.first &&
                  steep.second.geologicalClass ==
                      GeologicalClass::ExposedRock &&
                  steep.second.soilClass == SoilClass::Bedrock &&
                  steep.second.rockExposure > 0.75f,
              "steep terrain classifies as exposed rock / bedrock");

        auto moderate = classify(
            std::make_shared<MockHeightFunction>(
                [](float x, float) { return 0.5f * x; }),
            config);
        check(moderate.first &&
                  moderate.second.geologicalClass ==
                      GeologicalClass::Sedimentary &&
                  moderate.second.soilClass == SoilClass::Bedrock &&
                  moderate.second.rockExposure > 0.3f,
              "moderate rock slope classifies as sedimentary terrain");

        auto flatHigh = classify(
            std::make_shared<MockHeightFunction>(
                [](float, float) { return 100.0f; }),
            config);
        check(flatHigh.first &&
                  flatHigh.second.geologicalClass == GeologicalClass::Soil &&
                  (flatHigh.second.soilClass == SoilClass::Loam ||
                   flatHigh.second.soilClass == SoilClass::ThinSoil) &&
                  flatHigh.second.soilDepthMeters > 0.18f &&
                  flatHigh.second.rockExposure < 0.3f,
              "high gentle terrain classifies as soil with loam/thin soil");

        auto lowFlat = classify(
            std::make_shared<MockHeightFunction>(
                [](float, float) { return 2.0f; }),
            config);
        check(lowFlat.first &&
                  lowFlat.second.geologicalClass == GeologicalClass::Sand &&
                  lowFlat.second.soilClass == SoilClass::Sandy,
              "low flat terrain classifies as sand");

        auto lowSlope = classify(
            std::make_shared<MockHeightFunction>(
                [](float x, float) { return 1.0f + 0.2f * x; }),
            config);
        check(lowSlope.first &&
                  lowSlope.second.geologicalClass == GeologicalClass::Gravel &&
                  lowSlope.second.soilClass == SoilClass::Gravelly,
              "coarse low-band slope classifies as gravel");

        auto lowBowl = classify(
            std::make_shared<MockHeightFunction>(
                [](float x, float z) {
                    return 1.0f + 0.02f * (x * x + z * z);
                }),
            config);
        check(lowBowl.first &&
                  lowBowl.second.geologicalClass ==
                      GeologicalClass::AlluvialDeposit &&
                  lowBowl.second.soilClass == SoilClass::Alluvial,
              "low concave basin classifies as alluvial deposit");

        // Water level shifts classification (same terrain, different sea level).
        auto dryHigh = classify(
            std::make_shared<MockHeightFunction>(
                [](float, float) { return 20.0f; }),
            config, 0.0f);
        auto shiftedWater = classify(
            std::make_shared<MockHeightFunction>(
                [](float, float) { return 20.0f; }),
            config, 25.0f);
        check(dryHigh.first && shiftedWater.first &&
                  dryHigh.second.geologicalClass == GeologicalClass::Soil &&
                  shiftedWater.second.geologicalClass == GeologicalClass::Sand,
              "classification uses supplied terrain water level");

        // Seed affects lithology/hardness deterministically.
        auto seedSource = std::make_shared<MockHeightFunction>(
            [](float x, float z) { return 40.0f + 0.01f * x * z; });
        EnvironmentFieldConfig seedA = config;
        seedA.seed = 111u;
        EnvironmentFieldConfig seedB = config;
        seedB.seed = 222u;
        auto fieldA = makeField(seedSource, seedA);
        auto fieldB = makeField(seedSource, seedB);
        bool changed = false;
        bool deterministic = true;
        for (int i = 0; i < 16; ++i) {
            EnvironmentFieldSample a;
            EnvironmentFieldSample b;
            EnvironmentFieldSample a2;
            fieldA->sample(static_cast<float>(i) * 73.0f - 400.0f,
                           static_cast<float>(i) * 29.0f - 200.0f, a);
            fieldB->sample(static_cast<float>(i) * 73.0f - 400.0f,
                           static_cast<float>(i) * 29.0f - 200.0f, b);
            fieldA->sample(static_cast<float>(i) * 73.0f - 400.0f,
                           static_cast<float>(i) * 29.0f - 200.0f, a2);
            if (!sameSample(a, a2)) deterministic = false;
            if (a.lithologyId != b.lithologyId ||
                a.rockHardness != b.rockHardness ||
                a.soilDepthMeters != b.soilDepthMeters ||
                a.moisture != b.moisture) {
                changed = true;
            }
        }
        check(deterministic, "repeated samples are identical");
        check(changed, "different deterministic seeds produce different field variation");

        // Config changes affect deterministic outputs.
        auto soilSource = std::make_shared<MockHeightFunction>(
            [](float, float) { return 120.0f; });
        EnvironmentFieldConfig shallow = config;
        shallow.maxSoilDepthMeters = 1.0f;
        EnvironmentFieldConfig deep = config;
        deep.maxSoilDepthMeters = 2.0f;
        auto shallowField = makeField(soilSource, shallow);
        auto deepField = makeField(soilSource, deep);
        EnvironmentFieldSample shallowSample;
        EnvironmentFieldSample deepSample;
        shallowField->sample(3.0f, 4.0f, shallowSample);
        deepField->sample(3.0f, 4.0f, deepSample);
        check(deepSample.soilDepthMeters > shallowSample.soilDepthMeters,
              "soil depth config changes deterministic soil depth");
    }

    // ── Boundaries, negative/large coordinates, invalid inputs ───────────
    {
        auto source = std::make_shared<MockHeightFunction>(
            [](float x, float z) {
                return 25.0f + 0.05f * x - 0.02f * z;
            });
        auto field = makeField(source, testConfig());
        const auto bounds = field->bounds();
        const glm::vec3 mn = bounds.getMin();
        const glm::vec3 mx = bounds.getMax();
        const glm::vec2 cases[] = {
            {mn.x, mn.z}, {mx.x, mx.z}, {mn.x, 123.0f}, {mx.x, -123.0f},
            {mn.x - 100.0f, mn.z - 100.0f}, {mx.x + 1000.0f, mx.z + 999.0f},
            {-123456.75f, -98765.25f}, {1.0e6f, -1.0e6f},
        };
        bool allOk = true;
        bool allFinite = true;
        for (const glm::vec2& point : cases) {
            EnvironmentFieldSample sample;
            if (!field->sample(point.x, point.y, sample)) {
                allOk = false;
                continue;
            }
            if (!std::isfinite(sample.elevationMeters) ||
                !std::isfinite(sample.slope) ||
                !std::isfinite(sample.curvaturePerMeter) ||
                !std::isfinite(sample.normal.x) ||
                !std::isfinite(sample.normal.y) ||
                !std::isfinite(sample.normal.z) ||
                !std::isfinite(sample.aspectRadians) ||
                !std::isfinite(sample.moisture) ||
                sample.elevationMeters !=
                    25.0f + 0.05f * point.x - 0.02f * point.y) {
                allFinite = false;
            }
        }
        check(allOk, "bounds/outside/negative/large coordinates all sample successfully");
        check(allFinite, "all boundary and large-coordinate samples are finite and height-consistent");

        EnvironmentFieldSample invalidOut;
        invalidOut.elevationMeters = 123.0f;
        check(!field->sample(std::numeric_limits<float>::quiet_NaN(), 0.0f,
                             invalidOut) &&
                  invalidOut.elevationMeters == 0.0f &&
                  invalidOut.properties == EnvironmentProperty::None,
              "NaN input returns false and resets output");
        invalidOut.moisture = 0.5f;
        check(!field->sample(0.0f, std::numeric_limits<float>::infinity(),
                             invalidOut) &&
                  invalidOut.moisture == 0.0f,
              "infinite input returns false and resets output");

        auto nanSource = std::make_shared<MockHeightFunction>(
            [](float, float) -> float {
                return std::numeric_limits<float>::quiet_NaN();
            });
        auto nanField = makeField(nanSource, testConfig());
        invalidOut.slope = 7.0f;
        check(!nanField->sample(0.0f, 0.0f, invalidOut) &&
                  invalidOut.slope == 0.0f,
              "non-finite terrain height fails safely and resets output");

        auto nanNeighbour = std::make_shared<MockHeightFunction>(
            [](float x, float) -> float {
                return x > 5.0f ? std::numeric_limits<float>::quiet_NaN() : 10.0f;
            });
        auto nanNeighbourField = makeField(nanNeighbour, testConfig());
        check(!nanNeighbourField->sample(
                  0.0f, 0.0f, EnvironmentProperty::Slope, invalidOut),
              "non-finite height neighbour fails requested derivative safely");

        EnvironmentalField defaultField;
        check(!defaultField.valid() &&
                  !defaultField.sample(0.0f, 0.0f, invalidOut),
              "default-constructed field is invalid and safe");
        auto nullField = std::make_shared<EnvironmentalField>(
            std::shared_ptr<const HeightFunction>{}, testBounds(),
            testConfig(), 0.0f);
        check(!nullField->valid(), "null height function yields invalid field");
    }

    // ── Cache correctness, hits and region invalidation ──────────────────
    {
        EnvironmentFieldConfig config = testConfig();
        config.cacheCapacity = 0u;
        auto source = std::make_shared<MockHeightFunction>(
            [](float x, float z) {
                return 0.001f * (x * x + z * z) + 0.2f * x - 5.0f;
            });
        auto directField = makeField(source, config);

        EnvironmentFieldConfig cachedConfig = config;
        cachedConfig.cacheCapacity = 32u;
        auto cachedField = makeField(source, cachedConfig);
        source->resetCalls();
        directField->clearCache();
        EnvironmentFieldSample direct;
        check(directField->sample(42.0f, -17.0f, direct),
              "direct field sample succeeds");
        const std::size_t directCalls = source->callCount();
        source->resetCalls();
        EnvironmentFieldSample first;
        check(cachedField->sample(42.0f, -17.0f, first) &&
                  source->callCount() == directCalls &&
                  cachedField->cacheMisses() == 1u &&
                  cachedField->cacheHits() == 0u &&
                  cachedField->cacheEntryCount() == 1u,
              "cache miss matches direct cost and increments miss count");
        EnvironmentFieldSample second;
        source->resetCalls();
        check(cachedField->sample(42.0f, -17.0f, second) &&
                  source->callCount() == 0u &&
                  cachedField->cacheHits() == 1u &&
                  cachedField->cacheEntryCount() == 1u &&
                  sameSample(first, second) && sameSample(first, direct),
              "cache hit avoids terrain queries and returns exact direct result");
        EnvironmentFieldSample slopeCached;
        source->resetCalls();
        check(cachedField->sample(42.0f, -17.0f,
                                  EnvironmentProperty::Slope,
                                  slopeCached) &&
                  source->callCount() == 5u &&
                  cachedField->cacheMisses() == 2u &&
                  cachedField->cacheEntryCount() == 2u,
              "cache keys include requested property mask");
        cachedField->invalidateRegion(41.0f, -18.0f, 43.0f, -16.0f);
        check(cachedField->cacheEntryCount() == 0u,
              "region invalidation clears cached entries inside region");
        source->resetCalls();
        check(cachedField->sample(42.0f, -17.0f, second) &&
                  source->callCount() == directCalls &&
                  cachedField->cacheMisses() == 3u,
              "sample after invalidation recomputes from terrain");
        EnvironmentFieldSample other;
        check(cachedField->sample(100.0f, 80.0f, other) &&
                  cachedField->cacheEntryCount() >= 1u,
              "a new cached point stores an entry");
        const std::size_t entriesBeforeFarInvalidation =
            cachedField->cacheEntryCount();
        cachedField->invalidateRegion(-10.0f, -10.0f, 10.0f, 10.0f);
        check(cachedField->cacheEntryCount() == entriesBeforeFarInvalidation,
              "region invalidation leaves entries outside region intact");
        source->resetCalls();
        EnvironmentFieldSample otherHit;
        check(cachedField->sample(100.0f, 80.0f, otherHit) &&
                  source->callCount() == 0u && sameSample(other, otherHit),
              "entry outside invalidated region remains a valid cache hit");
        cachedField->clearCache();
        check(cachedField->cacheEntryCount() == 0u &&
                  cachedField->cacheHits() == 0u &&
                  cachedField->cacheMisses() == 0u &&
                  cachedField->sample(42.0f, -17.0f, first),
              "clearCache empties and resets cache counters");

        // Capacity pressure must not change results or corrupt entries.
        EnvironmentFieldConfig tinyConfig = config;
        tinyConfig.cacheCapacity = 1u;
        auto tinyField = makeField(source, tinyConfig);
        bool collisionOk = true;
        for (int i = 0; i < 16; ++i) {
            const float x = static_cast<float>(i) * 31.0f - 200.0f;
            const float z = static_cast<float>(i) * 17.0f - 100.0f;
            EnvironmentFieldSample a;
            EnvironmentFieldSample b;
            directField->sample(x, z, a);
            tinyField->sample(x, z, b);
            if (!sameSample(a, b)) collisionOk = false;
        }
        check(collisionOk && tinyField->cacheEntryCount() <= 1u,
              "cache capacity pressure and eviction never alter results");

        // Mutable terrain source demonstrates invalidation behaviour.
        auto mutableHeight = std::make_shared<MutableHeightFunction>();
        EnvironmentFieldConfig mutableConfig = testConfig();
        mutableConfig.cacheCapacity = 8u;
        auto mutableField = makeField(mutableHeight, mutableConfig);
        EnvironmentFieldSample before;
        check(mutableField->sample(10.0f, 20.0f, before) &&
                  std::fabs(before.elevationMeters - 12.0f) < 1.0e-5f,
              "mutable terrain baseline sample");
        mutableHeight->offset = 20.0f;
        EnvironmentFieldSample cachedStale;
        check(mutableField->sample(10.0f, 20.0f, cachedStale) &&
                  cachedStale.elevationMeters == before.elevationMeters,
              "cached sample remains unchanged until invalidated");
        mutableField->invalidateRegion(9.0f, 19.0f, 11.0f, 21.0f);
        EnvironmentFieldSample refreshed;
        check(mutableField->sample(10.0f, 20.0f, refreshed) &&
                  std::fabs(refreshed.elevationMeters - 22.0f) < 1.0e-5f,
              "region invalidation refreshes sample from changed terrain");

        check(cachedField->memoryBytes() > directField->memoryBytes(),
              "cache memory overhead is measurable via memoryBytes");
    }

    // ── Evaluation order independence and thread-safe cached sampling ────
    {
        auto source = std::make_shared<MockHeightFunction>(
            [](float x, float z) {
                return 30.0f + 0.002f * x * x - 0.001f * z * z +
                       0.01f * x * z;
            });
        EnvironmentFieldConfig config = testConfig();
        config.cacheCapacity = 0u;
        auto field = makeField(source, config);
        constexpr int count = 96;
        std::vector<glm::vec2> points;
        points.reserve(count);
        for (int i = 0; i < count; ++i) {
            points.emplace_back(
                static_cast<float>((i * 53) % 401) * 2.0f - 400.0f,
                static_cast<float>((i * 97) % 389) * 2.0f - 380.0f);
        }
        std::vector<EnvironmentFieldSample> forward(count);
        std::vector<EnvironmentFieldSample> reverse(count);
        bool forwardOk = true;
        for (int i = 0; i < count; ++i) {
            if (!field->sample(points[i].x, points[i].y, forward[i]))
                forwardOk = false;
        }
        bool reverseOk = true;
        for (int i = count - 1; i >= 0; --i) {
            if (!field->sample(points[i].x, points[i].y, reverse[i]))
                reverseOk = false;
        }
        bool orderSame = true;
        for (int i = 0; i < count; ++i)
            if (!sameSample(forward[i], reverse[i])) orderSame = false;
        check(forwardOk && reverseOk && orderSame,
              "sample results are independent of evaluation order");

        EnvironmentFieldConfig cachedConfig = config;
        cachedConfig.cacheCapacity = 256u;
        auto cachedField = makeField(source, cachedConfig);
        std::vector<EnvironmentFieldSample> threaded(count);
        std::vector<std::thread> workers;
        for (int thread = 0; thread < 4; ++thread) {
            workers.emplace_back([&, thread]() {
                for (int i = thread; i < count; i += 4) {
                    cachedField->sample(points[i].x, points[i].y,
                                        threaded[i]);
                }
            });
        }
        for (std::thread& worker : workers) worker.join();
        bool threadSame = true;
        for (int i = 0; i < count; ++i)
            if (!sameSample(forward[i], threaded[i])) threadSame = false;
        check(threadSame,
              "concurrent cached sampling returns deterministic direct results");
        check(cachedField->cacheHits() + cachedField->cacheMisses() >=
                  static_cast<std::uint64_t>(count),
              "concurrent cache access accounts for every lookup");
    }

    // ── Open World integration: settings codec, tabs, both generators ────
    {
        OpenWorldTerrainSettings settings;
        check(!settings.environment.enabled &&
                  settings.environment.seed == 0x5F1B0A21u,
              "Open World settings default environment field disabled");
        settings.environment.enabled = true;
        settings.environment.seed = 777u;
        settings.environment.sampleStepMeters = 12.0f;
        settings.environment.maxSoilDepthMeters = 3.0f;
        settings.environment.beddingDipDegrees = 12.0f;
        settings.environment.cacheCapacity = 64u;
        settings.sanitize();

        OpenWorldTerrainSettings copy = settings;
        copy.environment.seed = 999u;
        copy.environment.enabled = false;
        check(settings.environment.seed == 777u &&
                  settings.environment.enabled &&
                  copy.environment.seed == 999u &&
                  !copy.environment.enabled,
              "Open World environment settings are value-independent copies");
        copy.algorithm = OpenWorldTerrainAlgorithm::FibonacciCurves;
        copy.fibonacci.seed = 555u;
        check(settings.algorithm == OpenWorldTerrainAlgorithm::ClassicFbm &&
                  settings.fibonacci.seed != 555u &&
                  settings.environment.seed == 777u &&
                  copy.environment.seed == 999u,
              "terrain algorithm and environment blocks remain independent");

        const geojson::Value configJson = settings.writeConfiguration();
        check(configJson.isObject() &&
                  configJson.find("environmentField") != nullptr,
              "terrainConfiguration writes embedded environmentField block");
        OpenWorldTerrainSettings read;
        read.readConfiguration(configJson);
        check(read.algorithm == settings.algorithm &&
                  read.fibonacci.maxHeight == settings.fibonacci.maxHeight &&
                  read.environment.enabled == settings.environment.enabled &&
                  read.environment.seed == settings.environment.seed &&
                  read.environment.sampleStepMeters ==
                      settings.environment.sampleStepMeters &&
                  read.environment.maxSoilDepthMeters ==
                      settings.environment.maxSoilDepthMeters &&
                  read.environment.beddingDipDegrees ==
                      settings.environment.beddingDipDegrees &&
                  read.environment.cacheCapacity ==
                      settings.environment.cacheCapacity,
              "Open World terrain/environment codec round-trips both blocks");

        scene::LoadOptions loadA;
        loadA.openWorldTerrain = settings;
        scene::LoadOptions loadB = loadA;
        loadB.openWorldTerrain.environment.seed = 12345u;
        check(loadA.openWorldTerrain.environment.seed == 777u &&
                  loadB.openWorldTerrain.environment.seed == 12345u &&
                  loadA.openWorldTerrain.environment.enabled,
              "LoadOptions copies environment settings without leakage");

        const BoundingBox mapBox(
            glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                      OpenWorldTerrainConfig::kMinY,
                      -OpenWorldTerrainConfig::kHalfExtent),
            glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                      OpenWorldTerrainConfig::kMaxY,
                      OpenWorldTerrainConfig::kHalfExtent));

        EnvironmentFieldConfig disabledConfig = settings.environment;
        disabledConfig.enabled = false;
        auto classicSurface = std::make_shared<OpenWorldSurface>(
            settings.classicFbm, mapBox, OpenWorldTerrainConfig::kTileSize);
        std::shared_ptr<const HeightFunction> classicHeight = classicSurface;
        check(!OpenWorldTerrain::createEnvironmentField(
                  disabledConfig, classicHeight, mapBox, 0.0f),
              "disabled environment config builds no scene field");
        auto classicField = OpenWorldTerrain::createEnvironmentField(
            settings.environment, classicHeight, mapBox,
            settings.classicFbm.waterLevel);
        check(classicField && classicField->valid() &&
                  classicField->bounds().getMin() == mapBox.getMin() &&
                  classicField->bounds().getMax() == mapBox.getMax(),
              "Open World Classic fBM builds a valid bounded environment field");
        check(classicField &&
                  classicField->waterLevelMeters() ==
                      settings.classicFbm.waterLevel,
              "environment field follows Classic fBM terrain water level");

        OpenWorldTerrainSettings fibSettings = settings;
        fibSettings.algorithm = OpenWorldTerrainAlgorithm::FibonacciCurves;
        fibSettings.environment.seed = 123456u;
        auto fibSurface = std::make_shared<FibonacciTerrainSurface>(
            fibSettings.fibonacci, mapBox,
            fibSettings.fibonacci.columnSamplingResolution);
        std::shared_ptr<const HeightFunction> fibHeight = fibSurface;
        auto fibField = OpenWorldTerrain::createEnvironmentField(
            fibSettings.environment, fibHeight, mapBox,
            fibSettings.fibonacci.waterLevel);
        check(fibField && fibField->valid() &&
                  fibField->waterLevelMeters() ==
                      fibSettings.fibonacci.waterLevel,
              "Open World Fibonacci Curves builds a valid environment field");

        const glm::vec2 points[] = {
            {0.0f, 0.0f}, {512.0f, -384.0f}, {-1024.0f, 768.0f},
            {2048.0f, 1536.0f}, {-3072.0f, -2304.0f}, {3200.0f, -2800.0f},
            {96.0f, -1648.0f}, {-1500.0f, 2300.0f},
        };
        bool classicHeightMatches = true;
        bool classicDerivativeMatches = true;
        bool classicFiniteRanges = true;
        bool fibHeightMatches = true;
        bool fibFiniteRanges = true;
        bool fibClassificationValid = true;
        for (const glm::vec2& p : points) {
            EnvironmentFieldSample cs;
            EnvironmentFieldSample fs;
            if (!classicField || !classicField->sample(p.x, p.y, cs) ||
                !fibField || !fibField->sample(p.x, p.y, fs)) {
                classicHeightMatches = false;
                fibHeightMatches = false;
                continue;
            }
            const float expectedClassic = classicSurface->getHeightAt(p.x, p.y);
            const float expectedFib = fibSurface->getHeightAt(p.x, p.y);
            if (cs.elevationMeters != expectedClassic)
                classicHeightMatches = false;
            if (fs.elevationMeters != expectedFib)
                fibHeightMatches = false;

            const float step = settings.environment.sampleStepMeters;
            const float hxp = classicSurface->getHeightAt(p.x + step, p.y);
            const float hxm = classicSurface->getHeightAt(p.x - step, p.y);
            const float hzp = classicSurface->getHeightAt(p.x, p.y + step);
            const float hzm = classicSurface->getHeightAt(p.x, p.y - step);
            const float expectedSlope = std::sqrt(
                std::pow((hxp - hxm) / (2.0f * step), 2.0f) +
                std::pow((hzp - hzm) / (2.0f * step), 2.0f));
            if (std::fabs(cs.slope - expectedSlope) > 1.0e-4f ||
                std::fabs(glm::length(cs.normal) - 1.0f) > 1.0e-5f)
                classicDerivativeMatches = false;

            const auto validRange = [&](const EnvironmentFieldSample& s) {
                return std::isfinite(s.elevationMeters) &&
                       std::isfinite(s.slope) &&
                       std::isfinite(s.curvaturePerMeter) &&
                       std::isfinite(s.aspectRadians) &&
                       s.aspectRadians >= 0.0f &&
                       s.aspectRadians <= 2.0f * 3.1415927f &&
                       s.ridgeScore >= 0.0f && s.ridgeScore <= 1.0f &&
                       s.valleyScore >= 0.0f && s.valleyScore <= 1.0f &&
                       s.rockExposure >= 0.0f && s.rockExposure <= 1.0f &&
                       s.rockHardness >= 0.25f && s.rockHardness <= 0.95f &&
                       s.soilDepthMeters >= 0.0f &&
                       s.soilDepthMeters <=
                           settings.environment.maxSoilDepthMeters &&
                       s.moisture >= 0.0f && s.moisture <= 1.0f &&
                       s.lithologyId <= 7u;
            };
            if (!validRange(cs)) classicFiniteRanges = false;
            if (!validRange(fs)) fibFiniteRanges = false;
            if (fs.geologicalClass == GeologicalClass::Unknown ||
                cs.geologicalClass == GeologicalClass::Unknown ||
                static_cast<std::uint8_t>(fs.soilClass) >=
                    static_cast<std::uint8_t>(SoilClass::Count) ||
                static_cast<std::uint8_t>(cs.soilClass) >=
                    static_cast<std::uint8_t>(SoilClass::Count))
                fibClassificationValid = false;
        }
        check(classicHeightMatches,
              "Classic fBM field elevation exactly matches selected terrain height");
        check(fibHeightMatches,
              "Fibonacci field elevation exactly matches selected terrain height");
        check(classicDerivativeMatches,
              "field slope/normal agrees with central differences of Classic terrain");
        check(classicFiniteRanges && fibFiniteRanges,
              "both generators produce finite in-range environmental samples");
        check(fibClassificationValid,
              "both generators produce valid geological and soil classifications");

        // Interleaved sampling of two scene-local fields does not cross-contaminate.
        EnvironmentFieldSample a1;
        EnvironmentFieldSample b1;
        EnvironmentFieldSample a2;
        classicField->sample(700.0f, -800.0f, a1);
        fibField->sample(700.0f, -800.0f, b1);
        classicField->sample(700.0f, -800.0f, a2);
        check(sameSample(a1, a2),
              "scene-local fields remain deterministic when sampled interleaved");
        check(a1.elevationMeters != b1.elevationMeters ||
                  a1.lithologyId != b1.lithologyId ||
                  a1.curvaturePerMeter != b1.curvaturePerMeter,
              "Classic and Fibonacci local fields reflect their own selected surface/config");

        // Sampling cannot mutate the shared terrain source or field bounds/config.
        const float hBefore = fibSurface->getHeightAt(700.0f, -800.0f);
        EnvironmentFieldSample repeated;
        fibField->sample(700.0f, -800.0f, repeated);
        check(fibSurface->getHeightAt(700.0f, -800.0f) == hBefore &&
                  sameSample(b1, repeated) &&
                  fibField->bounds().getMin() == mapBox.getMin() &&
                  fibField->bounds().getMax() == mapBox.getMax(),
              "sampling does not mutate terrain, field bounds or repeat results");
    }

    std::printf("environment_field_test: %d checks, %d failure(s)\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
