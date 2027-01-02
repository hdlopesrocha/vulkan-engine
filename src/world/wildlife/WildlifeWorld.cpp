#include "src/world/wildlife/WildlifeWorld.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <numeric>
#include <string>
#include <utility>
#include <unordered_map>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/ecology/EcologicalAnimalImpact.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/hydrology/HydrologySample.hpp"
#include "src/world/wildlife/WildlifeActivity.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeEnvironmentSample.hpp"
#include "src/world/wildlife/WildlifeSex.hpp"
#include "src/world/wildlife/WildlifeSpatialGrid.hpp"
#include "src/world/wildlife/WildlifeInsectFoodProvider.hpp"

namespace {

using Clock = std::chrono::steady_clock;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDaysPerYear = 365.25f;
// Coarse-step movement compression: one simulated year advances locomotion by
// this many seconds at the species real-world speed so monthly ecological
// steps move animals meaningful distances inside home ranges/migration routes
// without teleporting. Documented as a biological/temporal approximation.
constexpr float kMotionSecondsPerYear = 250.0f;
// Ecological biomass is a coarse per-cell living-biomass index. Daily intake
// requirements are converted to the same ecological removal units by this
// calibrated scale; hunger/energy ratios are scale-invariant while actual
// EcologicalWorld biomass is still removed proportionally (bounded per cell).
constexpr float kForageScale = 0.01f;
constexpr std::size_t kMaxCheckpoints = 12u;
constexpr std::size_t kMaxDisturbanceRecords = 64u;
constexpr std::size_t kMaxMigrationRoutes = 256u;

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
std::uint64_t seedFor(std::uint32_t worldSeed, int region, int species,
                      int subsystem, int attempt = 0) {
    std::uint64_t h = splitmix64(static_cast<std::uint64_t>(worldSeed) ^
                                 0x57494C4445E45515ull);
    h = hashCombine(h, static_cast<std::uint64_t>(
                          static_cast<std::int64_t>(region)));
    h = hashCombine(h, static_cast<std::uint64_t>(species + 1));
    h = hashCombine(h, static_cast<std::uint64_t>(subsystem + 1));
    h = hashCombine(h, static_cast<std::uint64_t>(attempt + 1));
    return h;
}
float seasonPosition4(double timeYears) {
    const double phase = std::fmod(std::max(0.0, timeYears), 1.0);
    return static_cast<float>(phase) * 4.0f;
}
float season01(double timeYears) {
    const float phase = static_cast<float>(
        std::fmod(std::max(0.0, timeYears), 1.0));
    return 0.5f - 0.5f * std::cos(2.0f * kPi * phase);
}
float temperatureSeasonC(double timeYears) {
    return (season01(timeYears) - 0.5f) * 12.0f;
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
void setString(geojson::Value& obj, const char* key,
               const std::string& value) {
    geojson::Value n;
    n.type = geojson::Value::Type::String;
    n.string = value;
    documentJsonSetMember(obj, key, std::move(n));
}
double readNumber(const geojson::Value& obj, const char* key, double def) {
    double v = def;
    if (!documentJsonReadNumber(obj, key, v) || !std::isfinite(v)) return def;
    return v;
}
bool readBool(const geojson::Value& obj, const char* key, bool def) {
    bool v = def;
    if (!documentJsonReadBool(obj, key, v)) return def;
    return v;
}
std::string readString(const geojson::Value& obj, const char* key,
                       const std::string& def) {
    std::string v;
    if (!documentJsonReadString(obj, key, v)) return def;
    return v;
}
float readFloat(const geojson::Value& obj, const char* key, float def) {
    return static_cast<float>(readNumber(obj, key, static_cast<double>(def)));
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
std::string makeWildlifeWorldId(std::uint32_t seed,
                                const BoundingBox& bounds,
                                float regionSize, float resolution) {
    std::uint64_t h = splitmix64(static_cast<std::uint64_t>(seed) ^
                                 0x57494C4445E45515ull);
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    const float values[8] = {mn.x, mn.y, mn.z, mx.x, mx.y, mx.z,
                             regionSize, resolution};
    for (float v : values) {
        const std::int64_t q = static_cast<std::int64_t>(
            std::llround(static_cast<double>(v) * 1000.0));
        h = hashCombine(h, static_cast<std::uint64_t>(q));
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%016llx",
                  static_cast<unsigned long long>(h));
    return std::string(buffer);
}

} // namespace

struct WildlifeWorld::Impl {
    struct StateData {
        std::vector<WildlifeAnimal> animals;
        std::vector<WildlifeCohort> cohorts;
        std::vector<WildlifeGroup> groups;
        std::vector<WildlifeCarcass> carcasses;
        std::vector<WildlifeMigrationRoute> routes;
        std::vector<WildlifeDisturbanceRecord> disturbanceRecords;
        std::vector<std::uint8_t> regionRepresentation;
        std::vector<std::uint8_t> regionLoaded;
        std::uint32_t nextAnimalId = 1u;
        std::uint32_t nextCohortId = 1u;
        std::uint32_t nextGroupId = 1u;
        std::uint32_t nextCarcassId = 1u;
        std::uint32_t nextRouteId = 1u;
        std::uint32_t nextDisturbanceId = 1u;
        std::uint64_t revision = 0u;
        double timeYears = 0.0;
        int stepsCompleted = 0;
        float climateTemperatureOffsetC = 0.0f;
        float climatePrecipitationScale = 1.0f;
        float climateMoistureScale = 1.0f;
        float climateDroughtStress = 0.0f;
        std::uint64_t births = 0u;
        std::uint64_t deaths = 0u;
        std::uint64_t predationDeaths = 0u;
        std::uint64_t starvationDeaths = 0u;
        std::uint64_t dehydrationDeaths = 0u;
        std::uint64_t diseaseDeaths = 0u;
        std::uint64_t ageDeaths = 0u;
        std::uint64_t migrationsStarted = 0u;
        std::uint64_t matings = 0u;
    };

    WildlifeConfig config_;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 64.0f;
    float regionSize_ = 512.0f;
    int regionCols_ = 1;
    int regionRows_ = 1;
    int cols_ = 1;
    int rows_ = 1;
    std::string worldId_;
    bool valid_ = false;
    bool initialized_ = false;
    bool paused_ = false;
    bool cancelled_ = false;
    std::string lastError_;
    double stepYears_ = 1.0 / 12.0;
    std::shared_ptr<const EnvironmentalField> environment_;
    const SurfaceFormationField* surfaceFormation_ = nullptr;
    EcologicalWorld* ecology_ = nullptr;
    std::vector<WildlifeSpeciesProfile> profiles_;
    std::vector<std::vector<std::uint32_t>> preyIndices_;
    std::vector<std::vector<std::uint32_t>> predatorIndices_;
    std::vector<int> dispersedPlantIndex_;
    WildlifeInsectFoodProvider* insectFoodProvider_ = nullptr;

    StateData state_;
    StateData initialState_;
    std::vector<WildlifeCheckpoint> checkpoints_;

    // Derived per-region aggregates for O(1) samples/debug maps.
    std::vector<std::uint32_t> regionAnimalCount_;
    std::vector<std::uint32_t> regionCohortPopulation_;
    std::vector<std::uint32_t> regionGroupCount_;
    std::vector<std::uint32_t> regionCarcassCount_;
    std::vector<float> regionBiomass_;
    std::vector<float> regionHealthSum_;
    std::vector<float> regionEnergySum_;
    std::vector<float> regionHungerSum_;
    std::vector<float> regionHydrationSum_;
    std::vector<float> regionStressSum_;
    std::vector<float> regionWeight_;
    std::vector<float> regionSpeciesBiomass_;
    std::vector<float> regionSpeciesCount_;
    std::vector<std::uint8_t> regionDominantSpecies_;
    std::vector<std::uint32_t> regionSpeciesRichness_;

    struct PendingImpact {
        glm::vec2 pos{0.0f};
        EcologicalAnimalImpact impact;
    };
    std::map<std::uint64_t, PendingImpact> pendingImpacts_;

    void queueImpact(glm::vec2 pos, const EcologicalAnimalImpact& impact) {
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) return;
        const float cell = (ecology_ && ecology_->valid() &&
                            ecology_->cellStepMeters() > 0.0f)
            ? std::max(4.0f, ecology_->cellStepMeters())
            : std::max(8.0f, config_.resolutionMeters);
        const glm::vec3 mn = bounds_.getMin();
        const int col = static_cast<int>(std::floor((pos.x - mn.x) / cell));
        const int row = static_cast<int>(std::floor((pos.y - mn.z) / cell));
        const std::uint64_t key =
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(col)) << 32u) |
            static_cast<std::uint32_t>(row);
        auto [it, inserted] = pendingImpacts_.try_emplace(key);
        if (inserted) {
            it->second.pos = pos;
            it->second.impact = impact;
        } else {
            auto& dst = it->second.impact;
            dst.grazeDemandKg += impact.grazeDemandKg;
            dst.browseDemandKg += impact.browseDemandKg;
            dst.seedDepositAmount += impact.seedDepositAmount;
            if (impact.seedSpeciesIndex >= 0) dst.seedSpeciesIndex = impact.seedSpeciesIndex;
            dst.nutrientDepositKg += impact.nutrientDepositKg;
            dst.soilDisturbance += impact.soilDisturbance;
            dst.pollinationBoost += impact.pollinationBoost;
            dst.litterDepositKg += impact.litterDepositKg;
        }
    }
    void flushImpacts() {
        if (ecology_ && ecology_->valid()) {
            for (const auto& [key, pending] : pendingImpacts_)
                ecology_->applyAnimalImpact(pending.pos.x, pending.pos.y,
                                            pending.impact);
        }
        pendingImpacts_.clear();
    }

    // Scratch spatial grid for local perception/group/obstacle queries.
    mutable WildlifeSpatialGrid spatialGrid_;
    std::vector<std::uint32_t> scratchIndices_;
    std::vector<std::uint32_t> scratchIndices2_;

    mutable std::map<std::string, std::pair<std::uint64_t, WildlifeMetrics>>
        metricsCache_;
    mutable std::size_t metricsCacheHits_ = 0u;

    std::size_t regionCount() const {
        return static_cast<std::size_t>(regionCols_) *
               static_cast<std::size_t>(regionRows_);
    }
    std::size_t speciesCount() const { return profiles_.size(); }
    bool speciesEnabled(std::size_t s) const {
        return s < profiles_.size() && s < 32u &&
               ((config_.enabledSpeciesMask >> s) & 1u) != 0u;
    }
    std::size_t enabledSpeciesCount() const {
        std::size_t count = 0;
        for (std::size_t s = 0; s < profiles_.size() && s < 32u; ++s)
            if ((config_.enabledSpeciesMask >> s) & 1u) ++count;
        return count;
    }
    int regionCol(float x) const {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float cx = std::clamp(x, mn.x, mx.x - 1.0e-3f);
        return std::clamp(static_cast<int>(
            std::floor((cx - mn.x) / regionSize_)), 0, regionCols_ - 1);
    }
    int regionRow(float z) const {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float cz = std::clamp(z, mn.z, mx.z - 1.0e-3f);
        return std::clamp(static_cast<int>(
            std::floor((cz - mn.z) / regionSize_)), 0, regionRows_ - 1);
    }
    int regionIndex(float x, float z) const {
        return regionRow(z) * regionCols_ + regionCol(x);
    }
    glm::vec2 regionCenter(int regionIndex) const {
        const int col = regionIndex % std::max(1, regionCols_);
        const int row = regionIndex / std::max(1, regionCols_);
        const glm::vec3 mn = bounds_.getMin();
        return glm::vec2(
            mn.x + (static_cast<float>(col) + 0.5f) * regionSize_,
            mn.z + (static_cast<float>(row) + 0.5f) * regionSize_);
    }
    float regionArea() const {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float w = std::max(1.0f, mx.x - mn.x);
        const float d = std::max(1.0f, mx.z - mn.z);
        return (w / std::max(1, regionCols_)) *
               (d / std::max(1, regionRows_));
    }
    bool sampleEnvironment(float x, float z,
                           WildlifeEnvironmentSample& out) const;
    float habitatSuitability(const WildlifeSpeciesProfile& p,
                             const WildlifeEnvironmentSample& e) const;
    float foodAvailability(const WildlifeSpeciesProfile& p,
                           const WildlifeEnvironmentSample& e) const;
    void resolveRelationships();
    void rebuildDerived();
    void applyRepresentationTransitions();
    void spawnInitialPopulation();
    bool convertRegion(int regionIndex, WildlifeRepresentation desired);
    bool cellInBounds(float x, float z) const {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        return x >= mn.x && x <= mx.x && z >= mn.z && z <= mx.z;
    }
    std::uint64_t hashAnimal(const WildlifeAnimal& a, int step,
                             int subsystem) const {
        return hashCombine(
            hashCombine(splitmix64(static_cast<std::uint64_t>(config_.seed) ^
                                   a.id),
                        static_cast<std::uint64_t>(step + 1)),
            static_cast<std::uint64_t>(subsystem + 1));
    }
    std::uint64_t hashCohort(const WildlifeCohort& c, int step,
                             int subsystem) const {
        return hashCombine(
            hashCombine(splitmix64(static_cast<std::uint64_t>(config_.seed) ^
                                   c.id),
                        static_cast<std::uint64_t>(step + 1)),
            static_cast<std::uint64_t>(subsystem + 1));
    }

    void resetDerived();
    bool runStepImpl(int stepNumber);
    bool writeJson(std::string& out) const;
    bool readJson(const std::string& json,
                  std::shared_ptr<const EnvironmentalField> environment,
                  const SurfaceFormationField* surfaceFormation,
                  EcologicalWorld* ecology, bool keepCheckpoints);
    WildlifeMetrics computeMetricsInBounds(float minX, float minZ, float maxX,
                                           float maxZ) const;
};

// ── Environment and species queries ───────────────────────────────────────
bool WildlifeWorld::Impl::sampleEnvironment(
    float x, float z, WildlifeEnvironmentSample& out) const {
    out = WildlifeEnvironmentSample{};
    if (!environment_ || !environment_->valid() || !std::isfinite(x) ||
        !std::isfinite(z))
        return false;
    EnvironmentProperty mask = EnvironmentProperty::Elevation;
    mask = mask | EnvironmentProperty::Slope;
    mask = mask | EnvironmentProperty::Orientation;
    mask = mask | EnvironmentProperty::Moisture;
    mask = mask | EnvironmentProperty::GeologicalClass;
    mask = mask | EnvironmentProperty::SoilClass;
    mask = mask | EnvironmentProperty::SoilDepth;
    mask = mask | EnvironmentProperty::RockExposure;
    mask = mask | EnvironmentProperty::FlowDirection;
    mask = mask | EnvironmentProperty::FlowAccumulation;
    mask = mask | EnvironmentProperty::Watershed;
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
    EnvironmentFieldSample s;
    if (!environment_->sample(x, z, mask, s)) return false;
    out.valid = true;
    out.elevationMeters = finiteOr(s.elevationMeters, waterLevel_);
    out.normal = s.normal;
    if (glm::length(out.normal) < 1.0e-5f) out.normal = glm::vec3(0, 1, 0);
    out.normal = glm::normalize(out.normal);
    out.slope = std::max(0.0f, finiteOr(s.slope, 0.0f));
    out.moisture = clamp01(s.moisture);
    out.temperatureC = 12.0f - std::max(0.0f, out.elevationMeters -
                                                waterLevel_) * 0.0065f;
    out.precipitationMmPerYear = 800.0f;
    out.windExposure = 0.3f;
    out.snowCoverage = 0.0f;
    const auto& climateField = environment_->climateField();
    if (climateField && climateField->valid()) {
        ClimateQueryState query = climateField->queryFromConfig();
        query.seasonPosition = seasonPosition4(state_.timeYears);
        query.temperatureOffsetC = state_.climateTemperatureOffsetC;
        query.precipitationIntensity = state_.climatePrecipitationScale;
        ClimateSample cs;
        if (climateField->sample(x, z, query, cs) && cs.valid) {
            out.climateAvailable = true;
            out.temperatureC = cs.temperatureC +
                               temperatureSeasonC(state_.timeYears);
            out.precipitationMmPerYear = std::max(
                0.0f, cs.precipitationMmPerYear *
                          state_.climatePrecipitationScale);
            out.windExposure = clamp01(cs.windExposure);
            out.snowCoverage = clamp01(cs.snowCoverage);
            out.moisture = clamp01(0.55f * out.moisture +
                                   0.45f * cs.soilMoisture);
        }
    } else if (s.climateAvailable) {
        out.climateAvailable = true;
        out.temperatureC = s.climate.temperatureC +
                           state_.climateTemperatureOffsetC +
                           temperatureSeasonC(state_.timeYears);
        out.precipitationMmPerYear = std::max(
            0.0f, s.climate.precipitationMmPerYear *
                      state_.climatePrecipitationScale);
        out.windExposure = clamp01(s.climate.windExposure);
        out.snowCoverage = clamp01(s.climate.snowCoverage);
        out.moisture = clamp01(0.55f * out.moisture +
                               0.45f * s.climate.soilMoisture);
    } else {
        out.temperatureC += state_.climateTemperatureOffsetC +
                            temperatureSeasonC(state_.timeYears);
        out.precipitationMmPerYear *= state_.climatePrecipitationScale;
    }
    out.moisture = clamp01(out.moisture * state_.climateMoistureScale);
    out.hydrologyAvailable = s.hydrologyAvailable;
    if (s.hydrologyAvailable) {
        out.waterProximity = clamp01(s.hydrology.waterProximity);
        out.wetland = clamp01(s.hydrology.wetlandSuitability);
        out.floodSusceptibility = clamp01(s.hydrology.floodSusceptibility);
        out.waterBody = s.hydrology.waterBody || s.hydrology.lake ||
                        s.hydrology.ocean;
        out.moisture = clamp01(std::max(
            out.moisture, 0.5f * out.moisture +
                              0.5f * clamp01(s.hydrology.hydrologyMoisture)));
    } else {
        const float above = std::max(0.0f, out.elevationMeters - waterLevel_);
        out.waterProximity = clamp01(std::exp(-above / 45.0f));
        out.waterBody = out.elevationMeters <= waterLevel_ + 0.5f;
        out.wetland = clamp01((out.moisture - 0.55f) * 2.0f);
    }
    if (out.elevationMeters <= waterLevel_ + 0.5f) out.waterBody = true;
    out.waterAvailability = clamp01(std::max(
        out.waterBody ? 1.0f : 0.0f,
        std::max(out.waterProximity * 1.15f,
                 (out.moisture - 0.16f) * 1.25f)));
    out.waterAvailability *= (1.0f - 0.62f * state_.climateDroughtStress);
    out.waterAvailability = clamp01(out.waterAvailability);

    const float season = season01(state_.timeYears);
    const float seasonFactor = 0.55f + 0.45f * season;
    if (ecology_ && ecology_->valid()) {
        EcologicalSample es;
        if (ecology_->sample(x, z, es) && es.valid) {
            out.ecologyAvailable = true;
            // Both grass and herbaceous ground-cover layers are grazeable
            // (EcologicalWorld::applyAnimalImpact removes ground species
            // biomass for grazing); expose their combined cover so habitat
            // suitability and forage reflect the actual local resource.
            const float grassBiomass = std::max(0.0f, es.grassBiomassKg);
            const float groundBiomass = std::max(0.0f,
                                                 es.groundCoverBiomassKg);
            const float shrubBiomass = std::max(0.0f, es.shrubBiomassKg);
            const float canopyBiomass = std::max(0.0f, es.canopyBiomassKg);
            out.groundCover = clamp01(std::max(es.structuralCoverage[4],
                                               groundBiomass / 3.0f));
            out.grassCover = clamp01(std::max(es.structuralCoverage[5],
                (grassBiomass + 0.6f * groundBiomass) / 2.5f));
            out.shrubCover = clamp01(std::max(es.structuralCoverage[2],
                                              shrubBiomass / 3.0f));
            out.canopyCover = clamp01(es.structuralCoverage[0]);
            out.seedBank = std::max(0.0f, es.seedBank);
            out.soilFertility = clamp01(es.soilFertility);
            out.deadwoodKg = std::max(0.0f, es.deadwoodKg);
            out.forageGrassKg = std::max(0.0f,
                0.38f * grassBiomass + 0.22f * groundBiomass +
                0.02f * out.grassCover * seasonFactor);
            out.forageBrowseKg = std::max(0.0f,
                0.16f * shrubBiomass + 0.02f * canopyBiomass +
                0.02f * out.shrubCover);
            out.forageFruitKg = std::max(0.0f,
                0.06f * shrubBiomass * seasonFactor +
                0.022f * canopyBiomass * seasonFactor);
            out.forageSeedKg = std::max(0.0f,
                out.seedBank * 0.25f + 0.04f * grassBiomass);
            const float tempF = 1.0f - smoothstep(4.0f, 34.0f,
                std::abs(out.temperatureC - 18.0f));
            out.forageInsectKg = std::max(0.0f,
                (0.25f * grassBiomass + 0.60f * groundBiomass +
                 0.03f * shrubBiomass) *
                    (0.35f + 0.65f * tempF) *
                    (0.4f + 0.6f * out.soilFertility));
            out.forageAquaticKg = std::max(0.0f,
                (out.wetland * 0.8f + (out.waterBody ? 0.5f : 0.0f)) *
                    (0.5f * grassBiomass + groundBiomass +
                     0.05f * shrubBiomass));
        }
    }
    if (!out.ecologyAvailable) {
        out.grassCover = clamp01((0.10f + out.moisture * 0.90f) *
            (1.0f - clamp01(out.slope * 0.65f)) * seasonFactor *
            (1.0f - 0.45f * state_.climateDroughtStress));
        out.shrubCover = clamp01(out.grassCover * 0.38f);
        out.canopyCover = clamp01(out.moisture * 0.55f *
                                  (1.0f - clamp01(out.slope)));
        out.groundCover = clamp01(out.grassCover * 0.55f);
        out.seedBank = clamp01(out.grassCover * 0.5f);
        out.soilFertility = clamp01(0.35f + out.moisture * 0.45f);
        out.forageGrassKg = out.grassCover * 2.0f;
        out.forageBrowseKg = out.shrubCover * 1.5f +
                             out.canopyCover * 1.0f;
        out.forageFruitKg = out.canopyCover * 0.4f * seasonFactor;
        out.forageSeedKg = out.grassCover * 0.2f;
        out.forageInsectKg = out.groundCover * 0.5f *
                             (0.4f + 0.6f * seasonFactor);
        out.forageAquaticKg = (out.wetland * 0.8f +
                               (out.waterBody ? 0.5f : 0.0f)) *
                              out.grassCover * 0.5f;
    }
    out.shelterCover = clamp01(0.30f * out.grassCover +
                               0.65f * out.shrubCover +
                               0.55f * out.canopyCover);
    out.habitatSuitability = 0.5f;
    return true;
}

float WildlifeWorld::Impl::habitatSuitability(
    const WildlifeSpeciesProfile& p, const WildlifeEnvironmentSample& e) const {
    if (!e.valid) return 0.0f;
    const float tempF = rangeResponse(
        e.temperatureC, p.minTemperatureC, p.preferredMinTemperatureC,
        p.preferredMaxTemperatureC, p.maxTemperatureC);
    const float precipF = rangeResponse(
        e.precipitationMmPerYear, p.minPrecipitationMm,
        p.preferredMinPrecipitationMm, p.preferredMaxPrecipitationMm,
        p.maxPrecipitationMm);
    const float moistureF = rangeResponse(
        e.moisture, 0.02f, p.preferredMoistureMin, p.preferredMoistureMax,
        1.0f);
    const float elevationF = rangeResponse(
        e.elevationMeters, p.preferredElevationMinMeters - 600.0f,
        p.preferredElevationMinMeters, p.preferredElevationMaxMeters,
        p.preferredElevationMaxMeters + 800.0f);
    const float slopeF = 1.0f - smoothstep(p.maxSlope * 0.55f, p.maxSlope,
                                           e.slope);
    const float grassF = p.minGrassCover > 0.0f
        ? smoothstep(0.0f, std::max(0.05f, p.minGrassCover * 2.0f),
                     e.grassCover) : 1.0f;
    const float shrubF = p.minShrubCover > 0.0f
        ? smoothstep(0.0f, std::max(0.05f, p.minShrubCover * 2.0f),
                     e.shrubCover) : 1.0f;
    const float canopyF = p.minCanopyCover > 0.0f
        ? smoothstep(0.0f, std::max(0.05f, p.minCanopyCover * 2.0f),
                     e.canopyCover) : 1.0f;
    const float coverF = clamp01((1.0f - p.shelterCoverPreference) * 0.5f +
        p.shelterCoverPreference * (0.35f * e.grassCover +
                                    0.75f * e.shrubCover +
                                    0.65f * e.canopyCover + 0.25f));
    float waterF = 1.0f;
    if (p.waterProximityPreference > 0.55f) {
        waterF = clamp01(0.30f + 0.70f * e.waterProximity +
                         0.30f * p.wetlandAffinity * e.wetland);
        if (p.wetlandAffinity > 0.5f)
            waterF *= 0.40f + 0.60f * clamp01(e.wetland +
                                              0.4f * e.waterProximity);
    } else {
        waterF = clamp01(0.75f + 0.25f * e.waterProximity);
    }
    const float floodF = 1.0f - clamp01(
        e.floodSusceptibility * (1.0f - p.wetlandAffinity) * 0.8f);
    const float snowF = 1.0f - clamp01(e.snowCoverage * 0.45f);
    const float factors[9] = {tempF, precipF, moistureF, elevationF,
                              slopeF, grassF * shrubF * canopyF, coverF,
                              waterF, floodF * snowF};
    double product = 1.0;
    for (float f : factors) product *= std::max(0.0f, f);
    if (product <= 0.0) return 0.0f;
    return clamp01(static_cast<float>(std::pow(product, 1.0 / 9.0)));
}

float WildlifeWorld::Impl::foodAvailability(
    const WildlifeSpeciesProfile& p, const WildlifeEnvironmentSample& e) const {
    if (!e.valid) return 0.0f;
    const float plant = 0.55f * e.forageGrassKg + 0.45f * e.forageBrowseKg;
    float total = p.plantDiet * plant +
                  p.fruitDiet * e.forageFruitKg +
                  p.insectDiet * e.forageInsectKg +
                  p.aquaticForageFactor * e.forageAquaticKg * 0.5f;
    if (p.fruitDiet > 0.0f || p.plantDiet > 0.0f)
        total += 0.35f * p.plantDiet * e.forageSeedKg;
    total += p.scavengeDiet * std::min(20.0f, e.deadwoodKg * 0.08f);
    if (p.meatDiet > 0.0f && p.plantDiet + p.fruitDiet + p.insectDiet < 0.3f)
        total += p.meatDiet * 8.0f;
    return std::max(0.0f, total);
}

// ── Relationship resolution and derived aggregates ────────────────────────
void WildlifeWorld::Impl::resolveRelationships() {
    const std::size_t sCount = profiles_.size();
    preyIndices_.assign(sCount, {});
    predatorIndices_.assign(sCount, {});
    dispersedPlantIndex_.assign(sCount, 0);
    for (std::size_t s = 0; s < sCount; ++s) {
        for (const std::string& id : profiles_[s].preySpeciesIds) {
            for (std::size_t t = 0; t < sCount; ++t) {
                if (profiles_[t].id == id) {
                    preyIndices_[s].push_back(static_cast<std::uint32_t>(t));
                    predatorIndices_[t].push_back(
                        static_cast<std::uint32_t>(s));
                    break;
                }
            }
        }
    }
    if (ecology_ && ecology_->valid()) {
        const auto& ep = ecology_->profiles();
        for (std::size_t s = 0; s < sCount; ++s) {
            int found = -1;
            for (std::size_t i = 0; i < ep.size(); ++i) {
                if (ep[i].id == profiles_[s].dispersedPlantSpeciesId) {
                    found = static_cast<int>(i);
                    break;
                }
            }
            if (found < 0 && !ep.empty()) found = 0;
            dispersedPlantIndex_[s] = found;
        }
    }
}

void WildlifeWorld::Impl::resetDerived() {
    const std::size_t regions = regionCount();
    const std::size_t sCount = speciesCount();
    regionAnimalCount_.assign(regions, 0u);
    regionCohortPopulation_.assign(regions, 0u);
    regionGroupCount_.assign(regions, 0u);
    regionCarcassCount_.assign(regions, 0u);
    regionBiomass_.assign(regions, 0.0f);
    regionHealthSum_.assign(regions, 0.0f);
    regionEnergySum_.assign(regions, 0.0f);
    regionHungerSum_.assign(regions, 0.0f);
    regionHydrationSum_.assign(regions, 0.0f);
    regionStressSum_.assign(regions, 0.0f);
    regionWeight_.assign(regions, 0.0f);
    regionSpeciesBiomass_.assign(regions * sCount, 0.0f);
    regionSpeciesCount_.assign(regions * sCount, 0.0f);
    regionDominantSpecies_.assign(regions, 0u);
    regionSpeciesRichness_.assign(regions, 0u);
}

void WildlifeWorld::Impl::rebuildDerived() {
    resetDerived();
    const std::size_t regions = regionCount();
    const std::size_t sCount = speciesCount();
    auto addWeighted = [&](int region, float weight, float health,
                           float energy, float hunger, float hydration,
                           float stress) {
        if (region < 0 || static_cast<std::size_t>(region) >= regions ||
            !(weight > 1.0e-5f))
            return;
        const std::size_t r = static_cast<std::size_t>(region);
        regionBiomass_[r] += weight;
        regionWeight_[r] += weight;
        regionHealthSum_[r] += health * weight;
        regionEnergySum_[r] += energy * weight;
        regionHungerSum_[r] += hunger * weight;
        regionHydrationSum_[r] += hydration * weight;
        regionStressSum_[r] += stress * weight;
    };
    for (const WildlifeAnimal& a : state_.animals) {
        if (a.speciesIndex >= sCount || !speciesEnabled(a.speciesIndex))
            continue;
        const int region = regionIndex(a.position.x, a.position.y);
        if (region < 0 || static_cast<std::size_t>(region) >= regions)
            continue;
        const std::size_t r = static_cast<std::size_t>(region);
        ++regionAnimalCount_[r];
        const float b = std::max(0.0f, a.bodyMassKg);
        addWeighted(region, b, a.health, a.energy, a.hunger, a.hydration,
                    a.stress);
        regionSpeciesBiomass_[r * sCount + a.speciesIndex] += b;
        regionSpeciesCount_[r * sCount + a.speciesIndex] += 1.0f;
    }
    for (const WildlifeCohort& c : state_.cohorts) {
        if (c.speciesIndex >= sCount || !speciesEnabled(c.speciesIndex) ||
            static_cast<std::size_t>(c.regionIndex) >= regions)
            continue;
        const std::size_t r = static_cast<std::size_t>(c.regionIndex);
        regionCohortPopulation_[r] += c.count;
        const float b = std::max(0.0f, c.totalBiomassKg);
        addWeighted(c.regionIndex, b, c.meanHealth, c.meanEnergy, c.meanHunger,
                    c.meanHydration, c.meanStress);
        regionSpeciesBiomass_[r * sCount + c.speciesIndex] += b;
        regionSpeciesCount_[r * sCount + c.speciesIndex] +=
            static_cast<float>(c.count);
    }
    for (const WildlifeGroup& g : state_.groups) {
        if (static_cast<std::size_t>(g.regionIndex) >= regions)
            continue;
        ++regionGroupCount_[static_cast<std::size_t>(g.regionIndex)];
    }
    for (const WildlifeCarcass& c : state_.carcasses) {
        if (static_cast<std::size_t>(c.regionIndex) >= regions)
            continue;
        ++regionCarcassCount_[static_cast<std::size_t>(c.regionIndex)];
    }
    for (std::size_t r = 0; r < regions; ++r) {
        float best = -1.0f;
        std::uint8_t dominant = 0u;
        std::uint32_t rich = 0u;
        for (std::size_t s = 0; s < sCount; ++s) {
            const float b = regionSpeciesBiomass_[r * sCount + s];
            if (b > 1.0e-4f || regionSpeciesCount_[r * sCount + s] > 0.0f)
                ++rich;
            if (b > best) {
                best = b;
                dominant = static_cast<std::uint8_t>(s);
            }
        }
        regionDominantSpecies_[r] = dominant;
        regionSpeciesRichness_[r] = rich;
    }
}

void WildlifeWorld::Impl::applyRepresentationTransitions() {
    const std::size_t regions = regionCount();
    state_.regionRepresentation.assign(regions,
        static_cast<std::uint8_t>(WildlifeRepresentation::Detailed));
    state_.regionLoaded.assign(regions, 1u);
    if (!config_.hierarchicalSimulation) return;
    for (int row = 0; row < regionRows_; ++row) {
        for (int col = 0; col < regionCols_; ++col) {
            const int idx = row * regionCols_ + col;
            const glm::vec2 c = regionCenter(idx);
            const float dx = c.x - config_.detailCenterX;
            const float dz = c.y - config_.detailCenterZ;
            const float dist = std::sqrt(dx * dx + dz * dz);
            state_.regionRepresentation[static_cast<std::size_t>(idx)] =
                static_cast<std::uint8_t>(
                    dist <= config_.detailedRadiusMeters
                        ? WildlifeRepresentation::Detailed
                        : dist <= config_.cohortRadiusMeters
                              ? WildlifeRepresentation::Cohort
                              : WildlifeRepresentation::Statistical);
        }
    }
}

bool WildlifeWorld::Impl::convertRegion(
    int regionIndexValue, WildlifeRepresentation desired) {
    const std::size_t regions = regionCount();
    if (regionIndexValue < 0 ||
        static_cast<std::size_t>(regionIndexValue) >= regions ||
        static_cast<int>(desired) >=
            static_cast<int>(WildlifeRepresentation::Count))
        return false;
    const std::size_t r = static_cast<std::size_t>(regionIndexValue);
    const auto current = static_cast<WildlifeRepresentation>(
        state_.regionRepresentation[r]);
    if (current == desired) return true;
    if (desired != WildlifeRepresentation::Detailed) {
        // Merge individuals into per-species cohorts preserving counts,
        // total biomass, age distribution and weighted needs state.
        const std::size_t sCount = speciesCount();
        std::vector<WildlifeAnimal> kept;
        kept.reserve(state_.animals.size());
        for (const WildlifeAnimal& a : state_.animals) {
            if (regionIndex(a.position.x, a.position.y) != regionIndexValue ||
                a.speciesIndex >= sCount) {
                kept.push_back(a);
                continue;
            }
            WildlifeCohort* target = nullptr;
            for (WildlifeCohort& c : state_.cohorts) {
                if (c.regionIndex == static_cast<std::uint32_t>(
                        regionIndexValue) &&
                    c.speciesIndex == a.speciesIndex) {
                    target = &c;
                    break;
                }
            }
            if (!target) {
                WildlifeCohort c;
                c.id = state_.nextCohortId++;
                c.speciesIndex = a.speciesIndex;
                c.regionIndex = static_cast<std::uint32_t>(regionIndexValue);
                c.representation = static_cast<std::uint8_t>(desired);
                c.center = a.position;
                c.elevationMeters = a.elevationMeters;
                state_.cohorts.push_back(c);
                target = &state_.cohorts.back();
            }
            const float oldCount = static_cast<float>(target->count);
            const float newCount = oldCount + 1.0f;
            const float maxAge = std::max(1.0f,
                profiles_[a.speciesIndex].maxLifespanYears);
            const float ageFrac = clamp01(a.ageYears / maxAge);
            const int bin = ageFrac < 0.25f ? 0 : ageFrac < 0.50f ? 1
                          : ageFrac < 0.75f ? 2 : 3;
            target->ageDistribution[static_cast<std::size_t>(bin)] += 1.0f;
            target->meanAgeYears = (target->meanAgeYears * oldCount +
                                    a.ageYears) / newCount;
            target->meanHealth = (target->meanHealth * oldCount +
                                  a.health) / newCount;
            target->meanEnergy = (target->meanEnergy * oldCount +
                                  a.energy) / newCount;
            target->meanHydration = (target->meanHydration * oldCount +
                                     a.hydration) / newCount;
            target->meanHunger = (target->meanHunger * oldCount +
                                  a.hunger) / newCount;
            target->meanStress = (target->meanStress * oldCount +
                                  a.stress) / newCount;
            target->reproductionCooldownYears =
                (target->reproductionCooldownYears * oldCount +
                 a.reproductionCooldownYears) / newCount;
            target->reproductionReadiness =
                (target->reproductionReadiness * oldCount +
                 a.reproductiveMaturity) / newCount;
            target->center = (target->center * oldCount + a.position) /
                             newCount;
            target->elevationMeters = (target->elevationMeters * oldCount +
                                       a.elevationMeters) / newCount;
            target->count += 1u;
            target->totalBiomassKg += a.bodyMassKg;
        }
        state_.animals.swap(kept);
        // Dissolve detailed groups in this region.
        state_.groups.erase(std::remove_if(state_.groups.begin(),
            state_.groups.end(), [&](const WildlifeGroup& g) {
                return g.regionIndex == static_cast<std::uint32_t>(
                    regionIndexValue);
            }), state_.groups.end());
        for (WildlifeCohort& c : state_.cohorts)
            if (c.regionIndex == static_cast<std::uint32_t>(
                    regionIndexValue))
                c.representation = static_cast<std::uint8_t>(desired);
        state_.regionRepresentation[r] = static_cast<std::uint8_t>(desired);
        state_.revision++;
        return true;
    }
    if (current != WildlifeRepresentation::Detailed &&
        desired == WildlifeRepresentation::Detailed) {
        std::size_t totalCount = 0u;
        for (const WildlifeCohort& c : state_.cohorts)
            if (c.regionIndex == static_cast<std::uint32_t>(
                    regionIndexValue))
                totalCount += c.count;
        if (state_.animals.size() + totalCount >
            static_cast<std::size_t>(std::max(16, config_.maxIndividuals)))
            return false;
        std::vector<WildlifeCohort> keptCohorts;
        keptCohorts.reserve(state_.cohorts.size());
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        for (const WildlifeCohort& c : state_.cohorts) {
            if (c.regionIndex != static_cast<std::uint32_t>(
                    regionIndexValue) ||
                c.speciesIndex >= profiles_.size()) {
                keptCohorts.push_back(c);
                continue;
            }
            const WildlifeSpeciesProfile& p = profiles_[c.speciesIndex];
            const float perBiomass = c.totalBiomassKg /
                std::max(1.0f, static_cast<float>(c.count));
            float expandedBiomass = 0.0f;
            const std::size_t expandedStart = state_.animals.size();
            for (std::uint32_t k = 0; k < c.count; ++k) {
                const std::uint64_t h = hashCombine(
                    hashCombine(seedFor(config_.seed, regionIndexValue,
                                        static_cast<int>(c.speciesIndex),
                                        40, static_cast<int>(k)),
                                c.id),
                    static_cast<std::uint64_t>(state_.stepsCompleted + 1));
                const float fx = hash01(h);
                const float fz = hash01(hashCombine(h, 0x9E3779B97F4A7C15ull));
                const float uAge = hash01(hashCombine(h, 0x51A7u));
                const float totalAge = std::max(1.0f,
                    c.ageDistribution[0] + c.ageDistribution[1] +
                    c.ageDistribution[2] + c.ageDistribution[3]);
                float cursor = uAge * totalAge;
                int bin = 3;
                for (int b = 0; b < 4; ++b) {
                    if (cursor < c.ageDistribution[static_cast<std::size_t>(b)]) {
                        bin = b;
                        break;
                    }
                    cursor -= c.ageDistribution[static_cast<std::size_t>(b)];
                }
                const float binLo = 0.25f * static_cast<float>(bin);
                const float age = clamp01(binLo + 0.25f *
                    hash01(hashCombine(h, 0xBEEFu))) *
                    std::max(1.0f, p.maxLifespanYears);
                WildlifeAnimal a;
                a.id = state_.nextAnimalId++;
                a.speciesIndex = c.speciesIndex;
                a.position = glm::vec2(
                    std::clamp(mn.x + fx * (mx.x - mn.x), mn.x + 0.1f,
                               mx.x - 0.1f),
                    std::clamp(mn.z + fz * (mx.z - mn.z), mn.z + 0.1f,
                               mx.z - 0.1f));
                a.regionIndex = static_cast<std::uint32_t>(regionIndexValue);
                WildlifeEnvironmentSample env;
                if (sampleEnvironment(a.position.x, a.position.y, env)) {
                    a.elevationMeters = env.elevationMeters;
                    a.groundNormal = env.normal;
                } else {
                    a.elevationMeters = waterLevel_;
                }
                a.ageYears = age;
                const float ageRatio = clamp01(age /
                    std::max(0.1f, p.maturityAgeYears));
                a.developmentalStage = static_cast<std::uint8_t>(
                    age < p.maturityAgeYears * 0.55f
                        ? WildlifeDevelopmentalStage::Juvenile
                        : age < p.maturityAgeYears
                              ? WildlifeDevelopmentalStage::Subadult
                              : age < p.maxLifespanYears * 0.78f
                                    ? WildlifeDevelopmentalStage::Adult
                                    : WildlifeDevelopmentalStage::Senior);
                a.sex = static_cast<std::uint8_t>(
                    hash01(hashCombine(h, 0x5E7u)) < 0.5f
                        ? WildlifeSex::Female : WildlifeSex::Male);
                a.bodyMassKg = perBiomass > 0.0f ? perBiomass
                    : p.bodyMassKg * (0.25f + 0.75f * clamp01(ageRatio));
                expandedBiomass += a.bodyMassKg;
                a.health = clamp01(c.meanHealth);
                a.energy = clamp01(c.meanEnergy);
                a.hydration = clamp01(c.meanHydration);
                a.hunger = clamp01(c.meanHunger);
                a.stress = clamp01(c.meanStress);
                a.reproductiveMaturity = clamp01(c.reproductionReadiness);
                a.reproductionCooldownYears = c.reproductionCooldownYears;
                a.behavior = static_cast<std::uint8_t>(
                    WildlifeBehavior::Idle);
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Idle);
                a.perceptionTimer = hash01(hashCombine(h, 0x777u)) *
                    p.perceptionIntervalYears;
                a.homeCenter = a.position;
                a.homeRadiusMeters = p.homeRangeRadiusMeters;
                a.heading = glm::vec2(std::cos(fx * 2.0f * kPi),
                                      std::sin(fz * 2.0f * kPi));
                a.elevationMeters = finiteOr(a.elevationMeters, waterLevel_);
                state_.animals.push_back(a);
            }
            if (state_.animals.size() > expandedStart && !state_.animals.empty()) {
                const float remainder = c.totalBiomassKg - expandedBiomass;
                state_.animals.back().bodyMassKg = std::max(
                    0.0001f, state_.animals.back().bodyMassKg + remainder);
            }
        }
        state_.cohorts.swap(keptCohorts);
        state_.regionRepresentation[r] = static_cast<std::uint8_t>(desired);
        state_.revision++;
        return true;
    }
    state_.regionRepresentation[r] = static_cast<std::uint8_t>(desired);
    for (WildlifeCohort& c : state_.cohorts)
        if (c.regionIndex == static_cast<std::uint32_t>(regionIndexValue))
            c.representation = static_cast<std::uint8_t>(desired);
    state_.revision++;
    return true;
}

void WildlifeWorld::Impl::spawnInitialPopulation() {
    const std::size_t sCount = speciesCount();
    if (sCount == 0u || config_.populationDensity <= 0.0f) return;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float width = std::max(1.0f, mx.x - mn.x);
    const float depth = std::max(1.0f, mx.z - mn.z);
    const float step = std::max(8.0f, config_.resolutionMeters);
    const int gcols = std::max(2, static_cast<int>(
        std::ceil(width / step)) + 1);
    const int grows = std::max(2, static_cast<int>(
        std::ceil(depth / step)) + 1);
    const float cellW = width / static_cast<float>(std::max(1, gcols - 1));
    const float cellD = depth / static_cast<float>(std::max(1, grows - 1));
    const float cellArea = std::max(1.0f, cellW * cellD);
    std::vector<std::uint32_t> spawnedPerSpecies(sCount, 0u);

    auto addInitialAnimal = [&](int region, std::size_t s, glm::vec2 pos,
                                const WildlifeSpeciesProfile& p,
                                float age, float bodyMass, float health,
                                float energy, float hydration, float hunger,
                                float stress, std::uint8_t sex,
                                std::uint8_t stage) {
        const auto rep = static_cast<WildlifeRepresentation>(
            state_.regionRepresentation[static_cast<std::size_t>(region)]);
        if (rep == WildlifeRepresentation::Detailed &&
            state_.animals.size() <
                static_cast<std::size_t>(std::max(16,
                                                  config_.maxIndividuals))) {
            WildlifeAnimal a;
            a.id = state_.nextAnimalId++;
            a.speciesIndex = static_cast<std::uint32_t>(s);
            a.regionIndex = static_cast<std::uint32_t>(region);
            a.position = pos;
            a.ageYears = std::max(0.0f, age);
            a.bodyMassKg = std::max(0.0001f, bodyMass);
            a.developmentalStage = stage;
            a.sex = sex;
            a.health = clamp01(health);
            a.energy = clamp01(energy);
            a.hydration = clamp01(hydration);
            a.hunger = clamp01(hunger);
            a.stress = clamp01(stress);
            a.reproductiveMaturity = smoothstep(
                p.maturityAgeYears * 0.55f, p.maturityAgeYears, age) *
                a.health;
            a.reproductionCooldownYears = p.reproductionCooldownYears *
                hash01(seedFor(config_.seed, region, static_cast<int>(s), 2,
                               static_cast<int>(state_.nextAnimalId)));
            a.homeCenter = pos;
            a.homeRadiusMeters = p.homeRangeRadiusMeters *
                (0.75f + 0.35f * hash01(seedFor(config_.seed, region,
                                                static_cast<int>(s), 3,
                                                static_cast<int>(state_.nextAnimalId))));
            a.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Idle);
            a.activity = static_cast<std::uint8_t>(WildlifeActivity::Idle);
            a.perceptionTimer = hash01(seedFor(config_.seed, region,
                                               static_cast<int>(s), 4,
                                               static_cast<int>(state_.nextAnimalId))) *
                                p.perceptionIntervalYears;
            const float angle = hash01(seedFor(config_.seed, region,
                                               static_cast<int>(s), 5,
                                               static_cast<int>(state_.nextAnimalId))) *
                                2.0f * kPi;
            a.heading = glm::vec2(std::cos(angle), std::sin(angle));
            WildlifeEnvironmentSample env;
            if (sampleEnvironment(a.position.x, a.position.y, env)) {
                a.elevationMeters = env.elevationMeters;
                a.groundNormal = env.normal;
            } else {
                a.elevationMeters = waterLevel_;
            }
            state_.animals.push_back(a);
        } else if (state_.cohorts.size() <
                   static_cast<std::size_t>(std::max(16,
                                                     config_.maxCohorts))) {
            WildlifeCohort* target = nullptr;
            for (WildlifeCohort& c : state_.cohorts) {
                if (c.regionIndex == static_cast<std::uint32_t>(region) &&
                    c.speciesIndex == s) {
                    target = &c;
                    break;
                }
            }
            if (!target) {
                WildlifeCohort c;
                c.id = state_.nextCohortId++;
                c.speciesIndex = static_cast<std::uint32_t>(s);
                c.regionIndex = static_cast<std::uint32_t>(region);
                c.representation = static_cast<std::uint8_t>(rep);
                c.center = pos;
                WildlifeEnvironmentSample env;
                c.elevationMeters =
                    sampleEnvironment(pos.x, pos.y, env)
                        ? env.elevationMeters : waterLevel_;
                state_.cohorts.push_back(c);
                target = &state_.cohorts.back();
            }
            const float oldCount = static_cast<float>(target->count);
            const float newCount = oldCount + 1.0f;
            const float maxAge = std::max(1.0f, p.maxLifespanYears);
            const int bin = clamp01(age / maxAge) < 0.25f ? 0
                          : clamp01(age / maxAge) < 0.50f ? 1
                          : clamp01(age / maxAge) < 0.75f ? 2 : 3;
            target->ageDistribution[static_cast<std::size_t>(bin)] += 1.0f;
            target->meanAgeYears = (target->meanAgeYears * oldCount + age) /
                                   newCount;
            target->meanHealth = (target->meanHealth * oldCount + health) /
                                 newCount;
            target->meanEnergy = (target->meanEnergy * oldCount + energy) /
                                 newCount;
            target->meanHydration =
                (target->meanHydration * oldCount + hydration) / newCount;
            target->meanHunger = (target->meanHunger * oldCount + hunger) /
                                 newCount;
            target->meanStress = (target->meanStress * oldCount + stress) /
                                 newCount;
            target->center = (target->center * oldCount + pos) / newCount;
            target->count += 1u;
            target->totalBiomassKg += bodyMass;
        }
        ++spawnedPerSpecies[s];
    };

    for (int row = 0; row < grows; ++row) {
        for (int col = 0; col < gcols; ++col) {
            const float x = mn.x + (static_cast<float>(col) + 0.5f) * cellW;
            const float z = mn.z + (static_cast<float>(row) + 0.5f) * cellD;
            const int region = regionIndex(x, z);
            WildlifeEnvironmentSample env;
            if (!sampleEnvironment(x, z, env)) continue;
            const int cellIndex = row * gcols + col;
            for (std::size_t s = 0; s < sCount; ++s) {
                if (!speciesEnabled(s)) continue;
                const WildlifeSpeciesProfile& p = profiles_[s];
                const float scale = config_.populationDensity *
                                    config_.speciesPopulationScale[
                                        std::min<std::size_t>(s, 31u)];
                if (scale <= 0.0f || p.baseDensityPerSquareKm <= 0.0f)
                    continue;
                const float suitability = habitatSuitability(p, env);
                if (suitability < 0.10f) continue;
                const float expected = p.baseDensityPerSquareKm *
                    (cellArea / 1.0e6f) * scale * suitability;
                if (expected <= 0.0f) continue;
                const std::uint64_t h = seedFor(config_.seed, cellIndex,
                                                static_cast<int>(s), 1, 0);
                std::uint32_t count = static_cast<std::uint32_t>(
                    std::floor(expected));
                if (hash01(h) < expected - std::floor(expected)) ++count;
                count = std::min(count, 3u);
                for (std::uint32_t k = 0; k < count; ++k) {
                    const std::uint64_t hk = hashCombine(
                        h, static_cast<std::uint64_t>(k + 1u));
                    const float jx = (hash01(hk) - 0.5f) * cellW * 0.85f;
                    const float jz = (hash01(hashCombine(hk, 0x11u)) - 0.5f) *
                                     cellD * 0.85f;
                    const glm::vec2 pos(
                        std::clamp(x + jx, mn.x + 0.1f, mx.x - 0.1f),
                        std::clamp(z + jz, mn.z + 0.1f, mx.z - 0.1f));
                    const float ageRoll = hash01(hashCombine(hk, 0x22u));
                    const float age = std::clamp(
                        p.maturityAgeYears * (0.25f + 2.1f * ageRoll),
                        0.0f, p.maxLifespanYears * 0.88f);
                    const float ageRatio = clamp01(age /
                        std::max(0.05f, p.maturityAgeYears));
                    const float massFactor = age < p.maturityAgeYears
                        ? 0.22f + 0.70f * ageRatio : 0.94f + 0.08f * ageRoll;
                    const float bodyMass = p.bodyMassKg * massFactor;
                    const std::uint8_t stage = static_cast<std::uint8_t>(
                        age < p.maturityAgeYears * 0.55f
                            ? WildlifeDevelopmentalStage::Juvenile
                            : age < p.maturityAgeYears
                                  ? WildlifeDevelopmentalStage::Subadult
                                  : age < p.maxLifespanYears * 0.78f
                                        ? WildlifeDevelopmentalStage::Adult
                                        : WildlifeDevelopmentalStage::Senior);
                    const std::uint8_t sex = static_cast<std::uint8_t>(
                        hash01(hashCombine(hk, 0x33u)) < 0.5f
                            ? WildlifeSex::Female : WildlifeSex::Male);
                    const float health = 0.72f + 0.25f *
                        hash01(hashCombine(hk, 0x44u));
                    const float energy = 0.55f + 0.35f *
                        hash01(hashCombine(hk, 0x55u));
                    const float hydration = 0.62f + 0.34f *
                        hash01(hashCombine(hk, 0x66u));
                    const float hunger = 0.18f + 0.30f *
                        hash01(hashCombine(hk, 0x77u));
                    addInitialAnimal(region, s, pos, p, age, bodyMass, health,
                                     energy, hydration, hunger, 0.0f, sex,
                                     stage);
                }
            }
        }
    }
    // Ensure a viable founder for each enabled species whose estimated
    // world-wide expectation is meaningful but fell below one per cell.
    for (std::size_t s = 0; s < sCount; ++s) {
        if (!speciesEnabled(s) || spawnedPerSpecies[s] > 0u) continue;
        const WildlifeSpeciesProfile& p = profiles_[s];
        const float scale = config_.populationDensity *
                            config_.speciesPopulationScale[
                                std::min<std::size_t>(s, 31u)];
        if (scale <= 0.0f) continue;
        const float worldAreaKm2 = (width * depth) / 1.0e6f;
        const float expectedWorld = p.baseDensityPerSquareKm *
                                    worldAreaKm2 * scale;
        if (expectedWorld < 0.04f) continue;
        glm::vec2 bestPos((mn.x + mx.x) * 0.5f, (mn.z + mx.z) * 0.5f);
        float bestSuit = 0.0f;
        const std::uint64_t h = seedFor(config_.seed, 0,
                                        static_cast<int>(s), 9, 0);
        for (int k = 0; k < 16; ++k) {
            const glm::vec2 pos(
                mn.x + (0.08f + 0.84f * hash01(hashCombine(h, k * 2 + 1))) *
                           width,
                mn.z + (0.08f + 0.84f * hash01(hashCombine(h, k * 2 + 2))) *
                           depth);
            WildlifeEnvironmentSample env;
            if (!sampleEnvironment(pos.x, pos.y, env)) continue;
            const float suit = habitatSuitability(p, env);
            if (suit > bestSuit) {
                bestSuit = suit;
                bestPos = pos;
            }
        }
        if (bestSuit > 0.08f) {
            const int region = regionIndex(bestPos.x, bestPos.y);
            addInitialAnimal(region, s, bestPos, p, p.maturityAgeYears * 1.2f,
                             p.bodyMassKg, 0.85f, 0.72f, 0.78f, 0.20f, 0.0f,
                             static_cast<std::uint8_t>(WildlifeSex::Female),
                             static_cast<std::uint8_t>(
                                 WildlifeDevelopmentalStage::Adult));
        }
    }
}

// ── Step simulation ───────────────────────────────────────────────────────
bool WildlifeWorld::Impl::runStepImpl(int stepNumber) {
    if (!initialized_ || !valid_) return false;
    const float dt = static_cast<float>(stepYears_);
    const float dtDays = dt * kDaysPerYear;
    state_.timeYears = static_cast<double>(stepNumber) * stepYears_;
    rebuildDerived();

    // Spatial index over detailed individuals for bounded local queries.
    std::vector<glm::vec2> positions;
    positions.reserve(state_.animals.size());
    for (const WildlifeAnimal& a : state_.animals)
        positions.push_back(a.position);
    spatialGrid_.build(positions, bounds_,
                       std::max(32.0f, std::min(128.0f,
                                                regionSize_ * 0.25f)));
    std::unordered_map<std::uint64_t, std::size_t> idToIndex;
    idToIndex.reserve(state_.animals.size() * 2 + 1);
    for (std::size_t i = 0; i < state_.animals.size(); ++i)
        idToIndex[state_.animals[i].id] = i;
    std::vector<std::uint8_t> deadMask(state_.animals.size(), 0u);
    std::vector<WildlifeAnimal> newborns;
    std::vector<WildlifeCarcass> newCarcasses;

    auto createCarcass = [&](const WildlifeAnimal& a, float massKg) {
        WildlifeCarcass c;
        c.id = state_.nextCarcassId++;
        c.speciesIndex = a.speciesIndex;
        c.regionIndex = static_cast<std::uint32_t>(
            regionIndex(a.position.x, a.position.y));
        c.position = a.position;
        c.elevationMeters = a.elevationMeters;
        c.initialMassKg = std::max(0.001f, massKg);
        c.remainingMassKg = c.initialMassKg;
        c.healthAtDeath = a.health;
        newCarcasses.push_back(c);
    };
    auto killAnimal = [&](std::size_t idx, const char* cause) {
        if (idx >= state_.animals.size() || deadMask[idx]) return;
        WildlifeAnimal& a = state_.animals[idx];
        deadMask[idx] = 1u;
        a.health = 0.0f;
        ++state_.deaths;
        if (std::strcmp(cause, "predation") == 0) ++state_.predationDeaths;
        else if (std::strcmp(cause, "starvation") == 0)
            ++state_.starvationDeaths;
        else if (std::strcmp(cause, "dehydration") == 0)
            ++state_.dehydrationDeaths;
        else if (std::strcmp(cause, "disease") == 0)
            ++state_.diseaseDeaths;
        else if (std::strcmp(cause, "age") == 0) ++state_.ageDeaths;
        createCarcass(a, a.bodyMassKg);
    };
    auto decayCarcasses = [&]() {
        std::vector<WildlifeCarcass> kept;
        kept.reserve(state_.carcasses.size());
        for (WildlifeCarcass& c : state_.carcasses) {
            c.ageYears += dt;
            const float decay = 1.0f - std::exp(-0.18f * dt);
            const float lost = c.remainingMassKg * decay;
            c.remainingMassKg = std::max(0.0f, c.remainingMassKg - lost);
            if (lost > 0.0f) {
                EcologicalAnimalImpact impact;
                impact.nutrientDepositKg = lost * 0.012f;
                impact.litterDepositKg = lost * 0.05f;
                impact.seedSpeciesIndex = -1;
                queueImpact(c.position, impact);
            }
            if (c.remainingMassKg > 0.02f && c.ageYears < 4.0f)
                kept.push_back(c);
        }
        state_.carcasses.swap(kept);
    };
    decayCarcasses();

    auto updateGroups = [&](float groupDt) {
        (void)groupDt;
        std::vector<std::uint8_t> validGroup(state_.groups.size(), 0u);
        for (std::size_t gi = 0; gi < state_.groups.size(); ++gi) {
            WildlifeGroup& g = state_.groups[gi];
            if (!g.active || g.speciesIndex >= profiles_.size()) continue;
            const auto& p = profiles_[g.speciesIndex];
            glm::vec2 sum(0.0f);
            glm::vec2 vel(0.0f);
            float weight = 0.0f;
            std::uint32_t members = 0u;
            std::uint64_t leader = 0u;
            float leaderScore = -1.0f;
            std::uint8_t activity = static_cast<std::uint8_t>(
                WildlifeActivity::Idle);
            for (const WildlifeAnimal& a : state_.animals) {
                if (a.groupId != g.id || a.speciesIndex != g.speciesIndex)
                    continue;
                const float d = glm::distance(a.position, g.center);
                if (d > std::max(p.groupAwarenessRangeMeters * 2.2f,
                                 p.homeRangeRadiusMeters * 1.5f)) {
                    continue;
                }
                sum += a.position;
                vel += a.velocity;
                weight += 1.0f;
                ++members;
                const float score = a.ageYears + a.health * 2.0f;
                if (score > leaderScore) {
                    leaderScore = score;
                    leader = a.id;
                }
                if (a.activity == static_cast<std::uint8_t>(
                        WildlifeActivity::Fleeing))
                    activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Fleeing);
                else if (activity != static_cast<std::uint8_t>(
                             WildlifeActivity::Fleeing) &&
                         a.activity == static_cast<std::uint8_t>(
                             WildlifeActivity::Feeding))
                    activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Feeding);
            }
            if (members > 0u && weight > 0.0f) {
                g.center = sum / weight;
                g.velocity = vel / weight;
                g.memberCount = members;
                g.leaderId = leader;
                g.activity = activity;
                g.alarmLevel = clamp01(g.alarmLevel * std::exp(-dt / 0.08f));
                g.regionIndex = static_cast<std::uint32_t>(
                    regionIndex(g.center.x, g.center.y));
                validGroup[gi] = 1u;
            } else {
                g.active = false;
                g.memberCount = 0u;
            }
        }
        // Remove dissolved groups and clear stale group ids.
        std::vector<WildlifeGroup> keptGroups;
        keptGroups.reserve(state_.groups.size());
        for (std::size_t gi = 0; gi < state_.groups.size(); ++gi) {
            if (validGroup[gi]) keptGroups.push_back(state_.groups[gi]);
        }
        state_.groups.swap(keptGroups);
        for (WildlifeAnimal& a : state_.animals) {
            if (a.groupId == 0u) continue;
            bool found = false;
            for (const WildlifeGroup& g : state_.groups)
                if (g.id == a.groupId) { found = true; break; }
            if (!found) a.groupId = 0u;
        }
        // Form/join groups for social detailed animals using the spatial grid.
        for (std::size_t i = 0; i < state_.animals.size(); ++i) {
            if (deadMask[i]) continue;
            WildlifeAnimal& a = state_.animals[i];
            if (a.speciesIndex >= profiles_.size()) continue;
            const WildlifeSpeciesProfile& p = profiles_[a.speciesIndex];
            if (p.socialStructure == WildlifeSocialStructure::Solitary ||
                p.groupMaxSize <= 1 || a.groupId != 0u)
                continue;
            if (state_.groups.size() >=
                static_cast<std::size_t>(std::max(4, config_.maxGroups)))
                break;
            const float radius = std::max(8.0f,
                                          p.groupAwarenessRangeMeters * 0.55f);
            spatialGrid_.query(a.position.x, a.position.y, radius,
                               scratchIndices_);
            std::uint32_t nearby = 0u;
            std::uint64_t existingGroup = 0u;
            for (std::uint32_t j : scratchIndices_) {
                if (j >= state_.animals.size() || j == i || deadMask[j])
                    continue;
                const WildlifeAnimal& b = state_.animals[j];
                if (b.speciesIndex != a.speciesIndex) continue;
                if (glm::distance(a.position, b.position) > radius) continue;
                ++nearby;
                if (b.groupId != 0u) existingGroup = b.groupId;
            }
            if (existingGroup != 0u) {
                for (WildlifeGroup& g : state_.groups) {
                    if (g.id == existingGroup &&
                        g.memberCount < static_cast<std::uint32_t>(
                            p.groupMaxSize)) {
                        a.groupId = existingGroup;
                        ++g.memberCount;
                        break;
                    }
                }
            } else if (nearby + 1u >=
                       static_cast<std::uint32_t>(std::max(1,
                                                           p.groupMinSize))) {
                WildlifeGroup g;
                g.id = state_.nextGroupId++;
                g.speciesIndex = a.speciesIndex;
                g.regionIndex = static_cast<std::uint32_t>(
                    regionIndex(a.position.x, a.position.y));
                g.center = a.position;
                g.homeCenter = a.position;
                g.homeRadiusMeters = p.homeRangeRadiusMeters;
                g.leaderId = a.id;
                g.memberCount = 1u;
                g.cohesion = p.groupCohesion;
                state_.groups.push_back(g);
                a.groupId = g.id;
            }
        }
    };

    auto nearestPredator = [&](const WildlifeAnimal& a,
                               const WildlifeSpeciesProfile& p,
                               float& outDist, std::size_t& outIdx) {
        outDist = std::numeric_limits<float>::max();
        outIdx = state_.animals.size();
        if (predatorIndices_[a.speciesIndex].empty()) return false;
        const float range = std::max(p.threatDetectionRangeMeters,
                                     p.visionRangeMeters) *
                            config_.perceptionQuality;
        spatialGrid_.query(a.position.x, a.position.y, range,
                           scratchIndices_);
        bool found = false;
        for (std::uint32_t j : scratchIndices_) {
            if (j >= state_.animals.size() || j == 0u) continue;
            if (deadMask[j]) continue;
            const WildlifeAnimal& b = state_.animals[j];
            if (b.id == a.id || b.speciesIndex >= profiles_.size()) continue;
            const auto& list = predatorIndices_[a.speciesIndex];
            if (std::find(list.begin(), list.end(), b.speciesIndex) ==
                list.end())
                continue;
            const float d = glm::distance(a.position, b.position);
            if (d <= range && d < outDist) {
                outDist = d;
                outIdx = j;
                found = true;
            }
        }
        return found;
    };
    auto nearestPrey = [&](const WildlifeAnimal& a,
                           const WildlifeSpeciesProfile& p, float& outDist,
                           std::size_t& outIdx) {
        outDist = std::numeric_limits<float>::max();
        outIdx = state_.animals.size();
        if (preyIndices_[a.speciesIndex].empty()) return false;
        const float range = std::max(p.foodDetectionRangeMeters,
                                     p.visionRangeMeters) *
                            config_.perceptionQuality;
        spatialGrid_.query(a.position.x, a.position.y, range,
                           scratchIndices_);
        bool found = false;
        for (std::uint32_t j : scratchIndices_) {
            if (j >= state_.animals.size()) continue;
            if (deadMask[j]) continue;
            const WildlifeAnimal& b = state_.animals[j];
            if (b.id == a.id || b.speciesIndex >= profiles_.size()) continue;
            const auto& list = preyIndices_[a.speciesIndex];
            if (std::find(list.begin(), list.end(), b.speciesIndex) ==
                list.end())
                continue;
            const float d = glm::distance(a.position, b.position);
            if (d <= range && d < outDist) {
                outDist = d;
                outIdx = j;
                found = true;
            }
        }
        return found;
    };
    auto nearestMate = [&](const WildlifeAnimal& a,
                           const WildlifeSpeciesProfile& p, float& outDist,
                           std::size_t& outIdx) {
        outDist = std::numeric_limits<float>::max();
        outIdx = state_.animals.size();
        const float range = std::max(40.0f,
                                     std::min(260.0f,
                                              p.homeRangeRadiusMeters * 0.75f));
        spatialGrid_.query(a.position.x, a.position.y, range,
                           scratchIndices_);
        bool found = false;
        for (std::uint32_t j : scratchIndices_) {
            if (j >= state_.animals.size() || deadMask[j]) continue;
            const WildlifeAnimal& b = state_.animals[j];
            if (b.id == a.id || b.speciesIndex != a.speciesIndex) continue;
            if (a.sex == static_cast<std::uint8_t>(WildlifeSex::Unknown) ||
                b.sex == static_cast<std::uint8_t>(WildlifeSex::Unknown) ||
                a.sex == b.sex)
                continue;
            if (b.ageYears < p.maturityAgeYears * 0.9f) continue;
            const float d = glm::distance(a.position, b.position);
            if (d <= range && d < outDist) {
                outDist = d;
                outIdx = j;
                found = true;
            }
        }
        return found;
    };

    auto sampleAt = [&](glm::vec2 pos, WildlifeEnvironmentSample& env) {
        return sampleEnvironment(pos.x, pos.y, env);
    };

    auto moveAnimal = [&](WildlifeAnimal& a, const WildlifeSpeciesProfile& p,
                          glm::vec2 desiredDir, float desiredSpeed,
                          WildlifeEnvironmentSample& env, bool& moved,
                          float maxDistance = 160.0f) {
        moved = false;
        if (!config_.movementEnabled || desiredSpeed <= 0.001f) {
            a.speedMps = 0.0f;
            a.velocity = glm::vec2(0.0f);
            return;
        }
        const float dirLen = glm::length(desiredDir);
        if (dirLen < 1.0e-5f) {
            a.speedMps = 0.0f;
            a.velocity = glm::vec2(0.0f);
            return;
        }
        glm::vec2 dir = desiredDir / dirLen;
        const float motionDt = dt * kMotionSecondsPerYear;
        const float maxSpeed = std::max(0.05f, desiredSpeed);
        const float accel = p.accelerationMps2 * motionDt;
        const float targetSpeed = std::min(maxSpeed, p.maxSpeedMps);
        a.speedMps = std::min(targetSpeed,
                              a.speedMps + std::max(0.05f, accel));
        // Turn toward desired direction at bounded turn rate.
        const float currentAngle = std::atan2(a.heading.y, a.heading.x);
        const float desiredAngle = std::atan2(dir.y, dir.x);
        float diff = desiredAngle - currentAngle;
        while (diff > kPi) diff -= 2.0f * kPi;
        while (diff < -kPi) diff += 2.0f * kPi;
        const float turn = p.turnRateRadPerSec * motionDt;
        const float applied = std::clamp(diff, -turn, turn);
        const float angle = currentAngle + applied;
        a.heading = glm::vec2(std::cos(angle), std::sin(angle));
        glm::vec2 moveDir = a.heading;
        const float dist = std::min({160.0f, std::max(0.0f, maxDistance),
            a.speedMps * dt * kMotionSecondsPerYear});
        if (dist <= 0.0f) return;
        const int substeps = std::clamp(static_cast<int>(
            std::ceil(dist / 8.0f)), 1, 16);
        const float subDist = dist / static_cast<float>(substeps);
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        for (int s = 0; s < substeps; ++s) {
            glm::vec2 candidate = a.position + moveDir * subDist;
            candidate.x = std::clamp(candidate.x, mn.x + 0.25f, mx.x - 0.25f);
            candidate.y = std::clamp(candidate.y, mn.z + 0.25f, mx.z - 0.25f);
            WildlifeEnvironmentSample nextEnv;
            bool accepted = false;
            if (p.canFly) {
                if (sampleAt(candidate, nextEnv)) accepted = true;
            } else {
                for (int attempt = 0; attempt < 5 && !accepted; ++attempt) {
                    glm::vec2 tryDir = moveDir;
                    if (attempt > 0) {
                        const float sign = (attempt % 2 == 1) ? 1.0f : -1.0f;
                        const float angleOffset = sign *
                            (0.55f * static_cast<float>((attempt + 1) / 2));
                        const float ca = std::cos(angleOffset);
                        const float sa = std::sin(angleOffset);
                        tryDir = glm::vec2(moveDir.x * ca - moveDir.y * sa,
                                           moveDir.x * sa + moveDir.y * ca);
                    }
                    glm::vec2 tryPos = a.position + tryDir * subDist;
                    tryPos.x = std::clamp(tryPos.x, mn.x + 0.25f,
                                          mx.x - 0.25f);
                    tryPos.y = std::clamp(tryPos.y, mn.z + 0.25f,
                                          mx.z - 0.25f);
                    if (!sampleAt(tryPos, nextEnv)) continue;
                    if (!p.canSwim && nextEnv.waterBody &&
                        nextEnv.elevationMeters <= waterLevel_ + 0.5f)
                        continue;
                    if (!p.canSwim && nextEnv.waterProximity > 0.85f &&
                        nextEnv.wetland > 0.55f &&
                        nextEnv.elevationMeters <= waterLevel_ + 0.25f)
                        continue;
                    const float slopeLimit = p.maxSlope *
                        (p.canClimb ? 1.8f : 1.0f);
                    if (nextEnv.slope > slopeLimit) continue;
                    if (!p.canClimb && nextEnv.normal.y < 0.42f) continue;
                    if (p.maxWaterDepthMeters > 0.0f &&
                        !p.canSwim && nextEnv.waterBody &&
                        nextEnv.floodSusceptibility > 0.75f &&
                        nextEnv.wetland > 0.75f)
                        continue;
                    candidate = tryPos;
                    accepted = true;
                }
            }
            if (!accepted) {
                a.speedMps *= 0.35f;
                break;
            }
            a.position = candidate;
            env = nextEnv;
            a.elevationMeters = nextEnv.elevationMeters;
            a.groundNormal = nextEnv.normal;
            if (p.canFly) {
                a.altitudeMeters += (p.flightAltitudeMeters -
                                     a.altitudeMeters) *
                                    std::min(1.0f, dt * 2.0f);
            } else {
                a.altitudeMeters = 0.0f;
            }
            if (p.canSwim && nextEnv.waterBody &&
                nextEnv.elevationMeters <= waterLevel_ + 0.5f)
                a.altitudeMeters = 0.0f;
            moved = true;
        }
        a.velocity = a.speedMps > 0.001f ? moveDir * a.speedMps
                                         : glm::vec2(0.0f);
        if (moved) {
            const float strideRate = p.canFly ? 2.2f : 1.4f;
            a.locomotionPhase += a.speedMps * dt * kMotionSecondsPerYear *
                                 strideRate * 0.25f;
            while (a.locomotionPhase > 2.0f * kPi)
                a.locomotionPhase -= 2.0f * kPi;
            a.regionIndex = static_cast<std::uint32_t>(
                regionIndex(a.position.x, a.position.y));
        }
    };

    auto createRoute = [&](WildlifeAnimal& a,
                           const WildlifeSpeciesProfile& p,
                           const WildlifeEnvironmentSample& env,
                           bool seasonal) {
        if (state_.routes.size() >= kMaxMigrationRoutes) return false;
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        glm::vec2 bestDir(1.0f, 0.0f);
        float bestScore = -1.0f;
        const float distance = std::max(80.0f,
            std::min(p.migrationDistanceMeters,
                     std::max(120.0f, std::min(mx.x - mn.x, mx.z - mn.z) * 0.8f)));
        const std::uint64_t hBase = seedFor(config_.seed,
                                            regionIndex(a.position.x, a.position.y),
                                            static_cast<int>(a.speciesIndex), 80,
                                            static_cast<int>(a.id & 0xFFFFu));
        for (int k = 0; k < 12; ++k) {
            const float ang = (static_cast<float>(k) / 12.0f) * 2.0f * kPi +
                              hash01(hashCombine(hBase, k)) * 0.25f;
            const glm::vec2 dir(std::cos(ang), std::sin(ang));
            glm::vec2 target = a.position + dir * distance;
            target.x = std::clamp(target.x, mn.x + 4.0f, mx.x - 4.0f);
            target.y = std::clamp(target.y, mn.z + 4.0f, mx.z - 4.0f);
            WildlifeEnvironmentSample te;
            if (!sampleEnvironment(target.x, target.y, te)) continue;
            float score = habitatSuitability(p, te) * 1.2f +
                          clamp01(foodAvailability(p, te) / 80.0f) * 0.8f +
                          te.waterAvailability * 0.5f -
                          te.slope * 0.3f;
            if (a.routeId != 0u) score *= 0.8f;
            if (score > bestScore) {
                bestScore = score;
                bestDir = dir;
            }
        }
        WildlifeMigrationRoute route;
        route.id = state_.nextRouteId++;
        route.speciesIndex = a.speciesIndex;
        route.createdStep = static_cast<std::uint32_t>(stepNumber);
        route.reasonStress = a.stress;
        route.seasonal = seasonal;
        const int waypointCount = 4;
        for (int k = 1; k <= waypointCount; ++k) {
            const float t = static_cast<float>(k) /
                            static_cast<float>(waypointCount);
            glm::vec2 wp = a.position + bestDir * distance * t;
            wp.x = std::clamp(wp.x, mn.x + 4.0f, mx.x - 4.0f);
            wp.y = std::clamp(wp.y, mn.z + 4.0f, mx.z - 4.0f);
            route.waypoints.push_back(wp);
        }
        state_.routes.push_back(route);
        a.routeId = route.id;
        a.routeWaypoint = 0u;
        a.targetPosition = route.waypoints.front();
        a.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Migrating);
        a.activity = static_cast<std::uint8_t>(WildlifeActivity::Migration);
        a.behaviorTimeYears = 0.0f;
        ++state_.migrationsStarted;
        (void)env;
        return true;
    };

    auto tryFeed = [&](WildlifeAnimal& a, const WildlifeSpeciesProfile& p,
                       WildlifeEnvironmentSample& env, float& outConsumed) {
        outConsumed = 0.0f;
        const float demand = std::max(0.0001f,
            p.foodRequirementKgPerKgDay * a.bodyMassKg * dtDays * kForageScale);
        const auto feedBehavior = static_cast<WildlifeBehavior>(a.behavior);
        float plantAvailable = 0.0f;
        if (feedBehavior == WildlifeBehavior::Grazing) {
            plantAvailable = env.forageGrassKg * 0.85f +
                             env.forageSeedKg * 0.25f;
        } else if (feedBehavior == WildlifeBehavior::Browsing) {
            plantAvailable = env.forageBrowseKg * 0.85f +
                             env.forageFruitKg * 0.45f;
        } else {
            plantAvailable = 0.55f * env.forageGrassKg +
                             0.45f * env.forageBrowseKg +
                             0.35f * env.forageSeedKg;
        }
        const bool useProvider = insectFoodProvider_ != nullptr &&
            (p.insectDiet > 0.0f || p.scavengeDiet > 0.0f);
        float providerConsumed = 0.0f;
        if (useProvider) {
            const float providerDemand =
                (p.insectDiet + 0.5f * p.scavengeDiet) * demand;
            if (providerDemand > 0.0f) {
                const float providerAvailable =
                    insectFoodProvider_->availableInsectBiomassKg(
                        a.position.x, a.position.y, p.id);
                if (providerAvailable > 0.0f) {
                    providerConsumed = insectFoodProvider_->consumeInsectBiomassKg(
                        a.position.x, a.position.y, p.id,
                        std::min(providerDemand, providerAvailable));
                }
            }
        }
        const float available =
            p.plantDiet * plantAvailable +
            p.fruitDiet * env.forageFruitKg +
            (useProvider ? 0.0f : p.insectDiet * env.forageInsectKg) +
            p.aquaticForageFactor * env.forageAquaticKg * 0.5f +
            p.scavengeDiet * std::min(20.0f, env.deadwoodKg * 0.08f) +
            providerConsumed;
        if (!(available > 0.0001f)) return false;
        const float season = season01(state_.timeYears);
        EcologicalAnimalImpact impact;
        const float plantShare = p.plantDiet * demand;
        const float fruitShare = p.fruitDiet * demand;
        const float insectShare = useProvider ? 0.0f : p.insectDiet * demand;
        const float meatShare = p.meatDiet * demand;
        const float scavengeShare = p.scavengeDiet * demand;
        const auto behavior = static_cast<WildlifeBehavior>(a.behavior);
        if (behavior == WildlifeBehavior::Grazing) {
            impact.grazeDemandKg += plantShare * 0.85f;
            impact.browseDemandKg += plantShare * 0.15f;
        } else if (behavior == WildlifeBehavior::Browsing) {
            impact.grazeDemandKg += plantShare * 0.20f;
            impact.browseDemandKg += plantShare * 0.80f;
        } else {
            const float grassFrac = clamp01(env.grassCover /
                std::max(0.05f, env.grassCover + env.shrubCover +
                                     0.5f * env.canopyCover));
            impact.grazeDemandKg += plantShare * grassFrac;
            impact.browseDemandKg += plantShare * (1.0f - grassFrac);
        }
        impact.browseDemandKg += fruitShare * 0.35f +
                                 meatShare * 0.0f;
        impact.grazeDemandKg += insectShare * 0.12f;
        impact.grazeDemandKg += p.aquaticForageFactor * plantShare * 0.25f *
                                clamp01(env.wetland + (env.waterBody ? 0.5f : 0.0f));
        impact.seedSpeciesIndex =
            a.speciesIndex < dispersedPlantIndex_.size()
                ? dispersedPlantIndex_[a.speciesIndex] : -1;
        impact.pollinationBoost = p.pollinationFactor * 0.04f *
            clamp01(dtDays / 30.0f);
        impact.soilDisturbance = p.rootingFactor * 0.25f *
            clamp01(dtDays / 30.0f);
        impact.nutrientDepositKg = p.nutrientDepositionFactor * 0.08f *
            clamp01(dtDays / 30.0f);
        impact.litterDepositKg = p.fruitDiet * demand * 0.05f;
        const float nonMeatFraction = clamp01(p.plantDiet + p.fruitDiet +
                                              p.insectDiet + p.scavengeDiet);
        const float requested = impact.grazeDemandKg + impact.browseDemandKg;
        const float consumed = std::min(std::max(0.0f, requested), available);
        // Aggregate per ecological cell and apply once at end of step so the
        // ecological world receives bounded updates rather than one call per
        // animal. Actual removal is clamped again against real local biomass.
        queueImpact(a.position, impact);
        const float effective = nonMeatFraction > 0.01f
            ? consumed / nonMeatFraction : 0.0f;
        const float providerEffective = useProvider && nonMeatFraction > 0.01f
            ? providerConsumed / nonMeatFraction : 0.0f;
        const float ratio = clamp01((effective + providerEffective) /
                                    std::max(demand, 1.0e-5f));
        if (ratio > 0.0f) {
            a.energy = std::min(p.maxEnergy,
                                a.energy + 0.65f * ratio);
            a.hunger = clamp01(a.hunger - 0.80f * ratio);
            a.health = clamp01(a.health + 0.03f * ratio);
            if (p.fruitDiet > 0.0f || p.seedDispersalAmount > 0.0f) {
                const float seedLoad = consumed *
                    (p.fruitDiet + 0.25f * p.plantDiet) *
                    std::max(0.05f, p.seedDispersalAmount);
                a.gutSeedAmount = std::min(5.0f,
                    a.gutSeedAmount + seedLoad * 0.25f);
                a.gutSeedSpecies = impact.seedSpeciesIndex;
            }
            if (p.pollinationFactor > 0.0f)
                a.pollinationTimer += dtDays;
            a.wasteAccumulator += consumed * p.nutrientDepositionFactor;
        }
        outConsumed = consumed * nonMeatFraction + providerConsumed;
        (void)season;
        (void)scavengeShare;
        return ratio > 0.0f;
    };

    auto tryDrink = [&](WildlifeAnimal& a, const WildlifeSpeciesProfile& p,
                        const WildlifeEnvironmentSample& env) {
        if (env.waterAvailability <= 0.08f && !env.waterBody) return false;
        const float gain = 0.65f * clamp01(dtDays / 5.0f) *
            (0.50f + 0.50f * env.waterAvailability);
        a.hydration = std::min(p.maxHydration, a.hydration + gain);
        a.health = clamp01(a.health + 0.02f * clamp01(gain));
        return true;
    };

    auto pickExploreTarget = [&](const WildlifeAnimal& a,
                                 const WildlifeSpeciesProfile& p,
                                 const WildlifeEnvironmentSample& env) {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const std::uint64_t h = hashCombine(
            hashAnimal(a, stepNumber, 91), static_cast<std::uint64_t>(stepNumber));
        const float ang = hash01(h) * 2.0f * kPi;
        const float dist = p.homeRangeRadiusMeters *
            (0.20f + 0.60f * hash01(hashCombine(h, 0x99u)));
        glm::vec2 target = a.homeCenter +
            glm::vec2(std::cos(ang), std::sin(ang)) * dist;
        target.x = std::clamp(target.x, mn.x + 1.0f, mx.x - 1.0f);
        target.y = std::clamp(target.y, mn.z + 1.0f, mx.z - 1.0f);
        (void)env;
        return target;
    };

    auto chooseResourceTarget = [&](const WildlifeAnimal& a,
                                    const WildlifeSpeciesProfile& p,
                                    int mode) {
        // mode 0 food, 1 water, 2 shelter
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        glm::vec2 bestPos = a.position;
        float bestScore = -1.0f;
        const float radius = std::max(20.0f,
            std::min(120.0f, p.foodDetectionRangeMeters * 0.75f));
        for (int k = 0; k < 8; ++k) {
            const float ang = static_cast<float>(k) / 8.0f * 2.0f * kPi;
            glm::vec2 pos = a.position +
                glm::vec2(std::cos(ang), std::sin(ang)) * radius;
            pos.x = std::clamp(pos.x, mn.x + 0.5f, mx.x - 0.5f);
            pos.y = std::clamp(pos.y, mn.z + 0.5f, mx.z - 0.5f);
            WildlifeEnvironmentSample env;
            if (!sampleEnvironment(pos.x, pos.y, env)) continue;
            float score = 0.0f;
            if (mode == 0) {
                score = clamp01(foodAvailability(p, env) /
                                std::max(10.0f, p.foodRequirementKgPerKgDay *
                                    p.bodyMassKg * 20.0f)) * 1.3f +
                        habitatSuitability(p, env) * 0.4f -
                        env.slope * 0.15f;
            } else if (mode == 1) {
                score = env.waterAvailability * 1.4f +
                        env.waterProximity * 0.5f -
                        env.slope * 0.2f;
            } else {
                score = env.shelterCover * 1.2f +
                        (1.0f - env.snowCoverage) * 0.2f -
                        env.windExposure * 0.25f;
            }
            if (score > bestScore) {
                bestScore = score;
                bestPos = pos;
            }
        }
        return bestPos;
    };

    auto choosePreySearchTarget = [&](const WildlifeAnimal& a,
                                      const WildlifeSpeciesProfile& p,
                                      const WildlifeEnvironmentSample& env) {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const std::size_t regions = regionCount();
        const std::size_t sCount = speciesCount();
        int bestRegion = -1;
        float bestScore = -1.0f;
        if (a.speciesIndex < preyIndices_.size() &&
            !preyIndices_[a.speciesIndex].empty() &&
            regionSpeciesBiomass_.size() >= regions * sCount) {
            for (std::size_t r = 0; r < regions; ++r) {
                float preyBiomass = 0.0f;
                for (std::uint32_t prey : preyIndices_[a.speciesIndex])
                    preyBiomass += regionSpeciesBiomass_[r * sCount + prey];
                if (!(preyBiomass > 0.001f)) continue;
                const glm::vec2 c = regionCenter(static_cast<int>(r));
                const float dist = glm::distance(a.position, c);
                const float score = preyBiomass / (1.0f + dist / 300.0f);
                if (score > bestScore) {
                    bestScore = score;
                    bestRegion = static_cast<int>(r);
                }
            }
        }
        if (bestRegion < 0) return pickExploreTarget(a, p, env);
        const glm::vec2 c = regionCenter(bestRegion);
        const std::uint64_t h = hashCombine(hashAnimal(a, stepNumber, 95),
                                            static_cast<std::uint64_t>(bestRegion));
        const float jx = (hash01(h) - 0.5f) * regionSize_ * 0.45f;
        const float jz = (hash01(hashCombine(h, 0x77u)) - 0.5f) *
                         regionSize_ * 0.45f;
        return glm::vec2(std::clamp(c.x + jx, mn.x + 1.0f, mx.x - 1.0f),
                         std::clamp(c.y + jz, mn.z + 1.0f, mx.z - 1.0f));
    };

    auto decideBehavior = [&](WildlifeAnimal& a, const WildlifeSpeciesProfile& p,
                              WildlifeEnvironmentSample& env) {
        const auto current = static_cast<WildlifeBehavior>(a.behavior);
        const float tempMin = p.preferredMinTemperatureC;
        const float tempMax = p.preferredMaxTemperatureC;
        const float tempStress = clamp01(
            (std::max(0.0f, tempMin - env.temperatureC) +
             std::max(0.0f, env.temperatureC - tempMax)) /
            std::max(2.0f, std::max(tempMax - tempMin, 4.0f)));
        const float floodStress = clamp01(
            env.floodSusceptibility * (1.0f - p.wetlandAffinity));
        const float weatherStress = clamp01(tempStress * 0.7f +
                                            env.snowCoverage * 0.35f +
                                            env.windExposure * 0.2f +
                                            floodStress * 0.5f) *
                                    config_.climateResponse;

        // Threat detection first (prey) or hunting (predator).
        std::size_t threatIdx = state_.animals.size();
        float threatDist = std::numeric_limits<float>::max();
        if (nearestPredator(a, p, threatDist, threatIdx)) {
            const float range = std::max(10.0f,
                std::max(p.threatDetectionRangeMeters, p.visionRangeMeters) *
                    config_.perceptionQuality);
            const float threat = clamp01(1.0f - threatDist / range) *
                                 (0.65f + 0.35f * p.groupAlarmResponse);
            a.fear = clamp01(std::max(a.fear, threat));
            const bool exhausted = a.hydration < 0.28f || a.hunger > 0.88f ||
                a.health < 0.30f;
            const bool defend = p.defenseCapability > 0.42f &&
                a.health > 0.55f && a.energy > 0.35f &&
                a.ageYears >= p.maturityAgeYears * 0.8f &&
                (a.groupId != 0u || p.territoryRadiusMeters > 0.0f) &&
                threatDist <= std::max(p.fleeDistanceMeters * 2.5f,
                                       p.homeRangeRadiusMeters * 0.25f);
            if (defend) {
                const WildlifeAnimal& predator = state_.animals[threatIdx];
                a.targetAnimalId = predator.id;
                a.targetPosition = predator.position;
                if (a.behavior != static_cast<std::uint8_t>(
                        WildlifeBehavior::DefendingTerritory)) {
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::DefendingTerritory);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Social);
                    a.behaviorTimeYears = 0.0f;
                }
                if (a.groupId != 0u) {
                    for (WildlifeGroup& g : state_.groups)
                        if (g.id == a.groupId)
                            g.alarmLevel = std::max(g.alarmLevel, 0.75f);
                }
                return;
            }
            if (!exhausted &&
                (threatDist <= p.fleeDistanceMeters || a.fear > 0.32f)) {
                const WildlifeAnimal& predator = state_.animals[threatIdx];
                glm::vec2 away = a.position - predator.position;
                if (glm::length(away) < 1.0e-4f) away = glm::vec2(1, 0);
                away = glm::normalize(away);
                // Bias escape toward cover when available.
                const glm::vec3 mn = bounds_.getMin();
                const glm::vec3 mx = bounds_.getMax();
                glm::vec2 best = a.position + away *
                    std::max(20.0f, p.homeRangeRadiusMeters * 0.25f);
                float bestScore = -1.0f;
                for (int k = 0; k < 5; ++k) {
                    const float ang = (k - 2) * 0.55f;
                    const float ca = std::cos(ang), sa = std::sin(ang);
                    const glm::vec2 dir(away.x * ca - away.y * sa,
                                        away.x * sa + away.y * ca);
                    glm::vec2 cand = a.position + dir *
                        std::max(30.0f, p.runSpeedMps * dt * 1.5f);
                    cand.x = std::clamp(cand.x, mn.x + 0.5f, mx.x - 0.5f);
                    cand.y = std::clamp(cand.y, mn.z + 0.5f, mx.z - 0.5f);
                    WildlifeEnvironmentSample ce;
                    if (!sampleEnvironment(cand.x, cand.y, ce)) continue;
                    float score = glm::dot(dir, away) +
                                  ce.shelterCover * 0.45f -
                                  ce.slope * 0.35f;
                    if (!p.canSwim && ce.waterBody) score -= 1.0f;
                    if (score > bestScore) {
                        bestScore = score;
                        best = cand;
                    }
                }
                a.targetPosition = best;
                a.targetAnimalId = predator.id;
                if (a.behavior != static_cast<std::uint8_t>(
                        WildlifeBehavior::Escaping)) {
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Escaping);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Fleeing);
                    a.behaviorTimeYears = 0.0f;
                }
                if (a.groupId != 0u) {
                    for (WildlifeGroup& g : state_.groups)
                        if (g.id == a.groupId)
                            g.alarmLevel = std::max(g.alarmLevel, 0.9f);
                }
                return;
            }
        }
        if (current == WildlifeBehavior::Escaping && a.fear > 0.20f &&
            a.behaviorTimeYears < dt * 2.0f) {
            a.activity = static_cast<std::uint8_t>(WildlifeActivity::Fleeing);
            return;
        }
        if (a.groupId != 0u) {
            for (const WildlifeGroup& g : state_.groups) {
                if (g.id == a.groupId && g.alarmLevel > 0.35f &&
                    p.groupAlarmResponse > 0.2f) {
                    a.fear = clamp01(std::max(a.fear, g.alarmLevel *
                                              p.groupAlarmResponse));
                    if (a.fear > 0.3f && current !=
                            WildlifeBehavior::Escaping) {
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Escaping);
                        a.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Fleeing);
                        a.behaviorTimeYears = 0.0f;
                        a.targetPosition = a.position + a.heading * 25.0f;
                        return;
                    }
                }
            }
        }
        if ((current == WildlifeBehavior::Hunting ||
             current == WildlifeBehavior::Stalking) &&
            a.targetAnimalId != 0u && a.energy > 0.01f) {
            auto it = idToIndex.find(a.targetAnimalId);
            if (it != idToIndex.end() && it->second < state_.animals.size() &&
                !deadMask[it->second]) {
                const WildlifeAnimal& prey = state_.animals[it->second];
                const float d = glm::distance(a.position, prey.position);
                const float range = std::max(p.threatDetectionRangeMeters,
                                             p.visionRangeMeters) *
                                    config_.perceptionQuality;
                const float attackRange = std::max(2.0f,
                    (p.bodyLengthMeters +
                     profiles_[prey.speciesIndex].bodyLengthMeters) * 0.65f + 1.0f);
                const bool canFinish = d <= attackRange * 1.5f;
                const bool willing = a.hydration > 0.22f &&
                    (canFinish ||
                     a.hunger > p.huntingEnergyThreshold * 0.55f);
                if (d <= range && willing) {
                    auto nextBehavior = current;
                    const bool preyAlarmed =
                        prey.behavior == static_cast<std::uint8_t>(
                            WildlifeBehavior::Escaping) ||
                        prey.behavior == static_cast<std::uint8_t>(
                            WildlifeBehavior::Running) ||
                        prey.activity == static_cast<std::uint8_t>(
                            WildlifeActivity::Fleeing);
                    if (preyAlarmed ||
                        d > p.foodDetectionRangeMeters * 0.75f) {
                        nextBehavior = WildlifeBehavior::Hunting;
                    } else if (d > attackRange * 1.5f) {
                        nextBehavior = WildlifeBehavior::Stalking;
                    }
                    a.behavior = static_cast<std::uint8_t>(nextBehavior);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Feeding);
                    a.targetPosition = prey.position;
                    return;
                }
            }
        }
        if (a.hydration < 0.48f ||
            (env.waterAvailability < 0.12f && a.hydration < 0.60f)) {
            a.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Drinking);
            a.activity = static_cast<std::uint8_t>(WildlifeActivity::Feeding);
            a.targetPosition = (env.waterAvailability > 0.12f || env.waterBody)
                ? a.position : chooseResourceTarget(a, p, 1);
            a.behaviorTimeYears = 0.0f;
            return;
        }
        if (config_.predatorPreyEnabled && !p.preySpeciesIds.empty() &&
            (a.hunger > 0.28f || a.energy < 0.72f)) {
            std::size_t preyIdx = state_.animals.size();
            float preyDist = std::numeric_limits<float>::max();
            if (nearestPrey(a, p, preyDist, preyIdx)) {
                const WildlifeAnimal& prey = state_.animals[preyIdx];
                if (a.targetAnimalId != prey.id) a.huntTimer = 0.0f;
                a.targetAnimalId = prey.id;
                a.targetPosition = prey.position;
                const float attackRange = std::max(2.0f,
                    (p.bodyLengthMeters + profiles_[prey.speciesIndex].bodyLengthMeters) *
                        0.65f + 1.0f);
                const bool preyAlarmed =
                    prey.behavior == static_cast<std::uint8_t>(
                        WildlifeBehavior::Escaping) ||
                    prey.behavior == static_cast<std::uint8_t>(
                        WildlifeBehavior::Running) ||
                    prey.activity == static_cast<std::uint8_t>(
                        WildlifeActivity::Fleeing);
                const bool useHunting = preyDist <= attackRange ||
                    preyAlarmed ||
                    preyDist > p.foodDetectionRangeMeters * 0.75f;
                a.behavior = static_cast<std::uint8_t>(
                    useHunting ? WildlifeBehavior::Hunting
                               : WildlifeBehavior::Stalking);
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Feeding);
                a.behaviorTimeYears = 0.0f;
                return;
            }
            if (a.hunger > 0.35f) {
                // Try scavenging a nearby carcass.
                std::uint64_t carcassId = 0u;
                float best = std::max(30.0f, p.foodDetectionRangeMeters);
                for (const WildlifeCarcass& c : state_.carcasses) {
                    if (c.remainingMassKg <= 0.02f) continue;
                    const float d = glm::distance(a.position, c.position);
                    if (d < best) { best = d; carcassId = c.id; }
                }
                if (carcassId != 0u) {
                    a.targetCarcassId = carcassId;
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Scavenging);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Feeding);
                    return;
                }
            }
        }
        if (a.hunger > 0.30f || a.energy < 0.55f) {
            const bool herbivore = p.dietClass == WildlifeDietClass::Herbivore ||
                (p.plantDiet + p.fruitDiet > 0.45f &&
                 p.meatDiet < 0.35f);
            const bool carnivore = p.meatDiet > 0.65f &&
                                   p.scavengeDiet < 0.5f;
            if (!carnivore) {
                WildlifeBehavior foodBehavior = WildlifeBehavior::Grazing;
                if (herbivore) {
                    const float grassFood = p.plantDiet * env.forageGrassKg +
                                            p.insectDiet * env.forageInsectKg;
                    const float browseFood =
                        p.plantDiet * env.forageBrowseKg +
                        p.fruitDiet * env.forageFruitKg +
                        p.insectDiet * env.forageInsectKg * 0.4f;
                    if (browseFood > grassFood * 1.10f &&
                        (env.shrubCover + env.canopyCover) > 0.03f &&
                        p.category != WildlifeSpeciesCategory::Bird)
                        foodBehavior = WildlifeBehavior::Browsing;
                    else if (env.grassCover < 0.02f &&
                             env.forageBrowseKg > 1.0f &&
                             p.category != WildlifeSpeciesCategory::Bird)
                        foodBehavior = WildlifeBehavior::Browsing;
                    else
                        foodBehavior = WildlifeBehavior::Grazing;
                } else {
                    foodBehavior = WildlifeBehavior::SearchingFood;
                }
                const float localFood = foodBehavior == WildlifeBehavior::Grazing
                    ? p.plantDiet * env.forageGrassKg +
                      p.insectDiet * env.forageInsectKg
                    : foodBehavior == WildlifeBehavior::Browsing
                        ? p.plantDiet * env.forageBrowseKg +
                          p.fruitDiet * env.forageFruitKg +
                          p.insectDiet * env.forageInsectKg * 0.4f
                        : foodAvailability(p, env);
                const float demand = std::max(0.0001f,
                    p.foodRequirementKgPerKgDay * a.bodyMassKg * dtDays *
                    kForageScale);
                a.behavior = static_cast<std::uint8_t>(foodBehavior);
                a.activity = static_cast<std::uint8_t>(WildlifeActivity::Feeding);
                a.targetPosition = localFood > demand * 0.35f
                    ? a.position : chooseResourceTarget(a, p, 0);
                a.behaviorTimeYears = 0.0f;
                return;
            }
            a.behavior = static_cast<std::uint8_t>(
                WildlifeBehavior::SearchingFood);
            a.activity = static_cast<std::uint8_t>(WildlifeActivity::Feeding);
            a.targetPosition = !p.preySpeciesIds.empty()
                ? choosePreySearchTarget(a, p, env)
                : chooseResourceTarget(a, p, 0);
            a.behaviorTimeYears = 0.0f;
            return;
        }
        if (a.routeId != 0u &&
            current != WildlifeBehavior::Escaping &&
            current != WildlifeBehavior::Hunting &&
            current != WildlifeBehavior::Stalking &&
            a.hunger < 0.72f && a.hydration > 0.34f && a.fear < 0.5f) {
            a.behavior = static_cast<std::uint8_t>(
                WildlifeBehavior::Migrating);
            a.activity = static_cast<std::uint8_t>(
                WildlifeActivity::Migration);
            return;
        }
        float speciesPopulation = 0.0f;
        for (const WildlifeAnimal& other : state_.animals)
            if (other.speciesIndex == a.speciesIndex) speciesPopulation += 1.0f;
        for (const WildlifeCohort& other : state_.cohorts)
            if (other.speciesIndex == a.speciesIndex)
                speciesPopulation += static_cast<float>(other.count);
        const glm::vec3 bmn = bounds_.getMin();
        const glm::vec3 bmx = bounds_.getMax();
        const float worldAreaKm2 = std::max(1.0e-5f,
            (bmx.x - bmn.x) * (bmx.z - bmn.z) / 1.0e6f);
        const float carrying = std::max(2.0f,
            p.baseDensityPerSquareKm * worldAreaKm2 *
            config_.populationDensity *
            config_.speciesPopulationScale[std::min<std::size_t>(
                a.speciesIndex, 31u)] * 2.0f *
            std::max(0.25f, env.habitatSuitability));
        if (config_.reproductionEnabled && speciesPopulation < carrying &&
            a.ageYears >= p.maturityAgeYears &&
            !a.pregnant && a.reproductionCooldownYears <= 0.0f &&
            a.health > 0.60f && a.energy > p.reproductionEnergyThreshold &&
            a.hydration > 0.45f && a.sex != static_cast<std::uint8_t>(
                WildlifeSex::Unknown)) {
            std::size_t mateIdx = state_.animals.size();
            float mateDist = std::numeric_limits<float>::max();
            if (nearestMate(a, p, mateDist, mateIdx)) {
                a.targetAnimalId = state_.animals[mateIdx].id;
                a.targetPosition = state_.animals[mateIdx].position;
                const float closeDist = std::max(2.5f,
                    (p.bodyLengthMeters * 2.0f) + 1.5f);
                a.behavior = static_cast<std::uint8_t>(
                    mateDist <= closeDist ? WildlifeBehavior::Mating
                                          : WildlifeBehavior::Courtship);
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Reproduction);
                a.behaviorTimeYears = 0.0f;
                return;
            }
        }
        if (weatherStress > 0.38f || env.floodSusceptibility > 0.65f) {
            a.behavior = static_cast<std::uint8_t>(
                WildlifeBehavior::SeekingShelter);
            a.activity = static_cast<std::uint8_t>(WildlifeActivity::Moving);
            a.targetPosition = chooseResourceTarget(a, p, 2);
            a.behaviorTimeYears = 0.0f;
            return;
        }
        if (config_.migrationEnabled && p.migratory && a.routeId == 0u &&
            a.behavior != static_cast<std::uint8_t>(
                WildlifeBehavior::Escaping)) {
            const float season = season01(state_.timeYears);
            const bool seasonalWindow = season >= p.migrationSeasonStart &&
                                        season <= p.migrationSeasonEnd;
            const bool resourceTrigger = a.stress > p.migrationStressThreshold ||
                env.habitatSuitability < 0.35f ||
                foodAvailability(p, env) < p.foodRequirementKgPerKgDay *
                    p.bodyMassKg * 4.0f;
            if ((seasonalWindow || resourceTrigger) &&
                a.ageYears >= p.maturityAgeYears * 0.5f &&
                (stepNumber + static_cast<int>(a.id & 0xFFu)) % 3 == 0) {
                if (createRoute(a, p, env, seasonalWindow)) return;
            }
        }
        if (p.socialStructure != WildlifeSocialStructure::Solitary &&
            a.groupId != 0u) {
            const WildlifeGroup* group = nullptr;
            for (const WildlifeGroup& g : state_.groups)
                if (g.id == a.groupId) { group = &g; break; }
            if (group) {
                const float groupDist = glm::distance(a.position, group->center);
                if (groupDist > p.groupSeparationMeters * 1.5f ||
                    group->activity == static_cast<std::uint8_t>(
                        WildlifeActivity::Resting)) {
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::FollowingGroup);
                    a.activity = group->activity;
                    a.targetPosition = group->center;
                    return;
                }
            }
        }
        const float dayPhase = static_cast<float>(
            std::fmod(std::max(0.0, state_.timeYears) * 365.25, 1.0));
        const bool sleepWindow =
            p.activityPattern == WildlifeActivityPattern::Nocturnal
                ? (dayPhase > 0.05f && dayPhase < 0.42f)
                : (dayPhase < 0.08f || dayPhase > 0.92f);
        if (sleepWindow && a.hunger < 0.55f && a.hydration > 0.35f &&
            a.fear < 0.2f) {
            if (a.behavior != static_cast<std::uint8_t>(
                    WildlifeBehavior::Sleeping)) {
                a.behavior = static_cast<std::uint8_t>(
                    WildlifeBehavior::Sleeping);
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Resting);
                a.behaviorTimeYears = 0.0f;
            }
            return;
        }
        // Hysteresis: keep non-urgent current behavior for a meaningful time.
        const bool activeBehavior =
            current == WildlifeBehavior::Grazing ||
            current == WildlifeBehavior::Browsing ||
            current == WildlifeBehavior::Drinking ||
            current == WildlifeBehavior::Resting ||
            current == WildlifeBehavior::Exploring ||
            current == WildlifeBehavior::Walking ||
            current == WildlifeBehavior::FollowingGroup;
        if (activeBehavior && a.behaviorTimeYears < dt * 1.25f &&
            a.hunger < 0.60f && a.hydration > 0.35f && a.fear < 0.3f &&
            a.stress < 0.7f) {
            return;
        }
        if (current == WildlifeBehavior::Resting &&
            weatherStress < 0.35f && a.hunger < 0.5f) {
            return;
        }
        const float roll = hash01(hashAnimal(a, stepNumber, 92));
        WildlifeBehavior idleBehavior = WildlifeBehavior::Exploring;
        if (roll < 0.14f || a.energy < 0.42f || a.stress > 0.50f) {
            idleBehavior = WildlifeBehavior::Resting;
        } else if (roll < 0.28f) {
            idleBehavior = WildlifeBehavior::Investigating;
        } else if (roll < 0.42f && a.energy > 0.50f &&
                   p.runSpeedMps > p.walkSpeedMps * 1.4f) {
            idleBehavior = WildlifeBehavior::Running;
        } else if (roll < 0.80f) {
            idleBehavior = WildlifeBehavior::Exploring;
        } else {
            idleBehavior = WildlifeBehavior::Walking;
        }
        a.behavior = static_cast<std::uint8_t>(idleBehavior);
        a.activity = static_cast<std::uint8_t>(
            idleBehavior == WildlifeBehavior::Investigating ||
                    idleBehavior == WildlifeBehavior::Resting
                ? WildlifeActivity::Idle : WildlifeActivity::Moving);
        a.targetPosition = pickExploreTarget(a, p, env);
        a.behaviorTimeYears = 0.0f;
    };

    auto resolveAttack = [&](WildlifeAnimal& predator,
                             const WildlifeSpeciesProfile& pp,
                             std::size_t preyIdx,
                             float requestedRange = 0.0f) -> bool {
        if (preyIdx >= state_.animals.size() || deadMask[preyIdx]) return false;
        WildlifeAnimal& prey = state_.animals[preyIdx];
        if (prey.speciesIndex >= profiles_.size()) return false;
        const WildlifeSpeciesProfile& preyP = profiles_[prey.speciesIndex];
        const float d = glm::distance(predator.position, prey.position);
        const float attackRange = std::max(2.0f,
            (pp.bodyLengthMeters + preyP.bodyLengthMeters) * 0.65f + 1.0f);
        const float allowedRange = requestedRange > 0.0f
            ? std::max(requestedRange, attackRange) : attackRange * 1.25f;
        if (d > allowedRange) return false;
        WildlifeEnvironmentSample preyEnv;
        sampleEnvironment(prey.position.x, prey.position.y, preyEnv);
        float chance = std::max(0.0f, pp.baseHuntSuccess);
        chance *= 1.0f - 0.45f * clamp01(d / std::max(1.0f, allowedRange));
        chance *= 0.55f + 0.45f * clamp01(predator.energy);
        chance *= 1.0f - 0.30f * clamp01(preyEnv.shelterCover);
        chance *= 1.0f - 0.20f * clamp01(preyEnv.slope * 0.5f);
        const float preyCondition = clamp01(prey.health * 0.6f +
                                            (1.0f - prey.energy) * 0.2f +
                                            (1.0f - prey.hydration) * 0.2f);
        chance *= 1.15f - 0.35f * preyCondition;
        if (prey.developmentalStage == static_cast<std::uint8_t>(
                WildlifeDevelopmentalStage::Juvenile))
            chance *= 1.35f;
        else if (prey.developmentalStage == static_cast<std::uint8_t>(
                     WildlifeDevelopmentalStage::Senior))
            chance *= 1.15f;
        if (prey.behavior == static_cast<std::uint8_t>(
                WildlifeBehavior::DefendingTerritory))
            chance *= 1.0f - 0.35f * clamp01(preyP.defenseCapability);
        std::uint32_t defenders = 0u;
        if (prey.groupId != 0u) {
            for (const WildlifeGroup& g : state_.groups)
                if (g.id == prey.groupId) {
                    defenders = g.memberCount;
                    break;
                }
        }
        if (defenders > 1u) {
            const std::uint32_t effectiveDefenders = std::min(defenders, 6u);
            chance /= 1.0f + 0.16f *
                static_cast<float>(effectiveDefenders - 1u) *
                std::max(0.0f, preyP.defenseCapability) +
                0.06f * static_cast<float>(effectiveDefenders - 1u);
        }
        chance *= 1.0f - 0.25f * clamp01(preyP.escapeSpeedBonus);
        const float speedEdge = clamp01(
            (preyP.runSpeedMps - pp.runSpeedMps) /
            std::max(0.5f, preyP.runSpeedMps));
        chance *= 1.0f - 0.30f * speedEdge;
        chance = std::clamp(chance, 0.02f, 0.92f);
        const std::uint64_t h = hashCombine(
            hashAnimal(predator, stepNumber, 37), prey.id);
        if (hash01(h) < chance) {
            const float demand = std::max(0.001f,
                pp.foodRequirementKgPerKgDay * predator.bodyMassKg * dtDays);
            killAnimal(preyIdx, "predation");
            if (!newCarcasses.empty()) {
                WildlifeCarcass& c = newCarcasses.back();
                const float meal = std::min(c.remainingMassKg,
                                            demand * 1.6f);
                c.remainingMassKg = std::max(0.0f,
                                             c.remainingMassKg - meal);
                if (c.remainingMassKg <= 0.02f) c.consumed = true;
            }
            predator.energy = std::min(pp.maxEnergy,
                                       predator.energy + 1.0f);
            predator.hunger = clamp01(predator.hunger - 1.0f);
            predator.kills += 1u;
            predator.huntTimer = 0.0f;
            predator.targetAnimalId = 0u;
            predator.behavior = static_cast<std::uint8_t>(
                WildlifeBehavior::Idle);
            predator.activity = static_cast<std::uint8_t>(
                WildlifeActivity::Idle);
            predator.behaviorTimeYears = 0.0f;
            predator.speedMps = 0.0f;
            predator.velocity = glm::vec2(0.0f);
            return true;
        }
        prey.fear = 1.0f;
        prey.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Escaping);
        prey.activity = static_cast<std::uint8_t>(WildlifeActivity::Fleeing);
        prey.behaviorTimeYears = 0.0f;
        prey.targetAnimalId = predator.id;
        glm::vec2 away = prey.position - predator.position;
        if (glm::length(away) < 1.0e-4f) away = prey.heading;
        if (glm::length(away) < 1.0e-4f) away = glm::vec2(1.0f, 0.0f);
        away = glm::normalize(away);
        prey.targetPosition = prey.position +
            away * std::max(30.0f, preyP.homeRangeRadiusMeters * 0.25f);
        if (prey.groupId != 0u) {
            for (WildlifeGroup& g : state_.groups)
                if (g.id == prey.groupId)
                    g.alarmLevel = std::max(g.alarmLevel, 0.9f);
        }
        if (hash01(hashCombine(h, 0x99u)) < pp.injuryRisk) {
            predator.health = clamp01(predator.health - 0.08f);
            predator.stress = clamp01(predator.stress + 0.20f);
        }
        if (prey.behavior == static_cast<std::uint8_t>(
                WildlifeBehavior::DefendingTerritory)) {
            predator.health = clamp01(predator.health -
                0.06f * clamp01(preyP.defenseCapability));
            predator.stress = clamp01(predator.stress + 0.12f);
        }
        predator.huntTimer += dt;
        return false;
    };

    auto findMotherIndex = [&](const WildlifeAnimal& a) -> std::size_t {
        if (a.motherId == 0u) return state_.animals.size();
        auto it = idToIndex.find(a.motherId);
        if (it == idToIndex.end() || deadMask[it->second])
            return state_.animals.size();
        return it->second;
    };

    for (std::size_t i = 0; i < state_.animals.size(); ++i) {
        if (deadMask[i]) continue;
        WildlifeAnimal& a = state_.animals[i];
        if (a.speciesIndex >= profiles_.size()) continue;
        const WildlifeSpeciesProfile& p = profiles_[a.speciesIndex];
        WildlifeEnvironmentSample env;
        if (!sampleEnvironment(a.position.x, a.position.y, env)) continue;
        env.habitatSuitability = habitatSuitability(p, env);

        a.behaviorTimeYears += dt;
        a.reproductionCooldownYears = std::max(0.0f,
                                               a.reproductionCooldownYears - dt);
        a.perceptionTimer -= dt;
        const auto currentBehavior = static_cast<WildlifeBehavior>(a.behavior);
        const bool urgent =
            currentBehavior == WildlifeBehavior::Escaping ||
            currentBehavior == WildlifeBehavior::Hunting ||
            currentBehavior == WildlifeBehavior::Stalking ||
            a.hunger > 0.72f || a.hydration < 0.32f || a.fear > 0.30f;
        if (a.perceptionTimer <= 0.0f || urgent) {
            decideBehavior(a, p, env);
            a.perceptionTimer = std::max(dt, p.perceptionIntervalYears);
            env.habitatSuitability = habitatSuitability(p, env);
        }

        // Parental care: dependent juveniles stay close to their mother
        // unless fleeing or actively hunting.
        const bool dependent = a.motherId != 0u &&
            a.ageYears < p.maturityAgeYears * 0.65f;
        const std::size_t motherIdx = dependent ? findMotherIndex(a)
                                                : state_.animals.size();
        if (motherIdx < state_.animals.size()) {
            const WildlifeAnimal& mother = state_.animals[motherIdx];
            const float motherDist = glm::distance(a.position, mother.position);
            const float followDist = std::max(6.0f,
                                              p.groupSeparationMeters * 2.0f);
            const auto jb = static_cast<WildlifeBehavior>(a.behavior);
            const bool canFollow = jb == WildlifeBehavior::Idle ||
                jb == WildlifeBehavior::Walking ||
                jb == WildlifeBehavior::Exploring ||
                jb == WildlifeBehavior::FollowingGroup ||
                jb == WildlifeBehavior::Resting;
            if (motherDist > followDist && canFollow) {
                a.behavior = static_cast<std::uint8_t>(
                    WildlifeBehavior::FollowingGroup);
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Social);
                a.targetPosition = mother.position;
            }
        }

        bool moved = false;
        const auto behavior = static_cast<WildlifeBehavior>(a.behavior);
        const float bodyTargetDist = std::max(1.5f,
                                              p.bodyLengthMeters * 0.8f);
        switch (behavior) {
            case WildlifeBehavior::Escaping: {
                glm::vec2 away = a.targetPosition - a.position;
                if (glm::length(away) < 1.0f && a.targetAnimalId != 0u) {
                    auto it = idToIndex.find(a.targetAnimalId);
                    if (it != idToIndex.end() && !deadMask[it->second])
                        away = a.position - state_.animals[it->second].position;
                }
                if (glm::length(away) < 1.0e-4f) away = a.heading;
                float speed = std::min(p.maxSpeedMps,
                    p.runSpeedMps + p.escapeSpeedBonus);
                if (p.canFly) speed = std::max(speed,
                    std::min(p.maxSpeedMps, p.flightSpeedMps));
                moveAnimal(a, p, away, speed, env, moved);
                a.fear = std::max(0.0f, a.fear - dt * 3.0f);
                if (a.behaviorTimeYears > 0.035f && a.fear < 0.35f) {
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Idle);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Idle);
                    a.targetAnimalId = 0u;
                    a.behaviorTimeYears = 0.0f;
                    a.speedMps = 0.0f;
                    a.velocity = glm::vec2(0.0f);
                }
                break;
            }
            case WildlifeBehavior::Stalking:
            case WildlifeBehavior::Hunting: {
                auto it = idToIndex.find(a.targetAnimalId);
                if (it == idToIndex.end() || deadMask[it->second] ||
                    it->second >= state_.animals.size()) {
                    a.targetAnimalId = 0u;
                    a.huntTimer = 0.0f;
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::SearchingFood);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Feeding);
                    a.targetPosition = chooseResourceTarget(a, p, 0);
                    break;
                }
                const std::size_t preyIdx = it->second;
                const WildlifeAnimal& prey = state_.animals[preyIdx];
                const float d = glm::distance(a.position, prey.position);
                const float attackRange = std::max(2.0f,
                    (p.bodyLengthMeters +
                     profiles_[prey.speciesIndex].bodyLengthMeters) * 0.65f + 1.0f);
                a.targetPosition = prey.position;
                a.huntTimer += dt;
                const float huntTimeout = std::max(p.huntingTimeoutYears,
                                                   dt * 6.0f);
                const bool abandon =
                    a.hunger < std::max(0.10f,
                                        p.huntingEnergyThreshold * 0.65f) ||
                    a.huntTimer > huntTimeout ||
                    a.energy < 0.01f;
                if (d <= attackRange) {
                    resolveAttack(a, p, preyIdx);
                    if (a.behavior == static_cast<std::uint8_t>(
                            WildlifeBehavior::Idle))
                        break;
                    if (abandon || a.huntTimer > huntTimeout) {
                        a.targetAnimalId = 0u;
                        a.huntTimer = 0.0f;
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Idle);
                        a.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Idle);
                        a.behaviorTimeYears = 0.0f;
                    }
                    break;
                }
                if (abandon) {
                    a.targetAnimalId = 0u;
                    a.huntTimer = 0.0f;
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Idle);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Idle);
                    a.behaviorTimeYears = 0.0f;
                    break;
                }
                float speed = behavior == WildlifeBehavior::Hunting
                    ? std::min(p.maxSpeedMps, p.runSpeedMps)
                    : std::min(p.maxSpeedMps, p.walkSpeedMps * 1.35f);
                if (p.canFly) speed = std::max(speed,
                    std::min(p.maxSpeedMps, p.flightSpeedMps));
                const glm::vec2 preMove = a.position;
                moveAnimal(a, p, prey.position - a.position, speed, env,
                           moved, d);
                if (moved) {
                    const float movedDistance = glm::distance(preMove,
                                                              a.position);
                    const float strikeEnvelope = attackRange +
                        0.40f * movedDistance;
                    const float d2 = glm::distance(a.position,
                                                   prey.position);
                    if (d2 <= strikeEnvelope) {
                        resolveAttack(a, p, preyIdx, strikeEnvelope);
                    }
                }
                break;
            }
            case WildlifeBehavior::Grazing:
            case WildlifeBehavior::Browsing:
            case WildlifeBehavior::Drinking: {
                float d = glm::distance(a.position, a.targetPosition);
                bool atTarget = d <= bodyTargetDist;
                if (!atTarget && a.behaviorTimeYears < 0.11f) {
                    moveAnimal(a, p, a.targetPosition - a.position,
                               p.walkSpeedMps, env, moved, d);
                    d = glm::distance(a.position, a.targetPosition);
                    atTarget = d <= bodyTargetDist * 1.5f;
                } else if (!atTarget) {
                    a.targetPosition = chooseResourceTarget(a, p,
                        behavior == WildlifeBehavior::Drinking ? 1 : 0);
                    d = glm::distance(a.position, a.targetPosition);
                    atTarget = d <= bodyTargetDist * 1.5f;
                }
                if (atTarget || d <= bodyTargetDist * 2.5f ||
                    moved == false) {
                    if (behavior == WildlifeBehavior::Drinking) {
                        if (tryDrink(a, p, env)) {
                            a.activity = static_cast<std::uint8_t>(
                                WildlifeActivity::Feeding);
                            // Keep Drinking visible for this step; the next
                            // deterministic decision may select Resting.
                        }
                    } else {
                        float consumed = 0.0f;
                        if (tryFeed(a, p, env, consumed)) {
                            a.activity = static_cast<std::uint8_t>(
                                WildlifeActivity::Feeding);
                            // Keep Grazing/Browsing visible for this step;
                            // the next decision may select Resting.
                        }
                    }
                }
                if (!moved && atTarget) {
                    a.speedMps = 0.0f;
                    a.velocity = glm::vec2(0.0f);
                }
                break;
            }
            case WildlifeBehavior::SearchingFood: {
                float d = glm::distance(a.position, a.targetPosition);
                if (d > bodyTargetDist && a.behaviorTimeYears < 0.10f) {
                    moveAnimal(a, p, a.targetPosition - a.position,
                               p.walkSpeedMps, env, moved, d);
                    d = glm::distance(a.position, a.targetPosition);
                } else {
                    a.speedMps = 0.0f;
                    a.velocity = glm::vec2(0.0f);
                }
                if (d <= bodyTargetDist * 2.0f || !moved) {
                    float consumed = 0.0f;
                    if (p.meatDiet + p.scavengeDiet > 0.5f &&
                        p.plantDiet + p.fruitDiet + p.insectDiet < 0.4f) {
                        // Carnivore/scavenger without live prey nearby: look
                        // for a carcass, otherwise keep moving/searching.
                        std::uint64_t carcassId = 0u;
                        float best = std::max(30.0f,
                                              p.foodDetectionRangeMeters);
                        for (const WildlifeCarcass& c : state_.carcasses) {
                            if (c.remainingMassKg <= 0.02f) continue;
                            const float cd = glm::distance(a.position,
                                                           c.position);
                            if (cd < best) { best = cd; carcassId = c.id; }
                        }
                        if (carcassId != 0u) {
                            a.targetCarcassId = carcassId;
                            a.behavior = static_cast<std::uint8_t>(
                                WildlifeBehavior::Scavenging);
                            a.behaviorTimeYears = 0.0f;
                        } else {
                            a.perceptionTimer = 0.0f;
                            a.behavior = static_cast<std::uint8_t>(
                                WildlifeBehavior::Exploring);
                            a.activity = static_cast<std::uint8_t>(
                                WildlifeActivity::Moving);
                            a.targetPosition = pickExploreTarget(a, p, env);
                            a.behaviorTimeYears = 0.0f;
                        }
                    } else if (tryFeed(a, p, env, consumed)) {
                        a.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Feeding);
                    } else {
                        a.perceptionTimer = 0.0f;
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Idle);
                        a.behaviorTimeYears = 0.0f;
                    }
                }
                break;
            }
            case WildlifeBehavior::Scavenging: {
                auto findCarcass = [&]() -> WildlifeCarcass* {
                    for (WildlifeCarcass& c : state_.carcasses)
                        if (c.id == a.targetCarcassId) return &c;
                    return nullptr;
                };
                WildlifeCarcass* c = findCarcass();
                if (!c || c->remainingMassKg <= 0.02f) {
                    a.targetCarcassId = 0u;
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Idle);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Idle);
                    a.behaviorTimeYears = 0.0f;
                    break;
                }
                const float d = glm::distance(a.position, c->position);
                if (d > std::max(2.5f, p.bodyLengthMeters * 0.8f))
                    moveAnimal(a, p, c->position - a.position,
                               p.walkSpeedMps * 1.1f, env, moved, d);
                else {
                    a.speedMps = 0.0f;
                    a.velocity = glm::vec2(0.0f);
                    const float demand = std::max(0.001f,
                        p.foodRequirementKgPerKgDay * a.bodyMassKg * dtDays);
                    const float meal = std::min(c->remainingMassKg,
                                                demand * 1.4f);
                    c->remainingMassKg = std::max(0.0f,
                                                  c->remainingMassKg - meal);
                    if (c->remainingMassKg <= 0.02f) c->consumed = true;
                    const float ratio = clamp01(meal /
                        std::max(demand, 1.0e-5f));
                    a.energy = std::min(p.maxEnergy,
                                        a.energy + 0.55f * ratio);
                    a.hunger = clamp01(a.hunger - 0.70f * ratio);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Feeding);
                    if (a.hunger < 0.12f || c->remainingMassKg <= 0.02f) {
                        a.targetCarcassId = 0u;
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Idle);
                        a.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Idle);
                        a.behaviorTimeYears = 0.0f;
                    }
                }
                break;
            }
            case WildlifeBehavior::SeekingShelter: {
                const float d = glm::distance(a.position, a.targetPosition);
                if (d > bodyTargetDist && a.behaviorTimeYears < 0.10f)
                    moveAnimal(a, p, a.targetPosition - a.position,
                               p.walkSpeedMps * 1.2f, env, moved, d);
                else {
                    a.speedMps = 0.0f;
                    a.velocity = glm::vec2(0.0f);
                }
                // Keep SeekingShelter observable for this step; the next
                // deterministic decision may transition to Resting.
                break;
            }
            case WildlifeBehavior::FollowingGroup: {
                const WildlifeGroup* group = nullptr;
                for (const WildlifeGroup& g : state_.groups)
                    if (g.id == a.groupId) { group = &g; break; }
                glm::vec2 target = a.targetPosition;
                glm::vec2 desired(0.0f);
                if (group) {
                    target = group->center;
                    desired = target - a.position;
                    const float gd = glm::length(desired);
                    if (group->alarmLevel > 0.5f &&
                        p.groupAlarmResponse > 0.25f) {
                        a.fear = clamp01(std::max(a.fear,
                            group->alarmLevel * p.groupAlarmResponse));
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Escaping);
                        a.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Fleeing);
                        a.behaviorTimeYears = 0.0f;
                        a.targetPosition = a.position +
                            (glm::length(group->velocity) > 0.1f
                                ? glm::normalize(group->velocity)
                                : a.heading) *
                                std::max(30.0f,
                                         p.homeRangeRadiusMeters * 0.25f);
                        break;
                    }
                    if (gd > p.groupSeparationMeters * 1.8f) {
                        desired = glm::normalize(desired) *
                            (p.walkSpeedMps * (gd > 45.0f ? 1.8f : 1.0f));
                    } else {
                        desired = group->velocity *
                            p.groupAlignment;
                    }
                    // Separation from nearby group members.
                    const float sepRadius = std::max(2.0f,
                        p.groupSeparationMeters * 2.0f);
                    spatialGrid_.query(a.position.x, a.position.y, sepRadius,
                                       scratchIndices2_);
                    for (std::uint32_t j : scratchIndices2_) {
                        if (j >= state_.animals.size() || j == i) continue;
                        const WildlifeAnimal& b = state_.animals[j];
                        if (b.speciesIndex != a.speciesIndex ||
                            b.groupId != a.groupId) continue;
                        glm::vec2 diff = a.position - b.position;
                        const float dd = glm::length(diff);
                        if (dd > 1.0e-4f && dd < sepRadius) {
                            desired += (diff / dd) *
                                (1.0f - dd / sepRadius) *
                                p.walkSpeedMps * 0.8f;
                        }
                    }
                } else if (dependent && motherIdx < state_.animals.size()) {
                    target = state_.animals[motherIdx].position;
                    desired = target - a.position;
                    if (glm::length(desired) < bodyTargetDist)
                        desired = glm::vec2(0.0f);
                }
                const float dl = glm::length(desired);
                if (dl > 0.05f)
                    moveAnimal(a, p, desired / dl,
                               std::min(p.maxSpeedMps, std::max(p.walkSpeedMps,
                                                                dl)),
                               env, moved, dl);
                else {
                    a.speedMps = 0.0f;
                    a.velocity = glm::vec2(0.0f);
                }
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Social);
                if (group && a.behaviorTimeYears > 0.06f &&
                    glm::distance(a.position, group->center) <
                        p.groupSeparationMeters * 2.0f) {
                    a.behavior = static_cast<std::uint8_t>(
                        group->activity == static_cast<std::uint8_t>(
                            WildlifeActivity::Resting)
                            ? WildlifeBehavior::Resting
                            : WildlifeBehavior::Idle);
                    a.activity = group->activity;
                    a.behaviorTimeYears = 0.0f;
                }
                break;
            }
            case WildlifeBehavior::Courtship:
            case WildlifeBehavior::Mating: {
                auto it = idToIndex.find(a.targetAnimalId);
                if (it == idToIndex.end() || deadMask[it->second] ||
                    it->second >= state_.animals.size()) {
                    a.targetAnimalId = 0u;
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Idle);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Idle);
                    a.behaviorTimeYears = 0.0f;
                    break;
                }
                WildlifeAnimal& mate = state_.animals[it->second];
                const float closeDist = std::max(2.5f,
                    p.bodyLengthMeters * 2.0f + 1.5f);
                const float d = glm::distance(a.position, mate.position);
                if (d > closeDist) {
                    moveAnimal(a, p, mate.position - a.position,
                               p.walkSpeedMps * 1.15f, env, moved, d);
                    if (behavior == WildlifeBehavior::Mating) {
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Courtship);
                        a.behaviorTimeYears = 0.0f;
                    }
                    break;
                }
                a.speedMps = 0.0f;
                a.velocity = glm::vec2(0.0f);
                a.behavior = static_cast<std::uint8_t>(
                    WildlifeBehavior::Mating);
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Reproduction);
                if (config_.reproductionEnabled &&
                    a.reproductionCooldownYears <= 0.0f &&
                    mate.reproductionCooldownYears <= 0.0f &&
                    a.ageYears >= p.maturityAgeYears * 0.95f &&
                    mate.ageYears >= p.maturityAgeYears * 0.95f &&
                    a.health > 0.45f && mate.health > 0.45f) {
                    WildlifeAnimal* female = nullptr;
                    WildlifeAnimal* male = nullptr;
                    if (a.sex == static_cast<std::uint8_t>(
                            WildlifeSex::Female) &&
                        mate.sex == static_cast<std::uint8_t>(
                            WildlifeSex::Male)) {
                        female = &a; male = &mate;
                    } else if (mate.sex == static_cast<std::uint8_t>(
                                   WildlifeSex::Female) &&
                               a.sex == static_cast<std::uint8_t>(
                                   WildlifeSex::Male)) {
                        female = &mate; male = &a;
                    }
                    if (female && male && !female->pregnant) {
                        female->pregnant = true;
                        female->gestationRemainingYears =
                            std::max(dt, p.gestationYears);
                        female->reproductionCooldownYears =
                            std::max(p.reproductionCooldownYears, dt);
                        male->reproductionCooldownYears =
                            std::max(p.reproductionCooldownYears * 0.5f, dt);
                        male->offspringFathered += 1u;
                        ++state_.matings;
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::FeedingOffspring);
                        a.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Reproduction);
                        a.behaviorTimeYears = 0.0f;
                        mate.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Idle);
                        mate.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Idle);
                        mate.targetAnimalId = 0u;
                        mate.speedMps = 0.0f;
                        mate.velocity = glm::vec2(0.0f);
                    }
                }
                break;
            }
            case WildlifeBehavior::Migrating: {
                const WildlifeMigrationRoute* route = nullptr;
                for (const WildlifeMigrationRoute& r : state_.routes)
                    if (r.id == a.routeId) { route = &r; break; }
                if (!route || route->waypoints.empty() ||
                    a.routeWaypoint >= route->waypoints.size()) {
                    a.routeId = 0u;
                    a.routeWaypoint = 0u;
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Exploring);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Moving);
                    a.targetPosition = pickExploreTarget(a, p, env);
                    a.behaviorTimeYears = 0.0f;
                    break;
                }
                a.targetPosition = route->waypoints[a.routeWaypoint];
                const float d = glm::distance(a.position, a.targetPosition);
                const float reach = std::max(4.0f, p.bodyLengthMeters * 1.5f);
                if (d <= reach) {
                    ++a.routeWaypoint;
                    if (a.routeWaypoint >= route->waypoints.size()) {
                        a.routeId = 0u;
                        a.routeWaypoint = 0u;
                        a.behavior = static_cast<std::uint8_t>(
                            WildlifeBehavior::Idle);
                        a.activity = static_cast<std::uint8_t>(
                            WildlifeActivity::Idle);
                        a.behaviorTimeYears = 0.0f;
                    }
                } else {
                    float speed = std::min(p.maxSpeedMps,
                        a.fear > 0.4f ? p.runSpeedMps
                                      : p.walkSpeedMps * 1.35f);
                    if (p.canFly) speed = std::max(speed,
                        std::min(p.maxSpeedMps, p.flightSpeedMps));
                    moveAnimal(a, p, a.targetPosition - a.position, speed,
                               env, moved, d);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Migration);
                }
                break;
            }
            case WildlifeBehavior::Resting:
            case WildlifeBehavior::Sleeping:
            case WildlifeBehavior::FeedingOffspring:
            case WildlifeBehavior::Idle:
            case WildlifeBehavior::DefendingTerritory: {
                a.speedMps = 0.0f;
                a.velocity = glm::vec2(0.0f);
                if (behavior == WildlifeBehavior::DefendingTerritory) {
                    const float d = glm::distance(a.position, a.targetPosition);
                    if (d > bodyTargetDist)
                        moveAnimal(a, p, a.targetPosition - a.position,
                                   p.walkSpeedMps, env, moved, d);
                }
                if (behavior == WildlifeBehavior::FeedingOffspring &&
                    a.behaviorTimeYears < dt * 1.5f) {
                    break;
                }
                if (behavior == WildlifeBehavior::Sleeping &&
                    a.behaviorTimeYears > 0.22f) {
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Idle);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Idle);
                    a.behaviorTimeYears = 0.0f;
                } else if (behavior == WildlifeBehavior::Resting &&
                           a.behaviorTimeYears > 0.14f &&
                           a.hunger < 0.5f && a.hydration > 0.45f) {
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Idle);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Idle);
                    a.behaviorTimeYears = 0.0f;
                }
                break;
            }
            case WildlifeBehavior::Walking:
            case WildlifeBehavior::Running:
            case WildlifeBehavior::Exploring:
            case WildlifeBehavior::Investigating: {
                const float d = glm::distance(a.position, a.targetPosition);
                if (d > bodyTargetDist && a.behaviorTimeYears < 0.14f) {
                    float speed = behavior == WildlifeBehavior::Running
                        ? std::min(p.maxSpeedMps, p.runSpeedMps)
                        : p.walkSpeedMps;
                    if (p.canFly) speed = std::max(speed,
                        std::min(p.maxSpeedMps, p.flightSpeedMps));
                    moveAnimal(a, p, a.targetPosition - a.position, speed,
                               env, moved, d);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Moving);
                } else {
                    a.speedMps = 0.0f;
                    a.velocity = glm::vec2(0.0f);
                }
                break;
            }
            default: {
                a.speedMps = 0.0f;
                a.velocity = glm::vec2(0.0f);
                break;
            }
        }
        const auto settledBehavior =
            static_cast<WildlifeBehavior>(a.behavior);
        if (a.speedMps < 0.02f ||
            settledBehavior == WildlifeBehavior::Idle ||
            settledBehavior == WildlifeBehavior::Resting ||
            settledBehavior == WildlifeBehavior::Sleeping ||
            settledBehavior == WildlifeBehavior::FeedingOffspring) {
            a.speedMps = 0.0f;
            a.velocity = glm::vec2(0.0f);
        }
        if (p.canFly) {
            if (a.speedMps > 0.05f && a.altitudeMeters > 0.05f)
                a.locomotionPhase += dt * kMotionSecondsPerYear * 0.4f;
            if (a.altitudeMeters > 0.05f && a.speedMps < 0.05f)
                a.altitudeMeters = std::max(0.0f,
                    a.altitudeMeters - dt * p.flightAltitudeMeters * 2.0f);
        } else {
            a.altitudeMeters = 0.0f;
        }
        // Refresh environment after movement for needs/diagnostics.
        if (moved) {
            WildlifeEnvironmentSample movedEnv;
            if (sampleEnvironment(a.position.x, a.position.y, movedEnv))
                env = movedEnv;
        }

        // ── Aging, growth and developmental stage ────────────────────────
        a.ageYears += dt;
        const float juvenileMassFraction = 0.10f;
        const float maturityT = clamp01(a.ageYears /
            std::max(0.05f, p.maturityAgeYears));
        const float growthT = smoothstep(0.0f, 1.0f, maturityT);
        const float targetMass = p.bodyMassKg *
            (juvenileMassFraction + (1.0f - juvenileMassFraction) * growthT);
        if (targetMass > a.bodyMassKg)
            a.bodyMassKg += (targetMass - a.bodyMassKg) *
                clamp01(p.growthRate * dt * 2.0f + 0.08f);
        if (a.hunger > 0.80f) {
            const float minMass = std::max(0.02f,
                p.bodyMassKg * juvenileMassFraction * 0.6f);
            a.bodyMassKg = std::max(minMass,
                a.bodyMassKg * (1.0f - 0.015f * dtDays *
                                       clamp01(a.hunger - 0.7f)));
        }
        const float ageFrac = a.ageYears /
            std::max(0.1f, p.maxLifespanYears);
        a.developmentalStage = static_cast<std::uint8_t>(
            a.ageYears < p.maturityAgeYears * 0.55f
                ? WildlifeDevelopmentalStage::Juvenile
                : a.ageYears < p.maturityAgeYears
                      ? WildlifeDevelopmentalStage::Subadult
                      : a.ageYears < p.maxLifespanYears * 0.78f
                            ? WildlifeDevelopmentalStage::Adult
                            : WildlifeDevelopmentalStage::Senior);
        a.reproductiveMaturity = clamp01(smoothstep(
            p.maturityAgeYears * 0.55f, p.maturityAgeYears, a.ageYears) *
            a.health);

        // ── Needs ────────────────────────────────────────────────────────
        const bool movingFast =
            a.speedMps > std::max(0.1f, p.walkSpeedMps * 1.4f);
        const bool restingBehavior =
            behavior == WildlifeBehavior::Resting ||
            behavior == WildlifeBehavior::Sleeping ||
            behavior == WildlifeBehavior::FeedingOffspring;
        const float activityFactor = movingFast ? 1.7f
            : (a.speedMps > 0.05f ? 1.15f : 0.85f);
        const float juvenileFactor =
            a.developmentalStage == static_cast<std::uint8_t>(
                WildlifeDevelopmentalStage::Juvenile) ? 1.12f : 1.0f;
        const float massRatio = clamp01(a.bodyMassKg /
            std::max(0.05f, p.bodyMassKg));
        const float metabolicFactor = std::clamp(
            p.foodRequirementKgPerKgDay / 0.06f, 0.35f, 2.5f);
        a.hunger = clamp01(a.hunger + dtDays * 0.0032f * activityFactor *
                                      juvenileFactor * metabolicFactor *
                                      (0.75f + 0.25f * massRatio));
        const float tempExtra = env.temperatureC > 25.0f ? 1.35f : 1.0f;
        a.hydration = clamp01(a.hydration - dtDays * 0.0020f *
                                      activityFactor * tempExtra);
        const float energyCost = dtDays * metabolicFactor *
            (0.0010f + 0.0014f * activityFactor);
        a.energy = clamp01(a.energy - energyCost);
        if (restingBehavior)
            a.energy = std::min(p.maxEnergy,
                                a.energy + dtDays * 0.0025f);

        const float tempMin = p.preferredMinTemperatureC;
        const float tempMax = p.preferredMaxTemperatureC;
        const float tempStress = clamp01(
            (std::max(0.0f, tempMin - env.temperatureC) +
             std::max(0.0f, env.temperatureC - tempMax)) /
            std::max(2.0f, std::max(tempMax - tempMin, 4.0f)));
        const float floodStress = clamp01(
            env.floodSusceptibility * (1.0f - p.wetlandAffinity));
        const float weatherStress = clamp01(tempStress * 0.7f +
            env.snowCoverage * 0.35f + env.windExposure * 0.2f +
            floodStress * 0.5f) * config_.climateResponse;
        const float targetStress = clamp01(
            std::max(a.hunger, 1.0f - a.hydration) * 0.55f +
            weatherStress * 0.75f + a.fear * 0.65f +
            (behavior == WildlifeBehavior::Hunting ||
             behavior == WildlifeBehavior::Escaping ? 0.15f : 0.0f));
        a.stress += (targetStress - a.stress) * clamp01(dt * 6.0f);

        // Health, starvation, dehydration, injury and disease.
        float healthDelta = 0.0f;
        if (a.hunger > 0.78f || a.energy < 0.05f) {
            const float hungerSeverity = clamp01(
                (std::max(a.hunger, 1.0f - a.energy * 4.0f) - 0.74f) / 0.26f);
            healthDelta -= dtDays * 0.0040f * hungerSeverity;
        }
        if (a.hydration < 0.15f) {
            const float thirstSeverity = clamp01(
                (0.15f - a.hydration) / 0.15f);
            healthDelta -= dtDays * 0.0075f * thirstSeverity;
        }
        if (a.stress > 0.78f)
            healthDelta -= dtDays * 0.0025f * (a.stress - 0.78f) / 0.22f;
        if (healthDelta >= 0.0f && a.hunger < 0.45f &&
            a.hydration > 0.45f && a.energy > 0.35f &&
            a.stress < 0.55f) {
            healthDelta += dtDays * 0.0020f;
        }
        const float diseaseProb = 0.00035f * dtDays *
            (0.5f + a.stress) * (1.35f - a.health);
        bool diseased = false;
        if (hash01(hashAnimal(a, stepNumber, 55)) < diseaseProb) {
            healthDelta -= 0.12f;
            diseased = true;
        }
        a.health = clamp01(a.health + healthDelta);

        // Gestation and birth.
        if (a.pregnant) {
            a.gestationRemainingYears -= dt;
            if (a.gestationRemainingYears <= 0.0f) {
                a.pregnant = false;
                a.gestationRemainingYears = 0.0f;
                a.reproductionCooldownYears =
                    std::max(dt, p.reproductionCooldownYears);
                const std::uint64_t birthHash = hashAnimal(a, stepNumber, 71);
                const float birthRoll = hash01(birthHash);
                std::uint32_t offspringCount = static_cast<std::uint32_t>(
                    std::max(1.0f, std::floor(p.offspringPerBirth + birthRoll)));
                offspringCount = std::min(offspringCount, 12u);
                {
                    float speciesPopulation = 0.0f;
                    for (const WildlifeAnimal& other : state_.animals)
                        if (other.speciesIndex == a.speciesIndex)
                            speciesPopulation += 1.0f;
                    for (const WildlifeCohort& other : state_.cohorts)
                        if (other.speciesIndex == a.speciesIndex)
                            speciesPopulation +=
                                static_cast<float>(other.count);
                    for (const WildlifeAnimal& other : newborns)
                        if (other.speciesIndex == a.speciesIndex)
                            speciesPopulation += 1.0f;
                    const glm::vec3 bmn = bounds_.getMin();
                    const glm::vec3 bmx = bounds_.getMax();
                    const float worldAreaKm2 = std::max(1.0e-5f,
                        (bmx.x - bmn.x) * (bmx.z - bmn.z) / 1.0e6f);
                    const float carrying = std::max(2.0f,
                        p.baseDensityPerSquareKm * worldAreaKm2 *
                        config_.populationDensity *
                        config_.speciesPopulationScale[std::min<std::size_t>(
                            a.speciesIndex, 31u)] * 2.0f *
                        std::max(0.25f, env.habitatSuitability));
                    const float room = std::max(0.0f,
                        carrying * 1.15f - speciesPopulation);
                    offspringCount = std::min(offspringCount,
                        static_cast<std::uint32_t>(std::floor(room)));
                }
                for (std::uint32_t k = 0; k < offspringCount; ++k) {
                    const std::uint64_t hk = hashCombine(
                        birthHash, static_cast<std::uint64_t>(k + 1u));
                    WildlifeAnimal baby;
                    baby.id = state_.nextAnimalId++;
                    baby.speciesIndex = a.speciesIndex;
                    baby.regionIndex = static_cast<std::uint32_t>(
                        regionIndex(a.position.x, a.position.y));
                    const float ang = hash01(hk) * 2.0f * kPi;
                    const float offset = std::max(0.4f,
                        p.bodyLengthMeters * 0.7f) *
                        (0.4f + 0.6f * hash01(hashCombine(hk, 0x11u)));
                    const glm::vec3 mn = bounds_.getMin();
                    const glm::vec3 mx = bounds_.getMax();
                    baby.position = glm::vec2(
                        std::clamp(a.position.x + std::cos(ang) * offset,
                                   mn.x + 0.2f, mx.x - 0.2f),
                        std::clamp(a.position.y + std::sin(ang) * offset,
                                   mn.z + 0.2f, mx.z - 0.2f));
                    WildlifeEnvironmentSample babyEnv;
                    baby.elevationMeters =
                        sampleEnvironment(baby.position.x, baby.position.y,
                                          babyEnv)
                            ? babyEnv.elevationMeters : a.elevationMeters;
                    baby.groundNormal = babyEnv.valid ? babyEnv.normal
                                                      : a.groundNormal;
                    baby.ageYears = 0.0f;
                    baby.bodyMassKg = std::max(0.0005f,
                        p.bodyMassKg * 0.08f * (0.85f + 0.3f *
                                                hash01(hk)));
                    baby.developmentalStage = static_cast<std::uint8_t>(
                        WildlifeDevelopmentalStage::Juvenile);
                    baby.sex = static_cast<std::uint8_t>(
                        hash01(hashCombine(hk, 0x22u)) < 0.5f
                            ? WildlifeSex::Female : WildlifeSex::Male);
                    baby.health = 0.82f;
                    baby.energy = 0.72f;
                    baby.hydration = 0.82f;
                    baby.hunger = 0.28f;
                    baby.stress = 0.10f;
                    baby.motherId = a.id;
                    baby.groupId = a.groupId;
                    baby.homeCenter = a.homeCenter;
                    baby.homeRadiusMeters = p.homeRangeRadiusMeters;
                    baby.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::Idle);
                    baby.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Idle);
                    baby.heading = glm::vec2(std::cos(ang), std::sin(ang));
                    baby.perceptionTimer = p.perceptionIntervalYears *
                                           hash01(hashCombine(hk, 0x33u));
                    ++state_.births;
                    const std::size_t maxInd = static_cast<std::size_t>(
                        std::max(16, config_.maxIndividuals));
                    if (state_.animals.size() + newborns.size() < maxInd) {
                        newborns.push_back(baby);
                    } else {
                        // Preserve aggregate population when individual cap
                        // is reached by adding the newborn to its region
                        // cohort.
                        WildlifeCohort* target = nullptr;
                        for (WildlifeCohort& c : state_.cohorts) {
                            if (c.regionIndex == baby.regionIndex &&
                                c.speciesIndex == baby.speciesIndex) {
                                target = &c;
                                break;
                            }
                        }
                        if (!target &&
                            state_.cohorts.size() <
                                static_cast<std::size_t>(
                                    std::max(16, config_.maxCohorts))) {
                            WildlifeCohort c;
                            c.id = state_.nextCohortId++;
                            c.speciesIndex = baby.speciesIndex;
                            c.regionIndex = baby.regionIndex;
                            c.representation = static_cast<std::uint8_t>(
                                state_.regionRepresentation[
                                    std::min<std::size_t>(
                                        baby.regionIndex,
                                        state_.regionRepresentation.size() - 1)]);
                            c.center = baby.position;
                            c.elevationMeters = baby.elevationMeters;
                            state_.cohorts.push_back(c);
                            target = &state_.cohorts.back();
                        }
                        if (target) {
                            const float oldCount =
                                static_cast<float>(target->count);
                            const float newCount = oldCount + 1.0f;
                            target->ageDistribution[0] += 1.0f;
                            target->meanHealth = (target->meanHealth *
                                oldCount + baby.health) / newCount;
                            target->meanEnergy = (target->meanEnergy *
                                oldCount + baby.energy) / newCount;
                            target->meanHydration =
                                (target->meanHydration * oldCount +
                                 baby.hydration) / newCount;
                            target->meanHunger =
                                (target->meanHunger * oldCount +
                                 baby.hunger) / newCount;
                            target->meanStress =
                                (target->meanStress * oldCount +
                                 baby.stress) / newCount;
                            target->meanAgeYears =
                                (target->meanAgeYears * oldCount) / newCount;
                            target->totalBiomassKg += baby.bodyMassKg;
                            target->count += 1u;
                        }
                    }
                }
                if (a.behavior == static_cast<std::uint8_t>(
                        WildlifeBehavior::FeedingOffspring) ||
                    behavior == WildlifeBehavior::Mating) {
                    a.behavior = static_cast<std::uint8_t>(
                        WildlifeBehavior::FeedingOffspring);
                    a.activity = static_cast<std::uint8_t>(
                        WildlifeActivity::Reproduction);
                    a.behaviorTimeYears = 0.0f;
                }
            }
        }

        // ── Seed dispersal, pollination and nutrient deposition ──────────
        if (a.gutSeedAmount > 0.04f) {
            const float deposit = std::min(a.gutSeedAmount, 0.35f) *
                clamp01(dtDays / 15.0f + 0.25f);
            if (deposit > 0.01f) {
                EcologicalAnimalImpact impact;
                impact.seedDepositAmount = deposit;
                impact.seedSpeciesIndex = a.gutSeedSpecies;
                queueImpact(a.position, impact);
                a.gutSeedAmount = std::max(0.0f, a.gutSeedAmount - deposit);
            }
        }
        if (a.wasteAccumulator > 0.05f) {
            EcologicalAnimalImpact impact;
            impact.nutrientDepositKg = a.wasteAccumulator * 0.08f;
            queueImpact(a.position, impact);
            a.wasteAccumulator = 0.0f;
        }
        if (a.pollinationTimer > 0.15f && p.pollinationFactor > 0.0f) {
            EcologicalAnimalImpact impact;
            impact.pollinationBoost = p.pollinationFactor * 0.05f;
            queueImpact(a.position, impact);
            a.pollinationTimer = 0.0f;
        }

        // ── Mortality ────────────────────────────────────────────────────
        if (a.health <= 0.001f) {
            const char* cause = "starvation";
            if (a.hydration < 0.25f) cause = "dehydration";
            else if (diseased) cause = "disease";
            else if (a.hunger < 0.55f) cause = "disease";
            killAnimal(i, cause);
            continue;
        }
        if (ageFrac > 0.85f) {
            const float ageMortality = dt * (ageFrac - 0.85f) * 4.0f;
            if (hash01(hashAnimal(a, stepNumber, 66)) < ageMortality ||
                a.ageYears > p.maxLifespanYears * 1.18f) {
                killAnimal(i, "age");
                continue;
            }
        }
    }

    // Commit newborns and remove dead individuals.
    {
        const std::size_t maxInd = static_cast<std::size_t>(
            std::max(16, config_.maxIndividuals));
        for (const WildlifeAnimal& baby : newborns) {
            if (state_.animals.size() >= maxInd) break;
            state_.animals.push_back(baby);
        }
        std::vector<WildlifeAnimal> alive;
        alive.reserve(state_.animals.size());
        for (std::size_t i = 0; i < state_.animals.size(); ++i) {
            // deadMask covers pre-step animals; newborns appended above are
            // alive by construction and must not be read out of bounds.
            if (i >= deadMask.size() || !deadMask[i])
                alive.push_back(state_.animals[i]);
        }
        state_.animals.swap(alive);
    }
    for (WildlifeCarcass& c : newCarcasses)
        state_.carcasses.push_back(c);

    // Refresh social groups after movement/births/deaths using local
    // neighborhood queries only.
    {
        std::vector<glm::vec2> currentPositions;
        currentPositions.reserve(state_.animals.size());
        for (const WildlifeAnimal& a : state_.animals)
            currentPositions.push_back(a.position);
        spatialGrid_.build(currentPositions, bounds_,
                           std::max(32.0f, std::min(128.0f,
                                                    regionSize_ * 0.25f)));
        deadMask.assign(state_.animals.size(), 0u);
        updateGroups(dt);
    }

    // ── Aggregate cohort dynamics for non-detailed regions ───────────────
    {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float areaKm2 = regionArea() / 1.0e6f;
        std::vector<WildlifeCohort> keptCohorts;
        keptCohorts.reserve(state_.cohorts.size());
        for (WildlifeCohort& c : state_.cohorts) {
            if (c.speciesIndex >= profiles_.size() ||
                !speciesEnabled(c.speciesIndex) || c.count == 0u)
                continue;
            const WildlifeSpeciesProfile& p = profiles_[c.speciesIndex];
            WildlifeEnvironmentSample env;
            if (!sampleEnvironment(c.center.x, c.center.y, env)) {
                keptCohorts.push_back(c);
                continue;
            }
            const float suitability = habitatSuitability(p, env);
            const float food = foodAvailability(p, env);
            const float foodNeed = std::max(1.0f,
                p.foodRequirementKgPerKgDay * p.bodyMassKg * 30.0f);
            const float foodScore = clamp01(food / foodNeed);
            const float waterScore = env.waterAvailability;
            const float carrying = std::max(1.0f,
                p.baseDensityPerSquareKm * areaKm2 *
                config_.populationDensity *
                config_.speciesPopulationScale[
                    std::min<std::size_t>(c.speciesIndex, 31u)] *
                std::max(0.15f, suitability) * 2.4f);

            // Age distribution shifts slowly across the four age bins.
            const float binShift = clamp01(dt / std::max(0.2f,
                p.maxLifespanYears * 0.25f));
            if (binShift > 0.0f) {
                float carryAge = 0.0f;
                for (int b = 0; b < 3; ++b) {
                    const float movedOut =
                        c.ageDistribution[static_cast<std::size_t>(b)] *
                        binShift;
                    c.ageDistribution[static_cast<std::size_t>(b)] -= movedOut;
                    c.ageDistribution[static_cast<std::size_t>(b + 1)] +=
                        movedOut + carryAge;
                    carryAge = 0.0f;
                }
            }
            c.meanAgeYears += dt;

            const float tempMin = p.preferredMinTemperatureC;
            const float tempMax = p.preferredMaxTemperatureC;
            const float tempStress = clamp01(
                (std::max(0.0f, tempMin - env.temperatureC) +
                 std::max(0.0f, env.temperatureC - tempMax)) /
                std::max(2.0f, std::max(tempMax - tempMin, 4.0f)));
            const float weatherStress = clamp01(tempStress * 0.7f +
                env.snowCoverage * 0.35f + env.windExposure * 0.2f) *
                config_.climateResponse;

            c.meanHunger = clamp01(c.meanHunger +
                dtDays * 0.010f * (1.0f - 0.65f * foodScore));
            c.meanHydration = clamp01(c.meanHydration -
                dtDays * 0.009f * (1.0f - 0.70f * waterScore));
            c.meanEnergy = clamp01(c.meanEnergy -
                dtDays * 0.0028f + 0.35f * foodScore * dtDays * 0.006f);
            c.meanStress = clamp01(c.meanStress * 0.7f +
                (std::max(c.meanHunger, 1.0f - c.meanHydration) * 0.5f +
                 weatherStress * 0.7f) * 0.3f);
            float healthDelta = 0.0f;
            if (c.meanHunger > 0.65f || c.meanEnergy < 0.12f)
                healthDelta -= dtDays * 0.015f *
                    clamp01((c.meanHunger - 0.6f) / 0.4f);
            if (c.meanHydration < 0.22f)
                healthDelta -= dtDays * 0.025f *
                    clamp01((0.22f - c.meanHydration) / 0.22f);
            if (healthDelta >= 0.0f && c.meanHunger < 0.5f &&
                c.meanHydration > 0.45f && c.meanStress < 0.55f)
                healthDelta += dtDays * 0.0022f;
            c.meanHealth = clamp01(c.meanHealth + healthDelta);

            const float perBiomass = c.totalBiomassKg /
                std::max(1.0f, static_cast<float>(c.count));
            const float carryingPressure = static_cast<float>(c.count) /
                std::max(1.0f, carrying);
            std::uint32_t deaths = 0u;
            const char* deathCause = "starvation";
            const float baselineMortality = 0.0025f * dt;
            const float ageMortality = clamp01(
                (c.meanAgeYears / std::max(1.0f, p.maxLifespanYears) - 0.72f) *
                0.4f) * dt;
            const float starvationMortality =
                (c.meanHunger > 0.72f || c.meanHealth < 0.30f)
                    ? (0.05f + 0.30f * clamp01(c.meanHunger - 0.6f)) * dt
                    : 0.0f;
            const float dehydrationMortality = c.meanHydration < 0.18f
                ? (0.06f + 0.45f * clamp01((0.18f - c.meanHydration) /
                                           0.18f)) * dt : 0.0f;
            const float densityMortality = carryingPressure > 1.15f
                ? 0.06f * dt * clamp01(carryingPressure - 1.0f) : 0.0f;
            const float diseaseMortality = 0.0012f * dtDays * 0.03f *
                (0.5f + c.meanStress);
            float totalMortality = baselineMortality + ageMortality +
                starvationMortality + dehydrationMortality +
                densityMortality + diseaseMortality;
            if (starvationMortality > 0.0f &&
                starvationMortality >= dehydrationMortality &&
                starvationMortality >= ageMortality)
                deathCause = "starvation";
            else if (dehydrationMortality > 0.0f &&
                     dehydrationMortality >= ageMortality)
                deathCause = "dehydration";
            else if (ageMortality > 0.0f && ageMortality >=
                     starvationMortality + dehydrationMortality)
                deathCause = "age";
            else if (diseaseMortality > 0.0f)
                deathCause = "disease";

            // Predation pressure from predator biomass in this region.
            float predatorBiomass = 0.0f;
            const std::size_t regions = regionCount();
            const std::size_t sCount = speciesCount();
            if (c.regionIndex < regions &&
                regionSpeciesBiomass_.size() >= regions * sCount) {
                for (std::size_t ps = 0; ps < sCount; ++ps) {
                    if (ps == c.speciesIndex) continue;
                    if (std::find(preyIndices_[ps].begin(),
                                  preyIndices_[ps].end(),
                                  c.speciesIndex) == preyIndices_[ps].end())
                        continue;
                    predatorBiomass += regionSpeciesBiomass_[
                        static_cast<std::size_t>(c.regionIndex) * sCount + ps];
                }
            }
            const float predationMortality =
                config_.predatorPreyEnabled && predatorBiomass > 0.0f
                    ? clamp01(predatorBiomass /
                              std::max(50.0f, c.totalBiomassKg)) *
                      0.10f * dt * 12.0f : 0.0f;
            totalMortality += predationMortality;
            totalMortality = clamp01(totalMortality);
            if (totalMortality > 0.0f) {
                deaths = static_cast<std::uint32_t>(
                    std::floor(static_cast<float>(c.count) * totalMortality));
                const float frac = static_cast<float>(c.count) *
                    totalMortality - static_cast<float>(deaths);
                if (hash01(hashCohort(c, stepNumber, 41)) < frac) ++deaths;
                deaths = std::min(deaths, c.count);
            }
            if (predationMortality > 0.0f && deaths > 0u &&
                predationMortality > 0.35f * totalMortality) {
                state_.predationDeaths += deaths;
                state_.deaths += deaths;
            } else {
                state_.deaths += deaths;
                if (std::strcmp(deathCause, "starvation") == 0)
                    state_.starvationDeaths += deaths;
                else if (std::strcmp(deathCause, "dehydration") == 0)
                    state_.dehydrationDeaths += deaths;
                else if (std::strcmp(deathCause, "age") == 0)
                    state_.ageDeaths += deaths;
                else
                    state_.diseaseDeaths += deaths;
            }
            if (deaths > 0u) {
                const float lostBiomass = perBiomass *
                    static_cast<float>(deaths);
                c.totalBiomassKg = std::max(0.0f,
                                            c.totalBiomassKg - lostBiomass);
                c.count -= deaths;
                c.deadCount += deaths;
                if (state_.carcasses.size() <
                    static_cast<std::size_t>(std::max(64,
                        config_.maxIndividuals))) {
                    WildlifeCarcass carcass;
                    carcass.id = state_.nextCarcassId++;
                    carcass.speciesIndex = c.speciesIndex;
                    carcass.regionIndex = c.regionIndex;
                    carcass.position = c.center;
                    carcass.elevationMeters = c.elevationMeters;
                    carcass.initialMassKg = std::max(0.1f, lostBiomass);
                    carcass.remainingMassKg = carcass.initialMassKg;
                    carcass.consumed = false;
                    state_.carcasses.push_back(carcass);
                }
            }
            if (c.count == 0u) continue;

            // Reproduction with carrying-capacity regulation and recovery.
            if (config_.reproductionEnabled && c.count <
                    static_cast<std::uint32_t>(std::max(1.0f, carrying * 1.05f)) &&
                c.meanHealth > 0.48f && c.meanEnergy > 0.38f &&
                c.meanHydration > 0.35f && c.meanHunger < 0.68f &&
                c.meanAgeYears > p.maturityAgeYears * 0.35f) {
                const float cycle = std::max(0.35f,
                    p.reproductionCooldownYears + p.gestationYears);
                float birthFraction = clamp01(
                    (p.offspringPerBirth / cycle) * dt *
                    (0.55f + 0.45f * (1.0f - carryingPressure)) *
                    (0.6f + 0.4f * c.meanHealth));
                if (carryingPressure < 0.55f) birthFraction *= 1.6f;
                if (carryingPressure > 1.0f) birthFraction *= 0.25f;
                const float expectedBirths =
                    static_cast<float>(c.count) * birthFraction;
                std::uint32_t births = static_cast<std::uint32_t>(
                    std::floor(expectedBirths));
                const float frac = expectedBirths -
                    static_cast<float>(births);
                if (hash01(hashCohort(c, stepNumber, 42)) < frac) ++births;
                if (births > 0u) {
                    const std::uint32_t capRoom = static_cast<std::uint32_t>(
                        std::max(0.0f, carrying * 1.15f -
                                       static_cast<float>(c.count)));
                    births = std::min(births, std::max(1u, capRoom));
                    births = std::min(births, 64u);
                    c.count += births;
                    c.totalBiomassKg += births * p.bodyMassKg * 0.08f;
                    c.ageDistribution[0] += static_cast<float>(births);
                    c.meanAgeYears = (c.meanAgeYears *
                        static_cast<float>(c.count - births) +
                        0.0f) / static_cast<float>(c.count);
                    state_.births += births;
                }
            }

            // Seasonal/resource migration drift for aggregated populations.
            if (config_.migrationEnabled && p.migratory &&
                (c.meanStress > p.migrationStressThreshold ||
                 suitability < 0.38f || foodScore < 0.25f)) {
                glm::vec2 bestDir(1.0f, 0.0f);
                float bestScore = suitability + foodScore * 0.5f +
                                  waterScore * 0.4f;
                const float dist = std::max(30.0f,
                    p.migrationDistanceMeters * dt * 0.8f);
                for (int k = 0; k < 8; ++k) {
                    const float ang = static_cast<float>(k) / 8.0f *
                                      2.0f * kPi;
                    const glm::vec2 dir(std::cos(ang), std::sin(ang));
                    glm::vec2 probe = c.center + dir * dist * 2.0f;
                    probe.x = std::clamp(probe.x, mn.x + 2.0f, mx.x - 2.0f);
                    probe.y = std::clamp(probe.y, mn.z + 2.0f, mx.z - 2.0f);
                    WildlifeEnvironmentSample pe;
                    if (!sampleEnvironment(probe.x, probe.y, pe)) continue;
                    const float score = habitatSuitability(p, pe) * 1.2f +
                        clamp01(foodAvailability(p, pe) / foodNeed) * 0.7f +
                        pe.waterAvailability * 0.4f;
                    if (score > bestScore) {
                        bestScore = score;
                        bestDir = dir;
                    }
                }
                c.center += bestDir * dist;
                c.center.x = std::clamp(c.center.x, mn.x + 1.0f, mx.x - 1.0f);
                c.center.y = std::clamp(c.center.y, mn.z + 1.0f, mx.z - 1.0f);
                c.migrationProgress += dt;
                WildlifeEnvironmentSample movedEnv;
                if (sampleEnvironment(c.center.x, c.center.y, movedEnv))
                    c.elevationMeters = movedEnv.elevationMeters;
                c.regionIndex = static_cast<std::uint32_t>(
                    regionIndex(c.center.x, c.center.y));
                ++state_.migrationsStarted;
            }
            keptCohorts.push_back(c);
        }
        state_.cohorts.swap(keptCohorts);
    }

    // Apply bounded aggregated ecological impacts once per cell.
    flushImpacts();

    // Convert any detailed individuals that wandered into non-detailed
    // regions to aggregate cohorts preserving count/biomass/age structure.
    if (config_.hierarchicalSimulation) {
        const std::size_t regions = regionCount();
        std::vector<std::uint8_t> needsMerge(regions, 0u);
        for (const WildlifeAnimal& a : state_.animals) {
            const int r = regionIndex(a.position.x, a.position.y);
            if (r >= 0 && static_cast<std::size_t>(r) < regions &&
                state_.regionRepresentation[static_cast<std::size_t>(r)] !=
                    static_cast<std::uint8_t>(
                        WildlifeRepresentation::Detailed)) {
                needsMerge[static_cast<std::size_t>(r)] = 1u;
            }
        }
        for (std::size_t r = 0; r < regions; ++r) {
            if (!needsMerge[r]) continue;
            convertRegion(static_cast<int>(r),
                static_cast<WildlifeRepresentation>(
                    state_.regionRepresentation[r]));
        }
    }

    // Cross-animal transitions (e.g. a mating partner set to Idle) can leave
    // a stationary behavior with residual velocity; normalize before publish.
    for (WildlifeAnimal& a : state_.animals) {
        const auto b = static_cast<WildlifeBehavior>(a.behavior);
        if (b == WildlifeBehavior::Idle || b == WildlifeBehavior::Resting ||
            b == WildlifeBehavior::Sleeping ||
            b == WildlifeBehavior::FeedingOffspring) {
            a.speedMps = 0.0f;
            a.velocity = glm::vec2(0.0f);
        }
    }
    state_.stepsCompleted = stepNumber;
    state_.revision++;
    rebuildDerived();
    return true;
}

// ── Serialization ─────────────────────────────────────────────────────────
bool WildlifeWorld::Impl::writeJson(std::string& out) const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setNumber(root, "version", 1.0);
    setString(root, "worldId", worldId_);
    documentJsonSetMember(root, "config", config_.toJson());
    setNumber(root, "timeYears", state_.timeYears);
    setNumber(root, "stepsCompleted", state_.stepsCompleted);
    setNumber(root, "nextAnimalId", state_.nextAnimalId);
    setNumber(root, "nextCohortId", state_.nextCohortId);
    setNumber(root, "nextGroupId", state_.nextGroupId);
    setNumber(root, "nextCarcassId", state_.nextCarcassId);
    setNumber(root, "nextRouteId", state_.nextRouteId);
    setNumber(root, "nextDisturbanceId", state_.nextDisturbanceId);
    setNumber(root, "revision", static_cast<double>(state_.revision));
    setNumber(root, "climateTemperatureOffsetC",
              state_.climateTemperatureOffsetC);
    setNumber(root, "climatePrecipitationScale",
              state_.climatePrecipitationScale);
    setNumber(root, "climateMoistureScale", state_.climateMoistureScale);
    setNumber(root, "climateDroughtStress", state_.climateDroughtStress);
    setNumber(root, "births", static_cast<double>(state_.births));
    setNumber(root, "deaths", static_cast<double>(state_.deaths));
    setNumber(root, "predationDeaths",
              static_cast<double>(state_.predationDeaths));
    setNumber(root, "starvationDeaths",
              static_cast<double>(state_.starvationDeaths));
    setNumber(root, "dehydrationDeaths",
              static_cast<double>(state_.dehydrationDeaths));
    setNumber(root, "diseaseDeaths",
              static_cast<double>(state_.diseaseDeaths));
    setNumber(root, "ageDeaths", static_cast<double>(state_.ageDeaths));
    setNumber(root, "migrationsStarted",
              static_cast<double>(state_.migrationsStarted));
    setNumber(root, "matings", static_cast<double>(state_.matings));

    geojson::Value repArr;
    repArr.type = geojson::Value::Type::Array;
    for (std::uint8_t v : state_.regionRepresentation) {
        geojson::Value n;
        n.type = geojson::Value::Type::Number;
        n.number = static_cast<double>(v);
        repArr.array.push_back(std::move(n));
    }
    documentJsonSetMember(root, "regionRepresentation", std::move(repArr));
    geojson::Value loadedArr;
    loadedArr.type = geojson::Value::Type::Array;
    for (std::uint8_t v : state_.regionLoaded) {
        geojson::Value n;
        n.type = geojson::Value::Type::Number;
        n.number = static_cast<double>(v);
        loadedArr.array.push_back(std::move(n));
    }
    documentJsonSetMember(root, "regionLoaded", std::move(loadedArr));

    geojson::Value animals;
    animals.type = geojson::Value::Type::Array;
    for (const WildlifeAnimal& a : state_.animals) {
        geojson::Value o;
        o.type = geojson::Value::Type::Object;
        setNumber(o, "id", static_cast<double>(a.id));
        setNumber(o, "speciesIndex", a.speciesIndex);
        setNumber(o, "regionIndex", a.regionIndex);
        setNumber(o, "x", a.position.x);
        setNumber(o, "z", a.position.y);
        setNumber(o, "elevationMeters", a.elevationMeters);
        setNumberArray(o, "groundNormal",
            {a.groundNormal.x, a.groundNormal.y, a.groundNormal.z});
        setNumberArray(o, "heading", {a.heading.x, a.heading.y});
        setNumberArray(o, "velocity", {a.velocity.x, a.velocity.y});
        setNumber(o, "speedMps", a.speedMps);
        setNumber(o, "altitudeMeters", a.altitudeMeters);
        setNumber(o, "locomotionPhase", a.locomotionPhase);
        setNumber(o, "ageYears", a.ageYears);
        setNumber(o, "bodyMassKg", a.bodyMassKg);
        setNumber(o, "developmentalStage", a.developmentalStage);
        setNumber(o, "sex", a.sex);
        setNumber(o, "health", a.health);
        setNumber(o, "energy", a.energy);
        setNumber(o, "hydration", a.hydration);
        setNumber(o, "hunger", a.hunger);
        setNumber(o, "stress", a.stress);
        setNumber(o, "fear", a.fear);
        setNumber(o, "reproductiveMaturity", a.reproductiveMaturity);
        setNumber(o, "reproductionCooldownYears",
                  a.reproductionCooldownYears);
        setNumber(o, "gestationRemainingYears",
                  a.gestationRemainingYears);
        setBool(o, "pregnant", a.pregnant);
        setNumber(o, "motherId", static_cast<double>(a.motherId));
        setNumber(o, "groupId", static_cast<double>(a.groupId));
        setNumber(o, "routeId", static_cast<double>(a.routeId));
        setNumber(o, "routeWaypoint", a.routeWaypoint);
        setNumberArray(o, "homeCenter",
            {a.homeCenter.x, a.homeCenter.y});
        setNumber(o, "homeRadiusMeters", a.homeRadiusMeters);
        setNumber(o, "behavior", a.behavior);
        setNumber(o, "activity", a.activity);
        setNumber(o, "behaviorTimeYears", a.behaviorTimeYears);
        setNumber(o, "perceptionTimer", a.perceptionTimer);
        setNumberArray(o, "targetPosition",
            {a.targetPosition.x, a.targetPosition.y});
        setNumber(o, "targetAnimalId", static_cast<double>(a.targetAnimalId));
        setNumber(o, "targetCarcassId",
                  static_cast<double>(a.targetCarcassId));
        setNumber(o, "huntTimer", a.huntTimer);
        setNumber(o, "gutSeedAmount", a.gutSeedAmount);
        setNumber(o, "gutSeedSpecies", a.gutSeedSpecies);
        setNumber(o, "wasteAccumulator", a.wasteAccumulator);
        setNumber(o, "pollinationTimer", a.pollinationTimer);
        setNumber(o, "offspringFathered", a.offspringFathered);
        setNumber(o, "kills", a.kills);
        animals.array.push_back(std::move(o));
    }
    documentJsonSetMember(root, "animals", std::move(animals));

    geojson::Value cohorts;
    cohorts.type = geojson::Value::Type::Array;
    for (const WildlifeCohort& c : state_.cohorts) {
        geojson::Value o;
        o.type = geojson::Value::Type::Object;
        setNumber(o, "id", static_cast<double>(c.id));
        setNumber(o, "speciesIndex", c.speciesIndex);
        setNumber(o, "regionIndex", c.regionIndex);
        setNumberArray(o, "center", {c.center.x, c.center.y});
        setNumber(o, "elevationMeters", c.elevationMeters);
        setNumber(o, "count", c.count);
        setNumber(o, "deadCount", c.deadCount);
        setNumber(o, "totalBiomassKg", c.totalBiomassKg);
        setNumberArray(o, "ageDistribution",
            {c.ageDistribution[0], c.ageDistribution[1],
             c.ageDistribution[2], c.ageDistribution[3]});
        setNumber(o, "meanAgeYears", c.meanAgeYears);
        setNumber(o, "meanHealth", c.meanHealth);
        setNumber(o, "meanEnergy", c.meanEnergy);
        setNumber(o, "meanHydration", c.meanHydration);
        setNumber(o, "meanHunger", c.meanHunger);
        setNumber(o, "meanStress", c.meanStress);
        setNumber(o, "reproductionCooldownYears",
                  c.reproductionCooldownYears);
        setNumber(o, "reproductionReadiness", c.reproductionReadiness);
        setNumber(o, "migrationProgress", c.migrationProgress);
        setNumber(o, "representation", c.representation);
        cohorts.array.push_back(std::move(o));
    }
    documentJsonSetMember(root, "cohorts", std::move(cohorts));

    geojson::Value groups;
    groups.type = geojson::Value::Type::Array;
    for (const WildlifeGroup& g : state_.groups) {
        geojson::Value o;
        o.type = geojson::Value::Type::Object;
        setNumber(o, "id", static_cast<double>(g.id));
        setNumber(o, "speciesIndex", g.speciesIndex);
        setNumber(o, "regionIndex", g.regionIndex);
        setNumberArray(o, "center", {g.center.x, g.center.y});
        setNumberArray(o, "velocity", {g.velocity.x, g.velocity.y});
        setNumberArray(o, "homeCenter", {g.homeCenter.x, g.homeCenter.y});
        setNumber(o, "homeRadiusMeters", g.homeRadiusMeters);
        setNumber(o, "leaderId", static_cast<double>(g.leaderId));
        setNumber(o, "memberCount", g.memberCount);
        setNumber(o, "alarmLevel", g.alarmLevel);
        setNumber(o, "cohesion", g.cohesion);
        setNumber(o, "activity", g.activity);
        setBool(o, "active", g.active);
        groups.array.push_back(std::move(o));
    }
    documentJsonSetMember(root, "groups", std::move(groups));

    geojson::Value carcasses;
    carcasses.type = geojson::Value::Type::Array;
    for (const WildlifeCarcass& c : state_.carcasses) {
        geojson::Value o;
        o.type = geojson::Value::Type::Object;
        setNumber(o, "id", static_cast<double>(c.id));
        setNumber(o, "speciesIndex", c.speciesIndex);
        setNumber(o, "regionIndex", c.regionIndex);
        setNumberArray(o, "position", {c.position.x, c.position.y});
        setNumber(o, "elevationMeters", c.elevationMeters);
        setNumber(o, "initialMassKg", c.initialMassKg);
        setNumber(o, "remainingMassKg", c.remainingMassKg);
        setNumber(o, "ageYears", c.ageYears);
        setNumber(o, "healthAtDeath", c.healthAtDeath);
        setBool(o, "consumed", c.consumed);
        carcasses.array.push_back(std::move(o));
    }
    documentJsonSetMember(root, "carcasses", std::move(carcasses));

    geojson::Value routes;
    routes.type = geojson::Value::Type::Array;
    for (const WildlifeMigrationRoute& r : state_.routes) {
        geojson::Value o;
        o.type = geojson::Value::Type::Object;
        setNumber(o, "id", static_cast<double>(r.id));
        setNumber(o, "speciesIndex", r.speciesIndex);
        setNumber(o, "createdStep", r.createdStep);
        setNumber(o, "reasonStress", r.reasonStress);
        setBool(o, "seasonal", r.seasonal);
        geojson::Value wp;
        wp.type = geojson::Value::Type::Array;
        for (const glm::vec2& p : r.waypoints) {
            geojson::Value pair;
            pair.type = geojson::Value::Type::Array;
            geojson::Value x;
            x.type = geojson::Value::Type::Number;
            x.number = p.x;
            geojson::Value z;
            z.type = geojson::Value::Type::Number;
            z.number = p.y;
            pair.array.push_back(std::move(x));
            pair.array.push_back(std::move(z));
            wp.array.push_back(std::move(pair));
        }
        documentJsonSetMember(o, "waypoints", std::move(wp));
        routes.array.push_back(std::move(o));
    }
    documentJsonSetMember(root, "routes", std::move(routes));

    geojson::Value disturbances;
    disturbances.type = geojson::Value::Type::Array;
    for (const WildlifeDisturbanceRecord& d : state_.disturbanceRecords) {
        geojson::Value o;
        o.type = geojson::Value::Type::Object;
        setNumber(o, "id", d.id);
        setNumber(o, "type", d.type);
        setNumber(o, "timeYears", d.timeYears);
        setNumberArray(o, "center", {d.center.x, d.center.y});
        setNumber(o, "radiusMeters", d.radiusMeters);
        setNumber(o, "intensity", d.intensity);
        setNumber(o, "affected", static_cast<double>(d.affected));
        setNumber(o, "killedBiomassKg", d.killedBiomassKg);
        disturbances.array.push_back(std::move(o));
    }
    documentJsonSetMember(root, "disturbances", std::move(disturbances));

    out = documentJsonString(root);
    return !out.empty();
}

bool WildlifeWorld::Impl::readJson(
    const std::string& json,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation, EcologicalWorld* ecology,
    bool keepCheckpoints) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError) || !root.isObject()) {
        lastError_ = "invalid wildlife JSON: " + parseError;
        return false;
    }
    const geojson::Value* versionNode = documentJsonMember(root, "version");
    if (!versionNode || versionNode->type != geojson::Value::Type::Number ||
        static_cast<int>(std::llround(versionNode->number)) != 1) {
        lastError_ = "unsupported wildlife serialization version";
        return false;
    }
    if (!environment || !environment->valid()) {
        lastError_ = "wildlife deserialization requires a valid environment";
        return false;
    }
    WildlifeConfig cfg;
    const geojson::Value* configNode = documentJsonMember(root, "config");
    if (configNode) cfg.fromJson(*configNode);
    cfg.sanitize();

    environment_ = std::move(environment);
    surfaceFormation_ = surfaceFormation;
    ecology_ = ecology;
    config_ = cfg;
    bounds_ = environment_->bounds();
    waterLevel_ = environment_->waterLevelMeters();
    step_ = std::max(8.0f, config_.resolutionMeters);
    regionSize_ = std::max(64.0f, config_.regionSizeMeters);
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    cols_ = std::max(2, static_cast<int>(std::ceil(
        std::max(1.0f, mx.x - mn.x) / step_)) + 1);
    rows_ = std::max(2, static_cast<int>(std::ceil(
        std::max(1.0f, mx.z - mn.z) / step_)) + 1);
    regionCols_ = std::max(1, static_cast<int>(std::ceil(
        std::max(1.0f, mx.x - mn.x) / regionSize_)));
    regionRows_ = std::max(1, static_cast<int>(std::ceil(
        std::max(1.0f, mx.z - mn.z) / regionSize_)));
    worldId_ = makeWildlifeWorldId(config_.seed, bounds_, regionSize_, step_);
    const std::string storedWorldId = readString(root, "worldId", "");
    if (!storedWorldId.empty() && storedWorldId != worldId_) {
        lastError_ = "wildlife worldId mismatch";
        valid_ = false;
        initialized_ = false;
        return false;
    }
    if (profiles_.empty()) profiles_ = defaultWildlifeSpeciesProfiles();
    for (WildlifeSpeciesProfile& p : profiles_) p.sanitize();
    resolveRelationships();

    StateData s;
    s.timeYears = readNumber(root, "timeYears", 0.0);
    s.stepsCompleted = static_cast<int>(readNumber(root, "stepsCompleted", 0.0));
    s.nextAnimalId = static_cast<std::uint32_t>(
        readNumber(root, "nextAnimalId", 1.0));
    s.nextCohortId = static_cast<std::uint32_t>(
        readNumber(root, "nextCohortId", 1.0));
    s.nextGroupId = static_cast<std::uint32_t>(
        readNumber(root, "nextGroupId", 1.0));
    s.nextCarcassId = static_cast<std::uint32_t>(
        readNumber(root, "nextCarcassId", 1.0));
    s.nextRouteId = static_cast<std::uint32_t>(
        readNumber(root, "nextRouteId", 1.0));
    s.nextDisturbanceId = static_cast<std::uint32_t>(
        readNumber(root, "nextDisturbanceId", 1.0));
    s.revision = static_cast<std::uint64_t>(
        readNumber(root, "revision", 0.0));
    s.climateTemperatureOffsetC = readFloat(root, "climateTemperatureOffsetC", 0.0f);
    s.climatePrecipitationScale = readFloat(root, "climatePrecipitationScale", 1.0f);
    s.climateMoistureScale = readFloat(root, "climateMoistureScale", 1.0f);
    s.climateDroughtStress = readFloat(root, "climateDroughtStress", 0.0f);
    s.births = static_cast<std::uint64_t>(readNumber(root, "births", 0.0));
    s.deaths = static_cast<std::uint64_t>(readNumber(root, "deaths", 0.0));
    s.predationDeaths = static_cast<std::uint64_t>(
        readNumber(root, "predationDeaths", 0.0));
    s.starvationDeaths = static_cast<std::uint64_t>(
        readNumber(root, "starvationDeaths", 0.0));
    s.dehydrationDeaths = static_cast<std::uint64_t>(
        readNumber(root, "dehydrationDeaths", 0.0));
    s.diseaseDeaths = static_cast<std::uint64_t>(
        readNumber(root, "diseaseDeaths", 0.0));
    s.ageDeaths = static_cast<std::uint64_t>(
        readNumber(root, "ageDeaths", 0.0));
    s.migrationsStarted = static_cast<std::uint64_t>(
        readNumber(root, "migrationsStarted", 0.0));
    s.matings = static_cast<std::uint64_t>(
        readNumber(root, "matings", 0.0));

    const std::size_t regions = regionCount();
    s.regionRepresentation.assign(regions, static_cast<std::uint8_t>(
        WildlifeRepresentation::Detailed));
    s.regionLoaded.assign(regions, 1u);
    auto readByteArray = [&](const char* key, std::vector<std::uint8_t>& dst) {
        const geojson::Value* node = documentJsonMember(root, key);
        if (!node || !node->isArray()) return;
        for (std::size_t i = 0; i < node->array.size() && i < dst.size(); ++i)
            if (node->array[i].type == geojson::Value::Type::Number)
                dst[i] = static_cast<std::uint8_t>(std::clamp(
                    node->array[i].number, 0.0, 255.0));
    };
    readByteArray("regionRepresentation", s.regionRepresentation);
    readByteArray("regionLoaded", s.regionLoaded);

    auto readVec2 = [&](const geojson::Value& obj, const char* key,
                        glm::vec2& out, glm::vec2 def) {
        std::vector<float> vals;
        if (readNumberArray(obj, key, vals) && vals.size() >= 2)
            out = glm::vec2(vals[0], vals[1]);
        else out = def;
    };

    const geojson::Value* animalsNode = documentJsonMember(root, "animals");
    if (animalsNode && animalsNode->isArray()) {
        s.animals.reserve(animalsNode->array.size());
        for (const geojson::Value& o : animalsNode->array) {
            if (!o.isObject()) continue;
            WildlifeAnimal a;
            a.id = static_cast<std::uint64_t>(readNumber(o, "id", 0.0));
            a.speciesIndex = static_cast<std::uint32_t>(
                readNumber(o, "speciesIndex", 0.0));
            if (a.speciesIndex >= profiles_.size()) continue;
            a.regionIndex = static_cast<std::uint32_t>(
                readNumber(o, "regionIndex", 0.0));
            a.position = glm::vec2(readFloat(o, "x", 0.0f),
                                   readFloat(o, "z", 0.0f));
            a.elevationMeters = readFloat(o, "elevationMeters", waterLevel_);
            std::vector<float> v3;
            if (readNumberArray(o, "groundNormal", v3) && v3.size() >= 3)
                a.groundNormal = glm::vec3(v3[0], v3[1], v3[2]);
            readVec2(o, "heading", a.heading, glm::vec2(1.0f, 0.0f));
            readVec2(o, "velocity", a.velocity, glm::vec2(0.0f));
            a.speedMps = readFloat(o, "speedMps", 0.0f);
            a.altitudeMeters = readFloat(o, "altitudeMeters", 0.0f);
            a.locomotionPhase = readFloat(o, "locomotionPhase", 0.0f);
            a.ageYears = readFloat(o, "ageYears", 0.0f);
            a.bodyMassKg = readFloat(o, "bodyMassKg", 1.0f);
            a.developmentalStage = static_cast<std::uint8_t>(
                readNumber(o, "developmentalStage", 0.0));
            a.sex = static_cast<std::uint8_t>(readNumber(o, "sex", 0.0));
            a.health = readFloat(o, "health", 1.0f);
            a.energy = readFloat(o, "energy", 0.75f);
            a.hydration = readFloat(o, "hydration", 0.8f);
            a.hunger = readFloat(o, "hunger", 0.25f);
            a.stress = readFloat(o, "stress", 0.0f);
            a.fear = readFloat(o, "fear", 0.0f);
            a.reproductiveMaturity = readFloat(o, "reproductiveMaturity", 0.0f);
            a.reproductionCooldownYears = readFloat(
                o, "reproductionCooldownYears", 0.0f);
            a.gestationRemainingYears = readFloat(
                o, "gestationRemainingYears", 0.0f);
            a.pregnant = readBool(o, "pregnant", false);
            a.motherId = static_cast<std::uint64_t>(
                readNumber(o, "motherId", 0.0));
            a.groupId = static_cast<std::uint64_t>(
                readNumber(o, "groupId", 0.0));
            a.routeId = static_cast<std::uint64_t>(
                readNumber(o, "routeId", 0.0));
            a.routeWaypoint = static_cast<std::uint32_t>(
                readNumber(o, "routeWaypoint", 0.0));
            readVec2(o, "homeCenter", a.homeCenter, a.position);
            a.homeRadiusMeters = readFloat(o, "homeRadiusMeters", 100.0f);
            a.behavior = static_cast<std::uint8_t>(
                readNumber(o, "behavior", 0.0));
            a.activity = static_cast<std::uint8_t>(
                readNumber(o, "activity", 0.0));
            a.behaviorTimeYears = readFloat(o, "behaviorTimeYears", 0.0f);
            a.perceptionTimer = readFloat(o, "perceptionTimer", 0.0f);
            readVec2(o, "targetPosition", a.targetPosition, a.position);
            a.targetAnimalId = static_cast<std::uint64_t>(
                readNumber(o, "targetAnimalId", 0.0));
            a.targetCarcassId = static_cast<std::uint64_t>(
                readNumber(o, "targetCarcassId", 0.0));
            a.huntTimer = readFloat(o, "huntTimer", 0.0f);
            a.gutSeedAmount = readFloat(o, "gutSeedAmount", 0.0f);
            a.gutSeedSpecies = static_cast<int>(
                readNumber(o, "gutSeedSpecies", -1.0));
            a.wasteAccumulator = readFloat(o, "wasteAccumulator", 0.0f);
            a.pollinationTimer = readFloat(o, "pollinationTimer", 0.0f);
            a.offspringFathered = static_cast<std::uint32_t>(
                readNumber(o, "offspringFathered", 0.0));
            a.kills = static_cast<std::uint32_t>(
                readNumber(o, "kills", 0.0));
            s.animals.push_back(a);
        }
    }
    const geojson::Value* cohortsNode = documentJsonMember(root, "cohorts");
    if (cohortsNode && cohortsNode->isArray()) {
        s.cohorts.reserve(cohortsNode->array.size());
        for (const geojson::Value& o : cohortsNode->array) {
            if (!o.isObject()) continue;
            WildlifeCohort c;
            c.id = static_cast<std::uint64_t>(readNumber(o, "id", 0.0));
            c.speciesIndex = static_cast<std::uint32_t>(
                readNumber(o, "speciesIndex", 0.0));
            if (c.speciesIndex >= profiles_.size()) continue;
            c.regionIndex = static_cast<std::uint32_t>(
                readNumber(o, "regionIndex", 0.0));
            readVec2(o, "center", c.center, glm::vec2(0.0f));
            c.elevationMeters = readFloat(o, "elevationMeters", waterLevel_);
            c.count = static_cast<std::uint32_t>(
                readNumber(o, "count", 0.0));
            c.deadCount = static_cast<std::uint32_t>(
                readNumber(o, "deadCount", 0.0));
            c.totalBiomassKg = readFloat(o, "totalBiomassKg", 0.0f);
            std::vector<float> ageDist;
            if (readNumberArray(o, "ageDistribution", ageDist) &&
                ageDist.size() >= 4) {
                for (int b = 0; b < 4; ++b)
                    c.ageDistribution[static_cast<std::size_t>(b)] =
                        ageDist[static_cast<std::size_t>(b)];
            }
            c.meanAgeYears = readFloat(o, "meanAgeYears", 0.0f);
            c.meanHealth = readFloat(o, "meanHealth", 0.8f);
            c.meanEnergy = readFloat(o, "meanEnergy", 0.65f);
            c.meanHydration = readFloat(o, "meanHydration", 0.7f);
            c.meanHunger = readFloat(o, "meanHunger", 0.35f);
            c.meanStress = readFloat(o, "meanStress", 0.0f);
            c.reproductionCooldownYears = readFloat(
                o, "reproductionCooldownYears", 0.0f);
            c.reproductionReadiness = readFloat(
                o, "reproductionReadiness", 0.0f);
            c.migrationProgress = readFloat(o, "migrationProgress", 0.0f);
            c.representation = static_cast<std::uint8_t>(
                readNumber(o, "representation", 1.0));
            s.cohorts.push_back(c);
        }
    }
    const geojson::Value* groupsNode = documentJsonMember(root, "groups");
    if (groupsNode && groupsNode->isArray()) {
        for (const geojson::Value& o : groupsNode->array) {
            if (!o.isObject()) continue;
            WildlifeGroup g;
            g.id = static_cast<std::uint64_t>(readNumber(o, "id", 0.0));
            g.speciesIndex = static_cast<std::uint32_t>(
                readNumber(o, "speciesIndex", 0.0));
            if (g.speciesIndex >= profiles_.size()) continue;
            g.regionIndex = static_cast<std::uint32_t>(
                readNumber(o, "regionIndex", 0.0));
            readVec2(o, "center", g.center, glm::vec2(0.0f));
            readVec2(o, "velocity", g.velocity, glm::vec2(0.0f));
            readVec2(o, "homeCenter", g.homeCenter, g.center);
            g.homeRadiusMeters = readFloat(o, "homeRadiusMeters", 120.0f);
            g.leaderId = static_cast<std::uint64_t>(
                readNumber(o, "leaderId", 0.0));
            g.memberCount = static_cast<std::uint32_t>(
                readNumber(o, "memberCount", 0.0));
            g.alarmLevel = readFloat(o, "alarmLevel", 0.0f);
            g.cohesion = readFloat(o, "cohesion", 0.6f);
            g.activity = static_cast<std::uint8_t>(
                readNumber(o, "activity", 0.0));
            g.active = readBool(o, "active", true);
            s.groups.push_back(g);
        }
    }
    const geojson::Value* carcassesNode = documentJsonMember(root, "carcasses");
    if (carcassesNode && carcassesNode->isArray()) {
        for (const geojson::Value& o : carcassesNode->array) {
            if (!o.isObject()) continue;
            WildlifeCarcass c;
            c.id = static_cast<std::uint64_t>(readNumber(o, "id", 0.0));
            c.speciesIndex = static_cast<std::uint32_t>(
                readNumber(o, "speciesIndex", 0.0));
            if (c.speciesIndex >= profiles_.size()) continue;
            c.regionIndex = static_cast<std::uint32_t>(
                readNumber(o, "regionIndex", 0.0));
            readVec2(o, "position", c.position, glm::vec2(0.0f));
            c.elevationMeters = readFloat(o, "elevationMeters", waterLevel_);
            c.initialMassKg = readFloat(o, "initialMassKg", 0.0f);
            c.remainingMassKg = readFloat(o, "remainingMassKg", 0.0f);
            c.ageYears = readFloat(o, "ageYears", 0.0f);
            c.healthAtDeath = readFloat(o, "healthAtDeath", 0.0f);
            c.consumed = readBool(o, "consumed", false);
            s.carcasses.push_back(c);
        }
    }
    const geojson::Value* routesNode = documentJsonMember(root, "routes");
    if (routesNode && routesNode->isArray()) {
        for (const geojson::Value& o : routesNode->array) {
            if (!o.isObject()) continue;
            WildlifeMigrationRoute r;
            r.id = static_cast<std::uint64_t>(readNumber(o, "id", 0.0));
            r.speciesIndex = static_cast<std::uint32_t>(
                readNumber(o, "speciesIndex", 0.0));
            if (r.speciesIndex >= profiles_.size()) continue;
            r.createdStep = static_cast<std::uint32_t>(
                readNumber(o, "createdStep", 0.0));
            r.reasonStress = readFloat(o, "reasonStress", 0.0f);
            r.seasonal = readBool(o, "seasonal", false);
            const geojson::Value* wp = documentJsonMember(o, "waypoints");
            if (wp && wp->isArray()) {
                for (const geojson::Value& pair : wp->array) {
                    if (!pair.isArray() || pair.array.size() < 2) continue;
                    if (pair.array[0].type != geojson::Value::Type::Number ||
                        pair.array[1].type != geojson::Value::Type::Number)
                        continue;
                    r.waypoints.emplace_back(
                        static_cast<float>(pair.array[0].number),
                        static_cast<float>(pair.array[1].number));
                }
            }
            s.routes.push_back(std::move(r));
        }
    }
    const geojson::Value* distNode = documentJsonMember(root, "disturbances");
    if (distNode && distNode->isArray()) {
        for (const geojson::Value& o : distNode->array) {
            if (!o.isObject()) continue;
            WildlifeDisturbanceRecord d;
            d.id = static_cast<std::uint32_t>(
                readNumber(o, "id", 0.0));
            d.type = static_cast<std::uint8_t>(
                readNumber(o, "type", 0.0));
            d.timeYears = readFloat(o, "timeYears", 0.0f);
            readVec2(o, "center", d.center, glm::vec2(0.0f));
            d.radiusMeters = readFloat(o, "radiusMeters", 0.0f);
            d.intensity = readFloat(o, "intensity", 0.0f);
            d.affected = static_cast<std::size_t>(
                readNumber(o, "affected", 0.0));
            d.killedBiomassKg = readFloat(o, "killedBiomassKg", 0.0f);
            s.disturbanceRecords.push_back(d);
        }
    }

    state_ = std::move(s);
    stepYears_ = config_.effectiveTimeStepYears();
    paused_ = false;
    cancelled_ = false;
    lastError_.clear();
    valid_ = true;
    initialized_ = true;
    if (!keepCheckpoints) checkpoints_.clear();
    initialState_ = state_;
    metricsCache_.clear();
    pendingImpacts_.clear();
    rebuildDerived();
    return true;
}

// ── Metrics and sampling ──────────────────────────────────────────────────
WildlifeMetrics WildlifeWorld::Impl::computeMetricsInBounds(
    float minX, float minZ, float maxX, float maxZ) const {
    WildlifeMetrics m;
    m.valid = true;
    m.stateRevision = state_.revision;
    m.timeYears = state_.timeYears;
    const std::size_t sCount = profiles_.size();
    m.speciesCounts.assign(sCount, 0u);
    m.speciesBiomassKg.assign(sCount, 0.0f);
    const bool fullWorld =
        std::fabs(minX - bounds_.getMin().x) < 1.0e-3f &&
        std::fabs(minZ - bounds_.getMin().z) < 1.0e-3f &&
        std::fabs(maxX - bounds_.getMax().x) < 1.0e-3f &&
        std::fabs(maxZ - bounds_.getMax().z) < 1.0e-3f;
    auto inside = [&](glm::vec2 p) {
        return p.x >= minX && p.x <= maxX && p.y >= minZ && p.y <= maxZ;
    };
    double healthSum = 0.0, energySum = 0.0, hungerSum = 0.0;
    double hydrationSum = 0.0, stressSum = 0.0, weightSum = 0.0;
    std::size_t groups = 0u, carcasses = 0u;
    for (const WildlifeAnimal& a : state_.animals) {
        if (a.speciesIndex >= sCount || !speciesEnabled(a.speciesIndex))
            continue;
        if (!inside(a.position)) continue;
        ++m.individualCount;
        const float w = std::max(0.001f, a.bodyMassKg);
        ++m.speciesCounts[a.speciesIndex];
        m.speciesBiomassKg[a.speciesIndex] += w;
        m.totalBiomassKg += w;
        healthSum += a.health * w;
        energySum += a.energy * w;
        hungerSum += a.hunger * w;
        hydrationSum += a.hydration * w;
        stressSum += a.stress * w;
        weightSum += w;
    }
    for (const WildlifeCohort& c : state_.cohorts) {
        if (c.speciesIndex >= sCount || !speciesEnabled(c.speciesIndex) ||
            c.count == 0u)
            continue;
        if (!inside(c.center)) continue;
        ++m.cohortCount;
        const float w = std::max(0.001f, c.totalBiomassKg);
        m.speciesCounts[c.speciesIndex] += c.count;
        m.speciesBiomassKg[c.speciesIndex] += w;
        m.totalBiomassKg += w;
        healthSum += c.meanHealth * w;
        energySum += c.meanEnergy * w;
        hungerSum += c.meanHunger * w;
        hydrationSum += c.meanHydration * w;
        stressSum += c.meanStress * w;
        weightSum += w;
    }
    for (const WildlifeGroup& g : state_.groups) {
        if (g.active && inside(g.center)) ++groups;
    }
    for (const WildlifeCarcass& c : state_.carcasses) {
        if (inside(c.position)) ++carcasses;
    }
    m.groupCount = groups;
    m.carcassCount = carcasses;
    m.totalPopulation = m.individualCount;
    for (const WildlifeCohort& c : state_.cohorts) {
        if (c.speciesIndex >= sCount || !speciesEnabled(c.speciesIndex))
            continue;
        if (inside(c.center)) m.totalPopulation += c.count;
    }
    if (weightSum > 0.0) {
        m.meanHealth = static_cast<float>(healthSum / weightSum);
        m.meanEnergy = static_cast<float>(energySum / weightSum);
        m.meanHunger = static_cast<float>(hungerSum / weightSum);
        m.meanHydration = static_cast<float>(hydrationSum / weightSum);
        m.meanStress = static_cast<float>(stressSum / weightSum);
    }
    std::size_t rich = 0u;
    std::size_t countTotal = 0u;
    double shannon = 0.0;
    double predatorBiomass = 0.0, preyBiomass = 0.0;
    double expectedPopulation = 0.0;
    const float areaKm2 = std::max(1.0f, (maxX - minX) * (maxZ - minZ)) /
                          1.0e6f;
    for (std::size_t s = 0; s < sCount; ++s) {
        if (m.speciesCounts[s] > 0u) ++rich;
        countTotal += m.speciesCounts[s];
        if (speciesEnabled(s)) {
            expectedPopulation += profiles_[s].baseDensityPerSquareKm *
                areaKm2 * config_.populationDensity *
                config_.speciesPopulationScale[std::min<std::size_t>(s, 31u)];
            if (profiles_[s].meatDiet > 0.4f &&
                profiles_[s].plantDiet + profiles_[s].fruitDiet +
                        profiles_[s].insectDiet < 0.45f)
                predatorBiomass += m.speciesBiomassKg[s];
            else
                preyBiomass += m.speciesBiomassKg[s];
        }
    }
    m.speciesRichness = static_cast<float>(rich);
    if (countTotal > 0u) {
        for (std::size_t s = 0; s < sCount; ++s) {
            if (m.speciesCounts[s] == 0u) continue;
            const double p = static_cast<double>(m.speciesCounts[s]) /
                             static_cast<double>(countTotal);
            if (p > 0.0) shannon -= p * std::log(p);
        }
    }
    m.shannonDiversity = static_cast<float>(shannon);
    m.predatorPreyRatio = static_cast<float>(predatorBiomass /
        std::max(1.0, preyBiomass));
    m.carryingPressure = expectedPopulation > 0.0
        ? static_cast<float>(m.totalPopulation / expectedPopulation) : 0.0f;
    if (fullWorld) {
        m.births = static_cast<std::size_t>(state_.births);
        m.deaths = static_cast<std::size_t>(state_.deaths);
        m.predationDeaths = static_cast<std::size_t>(state_.predationDeaths);
        m.starvationDeaths = static_cast<std::size_t>(state_.starvationDeaths);
        m.dehydrationDeaths =
            static_cast<std::size_t>(state_.dehydrationDeaths);
        m.diseaseDeaths = static_cast<std::size_t>(state_.diseaseDeaths);
        m.ageDeaths = static_cast<std::size_t>(state_.ageDeaths);
        m.migrationsStarted =
            static_cast<std::size_t>(state_.migrationsStarted);
        m.matings = static_cast<std::size_t>(state_.matings);
    }
    for (std::size_t r = 0; r < regionCount(); ++r) {
        if (!fullWorld) {
            const glm::vec2 c = regionCenter(static_cast<int>(r));
            if (c.x < minX || c.x > maxX || c.y < minZ || c.y > maxZ)
                continue;
        }
        const auto rep = static_cast<WildlifeRepresentation>(
            state_.regionRepresentation[r]);
        if (rep == WildlifeRepresentation::Detailed) ++m.detailedRegions;
        else if (rep == WildlifeRepresentation::Cohort) ++m.cohortRegions;
        else ++m.statisticalRegions;
    }
    return m;
}

// ── Public API ────────────────────────────────────────────────────────────
WildlifeWorld::WildlifeWorld() : impl_(std::make_unique<Impl>()) {}
WildlifeWorld::~WildlifeWorld() = default;
WildlifeWorld::WildlifeWorld(WildlifeWorld&&) noexcept = default;
WildlifeWorld& WildlifeWorld::operator=(WildlifeWorld&&) noexcept = default;

bool WildlifeWorld::initialize(
    const WildlifeConfig& config,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation, EcologicalWorld* ecology,
    std::vector<WildlifeSpeciesProfile> profiles) {
    Impl& d = *impl_;
    d.initialized_ = false;
    d.valid_ = false;
    d.lastError_.clear();
    if (!environment || !environment->valid()) {
        d.lastError_ = "wildlife initialization requires a valid environment";
        return false;
    }
    d.environment_ = std::move(environment);
    d.surfaceFormation_ = surfaceFormation;
    d.ecology_ = ecology;
    d.config_ = config;
    d.config_.sanitize();
    d.bounds_ = d.environment_->bounds();
    d.waterLevel_ = d.environment_->waterLevelMeters();
    d.step_ = std::max(8.0f, d.config_.resolutionMeters);
    d.regionSize_ = std::max(64.0f, d.config_.regionSizeMeters);
    const glm::vec3 mn = d.bounds_.getMin();
    const glm::vec3 mx = d.bounds_.getMax();
    d.cols_ = std::max(2, static_cast<int>(std::ceil(
        std::max(1.0f, mx.x - mn.x) / d.step_)) + 1);
    d.rows_ = std::max(2, static_cast<int>(std::ceil(
        std::max(1.0f, mx.z - mn.z) / d.step_)) + 1);
    d.regionCols_ = std::max(1, static_cast<int>(std::ceil(
        std::max(1.0f, mx.x - mn.x) / d.regionSize_)));
    d.regionRows_ = std::max(1, static_cast<int>(std::ceil(
        std::max(1.0f, mx.z - mn.z) / d.regionSize_)));
    d.worldId_ = makeWildlifeWorldId(d.config_.seed, d.bounds_,
                                     d.regionSize_, d.step_);
    d.profiles_ = profiles.empty() ? defaultWildlifeSpeciesProfiles()
                                   : std::move(profiles);
    if (d.profiles_.empty()) {
        d.lastError_ = "wildlife initialization requires species profiles";
        return false;
    }
    for (WildlifeSpeciesProfile& p : d.profiles_) p.sanitize();
    d.resolveRelationships();
    d.stepYears_ = d.config_.effectiveTimeStepYears();
    d.state_ = Impl::StateData{};
    d.state_.regionRepresentation.assign(d.regionCount(),
        static_cast<std::uint8_t>(WildlifeRepresentation::Detailed));
    d.state_.regionLoaded.assign(d.regionCount(), 1u);
    d.applyRepresentationTransitions();
    d.spawnInitialPopulation();
    d.valid_ = true;
    d.initialized_ = true;
    d.paused_ = false;
    d.cancelled_ = false;
    d.checkpoints_.clear();
    d.metricsCache_.clear();
    d.pendingImpacts_.clear();
    d.rebuildDerived();
    if (d.config_.initialSimulationYears > 0.0f) {
        if (!simulateYears(d.config_.initialSimulationYears)) {
            d.valid_ = false;
            d.initialized_ = false;
            return false;
        }
    }
    d.initialState_ = d.state_;
    return true;
}

void WildlifeWorld::setInsectFoodProvider(
    WildlifeInsectFoodProvider* provider) {
    if (impl_) impl_->insectFoodProvider_ = provider;
}

bool WildlifeWorld::valid() const { return impl_ && impl_->valid_; }
const WildlifeConfig& WildlifeWorld::config() const { return impl_->config_; }
const BoundingBox& WildlifeWorld::bounds() const { return impl_->bounds_; }
const std::string& WildlifeWorld::worldId() const { return impl_->worldId_; }
std::string WildlifeWorld::regionId() const { return impl_->worldId_; }
std::string WildlifeWorld::regionId(int col, int row) const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s:%d:%d",
                  impl_->worldId_.c_str(), col, row);
    return std::string(buf);
}
std::string WildlifeWorld::regionIdAt(float x, float z) const {
    if (!impl_->valid_) return {};
    return regionId(impl_->regionCol(x), impl_->regionRow(z));
}
int WildlifeWorld::regionCols() const { return impl_->regionCols_; }
int WildlifeWorld::regionRows() const { return impl_->regionRows_; }
int WildlifeWorld::regionIndexAt(float x, float z) const {
    if (!impl_->valid_) return -1;
    return impl_->regionIndex(x, z);
}
float WildlifeWorld::regionSizeMeters() const { return impl_->regionSize_; }
float WildlifeWorld::waterLevelMeters() const { return impl_->waterLevel_; }
const std::vector<WildlifeSpeciesProfile>& WildlifeWorld::profiles() const {
    return impl_->profiles_;
}
const WildlifeSpeciesProfile* WildlifeWorld::profileAt(
    std::size_t index) const {
    if (index >= impl_->profiles_.size()) return nullptr;
    return &impl_->profiles_[index];
}
bool WildlifeWorld::profileEnabled(std::size_t index) const {
    return impl_->speciesEnabled(index);
}
std::size_t WildlifeWorld::enabledProfileCount() const {
    return impl_->enabledSpeciesCount();
}
double WildlifeWorld::currentTimeYears() const {
    return impl_->state_.timeYears;
}
int WildlifeWorld::currentStep() const { return impl_->state_.stepsCompleted; }
double WildlifeWorld::effectiveTimeStepYears() const {
    return impl_->stepYears_;
}
std::uint64_t WildlifeWorld::stateRevision() const {
    return impl_->state_.revision;
}
bool WildlifeWorld::step() {
    Impl& d = *impl_;
    if (!d.initialized_ || !d.valid_) return false;
    if (d.paused_) {
        d.lastError_ = "wildlife simulation is paused";
        return false;
    }
    return d.runStepImpl(d.state_.stepsCompleted + 1);
}
bool WildlifeWorld::simulateYears(
    float years, const std::atomic<bool>* cancel,
    const std::function<void(const WildlifeProgress&)>& progress) {
    Impl& d = *impl_;
    if (!d.initialized_ || !d.valid_) return false;
    if (d.paused_) {
        d.lastError_ = "wildlife simulation is paused";
        return false;
    }
    if (!std::isfinite(years) || years <= 0.0f) return true;
    const int steps = std::max(1, static_cast<int>(
        std::llround(static_cast<double>(years) / d.stepYears_)));
    d.cancelled_ = false;
    for (int i = 0; i < steps; ++i) {
        if (cancel && cancel->load()) {
            d.cancelled_ = true;
            d.lastError_ = "wildlife simulation cancelled";
            return false;
        }
        if (d.paused_) {
            d.lastError_ = "wildlife simulation paused";
            return false;
        }
        if (!d.runStepImpl(d.state_.stepsCompleted + 1)) return false;
        if (progress) {
            WildlifeProgress p;
            p.valid = true;
            p.running = i + 1 < steps;
            p.paused = d.paused_;
            p.cancelled = d.cancelled_;
            p.step = d.state_.stepsCompleted;
            p.timeYears = d.state_.timeYears;
            p.progress = static_cast<float>(i + 1) / static_cast<float>(steps);
            p.process = "wildlife";
            p.message = "simulating wildlife";
            progress(p);
        }
    }
    return true;
}
void WildlifeWorld::pause() { impl_->paused_ = true; }
void WildlifeWorld::resume() { impl_->paused_ = false; }
bool WildlifeWorld::paused() const { return impl_->paused_; }
bool WildlifeWorld::cancelled() const { return impl_->cancelled_; }
const std::string& WildlifeWorld::lastError() const {
    return impl_->lastError_;
}
bool WildlifeWorld::reset() {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    d.state_ = d.initialState_;
    d.paused_ = false;
    d.cancelled_ = false;
    d.lastError_.clear();
    d.metricsCache_.clear();
    d.pendingImpacts_.clear();
    d.rebuildDerived();
    return true;
}
bool WildlifeWorld::replay(
    const std::atomic<bool>* cancel,
    const std::function<void(const WildlifeProgress&)>& progress) {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    const int targetSteps = d.state_.stepsCompleted;
    d.state_ = d.initialState_;
    d.paused_ = false;
    d.cancelled_ = false;
    d.lastError_.clear();
    d.metricsCache_.clear();
    d.pendingImpacts_.clear();
    d.rebuildDerived();
    int done = 0;
    const int total = std::max(0, targetSteps - d.state_.stepsCompleted);
    while (d.state_.stepsCompleted < targetSteps) {
        if (cancel && cancel->load()) {
            d.cancelled_ = true;
            d.lastError_ = "wildlife replay cancelled";
            return false;
        }
        if (!d.runStepImpl(d.state_.stepsCompleted + 1)) return false;
        ++done;
        if (progress) {
            WildlifeProgress p;
            p.valid = true;
            p.running = done < total;
            p.step = d.state_.stepsCompleted;
            p.timeYears = d.state_.timeYears;
            p.progress = total > 0
                ? static_cast<float>(done) / static_cast<float>(total) : 1.0f;
            p.process = "wildlife-replay";
            p.message = "replaying wildlife";
            progress(p);
        }
    }
    return true;
}
bool WildlifeWorld::createCheckpoint(const std::string& name) {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    std::string serialized;
    if (!d.writeJson(serialized)) return false;
    const std::string cpName = name.empty() ? "manual" : name;
    for (WildlifeCheckpoint& cp : d.checkpoints_) {
        if (cp.name == cpName) {
            cp.timeYears = d.state_.timeYears;
            cp.step = d.state_.stepsCompleted;
            cp.serializedState = std::move(serialized);
            return true;
        }
    }
    WildlifeCheckpoint cp;
    cp.name = cpName;
    cp.timeYears = d.state_.timeYears;
    cp.step = d.state_.stepsCompleted;
    cp.serializedState = std::move(serialized);
    d.checkpoints_.push_back(std::move(cp));
    while (d.checkpoints_.size() > kMaxCheckpoints)
        d.checkpoints_.erase(d.checkpoints_.begin());
    return true;
}
bool WildlifeWorld::restoreCheckpoint(const std::string& name) {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    for (const WildlifeCheckpoint& cp : d.checkpoints_) {
        if (cp.name != name) continue;
        const Impl::StateData savedInitial = d.initialState_;
        const std::vector<WildlifeCheckpoint> savedCheckpoints = d.checkpoints_;
        if (!d.readJson(cp.serializedState, d.environment_,
                        d.surfaceFormation_, d.ecology_, true)) {
            return false;
        }
        d.initialState_ = savedInitial;
        d.checkpoints_ = savedCheckpoints;
        d.metricsCache_.clear();
        return true;
    }
    d.lastError_ = "wildlife checkpoint not found: " + name;
    return false;
}
bool WildlifeWorld::removeCheckpoint(const std::string& name) {
    Impl& d = *impl_;
    auto it = std::remove_if(d.checkpoints_.begin(), d.checkpoints_.end(),
        [&](const WildlifeCheckpoint& cp) { return cp.name == name; });
    if (it == d.checkpoints_.end()) return false;
    d.checkpoints_.erase(it, d.checkpoints_.end());
    return true;
}
std::vector<std::string> WildlifeWorld::checkpointNames() const {
    std::vector<std::string> names;
    names.reserve(impl_->checkpoints_.size());
    for (const WildlifeCheckpoint& cp : impl_->checkpoints_)
        names.push_back(cp.name);
    return names;
}
const std::vector<WildlifeCheckpoint>& WildlifeWorld::checkpoints() const {
    return impl_->checkpoints_;
}
const std::vector<WildlifeAnimal>& WildlifeWorld::animals() const {
    return impl_->state_.animals;
}
const std::vector<WildlifeCohort>& WildlifeWorld::cohorts() const {
    return impl_->state_.cohorts;
}
const std::vector<WildlifeGroup>& WildlifeWorld::groups() const {
    return impl_->state_.groups;
}
const std::vector<WildlifeCarcass>& WildlifeWorld::carcasses() const {
    return impl_->state_.carcasses;
}
const std::vector<WildlifeMigrationRoute>&
WildlifeWorld::migrationRoutes() const {
    return impl_->state_.routes;
}
const std::vector<WildlifeDisturbanceRecord>&
WildlifeWorld::disturbanceHistory() const {
    return impl_->state_.disturbanceRecords;
}
std::size_t WildlifeWorld::individualCount() const {
    return impl_->state_.animals.size();
}
std::size_t WildlifeWorld::cohortCount() const {
    return impl_->state_.cohorts.size();
}
std::size_t WildlifeWorld::groupCount() const {
    return impl_->state_.groups.size();
}
std::size_t WildlifeWorld::carcassCount() const {
    return impl_->state_.carcasses.size();
}
std::size_t WildlifeWorld::totalPopulation() const {
    std::size_t total = impl_->state_.animals.size();
    for (const WildlifeCohort& c : impl_->state_.cohorts)
        if (impl_->speciesEnabled(c.speciesIndex)) total += c.count;
    return total;
}
float WildlifeWorld::totalBiomassKg() const {
    return computeMetrics().totalBiomassKg;
}
float WildlifeWorld::meanHealth() const {
    return computeMetrics().meanHealth;
}
float WildlifeWorld::meanEnergy() const {
    return computeMetrics().meanEnergy;
}
bool WildlifeWorld::sample(float x, float z, WildlifeSample& out) const {
    out = WildlifeSample{};
    const Impl& d = *impl_;
    if (!d.valid_ || !d.initialized_) return false;
    WildlifeEnvironmentSample env;
    if (!d.sampleEnvironment(x, z, env)) return false;
    if (d.regionAnimalCount_.size() != d.regionCount())
        const_cast<Impl&>(d).rebuildDerived();
    const int region = d.regionIndex(x, z);
    const std::size_t r = static_cast<std::size_t>(std::max(0, region));
    const std::size_t sCount = d.profiles_.size();
    out.valid = true;
    out.elevationMeters = env.elevationMeters;
    out.temperatureC = env.temperatureC;
    out.moisture = env.moisture;
    out.snowCoverage = env.snowCoverage;
    out.waterProximity = env.waterProximity;
    out.floodSusceptibility = env.floodSusceptibility;
    out.grassCover = env.grassCover;
    out.shrubCover = env.shrubCover;
    out.canopyCover = env.canopyCover;
    out.waterAvailability = env.waterAvailability;
    out.shelterCover = env.shelterCover;
    const int step = std::max(8, static_cast<int>(d.step_));
    const glm::vec3 mn = d.bounds_.getMin();
    out.cellCol = static_cast<int>(std::floor((x - mn.x) / d.step_));
    out.cellRow = static_cast<int>(std::floor((z - mn.z) / d.step_));
    (void)step;
    if (r < d.regionAnimalCount_.size()) {
        out.animalCount = d.regionAnimalCount_[r];
        out.cohortPopulation = d.regionCohortPopulation_[r];
        out.groupCount = d.regionGroupCount_[r];
        out.carcassCount = d.regionCarcassCount_[r];
        out.speciesRichness = static_cast<float>(d.regionSpeciesRichness_[r]);
        out.dominantSpecies = d.regionDominantSpecies_[r];
        const float w = d.regionWeight_[r];
        if (w > 1.0e-5f) {
            out.meanHealth = d.regionHealthSum_[r] / w;
            out.meanEnergy = d.regionEnergySum_[r] / w;
            out.meanHunger = d.regionHungerSum_[r] / w;
            out.meanHydration = d.regionHydrationSum_[r] / w;
            out.meanStress = d.regionStressSum_[r] / w;
        }
        out.representation = d.state_.regionRepresentation[r];
        double predB = 0.0, preyB = 0.0;
        for (std::size_t s = 0; s < sCount; ++s) {
            const float b = d.regionSpeciesBiomass_[r * sCount + s];
            if (d.profiles_[s].meatDiet > 0.4f &&
                d.profiles_[s].plantDiet + d.profiles_[s].fruitDiet +
                        d.profiles_[s].insectDiet < 0.45f)
                predB += b;
            else preyB += b;
        }
        const double totalB = predB + preyB;
        out.predatorPressure = totalB > 0.0
            ? static_cast<float>(predB / totalB) : 0.0f;
        out.preyAvailability = totalB > 0.0
            ? static_cast<float>(preyB / totalB) : 0.0f;
    }
    const std::size_t ps = std::min<std::size_t>(
        out.dominantSpecies, sCount > 0 ? sCount - 1 : 0);
    if (!d.profiles_.empty()) {
        const WildlifeSpeciesProfile& p = d.profiles_[ps];
        out.foodAvailability = d.foodAvailability(p, env);
        out.habitatSuitability = d.habitatSuitability(p, env);
    }
    return true;
}
bool WildlifeWorld::nearestAnimal(float x, float z, float maxDistanceMeters,
                                  WildlifeAnimal& out) const {
    const Impl& d = *impl_;
    if (!d.valid_) return false;
    const float maxDist = std::max(0.0f, maxDistanceMeters);
    float best = maxDist;
    bool found = false;
    for (const WildlifeAnimal& a : d.state_.animals) {
        if (!d.speciesEnabled(a.speciesIndex)) continue;
        const float dx = a.position.x - x;
        const float dz = a.position.y - z;
        const float dist = std::sqrt(dx * dx + dz * dz);
        if (dist <= best) {
            best = dist;
            out = a;
            found = true;
        }
    }
    return found;
}
bool WildlifeWorld::inspectAnimal(std::uint64_t animalId,
                                  WildlifeInspection& out) const {
    out = WildlifeInspection{};
    const Impl& d = *impl_;
    if (!d.valid_) return false;
    for (const WildlifeAnimal& a : d.state_.animals) {
        if (a.id != animalId) continue;
        if (a.speciesIndex >= d.profiles_.size()) return false;
        const WildlifeSpeciesProfile& p = d.profiles_[a.speciesIndex];
        WildlifeEnvironmentSample env;
        const bool envOk = d.sampleEnvironment(a.position.x, a.position.y,
                                               env);
        out.valid = true;
        out.animalId = a.id;
        out.speciesIndex = a.speciesIndex;
        out.regionIndex = a.regionIndex;
        out.position = a.position;
        out.elevationMeters = a.elevationMeters;
        out.ageYears = a.ageYears;
        out.developmentalStage = a.developmentalStage;
        out.sex = a.sex;
        out.bodyMassKg = a.bodyMassKg;
        out.health = a.health;
        out.energy = a.energy;
        out.hunger = a.hunger;
        out.hydration = a.hydration;
        out.stress = a.stress;
        out.fear = a.fear;
        out.behavior = a.behavior;
        out.activity = a.activity;
        out.groupId = a.groupId;
        if (a.groupId != 0u) {
            for (const WildlifeGroup& g : d.state_.groups)
                if (g.id == a.groupId) {
                    out.groupSize = g.memberCount;
                    break;
                }
        }
        out.motherId = a.motherId;
        out.homeCenter = a.homeCenter;
        out.homeRadiusMeters = a.homeRadiusMeters;
        out.migrating = a.routeId != 0u ||
            a.behavior == static_cast<std::uint8_t>(
                WildlifeBehavior::Migrating);
        out.routeId = a.routeId;
        if (envOk) {
            out.temperatureC = env.temperatureC;
            out.moisture = env.moisture;
            out.waterProximity = env.waterProximity;
            out.foodAvailability = d.foodAvailability(p, env);
            out.habitatSuitability = d.habitatSuitability(p, env);
        }
        return true;
    }
    return false;
}
bool WildlifeWorld::inspectNearestAnimal(
    float x, float z, float maxDistanceMeters, WildlifeInspection& out) const {
    WildlifeAnimal nearest;
    if (nearestAnimal(x, z, maxDistanceMeters, nearest))
        return inspectAnimal(nearest.id, out);
    out = WildlifeInspection{};
    const Impl& d = *impl_;
    if (!d.valid_) return false;
    const float maxDist = std::max(0.0f, maxDistanceMeters);
    const WildlifeCohort* best = nullptr;
    float bestDist = maxDist;
    for (const WildlifeCohort& c : d.state_.cohorts) {
        if (!d.speciesEnabled(c.speciesIndex) || c.count == 0u) continue;
        const float dx = c.center.x - x;
        const float dz = c.center.y - z;
        const float dist = std::sqrt(dx * dx + dz * dz);
        if (dist <= bestDist) {
            bestDist = dist;
            best = &c;
        }
    }
    if (!best) return false;
    const WildlifeSpeciesProfile& p = d.profiles_[best->speciesIndex];
    WildlifeEnvironmentSample env;
    const bool envOk = d.sampleEnvironment(best->center.x, best->center.y,
                                           env);
    out.valid = true;
    out.animalId = (1ull << 63u) | best->id;
    out.speciesIndex = best->speciesIndex;
    out.regionIndex = best->regionIndex;
    out.position = best->center;
    out.elevationMeters = best->elevationMeters;
    out.ageYears = best->meanAgeYears;
    out.developmentalStage = static_cast<std::uint8_t>(
        best->meanAgeYears < p.maturityAgeYears * 0.55f
            ? WildlifeDevelopmentalStage::Juvenile
            : best->meanAgeYears < p.maturityAgeYears
                  ? WildlifeDevelopmentalStage::Subadult
                  : best->meanAgeYears < p.maxLifespanYears * 0.78f
                        ? WildlifeDevelopmentalStage::Adult
                        : WildlifeDevelopmentalStage::Senior);
    out.sex = static_cast<std::uint8_t>(WildlifeSex::Unknown);
    out.bodyMassKg = best->totalBiomassKg /
                     std::max(1.0f, static_cast<float>(best->count));
    out.health = best->meanHealth;
    out.energy = best->meanEnergy;
    out.hunger = best->meanHunger;
    out.hydration = best->meanHydration;
    out.stress = best->meanStress;
    out.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Idle);
    out.activity = static_cast<std::uint8_t>(WildlifeActivity::Idle);
    out.homeCenter = best->center;
    out.homeRadiusMeters = p.homeRangeRadiusMeters;
    out.migrating = best->migrationProgress > 0.0f;
    if (envOk) {
        out.temperatureC = env.temperatureC;
        out.moisture = env.moisture;
        out.waterProximity = env.waterProximity;
        out.foodAvailability = d.foodAvailability(p, env);
        out.habitatSuitability = d.habitatSuitability(p, env);
    }
    return true;
}

bool WildlifeWorld::applyDisturbance(const EcologicalDisturbanceEvent& event) {
    Impl& d = *impl_;
    if (!d.valid_ || !d.initialized_) return false;
    if (!std::isfinite(event.center.x) || !std::isfinite(event.center.y) ||
        !std::isfinite(event.radiusMeters) || event.radiusMeters <= 0.0f ||
        !std::isfinite(event.intensity))
        return false;
    const float intensity = std::clamp(event.intensity, 0.0f, 1.0f);
    const float radius = event.radiusMeters;
    const float radius2 = radius * radius;
    WildlifeDisturbanceRecord rec;
    rec.id = d.state_.nextDisturbanceId++;
    rec.type = static_cast<std::uint8_t>(event.type);
    rec.timeYears = static_cast<float>(d.state_.timeYears);
    rec.center = event.center;
    rec.radiusMeters = radius;
    rec.intensity = intensity;
    const bool drought = event.type == EcosystemDisturbanceType::Drought;
    const bool lethal = event.type == EcosystemDisturbanceType::Mortality ||
                        event.type == EcosystemDisturbanceType::Windthrow ||
                        event.type == EcosystemDisturbanceType::Fire;
    if (drought) {
        d.state_.climateDroughtStress = std::max(
            d.state_.climateDroughtStress, intensity * 0.85f);
    }
    std::vector<std::uint8_t> dead(d.state_.animals.size(), 0u);
    std::vector<WildlifeCarcass> newCarcasses;
    for (std::size_t i = 0; i < d.state_.animals.size(); ++i) {
        WildlifeAnimal& a = d.state_.animals[i];
        if (a.speciesIndex >= d.profiles_.size()) continue;
        const glm::vec2 diff = a.position - event.center;
        const float dist2 = glm::dot(diff, diff);
        if (dist2 > radius2) continue;
        const float dist = std::sqrt(dist2);
        const float falloff = 1.0f - 0.65f * (dist / radius);
        ++rec.affected;
        a.stress = clamp01(a.stress + intensity * 0.7f * falloff);
        a.fear = clamp01(std::max(a.fear, intensity * 0.8f * falloff));
        if (drought) {
            a.hydration = clamp01(a.hydration - 0.18f * intensity * falloff);
            a.health = clamp01(a.health - 0.08f * intensity * falloff);
            a.behavior = static_cast<std::uint8_t>(
                WildlifeBehavior::SeekingShelter);
            a.behaviorTimeYears = 0.0f;
            continue;
        }
        if (lethal) {
            const std::uint64_t h = hashCombine(
                splitmix64(static_cast<std::uint64_t>(event.seed) ^
                           static_cast<std::uint64_t>(event.id) ^
                           0x44495354555242ull),
                a.id);
            const float prob = intensity * 0.55f * falloff *
                (event.type == EcosystemDisturbanceType::Fire ? 1.15f : 1.0f);
            if (hash01(h) < prob) {
                dead[i] = 1u;
                rec.killedBiomassKg += a.bodyMassKg;
                WildlifeCarcass c;
                c.id = d.state_.nextCarcassId++;
                c.speciesIndex = a.speciesIndex;
                c.regionIndex = static_cast<std::uint32_t>(
                    d.regionIndex(a.position.x, a.position.y));
                c.position = a.position;
                c.elevationMeters = a.elevationMeters;
                c.initialMassKg = std::max(0.01f, a.bodyMassKg);
                c.remainingMassKg = c.initialMassKg;
                c.healthAtDeath = a.health;
                newCarcasses.push_back(c);
                ++d.state_.deaths;
                if (event.type == EcosystemDisturbanceType::Fire)
                    ++d.state_.diseaseDeaths;
                else
                    ++d.state_.predationDeaths;
            } else {
                a.behavior = static_cast<std::uint8_t>(
                    WildlifeBehavior::Escaping);
                a.activity = static_cast<std::uint8_t>(
                    WildlifeActivity::Fleeing);
                a.behaviorTimeYears = 0.0f;
                glm::vec2 away = diff;
                if (glm::length(away) < 1.0e-4f) away = a.heading;
                if (glm::length(away) < 1.0e-4f) away = glm::vec2(1.0f, 0.0f);
                away = glm::normalize(away);
                a.targetPosition = a.position + away * std::max(30.0f, radius);
            }
        } else {
            a.behavior = static_cast<std::uint8_t>(
                WildlifeBehavior::Escaping);
            a.activity = static_cast<std::uint8_t>(
                WildlifeActivity::Fleeing);
            a.behaviorTimeYears = 0.0f;
            glm::vec2 away = diff;
            if (glm::length(away) < 1.0e-4f) away = a.heading;
            if (glm::length(away) < 1.0e-4f) away = glm::vec2(1.0f, 0.0f);
            away = glm::normalize(away);
            a.targetPosition = a.position + away * std::max(30.0f, radius);
        }
    }
    if (lethal) {
        std::vector<WildlifeAnimal> alive;
        alive.reserve(d.state_.animals.size());
        for (std::size_t i = 0; i < d.state_.animals.size(); ++i)
            if (!dead[i]) alive.push_back(d.state_.animals[i]);
        d.state_.animals.swap(alive);
        for (WildlifeCarcass& c : newCarcasses)
            d.state_.carcasses.push_back(c);
    }
    for (WildlifeCohort& c : d.state_.cohorts) {
        if (c.speciesIndex >= d.profiles_.size() || c.count == 0u) continue;
        const glm::vec2 diff = c.center - event.center;
        const float dist2 = glm::dot(diff, diff);
        if (dist2 > radius2) continue;
        const float falloff = 1.0f - 0.65f * (std::sqrt(dist2) / radius);
        rec.affected += c.count;
        c.meanStress = clamp01(c.meanStress + intensity * 0.6f * falloff);
        if (drought) {
            c.meanHydration = clamp01(c.meanHydration -
                                      0.18f * intensity * falloff);
            c.meanHealth = clamp01(c.meanHealth - 0.06f * intensity * falloff);
        } else if (lethal) {
            const std::uint64_t h = hashCombine(
                splitmix64(static_cast<std::uint64_t>(event.seed) ^
                           static_cast<std::uint64_t>(event.id) ^
                           0x434F484F5254ull),
                c.id);
            const float frac = intensity * 0.45f * falloff;
            const float exact = static_cast<float>(c.count) * frac;
            std::uint32_t killed = static_cast<std::uint32_t>(std::floor(exact));
            if (hash01(h) < exact - static_cast<float>(killed)) ++killed;
            killed = std::min(killed, c.count);
            if (killed > 0u) {
                const float perBiomass = c.totalBiomassKg /
                    std::max(1.0f, static_cast<float>(c.count));
                rec.killedBiomassKg += perBiomass *
                    static_cast<float>(killed);
                c.totalBiomassKg = std::max(0.0f,
                    c.totalBiomassKg - perBiomass * static_cast<float>(killed));
                c.count -= killed;
                c.deadCount += killed;
                d.state_.deaths += killed;
                d.state_.predationDeaths += killed;
            }
        } else {
            c.meanStress = clamp01(c.meanStress + intensity * 0.5f * falloff);
        }
    }
    d.state_.cohorts.erase(std::remove_if(d.state_.cohorts.begin(),
        d.state_.cohorts.end(),
        [](const WildlifeCohort& c) { return c.count == 0u; }),
        d.state_.cohorts.end());
    d.state_.disturbanceRecords.push_back(rec);
    if (d.state_.disturbanceRecords.size() > kMaxDisturbanceRecords)
        d.state_.disturbanceRecords.erase(d.state_.disturbanceRecords.begin());
    d.state_.revision++;
    d.rebuildDerived();
    return true;
}

void WildlifeWorld::setClimateForcing(float temperatureOffsetC,
                                      float precipitationScale,
                                      float moistureScale,
                                      float extraDroughtStress) {
    Impl& d = *impl_;
    d.state_.climateTemperatureOffsetC = std::clamp(
        finiteOr(temperatureOffsetC, 0.0f), -25.0f, 25.0f);
    d.state_.climatePrecipitationScale = std::clamp(
        finiteOr(precipitationScale, 1.0f), 0.1f, 4.0f);
    d.state_.climateMoistureScale = std::clamp(
        finiteOr(moistureScale, 1.0f), 0.1f, 3.0f);
    d.state_.climateDroughtStress = std::clamp(
        finiteOr(extraDroughtStress, 0.0f), 0.0f, 1.0f);
    d.metricsCache_.clear();
    d.state_.revision++;
}
float WildlifeWorld::climateTemperatureOffsetC() const {
    return impl_->state_.climateTemperatureOffsetC;
}
float WildlifeWorld::climatePrecipitationScale() const {
    return impl_->state_.climatePrecipitationScale;
}
float WildlifeWorld::climateMoistureScale() const {
    return impl_->state_.climateMoistureScale;
}
float WildlifeWorld::climateDroughtStress() const {
    return impl_->state_.climateDroughtStress;
}

WildlifeRepresentation WildlifeWorld::representationAt(float x,
                                                       float z) const {
    const Impl& d = *impl_;
    if (!d.valid_) return WildlifeRepresentation::Detailed;
    const int r = d.regionIndex(x, z);
    if (r < 0 || static_cast<std::size_t>(r) >=
                    d.state_.regionRepresentation.size())
        return WildlifeRepresentation::Detailed;
    return static_cast<WildlifeRepresentation>(
        d.state_.regionRepresentation[static_cast<std::size_t>(r)]);
}
WildlifeRepresentation WildlifeWorld::representationAtRegion(
    int regionIndex) const {
    const Impl& d = *impl_;
    if (regionIndex < 0 ||
        static_cast<std::size_t>(regionIndex) >=
            d.state_.regionRepresentation.size())
        return WildlifeRepresentation::Detailed;
    return static_cast<WildlifeRepresentation>(
        d.state_.regionRepresentation[static_cast<std::size_t>(regionIndex)]);
}
bool WildlifeWorld::setRegionRepresentation(
    int regionIndex, WildlifeRepresentation representation) {
    Impl& d = *impl_;
    if (!d.valid_) return false;
    const bool ok = d.convertRegion(regionIndex, representation);
    if (ok) d.rebuildDerived();
    return ok;
}
void WildlifeWorld::setDetailFocus(glm::vec2 center,
                                   float detailedRadiusMeters,
                                   float cohortRadiusMeters) {
    Impl& d = *impl_;
    if (!d.valid_) return;
    d.config_.detailCenterX = std::isfinite(center.x) ? center.x : 0.0f;
    d.config_.detailCenterZ = std::isfinite(center.y) ? center.y : 0.0f;
    d.config_.detailedRadiusMeters = std::clamp(
        finiteOr(detailedRadiusMeters, 512.0f), 0.0f, 100000.0f);
    d.config_.cohortRadiusMeters = std::clamp(
        finiteOr(cohortRadiusMeters, 1536.0f),
        d.config_.detailedRadiusMeters, 100000.0f);
    const std::size_t regions = d.regionCount();
    for (std::size_t r = 0; r < regions; ++r) {
        const glm::vec2 c = d.regionCenter(static_cast<int>(r));
        const float dx = c.x - d.config_.detailCenterX;
        const float dz = c.y - d.config_.detailCenterZ;
        const float dist = std::sqrt(dx * dx + dz * dz);
        WildlifeRepresentation desired;
        if (d.state_.regionLoaded[r] == 0u) {
            desired = dist <= d.config_.cohortRadiusMeters
                ? WildlifeRepresentation::Cohort
                : WildlifeRepresentation::Statistical;
        } else if (!d.config_.hierarchicalSimulation ||
                   dist <= d.config_.detailedRadiusMeters) {
            desired = WildlifeRepresentation::Detailed;
        } else if (dist <= d.config_.cohortRadiusMeters) {
            desired = WildlifeRepresentation::Cohort;
        } else {
            desired = WildlifeRepresentation::Statistical;
        }
        if (static_cast<WildlifeRepresentation>(
                d.state_.regionRepresentation[r]) != desired)
            d.convertRegion(static_cast<int>(r), desired);
    }
    d.rebuildDerived();
}
bool WildlifeWorld::setRegionLoaded(int regionIndex, bool loaded) {
    Impl& d = *impl_;
    if (!d.valid_ || regionIndex < 0 ||
        static_cast<std::size_t>(regionIndex) >= d.regionCount())
        return false;
    const std::size_t r = static_cast<std::size_t>(regionIndex);
    d.state_.regionLoaded[r] = loaded ? 1u : 0u;
    const glm::vec2 c = d.regionCenter(regionIndex);
    const float dx = c.x - d.config_.detailCenterX;
    const float dz = c.y - d.config_.detailCenterZ;
    const float dist = std::sqrt(dx * dx + dz * dz);
    WildlifeRepresentation desired;
    if (!loaded) {
        desired = dist <= d.config_.cohortRadiusMeters
            ? WildlifeRepresentation::Cohort
            : WildlifeRepresentation::Statistical;
    } else if (!d.config_.hierarchicalSimulation ||
               dist <= d.config_.detailedRadiusMeters) {
        desired = WildlifeRepresentation::Detailed;
    } else if (dist <= d.config_.cohortRadiusMeters) {
        desired = WildlifeRepresentation::Cohort;
    } else {
        desired = WildlifeRepresentation::Statistical;
    }
    const bool ok = d.convertRegion(regionIndex, desired);
    if (ok) d.rebuildDerived();
    return ok;
}

WildlifeMetrics WildlifeWorld::computeMetrics() const {
    const Impl& d = *impl_;
    if (!d.valid_) return WildlifeMetrics{};
    const glm::vec3 mn = d.bounds_.getMin();
    const glm::vec3 mx = d.bounds_.getMax();
    const std::string key = "world";
    auto it = d.metricsCache_.find(key);
    if (it != d.metricsCache_.end() &&
        it->second.first == d.state_.revision) {
        ++d.metricsCacheHits_;
        return it->second.second;
    }
    WildlifeMetrics m = d.computeMetricsInBounds(mn.x, mn.z, mx.x, mx.z);
    d.metricsCache_[key] = {d.state_.revision, m};
    return m;
}
WildlifeMetrics WildlifeWorld::computeMetricsInRegion(
    float minX, float minZ, float maxX, float maxZ) const {
    const Impl& d = *impl_;
    if (!d.valid_) return WildlifeMetrics{};
    const float loX = std::min(minX, maxX);
    const float loZ = std::min(minZ, maxZ);
    const float hiX = std::max(minX, maxX);
    const float hiZ = std::max(minZ, maxZ);
    char keyBuf[160];
    std::snprintf(keyBuf, sizeof(keyBuf), "r:%.3f:%.3f:%.3f:%.3f",
                  loX, loZ, hiX, hiZ);
    const std::string key(keyBuf);
    auto it = d.metricsCache_.find(key);
    if (it != d.metricsCache_.end() &&
        it->second.first == d.state_.revision) {
        ++d.metricsCacheHits_;
        return it->second.second;
    }
    WildlifeMetrics m = d.computeMetricsInBounds(loX, loZ, hiX, hiZ);
    d.metricsCache_[key] = {d.state_.revision, m};
    return m;
}
void WildlifeWorld::clearMetricsCache() const {
    impl_->metricsCache_.clear();
    impl_->metricsCacheHits_ = 0u;
}
std::size_t WildlifeWorld::metricsCacheHits() const {
    return impl_->metricsCacheHits_;
}

float WildlifeWorld::renderScaleForMass(float bodyMassKg,
                                        float adultReferenceMassKg) {
    if (!std::isfinite(adultReferenceMassKg) || adultReferenceMassKg <= 0.0f)
        return 1.0f;
    if (!std::isfinite(bodyMassKg) || bodyMassKg <= 0.0f)
        return kMinRenderScale;
    const double ratio = static_cast<double>(bodyMassKg) /
                         static_cast<double>(adultReferenceMassKg);
    if (!std::isfinite(ratio) || ratio <= 0.0)
        return kMinRenderScale;
    const double scale = std::cbrt(ratio);
    if (!std::isfinite(scale))
        return ratio > 1.0 ? kMaxRenderScale : kMinRenderScale;
    return static_cast<float>(std::clamp(
        scale, static_cast<double>(kMinRenderScale),
        static_cast<double>(kMaxRenderScale)));
}

std::shared_ptr<const WildlifeRenderSnapshot>
WildlifeWorld::createRenderSnapshot() const {
    const Impl& d = *impl_;
    auto snap = std::make_shared<WildlifeRenderSnapshot>();
    if (!d.valid_) return snap;
    snap->valid_ = true;
    snap->revision_ = d.state_.revision;
    snap->seed_ = d.config_.seed;
    snap->worldTimeYears_ = d.state_.timeYears;
    snap->bounds_ = d.bounds_;
    snap->regionSize_ = d.regionSize_;
    snap->regionCols_ = d.regionCols_;
    snap->regionRows_ = d.regionRows_;
    snap->nearLodDistance_ = d.config_.nearLodDistanceMeters;
    snap->farLodDistance_ = d.config_.farLodDistanceMeters;
    snap->renderQuality_ = d.config_.renderQuality;
    snap->maxRenderBodies_ = d.config_.maxRenderBodies;
    for (std::size_t s = 0; s < d.profiles_.size() && s < 32u; ++s)
        if (d.speciesEnabled(s))
            snap->enabledSpecies_.push_back(static_cast<std::uint32_t>(s));
    snap->animals_.reserve(d.state_.animals.size() + d.state_.cohorts.size());
    for (const WildlifeAnimal& a : d.state_.animals) {
        if (a.speciesIndex >= d.profiles_.size() ||
            !d.speciesEnabled(a.speciesIndex))
            continue;
        const WildlifeSpeciesProfile& p = d.profiles_[a.speciesIndex];
        WildlifeRenderAnimal r;
        r.id = a.id;
        r.speciesIndex = a.speciesIndex;
        r.position = a.position;
        r.elevationMeters = a.elevationMeters;
        r.groundNormal = a.groundNormal;
        r.heading = a.heading;
        r.speedMps = a.speedMps;
        r.altitudeMeters = a.altitudeMeters;
        r.locomotionPhase = a.locomotionPhase;
        r.behavior = a.behavior;
        r.activity = a.activity;
        r.developmentalStage = a.developmentalStage;
        r.ageYears = a.ageYears;
        r.health = a.health;
        r.energy = a.energy;
        r.scale = renderScaleForMass(a.bodyMassKg, p.bodyMassKg);
        r.aggregateCount = 1u;
        r.aggregate = false;
        snap->animals_.push_back(r);
    }
    for (const WildlifeCohort& c : d.state_.cohorts) {
        if (c.speciesIndex >= d.profiles_.size() ||
            !d.speciesEnabled(c.speciesIndex) || c.count == 0u)
            continue;
        const WildlifeSpeciesProfile& p = d.profiles_[c.speciesIndex];
        WildlifeRenderAnimal r;
        r.id = (1ull << 63u) | c.id;
        r.speciesIndex = c.speciesIndex;
        r.position = c.center;
        r.elevationMeters = c.elevationMeters;
        r.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
        const float ang = static_cast<float>(
            static_cast<double>(c.id % 3600u) * 0.00174532925199433);
        r.heading = glm::vec2(std::cos(ang), std::sin(ang));
        r.speedMps = 0.0f;
        r.altitudeMeters = 0.0f;
        r.locomotionPhase = 0.0f;
        r.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Idle);
        r.activity = static_cast<std::uint8_t>(WildlifeActivity::Idle);
        r.developmentalStage = static_cast<std::uint8_t>(
            c.meanAgeYears < p.maturityAgeYears * 0.55f
                ? WildlifeDevelopmentalStage::Juvenile
                : c.meanAgeYears < p.maturityAgeYears
                      ? WildlifeDevelopmentalStage::Subadult
                      : c.meanAgeYears < p.maxLifespanYears * 0.78f
                            ? WildlifeDevelopmentalStage::Adult
                            : WildlifeDevelopmentalStage::Senior);
        r.ageYears = c.meanAgeYears;
        r.health = c.meanHealth;
        r.energy = c.meanEnergy;
        const float perMass = c.totalBiomassKg /
            std::max(1.0f, static_cast<float>(c.count));
        r.scale = renderScaleForMass(perMass, p.bodyMassKg);
        r.aggregateCount = c.count;
        r.aggregate = true;
        snap->animals_.push_back(r);
    }
    return snap;
}

std::string WildlifeWorld::serialize() const {
    std::string out;
    if (!impl_->writeJson(out)) return {};
    return out;
}
bool WildlifeWorld::deserialize(
    const std::string& json,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation, EcologicalWorld* ecology,
    std::vector<WildlifeSpeciesProfile> profiles) {
    Impl& d = *impl_;
    if (profiles.empty()) profiles = defaultWildlifeSpeciesProfiles();
    for (WildlifeSpeciesProfile& p : profiles) p.sanitize();
    d.profiles_ = std::move(profiles);
    const bool ok = d.readJson(json, std::move(environment), surfaceFormation,
                               ecology, false);
    if (ok) {
        d.initialState_ = d.state_;
        d.checkpoints_.clear();
    }
    return ok;
}
std::size_t WildlifeWorld::memoryBytes() const {
    const Impl& d = *impl_;
    std::size_t bytes = sizeof(*this) + sizeof(Impl);
    bytes += d.state_.animals.capacity() * sizeof(WildlifeAnimal);
    bytes += d.state_.cohorts.capacity() * sizeof(WildlifeCohort);
    bytes += d.state_.groups.capacity() * sizeof(WildlifeGroup);
    bytes += d.state_.carcasses.capacity() * sizeof(WildlifeCarcass);
    bytes += d.state_.routes.capacity() * sizeof(WildlifeMigrationRoute);
    for (const WildlifeMigrationRoute& r : d.state_.routes)
        bytes += r.waypoints.capacity() * sizeof(glm::vec2);
    bytes += d.initialState_.animals.capacity() * sizeof(WildlifeAnimal);
    bytes += d.initialState_.cohorts.capacity() * sizeof(WildlifeCohort);
    for (const WildlifeCheckpoint& cp : d.checkpoints_)
        bytes += cp.serializedState.capacity();
    bytes += d.state_.regionRepresentation.capacity();
    bytes += d.state_.regionLoaded.capacity();
    bytes += d.profiles_.capacity() * sizeof(WildlifeSpeciesProfile);
    for (const WildlifeSpeciesProfile& p : d.profiles_) {
        bytes += p.id.capacity() + p.commonName.capacity() +
                 p.scientificName.capacity() +
                 p.preySpeciesIds.capacity() * sizeof(std::string) +
                 p.predatorSpeciesIds.capacity() * sizeof(std::string);
    }
    bytes += d.regionSpeciesBiomass_.capacity() * sizeof(float);
    bytes += d.regionSpeciesCount_.capacity() * sizeof(float);
    return bytes;
}
