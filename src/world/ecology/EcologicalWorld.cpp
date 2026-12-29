#include "src/world/ecology/EcologicalWorld.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <type_traits>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/GeologicalFormationClass.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"
#include "src/world/vegetation/VegetationLayer.hpp"

namespace {

using Clock = std::chrono::steady_clock;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kCellCarbonFraction = 0.47f;
constexpr std::size_t kMaxCheckpoints = 12u;
constexpr std::size_t kMaxDisturbanceRecords = 64u;
constexpr int kMaxTreeFamilies = 3;

float clamp01(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}
float finiteOr(float v, float fallback) {
    return std::isfinite(v) ? v : fallback;
}
float smoothstep(float e0, float e1, float x) {
    if (!(e1 > e0 + 1.0e-8f)) return x >= e1 ? 1.0f : 0.0f;
    const float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
float rangeResponse(float x, float minV, float prefMin, float prefMax,
                    float maxV) {
    if (!std::isfinite(x)) return 0.0f;
    const float inLow = minV < prefMin
        ? smoothstep(minV, prefMin, x) : 1.0f;
    const float inHigh = prefMax < maxV
        ? 1.0f - smoothstep(prefMax, maxV, x) : 1.0f;
    if (x < minV || x > maxV) return 0.0f;
    return clamp01(std::min(inLow, inHigh));
}

std::uint64_t splitmix64(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30u)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27u)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31u);
}
std::uint64_t hashCombine(std::uint64_t h, std::uint64_t v) {
    return splitmix64(h ^ (v + 0x9E3779B97F4A7C15ull +
                           (h << 6u) + (h >> 2u)));
}
float hash01(std::uint64_t h) {
    return static_cast<float>(h >> 11u) *
           (1.0f / 9007199254740992.0f);
}
std::uint64_t seedFor(std::uint32_t worldSeed, int col, int row,
                      int species, int subsystem, int attempt = 0) {
    std::uint64_t h = splitmix64(static_cast<std::uint64_t>(worldSeed) ^
                                 0xEC014F14A5A5A5A5ull);
    h = hashCombine(h, static_cast<std::uint64_t>(
                          static_cast<std::int64_t>(col)));
    h = hashCombine(h, static_cast<std::uint64_t>(
                          static_cast<std::int64_t>(row)));
    h = hashCombine(h, static_cast<std::uint64_t>(species + 1));
    h = hashCombine(h, static_cast<std::uint64_t>(subsystem + 1));
    h = hashCombine(h, static_cast<std::uint64_t>(attempt + 1));
    return h;
}

std::string makeEcologicalWorldId(std::uint32_t seed,
                                   const BoundingBox& bounds,
                                   float step, int cols, int rows) {
    std::uint64_t h = splitmix64(static_cast<std::uint64_t>(seed) ^
                                 0xEC014F14A5A5A5A5ull);
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    const float values[8] = {mn.x, mn.y, mn.z, mx.x, mx.y, mx.z, step,
                             static_cast<float>(cols) * 100000.0f +
                                 static_cast<float>(rows)};
    for (float v : values) {
        const std::int64_t quantized =
            static_cast<std::int64_t>(std::llround(
                static_cast<double>(v) * 1000.0));
        h = hashCombine(h, static_cast<std::uint64_t>(quantized));
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%016llx",
                  static_cast<unsigned long long>(h));
    return std::string(buffer);
}

float soilFertilityClass(std::uint8_t soilClass) {
    switch (static_cast<SoilClass>(soilClass)) {
        case SoilClass::Loam: return 0.88f;
        case SoilClass::Alluvial: return 0.82f;
        case SoilClass::Sandy: return 0.42f;
        case SoilClass::Gravelly: return 0.30f;
        case SoilClass::Bedrock: return 0.06f;
        default: return 0.50f;
    }
}
float geologicalWeightFor(const EcosystemSpeciesProfile& p, std::uint8_t cls) {
    const int index = std::clamp(
        static_cast<int>(cls), 0,
        static_cast<int>(GeologicalClass::Count) - 1);
    return p.geologicalClassWeights[static_cast<std::size_t>(index)];
}
float soilWeightFor(const EcosystemSpeciesProfile& p, std::uint8_t cls) {
    const int index = std::clamp(
        static_cast<int>(cls), 0, static_cast<int>(SoilClass::Count) - 1);
    return p.soilClassWeights[static_cast<std::size_t>(index)];
}
float formationWeightFor(const EcosystemSpeciesProfile& p, std::uint8_t cls) {
    const int index = std::clamp(
        static_cast<int>(cls), 0,
        static_cast<int>(GeologicalFormationClass::Count) - 1);
    return p.formationClassWeights[static_cast<std::size_t>(index)];
}

float presetWeightFor(const EcosystemSpeciesProfile& profile,
                      EcosystemPreset preset) {
    int biomeIndex = static_cast<int>(EcosystemBiome::TemperateMixedForest);
    switch (preset) {
        case EcosystemPreset::MediterraneanWoodland:
            biomeIndex = static_cast<int>(EcosystemBiome::MediterraneanWoodland);
            break;
        case EcosystemPreset::ConiferousForest:
            biomeIndex = static_cast<int>(EcosystemBiome::ConiferousForest);
            break;
        case EcosystemPreset::Alpine:
            biomeIndex = static_cast<int>(EcosystemBiome::Alpine);
            break;
        case EcosystemPreset::Grassland:
            biomeIndex = static_cast<int>(EcosystemBiome::Grassland);
            break;
        case EcosystemPreset::Shrubland:
            biomeIndex = static_cast<int>(EcosystemBiome::Shrubland);
            break;
        case EcosystemPreset::RiparianWoodland:
            biomeIndex = static_cast<int>(EcosystemBiome::RiparianWoodland);
            break;
        case EcosystemPreset::Wetland:
            biomeIndex = static_cast<int>(EcosystemBiome::Wetland);
            break;
        case EcosystemPreset::SemiArid:
            biomeIndex = static_cast<int>(EcosystemBiome::SemiArid);
            break;
        default:
            biomeIndex = static_cast<int>(EcosystemBiome::TemperateMixedForest);
            break;
    }
    const std::size_t index = static_cast<std::size_t>(
        std::clamp(biomeIndex, 0, static_cast<int>(kEcosystemBiomeCount) - 1));
    return 0.35f + 0.65f * clamp01(profile.biomeAffinities[index]);
}

bool isTreeSpecies(const EcosystemSpeciesProfile& p) {
    return p.vegetationLayer == VegetationLayer::Tree ||
           p.vegetationLayer == VegetationLayer::SmallTree;
}
bool isShrubSpecies(const EcosystemSpeciesProfile& p) {
    return p.vegetationLayer == VegetationLayer::Shrub ||
           p.structuralLayer == EcosystemStructuralLayer::Shrub;
}
bool isGroundSpecies(const EcosystemSpeciesProfile& p) {
    return p.vegetationLayer == VegetationLayer::Grass ||
           p.vegetationLayer == VegetationLayer::GroundCover;
}
bool isIndividualLayer(const EcosystemSpeciesProfile& p) {
    return isTreeSpecies(p) || isShrubSpecies(p);
}
bool isWoodySpecies(const EcosystemSpeciesProfile& p) {
    return isTreeSpecies(p) || isShrubSpecies(p);
}
float allometricBiomassKg(const EcosystemSpeciesProfile& p, float height) {
    const float h = std::max(0.01f, height);
    const float exponent = isTreeSpecies(p) ? 2.10f : 1.75f;
    const float base = isTreeSpecies(p) ? 4.5f : 1.8f;
    return std::max(0.01f, base * std::pow(h, exponent) *
                              (0.55f + 0.45f * p.crownDensity));
}
float allometricCanopyRadius(const EcosystemSpeciesProfile& p, float height,
                             float health) {
    const float ratio = std::clamp(
        height / std::max(p.matureHeightMeters, 0.05f), 0.0f, 1.2f);
    return std::max(0.01f, p.crownRadiusMeters *
                               std::pow(ratio, 0.65f) *
                               (0.70f + 0.30f * clamp01(health)));
}
float allometricHeightFromAge(const EcosystemSpeciesProfile& p, float age) {
    const float x = std::clamp(
        age / std::max(p.maturityAgeYears, 0.5f), 0.0f, 8.0f);
    const float fraction = 1.0f - std::exp(-0.40f * x);
    return p.matureHeightMeters *
           clamp01(0.10f + 0.90f * fraction);
}
int generationForAge(const EcosystemSpeciesProfile& p, float age) {
    const float frac = clamp01(age / std::max(p.maxAgeYears, 1.0f));
    if (frac < 0.28f) return 0;
    if (frac < 0.62f) return 1;
    return 2;
}

void setNumber(geojson::Value& obj, const char* key, double value) {
    geojson::Value n;
    n.type = geojson::Value::Type::Number;
    n.number = value;
    documentJsonSetMember(obj, key, std::move(n));
}
void setBool(geojson::Value& obj, const char* key, bool value) {
    geojson::Value n;
    n.type = geojson::Value::Type::Bool;
    n.boolean = value;
    documentJsonSetMember(obj, key, std::move(n));
}
geojson::Value numberValue(double v) {
    geojson::Value n;
    n.type = geojson::Value::Type::Number;
    n.number = v;
    return n;
}
void setNumberArray(geojson::Value& obj, const char* key,
                    const std::vector<float>& values) {
    geojson::Value arr;
    arr.type = geojson::Value::Type::Array;
    arr.array.reserve(values.size());
    for (float v : values) arr.array.push_back(numberValue(v));
    documentJsonSetMember(obj, key, std::move(arr));
}
bool readNumberArray(const geojson::Value& obj, const char* key,
                     std::vector<float>& out) {
    const geojson::Value* node = obj.find(key);
    if (!node || !node->isArray()) return false;
    out.clear();
    out.reserve(node->array.size());
    for (const geojson::Value& v : node->array) {
        if (v.type != geojson::Value::Type::Number ||
            !std::isfinite(v.number))
            return false;
        out.push_back(static_cast<float>(v.number));
    }
    return true;
}

} // namespace

struct EcologicalWorld::Impl {
    struct StateData {
        std::vector<EcologicalOrganism> organisms;
        std::vector<EcologicalCohort> cohorts;
        std::vector<float> seedBank; // species-major [species * cellCount + cell]
        std::vector<float> pollinationService; // species-major [0..1]
        std::vector<float> litterKg;
        std::vector<float> deadwoodKg;
        std::vector<float> soilNutrient;
        std::vector<float> soilOrganicCarbonKg;
        std::vector<float> disturbanceHistory;
        std::vector<float> disturbanceAge;
        std::vector<std::uint8_t> representation;
        std::vector<EcologicalDisturbanceRecord> disturbanceRecords;
        std::uint32_t nextOrganismId = 1u;
        std::uint32_t nextCohortId = 1u;
        std::uint32_t nextDisturbanceId = 1u;
        std::uint64_t revision = 0u;
        double timeYears = 0.0;
        int stepsCompleted = 0;
        int totalSteps = 0;
        bool autoDisturbanceApplied = false;
        float climateTemperatureOffsetC = 0.0f;
        float climatePrecipitationScale = 1.0f;
        float climateMoistureScale = 1.0f;
        float climateDroughtStress = 0.0f;
    };

    EcologicalEvolutionConfig config_;
    BoundingBox bounds_;
    std::string worldId_;
    float waterLevel_ = 0.0f;
    float step_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;
    bool valid_ = false;
    std::shared_ptr<const EnvironmentalField> environment_;
    const SurfaceFormationField* surfaceFormation_ = nullptr;
    const EcosystemField* ecosystem_ = nullptr;
    std::vector<EcosystemSpeciesProfile> profiles_;
    std::vector<EcologicalEnvironmentSample> env_;

    StateData state_;
    StateData initialState_;
    std::vector<EcologicalCheckpoint> checkpoints_;
    bool initialized_ = false;
    bool paused_ = false;
    bool cancelled_ = false;
    std::string lastError_;
    double stepYears_ = 5.0;
    int totalSteps_ = 1;
    double lastSimulationMs_ = 0.0;

    // Derived cache arrays (reconstructed from persistent state).
    std::vector<float> niche_; // species * cells
    std::vector<float> cellBiomass_;
    std::vector<float> cellCarbon_;
    std::vector<float> cellCanopy_;
    std::vector<float> cellCanopyHeight_;
    std::vector<float> cellRoot_;
    std::vector<float> cellHealth_;
    std::vector<float> cellStress_;
    std::vector<float> cellDeadwood_;
    std::vector<float> cellLitter_;
    std::vector<float> cellSeedBank_;
    std::vector<float> cellRegeneration_;
    std::vector<float> cellMortality_;
    std::vector<float> cellMeanAge_;
    std::vector<float> cellGrass_;
    std::vector<float> cellShrub_;
    std::vector<float> cellGround_;
    std::vector<float> cellUnderstoryLight_;
    std::vector<float> cellSuccession_;
    std::vector<float> cellBiodiversity_;
    std::vector<float> cellSpeciesRichness_;
    std::vector<std::uint8_t> cellDominantSpecies_;
    std::vector<glm::vec3> cellGroundTint_;
    std::vector<float> cellSpeciesBiomass_; // species * cells
    std::vector<float> cellSpeciesCount_;   // species * cells
    std::vector<std::uint32_t> cellOrganismCount_;
    std::vector<std::uint32_t> cellCohortCount_;
    std::vector<std::uint32_t> cellCohortPopulation_;
    std::vector<std::uint32_t> cellDeadCount_;
    std::vector<float> treeDensity_;        // family * cells
    std::vector<float> treeHeight_;         // family * cells
    std::vector<float> treeHealth_;         // family * cells
    std::vector<float> localCrowd_;
    std::vector<float> localRoot_;
    std::vector<float> cellSoilUptake_;
    float peakBiomass_ = 0.0f;
    float peakDeadwood_ = 0.0f;
    float peakSeedBank_ = 0.0f;

    mutable std::map<std::string, std::pair<std::uint64_t, EcologicalMetrics>>
        metricsCache_;
    mutable std::size_t metricsCacheHits_ = 0u;

    std::size_t cellCount() const {
        return static_cast<std::size_t>(cols_) *
               static_cast<std::size_t>(rows_);
    }
    std::size_t indexOf(int col, int row) const {
        return static_cast<std::size_t>(row) *
                   static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col);
    }
    std::size_t speciesSlot(std::size_t species, std::size_t cell) const {
        return species * cellCount() + cell;
    }
    float cellX(int col) const {
        return bounds_.getMin().x + static_cast<float>(col) * step_;
    }
    float cellZ(int row) const {
        return bounds_.getMin().z + static_cast<float>(row) * step_;
    }
    std::size_t speciesCount() const { return profiles_.size(); }
    std::size_t enabledSpeciesCount() const {
        std::size_t count = 0;
        for (std::size_t s = 0; s < profiles_.size() && s < 32u; ++s)
            if ((config_.enabledSpeciesMask >> s) & 1u) ++count;
        return count;
    }
    bool speciesEnabled(std::size_t s) const {
        return s < profiles_.size() && s < 32u &&
               ((config_.enabledSpeciesMask >> s) & 1u) != 0u;
    }
    bool cellCoords(float x, float z, int& col, int& row) const {
        if (!valid_ || cols_ < 1 || rows_ < 1 || !std::isfinite(x) ||
            !std::isfinite(z))
            return false;
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float cx = std::clamp(x, mn.x, mx.x - 1.0e-3f);
        const float cz = std::clamp(z, mn.z, mx.z - 1.0e-3f);
        col = std::clamp(
            static_cast<int>(std::floor((cx - mn.x) / step_)), 0, cols_ - 1);
        row = std::clamp(
            static_cast<int>(std::floor((cz - mn.z) / step_)), 0, rows_ - 1);
        return true;
    }
    void cellForPosition(float x, float z, int& col, int& row) const {
        if (!cellCoords(x, z, col, row)) {
            col = 0;
            row = 0;
        }
    }
    float cellArea() const { return step_ * step_; }

    float effectiveFertility(std::size_t cell) const {
        if (cell >= env_.size()) return 0.5f;
        const float base = env_[cell].baseSoilFertility;
        const float nutrient = cell < state_.soilNutrient.size()
            ? state_.soilNutrient[cell] : base;
        return clamp01(0.45f * base + 0.55f * nutrient);
    }
    float effectiveMoisture(std::size_t cell, float seasonPosition) const {
        if (cell >= env_.size()) return 0.5f;
        const EcologicalEnvironmentSample& e = env_[cell];
        const float baseMoisture = e.moisture *
            state_.climateMoistureScale;
        const float litterBoost = cell < cellLitter_.size()
            ? clamp01(cellLitter_[cell] / 40.0f) * 0.08f : 0.0f;
        const float seasonal = 1.0f +
            config_.seasonalAmplitude * 0.18f *
                (2.0f * seasonPosition - 1.0f) * config_.climateResponse;
        return clamp01(baseMoisture * seasonal + litterBoost -
                       state_.climateDroughtStress * 0.16f);
    }
    float effectiveTemperature(std::size_t cell, double timeYears,
                               float seasonPosition) const {
        if (cell >= env_.size()) return 12.0f;
        const float drift = config_.climateTemperatureDriftCPerCentury *
            static_cast<float>(timeYears / 100.0);
        const float seasonal = (seasonPosition - 0.5f) * 12.0f *
                               config_.seasonalAmplitude *
                               config_.climateResponse;
        return env_[cell].temperatureC +
               state_.climateTemperatureOffsetC + drift + seasonal;
    }
    float seasonAt(double timeYears) const {
        const float phase =
            static_cast<float>(std::fmod(std::max(0.0, timeYears), 1.0));
        return 0.5f + 0.5f * std::sin(2.0f * kPi * (phase + 0.25f));
    }

    float evaluateNiche(std::size_t s, std::size_t cell, float temperature,
                        float moisture, float fertility,
                        float understoryLight) const {
        if (s >= profiles_.size() || cell >= env_.size()) return 0.0f;
        const EcosystemSpeciesProfile& p = profiles_[s];
        const EcologicalEnvironmentSample& e = env_[cell];
        const float tempF = rangeResponse(
            temperature, p.minTemperatureC, p.preferredMinTemperatureC,
            p.preferredMaxTemperatureC, p.maxTemperatureC);
        const float precip = e.precipitationMmPerYear *
                             state_.climatePrecipitationScale;
        const float precipF = rangeResponse(
            precip, p.minPrecipitationMm, p.preferredMinPrecipitationMm,
            p.preferredMaxPrecipitationMm, p.maxPrecipitationMm);
        const float moistureF = rangeResponse(
            moisture, p.minMoisture, p.preferredMinMoisture,
            p.preferredMaxMoisture, p.maxMoisture);
        const float elevationF = rangeResponse(
            e.heightAboveWaterMeters, p.minElevationMeters,
            p.preferredMinElevationMeters, p.preferredMaxElevationMeters,
            p.maxElevationMeters);
        const float slopeF = rangeResponse(
            e.slope, p.minSlope, p.preferredMinSlope, p.preferredMaxSlope,
            p.maxSlope);
        const float rawSolarF = rangeResponse(
            e.solarExposure, p.minSolarExposure,
            p.preferredMinSolarExposure, p.preferredMaxSolarExposure,
            p.maxSolarExposure);
        const float solarF = rawSolarF * (1.0f - 0.85f * p.shadeTolerance) +
                             p.shadeTolerance * 0.85f;
        const float windF = rangeResponse(
            e.windExposure, p.minWindExposure, p.preferredMinWindExposure,
            p.preferredMaxWindExposure, p.maxWindExposure);
        const float waterF = rangeResponse(
            e.waterProximity, p.minWaterProximity,
            p.preferredMinWaterProximity, p.preferredMaxWaterProximity,
            p.maxWaterProximity);
        const float fertilityF = rangeResponse(
            fertility, p.minSoilFertility, p.preferredMinSoilFertility,
            p.preferredMaxSoilFertility, p.maxSoilFertility);
        const float rockF = rangeResponse(
            e.rockExposure, p.minRockExposure, p.preferredMinRockExposure,
            p.preferredMaxRockExposure, p.maxRockExposure);
        const float hardnessF = rangeResponse(
            e.rockHardness, p.minRockHardness, p.preferredMinRockHardness,
            p.preferredMaxRockHardness, p.maxRockHardness);
        const float lightF = rangeResponse(
            understoryLight, p.minUnderstoryLight,
            p.preferredMinUnderstoryLight, p.preferredMaxUnderstoryLight,
            p.maxUnderstoryLight);
        const float floodF = 1.0f - clamp01(
            (e.floodSusceptibility + e.wetland * 0.5f -
             p.floodingTolerance) /
            std::max(0.15f, 1.0f - p.floodingTolerance)) * 0.85f;
        const float droughtF = 1.0f - clamp01(
            state_.climateDroughtStress *
            (1.0f - p.droughtTolerance)) * 0.65f;
        const float snowF = 1.0f - clamp01(
            e.snowCoverage * (1.0f - p.snowTolerance)) * 0.55f;
        const float geo = clamp01(geologicalWeightFor(p, e.geologicalClass));
        const float soil = clamp01(soilWeightFor(p, e.soilClass));
        const float formation = clamp01(formationWeightFor(p, e.formationClass));
        const float preset = presetWeightFor(p, config_.preset);
        const float factors[14] = {
            tempF, precipF, moistureF, elevationF, slopeF, solarF, windF,
            waterF, fertilityF, rockF, hardnessF, lightF, floodF * droughtF *
                snowF, geo * soil * formation * preset};
        double product = 1.0;
        for (float f : factors) product *= std::max(0.0f, f);
        if (product <= 0.0) return 0.0f;
        return clamp01(static_cast<float>(
            std::pow(product, 1.0 / 14.0)));
    }

    bool cellInRegion(int col, int row, int minCol, int minRow, int maxCol,
                      int maxRow) const {
        return col >= minCol && col <= maxCol && row >= minRow &&
               row <= maxRow;
    }

    // Rebuilds derived aggregate arrays for a bounded grid region. Persistent
    // state is untouched; a local edit clears/recomputes only the affected
    // cells (and their 3x3 neighbourhood pressure) instead of rescanning the
    // whole environment field. The full rebuild uses the same routine over the
    // entire grid, so regional and full results are identical.
    void rebuildDerivedRegion(int minCol, int minRow, int maxCol, int maxRow) {
        const std::size_t n = cellCount();
        const std::size_t sCount = speciesCount();
        const std::size_t sn = sCount * n;
        minCol = std::clamp(minCol, 0, std::max(0, cols_ - 1));
        maxCol = std::clamp(maxCol, 0, std::max(0, cols_ - 1));
        minRow = std::clamp(minRow, 0, std::max(0, rows_ - 1));
        maxRow = std::clamp(maxRow, 0, std::max(0, rows_ - 1));
        if (minCol > maxCol || minRow > maxRow) return;
        const bool arraysValid =
            cellBiomass_.size() == n && cellSpeciesBiomass_.size() == sn &&
            cellOrganismCount_.size() == n && treeDensity_.size() ==
                static_cast<std::size_t>(kMaxTreeFamilies) * n &&
            cellUnderstoryLight_.size() == n && niche_.size() == sn;
        // If derived arrays were not initialized, a reset clears every cell,
        // so the recomputation must also cover the whole grid (not just the
        // requested local edit region) to avoid zeroing unrelated cells.
        if (!arraysValid) {
            minCol = 0;
            minRow = 0;
            maxCol = cols_ - 1;
            maxRow = rows_ - 1;
        }
        const bool fullRegion =
            minCol == 0 && minRow == 0 && maxCol == cols_ - 1 &&
            maxRow == rows_ - 1;
        const bool fullReset = fullRegion || !arraysValid;
        auto assign = [n](std::vector<float>& v, float value) {
            v.assign(n, value);
        };
        if (fullReset) {
            assign(niche_, 0.0f);
            assign(cellBiomass_, 0.0f);
            assign(cellCarbon_, 0.0f);
            assign(cellCanopy_, 0.0f);
            assign(cellCanopyHeight_, 0.0f);
            assign(cellRoot_, 0.0f);
            assign(cellHealth_, 0.0f);
            assign(cellStress_, 0.0f);
            assign(cellDeadwood_, 0.0f);
            assign(cellLitter_, 0.0f);
            assign(cellSeedBank_, 0.0f);
            assign(cellRegeneration_, 0.0f);
            assign(cellMortality_, 0.0f);
            assign(cellMeanAge_, 0.0f);
            assign(cellGrass_, 0.0f);
            assign(cellShrub_, 0.0f);
            assign(cellGround_, 0.0f);
            assign(cellUnderstoryLight_, 1.0f);
            assign(cellSuccession_, 0.0f);
            assign(cellBiodiversity_, 0.0f);
            assign(cellSpeciesRichness_, 0.0f);
            cellDominantSpecies_.assign(n, 0u);
            cellGroundTint_.assign(n, glm::vec3(0.25f, 0.45f, 0.16f));
            cellSpeciesBiomass_.assign(sn, 0.0f);
            cellSpeciesCount_.assign(sn, 0.0f);
            cellOrganismCount_.assign(n, 0u);
            cellCohortCount_.assign(n, 0u);
            cellCohortPopulation_.assign(n, 0u);
            cellDeadCount_.assign(n, 0u);
            treeDensity_.assign(
                static_cast<std::size_t>(kMaxTreeFamilies) * n, 0.0f);
            treeHeight_.assign(
                static_cast<std::size_t>(kMaxTreeFamilies) * n, 0.0f);
            treeHealth_.assign(
                static_cast<std::size_t>(kMaxTreeFamilies) * n, 0.0f);
            localCrowd_.assign(n, 0.0f);
            localRoot_.assign(n, 0.0f);
            cellSoilUptake_.assign(n, 0.0f);
        } else {
            for (int row = minRow; row <= maxRow; ++row) {
                for (int col = minCol; col <= maxCol; ++col) {
                    const std::size_t cell = indexOf(col, row);
                    cellBiomass_[cell] = 0.0f;
                    cellCarbon_[cell] = 0.0f;
                    cellCanopy_[cell] = 0.0f;
                    cellCanopyHeight_[cell] = 0.0f;
                    cellRoot_[cell] = 0.0f;
                    cellHealth_[cell] = 0.0f;
                    cellStress_[cell] = 0.0f;
                    cellDeadwood_[cell] = 0.0f;
                    cellLitter_[cell] = 0.0f;
                    cellSeedBank_[cell] = 0.0f;
                    cellRegeneration_[cell] = 0.0f;
                    cellMortality_[cell] = 0.0f;
                    cellMeanAge_[cell] = 0.0f;
                    cellGrass_[cell] = 0.0f;
                    cellShrub_[cell] = 0.0f;
                    cellGround_[cell] = 0.0f;
                    cellUnderstoryLight_[cell] = 1.0f;
                    cellSuccession_[cell] = 0.0f;
                    cellBiodiversity_[cell] = 0.0f;
                    cellSpeciesRichness_[cell] = 0.0f;
                    cellDominantSpecies_[cell] = 0u;
                    cellGroundTint_[cell] = glm::vec3(0.25f, 0.45f, 0.16f);
                    cellOrganismCount_[cell] = 0u;
                    cellCohortCount_[cell] = 0u;
                    cellCohortPopulation_[cell] = 0u;
                    cellDeadCount_[cell] = 0u;
                    cellSoilUptake_[cell] = 0.0f;
                    for (std::size_t sp = 0; sp < sCount; ++sp) {
                        const std::size_t slot = speciesSlot(sp, cell);
                        cellSpeciesBiomass_[slot] = 0.0f;
                        cellSpeciesCount_[slot] = 0.0f;
                        niche_[slot] = 0.0f;
                    }
                    for (int f = 0; f < kMaxTreeFamilies; ++f) {
                        const std::size_t idx =
                            static_cast<std::size_t>(f) * n + cell;
                        treeDensity_[idx] = 0.0f;
                        treeHeight_[idx] = 0.0f;
                        treeHealth_[idx] = 0.0f;
                    }
                }
            }
        }

        std::vector<float> ageSum(n, 0.0f);
        std::vector<float> healthSum(n, 0.0f);
        std::vector<float> stressSum(n, 0.0f);
        std::vector<float> weightSum(n, 0.0f);
        std::vector<float> canopyHeightSum(n, 0.0f);
        std::vector<float> canopyHeightWeight(n, 0.0f);
        std::vector<float> tintWeight(n, 0.0f);

        auto accountOrganism = [&](const EcologicalOrganism& o, bool dead) {
            if (o.speciesIndex >= sCount || !speciesEnabled(o.speciesIndex))
                return;
            int col = 0, row = 0;
            if (!cellCoords(o.position.x, o.position.y, col, row)) return;
            if (!cellInRegion(col, row, minCol, minRow, maxCol, maxRow))
                return;
            const std::size_t cell = indexOf(col, row);
            const EcosystemSpeciesProfile& p = profiles_[o.speciesIndex];
            if (dead || o.dead) {
                cellDeadwood_[cell] += std::max(0.0f, o.deadwoodKg);
                cellMortality_[cell] += 1.0f;
                ++cellDeadCount_[cell];
                return;
            }
            ++cellOrganismCount_[cell];
            const float biomass = std::max(0.0f, o.biomassKg);
            cellBiomass_[cell] += biomass;
            cellCarbon_[cell] += biomass * kCellCarbonFraction;
            const float canopyArea =
                kPi * o.canopyRadiusMeters * o.canopyRadiusMeters *
                clamp01(p.crownDensity);
            cellCanopy_[cell] += canopyArea / std::max(cellArea(), 1.0f);
            const float root = clamp01(
                std::clamp(p.rootRadiusMeters / 8.0f, 0.05f, 2.0f) *
                p.waterUse);
            cellRoot_[cell] += root * biomass / std::max(10.0f, biomass + 10.0f);
            if (biomass > 0.0f) {
                weightSum[cell] += biomass;
                healthSum[cell] += o.health * biomass;
                stressSum[cell] += o.totalStress * biomass;
                ageSum[cell] += o.ageYears * biomass;
                cellMortality_[cell] += o.mortalityRisk * biomass;
                if (isWoodySpecies(p)) {
                    canopyHeightSum[cell] += o.heightMeters * biomass;
                    canopyHeightWeight[cell] += biomass;
                }
            }
            cellSpeciesBiomass_[speciesSlot(o.speciesIndex, cell)] += biomass;
            cellSpeciesCount_[speciesSlot(o.speciesIndex, cell)] += 1.0f;
            if (o.ageYears < p.maturityAgeYears) cellRegeneration_[cell] += 1.0f;
            if (isTreeSpecies(p) && p.treeFamily >= 0 &&
                p.treeFamily < kMaxTreeFamilies) {
                const std::size_t idx =
                    static_cast<std::size_t>(p.treeFamily) * n + cell;
                treeDensity_[idx] += 1.0f;
                treeHeight_[idx] += o.heightMeters;
                treeHealth_[idx] += o.health;
            }
            if (isShrubSpecies(p)) {
                cellShrub_[cell] += o.canopyRadiusMeters * 2.0f *
                                    o.canopyRadiusMeters * 2.0f /
                                    std::max(cellArea(), 1.0f);
            } else if (p.vegetationLayer == VegetationLayer::Grass) {
                cellGrass_[cell] += std::max(0.08f, p.typicalSpacingMeters *
                                                       p.typicalSpacingMeters) /
                                    std::max(cellArea(), 1.0f);
            } else if (p.vegetationLayer == VegetationLayer::GroundCover) {
                cellGround_[cell] += std::max(0.08f, p.typicalSpacingMeters *
                                                        p.typicalSpacingMeters) /
                                     std::max(cellArea(), 1.0f);
            }
            if (p.vegetationLayer != VegetationLayer::Tree) {
                const glm::vec3 c = p.summerColor;
                cellGroundTint_[cell] += c * biomass;
                tintWeight[cell] += biomass;
            }
        };

        for (const EcologicalOrganism& o : state_.organisms)
            accountOrganism(o, o.dead);

        for (const EcologicalCohort& c : state_.cohorts) {
            if (c.speciesIndex >= sCount || !speciesEnabled(c.speciesIndex) ||
                c.cellCol < 0 || c.cellRow < 0 || c.cellCol >= cols_ ||
                c.cellRow >= rows_)
                continue;
            if (!cellInRegion(c.cellCol, c.cellRow, minCol, minRow, maxCol,
                              maxRow))
                continue;
            const std::size_t cell = indexOf(c.cellCol, c.cellRow);
            const EcosystemSpeciesProfile& p = profiles_[c.speciesIndex];
            const float livingBiomass = std::max(0.0f, c.totalBiomassKg);
            cellDeadwood_[cell] += std::max(0.0f, c.deadwoodKg) +
                                   std::max(0.0f, c.deadBiomassKg) * 0.25f;
            if (c.count == 0u && c.deadCount == 0u) continue;
            ++cellCohortCount_[cell];
            cellCohortPopulation_[cell] += c.count;
            cellDeadCount_[cell] += c.deadCount;
            cellBiomass_[cell] += livingBiomass;
            cellCarbon_[cell] += livingBiomass * kCellCarbonFraction;
            const float meanCanopy = std::max(0.0f, c.meanCanopyRadiusMeters);
            const float canopyArea =
                kPi * meanCanopy * meanCanopy * clamp01(p.crownDensity);
            cellCanopy_[cell] += canopyArea * static_cast<float>(c.count) /
                                 std::max(cellArea(), 1.0f);
            const float root = clamp01(
                std::clamp(p.rootRadiusMeters / 8.0f, 0.05f, 2.0f) *
                p.waterUse);
            const float biomassWeight =
                livingBiomass * static_cast<float>(std::max(1u, c.count)) /
                std::max(1.0f, livingBiomass + 10.0f);
            cellRoot_[cell] += root * clamp01(biomassWeight / 10.0f);
            if (livingBiomass > 0.0f) {
                weightSum[cell] += livingBiomass;
                healthSum[cell] += c.meanHealth * livingBiomass;
                stressSum[cell] += c.meanTotalStress * livingBiomass;
                ageSum[cell] += c.meanAgeYears * livingBiomass;
                cellMortality_[cell] +=
                    c.mortalityRisk * livingBiomass +
                    static_cast<float>(c.deadCount);
                if (isWoodySpecies(p)) {
                    canopyHeightSum[cell] +=
                        c.meanHeightMeters * livingBiomass;
                    canopyHeightWeight[cell] += livingBiomass;
                }
            }
            cellSpeciesBiomass_[speciesSlot(c.speciesIndex, cell)] +=
                livingBiomass;
            cellSpeciesCount_[speciesSlot(c.speciesIndex, cell)] +=
                static_cast<float>(c.count);
            cellRegeneration_[cell] +=
                c.meanAgeYears < p.maturityAgeYears
                    ? static_cast<float>(c.count) : 0.0f;
            if (isTreeSpecies(p) && p.treeFamily >= 0 &&
                p.treeFamily < kMaxTreeFamilies) {
                const std::size_t idx =
                    static_cast<std::size_t>(p.treeFamily) * n + cell;
                treeDensity_[idx] += static_cast<float>(c.count);
                treeHeight_[idx] += c.meanHeightMeters *
                                    static_cast<float>(c.count);
                treeHealth_[idx] += c.meanHealth * static_cast<float>(c.count);
            }
            if (isShrubSpecies(p)) {
                cellShrub_[cell] +=
                    meanCanopy * 4.0f * static_cast<float>(c.count) /
                    std::max(cellArea(), 1.0f);
            } else if (p.vegetationLayer == VegetationLayer::Grass) {
                cellGrass_[cell] +=
                    std::max(0.08f, p.typicalSpacingMeters *
                                       p.typicalSpacingMeters) *
                    static_cast<float>(c.count) / std::max(cellArea(), 1.0f);
            } else if (p.vegetationLayer == VegetationLayer::GroundCover) {
                cellGround_[cell] +=
                    std::max(0.08f, p.typicalSpacingMeters *
                                       p.typicalSpacingMeters) *
                    static_cast<float>(c.count) / std::max(cellArea(), 1.0f);
            }
            if (p.vegetationLayer != VegetationLayer::Tree) {
                const glm::vec3 tint = p.summerColor;
                cellGroundTint_[cell] += tint * livingBiomass;
                tintWeight[cell] += livingBiomass;
            }
        }

        for (int row = minRow; row <= maxRow; ++row) {
            for (int col = minCol; col <= maxCol; ++col) {
                const std::size_t cell = indexOf(col, row);
                cellCanopy_[cell] = clamp01(cellCanopy_[cell]);
                cellCanopyHeight_[cell] = canopyHeightWeight[cell] > 1.0e-5f
                    ? canopyHeightSum[cell] / canopyHeightWeight[cell] : 0.0f;
                cellHealth_[cell] = weightSum[cell] > 1.0e-5f
                    ? clamp01(healthSum[cell] / weightSum[cell]) : 0.0f;
                cellStress_[cell] = weightSum[cell] > 1.0e-5f
                    ? clamp01(stressSum[cell] / weightSum[cell]) : 0.0f;
                cellMeanAge_[cell] = weightSum[cell] > 1.0e-5f
                    ? ageSum[cell] / weightSum[cell] : 0.0f;
                cellUnderstoryLight_[cell] =
                    std::clamp(std::exp(-2.4f * cellCanopy_[cell]), 0.05f,
                               1.0f);
                cellDeadwood_[cell] += cell < state_.deadwoodKg.size()
                    ? state_.deadwoodKg[cell] : 0.0f;
                cellLitter_[cell] = cell < state_.litterKg.size()
                    ? state_.litterKg[cell] : 0.0f;
                float seedSum = 0.0f;
                float speciesSum = 0.0f;
                float speciesRich = 0.0f;
                float dominantBiomass = -1.0f;
                std::uint8_t dominant = 0u;
                for (std::size_t sp = 0; sp < sCount; ++sp) {
                    const float sb =
                        cellSpeciesBiomass_[speciesSlot(sp, cell)];
                    if (sb > 1.0e-4f) {
                        ++speciesRich;
                        if (sb > dominantBiomass) {
                            dominantBiomass = sb;
                            dominant = static_cast<std::uint8_t>(sp);
                        }
                        speciesSum += sb;
                    }
                    seedSum += sp < std::min<std::size_t>(32u, sCount)
                        ? state_.seedBank[speciesSlot(sp, cell)] : 0.0f;
                }
                float shannon = 0.0f;
                if (speciesSum > 1.0e-5f) {
                    for (std::size_t sp = 0; sp < sCount; ++sp) {
                        const float fraction =
                            cellSpeciesBiomass_[speciesSlot(sp, cell)] /
                            speciesSum;
                        if (fraction > 1.0e-6f)
                            shannon -= fraction * std::log(fraction);
                    }
                    const float maxShannon = std::log(
                        static_cast<float>(
                            std::max<std::size_t>(1u, sCount)));
                    shannon = maxShannon > 1.0e-5f
                        ? clamp01(shannon / maxShannon) : 0.0f;
                }
                cellSpeciesRichness_[cell] = speciesRich;
                cellBiodiversity_[cell] = shannon;
                cellDominantSpecies_[cell] = dominant;
                cellSeedBank_[cell] = seedSum;
                cellGrass_[cell] = clamp01(cellGrass_[cell]);
                cellShrub_[cell] = clamp01(cellShrub_[cell]);
                cellGround_[cell] = clamp01(cellGround_[cell]);
                cellRegeneration_[cell] =
                    std::max(0.0f, cellRegeneration_[cell]);
                cellMortality_[cell] = weightSum[cell] > 1.0e-5f
                    ? clamp01(cellMortality_[cell] / weightSum[cell]) : 0.0f;
                if (tintWeight[cell] > 1.0e-5f)
                    cellGroundTint_[cell] /= tintWeight[cell];
                for (int f = 0; f < kMaxTreeFamilies; ++f) {
                    const std::size_t idx =
                        static_cast<std::size_t>(f) * n + cell;
                    const float count = treeDensity_[idx];
                    const float spacingDensity = clamp01(
                        count * 81.0f / std::max(cellArea(), 1.0f));
                    treeDensity_[idx] = spacingDensity;
                    treeHeight_[idx] = count > 0.0f
                        ? treeHeight_[idx] / count : 0.0f;
                    treeHealth_[idx] = count > 0.0f
                        ? clamp01(treeHealth_[idx] / count) : 0.0f;
                }
                float treeBiomass = 0.0f;
                float shrubBiomass = 0.0f;
                float groundBiomass = 0.0f;
                for (std::size_t sp = 0; sp < sCount; ++sp) {
                    const float b =
                        cellSpeciesBiomass_[speciesSlot(sp, cell)];
                    const EcosystemSpeciesProfile& prof = profiles_[sp];
                    if (isTreeSpecies(prof)) treeBiomass += b;
                    else if (isShrubSpecies(prof)) shrubBiomass += b;
                    else groundBiomass += b;
                }
                float stage = 0.0f;
                if (cellBiomass_[cell] > 0.5f) {
                    stage = 1.0f;
                    if (groundBiomass + shrubBiomass > 1.0f) stage = 1.6f;
                    if (shrubBiomass > 2.0f) stage = 2.2f;
                    if (treeBiomass > 1.0f &&
                        cellCanopyHeight_[cell] > 1.5f)
                        stage = 3.0f;
                    if (treeBiomass > 20.0f && cellCanopy_[cell] > 0.22f &&
                        cellCanopyHeight_[cell] > 6.0f)
                        stage = 4.0f;
                    if (treeBiomass > 80.0f && cellCanopy_[cell] > 0.40f &&
                        cellCanopyHeight_[cell] > 10.0f)
                        stage = 5.0f;
                }
                cellSuccession_[cell] = std::clamp(stage, 0.0f, 5.0f);
            }
        }

        // Local neighbourhood pressure (3x3 cells, bounded no all-to-all).
        // A local edit also refreshes the one-cell ring around its region so
        // chunk seams observe identical pressure.
        const int crowdMinCol = std::max(0, minCol - 1);
        const int crowdMaxCol = std::min(cols_ - 1, maxCol + 1);
        const int crowdMinRow = std::max(0, minRow - 1);
        const int crowdMaxRow = std::min(rows_ - 1, maxRow + 1);
        for (int row = crowdMinRow; row <= crowdMaxRow; ++row) {
            for (int col = crowdMinCol; col <= crowdMaxCol; ++col) {
                float crowd = 0.0f;
                float root = 0.0f;
                int count = 0;
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        const int c = col + dc;
                        const int r = row + dr;
                        if (c < 0 || r < 0 || c >= cols_ || r >= rows_)
                            continue;
                        const std::size_t ncell = indexOf(c, r);
                        const float w = (dc == 0 && dr == 0) ? 1.0f
                            : (dc == 0 || dr == 0) ? 0.55f : 0.35f;
                        crowd += cellCanopy_[ncell] * w;
                        root += cellRoot_[ncell] * w;
                        ++count;
                    }
                }
                const std::size_t cell = indexOf(col, row);
                localCrowd_[cell] =
                    clamp01(crowd / std::max(1, count));
                localRoot_[cell] = clamp01(root / std::max(1, count));
            }
        }
        peakBiomass_ = 0.0f;
        peakDeadwood_ = 0.0f;
        peakSeedBank_ = 0.0f;
        for (std::size_t cell = 0; cell < n; ++cell) {
            peakBiomass_ = std::max(peakBiomass_, cellBiomass_[cell]);
            peakDeadwood_ = std::max(peakDeadwood_, cellDeadwood_[cell]);
            peakSeedBank_ = std::max(peakSeedBank_, cellSeedBank_[cell]);
        }
    }

    void rebuildDerived() {
        rebuildDerivedRegion(0, 0, cols_ - 1, rows_ - 1);
    }

    void updateNicheGridRegion(double timeYears, int minCol, int minRow,
                               int maxCol, int maxRow) {
        const std::size_t n = cellCount();
        const std::size_t sCount = speciesCount();
        if (niche_.size() != sCount * n) niche_.assign(sCount * n, 0.0f);
        minCol = std::clamp(minCol, 0, std::max(0, cols_ - 1));
        maxCol = std::clamp(maxCol, 0, std::max(0, cols_ - 1));
        minRow = std::clamp(minRow, 0, std::max(0, rows_ - 1));
        maxRow = std::clamp(maxRow, 0, std::max(0, rows_ - 1));
        const float season = seasonAt(timeYears);
        for (int row = minRow; row <= maxRow; ++row) {
            for (int col = minCol; col <= maxCol; ++col) {
                const std::size_t cell = indexOf(col, row);
                const float temp =
                    effectiveTemperature(cell, timeYears, season);
                const float moisture = effectiveMoisture(cell, season);
                const float fertility = effectiveFertility(cell);
                const float light = cell < cellUnderstoryLight_.size()
                    ? cellUnderstoryLight_[cell] : 1.0f;
                for (std::size_t sp = 0; sp < sCount; ++sp) {
                    if (!speciesEnabled(sp)) {
                        niche_[speciesSlot(sp, cell)] = 0.0f;
                        continue;
                    }
                    niche_[speciesSlot(sp, cell)] = evaluateNiche(
                        sp, cell, temp, moisture, fertility, light);
                }
            }
        }
    }

    void updateNicheGrid(double timeYears) {
        updateNicheGridRegion(timeYears, 0, 0, cols_ - 1, rows_ - 1);
    }

    float localCrowdForCell(std::size_t cell) const {
        return cell < localCrowd_.size() ? localCrowd_[cell] : 0.0f;
    }
    float localRootForCell(std::size_t cell) const {
        return cell < localRoot_.size() ? localRoot_[cell] : 0.0f;
    }

    struct StressBreakdown {
        float water = 0.0f;
        float nutrient = 0.0f;
        float temperature = 0.0f;
        float competition = 0.0f;
        float flood = 0.0f;
        float total = 0.0f;
    };

    StressBreakdown computeStress(const EcosystemSpeciesProfile& p,
                                  std::size_t cell, float temp,
                                  float moisture, float fertility,
                                  float understory, float season) const {
        StressBreakdown out;
        const EcologicalEnvironmentSample& e = env_[cell];
        const float minMoist = p.preferredMinMoisture;
        out.water = clamp01((minMoist - moisture) /
                            std::max(0.08f, minMoist - p.minMoisture + 0.08f)) *
                    (1.0f - 0.45f * p.droughtTolerance);
        out.water = clamp01(out.water + state_.climateDroughtStress *
                                           (1.0f - p.droughtTolerance) * 0.45f);
        out.nutrient = clamp01((p.nutrientRequirement - fertility) /
                               std::max(0.12f, p.nutrientRequirement + 0.12f));
        const float cold = temp < p.preferredMinTemperatureC
            ? (p.preferredMinTemperatureC - temp) /
                  std::max(0.5f, p.preferredMinTemperatureC - p.minTemperatureC)
            : 0.0f;
        const float heat = temp > p.preferredMaxTemperatureC
            ? (temp - p.preferredMaxTemperatureC) /
                  std::max(0.5f, p.maxTemperatureC - p.preferredMaxTemperatureC)
            : 0.0f;
        out.temperature = clamp01(
            std::max(cold * (1.0f - 0.35f * p.snowTolerance),
                     heat * (1.0f - 0.25f * p.droughtTolerance)));
        const float crowd = localCrowdForCell(cell);
        const float root = localRootForCell(cell);
        const float lightStress = (1.0f - understory) *
            (1.0f - clamp01(p.shadeTolerance) * 0.75f);
        out.competition = clamp01(
            (0.50f * crowd + 0.35f * root +
             0.35f * lightStress) *
            (1.0f - 0.55f * p.competitiveAbility));
        out.flood = clamp01(
            (e.floodSusceptibility + e.wetland * 0.4f -
             p.floodingTolerance) /
            std::max(0.12f, 1.0f - p.floodingTolerance));
        const float wind = clamp01(
            std::max(0.0f, e.windExposure - p.preferredMaxWindExposure) /
            std::max(0.15f, 1.0f - p.preferredMaxWindExposure)) *
            (0.45f + 0.55f * p.windThrowRisk);
        const float snow = clamp01(
            e.snowCoverage * (1.0f - p.snowTolerance) * 0.35f);
        const float raw =
            0.25f * out.water + 0.20f * out.nutrient +
            0.22f * out.temperature + 0.24f * out.competition +
            0.19f * out.flood + 0.10f * wind + 0.08f * snow;
        out.total = clamp01(raw * config_.environmentalStress);
        (void)season;
        return out;
    }

    float seasonalGrowthFactor(const EcosystemSpeciesProfile& p,
                               float season) const {
        const float seasonal = 1.0f +
            config_.seasonalAmplitude * config_.climateResponse *
                p.seasonalGrowthAmplitude * (2.0f * season - 1.0f);
        return std::clamp(seasonal, 0.12f, 1.85f);
    }

    void addCohortRecord(int col, int row, std::size_t species,
                         std::uint32_t count, float age, float height,
                         float canopyRadius, float health, float stress,
                         bool dead = false, float deadBiomass = 0.0f) {
        if (!(count > 0u) && !(dead)) return;
        const EcosystemSpeciesProfile& p = profiles_[species];
        const std::size_t cell = indexOf(col, row);
        for (EcologicalCohort& c : state_.cohorts) {
            if (c.cellCol != col || c.cellRow != row ||
                c.speciesIndex != species)
                continue;
            const float oldCount = static_cast<float>(c.count);
            const float newCount = oldCount + static_cast<float>(count);
            if (newCount > 0.0f) {
                c.meanAgeYears = (c.meanAgeYears * oldCount +
                                  age * static_cast<float>(count)) / newCount;
                c.meanHeightMeters =
                    (c.meanHeightMeters * oldCount +
                     height * static_cast<float>(count)) / newCount;
                c.meanCanopyRadiusMeters =
                    (c.meanCanopyRadiusMeters * oldCount +
                     canopyRadius * static_cast<float>(count)) / newCount;
                c.meanHealth = (c.meanHealth * oldCount +
                                health * static_cast<float>(count)) / newCount;
                c.meanTotalStress =
                    (c.meanTotalStress * oldCount +
                     stress * static_cast<float>(count)) / newCount;
            }
            c.count += count;
            c.totalBiomassKg += allometricBiomassKg(p, height) *
                                static_cast<float>(count);
            if (dead) {
                ++c.deadCount;
                c.deadBiomassKg += deadBiomass;
                c.deadwoodKg += deadBiomass * 0.75f;
            }
            (void)cell;
            return;
        }
        EcologicalCohort c;
        c.id = state_.nextCohortId++;
        c.speciesIndex = static_cast<std::uint32_t>(species);
        c.cellCol = col;
        c.cellRow = row;
        c.count = count;
        c.deadCount = dead ? 1u : 0u;
        c.meanAgeYears = age;
        c.meanHeightMeters = height;
        c.meanCanopyRadiusMeters = canopyRadius;
        c.meanHealth = health;
        c.meanTotalStress = stress;
        c.totalBiomassKg = allometricBiomassKg(p, height) *
                           static_cast<float>(count);
        c.deadBiomassKg = dead ? deadBiomass : 0.0f;
        c.deadwoodKg = dead ? deadBiomass * 0.75f : 0.0f;
        c.birthStep = static_cast<std::uint64_t>(state_.stepsCompleted);
        state_.cohorts.push_back(c);
        (void)cell;
    }

    void spawnInitialOrganism(int col, int row, std::size_t species, float x,
                              float z, float age, float height, float health,
                              bool dead, float deadwood = 0.0f) {
        const EcosystemSpeciesProfile& p = profiles_[species];
        const std::size_t cell = indexOf(col, row);
        (void)deadwood;
        if (state_.representation[cell] == static_cast<std::uint8_t>(
                EcologicalRepresentation::Detailed) &&
            state_.organisms.size() <
                static_cast<std::size_t>(std::max(64, config_.maxOrganisms)) &&
            isIndividualLayer(p)) {
            EcologicalOrganism o;
            o.id = state_.nextOrganismId++;
            o.speciesIndex = static_cast<std::uint32_t>(species);
            o.position = glm::vec2(x, z);
            o.elevationMeters = cell < env_.size()
                ? env_[cell].elevationMeters : waterLevel_;
            o.ageYears = std::max(0.0f, age);
            o.heightMeters = std::max(0.02f, height);
            o.health = clamp01(health);
            o.biomassKg = allometricBiomassKg(p, o.heightMeters);
            o.canopyRadiusMeters =
                allometricCanopyRadius(p, o.heightMeters, o.health);
            o.reproductiveMaturity = smoothstep(
                p.maturityAgeYears * 0.6f, p.maturityAgeYears, o.ageYears) *
                o.health;
            o.totalStress = 1.0f - o.health;
            o.dead = dead;
            o.deadAgeYears = 0.0f;
            o.deadwoodKg = dead ? o.biomassKg * 0.75f : 0.0f;
            state_.organisms.push_back(o);
            if (dead) {
                state_.deadwoodKg[cell] += o.biomassKg * 0.25f;
                state_.litterKg[cell] += o.biomassKg * 0.10f;
            }
        } else {
            const float radius =
                allometricCanopyRadius(p, height, health);
            addCohortRecord(col, row, species, 1u, age, height, radius,
                            health, 1.0f - health, dead,
                            dead ? allometricBiomassKg(p, height) : 0.0f);
        }
    }

    void spawnInitialPopulation() {
        const std::size_t n = cellCount();
        const std::size_t sCount = speciesCount();
        std::vector<float> initialNiche(sCount * n, 0.0f);
        for (std::size_t cell = 0; cell < n; ++cell) {
            const float season = 0.5f;
            const float temp = effectiveTemperature(cell, 0.0, season);
            const float moisture = effectiveMoisture(cell, season);
            const float fertility = effectiveFertility(cell);
            for (std::size_t s = 0; s < sCount; ++s) {
                if (!speciesEnabled(s)) continue;
                initialNiche[speciesSlot(s, cell)] =
                    evaluateNiche(s, cell, temp, moisture, fertility, 1.0f);
            }
        }
        auto conditionFactor = [&](const EcosystemSpeciesProfile& p) -> float {
            const bool tree = isTreeSpecies(p);
            const bool shrub = isShrubSpecies(p);
            const bool ground = isGroundSpecies(p);
            switch (config_.initialCondition) {
                case EcologicalInitialCondition::BareGround:
                    return 0.0f;
                case EcologicalInitialCondition::PioneerGrassland:
                    return tree ? 0.0f
                         : shrub ? 0.10f
                         : (ground ? 1.0f : 0.5f);
                case EcologicalInitialCondition::Shrubland:
                    return tree ? 0.12f
                         : shrub ? 0.90f
                         : (ground ? 0.60f : 0.5f);
                case EcologicalInitialCondition::YoungWoodland:
                    return tree ? 0.75f
                         : shrub ? 0.65f
                         : (ground ? 0.70f : 0.5f);
                case EcologicalInitialCondition::MatureForest:
                    return tree ? 1.0f
                         : shrub ? 0.55f
                         : (ground ? 0.55f : 0.5f);
                case EcologicalInitialCondition::DisturbedForest:
                    return tree ? 0.55f
                         : shrub ? 0.50f
                         : (ground ? 0.75f : 0.5f);
                default:
                    return 1.0f;
            }
        };
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t cell = indexOf(col, row);
                const std::size_t cellAreaInt = std::max(1u,
                    static_cast<unsigned>(cellArea()));
                for (std::size_t s = 0; s < sCount; ++s) {
                    if (!speciesEnabled(s)) continue;
                    const EcosystemSpeciesProfile& p = profiles_[s];
                    const float niche = initialNiche[speciesSlot(s, cell)];
                    const float cond = conditionFactor(p);
                    const float suitability = clamp01(
                        niche * presetWeightFor(p, config_.preset) *
                        cond * config_.populationDensity);
                    // Seed bank exists even on bare ground (seed rain); more
                    // for pioneers/grasses, low for shade-demanding trees.
                    float seed = clamp01(
                        niche * presetWeightFor(p, config_.preset) *
                        (0.10f + 0.45f * p.pioneerAffinity +
                         0.08f * p.climaxAffinity)) *
                        config_.regenerationIntensity;
                    if (config_.initialCondition ==
                        EcologicalInitialCondition::DisturbedForest)
                        seed *= 1.6f;
                    state_.seedBank[speciesSlot(s, cell)] =
                        clamp01(seed * 0.6f);
                    if (suitability <= 0.03f) continue;
                    const float x = cellX(col) +
                        (hash01(seedFor(config_.seed, col, row,
                                        static_cast<int>(s), 1, 0)) - 0.5f) *
                            step_;
                    const float z = cellZ(row) +
                        (hash01(seedFor(config_.seed, col, row,
                                        static_cast<int>(s), 1, 1)) - 0.5f) *
                            step_;
                    if (isGroundSpecies(p)) {
                        const float countF = std::clamp(
                            suitability * 0.8f *
                                (cellArea() / 4096.0f) * 120.0f,
                            1.0f, 4000.0f);
                        const std::uint32_t count = static_cast<std::uint32_t>(
                            std::max(1.0f, std::round(countF)));
                        float age = p.maturityAgeYears * (0.5f + 0.9f *
                            hash01(seedFor(config_.seed, col, row,
                                           static_cast<int>(s), 2, 0)));
                        if (config_.initialCondition ==
                            EcologicalInitialCondition::BareGround)
                            age = 0.0f;
                        const float height =
                            allometricHeightFromAge(p, age) *
                            (0.75f + 0.25f * hash01(seedFor(
                                config_.seed, col, row,
                                static_cast<int>(s), 2, 1)));
                        const bool dead = config_.initialCondition ==
                            EcologicalInitialCondition::DisturbedForest &&
                            hash01(seedFor(config_.seed, col, row,
                                           static_cast<int>(s), 3, 0)) < 0.15f;
                        addCohortRecord(col, row, s, count, age, height,
                                        allometricCanopyRadius(p, height,
                                                               dead ? 0.2f : 0.8f),
                                        dead ? 0.15f : 0.75f, dead ? 0.7f : 0.2f,
                                        dead,
                                        dead ? allometricBiomassKg(p, height) *
                                                   static_cast<float>(count)
                                             : 0.0f);
                        (void)x;
                        (void)z;
                        continue;
                    }
                    float countF = suitability * (isTreeSpecies(p) ? 1.9f : 1.5f) *
                                   (cellArea() / 4096.0f);
                    if (config_.initialCondition ==
                        EcologicalInitialCondition::Shrubland && isTreeSpecies(p))
                        countF *= 0.25f;
                    const float frac = countF - std::floor(countF);
                    std::uint32_t count = static_cast<std::uint32_t>(
                        std::floor(countF));
                    if (hash01(seedFor(config_.seed, col, row,
                                       static_cast<int>(s), 4, 0)) < frac)
                        ++count;
                    count = std::min(count, 3u);
                    for (std::uint32_t k = 0; k < count; ++k) {
                        const uint64_t hAge = seedFor(
                            config_.seed, col, row, static_cast<int>(s), 5,
                            static_cast<int>(k));
                        float age = p.maturityAgeYears *
                            (0.4f + 1.5f * hash01(hAge));
                        if (config_.initialCondition ==
                            EcologicalInitialCondition::YoungWoodland)
                            age = p.maturityAgeYears * (0.2f + 0.8f *
                                  hash01(hAge));
                        else if (config_.initialCondition ==
                                 EcologicalInitialCondition::MatureForest ||
                                 config_.initialCondition ==
                                 EcologicalInitialCondition::DisturbedForest)
                            age = p.maturityAgeYears * (1.2f + 2.8f *
                                  hash01(hAge));
                        age = std::min(age, p.maxAgeYears * 0.90f);
                        float height = allometricHeightFromAge(p, age) *
                            (0.78f + 0.30f * hash01(seedFor(
                                config_.seed, col, row,
                                static_cast<int>(s), 6, static_cast<int>(k))));
                        if (config_.initialCondition ==
                                EcologicalInitialCondition::YoungWoodland ||
                            config_.initialCondition ==
                                EcologicalInitialCondition::Shrubland)
                            height *= 0.72f;
                        float health = 0.72f + 0.23f * hash01(seedFor(
                            config_.seed, col, row, static_cast<int>(s), 7,
                            static_cast<int>(k)));
                        bool dead = false;
                        if (config_.initialCondition ==
                            EcologicalInitialCondition::DisturbedForest &&
                            hash01(seedFor(config_.seed, col, row,
                                           static_cast<int>(s), 8,
                                           static_cast<int>(k))) < 0.35f) {
                            dead = true;
                            health = 0.15f;
                        }
                        const float ox = x +
                            (hash01(seedFor(config_.seed, col, row,
                                            static_cast<int>(s), 9,
                                            static_cast<int>(k))) - 0.5f) *
                                step_ * 0.55f;
                        const float oz = z +
                            (hash01(seedFor(config_.seed, col, row,
                                            static_cast<int>(s), 10,
                                            static_cast<int>(k))) - 0.5f) *
                                step_ * 0.55f;
                        spawnInitialOrganism(
                            col, row, s,
                            std::clamp(ox, bounds_.getMin().x + 0.1f,
                                       bounds_.getMax().x - 0.1f),
                            std::clamp(oz, bounds_.getMin().z + 0.1f,
                                       bounds_.getMax().z - 0.1f),
                            age, height, health, dead);
                    }
                    if (state_.cohorts.size() >=
                            static_cast<std::size_t>(
                                std::max(64, config_.maxCohorts)) &&
                        state_.organisms.size() >= static_cast<std::size_t>(
                            std::max(64, config_.maxOrganisms)))
                        continue;
                }
                if (config_.initialCondition ==
                        EcologicalInitialCondition::MatureForest ||
                    config_.initialCondition ==
                        EcologicalInitialCondition::DisturbedForest) {
                    state_.litterKg[cell] += 1.5f;
                    state_.deadwoodKg[cell] +=
                        config_.initialCondition ==
                                EcologicalInitialCondition::DisturbedForest
                            ? 3.0f : 0.8f;
                }
                if (config_.initialCondition ==
                    EcologicalInitialCondition::DisturbedForest) {
                    state_.disturbanceHistory[cell] = 0.85f;
                    state_.disturbanceAge[cell] = 0.0f;
                }
                (void)cellAreaInt;
            }
        }
    }

    void applyRepresentationTransitions() {
        // Initial representation is computed per cell from config focus.
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t cell = indexOf(col, row);
                if (!config_.hierarchicalSimulation) {
                    state_.representation[cell] =
                        static_cast<std::uint8_t>(
                            EcologicalRepresentation::Detailed);
                    continue;
                }
                const float dx = cellX(col) + 0.5f * step_ -
                                 config_.detailCenterX;
                const float dz = cellZ(row) + 0.5f * step_ -
                                 config_.detailCenterZ;
                const float dist = std::sqrt(dx * dx + dz * dz);
                state_.representation[cell] = static_cast<std::uint8_t>(
                    dist <= config_.detailedRadiusMeters
                        ? EcologicalRepresentation::Detailed
                        : dist <= config_.cohortRadiusMeters
                              ? EcologicalRepresentation::Cohort
                              : EcologicalRepresentation::Statistical);
            }
        }
    }

    void convertCell(int col, int row, EcologicalRepresentation desired) {
        if (col < 0 || row < 0 || col >= cols_ || row >= rows_) return;
        const std::size_t cell = indexOf(col, row);
        const auto current =
            static_cast<EcologicalRepresentation>(state_.representation[cell]);
        if (current == desired) return;
        const std::size_t n = cellCount();
        const std::size_t sCount = speciesCount();
        if (current == EcologicalRepresentation::Detailed &&
            desired != EcologicalRepresentation::Detailed) {
            std::vector<EcologicalOrganism> kept;
            kept.reserve(state_.organisms.size());
            for (const EcologicalOrganism& o : state_.organisms) {
                int oc = 0, orow = 0;
                cellCoords(o.position.x, o.position.y, oc, orow);
                if (oc != col || orow != row || o.speciesIndex >= sCount ||
                    !isIndividualLayer(profiles_[o.speciesIndex])) {
                    kept.push_back(o);
                    continue;
                }
                const EcosystemSpeciesProfile& p = profiles_[o.speciesIndex];
                const std::size_t species = o.speciesIndex;
                if (o.dead) {
                    addCohortRecord(col, row, species, 0u, o.ageYears,
                                    o.heightMeters, o.canopyRadiusMeters,
                                    0.0f, 1.0f, true,
                                    o.deadwoodKg > 0.0f ? o.deadwoodKg
                                                        : o.biomassKg);
                    state_.deadwoodKg[cell] += o.deadwoodKg * 0.25f;
                } else {
                    // Merge into an existing cohort for the same cell/species.
                    EcologicalCohort* target = nullptr;
                    for (EcologicalCohort& c : state_.cohorts) {
                        if (c.cellCol == col && c.cellRow == row &&
                            c.speciesIndex == species) {
                            target = &c;
                            break;
                        }
                    }
                    if (target) {
                        const float oldCount = static_cast<float>(target->count);
                        const float newCount = oldCount + 1.0f;
                        target->meanAgeYears =
                            (target->meanAgeYears * oldCount + o.ageYears) /
                            newCount;
                        target->meanHeightMeters =
                            (target->meanHeightMeters * oldCount +
                             o.heightMeters) / newCount;
                        target->meanCanopyRadiusMeters =
                            (target->meanCanopyRadiusMeters * oldCount +
                             o.canopyRadiusMeters) / newCount;
                        target->meanHealth =
                            (target->meanHealth * oldCount + o.health) /
                            newCount;
                        target->meanTotalStress =
                            (target->meanTotalStress * oldCount +
                             o.totalStress) / newCount;
                        target->count += 1u;
                        target->totalBiomassKg += o.biomassKg;
                    } else {
                        EcologicalCohort c;
                        c.id = state_.nextCohortId++;
                        c.speciesIndex = static_cast<std::uint32_t>(species);
                        c.cellCol = col;
                        c.cellRow = row;
                        c.count = 1u;
                        c.meanAgeYears = o.ageYears;
                        c.meanHeightMeters = o.heightMeters;
                        c.meanCanopyRadiusMeters = o.canopyRadiusMeters;
                        c.totalBiomassKg = o.biomassKg;
                        c.meanHealth = o.health;
                        c.meanTotalStress = o.totalStress;
                        c.mortalityRisk = o.mortalityRisk;
                        c.disturbanceImpact = o.disturbanceImpact;
                        c.birthStep = o.birthStep;
                        state_.cohorts.push_back(c);
                        (void)p;
                    }
                }
            }
            state_.organisms.swap(kept);
        } else if (current != EcologicalRepresentation::Detailed &&
                   desired == EcologicalRepresentation::Detailed) {
            std::vector<EcologicalOrganism> expanded;
            std::vector<EcologicalCohort> keptCohorts;
            keptCohorts.reserve(state_.cohorts.size());
            const std::size_t cap = static_cast<std::size_t>(
                std::max(64, config_.maxOrganisms));
            for (EcologicalCohort& c : state_.cohorts) {
                if (c.cellCol != col || c.cellRow != row ||
                    c.speciesIndex >= sCount ||
                    !isIndividualLayer(profiles_[c.speciesIndex]) ||
                    c.count == 0u) {
                    keptCohorts.push_back(c);
                    continue;
                }
                if (state_.organisms.size() + expanded.size() +
                        c.count > cap) {
                    keptCohorts.push_back(c);
                    continue;
                }
                const EcosystemSpeciesProfile& p = profiles_[c.speciesIndex];
                const float perBiomass = c.totalBiomassKg /
                    std::max(1.0f, static_cast<float>(c.count));
                const std::size_t expandedStart = expanded.size();
                float expandedBiomass = 0.0f;
                for (std::uint32_t k = 0; k < c.count; ++k) {
                    const uint64_t h = seedFor(
                        config_.seed, col, row, static_cast<int>(c.speciesIndex),
                        20, static_cast<int>(k));
                    const float fx = hash01(h) - 0.5f;
                    const float fz =
                        hash01(hashCombine(h, 0x9E3779B9u)) - 0.5f;
                    const float age = std::clamp(
                        c.meanAgeYears + (hash01(hashCombine(
                            h, 0x51A7u)) - 0.5f) * c.ageSpreadYears,
                        0.0f, p.maxAgeYears * 1.5f);
                    const float height = std::max(
                        0.02f, c.meanHeightMeters + (hash01(hashCombine(
                            h, 0xBEEFu)) - 0.5f) * c.heightSpreadMeters);
                    EcologicalOrganism o;
                    o.id = state_.nextOrganismId++;
                    o.speciesIndex = c.speciesIndex;
                    o.position = glm::vec2(
                        std::clamp(cellX(col) + (fx + 0.5f) * step_,
                                   bounds_.getMin().x + 0.1f,
                                   bounds_.getMax().x - 0.1f),
                        std::clamp(cellZ(row) + (fz + 0.5f) * step_,
                                   bounds_.getMin().z + 0.1f,
                                   bounds_.getMax().z - 0.1f));
                    o.elevationMeters = env_[cell].elevationMeters;
                    o.ageYears = age;
                    o.heightMeters = height;
                    o.biomassKg = perBiomass > 0.0f ? perBiomass
                        : allometricBiomassKg(p, height);
                    expandedBiomass += o.biomassKg;
                    o.health = clamp01(c.meanHealth);
                    o.canopyRadiusMeters =
                        allometricCanopyRadius(p, height, o.health);
                    o.totalStress = clamp01(c.meanTotalStress);
                    o.reproductiveMaturity = smoothstep(
                        p.maturityAgeYears * 0.6f, p.maturityAgeYears, age) *
                        o.health;
                    o.birthStep = c.birthStep;
                    expanded.push_back(o);
                }
                if (expanded.size() > expandedStart && !expanded.empty()) {
                    const float remainder = c.totalBiomassKg - expandedBiomass;
                    expanded.back().biomassKg = std::max(
                        0.0f, expanded.back().biomassKg + remainder);
                }
            }
            if (expanded.empty() && keptCohorts.size() == state_.cohorts.size()) {
                // Cap prevented expansion; do not pretend the transition
                // occurred.
                state_.representation[cell] = static_cast<std::uint8_t>(current);
                return;
            }
            state_.cohorts.swap(keptCohorts);
            state_.organisms.insert(state_.organisms.end(), expanded.begin(),
                                    expanded.end());
        }
        state_.representation[cell] = static_cast<std::uint8_t>(desired);
        (void)n;
    }

    void disperseSeeds(std::size_t species, int col, int row, float amount,
                       int stepNumber, std::uint64_t ownerId) {
        if (!(amount > 0.0f) || species >= speciesCount()) return;
        const EcosystemSpeciesProfile& p = profiles_[species];
        const std::size_t sourceCell = indexOf(col, row);
        const float sourceX = cellX(col) + 0.5f * step_;
        const float sourceZ = cellZ(row) + 0.5f * step_;
        const float sourceElev = sourceCell < env_.size()
            ? env_[sourceCell].elevationMeters : 0.0f;
        const float sourceMoisture = sourceCell < env_.size()
            ? env_[sourceCell].waterProximity : 0.0f;
        const float sourceWind = sourceCell < env_.size()
            ? env_[sourceCell].windExposure : 0.4f;
        const float maxDistance =
            std::max(1.0f, p.seedDispersalDistanceMeters);
        const int maxCells = std::max(
            1, static_cast<int>(std::ceil(maxDistance / step_)));
        // Terrain downhill direction from the cached environmental elevations
        // (bounded 3x3 central difference; no all-to-all search).
        float downhillX = 0.0f;
        float downhillZ = 0.0f;
        if (sourceCell < env_.size()) {
            auto elevationAt = [&](int c, int r) {
                c = std::clamp(c, 0, cols_ - 1);
                r = std::clamp(r, 0, rows_ - 1);
                const std::size_t idx = indexOf(c, r);
                return idx < env_.size() ? env_[idx].elevationMeters
                                         : sourceElev;
            };
            downhillX = elevationAt(col + 1, row) -
                        elevationAt(col - 1, row);
            downhillZ = elevationAt(col, row + 1) -
                        elevationAt(col, row - 1);
        }
        const float downhillMag =
            std::sqrt(downhillX * downhillX + downhillZ * downhillZ);
        const float downhillAngle =
            downhillMag > 1.0e-5f
                ? std::atan2(-downhillZ, -downhillX)
                : 0.0f;
        // A stable global wind bearing for wind-dispersed species, mixed with
        // local wind exposure; deterministic per world/species.
        const float windAngle =
            hash01(splitmix64(static_cast<std::uint64_t>(config_.seed) ^
                              0x57494E44ull)) *
            2.0f * kPi;
        int added = 0;
        for (int k = 0; k < 8; ++k) {
            const std::uint64_t h = hashCombine(
                hashCombine(seedFor(config_.seed, col, row,
                                    static_cast<int>(species), 30, k),
                            ownerId),
                static_cast<std::uint64_t>(stepNumber));
            const float randAngle = hash01(h) * 2.0f * kPi;
            const float randDist = hash01(hashCombine(
                h, 0x9E3779B97F4A7C15ull));
            float angle = randAngle;
            float distance = maxDistance * std::sqrt(randDist);
            float modeWeight = 1.0f;
            switch (p.dispersalMode) {
                case EcologicalDispersalMode::Wind: {
                    const float jitter =
                        (hash01(hashCombine(h, 0x57494E44u)) - 0.5f) *
                        (1.4f - 0.7f * clamp01(sourceWind));
                    angle = windAngle + jitter;
                    distance = maxDistance *
                               std::sqrt(randDist) *
                               (0.70f + 0.75f * clamp01(sourceWind));
                    break;
                }
                case EcologicalDispersalMode::Animal: {
                    angle = randAngle;
                    distance = maxDistance *
                               (0.18f + 0.52f * randDist);
                    modeWeight = 0.85f;
                    break;
                }
                case EcologicalDispersalMode::Gravity: {
                    angle = (downhillMag > 1.0e-5f ? downhillAngle
                                                  : randAngle) +
                            (hash01(hashCombine(h, 0x47524156u)) - 0.5f) *
                                0.75f;
                    distance = maxDistance * (0.18f + 0.42f * randDist);
                    modeWeight = 0.90f;
                    break;
                }
                case EcologicalDispersalMode::Water: {
                    angle = (downhillMag > 1.0e-5f ? downhillAngle
                                                  : randAngle) +
                            (hash01(hashCombine(h, 0x57415452u)) - 0.5f) *
                                1.10f;
                    distance = maxDistance *
                               (0.30f + 0.70f * randDist) *
                               (0.65f + 0.65f * clamp01(sourceMoisture));
                    modeWeight = 0.80f;
                    break;
                }
                default:
                    break;
            }
            const int targetCol = std::clamp(
                col + static_cast<int>(std::round(
                    std::cos(angle) * distance / step_)), 0, cols_ - 1);
            const int targetRow = std::clamp(
                row + static_cast<int>(std::round(
                    std::sin(angle) * distance / step_)), 0, rows_ - 1);
            const std::size_t target = indexOf(targetCol, targetRow);
            const float targetElev = target < env_.size()
                ? env_[target].elevationMeters : sourceElev;
            if (p.dispersalMode == EcologicalDispersalMode::Gravity &&
                targetElev > sourceElev + 0.75f)
                modeWeight *= 0.12f;
            if (p.dispersalMode == EcologicalDispersalMode::Water) {
                const float targetWater = target < env_.size()
                    ? env_[target].waterProximity : 0.0f;
                if (targetElev > sourceElev + 1.5f) modeWeight *= 0.22f;
                else if (targetWater > sourceMoisture)
                    modeWeight *= 1.15f;
            }
            const float falloff =
                1.0f - 0.55f * clamp01(distance / maxDistance);
            if (target == sourceCell && k > 0) continue;
            float& bank = state_.seedBank[speciesSlot(species, target)];
            bank = std::clamp(bank + amount * falloff * modeWeight * 0.35f,
                              0.0f, 12.0f);
            ++added;
            if (added >= 1 + maxCells * 2) break;
        }
        (void)sourceX;
        (void)sourceZ;
    }

    float pollinationFactorFor(std::size_t species, std::size_t cell,
                               const EcosystemSpeciesProfile& p) const {
        if (!config_.pollinationRequired) return 1.0f;
        const std::size_t slot = speciesSlot(species, cell);
        const float service = slot < state_.pollinationService.size()
            ? clamp01(state_.pollinationService[slot]) : 0.0f;
        switch (p.pollinationStrategy) {
            case EcosystemPollinationStrategy::SelfPollinated: return 1.0f;
            case EcosystemPollinationStrategy::WindPollinated: return 0.85f;
            case EcosystemPollinationStrategy::InsectPollinated:
                return service;
            case EcosystemPollinationStrategy::Mixed: {
                const float dep = clamp01(p.pollinationDependence);
                return clamp01((1.0f - dep) + dep * service);
            }
            default: return 1.0f;
        }
    }

    float applyInvertebrateImpactInternal(
        float x, float z, const EcologicalInvertebrateImpact& impact) {
        if (!initialized_ || !valid_ || !std::isfinite(x) ||
            !std::isfinite(z))
            return 0.0f;
        int col = 0, row = 0;
        if (!cellCoords(x, z, col, row)) return 0.0f;
        const std::size_t cell = indexOf(col, row);
        const std::size_t sCount = speciesCount();
        auto finiteNonNeg = [](float v) {
            return std::isfinite(v) ? std::max(0.0f, v) : 0.0f;
        };
        float leaf = finiteNonNeg(impact.leafDemandKg);
        float flower = finiteNonNeg(impact.flowerDemandKg) +
                       finiteNonNeg(impact.fruitDemandKg);
        const float root = clamp01(impact.rootDamage);
        float consumedTotal = 0.0f;
        auto takeBiomass = [](float& available, float& demand) {
            if (!(demand > 0.0f) || !(available > 1.0e-5f)) return 0.0f;
            const float take = std::min(available, demand);
            available = std::max(0.0f, available - take);
            demand = std::max(0.0f, demand - take);
            return take;
        };
        // Leaf herbivory removes actual local living biomass (ground first,
        // then woody foliage) and returns a fraction to litter.
        for (EcologicalCohort& c : state_.cohorts) {
            if (c.speciesIndex >= sCount || !speciesEnabled(c.speciesIndex) ||
                c.cellCol != col || c.cellRow != row || c.count == 0u ||
                !(c.totalBiomassKg > 1.0e-5f))
                continue;
            float available = c.totalBiomassKg;
            const float taken = takeBiomass(available, leaf);
            if (taken > 0.0f) {
                c.totalBiomassKg = available;
                const float frac = clamp01(taken /
                    std::max(1.0e-5f, taken + available));
                c.meanHealth = clamp01(c.meanHealth - 0.14f * frac);
                c.meanHeightMeters = std::max(0.02f,
                    c.meanHeightMeters * (1.0f - 0.08f * frac));
                consumedTotal += taken;
            }
        }
        for (EcologicalOrganism& o : state_.organisms) {
            if (o.speciesIndex >= sCount || !speciesEnabled(o.speciesIndex) ||
                o.dead)
                continue;
            int oc = 0, orow = 0;
            if (!cellCoords(o.position.x, o.position.y, oc, orow) ||
                oc != col || orow != row)
                continue;
            float available = o.biomassKg;
            const float taken = takeBiomass(available, leaf);
            if (taken > 0.0f) {
                o.biomassKg = available;
                const float frac = clamp01(taken /
                    std::max(1.0e-5f, taken + available));
                o.health = clamp01(o.health - 0.16f * frac);
                o.heightMeters = std::max(0.02f,
                    o.heightMeters * (1.0f - 0.06f * frac));
                consumedTotal += taken;
            }
        }
        if (consumedTotal > 0.0f)
            state_.litterKg[cell] += consumedTotal * 0.10f;
        // Flower/fruit/seed consumption removes a bounded share of the local
        // seed bank of flowering species and reduces pollination service.
        if (flower > 0.0f) {
            float floweringWeight = 0.0f;
            for (std::size_t s = 0; s < sCount; ++s) {
                if (!speciesEnabled(s) || !profiles_[s].hasFlowers()) continue;
                floweringWeight += std::max(0.05f, profiles_[s].seedProduction);
            }
            if (floweringWeight > 1.0e-5f) {
                const float perWeight = flower * 0.08f / floweringWeight;
                for (std::size_t s = 0; s < sCount; ++s) {
                    if (!speciesEnabled(s) || !profiles_[s].hasFlowers())
                        continue;
                    const std::size_t slot = speciesSlot(s, cell);
                    const float demand = perWeight *
                        std::max(0.05f, profiles_[s].seedProduction);
                    const float take = std::min(state_.seedBank[slot], demand);
                    state_.seedBank[slot] = std::max(
                        0.0f, state_.seedBank[slot] - take);
                    state_.pollinationService[slot] = clamp01(
                        state_.pollinationService[slot] - take * 0.5f);
                    consumedTotal += take * 0.2f;
                }
            }
        }
        // Root/herbivore damage stresses local living plants.
        if (root > 0.0f) {
            for (EcologicalCohort& c : state_.cohorts) {
                if (c.speciesIndex >= sCount ||
                    !speciesEnabled(c.speciesIndex) || c.cellCol != col ||
                    c.cellRow != row || c.count == 0u)
                    continue;
                c.meanHealth = clamp01(c.meanHealth - 0.10f * root);
            }
            for (EcologicalOrganism& o : state_.organisms) {
                if (o.speciesIndex >= sCount ||
                    !speciesEnabled(o.speciesIndex) || o.dead)
                    continue;
                int oc = 0, orow = 0;
                if (!cellCoords(o.position.x, o.position.y, oc, orow) ||
                    oc != col || orow != row)
                    continue;
                o.health = clamp01(o.health - 0.12f * root);
            }
        }
        // Decomposition of litter/deadwood into mineralized nutrients and
        // accumulated soil organic carbon, bounded by actual local pools.
        float decomposed = 0.0f;
        const float litterDemand = finiteNonNeg(impact.decomposeLitterKg);
        const float woodDemand = finiteNonNeg(impact.decomposeDeadwoodKg);
        const float litterTake = std::min(state_.litterKg[cell], litterDemand);
        const float woodTake = std::min(state_.deadwoodKg[cell], woodDemand);
        state_.litterKg[cell] = std::max(0.0f,
            state_.litterKg[cell] - litterTake);
        state_.deadwoodKg[cell] = std::max(0.0f,
            state_.deadwoodKg[cell] - woodTake);
        decomposed = litterTake + woodTake;
        consumedTotal += decomposed;
        const float mineralized = decomposed * 0.075f +
            finiteNonNeg(impact.nutrientMineralizedKg);
        if (config_.recycleNutrients)
            state_.soilNutrient[cell] = clamp01(
                state_.soilNutrient[cell] + mineralized * 0.35f);
        state_.soilOrganicCarbonKg[cell] = std::max(0.0f,
            state_.soilOrganicCarbonKg[cell] + decomposed * 0.22f +
            finiteNonNeg(impact.organicCarbonDepositKg));
        const float mycorrhizal = finiteNonNeg(
            impact.mycorrhizalNutrientBoost);
        if (mycorrhizal > 0.0f)
            state_.soilNutrient[cell] = clamp01(
                state_.soilNutrient[cell] + mycorrhizal * 0.20f);
        const float healthBoost = finiteNonNeg(impact.plantHealthBoost);
        if (healthBoost > 0.0f) {
            for (EcologicalCohort& c : state_.cohorts) {
                if (c.speciesIndex >= sCount ||
                    !speciesEnabled(c.speciesIndex) || c.cellCol != col ||
                    c.cellRow != row || c.count == 0u)
                    continue;
                c.meanHealth = clamp01(c.meanHealth + healthBoost);
            }
            for (EcologicalOrganism& o : state_.organisms) {
                if (o.speciesIndex >= sCount ||
                    !speciesEnabled(o.speciesIndex) || o.dead)
                    continue;
                int oc = 0, orow = 0;
                if (!cellCoords(o.position.x, o.position.y, oc, orow) ||
                    oc != col || orow != row)
                    continue;
                o.health = clamp01(o.health + healthBoost);
            }
        }
        const float disturbance = clamp01(impact.soilDisturbance +
                                          root * 0.25f);
        if (disturbance > 0.0f) {
            state_.disturbanceHistory[cell] = std::max(
                state_.disturbanceHistory[cell], disturbance);
            state_.disturbanceAge[cell] = 0.0f;
        }
        if (consumedTotal > 0.0f || decomposed > 0.0f || flower > 0.0f ||
            root > 0.0f || mycorrhizal > 0.0f || healthBoost > 0.0f ||
            disturbance > 0.0f) {
            rebuildDerivedRegion(col - 1, row - 1, col + 1, row + 1);
            updateNicheGridRegion(state_.timeYears, col - 1, row - 1,
                                  col + 1, row + 1);
            state_.revision++;
            metricsCache_.clear();
        }
        return consumedTotal;
    }

    float applyAnimalImpactInternal(float x, float z,
                                    const EcologicalAnimalImpact& impact) {
        if (!initialized_ || !valid_ || !std::isfinite(x) ||
            !std::isfinite(z))
            return 0.0f;
        int col = 0, row = 0;
        if (!cellCoords(x, z, col, row)) return 0.0f;
        const std::size_t cell = indexOf(col, row);
        const std::size_t sCount = speciesCount();
        auto finiteNonNeg = [](float v) {
            return std::isfinite(v) ? std::max(0.0f, v) : 0.0f;
        };
        float graze = finiteNonNeg(impact.grazeDemandKg);
        float browse = finiteNonNeg(impact.browseDemandKg);
        float consumed = 0.0f;
        auto takeBiomass = [&](float& available, float& demand,
                               float& removed) {
            if (!(demand > 0.0f) || !(available > 1.0e-5f)) return;
            const float take = std::min(available, demand);
            available = std::max(0.0f, available - take);
            demand = std::max(0.0f, demand - take);
            removed += take;
        };
        // Prefer grass/ground cohorts for grazing and shrub/tree foliage for
        // browsing; both are bounded by actual local living biomass.
        for (EcologicalCohort& c : state_.cohorts) {
            if (c.speciesIndex >= sCount || !speciesEnabled(c.speciesIndex) ||
                c.cellCol != col || c.cellRow != row || c.count == 0u ||
                !(c.totalBiomassKg > 1.0e-5f))
                continue;
            const EcosystemSpeciesProfile& p = profiles_[c.speciesIndex];
            float removed = 0.0f;
            if (isGroundSpecies(p) || p.vegetationLayer == VegetationLayer::Shrub) {
                float available = c.totalBiomassKg;
                takeBiomass(available, graze, removed);
                c.totalBiomassKg = available;
            }
            if (isWoodySpecies(p) || isTreeSpecies(p)) {
                float available = c.totalBiomassKg;
                takeBiomass(available, browse, removed);
                c.totalBiomassKg = available;
            }
            if (removed > 0.0f) {
                const float frac = clamp01(removed /
                    std::max(1.0e-5f, removed + c.totalBiomassKg));
                c.meanHeightMeters = std::max(
                    0.02f, c.meanHeightMeters * (1.0f - 0.35f * frac));
                c.meanCanopyRadiusMeters = std::max(
                    0.01f, c.meanCanopyRadiusMeters * (1.0f - 0.30f * frac));
                c.meanHealth = clamp01(c.meanHealth - 0.18f * frac);
                if (isGroundSpecies(p) && frac > 0.35f) {
                    const std::uint32_t lost = std::min(
                        c.count, static_cast<std::uint32_t>(
                            std::lround(static_cast<float>(c.count) *
                                        (frac - 0.25f) * 0.55f)));
                    c.count = std::max(0u, c.count - lost);
                }
                consumed += removed;
            }
        }
        // Trees/shrubs in detailed cells are individuals; browse/graze reduces
        // their biomass/health rather than deleting them immediately.
        for (EcologicalOrganism& o : state_.organisms) {
            if (o.speciesIndex >= sCount || !speciesEnabled(o.speciesIndex) ||
                o.dead)
                continue;
            int oc = 0, orow = 0;
            if (!cellCoords(o.position.x, o.position.y, oc, orow) ||
                oc != col || orow != row)
                continue;
            const EcosystemSpeciesProfile& p = profiles_[o.speciesIndex];
            float removed = 0.0f;
            if (isGroundSpecies(p)) {
                float available = o.biomassKg;
                takeBiomass(available, graze, removed);
                o.biomassKg = available;
            }
            if (isWoodySpecies(p) || isTreeSpecies(p)) {
                float available = o.biomassKg;
                takeBiomass(available, browse, removed);
                o.biomassKg = available;
            }
            if (removed > 0.0f) {
                const float frac = clamp01(removed /
                    std::max(1.0e-5f, removed + o.biomassKg));
                o.heightMeters = std::max(
                    0.02f, o.heightMeters * (1.0f - 0.30f * frac));
                o.canopyRadiusMeters = std::max(
                    0.01f, o.canopyRadiusMeters * (1.0f - 0.25f * frac));
                o.health = clamp01(o.health - 0.20f * frac);
                consumed += removed;
            }
        }
        if (consumed > 0.0f)
            state_.litterKg[cell] += consumed * 0.12f;
        const float litter = finiteNonNeg(impact.litterDepositKg);
        if (litter > 0.0f)
            state_.litterKg[cell] = clamp01(state_.litterKg[cell] + litter);
        const float nutrient = finiteNonNeg(impact.nutrientDepositKg);
        if (nutrient > 0.0f)
            state_.soilNutrient[cell] = clamp01(
                state_.soilNutrient[cell] + nutrient);
        const float seedDeposit = finiteNonNeg(impact.seedDepositAmount);
        if (seedDeposit > 0.0f) {
            int targetSpecies = impact.seedSpeciesIndex;
            if (targetSpecies < 0 || targetSpecies >= static_cast<int>(sCount) ||
                !speciesEnabled(static_cast<std::size_t>(targetSpecies))) {
                targetSpecies = -1;
                for (std::size_t s = 0; s < sCount; ++s) {
                    if (speciesEnabled(s)) {
                        targetSpecies = static_cast<int>(s);
                        break;
                    }
                }
            }
            if (targetSpecies >= 0) {
                float& bank = state_.seedBank[
                    speciesSlot(static_cast<std::size_t>(targetSpecies), cell)];
                bank = clamp01(bank + seedDeposit);
            }
        }
        const float poll = finiteNonNeg(impact.pollinationBoost);
        if (poll > 0.0f) {
            for (std::size_t s = 0; s < sCount; ++s) {
                if (!speciesEnabled(s)) continue;
                float& bank = state_.seedBank[speciesSlot(s, cell)];
                bank = clamp01(bank + poll * 0.04f);
            }
        }
        const float disturbance = clamp01(impact.soilDisturbance);
        if (disturbance > 0.0f) {
            state_.disturbanceHistory[cell] = std::max(
                state_.disturbanceHistory[cell], disturbance);
            state_.disturbanceAge[cell] = 0.0f;
        }
        if (consumed > 0.0f || litter > 0.0f || nutrient > 0.0f ||
            seedDeposit > 0.0f || poll > 0.0f || disturbance > 0.0f) {
            rebuildDerivedRegion(col - 1, row - 1, col + 1, row + 1);
            updateNicheGridRegion(state_.timeYears, col - 1, row - 1,
                                  col + 1, row + 1);
            state_.revision++;
            metricsCache_.clear();
        }
        return consumed;
    }

    void applyDisturbanceInternal(const EcologicalDisturbanceEvent& event) {
        if (!initialized_ || !valid_) return;
        const float intensity = clamp01(event.intensity);
        const float radius = std::max(1.0f, event.radiusMeters);
        const float cx = event.center.x;
        const float cz = event.center.y;
        const uint32_t seed = event.seed != 0u ? event.seed : config_.seed;
        std::size_t affectedOrganisms = 0;
        std::size_t affectedCohorts = 0;
        float killedBiomass = 0.0f;
        auto falloffAt = [&](float x, float z, int col, int row) {
            const float dist = std::sqrt((x - cx) * (x - cx) +
                                         (z - cz) * (z - cz));
            if (dist > radius) return 0.0f;
            const float spatial = 0.65f + 0.35f * hash01(seedFor(
                seed, col, row, static_cast<int>(event.type), 40, 0));
            return clamp01((1.0f - dist / radius) * spatial);
        };
        for (EcologicalOrganism& o : state_.organisms) {
            int col = 0, row = 0;
            if (!cellCoords(o.position.x, o.position.y, col, row)) continue;
            const float f = falloffAt(o.position.x, o.position.y, col, row);
            if (f <= 0.01f) continue;
            ++affectedOrganisms;
            const EcosystemSpeciesProfile& p = profiles_[o.speciesIndex];
            float killChance = 0.0f;
            switch (event.type) {
                case EcosystemDisturbanceType::Fire:
                    killChance = intensity * f * (0.28f + 0.72f *
                        (p.fireSensitivity * (1.0f - p.resproutProbability)));
                    break;
                case EcosystemDisturbanceType::Windthrow:
                    killChance = intensity * f * (0.25f + 0.75f *
                        p.windThrowRisk) *
                        (0.75f + 0.5f * env_[indexOf(col, row)].windExposure);
                    break;
                case EcosystemDisturbanceType::Drought:
                    killChance = intensity * f * (0.20f + 0.65f *
                        p.droughtSensitivity);
                    break;
                case EcosystemDisturbanceType::Mortality:
                default:
                    killChance = intensity * f * 0.55f;
                    break;
            }
            o.disturbanceImpact = std::max(o.disturbanceImpact, f * intensity);
            o.health = clamp01(o.health * (1.0f - 0.55f * f * intensity));
            o.totalStress = clamp01(o.totalStress + 0.35f * f * intensity);
            o.mortalityRisk = clamp01(o.mortalityRisk + killChance * 0.6f);
            const float roll = hash01(hashCombine(
                splitmix64(static_cast<std::uint64_t>(seed) ^ o.id),
                static_cast<std::uint64_t>(o.birthStep + 17u)));
            if (!o.dead && (roll < killChance || killChance > 0.88f)) {
                o.dead = true;
                o.deadAgeYears = 0.0f;
                o.deadwoodKg = o.biomassKg * 0.75f;
                o.health = 0.0f;
                const std::size_t cell = indexOf(col, row);
                state_.deadwoodKg[cell] += o.biomassKg * 0.25f;
                state_.litterKg[cell] += o.biomassKg * 0.08f;
                killedBiomass += o.biomassKg;
            }
        }
        for (EcologicalCohort& c : state_.cohorts) {
            if (c.cellCol < 0 || c.cellRow < 0 || c.cellCol >= cols_ ||
                c.cellRow >= rows_)
                continue;
            const float x = cellX(c.cellCol) + 0.5f * step_;
            const float z = cellZ(c.cellRow) + 0.5f * step_;
            const float f = falloffAt(x, z, c.cellCol, c.cellRow);
            if (f <= 0.01f) continue;
            ++affectedCohorts;
            const EcosystemSpeciesProfile& p = profiles_[c.speciesIndex];
            float killFraction = 0.0f;
            switch (event.type) {
                case EcosystemDisturbanceType::Fire:
                    killFraction = intensity * f * (0.30f + 0.65f *
                        p.fireSensitivity);
                    break;
                case EcosystemDisturbanceType::Windthrow:
                    killFraction = intensity * f * (0.15f + 0.65f *
                        p.windThrowRisk);
                    break;
                case EcosystemDisturbanceType::Drought:
                    killFraction = intensity * f * (0.20f + 0.60f *
                        p.droughtSensitivity);
                    break;
                default:
                    killFraction = intensity * f * 0.50f;
                    break;
            }
            killFraction = clamp01(killFraction) * 0.85f;
            c.disturbanceImpact = std::max(c.disturbanceImpact, f * intensity);
            c.meanHealth = clamp01(c.meanHealth * (1.0f - 0.5f * f * intensity));
            c.meanTotalStress =
                clamp01(c.meanTotalStress + 0.35f * f * intensity);
            if (c.count > 0u && killFraction > 0.0f) {
                const std::uint32_t killed = std::min(
                    c.count,
                    static_cast<std::uint32_t>(
                        std::lround(killFraction * static_cast<float>(c.count))));
                if (killed > 0u) {
                    const float fraction =
                        static_cast<float>(killed) /
                        static_cast<float>(c.count);
                    const float biomassKilled = c.totalBiomassKg * fraction;
                    c.count -= killed;
                    c.totalBiomassKg =
                        std::max(0.0f, c.totalBiomassKg - biomassKilled);
                    c.deadCount += killed;
                    c.deadBiomassKg += biomassKilled;
                    c.deadwoodKg += biomassKilled * 0.75f;
                    killedBiomass += biomassKilled;
                    const std::size_t cell = indexOf(c.cellCol, c.cellRow);
                    state_.litterKg[cell] += biomassKilled * 0.10f;
                    state_.deadwoodKg[cell] += biomassKilled * 0.25f;
                }
            }
            const std::size_t cell = indexOf(c.cellCol, c.cellRow);
            state_.disturbanceHistory[cell] =
                std::max(state_.disturbanceHistory[cell], intensity * f);
            state_.disturbanceAge[cell] = 0.0f;
            if (event.type == EcosystemDisturbanceType::Fire ||
                event.type == EcosystemDisturbanceType::Mortality) {
                // Fire/gap releases seed bank for early-successional recovery.
                for (std::size_t s = 0; s < speciesCount(); ++s) {
                    if (!speciesEnabled(s)) continue;
                    const std::size_t slot = speciesSlot(s, cell);
                    state_.seedBank[slot] = std::min(
                        12.0f, state_.seedBank[slot] +
                                   0.20f * intensity * f *
                                       (0.25f + profiles_[s].pioneerAffinity));
                }
            }
        }
        for (int col = 0; col < cols_; ++col) {
            for (int row = 0; row < rows_; ++row) {
                const float f = falloffAt(cellX(col) + 0.5f * step_,
                                          cellZ(row) + 0.5f * step_, col, row);
                if (f <= 0.01f) continue;
                const std::size_t cell = indexOf(col, row);
                state_.disturbanceHistory[cell] =
                    std::max(state_.disturbanceHistory[cell], f * intensity);
                state_.disturbanceAge[cell] = 0.0f;
            }
        }
        EcologicalDisturbanceRecord rec;
        rec.id = nextDisturbanceId();
        rec.type = static_cast<std::uint8_t>(event.type);
        rec.timeYears = static_cast<float>(state_.timeYears);
        rec.center = event.center;
        rec.radiusMeters = radius;
        rec.intensity = intensity;
        rec.affectedOrganisms = affectedOrganisms;
        rec.affectedCohorts = affectedCohorts;
        rec.killedBiomassKg = killedBiomass;
        state_.disturbanceRecords.push_back(rec);
        if (state_.disturbanceRecords.size() > kMaxDisturbanceRecords)
            state_.disturbanceRecords.erase(
                state_.disturbanceRecords.begin());
        state_.revision++;
        rebuildDerived();
        metricsCache_.clear();
    }
    std::uint32_t nextDisturbanceId() { return state_.nextDisturbanceId++; }

    std::uint64_t hashOrg(const EcologicalOrganism& o, int step,
                          int subsystem) const {
        return hashCombine(
            hashCombine(splitmix64(static_cast<std::uint64_t>(config_.seed) ^
                                   o.id),
                        static_cast<std::uint64_t>(step + 1)),
            static_cast<std::uint64_t>(subsystem + 1));
    }
    std::uint64_t hashCohort(const EcologicalCohort& c, int step,
                             int subsystem) const {
        return hashCombine(
            hashCombine(splitmix64(static_cast<std::uint64_t>(config_.seed) ^
                                   c.id),
                        static_cast<std::uint64_t>(step + 1)),
            static_cast<std::uint64_t>(subsystem + 1));
    }

    bool runStepImpl(int stepNumber) {
        if (!initialized_ || !valid_) return false;
        const double processDt =
            stepYears_ * static_cast<double>(config_.simulationSpeed);
        const float dt = static_cast<float>(processDt);
        state_.timeYears = static_cast<double>(stepNumber) * stepYears_;
        if (config_.autoDisturbance && !state_.autoDisturbanceApplied &&
            config_.disturbanceIntensity > 0.0f &&
            config_.disturbanceType != EcosystemDisturbanceType::None) {
            const double triggerYear =
                static_cast<double>(config_.simulationYears) *
                static_cast<double>(config_.disturbanceYearFraction);
            if (state_.timeYears + 1.0e-9 >= triggerYear) {
                EcologicalDisturbanceEvent ev;
                ev.id = state_.nextDisturbanceId++;
                ev.type = config_.disturbanceType;
                ev.center = glm::vec2(
                    0.5f * (bounds_.getMin().x + bounds_.getMax().x),
                    0.5f * (bounds_.getMin().z + bounds_.getMax().z));
                ev.radiusMeters = 0.42f * std::max(
                    bounds_.getMax().x - bounds_.getMin().x,
                    bounds_.getMax().z - bounds_.getMin().z);
                ev.intensity = config_.disturbanceIntensity;
                ev.seed = config_.seed ^ 0xD157u;
                state_.autoDisturbanceApplied = true;
                applyDisturbanceInternal(ev);
            }
        }
        if (config_.autoDisturbance && !state_.autoDisturbanceApplied &&
            config_.disturbanceIntensity > 0.0f &&
            stepNumber == totalSteps_ &&
            config_.disturbanceType != EcosystemDisturbanceType::None) {
            EcologicalDisturbanceEvent ev;
            ev.id = state_.nextDisturbanceId++;
            ev.type = config_.disturbanceType;
            ev.center = glm::vec2(
                0.5f * (bounds_.getMin().x + bounds_.getMax().x),
                0.5f * (bounds_.getMin().z + bounds_.getMax().z));
            ev.radiusMeters = 0.42f * std::max(
                bounds_.getMax().x - bounds_.getMin().x,
                bounds_.getMax().z - bounds_.getMin().z);
            ev.intensity = config_.disturbanceIntensity;
            ev.seed = config_.seed ^ 0xD157u;
            state_.autoDisturbanceApplied = true;
            applyDisturbanceInternal(ev);
        }
        // Ensure derived arrays reflect any disturbance/growth from previous step.
        rebuildDerived();
        updateNicheGrid(state_.timeYears - 0.5 * stepYears_);
        std::fill(cellSoilUptake_.begin(), cellSoilUptake_.end(), 0.0f);
        const std::size_t n = cellCount();
        const std::size_t sCount = speciesCount();
        const float seasonT = seasonAt(state_.timeYears - 0.5 * stepYears_);
        // Distant Statistical cells use a deterministic two-step macro cadence
        // (aggregate cohorts only) while detailed/cohort cells advance every
        // step. This is the accelerated unloaded-region update path; state is
        // still preserved exactly across representation transitions.
        const bool statisticalMacroStep = (stepNumber % 2) == 1;

        // ── Individuals (trees/shrubs in detailed cells) ────────────────
        std::vector<EcologicalOrganism> keptOrganisms;
        keptOrganisms.reserve(state_.organisms.size());
        for (EcologicalOrganism& o : state_.organisms) {
            if (o.speciesIndex >= sCount) continue;
            int col = 0, row = 0;
            if (!cellCoords(o.position.x, o.position.y, col, row)) continue;
            const std::size_t cell = indexOf(col, row);
            const EcosystemSpeciesProfile& p = profiles_[o.speciesIndex];
            if (o.dead) {
                o.deadAgeYears += dt;
                const float decay = 1.0f - std::exp(
                    -std::max(0.001f, p.decompositionRate) *
                    std::max(0.05f, config_.decompositionRate) * dt * 0.55f);
                const float lost = o.deadwoodKg * decay;
                o.deadwoodKg = std::max(0.0f, o.deadwoodKg - lost);
                if (config_.recycleNutrients) {
                    state_.litterKg[cell] += lost * 0.72f;
                    state_.soilNutrient[cell] = clamp01(
                        state_.soilNutrient[cell] + lost * 0.006f);
                }
                if (o.deadAgeYears < 40.0f && o.deadwoodKg > 0.02f)
                    keptOrganisms.push_back(o);
                continue;
            }
            const float temp = effectiveTemperature(cell, state_.timeYears,
                                                    seasonT);
            const float moisture = effectiveMoisture(cell, seasonT);
            const float fertility = effectiveFertility(cell);
            const float light = cellUnderstoryLight_.empty()
                ? 1.0f : cellUnderstoryLight_[cell];
            const StressBreakdown stress = computeStress(
                p, cell, temp, moisture, fertility, light, seasonT);
            const float niche = niche_.empty()
                ? 0.0f : niche_[speciesSlot(o.speciesIndex, cell)];
            const float growthSeason = seasonalGrowthFactor(p, seasonT);
            o.ageYears += dt;
            const float targetHealth = clamp01(1.0f - 0.90f * stress.total);
            const float healthAlpha = clamp01(dt * 0.35f * config_.climateResponse);
            o.health = clamp01(o.health + (targetHealth - o.health) * healthAlpha);
            const float maxHeight = p.matureHeightMeters *
                (0.52f + 0.48f * std::sqrt(std::max(0.0f, niche)));
            const float h = std::clamp(o.heightMeters, 0.02f, maxHeight);
            const float relative = clamp01(h / std::max(maxHeight, 0.05f));
            const float growthLimit =
                std::pow(std::max(0.0f, 1.0f - relative),
                         std::max(0.25f, p.heightGrowthExponent));
            const float growth = p.growthRate * config_.growthRate *
                                 growthSeason * std::max(0.0f, niche) *
                                 (0.35f + 0.65f * o.health) *
                                 (1.0f - 0.55f * stress.competition) *
                                 (1.0f - 0.70f * stress.water) *
                                 (1.0f - 0.55f * stress.nutrient) *
                                 growthLimit * dt * 0.095f *
                                 std::max(0.05f, maxHeight);
            o.heightMeters = std::clamp(o.heightMeters + std::max(0.0f, growth),
                                        0.02f, maxHeight);
            o.biomassKg = allometricBiomassKg(p, o.heightMeters);
            o.canopyRadiusMeters =
                allometricCanopyRadius(p, o.heightMeters, o.health);
            o.waterStress = stress.water;
            o.nutrientStress = stress.nutrient;
            o.temperatureStress = stress.temperature;
            o.competitionStress = stress.competition;
            o.floodStress = stress.flood;
            o.totalStress = stress.total;
            o.growthPotential = clamp01(std::max(0.0f, growth) /
                                        std::max(0.01f, maxHeight));
            o.reproductiveMaturity = smoothstep(
                p.maturityAgeYears * 0.60f, p.maturityAgeYears, o.ageYears) *
                clamp01(o.health);
            o.disturbanceImpact = std::max(
                0.0f, o.disturbanceImpact - dt * 0.04f);
            cellSoilUptake_[cell] +=
                clamp01(std::max(0.0f, growth) * p.nutrientRequirement *
                        0.015f * static_cast<float>(o.speciesIndex + 1u) /
                        static_cast<float>(sCount + 1u));
            const float ageRisk = p.baseMortalityRate * dt *
                (0.55f + 2.6f * clamp01(o.ageYears / std::max(p.maxAgeYears, 1.0f)));
            const float stressRisk =
                smoothstep(p.stressMortalityThreshold * 0.55f,
                           p.stressMortalityThreshold, stress.total) *
                (0.20f + 1.8f * stress.total) * dt * 0.30f;
            const float mortality = clamp01(
                ageRisk + stressRisk +
                std::max(0.0f, stress.total - 0.92f) * dt * 0.5f);
            o.mortalityRisk = mortality;
            const float roll = hash01(hashOrg(o, stepNumber, 60));
            if (roll < mortality ||
                (stress.total > 0.96f && o.ageYears > p.maxAgeYears * 1.1f)) {
                o.dead = true;
                o.deadAgeYears = 0.0f;
                o.health = 0.0f;
                o.deadwoodKg = o.biomassKg * 0.75f;
                state_.deadwoodKg[cell] += o.biomassKg * 0.25f;
                state_.litterKg[cell] += o.biomassKg * 0.08f;
                keptOrganisms.push_back(o);
                continue;
            }
            if (o.reproductiveMaturity > 0.18f && o.health > 0.12f) {
                const float seedAmount =
                    p.seedProduction * config_.regenerationIntensity *
                    o.reproductiveMaturity * o.health * growthSeason *
                    dt * 0.12f *
                    pollinationFactorFor(o.speciesIndex, cell, p);
                if (seedAmount > 0.0f)
                    disperseSeeds(o.speciesIndex, col, row, seedAmount,
                                  stepNumber, o.id);
            }
            keptOrganisms.push_back(o);
        }
        state_.organisms.swap(keptOrganisms);

        // ── Cohorts (ground cover and distant cells) ────────────────────
        std::vector<EcologicalCohort> keptCohorts;
        keptCohorts.reserve(state_.cohorts.size());
        for (EcologicalCohort& c : state_.cohorts) {
            if (c.speciesIndex >= sCount || c.cellCol < 0 ||
                c.cellRow < 0 || c.cellCol >= cols_ || c.cellRow >= rows_)
                continue;
            const std::size_t cell = indexOf(c.cellCol, c.cellRow);
            const EcosystemSpeciesProfile& p = profiles_[c.speciesIndex];
            const bool statistical =
                state_.representation[cell] ==
                static_cast<std::uint8_t>(EcologicalRepresentation::Statistical);
            if (statistical && !statisticalMacroStep) {
                if (c.count > 0u || c.deadCount > 0u || c.deadwoodKg > 0.0f)
                    keptCohorts.push_back(c);
                continue;
            }
            const float cohortDt = statistical ? dt * 2.0f : dt;
            if (c.deadBiomassKg > 0.0f || c.deadwoodKg > 0.0f) {
                c.deadAgeYears += cohortDt;
                const float decay = 1.0f - std::exp(
                    -std::max(0.001f, p.decompositionRate) *
                    std::max(0.05f, config_.decompositionRate) * cohortDt * 0.50f);
                const float lost = c.deadwoodKg * decay;
                c.deadwoodKg = std::max(0.0f, c.deadwoodKg - lost);
                c.deadBiomassKg = std::max(0.0f, c.deadBiomassKg - lost);
                if (config_.recycleNutrients) {
                    state_.litterKg[cell] += lost * 0.72f;
                    state_.soilNutrient[cell] = clamp01(
                        state_.soilNutrient[cell] + lost * 0.006f);
                }
            }
            if (c.count == 0u) {
                if (c.deadCount > 0u && c.deadwoodKg > 0.02f &&
                    c.deadAgeYears < 40.0f)
                    keptCohorts.push_back(c);
                continue;
            }
            const float temp = effectiveTemperature(cell, state_.timeYears,
                                                    seasonT);
            const float moisture = effectiveMoisture(cell, seasonT);
            const float fertility = effectiveFertility(cell);
            const float light = cellUnderstoryLight_.empty()
                ? 1.0f : cellUnderstoryLight_[cell];
            const StressBreakdown stress = computeStress(
                p, cell, temp, moisture, fertility, light, seasonT);
            const float niche = niche_.empty()
                ? 0.0f : niche_[speciesSlot(c.speciesIndex, cell)];
            const float growthSeason = seasonalGrowthFactor(p, seasonT);
            const float targetHealth = clamp01(1.0f - 0.90f * stress.total);
            const float healthAlpha = clamp01(cohortDt * 0.35f * config_.climateResponse);
            c.meanHealth = clamp01(c.meanHealth +
                                   (targetHealth - c.meanHealth) * healthAlpha);
            c.meanAgeYears += cohortDt;
            const float maxHeight = p.matureHeightMeters *
                (0.52f + 0.48f * std::sqrt(std::max(0.0f, niche)));
            const float h = std::clamp(c.meanHeightMeters, 0.02f, maxHeight);
            const float relative = clamp01(h / std::max(maxHeight, 0.05f));
            const float growthLimit =
                std::pow(std::max(0.0f, 1.0f - relative),
                         std::max(0.25f, p.heightGrowthExponent));
            const float growth = p.growthRate * config_.growthRate *
                                 growthSeason * std::max(0.0f, niche) *
                                 (0.35f + 0.65f * c.meanHealth) *
                                 (1.0f - 0.55f * stress.competition) *
                                 (1.0f - 0.70f * stress.water) *
                                 (1.0f - 0.55f * stress.nutrient) *
                                 growthLimit * cohortDt * 0.095f *
                                 std::max(0.05f, maxHeight);
            c.meanHeightMeters = std::clamp(c.meanHeightMeters +
                                                std::max(0.0f, growth),
                                            0.02f, maxHeight);
            c.meanCanopyRadiusMeters = allometricCanopyRadius(
                p, c.meanHeightMeters, c.meanHealth);
            c.totalBiomassKg = allometricBiomassKg(p, c.meanHeightMeters) *
                               static_cast<float>(c.count);
            c.meanWaterStress = stress.water;
            c.meanNutrientStress = stress.nutrient;
            c.meanTemperatureStress = stress.temperature;
            c.meanCompetitionStress = stress.competition;
            c.meanFloodStress = stress.flood;
            c.meanTotalStress = stress.total;
            c.meanGrowthPotential = clamp01(std::max(0.0f, growth) /
                                            std::max(0.01f, maxHeight));
            c.meanReproductiveMaturity = smoothstep(
                p.maturityAgeYears * 0.60f, p.maturityAgeYears,
                c.meanAgeYears) * clamp01(c.meanHealth);
            c.disturbanceImpact = std::max(
                0.0f, c.disturbanceImpact - cohortDt * 0.04f);
            const float ageRisk = p.baseMortalityRate * cohortDt *
                (0.55f + 2.6f * clamp01(c.meanAgeYears /
                                        std::max(p.maxAgeYears, 1.0f)));
            const float stressRisk =
                smoothstep(p.stressMortalityThreshold * 0.55f,
                           p.stressMortalityThreshold, stress.total) *
                (0.20f + 1.8f * stress.total) * cohortDt * 0.30f;
            c.mortalityRisk = clamp01(ageRisk + stressRisk);
            if (c.mortalityRisk > 0.0f && c.count > 0u) {
                const std::uint32_t killed = std::min(
                    c.count,
                    static_cast<std::uint32_t>(std::lround(
                        c.mortalityRisk * static_cast<float>(c.count))));
                if (killed > 0u) {
                    const float fraction = static_cast<float>(killed) /
                                           static_cast<float>(c.count);
                    const float biomassKilled = c.totalBiomassKg * fraction;
                    c.count -= killed;
                    c.totalBiomassKg =
                        std::max(0.0f, c.totalBiomassKg - biomassKilled);
                    c.deadCount += killed;
                    c.deadBiomassKg += biomassKilled;
                    c.deadwoodKg += biomassKilled * 0.75f;
                    state_.deadwoodKg[cell] += biomassKilled * 0.25f;
                    state_.litterKg[cell] += biomassKilled * 0.08f;
                }
            }
            if (c.count > 0u && c.meanReproductiveMaturity > 0.18f &&
                c.meanHealth > 0.12f) {
                const float amount = p.seedProduction *
                    config_.regenerationIntensity *
                    c.meanReproductiveMaturity * c.meanHealth *
                    growthSeason * cohortDt * 0.06f *
                    std::min(20.0f, static_cast<float>(c.count) * 0.25f) *
                    pollinationFactorFor(c.speciesIndex, cell, p);
                if (amount > 0.0f)
                    disperseSeeds(c.speciesIndex, c.cellCol, c.cellRow, amount,
                                  stepNumber, c.id);
            }
            cellSoilUptake_[cell] +=
                clamp01(std::max(0.0f, growth) * p.nutrientRequirement *
                        0.015f);
            keptCohorts.push_back(c);
        }
        state_.cohorts.swap(keptCohorts);

        // ── Germination / establishment from seed bank ──────────────────
        std::vector<EcologicalOrganism> newOrganisms;
        struct CohortAdd {
            int col = 0;
            int row = 0;
            std::size_t species = 0;
            std::uint32_t count = 0;
            float height = 0.0f;
            float health = 1.0f;
        };
        std::vector<CohortAdd> cohortAdds;
        const std::size_t organismCap = static_cast<std::size_t>(
            std::max(64, config_.maxOrganisms));
        const std::size_t cohortCap = static_cast<std::size_t>(
            std::max(64, config_.maxCohorts));
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t cell = indexOf(col, row);
                const std::size_t representation = state_.representation[cell];
                if (representation == static_cast<std::size_t>(
                        EcologicalRepresentation::Statistical) &&
                    !statisticalMacroStep)
                    continue;
                const float germDt =
                    representation == static_cast<std::size_t>(
                        EcologicalRepresentation::Statistical)
                        ? dt * 2.0f : dt;
                for (std::size_t s = 0; s < sCount; ++s) {
                    if (!speciesEnabled(s)) continue;
                    const std::size_t slot = speciesSlot(s, cell);
                    float& seeds = state_.seedBank[slot];
                    if (seeds <= 0.015f) {
                        seeds = 0.0f;
                        continue;
                    }
                    const EcosystemSpeciesProfile& p = profiles_[s];
                    const float niche = niche_[slot];
                    if (niche <= 0.04f) continue;
                    const float temp = effectiveTemperature(cell, state_.timeYears,
                                                            seasonT);
                    const float moisture = effectiveMoisture(cell, seasonT);
                    if (moisture < p.germinationMinMoisture ||
                        temp < p.germinationMinTemperatureC ||
                        temp > p.germinationMaxTemperatureC)
                        continue;
                    const float fertility = effectiveFertility(cell);
                    const float light = cellUnderstoryLight_[cell];
                    const float lightFactor =
                        std::clamp(light * (1.0f - p.shadeTolerance) +
                                       p.shadeTolerance * 0.85f,
                                   0.12f, 1.0f);
                    const float gap = clamp01(1.0f - cellCanopy_[cell] * 0.85f);
                    const float habitat = clamp01(
                        0.45f * fertility + 0.25f * cellCanopy_[cell] +
                        0.20f * cellShrub_[cell] + 0.10f * cellGround_[cell]);
                    const float pioneerClimax =
                        p.pioneerAffinity * (0.55f + 0.45f * gap) +
                        p.climaxAffinity * (0.25f + 0.75f * habitat);
                    const float crowding = clamp01(
                        0.55f * localCrowd_[cell] + 0.45f * localRoot_[cell]);
                    const float disturbance = cell <
                            state_.disturbanceHistory.size()
                        ? state_.disturbanceHistory[cell] : 0.0f;
                    const float disturbanceBoost =
                        1.0f + 0.45f * disturbance *
                                   (0.40f + p.pioneerAffinity);
                    const float germ = config_.regenerationIntensity *
                        p.establishmentProbability * p.regenerationRate *
                        niche * lightFactor * (0.35f + 0.65f * pioneerClimax) *
                        disturbanceBoost *
                        (1.0f - 0.70f * crowding * config_.environmentalStress) *
                        germDt * 0.06f;
                    if (!(germ > 1.0e-5f)) continue;
                    const float consumed = clamp01(germ);
                    const float recruitPotential = seeds * consumed;
                    seeds = std::max(0.0f, seeds - seeds * consumed * 0.92f);
                    const std::uint64_t h = seedFor(
                        config_.seed, col, row, static_cast<int>(s), 70,
                        stepNumber);
                    float recruitF = recruitPotential * 4.0f;
                    if (recruitF < 0.02f && hash01(h) > recruitF) continue;
                    const std::uint32_t recruits = std::max(
                        1u, static_cast<std::uint32_t>(
                            std::min(4.0f, std::floor(recruitF) +
                                (hash01(hashCombine(h, 0x51A7u)) <
                                         (recruitF - std::floor(recruitF))
                                     ? 1.0f : 0.0f))));
                    const float age = 0.0f;
                    const float height = std::max(
                        0.03f, allometricHeightFromAge(p, 0.02f) *
                                   (0.65f + 0.35f * hash01(hashCombine(
                                       h, 0xBEEFu))));
                    const float health = 0.55f + 0.25f * niche;
                    if (isIndividualLayer(p) &&
                        representation == static_cast<std::size_t>(
                            EcologicalRepresentation::Detailed) &&
                        state_.organisms.size() + newOrganisms.size() <
                            organismCap) {
                        for (std::uint32_t k = 0; k < recruits; ++k) {
                            const std::uint64_t hk = hashCombine(
                                h, static_cast<std::uint64_t>(k + 1));
                            EcologicalOrganism o;
                            o.id = state_.nextOrganismId++;
                            o.speciesIndex = static_cast<std::uint32_t>(s);
                            o.position = glm::vec2(
                                std::clamp(cellX(col) +
                                    (hash01(hk) * 0.8f + 0.1f) * step_,
                                    bounds_.getMin().x + 0.1f,
                                    bounds_.getMax().x - 0.1f),
                                std::clamp(cellZ(row) +
                                    (hash01(hashCombine(hk, 0x77u)) * 0.8f +
                                     0.1f) * step_,
                                    bounds_.getMin().z + 0.1f,
                                    bounds_.getMax().z - 0.1f));
                            o.elevationMeters = env_[cell].elevationMeters;
                            o.ageYears = age;
                            o.heightMeters = height;
                            o.biomassKg = allometricBiomassKg(p, height);
                            o.canopyRadiusMeters = allometricCanopyRadius(
                                p, height, health);
                            o.health = health;
                            o.reproductiveMaturity = 0.0f;
                            o.totalStress = 1.0f - health;
                            o.birthStep =
                                static_cast<std::uint64_t>(stepNumber);
                            newOrganisms.push_back(o);
                        }
                    } else if (state_.cohorts.size() + cohortAdds.size() <
                               cohortCap) {
                        CohortAdd add;
                        add.col = col;
                        add.row = row;
                        add.species = s;
                        add.count = recruits;
                        add.height = height;
                        add.health = health;
                        cohortAdds.push_back(add);
                    }
                }
            }
        }
        if (!newOrganisms.empty())
            state_.organisms.insert(state_.organisms.end(),
                                    newOrganisms.begin(), newOrganisms.end());
        for (const CohortAdd& add : cohortAdds)
            addCohortRecord(add.col, add.row, add.species, add.count, 0.0f,
                            add.height,
                            allometricCanopyRadius(profiles_[add.species],
                                                   add.height, add.health),
                            add.health, 1.0f - add.health);

        // ── Decomposition pools, uptake, recovery, disturbance aging ────
        for (std::size_t cell = 0; cell < n; ++cell) {
            const bool statistical =
                state_.representation[cell] ==
                static_cast<std::uint8_t>(EcologicalRepresentation::Statistical);
            if (statistical && !statisticalMacroStep) continue;
            const float cellDt = statistical ? dt * 2.0f : dt;
            const float litterDecay = 1.0f - std::exp(
                -0.16f * std::max(0.05f, config_.decompositionRate) * cellDt);
            const float woodDecay = 1.0f - std::exp(
                -0.025f * std::max(0.05f, config_.decompositionRate) * cellDt);
            const float litterLost = state_.litterKg[cell] * litterDecay;
            const float woodLost = state_.deadwoodKg[cell] * woodDecay;
            state_.litterKg[cell] =
                std::max(0.0f, state_.litterKg[cell] - litterLost);
            state_.deadwoodKg[cell] =
                std::max(0.0f, state_.deadwoodKg[cell] - woodLost);
            for (std::size_t s = 0; s < sCount; ++s) {
                const std::size_t slot = speciesSlot(s, cell);
                state_.pollinationService[slot] *= std::exp(-cellDt / 0.20f);
            }
            if (config_.recycleNutrients) {
                state_.soilNutrient[cell] = clamp01(
                    state_.soilNutrient[cell] +
                    (litterLost * 0.012f + woodLost * 0.006f) -
                    cellSoilUptake_[cell] * 0.015f);
            } else {
                state_.soilNutrient[cell] = clamp01(
                    state_.soilNutrient[cell] -
                    cellSoilUptake_[cell] * 0.015f);
            }
            if (config_.initialCondition !=
                    EcologicalInitialCondition::MatureForest &&
                cellLitter_[cell] < 30.0f) {
                // Bounded leaf turnover from living biomass; deterministic
                // and independent of renderer state.
                const float turnover = cellBiomass_[cell] * 0.004f * cellDt;
                state_.litterKg[cell] += turnover;
                if (config_.recycleNutrients)
                    state_.soilNutrient[cell] = clamp01(
                        state_.soilNutrient[cell] - turnover * 0.002f);
            }
            if (state_.disturbanceHistory[cell] > 0.0f) {
                state_.disturbanceAge[cell] += cellDt;
                state_.disturbanceHistory[cell] = clamp01(
                    state_.disturbanceHistory[cell] *
                    std::exp(-cellDt / 45.0f));
            }
        }
        state_.stepsCompleted = stepNumber;
        state_.revision++;
        rebuildDerived();
        metricsCache_.clear();
        return true;
    }

    void captureInitial() { initialState_ = state_; }

    bool writeJson(std::string& out) const {
        geojson::Value root;
        root.type = geojson::Value::Type::Object;
        setNumber(root, "version", 1.0);
        geojson::Value worldIdValue;
        worldIdValue.type = geojson::Value::Type::String;
        worldIdValue.string = worldId_;
        documentJsonSetMember(root, "worldId", std::move(worldIdValue));
        geojson::Value regionIdValue;
        regionIdValue.type = geojson::Value::Type::String;
        regionIdValue.string = worldId_ + ":g" + std::to_string(cols_) + "x" +
                               std::to_string(rows_);
        documentJsonSetMember(root, "regionId", std::move(regionIdValue));
        geojson::Value speciesIds;
        speciesIds.type = geojson::Value::Type::Array;
        for (const EcosystemSpeciesProfile& profile : profiles_) {
            geojson::Value id;
            id.type = geojson::Value::Type::String;
            id.string = profile.id;
            speciesIds.array.push_back(std::move(id));
        }
        documentJsonSetMember(root, "speciesIds", std::move(speciesIds));
        documentJsonSetMember(root, "config", config_.toJson());
        geojson::Value bounds;
        bounds.type = geojson::Value::Type::Object;
        setNumber(bounds, "minX", bounds_.getMin().x);
        setNumber(bounds, "minY", bounds_.getMin().y);
        setNumber(bounds, "minZ", bounds_.getMin().z);
        setNumber(bounds, "maxX", bounds_.getMax().x);
        setNumber(bounds, "maxY", bounds_.getMax().y);
        setNumber(bounds, "maxZ", bounds_.getMax().z);
        documentJsonSetMember(root, "bounds", std::move(bounds));
        setNumber(root, "waterLevel", waterLevel_);
        setNumber(root, "step", step_);
        setNumber(root, "cols", cols_);
        setNumber(root, "rows", rows_);
        setNumber(root, "timeYears", state_.timeYears);
        setNumber(root, "stepsCompleted", state_.stepsCompleted);
        setNumber(root, "totalSteps", state_.totalSteps);
        setNumber(root, "nextOrganismId", state_.nextOrganismId);
        setNumber(root, "nextCohortId", state_.nextCohortId);
        setNumber(root, "nextDisturbanceId", state_.nextDisturbanceId);
        setNumber(root, "revision", static_cast<double>(state_.revision));
        setBool(root, "autoDisturbanceApplied",
                state_.autoDisturbanceApplied);
        setNumber(root, "climateTemperatureOffsetC",
                  state_.climateTemperatureOffsetC);
        setNumber(root, "climatePrecipitationScale",
                  state_.climatePrecipitationScale);
        setNumber(root, "climateMoistureScale", state_.climateMoistureScale);
        setNumber(root, "climateDroughtStress", state_.climateDroughtStress);
        geojson::Value orgs;
        orgs.type = geojson::Value::Type::Array;
        for (const EcologicalOrganism& o : state_.organisms) {
            geojson::Value v;
            v.type = geojson::Value::Type::Object;
            setNumber(v, "id", static_cast<double>(o.id));
            setNumber(v, "species", o.speciesIndex);
            setNumber(v, "x", o.position.x);
            setNumber(v, "z", o.position.y);
            setNumber(v, "elevation", o.elevationMeters);
            setNumber(v, "age", o.ageYears);
            setNumber(v, "height", o.heightMeters);
            setNumber(v, "canopyRadius", o.canopyRadiusMeters);
            setNumber(v, "biomass", o.biomassKg);
            setNumber(v, "health", o.health);
            setNumber(v, "growthPotential", o.growthPotential);
            setNumber(v, "reproductiveMaturity", o.reproductiveMaturity);
            setNumber(v, "waterStress", o.waterStress);
            setNumber(v, "nutrientStress", o.nutrientStress);
            setNumber(v, "temperatureStress", o.temperatureStress);
            setNumber(v, "competitionStress", o.competitionStress);
            setNumber(v, "floodStress", o.floodStress);
            setNumber(v, "totalStress", o.totalStress);
            setNumber(v, "mortalityRisk", o.mortalityRisk);
            setNumber(v, "disturbanceImpact", o.disturbanceImpact);
            setBool(v, "dead", o.dead);
            setNumber(v, "deadAge", o.deadAgeYears);
            setNumber(v, "deadwood", o.deadwoodKg);
            setNumber(v, "birthStep", static_cast<double>(o.birthStep));
            orgs.array.push_back(std::move(v));
        }
        documentJsonSetMember(root, "organisms", std::move(orgs));
        geojson::Value cohorts;
        cohorts.type = geojson::Value::Type::Array;
        for (const EcologicalCohort& c : state_.cohorts) {
            geojson::Value v;
            v.type = geojson::Value::Type::Object;
            setNumber(v, "id", static_cast<double>(c.id));
            setNumber(v, "species", c.speciesIndex);
            setNumber(v, "col", c.cellCol);
            setNumber(v, "row", c.cellRow);
            setNumber(v, "count", c.count);
            setNumber(v, "deadCount", c.deadCount);
            setNumber(v, "meanAge", c.meanAgeYears);
            setNumber(v, "ageSpread", c.ageSpreadYears);
            setNumber(v, "meanHeight", c.meanHeightMeters);
            setNumber(v, "heightSpread", c.heightSpreadMeters);
            setNumber(v, "meanCanopy", c.meanCanopyRadiusMeters);
            setNumber(v, "totalBiomass", c.totalBiomassKg);
            setNumber(v, "deadBiomass", c.deadBiomassKg);
            setNumber(v, "meanHealth", c.meanHealth);
            setNumber(v, "meanGrowth", c.meanGrowthPotential);
            setNumber(v, "meanReproductive", c.meanReproductiveMaturity);
            setNumber(v, "meanWaterStress", c.meanWaterStress);
            setNumber(v, "meanNutrientStress", c.meanNutrientStress);
            setNumber(v, "meanTemperatureStress", c.meanTemperatureStress);
            setNumber(v, "meanCompetitionStress", c.meanCompetitionStress);
            setNumber(v, "meanFloodStress", c.meanFloodStress);
            setNumber(v, "meanTotalStress", c.meanTotalStress);
            setNumber(v, "mortalityRisk", c.mortalityRisk);
            setNumber(v, "disturbanceImpact", c.disturbanceImpact);
            setNumber(v, "deadAge", c.deadAgeYears);
            setNumber(v, "deadwood", c.deadwoodKg);
            setNumber(v, "birthStep", static_cast<double>(c.birthStep));
            cohorts.array.push_back(std::move(v));
        }
        documentJsonSetMember(root, "cohorts", std::move(cohorts));
        setNumberArray(root, "seedBank", state_.seedBank);
        setNumberArray(root, "pollinationService", state_.pollinationService);
        setNumberArray(root, "litterKg", state_.litterKg);
        setNumberArray(root, "deadwoodKg", state_.deadwoodKg);
        setNumberArray(root, "soilNutrient", state_.soilNutrient);
        setNumberArray(root, "soilOrganicCarbonKg",
                       state_.soilOrganicCarbonKg);
        setNumberArray(root, "disturbanceHistory",
                       state_.disturbanceHistory);
        setNumberArray(root, "disturbanceAge", state_.disturbanceAge);
        geojson::Value rep;
        rep.type = geojson::Value::Type::Array;
        for (std::uint8_t r : state_.representation)
            rep.array.push_back(numberValue(r));
        documentJsonSetMember(root, "representation", std::move(rep));
        geojson::Value dist;
        dist.type = geojson::Value::Type::Array;
        for (const EcologicalDisturbanceRecord& r :
             state_.disturbanceRecords) {
            geojson::Value v;
            v.type = geojson::Value::Type::Object;
            setNumber(v, "id", r.id);
            setNumber(v, "type", r.type);
            setNumber(v, "time", r.timeYears);
            setNumber(v, "cx", r.center.x);
            setNumber(v, "cz", r.center.y);
            setNumber(v, "radius", r.radiusMeters);
            setNumber(v, "intensity", r.intensity);
            setNumber(v, "affectedOrganisms",
                      static_cast<double>(r.affectedOrganisms));
            setNumber(v, "affectedCohorts",
                      static_cast<double>(r.affectedCohorts));
            setNumber(v, "killedBiomass", r.killedBiomassKg);
            dist.array.push_back(std::move(v));
        }
        documentJsonSetMember(root, "disturbances", std::move(dist));
        out = documentJsonString(root);
        return true;
    }

    bool readJson(const std::string& json,
                  std::shared_ptr<const EnvironmentalField> environment,
                  const SurfaceFormationField* surfaceFormation,
                  const EcosystemField* ecosystem, bool keepCheckpoints) {
        geojson::Value root;
        std::string error;
        if (!geojson::parse(json, root, error) || !root.isObject()) {
            lastError_ = "ecological serialization parse failed: " + error;
            return false;
        }
        double version = 0.0;
        if (!documentJsonReadNumber(root, "version", version) ||
            version != 1.0) {
            lastError_ = "unsupported ecological serialization version";
            return false;
        }
        if (!environment || !environment->valid()) {
            lastError_ = "ecological restore requires valid environmental field";
            return false;
        }
        EcologicalEvolutionConfig config;
        if (const geojson::Value* cfg = root.find("config");
            cfg && cfg->isObject())
            config.fromJson(*cfg);
        else {
            lastError_ = "ecological restore missing config";
            return false;
        }
        if (!config.enabled) {
            lastError_ = "ecological restore config disabled";
            return false;
        }
        const glm::vec3 mn = environment->bounds().getMin();
        const glm::vec3 mx = environment->bounds().getMax();
        const float step = config.resolutionMeters;
        const int cols = std::max(2, static_cast<int>(
            std::ceil((mx.x - mn.x) / step)) + 1);
        const int rows = std::max(2, static_cast<int>(
            std::ceil((mx.z - mn.z) / step)) + 1);
        const std::string expectedWorldId = makeEcologicalWorldId(
            config.seed, environment->bounds(), step, cols, rows);
        std::string storedWorldId;
        if (!documentJsonReadString(root, "worldId", storedWorldId) ||
            storedWorldId != expectedWorldId) {
            lastError_ = "ecological restore world identity mismatch";
            return false;
        }
        std::string storedRegionId;
        const std::string expectedRegionId =
            expectedWorldId + ":g" + std::to_string(cols) + "x" +
            std::to_string(rows);
        if (!documentJsonReadString(root, "regionId", storedRegionId) ||
            storedRegionId != expectedRegionId) {
            lastError_ = "ecological restore region identity mismatch";
            return false;
        }
        const geojson::Value* speciesNode = root.find("speciesIds");
        if (!speciesNode || !speciesNode->isArray() ||
            speciesNode->array.size() != profiles_.size()) {
            lastError_ = "ecological restore species catalogue size mismatch";
            return false;
        }
        for (std::size_t i = 0; i < profiles_.size(); ++i) {
            if (speciesNode->array[i].type != geojson::Value::Type::String ||
                speciesNode->array[i].string != profiles_[i].id) {
                lastError_ = "ecological restore species catalogue mismatch";
                return false;
            }
        }
        const geojson::Value* boundsNode = root.find("bounds");
        if (boundsNode && boundsNode->isObject()) {
            double storedMinX = mn.x, storedMinZ = mn.z;
            double storedMaxX = mx.x, storedMaxZ = mx.z;
            if (documentJsonReadNumber(*boundsNode, "minX", storedMinX) &&
                documentJsonReadNumber(*boundsNode, "minZ", storedMinZ) &&
                documentJsonReadNumber(*boundsNode, "maxX", storedMaxX) &&
                documentJsonReadNumber(*boundsNode, "maxZ", storedMaxZ) &&
                (std::abs(storedMinX - mn.x) > 1.0e-3 ||
                 std::abs(storedMinZ - mn.z) > 1.0e-3 ||
                 std::abs(storedMaxX - mx.x) > 1.0e-3 ||
                 std::abs(storedMaxZ - mx.z) > 1.0e-3)) {
                lastError_ = "ecological restore environment bounds mismatch";
                return false;
            }
        }
        const std::size_t n = static_cast<std::size_t>(cols) *
                              static_cast<std::size_t>(rows);
        if (n > 250000u) {
            lastError_ = "ecological restore grid exceeds cell budget";
            return false;
        }
        StateData loaded;
        const std::size_t restoredSpecies =
            std::max<std::size_t>(1u, profiles_.size());
        loaded.seedBank.assign(n * restoredSpecies, 0.0f);
        loaded.pollinationService.assign(n * restoredSpecies, 0.0f);
        loaded.litterKg.assign(n, 0.0f);
        loaded.deadwoodKg.assign(n, 0.0f);
        loaded.soilNutrient.assign(n, 0.0f);
        loaded.soilOrganicCarbonKg.assign(n, 0.20f);
        loaded.disturbanceHistory.assign(n, 0.0f);
        loaded.disturbanceAge.assign(n, 0.0f);
        loaded.representation.assign(n, 0u);
        loaded.totalSteps = config.effectiveStepCount();
        double number = 0.0;
        if (documentJsonReadNumber(root, "timeYears", number))
            loaded.timeYears = number;
        if (documentJsonReadNumber(root, "stepsCompleted", number))
            loaded.stepsCompleted = static_cast<int>(std::lround(number));
        if (documentJsonReadNumber(root, "totalSteps", number))
            loaded.totalSteps = static_cast<int>(std::lround(number));
        if (documentJsonReadNumber(root, "nextOrganismId", number))
            loaded.nextOrganismId = static_cast<std::uint32_t>(
                std::max(1.0, number));
        if (documentJsonReadNumber(root, "nextCohortId", number))
            loaded.nextCohortId = static_cast<std::uint32_t>(
                std::max(1.0, number));
        if (documentJsonReadNumber(root, "nextDisturbanceId", number))
            loaded.nextDisturbanceId = static_cast<std::uint32_t>(
                std::max(1.0, number));
        if (documentJsonReadNumber(root, "revision", number))
            loaded.revision = static_cast<std::uint64_t>(
                std::max(0.0, number));
        bool flag = false;
        if (documentJsonReadBool(root, "autoDisturbanceApplied", flag))
            loaded.autoDisturbanceApplied = flag;
        auto readFloatOr = [&](const char* key, float& field) {
            double v = 0.0;
            if (documentJsonReadNumber(root, key, v))
                field = static_cast<float>(v);
        };
        readFloatOr("climateTemperatureOffsetC",
                    loaded.climateTemperatureOffsetC);
        readFloatOr("climatePrecipitationScale",
                    loaded.climatePrecipitationScale);
        readFloatOr("climateMoistureScale", loaded.climateMoistureScale);
        readFloatOr("climateDroughtStress", loaded.climateDroughtStress);
        std::vector<float> arr;
        if (!readNumberArray(root, "seedBank", arr) ||
            arr.size() != loaded.seedBank.size()) {
            lastError_ = "ecological restore seedBank size mismatch";
            return false;
        }
        loaded.seedBank = std::move(arr);
        if (readNumberArray(root, "pollinationService", arr) &&
            arr.size() == loaded.pollinationService.size())
            loaded.pollinationService = std::move(arr);
        if (!readNumberArray(root, "litterKg", arr) || arr.size() != n ||
            !readNumberArray(root, "deadwoodKg", arr) || arr.size() != n ||
            !readNumberArray(root, "soilNutrient", arr) || arr.size() != n ||
            !readNumberArray(root, "disturbanceHistory", arr) ||
            arr.size() != n ||
            !readNumberArray(root, "disturbanceAge", arr) || arr.size() != n) {
            lastError_ = "ecological restore cell pools size mismatch";
            return false;
        }
        readNumberArray(root, "litterKg", loaded.litterKg);
        readNumberArray(root, "deadwoodKg", loaded.deadwoodKg);
        readNumberArray(root, "soilNutrient", loaded.soilNutrient);
        if (readNumberArray(root, "soilOrganicCarbonKg", arr) &&
            arr.size() == n)
            loaded.soilOrganicCarbonKg = std::move(arr);
        readNumberArray(root, "disturbanceHistory",
                        loaded.disturbanceHistory);
        readNumberArray(root, "disturbanceAge", loaded.disturbanceAge);
        const geojson::Value* repNode = root.find("representation");
        if (!repNode || !repNode->isArray() ||
            repNode->array.size() != n) {
            lastError_ = "ecological restore representation size mismatch";
            return false;
        }
        for (std::size_t i = 0; i < n; ++i) {
            if (repNode->array[i].type != geojson::Value::Type::Number)
                return false;
            loaded.representation[i] = static_cast<std::uint8_t>(
                std::clamp(static_cast<int>(
                               std::lround(repNode->array[i].number)),
                           0, 2));
        }
        const geojson::Value* orgNode = root.find("organisms");
        if (orgNode && orgNode->isArray()) {
            for (const geojson::Value& v : orgNode->array) {
                if (!v.isObject()) return false;
                EcologicalOrganism o;
                double id = 0.0, species = 0.0, x = 0.0, z = 0.0;
                if (!documentJsonReadNumber(v, "id", id) ||
                    !documentJsonReadNumber(v, "species", species) ||
                    !documentJsonReadNumber(v, "x", x) ||
                    !documentJsonReadNumber(v, "z", z))
                    return false;
                if (species < 0.0 || species >= profiles_.size())
                    return false;
                o.id = static_cast<std::uint64_t>(std::max(0.0, id));
                o.speciesIndex = static_cast<std::uint32_t>(species);
                o.position = glm::vec2(
                    std::clamp(static_cast<float>(x), mn.x, mx.x),
                    std::clamp(static_cast<float>(z), mn.z, mx.z));
                auto read = [&](const char* key, float& field) {
                    double value = 0.0;
                    if (documentJsonReadNumber(v, key, value))
                        field = static_cast<float>(value);
                };
                read("elevation", o.elevationMeters);
                read("age", o.ageYears);
                read("height", o.heightMeters);
                read("canopyRadius", o.canopyRadiusMeters);
                read("biomass", o.biomassKg);
                read("health", o.health);
                read("growthPotential", o.growthPotential);
                read("reproductiveMaturity", o.reproductiveMaturity);
                read("waterStress", o.waterStress);
                read("nutrientStress", o.nutrientStress);
                read("temperatureStress", o.temperatureStress);
                read("competitionStress", o.competitionStress);
                read("floodStress", o.floodStress);
                read("totalStress", o.totalStress);
                read("mortalityRisk", o.mortalityRisk);
                read("disturbanceImpact", o.disturbanceImpact);
                documentJsonReadBool(v, "dead", o.dead);
                read("deadAge", o.deadAgeYears);
                read("deadwood", o.deadwoodKg);
                double birth = 0.0;
                if (documentJsonReadNumber(v, "birthStep", birth))
                    o.birthStep = static_cast<std::uint64_t>(
                        std::max(0.0, birth));
                loaded.nextOrganismId =
                    std::max(loaded.nextOrganismId,
                             static_cast<std::uint32_t>(o.id + 1u));
                loaded.organisms.push_back(o);
            }
        }
        const geojson::Value* cohortNode = root.find("cohorts");
        if (cohortNode && cohortNode->isArray()) {
            for (const geojson::Value& v : cohortNode->array) {
                if (!v.isObject()) return false;
                EcologicalCohort c;
                double id = 0.0, species = 0.0, col = 0.0, row = 0.0;
                if (!documentJsonReadNumber(v, "id", id) ||
                    !documentJsonReadNumber(v, "species", species) ||
                    !documentJsonReadNumber(v, "col", col) ||
                    !documentJsonReadNumber(v, "row", row))
                    return false;
                if (species < 0.0 || species >= profiles_.size())
                    return false;
                c.id = static_cast<std::uint64_t>(std::max(0.0, id));
                c.speciesIndex = static_cast<std::uint32_t>(species);
                c.cellCol = std::clamp(
                    static_cast<int>(std::lround(col)), 0, cols - 1);
                c.cellRow = std::clamp(
                    static_cast<int>(std::lround(row)), 0, rows - 1);
                auto readInt = [&](const char* key, std::uint32_t& field) {
                    double value = 0.0;
                    if (documentJsonReadNumber(v, key, value))
                        field = static_cast<std::uint32_t>(
                            std::max(0.0, std::round(value)));
                };
                readInt("count", c.count);
                readInt("deadCount", c.deadCount);
                auto read = [&](const char* key, float& field) {
                    double value = 0.0;
                    if (documentJsonReadNumber(v, key, value))
                        field = static_cast<float>(value);
                };
                read("meanAge", c.meanAgeYears);
                read("ageSpread", c.ageSpreadYears);
                read("meanHeight", c.meanHeightMeters);
                read("heightSpread", c.heightSpreadMeters);
                read("meanCanopy", c.meanCanopyRadiusMeters);
                read("totalBiomass", c.totalBiomassKg);
                read("deadBiomass", c.deadBiomassKg);
                read("meanHealth", c.meanHealth);
                read("meanGrowth", c.meanGrowthPotential);
                read("meanReproductive", c.meanReproductiveMaturity);
                read("meanWaterStress", c.meanWaterStress);
                read("meanNutrientStress", c.meanNutrientStress);
                read("meanTemperatureStress", c.meanTemperatureStress);
                read("meanCompetitionStress", c.meanCompetitionStress);
                read("meanFloodStress", c.meanFloodStress);
                read("meanTotalStress", c.meanTotalStress);
                read("mortalityRisk", c.mortalityRisk);
                read("disturbanceImpact", c.disturbanceImpact);
                read("deadAge", c.deadAgeYears);
                read("deadwood", c.deadwoodKg);
                double birth = 0.0;
                if (documentJsonReadNumber(v, "birthStep", birth))
                    c.birthStep = static_cast<std::uint64_t>(
                        std::max(0.0, birth));
                loaded.nextCohortId = std::max(
                    loaded.nextCohortId,
                    static_cast<std::uint32_t>(c.id + 1u));
                loaded.cohorts.push_back(c);
            }
        }
        const geojson::Value* distNode = root.find("disturbances");
        if (distNode && distNode->isArray()) {
            for (const geojson::Value& v : distNode->array) {
                if (!v.isObject()) continue;
                EcologicalDisturbanceRecord r;
                double value = 0.0;
                if (documentJsonReadNumber(v, "id", value))
                    r.id = static_cast<std::uint32_t>(std::max(0.0, value));
                if (documentJsonReadNumber(v, "type", value))
                    r.type = static_cast<std::uint8_t>(
                        std::clamp(static_cast<int>(std::lround(value)), 0,
                                   static_cast<int>(EcosystemDisturbanceType::Count)));
                if (documentJsonReadNumber(v, "time", value))
                    r.timeYears = static_cast<float>(value);
                double cx = 0.0, cz = 0.0;
                if (documentJsonReadNumber(v, "cx", cx) &&
                    documentJsonReadNumber(v, "cz", cz))
                    r.center = glm::vec2(static_cast<float>(cx),
                                         static_cast<float>(cz));
                if (documentJsonReadNumber(v, "radius", value))
                    r.radiusMeters = static_cast<float>(value);
                if (documentJsonReadNumber(v, "intensity", value))
                    r.intensity = static_cast<float>(value);
                if (documentJsonReadNumber(v, "affectedOrganisms", value))
                    r.affectedOrganisms =
                        static_cast<std::size_t>(std::max(0.0, value));
                if (documentJsonReadNumber(v, "affectedCohorts", value))
                    r.affectedCohorts =
                        static_cast<std::size_t>(std::max(0.0, value));
                if (documentJsonReadNumber(v, "killedBiomass", value))
                    r.killedBiomassKg = static_cast<float>(value);
                loaded.disturbanceRecords.push_back(r);
            }
        }
        // Commit only after all validation/parse completed.
        if (!keepCheckpoints) checkpoints_.clear();
        config_ = config;
        environment_ = std::move(environment);
        surfaceFormation_ = surfaceFormation;
        ecosystem_ = ecosystem;
        bounds_ = environment_->bounds();
        waterLevel_ = environment_->waterLevelMeters();
        step_ = config_.resolutionMeters;
        worldId_ = expectedWorldId;
        cols_ = cols;
        rows_ = rows;
        profileCountCheck();
        sampleEnvironmentGrid();
        state_ = std::move(loaded);
        state_.totalSteps = totalSteps_;
        stepYears_ = config_.effectiveTimeStepYears();
        totalSteps_ = config_.effectiveStepCount();
        state_.totalSteps = totalSteps_;
        paused_ = false;
        cancelled_ = false;
        lastError_.clear();
        valid_ = true;
        initialized_ = true;
        rebuildDerived();
        updateNicheGrid(state_.timeYears);
        metricsCache_.clear();
        return true;
    }

    void profileCountCheck() const {}

    EnvironmentProperty environmentSampleMask() const {
        EnvironmentProperty mask = EnvironmentProperty::Elevation;
        mask = mask | EnvironmentProperty::Slope;
        mask = mask | EnvironmentProperty::Orientation;
        mask = mask | EnvironmentProperty::GeologicalClass;
        mask = mask | EnvironmentProperty::RockExposure;
        mask = mask | EnvironmentProperty::RockHardness;
        mask = mask | EnvironmentProperty::SoilClass;
        mask = mask | EnvironmentProperty::SoilDepth;
        mask = mask | EnvironmentProperty::Moisture;
        mask = mask | EnvironmentProperty::FormationClass;
        mask = mask | EnvironmentProperty::FormationStructure;
        mask = mask | EnvironmentProperty::ChannelPotential;
        mask = mask | EnvironmentProperty::WaterProximity;
        mask = mask | EnvironmentProperty::HydrologyMoisture;
        mask = mask | EnvironmentProperty::FloodWetland;
        mask = mask | EnvironmentProperty::ErosionPotential;
        mask = mask | EnvironmentProperty::Temperature;
        mask = mask | EnvironmentProperty::Precipitation;
        mask = mask | EnvironmentProperty::ClimateMoisture;
        mask = mask | EnvironmentProperty::Wind;
        mask = mask | EnvironmentProperty::SolarExposure;
        mask = mask | EnvironmentProperty::Snow;
        mask = mask | EnvironmentProperty::RainShadow;
        return mask;
    }

    void sampleEnvironmentCell(int col, int row, EnvironmentProperty mask) {
        const float x = cellX(col);
        const float z = cellZ(row);
        const std::size_t cell = indexOf(col, row);
        const float alluvialScale = std::max(
            3.0f * environment_->config().alluvialBandMeters, 1.0f);
        EcologicalEnvironmentSample e;
        EnvironmentFieldSample sample;
        if (!environment_->sample(x, z, mask, sample)) {
            env_[cell] = e;
            return;
        }
        e.valid = true;
        e.elevationMeters = finiteOr(sample.elevationMeters, waterLevel_);
        e.heightAboveWaterMeters = e.elevationMeters - waterLevel_;
        e.slope = std::max(0.0f, finiteOr(sample.slope, 0.0f));
        e.aspectRadians = finiteOr(sample.aspectRadians, 0.0f);
        e.geologicalClass = static_cast<std::uint8_t>(
            std::clamp(static_cast<int>(sample.geologicalClass), 0, 6));
        e.soilClass = static_cast<std::uint8_t>(
            std::clamp(static_cast<int>(sample.soilClass), 0, 5));
        e.formationClass = static_cast<std::uint8_t>(
            std::clamp(static_cast<int>(
                sample.geologicalFormation.formation), 0, 7));
        e.rockExposure = clamp01(sample.rockExposure);
        e.rockHardness = clamp01(sample.rockHardness);
        e.soilDepthMeters = std::max(0.0f, sample.soilDepthMeters);
        e.waterProximity = e.heightAboveWaterMeters <= 0.0f ? 1.0f
            : std::exp(-e.heightAboveWaterMeters / alluvialScale);
        e.moisture = clamp01(sample.moisture);
        e.climateAvailable = sample.climateAvailable;
        e.hydrologyAvailable = sample.hydrologyAvailable;
        if (e.climateAvailable) {
            e.temperatureC = finiteOr(sample.climate.temperatureC, 12.0f);
            e.precipitationMmPerYear = std::max(
                0.0f, finiteOr(sample.climate.precipitationMmPerYear, 800.0f));
            e.windExposure = clamp01(sample.climate.windExposure);
            e.solarExposure = clamp01(sample.climate.solarExposure);
            e.snowCoverage = clamp01(sample.climate.snowCoverage);
            e.seasonalClimateFactor =
                clamp01(sample.climate.seasonalVegetationFactor);
            e.moisture = clamp01(
                0.45f * e.moisture +
                0.30f * clamp01(sample.climate.soilMoisture) +
                0.25f * clamp01(sample.climate.moistureAvailability));
        } else {
            e.temperatureC =
                15.0f - std::max(e.heightAboveWaterMeters, 0.0f) * 0.0065f;
            e.precipitationMmPerYear =
                std::clamp(350.0f + e.moisture * 1500.0f, 100.0f, 2500.0f);
            e.windExposure = clamp01(
                0.35f + 0.25f * e.slope +
                0.15f * std::max(0.0f, e.heightAboveWaterMeters) / 1500.0f);
            e.solarExposure = clamp01(
                0.68f - 0.22f * e.slope + 0.10f * std::cos(e.aspectRadians));
            e.snowCoverage = e.temperatureC < 0.0f
                ? clamp01(-e.temperatureC / 8.0f) * 0.6f : 0.0f;
            e.seasonalClimateFactor = 1.0f;
        }
        if (e.hydrologyAvailable) {
            const auto& h = sample.hydrology;
            e.wetland = clamp01(h.wetlandSuitability);
            e.floodSusceptibility = clamp01(h.floodSusceptibility);
            e.channelExposure =
                (h.channelMember && !h.lake && !h.ocean) ? 1.0f : 0.0f;
            e.waterProximity =
                std::max(e.waterProximity, clamp01(h.waterProximity));
            e.moisture = clamp01(
                std::max(e.moisture,
                         0.50f * e.moisture +
                             0.50f * clamp01(h.hydrologyMoisture)));
            e.waterBody = h.waterBody || h.lake || h.ocean;
        }
        if (e.waterProximity > 0.0f && e.heightAboveWaterMeters <= 0.0f)
            e.waterProximity = 1.0f;
        float fertility = 0.55f * soilFertilityClass(e.soilClass) +
                          0.25f * clamp01(e.soilDepthMeters / 2.5f) +
                          0.20f * (1.0f - e.rockExposure);
        if (e.formationClass == 2 || e.formationClass == 6) fertility += 0.04f;
        e.baseSoilFertility = clamp01(fertility);
        if (surfaceFormation_ && surfaceFormation_->valid()) {
            SurfaceFormationSample surface;
            if (surfaceFormation_->sample(x, z, surface) && surface.valid) {
                const float surfaceFertility = clamp01(
                    0.48f * surface.soilFertility +
                    0.32f * surface.forestSoilPotential +
                    0.20f * surface.organicMatter);
                e.baseSoilFertility = clamp01(
                    0.55f * e.baseSoilFertility + 0.45f * surfaceFertility);
                e.moisture = clamp01(0.65f * e.moisture +
                                     0.35f * surface.moisture);
            }
        }
        env_[cell] = e;
    }

    void sampleEnvironmentGrid() {
        const std::size_t n = cellCount();
        env_.assign(n, EcologicalEnvironmentSample{});
        if (!environment_ || !environment_->valid()) return;
        const EnvironmentProperty mask = environmentSampleMask();
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col)
                sampleEnvironmentCell(col, row, mask);
        }
    }

    void sampleEnvironmentRegion(int minCol, int minRow, int maxCol,
                                 int maxRow) {
        const std::size_t n = cellCount();
        if (env_.size() != n) env_.assign(n, EcologicalEnvironmentSample{});
        if (!environment_ || !environment_->valid()) return;
        minCol = std::clamp(minCol, 0, std::max(0, cols_ - 1));
        maxCol = std::clamp(maxCol, 0, std::max(0, cols_ - 1));
        minRow = std::clamp(minRow, 0, std::max(0, rows_ - 1));
        maxRow = std::clamp(maxRow, 0, std::max(0, rows_ - 1));
        const EnvironmentProperty mask = environmentSampleMask();
        for (int row = minRow; row <= maxRow; ++row) {
            for (int col = minCol; col <= maxCol; ++col)
                sampleEnvironmentCell(col, row, mask);
        }
    }

    bool metricsRegionContains(const EcologicalOrganism& o, float minX,
                               float minZ, float maxX, float maxZ) const {
        return o.position.x >= minX && o.position.x <= maxX &&
               o.position.y >= minZ && o.position.y <= maxZ;
    }
    bool metricsRegionContainsCohort(const EcologicalCohort& c, int cols,
                                     int rows, float minX, float minZ,
                                     float maxX, float maxZ) const {
        if (c.cellCol < 0 || c.cellRow < 0 || c.cellCol >= cols ||
            c.cellRow >= rows)
            return false;
        const float x = cellX(c.cellCol);
        const float z = cellZ(c.cellRow);
        return x >= minX && x <= maxX && z >= minZ && z <= maxZ;
    }

    EcologicalMetrics computeMetricsInBounds(float minX, float minZ, float maxX,
                                             float maxZ,
                                             float scaleMeters) const {
        EcologicalMetrics m;
        if (!valid_ || !(maxX > minX) || !(maxZ > minZ)) return m;
        const std::size_t sCount = speciesCount();
        m.valid = true;
        m.stateRevision = state_.revision;
        m.scaleMeters = scaleMeters;
        m.areaSquareMeters = (maxX - minX) * (maxZ - minZ);
        m.speciesCounts.assign(sCount, 0u);
        m.speciesRelativeAbundance.assign(sCount, 0.0f);
        std::vector<float> speciesBiomass(sCount, 0.0f);
        std::vector<float> speciesCount(sCount, 0.0f);
        std::array<float, 7> layerBiomass{};
        std::vector<float> cellDiversity;
        float layerTotal = 0.0f;
        float healthSum = 0.0f;
        float stressSum = 0.0f;
        float weightSum = 0.0f;
        float mortalitySum = 0.0f;
        float regenerationCount = 0.0f;
        float canopySum = 0.0f;
        std::size_t cellSamples = 0u;
        std::vector<float> ageClass(4, 0.0f);
        std::array<float, 4> biomassAgeClass{{0.0f, 0.0f, 0.0f, 0.0f}};
        for (const EcologicalOrganism& o : state_.organisms) {
            if (o.speciesIndex >= sCount || !speciesEnabled(o.speciesIndex))
                continue;
            if (!metricsRegionContains(o, minX, minZ, maxX, maxZ)) continue;
            const EcosystemSpeciesProfile& p = profiles_[o.speciesIndex];
            m.organismCount++;
            if (o.dead) {
                ++m.speciesCounts[o.speciesIndex];
                speciesCount[o.speciesIndex] += 1.0f;
                continue;
            }
            const float b = std::max(0.0f, o.biomassKg);
            speciesBiomass[o.speciesIndex] += b;
            speciesCount[o.speciesIndex] += 1.0f;
            ++m.speciesCounts[o.speciesIndex];
            layerBiomass[static_cast<std::size_t>(
                std::clamp(static_cast<int>(p.structuralLayer), 0,
                           static_cast<int>(kEcosystemStructuralLayerCount) -
                               1))] += b;
            layerTotal += b;
            m.totalBiomassKg += b;
            m.totalCarbonKg += o.carbonKg();
            weightSum += b;
            healthSum += o.health * b;
            stressSum += o.totalStress * b;
            mortalitySum += o.mortalityRisk * b;
            if (o.ageYears < p.maturityAgeYears) regenerationCount += 1.0f;
            const float ageFrac = clamp01(o.ageYears /
                                          std::max(p.maxAgeYears, 1.0f));
            const int bin = ageFrac < 0.25f ? 0
                          : ageFrac < 0.50f ? 1
                          : ageFrac < 0.75f ? 2 : 3;
            ageClass[static_cast<std::size_t>(bin)] += 1.0f;
            biomassAgeClass[static_cast<std::size_t>(bin)] += b;
            if (isTreeSpecies(p) && isWoodySpecies(p))
                m.biomassCanopyFraction += b;
            else if (!isTreeSpecies(p))
                m.biomassUnderstoryFraction += b;
        }
        for (const EcologicalCohort& c : state_.cohorts) {
            if (c.speciesIndex >= sCount || !speciesEnabled(c.speciesIndex))
                continue;
            if (!metricsRegionContainsCohort(c, cols_, rows_, minX, minZ,
                                             maxX, maxZ))
                continue;
            const EcosystemSpeciesProfile& p = profiles_[c.speciesIndex];
            m.cohortCount++;
            const std::uint32_t alive = c.count;
            m.speciesCounts[c.speciesIndex] += alive;
            speciesCount[c.speciesIndex] += static_cast<float>(alive);
            if (alive == 0u) continue;
            const float b = std::max(0.0f, c.totalBiomassKg);
            speciesBiomass[c.speciesIndex] += b;
            layerBiomass[static_cast<std::size_t>(
                std::clamp(static_cast<int>(p.structuralLayer), 0,
                           static_cast<int>(kEcosystemStructuralLayerCount) -
                               1))] += b;
            layerTotal += b;
            m.totalBiomassKg += b;
            m.totalCarbonKg += b * kCellCarbonFraction;
            weightSum += b;
            healthSum += c.meanHealth * b;
            stressSum += c.meanTotalStress * b;
            mortalitySum += c.mortalityRisk * b;
            if (c.meanAgeYears < p.maturityAgeYears)
                regenerationCount += static_cast<float>(alive);
            const float ageFrac = clamp01(c.meanAgeYears /
                                          std::max(p.maxAgeYears, 1.0f));
            const int bin = ageFrac < 0.25f ? 0
                          : ageFrac < 0.50f ? 1
                          : ageFrac < 0.75f ? 2 : 3;
            ageClass[static_cast<std::size_t>(bin)] +=
                static_cast<float>(alive);
            biomassAgeClass[static_cast<std::size_t>(bin)] += b;
            if (isTreeSpecies(p))
                m.biomassCanopyFraction += b;
            else
                m.biomassUnderstoryFraction += b;
        }
        float richness = 0.0f;
        double shannon = 0.0;
        for (std::size_t s = 0; s < sCount; ++s) {
            const float abundance = speciesBiomass[s] + speciesCount[s] * 0.01f;
            if (speciesCount[s] > 0.0f) ++richness;
            m.speciesRelativeAbundance[s] = speciesBiomass[s];
            if (abundance > 0.0f && layerTotal > 1.0e-5f) {
                const float fraction = abundance /
                    (layerTotal + static_cast<float>(
                        std::accumulate(speciesCount.begin(),
                                        speciesCount.end(), 0.0f)) * 0.01f);
                if (fraction > 1.0e-6f) shannon -= fraction * std::log(fraction);
            }
        }
        float biomassTotal = 0.0f;
        for (float b : speciesBiomass) biomassTotal += b;
        for (std::size_t s = 0; s < sCount; ++s) {
            m.speciesRelativeAbundance[s] = biomassTotal > 1.0e-5f
                ? speciesBiomass[s] / biomassTotal : 0.0f;
        }
        m.speciesRichness = richness;
        m.shannonDiversity = clamp01(
            static_cast<float>(shannon) /
            std::log(std::max(1.0f, static_cast<float>(sCount))));
        if (richness > 1.5f) {
            double sum = 0.0;
            for (float p : m.speciesRelativeAbundance) {
                if (p > 1.0e-6f) sum -= p * std::log(p);
            }
            const float maxH = std::log(richness);
            m.evenness = maxH > 1.0e-5f
                ? clamp01(static_cast<float>(sum) / maxH) : 1.0f;
        } else {
            m.evenness = richness > 0.0f ? 1.0f : 0.0f;
        }
        const float total = std::max(1.0e-5f, m.totalBiomassKg);
        m.biomassCanopyFraction = clamp01(m.biomassCanopyFraction / total);
        m.biomassUnderstoryFraction =
            clamp01(m.biomassUnderstoryFraction / total);
        m.meanCanopyDensity = clamp01(canopySum /
                                      std::max(1.0f, static_cast<float>(
                                          cellSamples)));
        // Generic cell canopy means over region: sample actual cells.
        float canopyCellSum = 0.0f;
        float cellHabitatDiversity = 0.0f;
        std::size_t cellCountRegion = 0u;
        for (int r = 0; r < rows_; ++r) {
            const float z = cellZ(r);
            if (z < minZ || z > maxZ) continue;
            for (int c = 0; c < cols_; ++c) {
                const float x = cellX(c);
                if (x < minX || x > maxX) continue;
                const std::size_t cell = indexOf(c, r);
                canopyCellSum += cellCanopy_[cell];
                m.deadwoodAbundanceKg += cellDeadwood_[cell];
                m.litterAbundanceKg += cellLitter_[cell];
                cellDiversity.push_back(cellBiodiversity_[cell]);
                std::array<float, 7> cellLayers{};
                float cellLayerTotal = 0.0f;
                for (std::size_t s = 0; s < sCount; ++s) {
                    const float b = cellSpeciesBiomass_[speciesSlot(s, cell)];
                    if (!(b > 1.0e-5f)) continue;
                    const std::size_t li = static_cast<std::size_t>(
                        std::clamp(static_cast<int>(
                            profiles_[s].structuralLayer), 0,
                            static_cast<int>(kEcosystemStructuralLayerCount) - 1));
                    cellLayers[li] += b;
                    cellLayerTotal += b;
                }
                double h = 0.0;
                if (cellLayerTotal > 1.0e-5f) {
                    for (float l : cellLayers) {
                        const float frac = l / cellLayerTotal;
                        if (frac > 1.0e-6f) h -= frac * std::log(frac);
                    }
                }
                cellHabitatDiversity += h > 0.0
                    ? clamp01(static_cast<float>(h) /
                              std::log(static_cast<float>(
                                  kEcosystemStructuralLayerCount)))
                    : 0.0f;
                ++cellCountRegion;
            }
        }
        m.meanCanopyDensity = cellCountRegion > 0u
            ? clamp01(canopyCellSum / static_cast<float>(cellCountRegion))
            : 0.0f;
        m.regionCellCount = cellCountRegion;
        m.ageDistribution = {{ageClass[0], ageClass[1], ageClass[2],
                              ageClass[3]}};
        const float ageBiomassTotal =
            biomassAgeClass[0] + biomassAgeClass[1] + biomassAgeClass[2] +
            biomassAgeClass[3];
        if (ageBiomassTotal > 1.0e-5f) {
            for (std::size_t i = 0; i < 4u; ++i)
                m.biomassAgeDistribution[i] =
                    biomassAgeClass[i] / ageBiomassTotal;
        }
        const float layerBiomassTotal =
            layerBiomass[0] + layerBiomass[1] + layerBiomass[2] +
            layerBiomass[3] + layerBiomass[4] + layerBiomass[5] +
            layerBiomass[6];
        if (layerBiomassTotal > 1.0e-5f) {
            for (std::size_t i = 0; i < 7u; ++i)
                m.biomassByLayer[i] = layerBiomass[i] / layerBiomassTotal;
        }
        m.regenerationDensity = regenerationCount;
        m.mortalityRate = weightSum > 1.0e-5f
            ? clamp01(mortalitySum / weightSum) : 0.0f;
        m.regenerationToMortalityRatio =
            mortalitySum > 1.0e-5f ? regenerationCount / mortalitySum
                                   : (regenerationCount > 0.0f ? 10.0f : 0.0f);
        m.habitatDiversity = cellCountRegion > 0u
            ? clamp01(cellHabitatDiversity /
                      static_cast<float>(cellCountRegion))
            : 0.0f;
        float occupiedLayers = 0.0f;
        for (float l : layerBiomass) if (l > 1.0e-4f) ++occupiedLayers;
        const float structuralLayers =
            occupiedLayers / static_cast<float>(kEcosystemStructuralLayerCount);
        m.structuralComplexity = clamp01(
            0.55f * structuralLayers + 0.25f * m.habitatDiversity +
            0.20f * clamp01(m.speciesRichness / 6.0f));
        const float meanHealth = weightSum > 1.0e-5f
            ? clamp01(healthSum / weightSum) : 0.0f;
        const float meanStress = weightSum > 1.0e-5f
            ? clamp01(stressSum / weightSum) : 0.0f;
        m.stabilityIndicator = clamp01(
            0.45f * meanHealth + 0.25f * (1.0f - meanStress) +
            0.15f * clamp01(1.0f - m.mortalityRate * 2.0f) +
            0.15f * clamp01(m.habitatDiversity));
        return m;
    }
};

// ── EcologicalWorld public API ─────────────────────────────────────────────
EcologicalWorld::EcologicalWorld() : impl_(std::make_unique<Impl>()) {}
EcologicalWorld::~EcologicalWorld() = default;
EcologicalWorld::EcologicalWorld(EcologicalWorld&&) noexcept = default;
EcologicalWorld& EcologicalWorld::operator=(EcologicalWorld&&) noexcept =
    default;

bool EcologicalWorld::initialize(
    const EcologicalEvolutionConfig& rawConfig,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation,
    const EcosystemField* ecosystem,
    std::vector<EcosystemSpeciesProfile> profiles) {
    if (!impl_) impl_ = std::make_unique<Impl>();
    Impl& d = *impl_;
    d.valid_ = false;
    d.initialized_ = false;
    d.paused_ = false;
    d.cancelled_ = false;
    d.lastError_.clear();
    d.metricsCache_.clear();
    d.metricsCacheHits_ = 0u;
    d.lastSimulationMs_ = 0.0;
    d.config_ = rawConfig;
    d.config_.sanitize();
    if (!d.config_.enabled) {
        d.lastError_ = "ecological evolution disabled";
        return false;
    }
    if (!environment || !environment->valid()) {
        d.lastError_ = "ecological evolution requires valid environmental field";
        return false;
    }
    d.profiles_ = std::move(profiles);
    if (d.profiles_.empty()) d.profiles_ = defaultEcosystemSpeciesProfiles();
    for (EcosystemSpeciesProfile& p : d.profiles_) p.sanitize();
    d.environment_ = std::move(environment);
    d.surfaceFormation_ = surfaceFormation;
    d.ecosystem_ = ecosystem;
    d.bounds_ = d.environment_->bounds();
    d.waterLevel_ = d.environment_->waterLevelMeters();
    const glm::vec3 mn = d.bounds_.getMin();
    const glm::vec3 mx = d.bounds_.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) {
        d.lastError_ = "invalid ecological bounds";
        return false;
    }
    d.step_ = d.config_.resolutionMeters;
    d.cols_ = std::max(2, static_cast<int>(
        std::ceil((mx.x - mn.x) / d.step_)) + 1);
    d.rows_ = std::max(2, static_cast<int>(
        std::ceil((mx.z - mn.z) / d.step_)) + 1);
    d.worldId_ = makeEcologicalWorldId(d.config_.seed, d.bounds_, d.step_,
                                       d.cols_, d.rows_);
    const std::size_t n = d.cellCount();
    if (n > 250000u) {
        d.lastError_ = "ecological resolution exceeds cell budget";
        return false;
    }
    d.sampleEnvironmentGrid();
    d.valid_ = true;
    const std::size_t sCount = d.speciesCount();
    d.state_ = Impl::StateData{};
    d.state_.seedBank.assign(sCount * n, 0.0f);
    d.state_.pollinationService.assign(sCount * n, 0.0f);
    d.state_.litterKg.assign(n, 0.0f);
    d.state_.deadwoodKg.assign(n, 0.0f);
    d.state_.soilNutrient.assign(n, 0.5f);
    d.state_.soilOrganicCarbonKg.assign(n, 0.20f);
    d.state_.disturbanceHistory.assign(n, 0.0f);
    d.state_.disturbanceAge.assign(n, 0.0f);
    d.state_.representation.assign(n, 0u);
    for (std::size_t cell = 0; cell < n; ++cell)
        d.state_.soilNutrient[cell] = d.env_[cell].valid
            ? d.env_[cell].baseSoilFertility : 0.5f;
    d.state_.nextOrganismId = 1u;
    d.state_.nextCohortId = 1u;
    d.state_.nextDisturbanceId = 1u;
    d.state_.revision = 0u;
    d.state_.timeYears = 0.0;
    d.state_.stepsCompleted = 0;
    d.stepYears_ = d.config_.effectiveTimeStepYears();
    d.totalSteps_ = d.config_.effectiveStepCount();
    d.state_.totalSteps = d.totalSteps_;
    d.state_.climateTemperatureOffsetC =
        d.config_.climateTemperatureOffsetC;
    d.state_.climatePrecipitationScale = d.config_.climatePrecipitationScale;
    d.state_.climateMoistureScale = d.config_.climateMoistureScale;
    d.state_.climateDroughtStress = 0.0f;
    // Seed bank/population creation needs initial derived arrays for light.
    d.rebuildDerived();
    d.updateNicheGrid(0.0);
    d.applyRepresentationTransitions();
    d.spawnInitialPopulation();
    d.state_.revision++;
    d.rebuildDerived();
    d.updateNicheGrid(0.0);
    d.captureInitial();
    d.initialized_ = true;
    d.valid_ = true;
    d.checkpoints_.clear();
    return true;
}

bool EcologicalWorld::valid() const { return impl_ && impl_->valid_; }
const EcologicalEvolutionConfig& EcologicalWorld::config() const {
    return impl_->config_;
}
const BoundingBox& EcologicalWorld::bounds() const { return impl_->bounds_; }
const std::string& EcologicalWorld::worldId() const {
    return impl_->worldId_;
}
std::string EcologicalWorld::regionId() const {
    return impl_->worldId_ + ":g" + std::to_string(impl_->cols_) + "x" +
           std::to_string(impl_->rows_);
}
std::string EcologicalWorld::regionId(int col, int row) const {
    col = std::clamp(col, 0, std::max(0, impl_->cols_ - 1));
    row = std::clamp(row, 0, std::max(0, impl_->rows_ - 1));
    return impl_->worldId_ + ":c" + std::to_string(col) + ":r" +
           std::to_string(row);
}
std::string EcologicalWorld::regionIdAt(float x, float z) const {
    int col = 0, row = 0;
    if (!impl_ || !impl_->cellCoords(x, z, col, row)) return {};
    return regionId(col, row);
}
float EcologicalWorld::waterLevelMeters() const { return impl_->waterLevel_; }
float EcologicalWorld::cellStepMeters() const { return impl_->step_; }
int EcologicalWorld::gridWidth() const { return impl_->cols_; }
int EcologicalWorld::gridHeight() const { return impl_->rows_; }
std::size_t EcologicalWorld::cellCount() const {
    return impl_->cellCount();
}
const std::vector<EcosystemSpeciesProfile>& EcologicalWorld::profiles() const {
    return impl_->profiles_;
}
const EcosystemSpeciesProfile* EcologicalWorld::profileAt(
    std::size_t index) const {
    return index < impl_->profiles_.size() ? &impl_->profiles_[index] : nullptr;
}
bool EcologicalWorld::profileEnabled(std::size_t index) const {
    return impl_->speciesEnabled(index);
}
std::size_t EcologicalWorld::enabledProfileCount() const {
    return impl_->enabledSpeciesCount();
}
double EcologicalWorld::currentTimeYears() const {
    return impl_->state_.timeYears;
}
int EcologicalWorld::currentStep() const {
    return impl_->state_.stepsCompleted;
}
int EcologicalWorld::totalSteps() const { return impl_->totalSteps_; }
double EcologicalWorld::effectiveTimeStepYears() const {
    return impl_->stepYears_;
}
std::uint64_t EcologicalWorld::stateRevision() const {
    return impl_->state_.revision;
}

bool EcologicalWorld::simulate(
    const std::atomic<bool>* cancel,
    const std::function<void(const EcologicalProgress&)>& progress) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return false;
    Impl& d = *impl_;
    if (d.paused_) {
        if (progress) {
            EcologicalProgress p;
            p.valid = true;
            p.paused = true;
            p.step = d.state_.stepsCompleted;
            p.totalSteps = d.totalSteps_;
            p.timeYears = d.state_.timeYears;
            p.message = "Paused";
            progress(p);
        }
        return false;
    }
    d.cancelled_ = false;
    d.lastError_.clear();
    const auto start = Clock::now();
    auto emit = [&](bool running, const char* process,
                    const std::string& message) {
        if (!progress) return;
        EcologicalProgress p;
        p.valid = true;
        p.running = running;
        p.paused = d.paused_;
        p.cancelled = d.cancelled_;
        p.failed = !d.lastError_.empty();
        p.step = d.state_.stepsCompleted;
        p.totalSteps = d.totalSteps_;
        p.timeYears = d.state_.timeYears;
        p.progress = d.totalSteps_ > 0
            ? clamp01(static_cast<float>(d.state_.stepsCompleted) /
                      static_cast<float>(d.totalSteps_))
            : 1.0f;
        p.process = process ? process : "";
        p.message = message;
        progress(p);
    };
    emit(true, "initialize", "Starting ecological evolution");
    while (d.state_.stepsCompleted < d.totalSteps_) {
        if (cancel && cancel->load(std::memory_order_acquire)) {
            d.cancelled_ = true;
            d.lastError_ = "ecological evolution cancelled";
            break;
        }
        if (d.paused_) break;
        const int next = d.state_.stepsCompleted + 1;
        emit(true, "step", "Advancing ecological step " + std::to_string(next));
        if (!d.runStepImpl(next)) {
            d.lastError_ = d.lastError_.empty()
                ? "ecological step failed" : d.lastError_;
            emit(false, "failed", d.lastError_);
            return false;
        }
        emit(true, "step", "Completed ecological step " +
                                std::to_string(next));
    }
    d.lastSimulationMs_ =
        std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    if (d.state_.stepsCompleted >= d.totalSteps_) {
        emit(false, "complete", "Ecological evolution complete");
        return true;
    }
    emit(false, d.cancelled_ ? "cancelled" : "paused",
         d.cancelled_ ? "Cancelled" : "Paused");
    return false;
}

bool EcologicalWorld::step() {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return false;
    Impl& d = *impl_;
    if (d.state_.stepsCompleted >= d.totalSteps_) return false;
    const int next = d.state_.stepsCompleted + 1;
    if (!d.runStepImpl(next)) {
        d.lastError_ = "ecological step failed";
        return false;
    }
    return true;
}

bool EcologicalWorld::simulateToStep(
    int stepIndex, const std::atomic<bool>* cancel,
    const std::function<void(const EcologicalProgress&)>& progress) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return false;
    Impl& d = *impl_;
    stepIndex = std::clamp(stepIndex, 0, d.totalSteps_);
    if (!reset()) return false;
    d.paused_ = false;
    d.cancelled_ = false;
    d.lastError_.clear();
    while (d.state_.stepsCompleted < stepIndex) {
        if (cancel && cancel->load(std::memory_order_acquire)) {
            d.cancelled_ = true;
            d.lastError_ = "ecological evolution cancelled";
            return false;
        }
        const int next = d.state_.stepsCompleted + 1;
        if (!d.runStepImpl(next)) return false;
        if (progress) {
            EcologicalProgress p;
            p.valid = true;
            p.running = next < stepIndex;
            p.step = next;
            p.totalSteps = stepIndex;
            p.timeYears = d.state_.timeYears;
            p.progress = static_cast<float>(next) /
                static_cast<float>(std::max(stepIndex, 1));
            p.process = "step";
            p.message = "Advanced to ecological step " + std::to_string(next);
            progress(p);
        }
    }
    return true;
}

void EcologicalWorld::pause() { if (impl_) impl_->paused_ = true; }
void EcologicalWorld::resume() { if (impl_) impl_->paused_ = false; }
bool EcologicalWorld::paused() const { return impl_ && impl_->paused_; }
bool EcologicalWorld::complete() const {
    return impl_ && impl_->initialized_ &&
           impl_->state_.stepsCompleted >= impl_->totalSteps_;
}
bool EcologicalWorld::cancelled() const { return impl_ && impl_->cancelled_; }
const std::string& EcologicalWorld::lastError() const {
    static const std::string empty;
    return impl_ ? impl_->lastError_ : empty;
}

bool EcologicalWorld::reset() {
    if (!impl_ || !impl_->initialized_) return false;
    Impl& d = *impl_;
    d.state_ = d.initialState_;
    d.state_.stepsCompleted = 0;
    d.state_.timeYears = 0.0;
    d.state_.totalSteps = d.totalSteps_;
    d.checkpoints_.clear();
    d.paused_ = false;
    d.cancelled_ = false;
    d.lastError_.clear();
    d.metricsCache_.clear();
    d.metricsCacheHits_ = 0u;
    d.rebuildDerived();
    d.updateNicheGrid(0.0);
    return true;
}

bool EcologicalWorld::replay(
    const std::atomic<bool>* cancel,
    const std::function<void(const EcologicalProgress&)>& progress) {
    if (!reset()) return false;
    return simulate(cancel, progress);
}

bool EcologicalWorld::createCheckpoint(const std::string& name) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return false;
    Impl& d = *impl_;
    std::string json;
    if (!d.writeJson(json)) return false;
    const std::string checkpointName = name.empty() ? "manual" : name;
    for (EcologicalCheckpoint& c : d.checkpoints_) {
        if (c.name == checkpointName) {
            c.timeYears = d.state_.timeYears;
            c.step = d.state_.stepsCompleted;
            c.serializedState = std::move(json);
            return true;
        }
    }
    if (d.checkpoints_.size() >= kMaxCheckpoints) return false;
    EcologicalCheckpoint c;
    c.name = checkpointName;
    c.timeYears = d.state_.timeYears;
    c.step = d.state_.stepsCompleted;
    c.serializedState = std::move(json);
    d.checkpoints_.push_back(std::move(c));
    return true;
}

bool EcologicalWorld::restoreCheckpoint(const std::string& name) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return false;
    Impl& d = *impl_;
    for (const EcologicalCheckpoint& c : d.checkpoints_) {
        if (c.name != name) continue;
        if (!d.readJson(c.serializedState, d.environment_, d.surfaceFormation_,
                        d.ecosystem_, true))
            return false;
        d.paused_ = true;
        return true;
    }
    return false;
}

bool EcologicalWorld::removeCheckpoint(const std::string& name) {
    if (!impl_) return false;
    auto& list = impl_->checkpoints_;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i].name == name) {
            list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

std::vector<std::string> EcologicalWorld::checkpointNames() const {
    std::vector<std::string> names;
    if (!impl_) return names;
    for (const EcologicalCheckpoint& c : impl_->checkpoints_)
        names.push_back(c.name);
    return names;
}
const std::vector<EcologicalCheckpoint>& EcologicalWorld::checkpoints() const {
    return impl_->checkpoints_;
}

const std::vector<EcologicalOrganism>& EcologicalWorld::organisms() const {
    return impl_->state_.organisms;
}
const std::vector<EcologicalCohort>& EcologicalWorld::cohorts() const {
    return impl_->state_.cohorts;
}
std::size_t EcologicalWorld::organismCount() const {
    return impl_->state_.organisms.size();
}
std::size_t EcologicalWorld::cohortCount() const {
    return impl_->state_.cohorts.size();
}
std::size_t EcologicalWorld::totalPopulation() const {
    std::size_t total = 0u;
    for (const EcologicalOrganism& o : impl_->state_.organisms)
        if (!o.dead) ++total;
    for (const EcologicalCohort& c : impl_->state_.cohorts)
        total += c.count;
    return total;
}

bool EcologicalWorld::sample(float x, float z, EcologicalSample& out) const {
    out = EcologicalSample{};
    if (!impl_ || !impl_->valid_ || !std::isfinite(x) || !std::isfinite(z))
        return false;
    Impl& d = *impl_;
    int col = 0, row = 0;
    if (!d.cellCoords(x, z, col, row)) return false;
    const std::size_t cell = d.indexOf(col, row);
    const EcologicalEnvironmentSample& e = d.env_[cell];
    out.valid = true;
    out.cellCol = col;
    out.cellRow = row;
    out.elevationMeters = e.elevationMeters;
    out.temperatureC = d.effectiveTemperature(cell, d.state_.timeYears,
                                              d.seasonAt(d.state_.timeYears));
    out.precipitationMmPerYear =
        e.precipitationMmPerYear * d.state_.climatePrecipitationScale;
    out.moisture = d.effectiveMoisture(cell, d.seasonAt(d.state_.timeYears));
    out.soilFertility = d.effectiveFertility(cell);
    out.solarExposure = e.solarExposure;
    out.windExposure = e.windExposure;
    out.snowCoverage = e.snowCoverage;
    out.floodSusceptibility = e.floodSusceptibility;
    out.soilDisturbance = d.state_.disturbanceHistory[cell];
    out.soilOrganicCarbonKg = cell < d.state_.soilOrganicCarbonKg.size()
        ? d.state_.soilOrganicCarbonKg[cell] : 0.0f;
    float maxService = 0.0f;
    for (std::size_t s = 0; s < d.speciesCount(); ++s)
        maxService = std::max(maxService,
            d.state_.pollinationService[d.speciesSlot(s, cell)]);
    out.pollinationService = clamp01(maxService);
    out.wetland = e.wetland;
    out.waterProximity = e.waterProximity;
    out.totalBiomassKg = d.cellBiomass_[cell];
    out.totalCarbonKg = d.cellCarbon_[cell];
    out.canopyCoverage = d.cellCanopy_[cell];
    out.canopyHeightMeters = d.cellCanopyHeight_[cell];
    out.meanAgeYears = d.cellMeanAge_[cell];
    out.understoryLight = d.cellUnderstoryLight_[cell];
    out.meanHealth = d.cellHealth_[cell];
    out.meanStress = d.cellStress_[cell];
    out.deadwoodKg = d.cellDeadwood_[cell];
    out.litterKg = d.cellLitter_[cell];
    out.soilNutrient = d.state_.soilNutrient[cell];
    out.seedBank = d.cellSeedBank_[cell];
    out.regenerationDensity = d.cellRegeneration_[cell];
    out.mortalityRate = d.cellMortality_[cell];
    out.speciesRichness = d.cellSpeciesRichness_[cell];
    out.biodiversity = d.cellBiodiversity_[cell];
    out.structuralComplexity = clamp01(
        0.45f * d.cellCanopy_[cell] + 0.35f * d.cellBiodiversity_[cell] +
        0.20f * clamp01(d.cellCanopyHeight_[cell] / 20.0f));
    out.successionProgress = d.cellSuccession_[cell];
    out.successionStage = static_cast<std::uint8_t>(
        std::clamp(static_cast<int>(std::floor(out.successionProgress)), 0, 5));
    out.dominantSpecies = d.cellDominantSpecies_[cell];
    out.representation = d.state_.representation[cell];
    out.organismCount = d.cellOrganismCount_[cell];
    out.cohortCount = d.cellCohortCount_[cell];
    out.cohortPopulation = d.cellCohortPopulation_[cell];
    out.deadOrganismCount = d.cellDeadCount_[cell];
    std::array<float, 8> top{};
    for (std::size_t s = 0; s < d.speciesCount(); ++s) {
        const float biomass = d.cellSpeciesBiomass_[d.speciesSlot(s, cell)];
        if (s < d.profiles_.size() && biomass > 0.0f) {
            const EcosystemSpeciesProfile& sp = d.profiles_[s];
            if (sp.vegetationLayer == VegetationLayer::Grass)
                out.grassBiomassKg += biomass;
            else if (sp.vegetationLayer == VegetationLayer::GroundCover)
                out.groundCoverBiomassKg += biomass;
            else if (isShrubSpecies(sp))
                out.shrubBiomassKg += biomass;
            else if (isTreeSpecies(sp))
                out.canopyBiomassKg += biomass;
        }
        const float total = std::max(0.001f, biomass + 0.001f);
        for (int k = 0; k < 8; ++k) {
            if (total > top[static_cast<std::size_t>(k)]) {
                for (int j = 7; j > k; --j)
                    top[static_cast<std::size_t>(j)] =
                        top[static_cast<std::size_t>(j - 1)];
                top[static_cast<std::size_t>(k)] = total;
                break;
            }
        }
    }
    float topSum = 0.0f;
    for (float v : top) topSum += v;
    for (int k = 0; k < 8; ++k)
        out.speciesAbundance[static_cast<std::size_t>(k)] =
            topSum > 1.0e-5f ? top[static_cast<std::size_t>(k)] / topSum
                             : 0.0f;
    out.structuralCoverage[0] = d.cellCanopy_[cell];
    out.structuralCoverage[1] = clamp01(d.cellShrub_[cell] + 0.5f *
                                        d.cellCanopy_[cell]);
    out.structuralCoverage[2] = clamp01(d.cellShrub_[cell]);
    out.structuralCoverage[3] = clamp01(d.cellGrass_[cell] * 0.6f +
                                        d.cellGround_[cell] * 0.5f);
    out.structuralCoverage[4] = d.cellGround_[cell];
    out.structuralCoverage[5] = clamp01(d.cellGrass_[cell]);
    out.structuralCoverage[6] = clamp01(
        d.cellLitter_[cell] / std::max(1.0f, d.cellLitter_[cell] + 20.0f));
    return true;
}

bool EcologicalWorld::nearestOrganism(float x, float z,
                                      float maxDistanceMeters,
                                      EcologicalOrganism& out) const {
    out = EcologicalOrganism{};
    if (!impl_ || !impl_->valid_ || !std::isfinite(x) || !std::isfinite(z))
        return false;
    const float maxDist =
        maxDistanceMeters > 0.0f ? maxDistanceMeters : 1.0e9f;
    float best = maxDist * maxDist;
    bool found = false;
    for (const EcologicalOrganism& o : impl_->state_.organisms) {
        const float dx = o.position.x - x;
        const float dz = o.position.y - z;
        const float d2 = dx * dx + dz * dz;
        if (d2 <= best) {
            best = d2;
            out = o;
            found = true;
        }
    }
    return found;
}

bool EcologicalWorld::applyDisturbance(
    const EcologicalDisturbanceEvent& event) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return false;
    impl_->applyDisturbanceInternal(event);
    return true;
}
float EcologicalWorld::applyInvertebrateImpact(
    float x, float z, const EcologicalInvertebrateImpact& impact) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return 0.0f;
    return impl_->applyInvertebrateImpactInternal(x, z, impact);
}
bool EcologicalWorld::pollinationRequired() const {
    return impl_ && impl_->config_.pollinationRequired;
}
void EcologicalWorld::setPollinationRequired(bool required) {
    if (!impl_) return;
    if (impl_->config_.pollinationRequired == required) return;
    impl_->config_.pollinationRequired = required;
    impl_->state_.revision++;
    impl_->metricsCache_.clear();
}
float EcologicalWorld::speciesBiomassAt(float x, float z,
                                        std::size_t speciesIndex) const {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_ ||
        speciesIndex >= impl_->speciesCount() ||
        !std::isfinite(x) || !std::isfinite(z))
        return 0.0f;
    int col = 0, row = 0;
    if (!impl_->cellCoords(x, z, col, row)) return 0.0f;
    const std::size_t cell = impl_->indexOf(col, row);
    return std::max(0.0f, impl_->cellSpeciesBiomass_[
        impl_->speciesSlot(speciesIndex, cell)]);
}
float EcologicalWorld::pollinationServiceAt(float x, float z,
                                            std::size_t speciesIndex) const {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_ ||
        speciesIndex >= impl_->speciesCount() ||
        !std::isfinite(x) || !std::isfinite(z))
        return 0.0f;
    int col = 0, row = 0;
    if (!impl_->cellCoords(x, z, col, row)) return 0.0f;
    const std::size_t cell = impl_->indexOf(col, row);
    return clamp01(impl_->state_.pollinationService[
        impl_->speciesSlot(speciesIndex, cell)]);
}
float EcologicalWorld::applyPollinationService(float x, float z,
                                               std::size_t speciesIndex,
                                               float amount) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_ ||
        speciesIndex >= impl_->speciesCount() ||
        !std::isfinite(x) || !std::isfinite(z) ||
        !std::isfinite(amount) || amount <= 0.0f)
        return 0.0f;
    int col = 0, row = 0;
    if (!impl_->cellCoords(x, z, col, row)) return 0.0f;
    const std::size_t cell = impl_->indexOf(col, row);
    const std::size_t slot = impl_->speciesSlot(speciesIndex, cell);
    const float before = clamp01(impl_->state_.pollinationService[slot]);
    const float after = clamp01(before + amount);
    impl_->state_.pollinationService[slot] = after;
    if (after > before) {
        impl_->state_.revision++;
        impl_->metricsCache_.clear();
    }
    return after - before;
}
float EcologicalWorld::soilOrganicCarbonAt(float x, float z) const {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_ ||
        !std::isfinite(x) || !std::isfinite(z))
        return 0.0f;
    int col = 0, row = 0;
    if (!impl_->cellCoords(x, z, col, row)) return 0.0f;
    const std::size_t cell = impl_->indexOf(col, row);
    return cell < impl_->state_.soilOrganicCarbonKg.size()
        ? impl_->state_.soilOrganicCarbonKg[cell] : 0.0f;
}

float EcologicalWorld::applyAnimalImpact(float x, float z,
                                         const EcologicalAnimalImpact& impact) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return 0.0f;
    return impl_->applyAnimalImpactInternal(x, z, impact);
}
const std::vector<EcologicalDisturbanceRecord>&
EcologicalWorld::disturbanceHistory() const {
    return impl_->state_.disturbanceRecords;
}
const EcologicalEnvironmentSample* EcologicalWorld::environmentAt(
    float x, float z) const {
    if (!impl_ || !impl_->valid_) return nullptr;
    int col = 0, row = 0;
    if (!impl_->cellCoords(x, z, col, row)) return nullptr;
    return &impl_->env_[impl_->indexOf(col, row)];
}

void EcologicalWorld::setClimateForcing(float temperatureOffsetC,
                                        float precipitationScale,
                                        float moistureScale,
                                        float extraDroughtStress) {
    if (!impl_) return;
    Impl& d = *impl_;
    d.state_.climateTemperatureOffsetC =
        std::clamp(finiteOr(temperatureOffsetC, 0.0f), -25.0f, 25.0f);
    d.state_.climatePrecipitationScale =
        std::clamp(finiteOr(precipitationScale, 1.0f), 0.1f, 4.0f);
    d.state_.climateMoistureScale =
        std::clamp(finiteOr(moistureScale, 1.0f), 0.1f, 4.0f);
    d.state_.climateDroughtStress =
        std::clamp(finiteOr(extraDroughtStress, 0.0f), 0.0f, 1.0f);
    d.updateNicheGrid(d.state_.timeYears);
    d.metricsCache_.clear();
}
float EcologicalWorld::climateTemperatureOffsetC() const {
    return impl_->state_.climateTemperatureOffsetC;
}
float EcologicalWorld::climatePrecipitationScale() const {
    return impl_->state_.climatePrecipitationScale;
}
float EcologicalWorld::climateMoistureScale() const {
    return impl_->state_.climateMoistureScale;
}
float EcologicalWorld::climateDroughtStress() const {
    return impl_->state_.climateDroughtStress;
}

void EcologicalWorld::setDetailFocus(glm::vec2 center,
                                     float detailedRadiusMeters,
                                     float cohortRadiusMeters) {
    if (!impl_ || !impl_->initialized_ || !impl_->valid_) return;
    Impl& d = *impl_;
    d.config_.hierarchicalSimulation = true;
    d.config_.detailCenterX = std::clamp(finiteOr(center.x, 0.0f), -65536.0f, 65536.0f);
    d.config_.detailCenterZ = std::clamp(finiteOr(center.y, 0.0f), -65536.0f, 65536.0f);
    d.config_.detailedRadiusMeters =
        std::clamp(finiteOr(detailedRadiusMeters, 512.0f), 0.0f, 8192.0f);
    d.config_.cohortRadiusMeters =
        std::clamp(finiteOr(cohortRadiusMeters, 1536.0f), 0.0f, 16384.0f);
    if (d.config_.cohortRadiusMeters < d.config_.detailedRadiusMeters)
        d.config_.cohortRadiusMeters = d.config_.detailedRadiusMeters;
    for (int row = 0; row < d.rows_; ++row) {
        for (int col = 0; col < d.cols_; ++col) {
            const float dx = d.cellX(col) + d.step_ * 0.5f -
                             d.config_.detailCenterX;
            const float dz = d.cellZ(row) + d.step_ * 0.5f -
                             d.config_.detailCenterZ;
            const float dist = std::sqrt(dx * dx + dz * dz);
            const EcologicalRepresentation desired =
                !d.config_.hierarchicalSimulation ||
                        dist <= d.config_.detailedRadiusMeters
                    ? EcologicalRepresentation::Detailed
                    : dist <= d.config_.cohortRadiusMeters
                          ? EcologicalRepresentation::Cohort
                          : EcologicalRepresentation::Statistical;
            d.convertCell(col, row, desired);
        }
    }
    d.state_.revision++;
    d.rebuildDerived();
    d.updateNicheGrid(d.state_.timeYears);
    d.metricsCache_.clear();
}

EcologicalRepresentation EcologicalWorld::representationAt(float x,
                                                          float z) const {
    if (!impl_ || !impl_->valid_) return EcologicalRepresentation::Detailed;
    int col = 0, row = 0;
    if (!impl_->cellCoords(x, z, col, row))
        return EcologicalRepresentation::Detailed;
    return static_cast<EcologicalRepresentation>(
        impl_->state_.representation[impl_->indexOf(col, row)]);
}

bool EcologicalWorld::convertCellRepresentation(
    int col, int row, EcologicalRepresentation representation) {
    if (!impl_ || !impl_->valid_) return false;
    if (col < 0 || row < 0 || col >= impl_->cols_ || row >= impl_->rows_ ||
        static_cast<int>(representation) >=
            static_cast<int>(EcologicalRepresentation::Count))
        return false;
    impl_->convertCell(col, row, representation);
    impl_->state_.revision++;
    impl_->rebuildDerived();
    impl_->updateNicheGrid(impl_->state_.timeYears);
    impl_->metricsCache_.clear();
    return true;
}

bool EcologicalWorld::rebuildRegion(float minX, float minZ, float maxX,
                                    float maxZ) {
    if (!impl_ || !impl_->valid_ || !std::isfinite(minX) ||
        !std::isfinite(minZ) || !std::isfinite(maxX) ||
        !std::isfinite(maxZ))
        return false;
    if (maxX < minX) std::swap(minX, maxX);
    if (maxZ < minZ) std::swap(minZ, maxZ);
    const glm::vec3 mn = impl_->bounds_.getMin();
    const glm::vec3 mx = impl_->bounds_.getMax();
    if (maxX < mn.x || minX > mx.x || maxZ < mn.z || minZ > mx.z)
        return false;
    const int minCol = std::clamp(
        static_cast<int>(std::floor((minX - mn.x) / impl_->step_)), 0,
        impl_->cols_ - 1);
    const int maxCol = std::clamp(
        static_cast<int>(std::floor((maxX - mn.x) / impl_->step_)), 0,
        impl_->cols_ - 1);
    const int minRow = std::clamp(
        static_cast<int>(std::floor((minZ - mn.z) / impl_->step_)), 0,
        impl_->rows_ - 1);
    const int maxRow = std::clamp(
        static_cast<int>(std::floor((maxZ - mn.z) / impl_->step_)), 0,
        impl_->rows_ - 1);
    impl_->sampleEnvironmentRegion(minCol, minRow, maxCol, maxRow);
    // Persistent state outside the requested rectangle is untouched; derived
    // caches are recomputed only for affected cells (and their 3x3 pressure
    // ring) instead of rescanning the entire environment/derived world.
    impl_->rebuildDerivedRegion(minCol, minRow, maxCol, maxRow);
    impl_->updateNicheGridRegion(impl_->state_.timeYears, minCol, minRow,
                                 maxCol, maxRow);
    impl_->state_.revision++;
    impl_->metricsCache_.clear();
    return true;
}

EcologicalMetrics EcologicalWorld::computeMetrics(
    float regionSizeMeters) const {
    if (!impl_ || !impl_->valid_) return {};
    if (!(regionSizeMeters > 0.0f))
        return computeMetricsInRegion(impl_->bounds_.getMin().x,
                                      impl_->bounds_.getMin().z,
                                      impl_->bounds_.getMax().x,
                                      impl_->bounds_.getMax().z);
    const float half = 0.5f * regionSizeMeters;
    const float cx = 0.5f * (impl_->bounds_.getMin().x +
                             impl_->bounds_.getMax().x);
    const float cz = 0.5f * (impl_->bounds_.getMin().z +
                             impl_->bounds_.getMax().z);
    return computeMetricsInRegion(cx - half, cz - half, cx + half, cz + half);
}

EcologicalMetrics EcologicalWorld::computeMetricsInRegion(
    float minX, float minZ, float maxX, float maxZ) const {
    EcologicalMetrics empty;
    if (!impl_ || !impl_->valid_ || !std::isfinite(minX) ||
        !std::isfinite(minZ) || !std::isfinite(maxX) || !std::isfinite(maxZ))
        return empty;
    if (maxX < minX) std::swap(minX, maxX);
    if (maxZ < minZ) std::swap(minZ, maxZ);
    if (!(maxX > minX) || !(maxZ > minZ)) return empty;
    minX = std::clamp(minX, impl_->bounds_.getMin().x,
                      impl_->bounds_.getMax().x);
    maxX = std::clamp(maxX, impl_->bounds_.getMin().x,
                      impl_->bounds_.getMax().x);
    minZ = std::clamp(minZ, impl_->bounds_.getMin().z,
                      impl_->bounds_.getMax().z);
    maxZ = std::clamp(maxZ, impl_->bounds_.getMin().z,
                      impl_->bounds_.getMax().z);
    char key[160];
    std::snprintf(key, sizeof(key), "%.2f:%.2f:%.2f:%.2f",
                  minX, minZ, maxX, maxZ);
    const std::string cacheKey(key);
    auto it = impl_->metricsCache_.find(cacheKey);
    if (it != impl_->metricsCache_.end() &&
        it->second.first == impl_->state_.revision) {
        ++impl_->metricsCacheHits_;
        return it->second.second;
    }
    EcologicalMetrics m = impl_->computeMetricsInBounds(
        minX, minZ, maxX, maxZ,
        std::max(maxX - minX, maxZ - minZ));
    impl_->metricsCache_[cacheKey] = {impl_->state_.revision, m};
    return m;
}

void EcologicalWorld::clearMetricsCache() const {
    if (!impl_) return;
    impl_->metricsCache_.clear();
    impl_->metricsCacheHits_ = 0u;
}
std::size_t EcologicalWorld::metricsCacheHits() const {
    return impl_ ? impl_->metricsCacheHits_ : 0u;
}

std::shared_ptr<const EcologicalRenderSnapshot>
EcologicalWorld::createRenderSnapshot() const {
    auto snap = std::make_shared<EcologicalRenderSnapshot>();
    if (!impl_ || !impl_->valid_) return snap;
    const Impl& d = *impl_;
    const std::size_t n = d.cellCount();
    const std::size_t sCount = d.speciesCount();
    snap->valid_ = true;
    snap->revision_ = d.state_.revision;
    snap->seed_ = d.config_.seed;
    snap->worldTimeYears_ = d.state_.timeYears;
    snap->bounds_ = d.bounds_;
    snap->waterLevel_ = d.waterLevel_;
    snap->step_ = d.step_;
    snap->cols_ = d.cols_;
    snap->rows_ = d.rows_;
    snap->groundCoverDensity_.resize(n, 0.0f);
    snap->understoryLight_ = d.cellUnderstoryLight_;
    snap->groundTint_.resize(n, glm::vec3(0.25f, 0.45f, 0.16f));
    snap->groundSpecies_.resize(n, 0u);
    snap->treeDensity_ = d.treeDensity_;
    snap->treeHeight_ = d.treeHeight_;
    snap->treeHealth_ = d.treeHealth_;
    snap->groundSpeciesMask_.clear();
    for (std::size_t s = 0; s < sCount && s < 32u; ++s)
        if (d.speciesEnabled(s)) snap->groundSpeciesMask_.push_back(
            static_cast<std::uint32_t>(s));
    for (std::size_t cell = 0; cell < n; ++cell) {
        snap->groundCoverDensity_[cell] = clamp01(
            d.cellGrass_[cell] + 0.65f * d.cellGround_[cell] +
            0.45f * d.cellShrub_[cell]);
        snap->groundTint_[cell] = d.cellGroundTint_[cell];
        snap->groundSpecies_[cell] = d.cellDominantSpecies_[cell];
    }
    auto addTree = [&](std::uint64_t id, std::size_t species, float x,
                       float z, float elevation, float age, float height,
                       float health, bool dead) {
        if (species >= sCount || dead) return;
        const EcosystemSpeciesProfile& p = d.profiles_[species];
        if (!isTreeSpecies(p) || p.treeFamily < 0 ||
            p.treeFamily >= kMaxTreeFamilies)
            return;
        EcologicalRenderTree t;
        t.organismId = id;
        t.position = glm::vec2(x, z);
        t.elevationMeters = elevation;
        t.speciesIndex = static_cast<std::uint32_t>(species);
        t.treeFamily = p.treeFamily;
        t.generation = generationForAge(p, age);
        t.health = clamp01(health);
        t.ageYears = age;
        t.heightMeters = height;
        t.scale = std::clamp(0.62f + 0.55f *
                                 clamp01(height / std::max(p.matureHeightMeters, 0.5f)),
                             0.50f, 1.35f);
        t.dead = false;
        snap->renderTrees_.push_back(t);
    };
    for (const EcologicalOrganism& o : d.state_.organisms) {
        if (o.dead || o.speciesIndex >= sCount) continue;
        addTree(o.id, o.speciesIndex, o.position.x, o.position.y,
                o.elevationMeters, o.ageYears, o.heightMeters, o.health,
                false);
    }
    std::size_t cohortSeq = 0u;
    for (const EcologicalCohort& c : d.state_.cohorts) {
        if (c.count == 0u || c.speciesIndex >= sCount ||
            c.cellCol < 0 || c.cellRow < 0 || c.cellCol >= d.cols_ ||
            c.cellRow >= d.rows_)
            continue;
        const EcosystemSpeciesProfile& p = d.profiles_[c.speciesIndex];
        if (!isTreeSpecies(p) || p.treeFamily < 0 ||
            p.treeFamily >= kMaxTreeFamilies)
            continue;
        const std::size_t reps = std::min<std::uint32_t>(
            c.count, 64u);
        for (std::size_t k = 0; k < reps; ++k) {
            const std::uint64_t h = hashCombine(
                splitmix64(static_cast<std::uint64_t>(d.config_.seed) ^
                           c.id ^ static_cast<std::uint64_t>(k + 1u)),
                static_cast<std::uint64_t>(cohortSeq++));
            const float x = std::clamp(
                d.cellX(c.cellCol) +
                    (0.08f + 0.84f * hash01(h)) * d.step_,
                d.bounds_.getMin().x + 0.1f, d.bounds_.getMax().x - 0.1f);
            const float z = std::clamp(
                d.cellZ(c.cellRow) +
                    (0.08f + 0.84f * hash01(hashCombine(h, 0x77u))) * d.step_,
                d.bounds_.getMin().z + 0.1f, d.bounds_.getMax().z - 0.1f);
            const std::size_t cell = d.indexOf(c.cellCol, c.cellRow);
            addTree(c.id ^ (static_cast<std::uint64_t>(k + 1u) << 40u),
                    c.speciesIndex, x, z, d.env_[cell].elevationMeters,
                    c.meanAgeYears + (hash01(hashCombine(h, 0x81u)) - 0.5f) *
                                         c.ageSpreadYears,
                    std::max(0.02f, c.meanHeightMeters +
                        (hash01(hashCombine(h, 0x82u)) - 0.5f) *
                            c.heightSpreadMeters),
                    c.meanHealth, false);
        }
    }
    std::sort(snap->renderTrees_.begin(), snap->renderTrees_.end(),
              [](const EcologicalRenderTree& a, const EcologicalRenderTree& b) {
                  if (a.treeFamily != b.treeFamily)
                      return a.treeFamily < b.treeFamily;
                  if (a.organismId != b.organismId)
                      return a.organismId < b.organismId;
                  if (a.position.x != b.position.x)
                      return a.position.x < b.position.x;
                  return a.position.y < b.position.y;
              });
    return snap;
}

std::string EcologicalWorld::serialize() const {
    std::string out;
    if (impl_) impl_->writeJson(out);
    return out;
}

bool EcologicalWorld::deserialize(
    const std::string& json,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation,
    const EcosystemField* ecosystem,
    std::vector<EcosystemSpeciesProfile> profiles) {
    if (!impl_) impl_ = std::make_unique<Impl>();
    if (!profiles.empty())
        impl_->profiles_ = std::move(profiles);
    else if (impl_->profiles_.empty())
        impl_->profiles_ = defaultEcosystemSpeciesProfiles();
    for (EcosystemSpeciesProfile& p : impl_->profiles_) p.sanitize();
    if (!impl_->readJson(json, std::move(environment), surfaceFormation,
                         ecosystem, false))
        return false;
    impl_->initialState_ = impl_->state_;
    return true;
}

float EcologicalWorld::peakBiomassKgPerCell() const {
    return impl_ ? std::max(1.0f, impl_->peakBiomass_) : 1.0f;
}
float EcologicalWorld::peakDeadwoodKgPerCell() const {
    return impl_ ? std::max(1.0f, impl_->peakDeadwood_) : 1.0f;
}
float EcologicalWorld::peakSeedBankPerCell() const {
    return impl_ ? std::max(0.01f, impl_->peakSeedBank_) : 0.01f;
}
float EcologicalWorld::totalBiomassKg() const {
    if (!impl_) return 0.0f;
    float total = 0.0f;
    for (float b : impl_->cellBiomass_) total += b;
    return total;
}
float EcologicalWorld::totalCarbonKg() const {
    if (!impl_) return 0.0f;
    float total = 0.0f;
    for (float c : impl_->cellCarbon_) total += c;
    return total;
}
float EcologicalWorld::meanCanopyCoverage() const {
    if (!impl_ || impl_->cellCanopy_.empty()) return 0.0f;
    double sum = 0.0;
    for (float v : impl_->cellCanopy_) sum += v;
    return static_cast<float>(sum / impl_->cellCanopy_.size());
}
float EcologicalWorld::meanHealth() const {
    if (!impl_ || impl_->cellHealth_.empty()) return 0.0f;
    double sum = 0.0;
    double weight = 0.0;
    for (std::size_t i = 0; i < impl_->cellHealth_.size(); ++i) {
        if (impl_->cellBiomass_[i] <= 1.0e-5f) continue;
        sum += impl_->cellHealth_[i] * impl_->cellBiomass_[i];
        weight += impl_->cellBiomass_[i];
    }
    return weight > 1.0e-5 ? static_cast<float>(sum / weight) : 0.0f;
}
float EcologicalWorld::meanStress() const {
    if (!impl_ || impl_->cellStress_.empty()) return 0.0f;
    double sum = 0.0;
    double weight = 0.0;
    for (std::size_t i = 0; i < impl_->cellStress_.size(); ++i) {
        if (impl_->cellBiomass_[i] <= 1.0e-5f) continue;
        sum += impl_->cellStress_[i] * impl_->cellBiomass_[i];
        weight += impl_->cellBiomass_[i];
    }
    return weight > 1.0e-5 ? static_cast<float>(sum / weight) : 0.0f;
}

std::size_t EcologicalWorld::memoryBytes() const {
    if (!impl_) return sizeof(*this);
    const Impl& d = *impl_;
    std::size_t bytes = sizeof(*this) + sizeof(Impl);
    auto addVec = [&](const auto& v) {
        bytes += v.capacity() *
                 sizeof(typename std::decay_t<decltype(v)>::value_type);
    };
    addVec(d.env_);
    addVec(d.profiles_);
    auto addState = [&](const Impl::StateData& s) {
        addVec(s.organisms);
        addVec(s.cohorts);
        addVec(s.seedBank);
        addVec(s.pollinationService);
        addVec(s.litterKg);
        addVec(s.deadwoodKg);
        addVec(s.soilNutrient);
        addVec(s.soilOrganicCarbonKg);
        addVec(s.disturbanceHistory);
        addVec(s.disturbanceAge);
        addVec(s.representation);
        addVec(s.disturbanceRecords);
    };
    auto addStateNonConst = [&](const Impl::StateData& s) { addState(s); };
    addStateNonConst(d.state_);
    addStateNonConst(d.initialState_);
    addVec(d.checkpoints_);
    addVec(d.niche_);
    addVec(d.cellBiomass_);
    addVec(d.cellCarbon_);
    addVec(d.cellCanopy_);
    addVec(d.cellCanopyHeight_);
    addVec(d.cellRoot_);
    addVec(d.cellHealth_);
    addVec(d.cellStress_);
    addVec(d.cellDeadwood_);
    addVec(d.cellLitter_);
    addVec(d.cellSeedBank_);
    addVec(d.cellRegeneration_);
    addVec(d.cellMortality_);
    addVec(d.cellMeanAge_);
    addVec(d.cellGrass_);
    addVec(d.cellShrub_);
    addVec(d.cellGround_);
    addVec(d.cellUnderstoryLight_);
    addVec(d.cellSuccession_);
    addVec(d.cellBiodiversity_);
    addVec(d.cellSpeciesRichness_);
    addVec(d.cellDominantSpecies_);
    addVec(d.cellGroundTint_);
    addVec(d.cellSpeciesBiomass_);
    addVec(d.cellSpeciesCount_);
    addVec(d.cellOrganismCount_);
    addVec(d.cellCohortCount_);
    addVec(d.cellCohortPopulation_);
    addVec(d.cellDeadCount_);
    addVec(d.treeDensity_);
    addVec(d.treeHeight_);
    addVec(d.treeHealth_);
    addVec(d.localCrowd_);
    addVec(d.localRoot_);
    addVec(d.cellSoilUptake_);
    return bytes;
}
