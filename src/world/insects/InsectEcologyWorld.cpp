#include "src/world/insects/InsectEcologyWorld.hpp"

#include "src/world/insects/InsectEnvironmentSample.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <numeric>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/ecology/EcologicalInvertebrateImpact.hpp"
#include "src/world/ecology/EcologicalSample.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/insects/InvertebrateBehavior.hpp"

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDaysPerYear = 365.25f;
// Coarse-step insect locomotion compression: one simulated year advances
// locomotion by this many seconds at species real-world speed.
constexpr float kInsectMotionSecondsPerYear = 120.0f;
constexpr std::size_t kMaxCheckpoints = 12u;
constexpr std::size_t kMaxDisturbances = 64u;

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
    if (x < minV || x > maxV) return 0.0f;
    const float inLow = minV < prefMin
        ? smoothstep(minV, prefMin, x) : 1.0f;
    const float inHigh = prefMax < maxV
        ? 1.0f - smoothstep(prefMax, maxV, x) : 1.0f;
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
                                 0x494E534543543136ull);
    h = hashCombine(h, static_cast<std::uint64_t>(
                          static_cast<std::int64_t>(region)));
    h = hashCombine(h, static_cast<std::uint64_t>(species + 1));
    h = hashCombine(h, static_cast<std::uint64_t>(subsystem + 1));
    h = hashCombine(h, static_cast<std::uint64_t>(attempt + 1));
    return h;
}
float seasonAt(double timeYears) {
    const float phase =
        static_cast<float>(std::fmod(std::max(0.0, timeYears), 1.0));
    // Continuous year [0,1): 0 = winter, 0.25 = spring, 0.5 = summer,
    // 0.75 = autumn. Aligns with flowering/activity season windows.
    return 0.5f - 0.5f * std::cos(2.0f * kPi * phase);
}
float dayPhaseAt(double timeYears) {
    return static_cast<float>(
        std::fmod(std::max(0.0, timeYears) * 365.25, 1.0));
}
bool seasonInWindow(float season, float start, float end) {
    if (end <= start) return false;
    if (start <= end)
        return season >= start && season <= end;
    return season >= start || season <= end;
}
float seasonWindowStrength(float season, float start, float end) {
    if (!seasonInWindow(season, start, end)) return 0.0f;
    const float edge = 0.04f;
    if (start <= end) {
        const float a = smoothstep(start, start + edge, season);
        const float b = 1.0f - smoothstep(end - edge, end, season);
        return clamp01(std::min(a, b));
    }
    const float a = smoothstep(start, start + edge, season);
    const float b = 1.0f - smoothstep(end - edge, end, season);
    return clamp01(std::max(a, b));
}
void setNumber(geojson::Value& obj, const char* key, double value) {
    geojson::Value n;
    n.type = geojson::Value::Type::Number;
    n.number = value;
    documentJsonSetMember(obj, key, std::move(n));
}
void setString(geojson::Value& obj, const char* key,
               const std::string& value) {
    geojson::Value n;
    n.type = geojson::Value::Type::String;
    n.string = value;
    documentJsonSetMember(obj, key, std::move(n));
}
void setNumberArray(geojson::Value& obj, const char* key,
                    const std::vector<float>& values) {
    geojson::Value arr;
    arr.type = geojson::Value::Type::Array;
    arr.array.reserve(values.size());
    for (float v : values) {
        geojson::Value n;
        n.type = geojson::Value::Type::Number;
        n.number = v;
        arr.array.push_back(std::move(n));
    }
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
std::string makeWorldId(std::uint32_t seed, const BoundingBox& bounds,
                        float regionSize, float resolution) {
    std::uint64_t h = splitmix64(static_cast<std::uint64_t>(seed) ^
                                 0x494E534543543136ull);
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
struct PendingImpact {
    float leaf = 0.0f;
    float flower = 0.0f;
    float fruit = 0.0f;
    float root = 0.0f;
    float decomposeLitter = 0.0f;
    float decomposeDeadwood = 0.0f;
    float nutrientMineralized = 0.0f;
    float organicCarbonDeposit = 0.0f;
    float soilDisturbance = 0.0f;
    float mycorrhizalNutrient = 0.0f;
    float plantHealth = 0.0f;
    bool empty() const {
        return leaf <= 0.0f && flower <= 0.0f && fruit <= 0.0f &&
               root <= 0.0f && decomposeLitter <= 0.0f &&
               decomposeDeadwood <= 0.0f && nutrientMineralized <= 0.0f &&
               organicCarbonDeposit <= 0.0f && soilDisturbance <= 0.0f &&
               mycorrhizalNutrient <= 0.0f && plantHealth <= 0.0f;
    }
};
} // namespace

struct InsectEcologyWorld::Impl {
    struct StateData {
        std::vector<InsectIndividual> individuals;
        std::vector<InsectColony> colonies;
        std::vector<InsectPopulation> populations;
        std::vector<SoilBiotaCell> soilCells;
        std::vector<float> soilSpeciesBiomass; // cell-major [cell*sCount+s]
        std::vector<MycorrhizalNetworkNode> networkNodes;
        std::vector<MycorrhizalNetworkEdge> networkEdges;
        std::vector<float> flowerResource; // cell-major [cell*eCount+s]
        std::vector<InsectDisturbanceRecord> disturbances;
        std::vector<std::uint8_t> regionRepresentation;
        std::vector<std::uint8_t> regionLoaded;
        std::uint32_t nextIndividualId = 1u;
        std::uint32_t nextColonyId = 1u;
        std::uint32_t nextPopulationId = 1u;
        std::uint32_t nextNodeId = 1u;
        std::uint32_t nextDisturbanceId = 1u;
        std::uint64_t revision = 0u;
        double timeYears = 0.0;
        int stepsCompleted = 0;
        float flowerTimer = 0.0f;
        float soilTimer = 0.0f;
        float networkTimer = 0.0f;
        std::uint32_t soilCursor = 0u;
        float climateTemperatureOffsetC = 0.0f;
        float climatePrecipitationScale = 1.0f;
        float climateMoistureScale = 1.0f;
        float climateDroughtStress = 0.0f;
        double flowerVisitsTotal = 0.0;
        double pollinationDepositedTotal = 0.0;
        double pollinationSuccessVisits = 0.0;
        double leafConsumedTotal = 0.0;
        double flowerConsumedTotal = 0.0;
        double decompositionTotal = 0.0;
        double mineralizationTotal = 0.0;
        double organicCarbonTotal = 0.0;
        double predationBiomassTotal = 0.0;
        double wildlifeConsumedTotal = 0.0;
        double foodWebTransfers = 0.0;
        std::uint64_t births = 0u;
        std::uint64_t deaths = 0u;
        std::uint64_t colonySwarms = 0u;
        std::uint64_t flowerVisitsCount = 0u;
    };

    InsectEcologyConfig config_;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 64.0f;
    float regionSize_ = 512.0f;
    int cols_ = 1;
    int rows_ = 1;
    int regionCols_ = 1;
    int regionRows_ = 1;
    bool valid_ = false;
    bool initialized_ = false;
    bool paused_ = false;
    bool cancelled_ = false;
    std::string lastError_;
    std::string worldId_;
    double stepYears_ = 1.0 / 24.0;
    std::shared_ptr<const EnvironmentalField> environment_;
    const SurfaceFormationField* surfaceFormation_ = nullptr;
    EcologicalWorld* ecology_ = nullptr;
    std::vector<InvertebrateSpeciesProfile> profiles_;
    std::size_t ecologySpeciesCount_ = 0u;
    std::vector<std::vector<std::uint32_t>> hostPlantIndices_;
    std::vector<std::vector<std::uint32_t>> preyIndices_;
    std::vector<std::vector<std::uint32_t>> pollinatorIndicesByPlant_;
    std::size_t totalFoodWebLinks_ = 0u;
    std::vector<std::uint8_t> soilSpecies_; // 1 if SoilField representation
    std::vector<std::uint8_t> networkSpecies_;

    StateData state_;
    StateData initialState_;
    std::string initialEcologyState_;
    std::vector<InsectCheckpoint> checkpoints_;

    // Derived caches (not authoritative persistent state).
    std::vector<InsectEnvironmentSample> cellEnv_;
    std::vector<std::uint8_t> cellEnvBaseValid_;
    std::vector<float> cellBaseMoisture_;
    std::vector<float> cellPlantBiomass_; // cell-major [cell*eCount+s]
    std::vector<float> cellFlowerPotential_;
    std::vector<float> cellFlowerVisits_;
    std::vector<float> cellPollinationSuccess_;
    std::vector<float> cellPollinationService_;
    std::vector<float> cellHerbivory_;
    std::vector<float> cellDecomposition_;
    std::vector<float> cellPollinatorActivity_;
    std::vector<float> cellPollinatorBiomass_;
    std::vector<float> cellInsectBiomass_;
    std::vector<float> cellColonyCount_;
    std::vector<float> cellSoilActivity_;
    std::vector<float> cellFungalBiomass_;
    std::vector<float> cellOrganicTurnover_;
    std::vector<float> cellMycorrhizalConnectivity_;
    std::vector<float> cellFoodWeb_;
    std::vector<float> cellPlantReproductiveSuccess_;
    std::vector<float> cellPlantReproductiveBase_;
    std::vector<float> cellFlowerAvailability_;
    std::vector<float> cellLitterKg_;
    std::vector<float> cellDeadwoodKg_;
    std::vector<float> cellOrganicCarbonKg_;
    std::vector<float> cellSoilNutrient_;
    std::vector<float> cellSoilDisturbance_;
    std::vector<std::vector<std::uint32_t>> cellIndividuals_;
    std::vector<std::vector<std::uint32_t>> cellPopulations_;
    std::vector<std::vector<std::uint32_t>> cellColonies_;
    std::vector<PendingImpact> pendingImpact_;
    std::vector<float> pendingPollination_;
    std::vector<float> syntheticPollinationService_;
    std::vector<float> cellDecompositionRatePersistent_;
    float envTimer_ = 0.0f;
    bool envDirty_ = true;

    mutable std::map<std::string, std::pair<std::uint64_t, InsectMetrics>>
        metricsCache_;
    mutable std::size_t metricsCacheHits_ = 0u;

    std::size_t cellCount() const {
        return static_cast<std::size_t>(cols_) *
               static_cast<std::size_t>(rows_);
    }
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
        std::size_t count = 0u;
        for (std::size_t s = 0; s < profiles_.size() && s < 32u; ++s)
            if ((config_.enabledSpeciesMask >> s) & 1u) ++count;
        return count;
    }
    std::size_t soilSlot(std::size_t cell, std::size_t s) const {
        return cell * std::max<std::size_t>(1u, speciesCount()) + s;
    }
    std::size_t flowerSlot(std::size_t cell, std::size_t s) const {
        return cell * std::max<std::size_t>(1u, ecologySpeciesCount_) + s;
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
    glm::vec2 regionCenter(int regionIndexValue) const {
        const int col = regionIndexValue % std::max(1, regionCols_);
        const int row = regionIndexValue / std::max(1, regionCols_);
        const glm::vec3 mn = bounds_.getMin();
        return glm::vec2(
            mn.x + (static_cast<float>(col) + 0.5f) * regionSize_,
            mn.z + (static_cast<float>(row) + 0.5f) * regionSize_);
    }
    bool cellCoords(float x, float z, int& col, int& row) const {
        // Geometry is configured before valid_/initialized_ are raised during
        // initialization/deserialization, so only grid/bounds validity applies.
        if (cols_ < 1 || rows_ < 1 || !std::isfinite(x) ||
            !std::isfinite(z))
            return false;
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float cx = std::clamp(x, mn.x, mx.x - 1.0e-3f);
        const float cz = std::clamp(z, mn.z, mx.z - 1.0e-3f);
        col = std::clamp(static_cast<int>(
            std::floor((cx - mn.x) / step_)), 0, cols_ - 1);
        row = std::clamp(static_cast<int>(
            std::floor((cz - mn.z) / step_)), 0, rows_ - 1);
        return true;
    }
    std::size_t cellIndex(float x, float z) const {
        int col = 0, row = 0;
        if (!cellCoords(x, z, col, row)) return 0u;
        return static_cast<std::size_t>(row) * cols_ + col;
    }
    glm::vec2 cellCenter(int col, int row) const {
        const glm::vec3 mn = bounds_.getMin();
        return glm::vec2(mn.x + (static_cast<float>(col) + 0.5f) * step_,
                         mn.z + (static_cast<float>(row) + 0.5f) * step_);
    }
    float cellAreaKm2() const {
        return (step_ * step_) / 1.0e6f;
    }
    float worldAreaKm2() const {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        return std::max(1.0e-5f,
            (mx.x - mn.x) * (mx.z - mn.z) / 1.0e6f);
    }
    float regionAreaKm2() const {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float w = std::max(1.0f, mx.x - mn.x) /
                        std::max(1, regionCols_);
        const float d = std::max(1.0f, mx.z - mn.z) /
                        std::max(1, regionRows_);
        return w * d / 1.0e6f;
    }
    bool speciesEnabledAt(std::size_t s) const { return speciesEnabled(s); }

    void resolveRelationships();
    void rebuildDerived();
    void resetCellCaches();
    void refreshCellEnvironments();
    void refreshFlowersAndPlants();
    void rebuildCellIndex();
    bool sampleEnvironment(float x, float z, InsectEnvironmentSample& out) const;
    bool sampleStaticEnvironment(float x, float z,
                                 InsectEnvironmentSample& out) const;
    float activityFactor(const InvertebrateSpeciesProfile& p,
                         const InsectEnvironmentSample& env) const;
    float habitatSuitability(const InvertebrateSpeciesProfile& p,
                             const InsectEnvironmentSample& env) const;
    void queuePollination(std::size_t cell, std::size_t plantSpecies,
                          float amount);
    void queueImpact(std::size_t cell, const PendingImpact& impact);
    void flushPendingImpacts();
    void spawnInitialPopulation();
    void applyRepresentationTransitions();
    bool convertRegion(int regionIndexValue,
                       InvertebrateRepresentation desired);
    void rebuildCellIndexImpl();
    void updateIndividuals(float dt);
    void updateColonies(float dt);
    void updatePopulations(float dt);
    void updateSoil(float dt, float elapsed);
    void updateNetwork(float dt, float elapsed);
    void updateFlowersConsumption(float dt);
    void moveIndividual(InsectIndividual& ind,
                        const InvertebrateSpeciesProfile& p,
                        glm::vec2 target, float speed, float dt,
                        InsectEnvironmentSample& env, bool& moved);
    bool chooseFlowerTarget(float x, float z, float radius,
                            const InvertebrateSpeciesProfile& p,
                            const std::vector<std::uint32_t>& compatible,
                            std::size_t& outCell, std::size_t& outPlant,
                            glm::vec2& outPos) const;
    bool chooseHostPlantTarget(float x, float z, float radius,
                               const std::vector<std::uint32_t>& hosts,
                               std::size_t& outCell, glm::vec2& outPos) const;
    bool chooseDecomposerTarget(float x, float z, float radius,
                                std::size_t& outCell,
                                glm::vec2& outPos) const;
    bool choosePreyTarget(const InsectIndividual& ind,
                          const InvertebrateSpeciesProfile& p,
                          float& outDist, std::size_t& outKind,
                          std::size_t& outIndex) const;
    bool findNearbyPrey(const InsectIndividual& ind,
                        const InvertebrateSpeciesProfile& p,
                        float radius, std::size_t& outKind,
                        std::size_t& outIndex, float& outDist) const;
    void visitFlower(InsectIndividual& ind,
                     const InvertebrateSpeciesProfile& p,
                     std::size_t cell, std::size_t plantSpecies,
                     const InsectEnvironmentSample& env, float activity);
    void feedIndividual(InsectIndividual& ind,
                        const InvertebrateSpeciesProfile& p,
                        std::size_t cell, float dt,
                        const InsectEnvironmentSample& env);
    void killIndividual(std::size_t index, const char* cause);
    bool runStepImpl(int stepNumber);
    InsectMetrics computeMetricsImpl() const;
    bool writeJson(std::string& out) const;
    bool readJson(const std::string& json,
                  std::shared_ptr<const EnvironmentalField> environment,
                  const SurfaceFormationField* surfaceFormation,
                  EcologicalWorld* ecology, bool keepCheckpoints);
};

// ── Relationship resolution and environment queries ───────────────────────
void InsectEcologyWorld::Impl::resolveRelationships() {
    const std::size_t sCount = profiles_.size();
    hostPlantIndices_.assign(sCount, {});
    preyIndices_.assign(sCount, {});
    soilSpecies_.assign(sCount, 0u);
    networkSpecies_.assign(sCount, 0u);
    totalFoodWebLinks_ = 0u;
    ecologySpeciesCount_ = (ecology_ && ecology_->valid())
        ? ecology_->profiles().size() : 0u;
    pollinatorIndicesByPlant_.assign(ecologySpeciesCount_, {});

    for (std::size_t s = 0; s < sCount; ++s) {
        const InvertebrateSpeciesProfile& p = profiles_[s];
        if (p.representation == InvertebrateRepresentation::SoilField)
            soilSpecies_[s] = 1u;
        if (p.representation == InvertebrateRepresentation::FungalNetwork)
            networkSpecies_[s] = 1u;
        if (ecologySpeciesCount_ > 0u) {
            const auto& ep = ecology_->profiles();
            for (const std::string& id : p.hostPlantSpeciesIds) {
                for (std::size_t e = 0; e < ep.size(); ++e) {
                    if (ep[e].id != id) continue;
                    if (std::find(hostPlantIndices_[s].begin(),
                                  hostPlantIndices_[s].end(),
                                  static_cast<std::uint32_t>(e)) ==
                        hostPlantIndices_[s].end()) {
                        hostPlantIndices_[s].push_back(
                            static_cast<std::uint32_t>(e));
                    }
                    break;
                }
            }
            // Robust fallback for custom profiles that omit explicit hosts:
            // pollinators use flowering insect/mixed plants, herbivores use
            // all plant species, mycorrhiza uses all non-ground plants.
            if (hostPlantIndices_[s].empty()) {
                for (std::size_t e = 0; e < ep.size(); ++e) {
                    const EcosystemSpeciesProfile& plant = ep[e];
                    if (p.isPollinator() && plant.hasFlowers() &&
                        (plant.pollinationStrategy ==
                             EcosystemPollinationStrategy::InsectPollinated ||
                         plant.pollinationStrategy ==
                             EcosystemPollinationStrategy::Mixed)) {
                        hostPlantIndices_[s].push_back(
                            static_cast<std::uint32_t>(e));
                    } else if (p.isHerbivore() && plant.hasFlowers()) {
                        hostPlantIndices_[s].push_back(
                            static_cast<std::uint32_t>(e));
                    } else if (p.representation ==
                                   InvertebrateRepresentation::FungalNetwork &&
                               plant.vegetationLayer != VegetationLayer::Grass) {
                        hostPlantIndices_[s].push_back(
                            static_cast<std::uint32_t>(e));
                    }
                }
            }
            if (p.isPollinator()) {
                for (std::uint32_t e : hostPlantIndices_[s]) {
                    if (e < pollinatorIndicesByPlant_.size() &&
                        ep[e].hasFlowers()) {
                        auto& list = pollinatorIndicesByPlant_[e];
                        if (std::find(list.begin(), list.end(),
                                      static_cast<std::uint32_t>(s)) ==
                            list.end())
                            list.push_back(static_cast<std::uint32_t>(s));
                    }
                }
            }
        }
        for (const std::string& id : p.preySpeciesIds) {
            for (std::size_t t = 0; t < sCount; ++t) {
                if (profiles_[t].id == id) {
                    preyIndices_[s].push_back(static_cast<std::uint32_t>(t));
                    break;
                }
            }
        }
        // Predators with no explicit prey list fall back to herbivorous and
        // decomposer insects (interpretable generalist predation).
        if (preyIndices_[s].empty() && p.isPredator()) {
            for (std::size_t t = 0; t < sCount; ++t) {
                if (t == s || (!profiles_[t].isHerbivore() &&
                               !profiles_[t].isDecomposer()))
                    continue;
                if (profiles_[t].representation ==
                    InvertebrateRepresentation::SoilField)
                    continue;
                preyIndices_[s].push_back(static_cast<std::uint32_t>(t));
            }
        }
        totalFoodWebLinks_ += hostPlantIndices_[s].size() +
                              preyIndices_[s].size() +
                              p.consumedByWildlifeSpeciesIds.size();
    }
}

bool InsectEcologyWorld::Impl::sampleEnvironment(
    float x, float z, InsectEnvironmentSample& out) const {
    out = InsectEnvironmentSample{};
    if (!environment_ || !environment_->valid() || !std::isfinite(x) ||
        !std::isfinite(z))
        return false;
    EnvironmentProperty mask = EnvironmentProperty::Elevation |
        EnvironmentProperty::Slope | EnvironmentProperty::Orientation |
        EnvironmentProperty::Moisture | EnvironmentProperty::SoilDepth |
        EnvironmentProperty::WaterProximity |
        EnvironmentProperty::HydrologyMoisture |
        EnvironmentProperty::FloodWetland |
        EnvironmentProperty::Temperature |
        EnvironmentProperty::Precipitation |
        EnvironmentProperty::ClimateMoisture | EnvironmentProperty::Wind |
        EnvironmentProperty::SolarExposure | EnvironmentProperty::Snow;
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
    const float season = seasonAt(state_.timeYears);
    out.season = season;
    out.dayPhase = dayPhaseAt(state_.timeYears);
    const float tempOffset = config_.climateTemperatureOffsetC +
                             state_.climateTemperatureOffsetC;
    const float precipScale = config_.climatePrecipitationScale *
                              state_.climatePrecipitationScale;
    const float moistureScale = config_.climateMoistureScale *
                                state_.climateMoistureScale;
    const auto& climateField = environment_->climateField();
    if (climateField && climateField->valid()) {
        ClimateQueryState query = climateField->queryFromConfig();
        // Map continuous year season (0=winter,0.25=spring,0.5=summer,
        // 0.75=autumn) to ClimateField season positions (0=spring..3=winter).
        query.seasonPosition = season * 4.0f - 1.0f;
        query.temperatureOffsetC = tempOffset;
        query.precipitationIntensity = precipScale;
        ClimateSample cs;
        if (climateField->sample(x, z, query, cs) && cs.valid) {
            out.climateAvailable = true;
            out.temperatureC = cs.temperatureC;
            out.precipitationMmPerYear = std::max(
                0.0f, cs.precipitationMmPerYear * precipScale);
            out.windExposure = clamp01(cs.windExposure);
            out.snowCoverage = clamp01(cs.snowCoverage);
            out.moisture = clamp01(0.55f * out.moisture +
                                   0.45f * cs.soilMoisture);
        }
    } else if (s.climateAvailable) {
        out.climateAvailable = true;
        out.temperatureC = s.climate.temperatureC + tempOffset;
        out.precipitationMmPerYear = std::max(
            0.0f, s.climate.precipitationMmPerYear * precipScale);
        out.windExposure = clamp01(s.climate.windExposure);
        out.snowCoverage = clamp01(s.climate.snowCoverage);
        out.moisture = clamp01(0.55f * out.moisture +
                               0.45f * s.climate.soilMoisture);
    } else {
        out.temperatureC += tempOffset + (season - 0.5f) * 12.0f;
        out.precipitationMmPerYear *= precipScale;
    }
    out.moisture = clamp01(out.moisture * moistureScale);
    out.moisture = clamp01(out.moisture * (1.0f - 0.55f *
                                           state_.climateDroughtStress));
    if (s.hydrologyAvailable) {
        out.waterProximity = clamp01(s.hydrology.waterProximity);
        out.wetland = clamp01(s.hydrology.wetlandSuitability);
        out.floodSusceptibility = clamp01(s.hydrology.floodSusceptibility);
        out.moisture = clamp01(std::max(
            out.moisture, 0.5f * out.moisture +
                              0.5f * clamp01(s.hydrology.hydrologyMoisture)));
    } else {
        const float above = std::max(0.0f, out.elevationMeters - waterLevel_);
        out.waterProximity = clamp01(std::exp(-above / 45.0f));
        out.wetland = clamp01((out.moisture - 0.55f) * 2.0f);
    }
    const float slopeF = 1.0f - smoothstep(0.35f, 1.2f, out.slope);
    const float waterF = clamp01(0.45f + 0.35f * out.waterProximity +
                                 0.20f * out.wetland);
    out.habitatSuitability = clamp01(0.35f + 0.25f * slopeF +
        0.20f * out.moisture + 0.20f * waterF - 0.25f * out.snowCoverage);
    out.floweringPotential = 0.0f;
    if (ecology_ && ecology_->valid()) {
        const auto& ep = ecology_->profiles();
        float flowerSum = 0.0f;
        for (std::size_t e = 0; e < ep.size(); ++e) {
            if (!ep[e].hasFlowers()) continue;
            const float biomass = std::max(
                0.0f, ecology_->speciesBiomassAt(x, z, e));
            if (!(biomass > 0.01f)) continue;
            const float window = seasonWindowStrength(
                season, ep[e].floweringSeasonStart,
                ep[e].floweringSeasonEnd);
            flowerSum += window * ep[e].flowerAttractiveness *
                         std::min(1.0f, biomass / 1.5f);
        }
        out.floweringPotential = clamp01(flowerSum);
        EcologicalSample es;
        if (ecology_->sample(x, z, es) && es.valid) {
            out.ecologyAvailable = true;
            const float cover = clamp01(
                (es.grassBiomassKg + es.groundCoverBiomassKg +
                 0.5f * es.shrubBiomassKg) / 3.0f);
            out.habitatSuitability = clamp01(
                0.45f * out.habitatSuitability + 0.35f * cover +
                0.20f * clamp01(es.meanHealth));
        }
    }
    return true;
}

float InsectEcologyWorld::Impl::activityFactor(
    const InvertebrateSpeciesProfile& p,
    const InsectEnvironmentSample& env) const {
    if (!env.valid) return 0.0f;
    const float temp = rangeResponse(
        env.temperatureC, p.minActivityTemperatureC,
        p.preferredMinTemperatureC, p.preferredMaxTemperatureC,
        p.maxActivityTemperatureC);
    const float wetLow = smoothstep(0.0f, std::max(0.05f,
        p.preferredMoistureMin), env.moisture);
    const float wetHigh = 1.0f - smoothstep(p.preferredMoistureMax, 1.0f,
                                            env.moisture);
    const float drought = (env.moisture < p.preferredMoistureMin)
        ? clamp01(1.0f - (p.preferredMoistureMin - env.moisture) /
                           std::max(0.05f, 1.0f - p.droughtTolerance))
        : 1.0f;
    const float moisture = clamp01(std::min(wetLow, wetHigh) * drought);
    const float wind = 1.0f - smoothstep(p.maxWindExposure, 1.0f,
                                         env.windExposure);
    const float precipNorm = clamp01((env.precipitationMmPerYear - 200.0f) /
                                     2000.0f);
    const float precip = 1.0f - smoothstep(p.maxPrecipitation, 1.0f,
                                           precipNorm);
    const float snow = 1.0f - clamp01(env.snowCoverage *
                                      (1.0f - p.snowTolerance) * 0.95f);
    const float season = seasonWindowStrength(
        env.season, p.activitySeasonStart, p.activitySeasonEnd);
    float day = 1.0f;
    switch (p.activityPattern) {
        case InvertebrateActivityPattern::Diurnal:
            day = rangeResponse(env.dayPhase, 0.16f, 0.28f, 0.72f, 0.86f);
            break;
        case InvertebrateActivityPattern::Nocturnal:
            day = 1.0f - rangeResponse(env.dayPhase, 0.14f, 0.26f, 0.74f,
                                       0.88f);
            break;
        case InvertebrateActivityPattern::Crepuscular: {
            const float dawn = 1.0f - smoothstep(0.05f, 0.26f,
                std::abs(env.dayPhase - 0.20f));
            const float dusk = 1.0f - smoothstep(0.05f, 0.26f,
                std::abs(env.dayPhase - 0.80f));
            day = clamp01(std::max(dawn, dusk) * 1.15f);
            break;
        }
        case InvertebrateActivityPattern::Cathemeral:
        default: day = 1.0f; break;
    }
    float base = clamp01(temp * moisture * wind * precip * snow * season *
                         (0.10f + 0.90f * day));
    if (config_.climateResponse != 1.0f && config_.climateResponse > 0.0f)
        base = clamp01(std::pow(base, config_.climateResponse));
    if (config_.climateResponse <= 0.0f) base = 0.6f;
    return base;
}

float InsectEcologyWorld::Impl::habitatSuitability(
    const InvertebrateSpeciesProfile& p,
    const InsectEnvironmentSample& env) const {
    if (!env.valid) return 0.0f;
    const float temp = rangeResponse(
        env.temperatureC, p.minActivityTemperatureC,
        p.preferredMinTemperatureC, p.preferredMaxTemperatureC,
        p.maxActivityTemperatureC);
    const float moisture = rangeResponse(
        env.moisture, 0.0f, p.preferredMoistureMin, p.preferredMoistureMax,
        1.0f);
    const float wind = 1.0f - smoothstep(p.maxWindExposure, 1.0f,
                                         env.windExposure);
    const float slope = 1.0f - smoothstep(0.45f, 1.25f, env.slope);
    const float snow = 1.0f - clamp01(env.snowCoverage * 0.55f);
    const float water = clamp01(0.55f + 0.25f * env.waterProximity +
                                0.20f * env.wetland);
    const float season = seasonWindowStrength(
        env.season, p.activitySeasonStart, p.activitySeasonEnd);
    const float factors[7] = {temp, moisture, wind, slope, snow, water,
                              season};
    double product = 1.0;
    for (float f : factors) product *= std::max(0.0f, f);
    if (product <= 0.0) return 0.0f;
    return clamp01(static_cast<float>(std::pow(product, 1.0 / 7.0)));
}

void InsectEcologyWorld::Impl::resetCellCaches() {
    const std::size_t cells = cellCount();
    const std::size_t sCount = speciesCount();
    const std::size_t eCount = std::max<std::size_t>(1u, ecologySpeciesCount_);
    const std::size_t plantSlots = cells * std::max<std::size_t>(
        1u, ecologySpeciesCount_);
    if (cellPlantBiomass_.size() != plantSlots)
        cellPlantBiomass_.assign(plantSlots, 0.0f);
    cellFlowerPotential_.assign(cells * eCount, 0.0f);
    if (cellFlowerVisits_.size() != cells)
        cellFlowerVisits_.assign(cells, 0.0f);
    cellPollinationSuccess_.assign(cells, 0.0f);
    cellPollinationService_.assign(cells, 0.0f);
    cellHerbivory_.assign(cells, 0.0f);
    cellDecomposition_.assign(cells, 0.0f);
    cellPollinatorActivity_.assign(cells, 0.0f);
    cellPollinatorBiomass_.assign(cells, 0.0f);
    cellInsectBiomass_.assign(cells, 0.0f);
    cellColonyCount_.assign(cells, 0.0f);
    cellSoilActivity_.assign(cells, 0.0f);
    cellFungalBiomass_.assign(cells, 0.0f);
    cellOrganicTurnover_.assign(cells, 0.0f);
    cellMycorrhizalConnectivity_.assign(cells, 0.0f);
    cellFoodWeb_.assign(cells, 0.0f);
    cellPlantReproductiveSuccess_.assign(cells, 0.0f);
    cellFlowerAvailability_.assign(cells, 0.0f);
    if (cellPlantReproductiveBase_.size() != cells)
        cellPlantReproductiveBase_.assign(cells, 0.0f);
    if (cellLitterKg_.size() != cells) cellLitterKg_.assign(cells, 0.0f);
    if (cellDeadwoodKg_.size() != cells) cellDeadwoodKg_.assign(cells, 0.0f);
    if (cellOrganicCarbonKg_.size() != cells)
        cellOrganicCarbonKg_.assign(cells, 0.0f);
    if (cellSoilNutrient_.size() != cells) cellSoilNutrient_.assign(cells, 0.0f);
    if (cellSoilDisturbance_.size() != cells)
        cellSoilDisturbance_.assign(cells, 0.0f);
    cellIndividuals_.assign(cells, {});
    cellPopulations_.assign(cells, {});
    cellColonies_.assign(cells, {});
    pendingImpact_.assign(cells, PendingImpact{});
    pendingPollination_.assign(cells * eCount, 0.0f);
    (void)sCount;
}

void InsectEcologyWorld::Impl::refreshCellEnvironments() {
    const std::size_t cells = cellCount();
    if (cellEnv_.size() != cells) cellEnv_.assign(cells, {});
    if (cellEnvBaseValid_.size() != cells) cellEnvBaseValid_.assign(cells, 0u);
    if (cellBaseMoisture_.size() != cells) cellBaseMoisture_.assign(cells, 0.5f);
    const auto& climateField = environment_ ? environment_->climateField()
                                            : nullptr;
    const bool hasClimate = climateField && climateField->valid();
    const float season = seasonAt(state_.timeYears);
    const float dayPhase = dayPhaseAt(state_.timeYears);
    const float tempOffset = config_.climateTemperatureOffsetC +
                             state_.climateTemperatureOffsetC;
    const float precipScale = config_.climatePrecipitationScale *
                              state_.climatePrecipitationScale;
    const float moistureScale = config_.climateMoistureScale *
                                state_.climateMoistureScale;
    ClimateQueryState query;
    if (hasClimate) {
        query = climateField->queryFromConfig();
        // Map continuous year season (0=winter,0.25=spring,0.5=summer,
        // 0.75=autumn) to ClimateField positions (0=spring..3=winter).
        query.seasonPosition = season * 4.0f - 1.0f;
        query.temperatureOffsetC = tempOffset;
        query.precipitationIntensity = precipScale;
    }
    for (std::size_t c = 0; c < cells; ++c) {
        const int col = static_cast<int>(c) % cols_;
        const int row = static_cast<int>(c) / cols_;
        const glm::vec2 center = cellCenter(col, row);
        if (!cellEnvBaseValid_[c]) {
            InsectEnvironmentSample base;
            if (sampleStaticEnvironment(center.x, center.y, base)) {
                cellBaseMoisture_[c] = clamp01(base.moisture);
                cellEnv_[c] = base;
            } else {
                cellBaseMoisture_[c] = 0.5f;
                cellEnv_[c] = InsectEnvironmentSample{};
            }
            cellEnvBaseValid_[c] = 1u;
        }
        InsectEnvironmentSample& env = cellEnv_[c];
        if (!env.valid) continue;
        env.season = season;
        env.dayPhase = dayPhase;
        env.climateAvailable = false;
        env.temperatureC = 12.0f - std::max(
            0.0f, env.elevationMeters - waterLevel_) * 0.0065f;
        env.precipitationMmPerYear = 800.0f;
        env.windExposure = 0.3f;
        env.snowCoverage = 0.0f;
        const float baseMoisture = cellBaseMoisture_[c];
        if (hasClimate) {
            ClimateSample cs;
            if (climateField->sample(center.x, center.y, query, cs) &&
                cs.valid) {
                env.climateAvailable = true;
                env.temperatureC = cs.temperatureC;
                env.precipitationMmPerYear = std::max(
                    0.0f, cs.precipitationMmPerYear * precipScale);
                env.windExposure = clamp01(cs.windExposure);
                env.snowCoverage = clamp01(cs.snowCoverage);
                env.moisture = clamp01(0.55f * baseMoisture +
                                       0.45f * cs.soilMoisture);
            }
        } else {
            env.temperatureC += tempOffset + (season - 0.5f) * 12.0f;
            env.precipitationMmPerYear *= precipScale;
            env.moisture = baseMoisture;
        }
        env.moisture = clamp01(env.moisture * moistureScale);
        env.moisture = clamp01(env.moisture * (1.0f - 0.55f *
                                               state_.climateDroughtStress));
        const float slopeF = 1.0f - smoothstep(0.35f, 1.2f, env.slope);
        const float waterF = clamp01(0.45f + 0.35f * env.waterProximity +
                                     0.20f * env.wetland);
        env.habitatSuitability = clamp01(
            0.35f + 0.25f * slopeF + 0.20f * env.moisture +
            0.20f * waterF - 0.25f * env.snowCoverage);
        env.floweringPotential = 0.0f;
        env.ecologyAvailable = false;
    }
    envDirty_ = false;
}

bool InsectEcologyWorld::Impl::sampleStaticEnvironment(
    float x, float z, InsectEnvironmentSample& out) const {
    out = InsectEnvironmentSample{};
    if (!environment_ || !environment_->valid() || !std::isfinite(x) ||
        !std::isfinite(z))
        return false;
    const bool hasClimate = environment_->climateField() &&
                            environment_->climateField()->valid();
    EnvironmentProperty mask = EnvironmentProperty::Elevation |
        EnvironmentProperty::Slope | EnvironmentProperty::Orientation |
        EnvironmentProperty::WaterProximity |
        EnvironmentProperty::HydrologyMoisture |
        EnvironmentProperty::FloodWetland;
    if (!hasClimate) mask = mask | EnvironmentProperty::Moisture;
    EnvironmentFieldSample s;
    if (!environment_->sample(x, z, mask, s)) return false;
    out.valid = true;
    out.elevationMeters = finiteOr(s.elevationMeters, waterLevel_);
    out.normal = s.normal;
    if (glm::length(out.normal) < 1.0e-5f) out.normal = glm::vec3(0, 1, 0);
    out.normal = glm::normalize(out.normal);
    out.slope = std::max(0.0f, finiteOr(s.slope, 0.0f));
    out.moisture = hasClimate ? 0.5f : clamp01(s.moisture);
    if (s.hydrologyAvailable) {
        out.waterProximity = clamp01(s.hydrology.waterProximity);
        out.wetland = clamp01(s.hydrology.wetlandSuitability);
        out.floodSusceptibility = clamp01(s.hydrology.floodSusceptibility);
        out.moisture = clamp01(std::max(
            out.moisture, 0.5f * out.moisture +
                              0.5f * clamp01(s.hydrology.hydrologyMoisture)));
    } else {
        const float above = std::max(0.0f, out.elevationMeters - waterLevel_);
        out.waterProximity = clamp01(std::exp(-above / 45.0f));
        out.wetland = clamp01((out.moisture - 0.55f) * 2.0f);
    }
    return true;
}

void InsectEcologyWorld::Impl::refreshFlowersAndPlants() {
    const std::size_t cells = cellCount();
    const std::size_t eCount = ecologySpeciesCount_;
    const std::size_t slotsPerCell = std::max<std::size_t>(1u, eCount);
    if (state_.flowerResource.size() != cells * slotsPerCell)
        state_.flowerResource.resize(cells * slotsPerCell, 0.0f);
    if (cellPlantBiomass_.size() != cells * eCount)
        cellPlantBiomass_.assign(cells * eCount, 0.0f);
    if (cellFlowerPotential_.size() != cells * slotsPerCell)
        cellFlowerPotential_.assign(cells * slotsPerCell, 0.0f);
    if (syntheticPollinationService_.size() != cells)
        syntheticPollinationService_.assign(cells, 0.0f);
    if (cellDecompositionRatePersistent_.size() != cells)
        cellDecompositionRatePersistent_.assign(cells, 0.0f);
    if (cellEnv_.size() != cells) refreshCellEnvironments();
    const float season = seasonAt(state_.timeYears);
    if (cellPlantReproductiveBase_.size() != cells)
        cellPlantReproductiveBase_.assign(cells, 0.0f);
    if (cellLitterKg_.size() != cells) cellLitterKg_.assign(cells, 0.0f);
    if (cellDeadwoodKg_.size() != cells) cellDeadwoodKg_.assign(cells, 0.0f);
    if (cellOrganicCarbonKg_.size() != cells)
        cellOrganicCarbonKg_.assign(cells, 0.0f);
    if (cellSoilNutrient_.size() != cells) cellSoilNutrient_.assign(cells, 0.0f);
    if (cellSoilDisturbance_.size() != cells)
        cellSoilDisturbance_.assign(cells, 0.0f);
    for (std::size_t c = 0; c < cells; ++c) {
        const InsectEnvironmentSample& env = cellEnv_[c];
        const glm::vec2 center = cellCenter(
            static_cast<int>(c) % cols_, static_cast<int>(c) / cols_);
        if (eCount > 0u && ecology_ && ecology_->valid()) {
            const auto& ep = ecology_->profiles();
            for (std::size_t e = 0; e < eCount && e < ep.size(); ++e) {
                const float biomass = std::max(0.0f,
                    ecology_->speciesBiomassAt(center.x, center.y, e));
                cellPlantBiomass_[c * eCount + e] = biomass;
                float potential = 0.0f;
                if (ep[e].hasFlowers() && biomass > 0.01f) {
                    const float window = seasonWindowStrength(
                        season, ep[e].floweringSeasonStart,
                        ep[e].floweringSeasonEnd);
                    const float climateF = rangeResponse(
                        env.temperatureC, 0.0f, 10.0f, 32.0f, 44.0f) *
                        rangeResponse(env.moisture, 0.0f, 0.20f, 0.85f, 1.0f);
                    potential = clamp01(window * ep[e].flowerAttractiveness *
                        std::min(1.0f, biomass / 1.5f) *
                        (0.35f + 0.65f * climateF) *
                        (0.6f + 0.4f * env.habitatSuitability));
                }
                cellFlowerPotential_[c * eCount + e] = potential;
            }
            EcologicalSample es;
            if (ecology_->sample(center.x, center.y, es) && es.valid) {
                cellLitterKg_[c] = std::max(0.0f, es.litterKg);
                cellDeadwoodKg_[c] = std::max(0.0f, es.deadwoodKg);
                cellOrganicCarbonKg_[c] = std::max(
                    0.0f, es.soilOrganicCarbonKg);
                cellSoilNutrient_[c] = clamp01(es.soilNutrient);
                cellSoilDisturbance_[c] = clamp01(es.soilDisturbance);
                cellPlantReproductiveBase_[c] = clamp01(
                    0.35f * clamp01(es.meanHealth) +
                    0.25f * clamp01(es.seedBank / 2.0f) +
                    0.20f * clamp01(es.regenerationDensity / 2.0f) +
                    0.20f * clamp01(es.pollinationService));
            } else {
                cellPlantReproductiveBase_[c] = 0.5f;
            }
        } else {
            const float seasonF = 0.35f + 0.65f * season;
            const float potential = clamp01(0.25f + 0.65f * seasonF *
                env.habitatSuitability * (0.5f + 0.5f * env.moisture));
            cellFlowerPotential_[c] = potential;
            cellPlantReproductiveBase_[c] = clamp01(
                0.4f + 0.2f * env.habitatSuitability);
        }
    }
}

void InsectEcologyWorld::Impl::queuePollination(std::size_t cell,
                                                std::size_t plantSpecies,
                                                float amount) {
    if (cell >= cellCount() || !(amount > 0.0f) || !std::isfinite(amount))
        return;
    const std::size_t slotsPerCell = std::max<std::size_t>(1u,
                                                           ecologySpeciesCount_);
    if (ecologySpeciesCount_ > 0u) {
        const std::size_t slot = cell * slotsPerCell +
            std::min(plantSpecies, ecologySpeciesCount_ - 1u);
        if (slot < pendingPollination_.size())
            pendingPollination_[slot] = clamp01(pendingPollination_[slot] +
                                                amount);
    } else if (cell < syntheticPollinationService_.size()) {
        syntheticPollinationService_[cell] = clamp01(
            syntheticPollinationService_[cell] + amount);
    }
}

void InsectEcologyWorld::Impl::queueImpact(std::size_t cell,
                                           const PendingImpact& impact) {
    if (cell >= pendingImpact_.size() || impact.empty()) return;
    PendingImpact& dst = pendingImpact_[cell];
    dst.leaf += impact.leaf;
    dst.flower += impact.flower;
    dst.fruit += impact.fruit;
    dst.root += impact.root;
    dst.decomposeLitter += impact.decomposeLitter;
    dst.decomposeDeadwood += impact.decomposeDeadwood;
    dst.nutrientMineralized += impact.nutrientMineralized;
    dst.organicCarbonDeposit += impact.organicCarbonDeposit;
    dst.soilDisturbance += impact.soilDisturbance;
    dst.mycorrhizalNutrient += impact.mycorrhizalNutrient;
    dst.plantHealth += impact.plantHealth;
}

void InsectEcologyWorld::Impl::flushPendingImpacts() {
    if (pendingImpact_.size() != cellCount()) return;
    const std::size_t cells = cellCount();
    if (ecology_ && ecology_->valid()) {
        for (std::size_t c = 0; c < cells; ++c) {
            const PendingImpact& p = pendingImpact_[c];
            if (p.empty()) continue;
            const glm::vec2 center = cellCenter(
                static_cast<int>(c) % cols_, static_cast<int>(c) / cols_);
            if (p.leaf > 0.0f || p.flower > 0.0f || p.fruit > 0.0f ||
                p.root > 0.0f) {
                EcologicalInvertebrateImpact herb;
                herb.leafDemandKg = p.leaf;
                herb.flowerDemandKg = p.flower;
                herb.fruitDemandKg = p.fruit;
                herb.rootDamage = p.root;
                const float consumed = ecology_->applyInvertebrateImpact(
                    center.x, center.y, herb);
                state_.leafConsumedTotal += consumed * 0.85;
                state_.flowerConsumedTotal += consumed * 0.15;
            }
            if (p.decomposeLitter > 0.0f || p.decomposeDeadwood > 0.0f ||
                p.nutrientMineralized > 0.0f ||
                p.organicCarbonDeposit > 0.0f ||
                p.soilDisturbance > 0.0f) {
                EcologicalInvertebrateImpact dec;
                dec.decomposeLitterKg = p.decomposeLitter;
                dec.decomposeDeadwoodKg = p.decomposeDeadwood;
                dec.nutrientMineralizedKg = p.nutrientMineralized;
                dec.organicCarbonDepositKg = p.organicCarbonDeposit;
                dec.soilDisturbance = p.soilDisturbance;
                const float decomposed = ecology_->applyInvertebrateImpact(
                    center.x, center.y, dec);
                state_.decompositionTotal += decomposed;
                state_.mineralizationTotal +=
                    decomposed * 0.075f + p.nutrientMineralized;
                state_.organicCarbonTotal +=
                    decomposed * 0.22f + p.organicCarbonDeposit;
            }
            if (p.mycorrhizalNutrient > 0.0f || p.plantHealth > 0.0f) {
                EcologicalInvertebrateImpact myc;
                myc.mycorrhizalNutrientBoost = p.mycorrhizalNutrient;
                myc.plantHealthBoost = p.plantHealth;
                (void)ecology_->applyInvertebrateImpact(center.x, center.y,
                                                        myc);
            }
        }
        const std::size_t slotsPerCell = std::max<std::size_t>(
            1u, ecologySpeciesCount_);
        for (std::size_t slot = 0; slot < pendingPollination_.size();
             ++slot) {
            const float amount = pendingPollination_[slot];
            if (!(amount > 0.0f)) continue;
            const std::size_t cell = slot / slotsPerCell;
            const std::size_t plant = slot % slotsPerCell;
            if (cell >= cells || plant >= ecologySpeciesCount_) continue;
            const glm::vec2 center = cellCenter(
                static_cast<int>(cell) % cols_,
                static_cast<int>(cell) / cols_);
            const float applied = ecology_->applyPollinationService(
                center.x, center.y, plant, amount);
            state_.pollinationDepositedTotal += applied;
        }
    } else {
        // No coupled plant ecology: still track soil decomposition demands as
        // activity indicators without inventing plant biomass removal.
        for (std::size_t c = 0; c < cells; ++c) {
            const PendingImpact& p = pendingImpact_[c];
            state_.decompositionTotal += p.decomposeLitter +
                                         p.decomposeDeadwood;
            state_.mineralizationTotal += p.nutrientMineralized;
            state_.organicCarbonTotal += p.organicCarbonDeposit;
            state_.leafConsumedTotal += p.leaf;
            state_.flowerConsumedTotal += p.flower + p.fruit;
        }
    }
    pendingImpact_.assign(cells, PendingImpact{});
    pendingPollination_.assign(cells * std::max<std::size_t>(
        1u, ecologySpeciesCount_), 0.0f);
}

void InsectEcologyWorld::Impl::rebuildCellIndexImpl() {
    const std::size_t cells = cellCount();
    cellIndividuals_.assign(cells, {});
    cellPopulations_.assign(cells, {});
    cellColonies_.assign(cells, {});
    for (std::size_t i = 0; i < state_.individuals.size(); ++i) {
        const InsectIndividual& ind = state_.individuals[i];
        if (!ind.active) continue;
        const std::size_t c = cellIndex(ind.position.x, ind.position.y);
        if (c < cells) cellIndividuals_[c].push_back(
            static_cast<std::uint32_t>(i));
    }
    for (std::size_t i = 0; i < state_.populations.size(); ++i) {
        const InsectPopulation& pop = state_.populations[i];
        if (!pop.active || pop.count == 0u) continue;
        const std::size_t c = cellIndex(pop.center.x, pop.center.y);
        if (c < cells) cellPopulations_[c].push_back(
            static_cast<std::uint32_t>(i));
    }
    for (std::size_t i = 0; i < state_.colonies.size(); ++i) {
        const InsectColony& col = state_.colonies[i];
        if (!col.active) continue;
        const std::size_t c = cellIndex(col.center.x, col.center.y);
        if (c < cells) cellColonies_[c].push_back(
            static_cast<std::uint32_t>(i));
    }
}

void InsectEcologyWorld::Impl::rebuildCellIndex() { rebuildCellIndexImpl(); }

void InsectEcologyWorld::Impl::rebuildDerived() {
    resetCellCaches();
    const std::size_t cells = cellCount();
    const std::size_t sCount = profiles_.size();
    if (state_.soilCells.size() != cells) state_.soilCells.resize(cells);
    const std::size_t eCount = ecologySpeciesCount_;
    const std::size_t slotsPerCell = std::max<std::size_t>(1u, eCount);
    if (cellEnv_.size() != cells) refreshCellEnvironments();

    // Plant/flower and soil baseline caches from the coupled ecology.
    for (std::size_t c = 0; c < cells; ++c) {
        const glm::vec2 center = cellCenter(
            static_cast<int>(c) % cols_, static_cast<int>(c) / cols_);
        const InsectEnvironmentSample& env = cellEnv_[c];
        if (!(eCount > 0u && ecology_ && ecology_->valid())) {
            const float pot = c < cellFlowerPotential_.size()
                ? cellFlowerPotential_[c] : 0.0f;
            cellFlowerAvailability_[c] = clamp01(
                std::max(pot * 0.8f, env.habitatSuitability * 0.5f));
            cellPollinationService_[c] = c < syntheticPollinationService_.size()
                ? clamp01(syntheticPollinationService_[c]) : 0.0f;
            cellPollinationSuccess_[c] = cellPollinationService_[c];
            cellPlantReproductiveSuccess_[c] = clamp01(
                0.75f * (c < cellPlantReproductiveBase_.size()
                             ? cellPlantReproductiveBase_[c] : 0.5f) +
                0.25f * cellPollinationSuccess_[c]);
        }
        // Flower availability from actual stored resources and traits.
        if (eCount > 0u && ecology_ && ecology_->valid()) {
            const auto& ep = ecology_->profiles();
            float sum = 0.0f, maxVal = 0.0f;
            for (std::size_t e = 0; e < eCount && e < ep.size(); ++e) {
                if (!ep[e].hasFlowers()) continue;
                const std::size_t slot = c * slotsPerCell + e;
                const float res = slot < state_.flowerResource.size()
                    ? clamp01(state_.flowerResource[slot]) : 0.0f;
                const float v = res * ep[e].flowerAttractiveness;
                sum += v;
                maxVal = std::max(maxVal, v);
            }
            cellFlowerAvailability_[c] = clamp01(maxVal + 0.30f * (sum - maxVal));
            // Weighted pollination success across insect/mixed species.
            float successSum = 0.0f, weightSum = 0.0f;
            for (std::size_t e = 0; e < eCount && e < ep.size(); ++e) {
                const EcosystemSpeciesProfile& plant = ep[e];
                if (!plant.hasFlowers()) continue;
                if (plant.pollinationStrategy !=
                        EcosystemPollinationStrategy::InsectPollinated &&
                    plant.pollinationStrategy !=
                        EcosystemPollinationStrategy::Mixed)
                    continue;
                const float biomass = std::max(0.01f,
                    cellPlantBiomass_[c * eCount + e]);
                const float weight = biomass * std::max(0.1f,
                                                        plant.flowerAttractiveness);
                const float service = ecology_->pollinationServiceAt(
                    center.x, center.y, e);
                float success = service;
                if (plant.pollinationStrategy ==
                    EcosystemPollinationStrategy::Mixed) {
                    const float dep = clamp01(plant.pollinationDependence);
                    success = clamp01((1.0f - dep) + dep * service);
                }
                successSum += success * weight;
                weightSum += weight;
            }
            if (weightSum > 1.0e-5f)
                cellPollinationSuccess_[c] = clamp01(successSum / weightSum);
            else
                cellPollinationSuccess_[c] = 0.0f;
            cellPollinationService_[c] = cellPollinationSuccess_[c];
            const float base = c < cellPlantReproductiveBase_.size()
                ? cellPlantReproductiveBase_[c] : 0.5f;
            cellPlantReproductiveSuccess_[c] = clamp01(
                0.75f * base + 0.25f * cellPollinationSuccess_[c]);
        }
        cellHerbivory_[c] = 0.0f;
        cellDecomposition_[c] = 0.0f;
    }

    // Individuals.
    for (std::size_t i = 0; i < state_.individuals.size(); ++i) {
        const InsectIndividual& ind = state_.individuals[i];
        if (!ind.active || ind.speciesIndex >= sCount ||
            !speciesEnabled(ind.speciesIndex))
            continue;
        const InvertebrateSpeciesProfile& p = profiles_[ind.speciesIndex];
        const std::size_t c = cellIndex(ind.position.x, ind.position.y);
        if (c >= cells) continue;
        cellIndividuals_[c].push_back(static_cast<std::uint32_t>(i));
        const float b = std::max(0.0f, p.bodyMassKg);
        cellInsectBiomass_[c] += b;
        if (p.isPollinator()) {
            cellPollinatorBiomass_[c] += b;
            const float act = c < cellEnv_.size()
                ? activityFactor(p, cellEnv_[c]) : 0.0f;
            const float shelter = ind.behavior == static_cast<std::uint8_t>(
                InvertebrateBehavior::SeekingShelter) ? 0.15f : 1.0f;
            cellPollinatorActivity_[c] += clamp01(ind.energy * ind.health) *
                                          clamp01(act) * shelter;
        }
        cellHerbivory_[c] += std::max(0.0f, ind.feedingPressureKg);
    }

    // Colonies.
    for (std::size_t i = 0; i < state_.colonies.size(); ++i) {
        const InsectColony& col = state_.colonies[i];
        if (!col.active || col.speciesIndex >= sCount ||
            !speciesEnabled(col.speciesIndex))
            continue;
        const InvertebrateSpeciesProfile& p = profiles_[col.speciesIndex];
        const std::size_t c = cellIndex(col.center.x, col.center.y);
        if (c >= cells) continue;
        cellColonies_[c].push_back(static_cast<std::uint32_t>(i));
        cellColonyCount_[c] += 1.0f;
        const float b = col.workers * std::max(0.0f, p.bodyMassKg);
        cellInsectBiomass_[c] += b;
        if (p.isPollinator()) {
            cellPollinatorBiomass_[c] += b;
            const float act = c < cellEnv_.size()
                ? activityFactor(p, cellEnv_[c]) : 0.0f;
            cellPollinatorActivity_[c] += clamp01(col.activityLevel) *
                                          clamp01(col.health) *
                                          clamp01(act);
        }
        cellHerbivory_[c] += 0.0f;
    }

    // Aggregated populations.
    for (std::size_t i = 0; i < state_.populations.size(); ++i) {
        const InsectPopulation& pop = state_.populations[i];
        if (!pop.active || pop.count == 0u || pop.speciesIndex >= sCount ||
            !speciesEnabled(pop.speciesIndex))
            continue;
        const InvertebrateSpeciesProfile& p = profiles_[pop.speciesIndex];
        const std::size_t c = cellIndex(pop.center.x, pop.center.y);
        if (c >= cells) continue;
        cellPopulations_[c].push_back(static_cast<std::uint32_t>(i));
        const float b = std::max(0.0f, pop.totalBiomassKg);
        cellInsectBiomass_[c] += b;
        if (p.isPollinator()) {
            cellPollinatorBiomass_[c] += b;
            const float act = c < cellEnv_.size()
                ? activityFactor(p, cellEnv_[c]) : 0.0f;
            cellPollinatorActivity_[c] += clamp01(
                pop.meanEnergy * pop.meanHealth) * clamp01(act) *
                std::min(1.0f, static_cast<float>(pop.count) / 50.0f);
        }
        cellHerbivory_[c] += std::max(0.0f, pop.feedingPressureKg);
    }

    // Soil fields: aggregate per cell and per species biomass.
    for (std::size_t c = 0; c < cells; ++c) {
        SoilBiotaCell& sc = state_.soilCells[c];
        sc.cellCol = static_cast<int>(c) % cols_;
        sc.cellRow = static_cast<int>(c) / cols_;
        sc.center = cellCenter(sc.cellCol, sc.cellRow);
        if (c < cellEnv_.size()) {
            sc.elevationMeters = cellEnv_[c].elevationMeters;
            sc.moisture = cellEnv_[c].moisture;
            sc.temperatureC = cellEnv_[c].temperatureC;
        }
        sc.microbialBiomassKg = 0.0f;
        sc.saprotrophicFungalBiomassKg = 0.0f;
        sc.mycorrhizalFungalBiomassKg = 0.0f;
        sc.earthwormBiomassKg = 0.0f;
        sc.microbialActivity = 0.0f;
        sc.fungalActivity = 0.0f;
        sc.earthwormActivity = 0.0f;
        sc.decompositionRateKgPerYear =
            c < cellDecompositionRatePersistent_.size()
                ? cellDecompositionRatePersistent_[c] : 0.0f;
        for (std::size_t s = 0; s < sCount; ++s) {
            if (!soilSpecies_[s] || !speciesEnabled(s)) continue;
            const InvertebrateSpeciesProfile& p = profiles_[s];
            const std::size_t slot = soilSlot(c, s);
            const float biomass = slot < state_.soilSpeciesBiomass.size()
                ? std::max(0.0f, state_.soilSpeciesBiomass[slot]) : 0.0f;
            const float envAct = c < cellEnv_.size()
                ? activityFactor(p, cellEnv_[c]) : 0.0f;
            const float baseRef = std::max(0.25f,
                p.baseSoilBiomassKgPerCell);
            const float biomassRatio = clamp01(biomass / baseRef);
            if (p.category == InvertebrateCategory::SoilMicroorganism) {
                sc.microbialBiomassKg += biomass;
                sc.microbialActivity += clamp01(
                    p.microbeActivityRate * biomassRatio * envAct);
            } else if (p.category == InvertebrateCategory::Earthworm) {
                sc.earthwormBiomassKg += biomass;
                sc.earthwormActivity += clamp01(
                    p.earthwormActivityRate * biomassRatio * envAct);
            } else if (p.category == InvertebrateCategory::FungiMycorrhiza) {
                sc.saprotrophicFungalBiomassKg += biomass;
                sc.fungalActivity += clamp01(
                    p.fungalActivityRate * biomassRatio * envAct);
            }
        }
        for (const MycorrhizalNetworkNode& node : state_.networkNodes) {
            if (!node.active) continue;
            const std::size_t nc = cellIndex(node.position.x, node.position.y);
            if (nc != c) continue;
            sc.mycorrhizalFungalBiomassKg += std::max(0.0f,
                                                      node.fungalBiomassKg);
            sc.fungalActivity += clamp01(node.activity * 0.5f);
        }
        sc.microbialActivity = clamp01(sc.microbialActivity);
        sc.fungalActivity = clamp01(sc.fungalActivity);
        sc.earthwormActivity = clamp01(sc.earthwormActivity);
        sc.decompositionRateKgPerYear =
            c < cellDecompositionRatePersistent_.size()
                ? std::max(0.0f, cellDecompositionRatePersistent_[c]) : 0.0f;
        cellFungalBiomass_[c] = sc.saprotrophicFungalBiomassKg +
                                sc.mycorrhizalFungalBiomassKg;
        const float soilActivity = clamp01(
            0.40f * sc.microbialActivity + 0.35f * sc.fungalActivity +
            0.25f * sc.earthwormActivity);
        cellSoilActivity_[c] = soilActivity;
        cellDecomposition_[c] = sc.decompositionRateKgPerYear;
        const float pool = std::max(0.25f, cellOrganicCarbonKg_[c] +
                                          cellLitterKg_[c] +
                                          cellDeadwoodKg_[c]);
        cellOrganicTurnover_[c] = clamp01(
            1.0f - std::exp(-sc.decompositionRateKgPerYear / pool));
    }

    // Mycorrhizal network nodes/edges and connectivity.
    std::vector<std::uint32_t> nodeDegree(state_.networkNodes.size(), 0u);
    for (const MycorrhizalNetworkEdge& edge : state_.networkEdges) {
        if (!edge.active || edge.strength <= 0.01f) continue;
        for (std::size_t i = 0; i < state_.networkNodes.size(); ++i) {
            const MycorrhizalNetworkNode& n = state_.networkNodes[i];
            if (!n.active) continue;
            if (n.id == edge.nodeA || n.id == edge.nodeB) ++nodeDegree[i];
        }
    }
    for (std::size_t i = 0; i < state_.networkNodes.size(); ++i) {
        const MycorrhizalNetworkNode& node = state_.networkNodes[i];
        if (!node.active) continue;
        const std::size_t c = cellIndex(node.position.x, node.position.y);
        if (c >= cells) continue;
        const float connected = nodeDegree[i] > 0u ? 1.0f : 0.0f;
        cellMycorrhizalConnectivity_[c] = clamp01(
            0.5f * node.colonization * node.activity +
            0.5f * connected * node.activity);
        cellFungalBiomass_[c] += 0.0f;
        cellSoilActivity_[c] = clamp01(cellSoilActivity_[c] +
                                       0.12f * node.activity *
                                           node.colonization);
    }

    // Food-web activity proxy and plant reproductive success adjustment.
    for (std::size_t c = 0; c < cells; ++c) {
        bool hasPollinator = cellPollinatorBiomass_[c] > 0.0f;
        bool hasHerbivore = false;
        bool hasPredator = false;
        bool hasDecomposer = cellSoilActivity_[c] > 0.05f ||
                             cellDecomposition_[c] > 0.0f;
        for (std::uint32_t idx : cellIndividuals_[c]) {
            if (idx >= state_.individuals.size()) continue;
            const InsectIndividual& ind = state_.individuals[idx];
            if (ind.speciesIndex >= sCount) continue;
            const auto& p = profiles_[ind.speciesIndex];
            hasHerbivore = hasHerbivore || p.isHerbivore();
            hasPredator = hasPredator || p.isPredator();
            hasDecomposer = hasDecomposer || p.isDecomposer();
        }
        for (std::uint32_t idx : cellPopulations_[c]) {
            if (idx >= state_.populations.size()) continue;
            const InsectPopulation& pop = state_.populations[idx];
            if (pop.speciesIndex >= sCount) continue;
            const auto& p = profiles_[pop.speciesIndex];
            hasHerbivore = hasHerbivore || p.isHerbivore();
            hasPredator = hasPredator || p.isPredator();
            hasDecomposer = hasDecomposer || p.isDecomposer();
        }
        for (std::uint32_t idx : cellColonies_[c]) {
            if (idx >= state_.colonies.size()) continue;
            const InsectColony& col = state_.colonies[idx];
            if (col.speciesIndex >= sCount) continue;
            const auto& p = profiles_[col.speciesIndex];
            hasPredator = hasPredator || p.isPredator();
            hasDecomposer = hasDecomposer || p.isDecomposer();
            hasHerbivore = hasHerbivore || p.isHerbivore();
        }
        const int guilds = (hasPollinator ? 1 : 0) + (hasHerbivore ? 1 : 0) +
                           (hasPredator ? 1 : 0) + (hasDecomposer ? 1 : 0);
        const float flowerLink = cellFlowerAvailability_[c] > 0.05f ? 1.0f : 0.0f;
        cellFoodWeb_[c] = clamp01(
            (static_cast<float>(guilds) + 0.5f * flowerLink) / 4.5f);
        cellPlantReproductiveSuccess_[c] = clamp01(
            0.75f * cellPlantReproductiveSuccess_[c] +
            0.25f * cellPollinationSuccess_[c]);
    }
}

// ── Initial population and hierarchical representation transitions ────────
void InsectEcologyWorld::Impl::spawnInitialPopulation() {
    const std::size_t cells = cellCount();
    const std::size_t sCount = speciesCount();
    const std::size_t regions = regionCount();
    state_.soilCells.assign(cells, SoilBiotaCell{});
    state_.soilSpeciesBiomass.assign(cells * std::max<std::size_t>(1u, sCount),
                                     0.0f);
    state_.regionRepresentation.assign(
        regions, static_cast<std::uint8_t>(InvertebrateRepresentation::Individual));
    state_.regionLoaded.assign(regions, 1u);
    if (state_.flowerResource.size() != cellFlowerPotential_.size())
        state_.flowerResource.assign(cellFlowerPotential_.size(), 0.0f);
    state_.flowerResource = cellFlowerPotential_;
    if (syntheticPollinationService_.size() != cells)
        syntheticPollinationService_.assign(cells, 0.0f);

    for (std::size_t c = 0; c < cells; ++c) {
        SoilBiotaCell& sc = state_.soilCells[c];
        sc.cellCol = static_cast<int>(c) % cols_;
        sc.cellRow = static_cast<int>(c) / cols_;
        sc.center = cellCenter(sc.cellCol, sc.cellRow);
        if (c < cellEnv_.size()) {
            sc.elevationMeters = cellEnv_[c].elevationMeters;
            sc.moisture = cellEnv_[c].moisture;
            sc.temperatureC = cellEnv_[c].temperatureC;
        }
        sc.organicCarbonKg = c < cellOrganicCarbonKg_.size()
            ? cellOrganicCarbonKg_[c] : 0.0f;
        sc.lastUpdateYear = 0.0f;
    }

    const float cellArea = cellAreaKm2();
    auto clampToWorld = [&](glm::vec2& p) {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        p.x = std::clamp(p.x, mn.x + 0.1f, mx.x - 0.1f);
        p.y = std::clamp(p.y, mn.z + 0.1f, mx.z - 0.1f);
    };
    // Initial colonization is not gated by the current season/activity window:
    // overwintering colonies, dormant adults/eggs and soil organisms are
    // seeded from broad climate/habitat suitability and then respond to
    // seasonal activity during simulation.
    auto spawnSuitability = [](const InvertebrateSpeciesProfile& prof,
                               const InsectEnvironmentSample& env) {
        if (!env.valid) return 0.0f;
        const float base = clamp01(0.25f + 0.75f * env.habitatSuitability);
        const float temp = rangeResponse(
            env.temperatureC, prof.minActivityTemperatureC - 15.0f,
            prof.preferredMinTemperatureC, prof.preferredMaxTemperatureC,
            prof.maxActivityTemperatureC + 10.0f);
        const float moisture = rangeResponse(
            env.moisture, 0.0f, prof.preferredMoistureMin,
            prof.preferredMoistureMax, 1.0f);
        return clamp01(base * (0.35f + 0.65f * std::max(temp, 0.20f)) *
                       (0.40f + 0.60f * moisture));
    };

    for (std::size_t s = 0; s < sCount; ++s) {
        if (!speciesEnabled(s)) continue;
        const InvertebrateSpeciesProfile& p = profiles_[s];
        const float speciesScale = std::clamp(config_.speciesPopulationScale[s],
                                              0.0f, 5.0f);
        if (!(speciesScale > 0.0f)) continue;
        const std::size_t regionsPerSpecies = std::max<std::size_t>(1u, 1u);

        if (p.representation == InvertebrateRepresentation::Individual) {
            float scale = config_.insectPopulationScale * speciesScale;
            if (p.isPollinator()) scale *= config_.pollinatorDensity;
            if (!(scale > 0.0f)) continue;
            double totalExpected = 0.0;
            int created = 0;
            int bestCell = -1;
            float bestWeight = -1.0f;
            for (std::size_t c = 0; c < cells; ++c) {
                if (c >= cellEnv_.size() || !cellEnv_[c].valid) continue;
                const float suit = spawnSuitability(p, cellEnv_[c]);
                float weight = suit;
                if (p.isPollinator())
                    weight *= 0.45f + 0.55f * std::min(
                        1.0f, cellFlowerPotential_[c] * 2.5f + 0.10f);
                if (weight > bestWeight) { bestWeight = weight; bestCell = static_cast<int>(c); }
                if (weight <= 0.08f) continue;
                const float expected = p.baseDensityPerSquareKm *
                    cellArea * scale * weight;
                totalExpected += expected;
                int add = static_cast<int>(std::floor(expected));
                const float frac = expected - static_cast<float>(add);
                const std::uint64_t h = seedFor(config_.seed,
                    static_cast<int>(c), static_cast<int>(s), 1);
                if (hash01(h) < frac) ++add;
                for (int k = 0; k < add; ++k) {
                    if (static_cast<int>(state_.individuals.size()) >=
                        config_.maxIndividuals)
                        break;
                    const std::uint64_t hi = seedFor(config_.seed,
                        static_cast<int>(c), static_cast<int>(s), 2,
                        static_cast<int>(state_.individuals.size()));
                    const std::uint64_t h2 = seedFor(config_.seed,
                        static_cast<int>(c), static_cast<int>(s), 3,
                        static_cast<int>(state_.individuals.size()));
                    const glm::vec2 center = cellCenter(
                        static_cast<int>(c) % cols_,
                        static_cast<int>(c) / cols_);
                    InsectIndividual ind;
                    ind.id = state_.nextIndividualId++;
                    ind.speciesIndex = static_cast<std::uint32_t>(s);
                    ind.regionIndex = static_cast<std::uint32_t>(
                        regionIndex(center.x, center.y));
                    ind.position = center + glm::vec2(
                        (hash01(hi) - 0.5f) * step_ * 0.8f,
                        (hash01(h2) - 0.5f) * step_ * 0.8f);
                    clampToWorld(ind.position);
                    ind.previousPosition = ind.position;
                    ind.elevationMeters = cellEnv_[c].elevationMeters;
                    ind.groundNormal = cellEnv_[c].normal;
                    const float ang = hash01(hi ^ 0x9E3779B9ull) *
                                      (2.0f * kPi);
                    ind.heading = glm::vec2(std::cos(ang), std::sin(ang));
                    ind.ageYears = hash01(h2) * p.generationYears * 1.5f;
                    ind.health = 0.78f + 0.22f * hash01(hi + 17u);
                    ind.energy = 0.62f + 0.38f * hash01(h2 + 23u);
                    ind.hydration = 0.75f + 0.25f * hash01(hi + 31u);
                    ind.stress = 0.0f;
                    ind.homeCenter = ind.position;
                    ind.homeRadiusMeters = p.homeRangeRadiusMeters;
                    ind.targetPosition = ind.position;
                    ind.lastFlowerSpecies = -1;
                    ind.behavior = static_cast<std::uint8_t>(
                        p.isPredator() ? InvertebrateBehavior::HuntingPrey :
                        p.isHerbivore() ? InvertebrateBehavior::Feeding :
                        p.isDecomposer() ? InvertebrateBehavior::Scavenging :
                        InvertebrateBehavior::Foraging);
                    ind.active = true;
                    state_.individuals.push_back(ind);
                    ++created;
                }
            }
            if (created == 0 && totalExpected > 0.02 && bestCell >= 0 &&
                static_cast<int>(state_.individuals.size()) <
                    config_.maxIndividuals) {
                const std::size_t c = static_cast<std::size_t>(bestCell);
                InsectIndividual ind;
                ind.id = state_.nextIndividualId++;
                ind.speciesIndex = static_cast<std::uint32_t>(s);
                const glm::vec2 center = cellCenter(
                    static_cast<int>(c) % cols_,
                    static_cast<int>(c) / cols_);
                ind.regionIndex = static_cast<std::uint32_t>(
                    regionIndex(center.x, center.y));
                ind.position = center;
                clampToWorld(ind.position);
                ind.previousPosition = ind.position;
                ind.elevationMeters = cellEnv_[c].elevationMeters;
                ind.groundNormal = cellEnv_[c].normal;
                ind.heading = glm::vec2(1.0f, 0.0f);
                ind.health = 0.9f;
                ind.energy = 0.8f;
                ind.hydration = 0.85f;
                ind.homeCenter = ind.position;
                ind.homeRadiusMeters = p.homeRangeRadiusMeters;
                ind.targetPosition = ind.position;
                ind.lastFlowerSpecies = -1;
                ind.behavior = static_cast<std::uint8_t>(
                    p.isPredator() ? InvertebrateBehavior::HuntingPrey :
                    p.isHerbivore() ? InvertebrateBehavior::Feeding :
                    p.isDecomposer() ? InvertebrateBehavior::Scavenging :
                    InvertebrateBehavior::Foraging);
                state_.individuals.push_back(ind);
            }
        } else if (p.representation ==
                   InvertebrateRepresentation::SpatialPopulation) {
            float scale = config_.insectPopulationScale * speciesScale;
            if (p.isPollinator()) scale *= config_.pollinatorDensity;
            if (!(scale > 0.0f)) continue;
            for (std::size_t c = 0; c < cells; ++c) {
                if (static_cast<int>(state_.populations.size()) >=
                    config_.maxPopulations)
                    break;
                if (c >= cellEnv_.size() || !cellEnv_[c].valid) continue;
                const float suit = spawnSuitability(p, cellEnv_[c]);
                if (suit <= 0.08f) continue;
                const float expected = p.baseDensityPerSquareKm *
                    cellArea * scale * suit;
                int count = static_cast<int>(std::floor(expected));
                const float frac = expected - static_cast<float>(count);
                const std::uint64_t h = seedFor(config_.seed,
                    static_cast<int>(c), static_cast<int>(s), 4);
                if (hash01(h) < frac) ++count;
                if (count <= 0 && expected < 0.20f) continue;
                if (count <= 0) count = 1;
                count = std::min(count, std::max(1, static_cast<int>(
                    p.maxPopulationPerCell)));
                InsectPopulation pop;
                pop.id = state_.nextPopulationId++;
                pop.speciesIndex = static_cast<std::uint32_t>(s);
                const glm::vec2 center = cellCenter(
                    static_cast<int>(c) % cols_,
                    static_cast<int>(c) / cols_);
                pop.regionIndex = static_cast<std::uint32_t>(
                    regionIndex(center.x, center.y));
                pop.cellCol = static_cast<int>(c) % cols_;
                pop.cellRow = static_cast<int>(c) / cols_;
                pop.center = center;
                pop.elevationMeters = cellEnv_[c].elevationMeters;
                pop.count = static_cast<std::uint32_t>(count);
                pop.totalBiomassKg = static_cast<float>(pop.count) *
                                     p.bodyMassKg;
                pop.meanAgeYears = p.generationYears * 0.4f;
                pop.meanHealth = 0.8f + 0.2f * hash01(h + 5u);
                pop.meanEnergy = 0.65f + 0.35f * hash01(h + 7u);
                pop.meanStress = 0.0f;
                pop.representation = static_cast<std::uint8_t>(
                    InvertebrateRepresentation::SpatialPopulation);
                pop.active = true;
                state_.populations.push_back(pop);
            }
        } else if (p.representation ==
                   InvertebrateRepresentation::Colony) {
            if (!config_.coloniesEnabled) continue;
            float scale = config_.colonyDensity * speciesScale;
            if (p.isPollinator()) scale *= config_.pollinatorDensity;
            if (!(scale > 0.0f)) continue;
            double totalExpected = 0.0;
            int created = 0;
            int bestCell = -1;
            float bestWeight = -1.0f;
            for (std::size_t c = 0; c < cells; ++c) {
                if (static_cast<int>(state_.colonies.size()) >=
                    config_.maxColonies)
                    break;
                if (c >= cellEnv_.size() || !cellEnv_[c].valid) continue;
                const float suit = spawnSuitability(p, cellEnv_[c]);
                const float weight = suit * (0.45f + 0.55f *
                    std::min(1.0f, cellFlowerPotential_[c] * 2.0f + 0.10f +
                                   (p.isPredator() ? 0.4f : 0.0f)));
                if (weight > bestWeight) { bestWeight = weight; bestCell = static_cast<int>(c); }
                if (weight <= 0.06f) continue;
                const float expected = p.baseDensityPerSquareKm *
                    cellArea * scale * weight;
                totalExpected += expected;
                int add = static_cast<int>(std::floor(expected));
                const float frac = expected - static_cast<float>(add);
                const std::uint64_t h = seedFor(config_.seed,
                    static_cast<int>(c), static_cast<int>(s), 5);
                if (hash01(h) < frac) ++add;
                for (int k = 0; k < add; ++k) {
                    if (static_cast<int>(state_.colonies.size()) >=
                        config_.maxColonies)
                        break;
                    const std::uint64_t hi = seedFor(config_.seed,
                        static_cast<int>(c), static_cast<int>(s), 6,
                        static_cast<int>(state_.colonies.size()));
                    const glm::vec2 center = cellCenter(
                        static_cast<int>(c) % cols_,
                        static_cast<int>(c) / cols_);
                    InsectColony col;
                    col.id = state_.nextColonyId++;
                    col.speciesIndex = static_cast<std::uint32_t>(s);
                    col.regionIndex = static_cast<std::uint32_t>(
                        regionIndex(center.x, center.y));
                    col.nestPosition = center + glm::vec2(
                        (hash01(hi) - 0.5f) * step_ * 0.6f,
                        (hash01(hi + 3u) - 0.5f) * step_ * 0.6f);
                    clampToWorld(col.nestPosition);
                    col.center = col.nestPosition;
                    col.nestElevationMeters = cellEnv_[c].elevationMeters;
                    col.workers = p.colonyFoundingWorkers *
                                  (0.85f + 0.30f * hash01(hi + 9u));
                    col.workers = std::min(col.workers, p.colonyMaxWorkers);
                    col.reproductiveIndividuals = 1.0f;
                    col.brood = std::max(1.0f, col.workers * 0.20f);
                    col.foodCapacity = p.colonyFoodCapacity;
                    col.foodReserves = col.foodCapacity *
                                       (0.30f + 0.20f * hash01(hi + 11u));
                    col.nectarReserves = col.foodReserves * 0.55f;
                    col.pollenReserves = col.foodReserves * 0.45f;
                    col.health = 0.85f + 0.15f * hash01(hi + 13u);
                    col.stress = 0.0f;
                    col.ageYears = hash01(hi + 15u) * 0.5f;
                    col.foragingRadiusMeters = p.colonyForagingRadiusMeters;
                    col.territoryRadiusMeters = p.colonyForagingRadiusMeters;
                    col.activityLevel = 0.5f;
                    col.behavior = static_cast<std::uint8_t>(
                        InvertebrateBehavior::ColonyForaging);
                    col.representation = static_cast<std::uint8_t>(
                        InvertebrateRepresentation::Colony);
                    col.active = true;
                    state_.colonies.push_back(col);
                    ++created;
                }
            }
            if (created == 0 && totalExpected > 0.02 && bestCell >= 0 &&
                static_cast<int>(state_.colonies.size()) < config_.maxColonies) {
                const std::size_t c = static_cast<std::size_t>(bestCell);
                const glm::vec2 center = cellCenter(
                    static_cast<int>(c) % cols_,
                    static_cast<int>(c) / cols_);
                InsectColony col;
                col.id = state_.nextColonyId++;
                col.speciesIndex = static_cast<std::uint32_t>(s);
                col.regionIndex = static_cast<std::uint32_t>(
                    regionIndex(center.x, center.y));
                col.nestPosition = center;
                col.center = center;
                col.nestElevationMeters = cellEnv_[c].elevationMeters;
                col.workers = p.colonyFoundingWorkers;
                col.reproductiveIndividuals = 1.0f;
                col.brood = std::max(1.0f, col.workers * 0.2f);
                col.foodCapacity = p.colonyFoodCapacity;
                col.foodReserves = col.foodCapacity * 0.4f;
                col.nectarReserves = col.foodReserves * 0.55f;
                col.pollenReserves = col.foodReserves * 0.45f;
                col.health = 0.9f;
                col.foragingRadiusMeters = p.colonyForagingRadiusMeters;
                col.territoryRadiusMeters = p.colonyForagingRadiusMeters;
                col.activityLevel = 0.5f;
                col.behavior = static_cast<std::uint8_t>(
                    InvertebrateBehavior::ColonyForaging);
                col.representation = static_cast<std::uint8_t>(
                    InvertebrateRepresentation::Colony);
                state_.colonies.push_back(col);
            }
        } else if (p.representation ==
                   InvertebrateRepresentation::SoilField) {
            if (!config_.soilProcessesEnabled) continue;
            float scale = config_.soilActivityScale * speciesScale;
            if (p.category == InvertebrateCategory::FungiMycorrhiza)
                scale *= config_.fungalActivityScale;
            if (p.category == InvertebrateCategory::Earthworm)
                scale *= config_.soilActivityScale;
            if (!(scale > 0.0f)) continue;
            for (std::size_t c = 0; c < cells; ++c) {
                if (c >= cellEnv_.size() || !cellEnv_[c].valid) continue;
                const float suit = spawnSuitability(p, cellEnv_[c]);
                const std::uint64_t h = seedFor(config_.seed,
                    static_cast<int>(c), static_cast<int>(s), 7);
                const float biomass = p.baseSoilBiomassKgPerCell * scale *
                    (0.20f + 0.80f * suit) *
                    (0.80f + 0.40f * hash01(h));
                state_.soilSpeciesBiomass[soilSlot(c, s)] =
                    std::max(0.0f, biomass);
            }
        } else if (p.representation ==
                   InvertebrateRepresentation::FungalNetwork) {
            if (!config_.mycorrhizalEnabled) continue;
            float scale = config_.mycorrhizalNetworkScale * speciesScale;
            if (p.category == InvertebrateCategory::FungiMycorrhiza)
                scale *= config_.fungalActivityScale;
            if (!(scale > 0.0f)) continue;
            const auto& hostList = hostPlantIndices_[s];
            for (std::size_t c = 0; c < cells; ++c) {
                if (static_cast<int>(state_.networkNodes.size()) >=
                    config_.maxNetworkNodes)
                    break;
                if (c >= cellEnv_.size() || !cellEnv_[c].valid) continue;
                const float suit = spawnSuitability(p, cellEnv_[c]);
                if (suit <= 0.05f) continue;
                const glm::vec2 center = cellCenter(
                    static_cast<int>(c) % cols_,
                    static_cast<int>(c) / cols_);
                std::uint32_t host = 0xFFFFFFFFu;
                float hostBiomass = 0.0f;
                if (ecology_ && ecology_->valid() && !hostList.empty()) {
                    for (std::uint32_t e : hostList) {
                        if (e >= ecology_->profiles().size()) continue;
                        const float b = std::max(0.0f,
                            ecology_->speciesBiomassAt(center.x, center.y, e));
                        if (b > hostBiomass) {
                            hostBiomass = b;
                            host = e;
                        }
                    }
                }
                const float hostFactor = (ecology_ && ecology_->valid())
                    ? std::min(1.0f, hostBiomass / 1.5f)
                    : 0.5f;
                if (ecology_ && ecology_->valid() && hostList.size() > 0u &&
                    hostFactor < 0.02f)
                    continue;
                const std::uint64_t h = seedFor(config_.seed,
                    static_cast<int>(c), static_cast<int>(s), 8);
                MycorrhizalNetworkNode node;
                node.id = state_.nextNodeId++;
                node.cellCol = static_cast<int>(c) % cols_;
                node.cellRow = static_cast<int>(c) / cols_;
                node.position = center;
                node.elevationMeters = cellEnv_[c].elevationMeters;
                node.hostSpeciesIndex = host;
                node.compatibility = clamp01(p.mycorrhizalCompatibility);
                node.colonization = clamp01(
                    (0.18f + 0.35f * hostFactor) * suit *
                    (0.7f + 0.3f * hash01(h)) * scale);
                node.fungalBiomassKg = p.baseSoilBiomassKgPerCell * scale *
                    (0.25f + 0.75f * suit) * (0.4f + 0.6f * hostFactor) *
                    (0.8f + 0.4f * hash01(h + 3u));
                node.moisture = cellEnv_[c].moisture;
                node.activity = 0.0f;
                node.ageYears = 0.0f;
                node.active = true;
                state_.networkNodes.push_back(node);
            }
        }
        (void)regionsPerSpecies;
    }
    if (config_.mycorrhizalEnabled && config_.soilProcessesEnabled) {
        updateNetwork(0.0f, 0.0f);
    }
}

bool InsectEcologyWorld::Impl::convertRegion(
    int regionIndexValue, InvertebrateRepresentation desired) {
    if (!valid_ && !initialized_) return false;
    if (regionIndexValue < 0 ||
        static_cast<std::size_t>(regionIndexValue) >= regionCount())
        return false;
    const std::size_t r = static_cast<std::size_t>(regionIndexValue);
    if (desired != InvertebrateRepresentation::Individual &&
        desired != InvertebrateRepresentation::SpatialPopulation)
        return false;
    const auto current = static_cast<InvertebrateRepresentation>(
        state_.regionRepresentation[r]);
    if (current == desired) return true;
    const std::size_t sCount = profiles_.size();
    const float cellArea = step_ * step_;
    (void)cellArea;

    if (desired == InvertebrateRepresentation::SpatialPopulation) {
        std::map<std::uint64_t, std::size_t> popByKey;
        auto makeKey = [](std::size_t cell, std::size_t species) {
            return (static_cast<std::uint64_t>(cell) << 32u) |
                   static_cast<std::uint32_t>(species);
        };
        for (std::size_t i = 0; i < state_.populations.size(); ++i) {
            const InsectPopulation& pop = state_.populations[i];
            if (!pop.active || pop.count == 0u) continue;
            const std::size_t cell = cellIndex(pop.center.x, pop.center.y);
            popByKey[makeKey(cell, pop.speciesIndex)] = i;
        }
        for (InsectIndividual& ind : state_.individuals) {
            if (!ind.active || ind.speciesIndex >= sCount) continue;
            if (ind.regionIndex != static_cast<std::uint32_t>(r)) continue;
            const InvertebrateSpeciesProfile& p = profiles_[ind.speciesIndex];
            if (p.representation != InvertebrateRepresentation::Individual)
                continue;
            const std::size_t cell = cellIndex(ind.position.x,
                                               ind.position.y);
            const std::uint64_t key = makeKey(cell, ind.speciesIndex);
            auto it = popByKey.find(key);
            if (it == popByKey.end()) {
                InsectPopulation pop;
                pop.id = state_.nextPopulationId++;
                pop.speciesIndex = ind.speciesIndex;
                pop.regionIndex = static_cast<std::uint32_t>(r);
                pop.cellCol = static_cast<int>(cell) % cols_;
                pop.cellRow = static_cast<int>(cell) / cols_;
                pop.center = cellCenter(pop.cellCol, pop.cellRow);
                if (cell < cellEnv_.size())
                    pop.elevationMeters = cellEnv_[cell].elevationMeters;
                pop.count = 1u;
                pop.totalBiomassKg = p.bodyMassKg;
                pop.meanAgeYears = ind.ageYears;
                pop.meanHealth = ind.health;
                pop.meanEnergy = ind.energy;
                pop.meanStress = ind.stress;
                pop.feedingPressureKg = ind.feedingPressureKg;
                pop.pollinationDeposited = ind.pollinationDeposited;
                pop.representation = static_cast<std::uint8_t>(
                    InvertebrateRepresentation::SpatialPopulation);
                pop.active = true;
                state_.populations.push_back(pop);
                it = popByKey.emplace(key, state_.populations.size() - 1u).first;
            } else {
                InsectPopulation& pop = state_.populations[it->second];
                const float oldCount = static_cast<float>(pop.count);
                const float newCount = oldCount + 1.0f;
                pop.meanAgeYears = (pop.meanAgeYears * oldCount +
                                    ind.ageYears) / newCount;
                pop.meanHealth = (pop.meanHealth * oldCount +
                                  ind.health) / newCount;
                pop.meanEnergy = (pop.meanEnergy * oldCount +
                                  ind.energy) / newCount;
                pop.meanStress = (pop.meanStress * oldCount +
                                  ind.stress) / newCount;
                pop.feedingPressureKg += ind.feedingPressureKg;
                pop.pollinationDeposited += ind.pollinationDeposited;
                pop.count += 1u;
                pop.totalBiomassKg = static_cast<float>(pop.count) *
                                     p.bodyMassKg;
            }
            ind.active = false;
        }
        state_.individuals.erase(std::remove_if(state_.individuals.begin(),
            state_.individuals.end(),
            [](const InsectIndividual& ind) { return !ind.active; }),
            state_.individuals.end());
    } else {
        std::size_t activeIndividuals = 0;
        for (const InsectIndividual& ind : state_.individuals)
            if (ind.active) ++activeIndividuals;
        for (InsectPopulation& pop : state_.populations) {
            if (!pop.active || pop.count == 0u ||
                pop.speciesIndex >= sCount)
                continue;
            if (pop.regionIndex != static_cast<std::uint32_t>(r)) continue;
            const InvertebrateSpeciesProfile& p = profiles_[pop.speciesIndex];
            if (p.representation != InvertebrateRepresentation::Individual)
                continue;
            std::uint32_t remaining = pop.count;
            while (remaining > 0u &&
                   static_cast<int>(activeIndividuals) < config_.maxIndividuals) {
                const std::uint64_t h = splitmix64(
                    (static_cast<std::uint64_t>(config_.seed) << 32u) ^
                    (static_cast<std::uint64_t>(pop.id) << 8u) ^
                    remaining ^ 0x494E44564944ull);
                const std::uint64_t h2 = splitmix64(h + 0x9E3779B97F4A7C15ull);
                InsectIndividual ind;
                ind.id = state_.nextIndividualId++;
                ind.speciesIndex = pop.speciesIndex;
                ind.regionIndex = static_cast<std::uint32_t>(r);
                ind.position = pop.center + glm::vec2(
                    (hash01(h) - 0.5f) * step_ * 0.8f,
                    (hash01(h2) - 0.5f) * step_ * 0.8f);
                const glm::vec3 mn = bounds_.getMin();
                const glm::vec3 mx = bounds_.getMax();
                ind.position.x = std::clamp(ind.position.x, mn.x + 0.1f,
                                            mx.x - 0.1f);
                ind.position.y = std::clamp(ind.position.y, mn.z + 0.1f,
                                            mx.z - 0.1f);
                ind.previousPosition = ind.position;
                ind.elevationMeters = pop.elevationMeters;
                const float ang = hash01(h2 ^ 0x51ED270Bull) * (2.0f * kPi);
                ind.heading = glm::vec2(std::cos(ang), std::sin(ang));
                ind.ageYears = pop.meanAgeYears;
                ind.health = pop.meanHealth;
                ind.energy = pop.meanEnergy;
                ind.hydration = 0.8f;
                ind.stress = pop.meanStress;
                ind.homeCenter = ind.position;
                ind.homeRadiusMeters = p.homeRangeRadiusMeters;
                ind.targetPosition = ind.position;
                ind.lastFlowerSpecies = -1;
                ind.feedingPressureKg = pop.feedingPressureKg /
                    std::max(1.0f, static_cast<float>(pop.count));
                ind.pollinationDeposited = pop.pollinationDeposited /
                    std::max(1.0f, static_cast<float>(pop.count));
                ind.behavior = static_cast<std::uint8_t>(
                    p.isPredator() ? InvertebrateBehavior::HuntingPrey :
                    p.isHerbivore() ? InvertebrateBehavior::Feeding :
                    p.isDecomposer() ? InvertebrateBehavior::Scavenging :
                    InvertebrateBehavior::Foraging);
                ind.active = true;
                state_.individuals.push_back(ind);
                --remaining;
                ++activeIndividuals;
            }
            pop.count = remaining;
            pop.totalBiomassKg = static_cast<float>(pop.count) *
                                 p.bodyMassKg;
            if (remaining == 0u) pop.active = false;
        }
        state_.populations.erase(std::remove_if(state_.populations.begin(),
            state_.populations.end(),
            [](const InsectPopulation& pop) { return !pop.active; }),
            state_.populations.end());
    }
    state_.regionRepresentation[r] = static_cast<std::uint8_t>(desired);
    rebuildCellIndex();
    state_.revision++;
    metricsCache_.clear();
    return true;
}

void InsectEcologyWorld::Impl::applyRepresentationTransitions() {
    if (!initialized_ && !valid_) return;
    for (int r = 0; r < static_cast<int>(regionCount()); ++r) {
        bool detailed = true;
        if (config_.hierarchicalSimulation) {
            const bool loaded = state_.regionLoaded[
                static_cast<std::size_t>(r)] != 0u;
            if (!loaded) detailed = false;
            else {
                const glm::vec2 c = regionCenter(r);
                const float dx = c.x - config_.detailCenterX;
                const float dz = c.y - config_.detailCenterZ;
                const float dist = std::sqrt(dx * dx + dz * dz);
                detailed = dist <= config_.detailedRadiusMeters;
            }
        }
        const auto desired = detailed
            ? InvertebrateRepresentation::Individual
            : InvertebrateRepresentation::SpatialPopulation;
        if (static_cast<InvertebrateRepresentation>(
                state_.regionRepresentation[static_cast<std::size_t>(r)]) !=
            desired) {
            convertRegion(r, desired);
        }
    }
}

// ── Target selection and individual behaviour ─────────────────────────────
bool InsectEcologyWorld::Impl::chooseFlowerTarget(
    float x, float z, float radius, const InvertebrateSpeciesProfile& p,
    const std::vector<std::uint32_t>& compatible, std::size_t& outCell,
    std::size_t& outPlant, glm::vec2& outPos) const {
    if (!valid_ || cols_ < 1 || rows_ < 1) return false;
    radius = std::max(step_, std::isfinite(radius) ? radius : 90.0f);
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const int colMin = std::clamp(static_cast<int>(
        std::floor((x - radius - mn.x) / step_)), 0, cols_ - 1);
    const int colMax = std::clamp(static_cast<int>(
        std::floor((x + radius - mn.x) / step_)), 0, cols_ - 1);
    const int rowMin = std::clamp(static_cast<int>(
        std::floor((z - radius - mn.z) / step_)), 0, rows_ - 1);
    const int rowMax = std::clamp(static_cast<int>(
        std::floor((z + radius - mn.z) / step_)), 0, rows_ - 1);
    const std::size_t slotsPerCell = std::max<std::size_t>(
        1u, ecologySpeciesCount_);
    float bestScore = 0.0f;
    bool found = false;
    for (int row = rowMin; row <= rowMax; ++row) {
        for (int col = colMin; col <= colMax; ++col) {
            const std::size_t c = static_cast<std::size_t>(row) * cols_ + col;
            const glm::vec2 center = cellCenter(col, row);
            const float dx = center.x - x;
            const float dz = center.y - z;
            const float dist = std::sqrt(dx * dx + dz * dz);
            const float proximity = 1.0f / (1.0f + 0.8f * dist /
                                             std::max(1.0f, radius));
            if (ecologySpeciesCount_ > 0u && ecology_ && ecology_->valid()) {
                const auto& ep = ecology_->profiles();
                for (std::uint32_t e : compatible) {
                    if (e >= ecologySpeciesCount_ || e >= ep.size()) continue;
                    if (!ep[e].hasFlowers()) continue;
                    const std::size_t slot = c * slotsPerCell + e;
                    if (slot >= state_.flowerResource.size()) continue;
                    const float res = clamp01(state_.flowerResource[slot]);
                    if (res <= 0.015f) continue;
                    const float pot = clamp01(cellFlowerPotential_[slot]);
                    float score = res * std::max(0.05f,
                        ep[e].flowerAttractiveness) * (0.30f + 0.70f * pot) *
                        proximity;
                    if (score > bestScore) {
                        bestScore = score;
                        outCell = c;
                        outPlant = e;
                        outPos = center;
                        found = true;
                    }
                }
            } else {
                const std::size_t slot = c * slotsPerCell;
                if (slot >= state_.flowerResource.size()) continue;
                const float res = clamp01(state_.flowerResource[slot]);
                if (res <= 0.015f) continue;
                const float score = res * 0.8f * proximity;
                if (score > bestScore) {
                    bestScore = score;
                    outCell = c;
                    outPlant = 0u;
                    outPos = center;
                    found = true;
                }
            }
        }
    }
    (void)mx;
    (void)p;
    return found;
}

bool InsectEcologyWorld::Impl::chooseHostPlantTarget(
    float x, float z, float radius, const std::vector<std::uint32_t>& hosts,
    std::size_t& outCell, glm::vec2& outPos) const {
    if (!valid_ || cols_ < 1 || rows_ < 1) return false;
    radius = std::max(step_, std::isfinite(radius) ? radius : 70.0f);
    const glm::vec3 mn = bounds_.getMin();
    const int colMin = std::clamp(static_cast<int>(
        std::floor((x - radius - mn.x) / step_)), 0, cols_ - 1);
    const int colMax = std::clamp(static_cast<int>(
        std::floor((x + radius - mn.x) / step_)), 0, cols_ - 1);
    const int rowMin = std::clamp(static_cast<int>(
        std::floor((z - radius - mn.z) / step_)), 0, rows_ - 1);
    const int rowMax = std::clamp(static_cast<int>(
        std::floor((z + radius - mn.z) / step_)), 0, rows_ - 1);
    float bestScore = 0.0f;
    bool found = false;
    for (int row = rowMin; row <= rowMax; ++row) {
        for (int col = colMin; col <= colMax; ++col) {
            const std::size_t c = static_cast<std::size_t>(row) * cols_ + col;
            const glm::vec2 center = cellCenter(col, row);
            const float dx = center.x - x;
            const float dz = center.y - z;
            const float dist = std::sqrt(dx * dx + dz * dz);
            const float proximity = 1.0f / (1.0f + 0.8f * dist /
                                             std::max(1.0f, radius));
            float biomass = 0.0f;
            if (ecology_ && ecology_->valid() && ecologySpeciesCount_ > 0u &&
                !hosts.empty()) {
                for (std::uint32_t e : hosts) {
                    if (e >= ecologySpeciesCount_) continue;
                    const std::size_t slot = c * ecologySpeciesCount_ + e;
                    if (slot < cellPlantBiomass_.size())
                        biomass = std::max(biomass, cellPlantBiomass_[slot]);
                }
            } else {
                biomass = c < cellFlowerAvailability_.size()
                    ? cellFlowerAvailability_[c] : 0.5f;
            }
            if (biomass <= 0.02f) continue;
            const float score = biomass * proximity;
            if (score > bestScore) {
                bestScore = score;
                outCell = c;
                outPos = center;
                found = true;
            }
        }
    }
    return found;
}

bool InsectEcologyWorld::Impl::chooseDecomposerTarget(
    float x, float z, float radius, std::size_t& outCell,
    glm::vec2& outPos) const {
    if (!valid_ || cols_ < 1 || rows_ < 1) return false;
    radius = std::max(step_, std::isfinite(radius) ? radius : 90.0f);
    const glm::vec3 mn = bounds_.getMin();
    const int colMin = std::clamp(static_cast<int>(
        std::floor((x - radius - mn.x) / step_)), 0, cols_ - 1);
    const int colMax = std::clamp(static_cast<int>(
        std::floor((x + radius - mn.x) / step_)), 0, cols_ - 1);
    const int rowMin = std::clamp(static_cast<int>(
        std::floor((z - radius - mn.z) / step_)), 0, rows_ - 1);
    const int rowMax = std::clamp(static_cast<int>(
        std::floor((z + radius - mn.z) / step_)), 0, rows_ - 1);
    float bestScore = 0.0f;
    bool found = false;
    for (int row = rowMin; row <= rowMax; ++row) {
        for (int col = colMin; col <= colMax; ++col) {
            const std::size_t c = static_cast<std::size_t>(row) * cols_ + col;
            const glm::vec2 center = cellCenter(col, row);
            const float dx = center.x - x;
            const float dz = center.y - z;
            const float dist = std::sqrt(dx * dx + dz * dz);
            const float proximity = 1.0f / (1.0f + 0.8f * dist /
                                             std::max(1.0f, radius));
            const float litter = c < cellLitterKg_.size() ? cellLitterKg_[c] : 0.0f;
            const float wood = c < cellDeadwoodKg_.size() ? cellDeadwoodKg_[c] : 0.0f;
            const float soil = c < cellSoilActivity_.size() ? cellSoilActivity_[c] : 0.0f;
            const float organic = c < cellOrganicCarbonKg_.size()
                ? cellOrganicCarbonKg_[c] : 0.0f;
            const float resource = litter + 0.65f * wood + 0.08f * organic +
                                   0.10f * soil + 0.03f;
            const float score = resource * proximity;
            if (score > bestScore) {
                bestScore = score;
                outCell = c;
                outPos = center;
                found = true;
            }
        }
    }
    return found;
}

bool InsectEcologyWorld::Impl::findNearbyPrey(
    const InsectIndividual& ind, const InvertebrateSpeciesProfile& p,
    float radius, std::size_t& outKind, std::size_t& outIndex,
    float& outDist) const {
    if (!(radius > 0.0f) ||
        (p.preySpeciesIds.empty() && preyIndices_.empty()))
        return false;
    const std::size_t s = ind.speciesIndex;
    if (s >= preyIndices_.size() || preyIndices_[s].empty()) return false;
    const auto& prey = preyIndices_[s];
    const float radius2 = radius * radius;
    float bestDist2 = radius2;
    bool found = false;
    for (std::size_t i = 0; i < state_.individuals.size(); ++i) {
        const InsectIndividual& other = state_.individuals[i];
        if (!other.active || other.id == ind.id) continue;
        if (other.speciesIndex >= profiles_.size()) continue;
        if (std::find(prey.begin(), prey.end(), other.speciesIndex) ==
            prey.end())
            continue;
        const float dx = other.position.x - ind.position.x;
        const float dz = other.position.y - ind.position.y;
        const float d2 = dx * dx + dz * dz;
        if (d2 < bestDist2 || (!found && d2 <= bestDist2)) {
            bestDist2 = d2;
            outKind = 0u;
            outIndex = i;
            outDist = std::sqrt(d2);
            found = true;
        }
    }
    for (std::size_t i = 0; i < state_.populations.size(); ++i) {
        const InsectPopulation& pop = state_.populations[i];
        if (!pop.active || pop.count == 0u) continue;
        if (std::find(prey.begin(), prey.end(), pop.speciesIndex) == prey.end())
            continue;
        const float dx = pop.center.x - ind.position.x;
        const float dz = pop.center.y - ind.position.y;
        const float d2 = dx * dx + dz * dz;
        if (d2 < bestDist2 || (!found && d2 <= bestDist2)) {
            bestDist2 = d2;
            outKind = 1u;
            outIndex = i;
            outDist = std::sqrt(d2);
            found = true;
        }
    }
    return found;
}

bool InsectEcologyWorld::Impl::choosePreyTarget(
    const InsectIndividual& ind, const InvertebrateSpeciesProfile& p,
    float& outDist, std::size_t& outKind, std::size_t& outIndex) const {
    return findNearbyPrey(ind, p, p.forageRangeMeters, outKind, outIndex,
                          outDist);
}

void InsectEcologyWorld::Impl::moveIndividual(
    InsectIndividual& ind, const InvertebrateSpeciesProfile& p,
    glm::vec2 target, float speed, float dt, InsectEnvironmentSample& env,
    bool& moved) {
    moved = false;
    if (!std::isfinite(target.x) || !std::isfinite(target.y)) return;
    glm::vec2 delta = target - ind.position;
    const float dist = glm::length(delta);
    if (dist < 1.0e-4f) return;
    const float moveSpeed = std::max(0.02f, finiteOr(speed, 1.0f));
    const float stepDist = moveSpeed * std::max(0.0f, dt) *
                           kInsectMotionSecondsPerYear;
    if (!(stepDist > 1.0e-5f)) return;
    ind.previousPosition = ind.position;
    const glm::vec2 dir = delta / dist;
    if (stepDist >= dist) {
        ind.position = target;
    } else {
        ind.position += dir * stepDist;
    }
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    ind.position.x = std::clamp(ind.position.x, mn.x + 0.05f, mx.x - 0.05f);
    ind.position.y = std::clamp(ind.position.y, mn.z + 0.05f, mx.z - 0.05f);
    ind.heading = dir;
    ind.velocity = dir * moveSpeed;
    ind.speedMps = moveSpeed;
    const std::size_t cell = cellIndex(ind.position.x, ind.position.y);
    if (cell < cellEnv_.size()) {
        env = cellEnv_[cell];
        ind.elevationMeters = env.elevationMeters;
        ind.groundNormal = env.normal;
    }
    if (p.hasWings && ind.behavior !=
        static_cast<std::uint8_t>(InvertebrateBehavior::Resting) &&
        ind.behavior != static_cast<std::uint8_t>(
            InvertebrateBehavior::SeekingShelter)) {
        const float alt = std::min(p.maxFlightAltitudeMeters,
            0.25f + 0.30f * clamp01(ind.energy) + 0.15f *
            std::sin(static_cast<float>(state_.stepsCompleted) * 0.7f +
                     static_cast<float>(ind.id % 17u)));
        ind.altitudeMeters = std::max(0.0f, alt);
    } else {
        ind.altitudeMeters = 0.0f;
    }
    moved = true;
}

void InsectEcologyWorld::Impl::visitFlower(
    InsectIndividual& ind, const InvertebrateSpeciesProfile& p,
    std::size_t cell, std::size_t plantSpecies,
    const InsectEnvironmentSample& env, float activity) {
    if (cell >= cellCount() || !p.isPollinator()) return;
    const std::size_t slotsPerCell = std::max<std::size_t>(
        1u, ecologySpeciesCount_);
    std::size_t slot = cell * slotsPerCell;
    float attract = 1.0f;
    if (ecologySpeciesCount_ > 0u && ecology_ && ecology_->valid()) {
        if (plantSpecies >= ecologySpeciesCount_) return;
        const auto& ep = ecology_->profiles();
        if (plantSpecies < ep.size() &&
            !ep[plantSpecies].hasFlowers())
            return;
        slot = cell * slotsPerCell + plantSpecies;
        if (plantSpecies < ep.size())
            attract = std::max(0.05f, ep[plantSpecies].flowerAttractiveness);
    }
    if (slot < state_.flowerResource.size()) {
        const float consume = std::min(state_.flowerResource[slot],
            (0.05f + 0.05f * p.nectarPreference) *
                (0.4f + 0.6f * activity) / std::max(0.2f, attract));
        state_.flowerResource[slot] = std::max(
            0.0f, state_.flowerResource[slot] - consume);
        ind.energy = clamp01(ind.energy + 0.10f + 0.12f * consume);
        ind.hydration = clamp01(ind.hydration + 0.05f);
    }
    ++ind.flowerVisits;
    state_.flowerVisitsTotal += 1.0;
    ++state_.flowerVisitsCount;
    if (cell < cellFlowerVisits_.size()) cellFlowerVisits_[cell] += 1.0f;
    float deposit = 0.0f;
    const int plantKey = static_cast<int>(plantSpecies);
    if (ind.carriedPollen > 0.05f && ind.lastFlowerSpecies == plantKey) {
        deposit = clamp01(ind.carriedPollen) * p.pollinationEfficiency *
                  (0.55f + 0.45f * p.flowerConstancy) * 0.22f;
        if (deposit > 0.0f) {
            queuePollination(cell, plantSpecies, deposit);
            ind.pollinationDeposited += deposit;
        }
    }
    ind.carriedPollen = 1.0f;
    ind.lastFlowerSpecies = plantKey;
    if (p.isHerbivore()) {
        const InsectEnvironmentSample& e = cell < cellEnv_.size()
            ? cellEnv_[cell] : env;
        feedIndividual(ind, p, cell, stepYears_, e);
    }
}

void InsectEcologyWorld::Impl::feedIndividual(
    InsectIndividual& ind, const InvertebrateSpeciesProfile& p,
    std::size_t cell, float dt, const InsectEnvironmentSample& env) {
    if (cell >= cellCount() || !(dt > 0.0f)) return;
    const float act = activityFactor(p, env);
    if (act <= 0.03f) return;
    const glm::vec2 center = cellCenter(
        static_cast<int>(cell) % cols_, static_cast<int>(cell) / cols_);
    if (p.isHerbivore()) {
        const float base = p.feedingRateKgPerDay * kDaysPerYear * dt *
            config_.herbivoryScale * act *
            (0.45f + 0.55f * clamp01(ind.health)) * 0.5f;
        if (base > 0.0f) {
            PendingImpact impact;
            impact.leaf = base * p.leafHerbivoryRate;
            impact.flower = base * p.flowerHerbivoryRate * 0.55f;
            impact.fruit = base * p.fruitHerbivoryRate * 0.55f;
            impact.root = clamp01(p.rootHerbivoryRate * dt * 0.25f *
                                  config_.herbivoryScale * act);
            const float pressure = impact.leaf + impact.flower + impact.fruit;
            ind.feedingPressureKg += pressure;
            queueImpact(cell, impact);
            if (impact.flower > 0.0f && ecologySpeciesCount_ > 0u) {
                const std::size_t slots = std::max<std::size_t>(
                    1u, ecologySpeciesCount_);
                const std::size_t baseSlot = cell * slots;
                for (std::size_t e = 0; e < ecologySpeciesCount_; ++e) {
                    const std::size_t slot = baseSlot + e;
                    if (slot < state_.flowerResource.size())
                        state_.flowerResource[slot] = std::max(0.0f,
                            state_.flowerResource[slot] -
                            std::min(state_.flowerResource[slot],
                                     impact.flower * 0.02f));
                }
            }
        }
    }
    if (p.isDecomposer()) {
        const float base = p.feedingRateKgPerDay * kDaysPerYear * dt *
            config_.decompositionScale * act *
            std::max(0.05f, p.decompositionRate) * 1.5f;
        if (base > 0.0f) {
            PendingImpact impact;
            impact.decomposeLitter = base * 0.70f;
            impact.decomposeDeadwood = base * 0.30f;
            impact.nutrientMineralized = base * p.mineralizationFraction * 0.5f;
            impact.organicCarbonDeposit = base * p.organicCarbonFraction * 0.5f;
            impact.soilDisturbance = clamp01(base * p.soilDisturbanceRate * 0.05f);
            queueImpact(cell, impact);
        }
    }
    (void)center;
}

void InsectEcologyWorld::Impl::killIndividual(std::size_t index,
                                               const char* cause) {
    if (index >= state_.individuals.size()) return;
    InsectIndividual& ind = state_.individuals[index];
    if (!ind.active) return;
    ind.active = false;
    ind.health = 0.0f;
    ++state_.deaths;
    (void)cause;
}

void InsectEcologyWorld::Impl::updateIndividuals(float dt) {
    if (state_.individuals.empty()) return;
    const std::size_t sCount = profiles_.size();
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    auto wanderTarget = [&](const InsectIndividual& ind,
                            const InvertebrateSpeciesProfile& p,
                            int step) {
        const std::uint64_t h = hashCombine(
            hashCombine(splitmix64(static_cast<std::uint64_t>(config_.seed) ^
                                   ind.id),
                        static_cast<std::uint64_t>(step + 1)),
            0x57414E444552ull);
        const float angle = hash01(h) * 2.0f * kPi;
        const float dist = p.homeRangeRadiusMeters *
                           (0.15f + 0.55f * hash01(hashCombine(h, 3u)));
        glm::vec2 target = ind.homeCenter +
            glm::vec2(std::cos(angle), std::sin(angle)) * dist;
        target.x = std::clamp(target.x, mn.x + 0.1f, mx.x - 0.1f);
        target.y = std::clamp(target.y, mn.z + 0.1f, mx.z - 0.1f);
        return target;
    };
    const int step = state_.stepsCompleted;
    for (std::size_t i = 0; i < state_.individuals.size(); ++i) {
        InsectIndividual& ind = state_.individuals[i];
        if (!ind.active) continue;
        if (ind.speciesIndex >= sCount ||
            !speciesEnabled(ind.speciesIndex)) {
            ind.active = false;
            continue;
        }
        const InvertebrateSpeciesProfile& p = profiles_[ind.speciesIndex];
        std::size_t cell = cellIndex(ind.position.x, ind.position.y);
        InsectEnvironmentSample env;
        if (cell < cellEnv_.size()) env = cellEnv_[cell];
        else sampleEnvironment(ind.position.x, ind.position.y, env);
        const float act = activityFactor(p, env);
        if (ind.flowerVisitCooldown > 0.0f)
            ind.flowerVisitCooldown = std::max(0.0f,
                                               ind.flowerVisitCooldown - dt);
        if (ind.activityTimer > 0.0f)
            ind.activityTimer = std::max(0.0f, ind.activityTimer - dt);
        ind.ageYears += dt;
        ind.feedingPressureKg *= std::max(0.0f, 1.0f - 2.0f * dt);
        const float maxAge = p.generationYears * 9.0f + 1.5f;
        if (ind.ageYears > maxAge) {
            killIndividual(i, "age");
            continue;
        }
        const std::uint64_t h = hashCombine(
            hashCombine(splitmix64(static_cast<std::uint64_t>(config_.seed) ^
                                   ind.id),
                        static_cast<std::uint64_t>(step + 1)),
            0x4D4F5254414Cull);
        const bool adverse = act < 0.10f;
        if (adverse) {
            ind.behavior = static_cast<std::uint8_t>(
                InvertebrateBehavior::SeekingShelter);
            ind.speedMps = 0.0f;
            ind.altitudeMeters = 0.0f;
            const glm::vec2 toHome = ind.homeCenter - ind.position;
            if (glm::length(toHome) > 1.5f) {
                bool moved = false;
                const float speed = p.hasWings ? p.flightSpeedMps * 0.45f
                                               : p.walkSpeedMps * 0.65f;
                moveIndividual(ind, p, ind.homeCenter, speed, dt, env, moved);
            }
            ind.stress = clamp01(ind.stress + (0.10f + 0.15f * (1.0f - act)) *
                                 dt * 4.0f);
            ind.energy = clamp01(ind.energy -
                                 (0.08f + 0.10f * (1.0f - act)) * dt * 2.0f);
            ind.health = clamp01(ind.health -
                                 (0.02f + 0.05f * ind.stress) * dt * 2.0f);
            if (ind.energy <= 0.0f || ind.health <= 0.0f) {
                killIndividual(i, "winter");
            }
            continue;
        }
        ind.stress = clamp01(ind.stress +
            ((1.0f - act) * 0.22f - 0.35f * act) * dt * 3.0f);
        const float drain = (0.12f + 0.20f * act) * dt * 2.0f;
        ind.energy = clamp01(ind.energy - drain);
        ind.hydration = clamp01(ind.hydration -
            (0.08f + 0.10f * act) * dt * 1.5f);
        if (ind.hydration < 0.10f) {
            ind.health = clamp01(ind.health - 0.12f * dt * 4.0f);
        }
        const float mortalityProb = p.mortalityRate * dt *
            (0.55f + 1.8f * ind.stress + 0.8f * (1.0f - act));
        if (hash01(h) < mortalityProb) {
            killIndividual(i, "mortality");
            continue;
        }

        auto updatePositionCell = [&]() {
            cell = cellIndex(ind.position.x, ind.position.y);
            if (cell < cellEnv_.size()) env = cellEnv_[cell];
        };

        if (p.isPollinator()) {
            if (ind.behavior == static_cast<std::uint8_t>(
                    InvertebrateBehavior::ReturningToNest)) {
                const float distHome = glm::length(
                    ind.homeCenter - ind.position);
                if (distHome <= 1.5f) {
                    ind.behavior = static_cast<std::uint8_t>(
                        InvertebrateBehavior::Foraging);
                    ind.energy = clamp01(ind.energy + 0.12f);
                    ind.health = clamp01(ind.health + 0.03f);
                    ind.carriedPollen = 0.0f;
                    ind.flowerVisitCooldown = 0.015f;
                } else {
                    bool moved = false;
                    const float speed = p.hasWings ? p.flightSpeedMps
                                                   : p.walkSpeedMps;
                    moveIndividual(ind, p, ind.homeCenter, speed, dt, env,
                                   moved);
                }
                continue;
            }
            if (ind.carriedPollen > 0.5f && ind.flowerVisits >= 3.0f &&
                ind.energy > 0.55f) {
                ind.behavior = static_cast<std::uint8_t>(
                    InvertebrateBehavior::ReturningToNest);
                ind.targetEntityId = 0u;
                ind.targetPosition = ind.homeCenter;
                continue;
            }
            bool needTarget = ind.flowerVisitCooldown <= 0.0f ||
                glm::length(ind.targetPosition - ind.position) <= 1.2f;
            if (needTarget) {
                std::size_t outCell = 0u, outPlant = 0u;
                glm::vec2 outPos{0.0f};
                const auto& compatible = hostPlantIndices_[ind.speciesIndex];
                if (chooseFlowerTarget(ind.position.x, ind.position.y,
                                       p.forageRangeMeters, p, compatible,
                                       outCell, outPlant, outPos)) {
                    ind.targetPosition = outPos;
                    ind.targetEntityId = outCell;
                    ind.targetSpeciesIndex = static_cast<std::uint32_t>(outPlant);
                    ind.behavior = static_cast<std::uint8_t>(
                        p.category == InvertebrateCategory::ButterflyMoth
                            ? InvertebrateBehavior::MovingBetweenPatches
                            : InvertebrateBehavior::Foraging);
                } else {
                    ind.targetPosition = wanderTarget(ind, p, step);
                    ind.targetEntityId = 0xFFFFFFFFFFFFFFFFull;
                    ind.behavior = static_cast<std::uint8_t>(
                        InvertebrateBehavior::MovingBetweenPatches);
                }
            }
            const float distTarget = glm::length(ind.targetPosition -
                                                 ind.position);
            if (distTarget > 0.8f) {
                bool moved = false;
                const float speed = p.hasWings ? p.flightSpeedMps
                                               : p.walkSpeedMps;
                moveIndividual(ind, p, ind.targetPosition, speed, dt, env,
                               moved);
                updatePositionCell();
            }
            if (glm::length(ind.targetPosition - ind.position) <= 1.5f &&
                ind.targetEntityId != 0xFFFFFFFFFFFFFFFFull) {
                const std::size_t targetCell = static_cast<std::size_t>(
                    ind.targetEntityId);
                if (targetCell < cellCount()) {
                    visitFlower(ind, p, targetCell,
                                ind.targetSpeciesIndex, env, act);
                }
                ind.targetEntityId = 0xFFFFFFFFFFFFFFFFull;
                ind.flowerVisitCooldown = 0.012f;
            }
        } else if (p.isPredator()) {
            std::size_t kind = 0u, index = 0u;
            float dist = 0.0f;
            if (findNearbyPrey(ind, p, p.forageRangeMeters, kind, index,
                               dist)) {
                const glm::vec2 target = kind == 0u &&
                        index < state_.individuals.size()
                    ? state_.individuals[index].position
                    : index < state_.populations.size()
                        ? state_.populations[index].center
                        : ind.position;
                ind.targetPosition = target;
                ind.targetEntityId = index;
                ind.targetSpeciesIndex = static_cast<std::uint32_t>(kind);
                ind.behavior = static_cast<std::uint8_t>(
                    InvertebrateBehavior::HuntingPrey);
                if (dist > 1.2f) {
                    bool moved = false;
                    const float speed = p.hasWings ? p.flightSpeedMps
                                                   : p.walkSpeedMps;
                    moveIndividual(ind, p, target, speed, dt, env, moved);
                    updatePositionCell();
                }
                std::size_t hitKind = 0u, hitIndex = 0u;
                float hitDist = 0.0f;
                if (findNearbyPrey(ind, p, 4.0f, hitKind, hitIndex,
                                   hitDist)) {
                    if (hitKind == 0u &&
                        hitIndex < state_.individuals.size()) {
                        InsectIndividual& prey = state_.individuals[hitIndex];
                        if (prey.active) {
                            prey.health = clamp01(prey.health -
                                p.predationRate * 8.0f * dt * act);
                            prey.stress = clamp01(prey.stress + 0.25f * dt);
                            ind.energy = clamp01(ind.energy + 0.10f * act);
                            if (prey.health <= 0.02f) {
                                const float biomass = prey.speciesIndex <
                                        profiles_.size()
                                    ? profiles_[prey.speciesIndex].bodyMassKg
                                    : 0.0f;
                                killIndividual(hitIndex, "predation");
                                state_.predationBiomassTotal += biomass;
                                state_.foodWebTransfers += 1.0;
                                ind.energy = clamp01(ind.energy + 0.25f);
                                ind.health = clamp01(ind.health + 0.05f);
                            }
                        }
                    } else if (hitKind == 1u &&
                               hitIndex < state_.populations.size()) {
                        InsectPopulation& pop = state_.populations[hitIndex];
                        if (pop.active && pop.count > 0u &&
                            pop.speciesIndex < sCount) {
                            const InvertebrateSpeciesProfile& preyP =
                                profiles_[pop.speciesIndex];
                            const float fraction = std::min(0.08f,
                                p.predationRate * dt * 1.5f * act);
                            std::uint32_t killed = static_cast<std::uint32_t>(
                                std::floor(static_cast<float>(pop.count) *
                                           fraction));
                            if (killed == 0u && fraction > 0.01f) killed = 1u;
                            killed = std::min(killed, pop.count);
                            if (killed > 0u) {
                                pop.count -= killed;
                                pop.totalBiomassKg = static_cast<float>(
                                    pop.count) * preyP.bodyMassKg;
                                const float biomass = static_cast<float>(
                                    killed) * preyP.bodyMassKg;
                                state_.predationBiomassTotal += biomass;
                                state_.foodWebTransfers += 1.0;
                                ind.energy = clamp01(ind.energy +
                                    std::min(0.35f, 0.05f + biomass * 200.0f));
                                if (pop.count == 0u) pop.active = false;
                            }
                        }
                    }
                }
            } else {
                ind.behavior = static_cast<std::uint8_t>(
                    InvertebrateBehavior::Resting);
                ind.speedMps = 0.0f;
                ind.altitudeMeters = 0.0f;
            }
        } else if (p.isHerbivore()) {
            if (ind.activityTimer > 0.0f) {
                ind.behavior = static_cast<std::uint8_t>(
                    InvertebrateBehavior::Feeding);
                feedIndividual(ind, p, cell, dt, env);
                ind.speedMps = 0.0f;
            } else {
                std::size_t outCell = 0u;
                glm::vec2 outPos{0.0f};
                if (chooseHostPlantTarget(ind.position.x, ind.position.y,
                                          p.forageRangeMeters,
                                          hostPlantIndices_[ind.speciesIndex],
                                          outCell, outPos)) {
                    ind.targetPosition = outPos;
                    ind.targetEntityId = outCell;
                    ind.behavior = static_cast<std::uint8_t>(
                        InvertebrateBehavior::Feeding);
                    const float distTarget = glm::length(
                        ind.targetPosition - ind.position);
                    if (distTarget > 1.2f) {
                        bool moved = false;
                        const float speed = p.hasWings ? p.flightSpeedMps
                                                       : p.walkSpeedMps;
                        moveIndividual(ind, p, ind.targetPosition, speed, dt,
                                       env, moved);
                        updatePositionCell();
                    } else {
                        feedIndividual(ind, p, cell, dt, env);
                        ind.activityTimer = 0.05f;
                    }
                } else {
                    ind.behavior = static_cast<std::uint8_t>(
                        InvertebrateBehavior::MovingBetweenPatches);
                    ind.targetPosition = wanderTarget(ind, p, step);
                    bool moved = false;
                    moveIndividual(ind, p, ind.targetPosition,
                                   p.hasWings ? p.flightSpeedMps
                                              : p.walkSpeedMps,
                                   dt, env, moved);
                    updatePositionCell();
                }
            }
        } else if (p.isDecomposer()) {
            if (ind.activityTimer > 0.0f) {
                ind.behavior = static_cast<std::uint8_t>(
                    InvertebrateBehavior::Scavenging);
                feedIndividual(ind, p, cell, dt, env);
                ind.speedMps = 0.0f;
            } else {
                std::size_t outCell = 0u;
                glm::vec2 outPos{0.0f};
                if (chooseDecomposerTarget(ind.position.x, ind.position.y,
                                           p.forageRangeMeters, outCell,
                                           outPos)) {
                    ind.targetPosition = outPos;
                    ind.targetEntityId = outCell;
                    ind.behavior = static_cast<std::uint8_t>(
                        InvertebrateBehavior::Scavenging);
                    const float distTarget = glm::length(
                        ind.targetPosition - ind.position);
                    if (distTarget > 1.2f) {
                        bool moved = false;
                        const float speed = p.hasWings ? p.flightSpeedMps
                                                       : p.walkSpeedMps;
                        moveIndividual(ind, p, ind.targetPosition, speed, dt,
                                       env, moved);
                        updatePositionCell();
                    } else {
                        feedIndividual(ind, p, cell, dt, env);
                        ind.activityTimer = 0.06f;
                    }
                } else {
                    ind.behavior = static_cast<std::uint8_t>(
                        InvertebrateBehavior::Resting);
                    ind.speedMps = 0.0f;
                }
            }
        } else {
            ind.behavior = static_cast<std::uint8_t>(
                InvertebrateBehavior::MovingBetweenPatches);
            if (glm::length(ind.targetPosition - ind.position) <= 1.2f)
                ind.targetPosition = wanderTarget(ind, p, step);
            bool moved = false;
            moveIndividual(ind, p, ind.targetPosition,
                           p.hasWings ? p.flightSpeedMps : p.walkSpeedMps,
                           dt, env, moved);
            updatePositionCell();
        }
        if (ind.energy <= 0.0f || ind.health <= 0.0f) {
            killIndividual(i, "starvation");
            continue;
        }
        if (ind.energy > 0.55f && ind.hydration > 0.45f) {
            ind.health = clamp01(ind.health + 0.04f * dt * act * 4.0f);
        }
        if (ind.hydration < 0.25f && p.isPollinator()) {
            // Pollinators seek moisture in nearby flowering habitat.
            ind.hydration = clamp01(ind.hydration + 0.06f * act);
        }
    }
    state_.individuals.erase(std::remove_if(state_.individuals.begin(),
        state_.individuals.end(),
        [](const InsectIndividual& ind) { return !ind.active; }),
        state_.individuals.end());
}

// ── Colonies, aggregated populations, soil and mycorrhizal network ────────
void InsectEcologyWorld::Impl::updateColonies(float dt) {
    if (state_.colonies.empty() || !config_.coloniesEnabled) return;
    const std::size_t sCount = profiles_.size();
    const std::size_t initialCount = state_.colonies.size();
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    for (std::size_t i = 0; i < initialCount; ++i) {
        InsectColony& col = state_.colonies[i];
        if (!col.active) continue;
        if (col.speciesIndex >= sCount ||
            !speciesEnabled(col.speciesIndex)) {
            col.active = false;
            continue;
        }
        const InvertebrateSpeciesProfile& p = profiles_[col.speciesIndex];
        std::size_t cell = cellIndex(col.nestPosition.x, col.nestPosition.y);
        InsectEnvironmentSample env;
        if (cell < cellEnv_.size()) env = cellEnv_[cell];
        else sampleEnvironment(col.nestPosition.x, col.nestPosition.y, env);
        const float act = activityFactor(p, env);
        col.ageYears += dt;
        if (act < 0.12f) {
            col.dormant = true;
            col.activityLevel = 0.0f;
            col.behavior = static_cast<std::uint8_t>(
                InvertebrateBehavior::Resting);
            const float loss = col.workers * p.colonyMortalityRate *
                (1.2f - 0.5f * p.overwinteringSurvival) * dt * 2.0f;
            col.workers = std::max(0.0f, col.workers - loss);
            col.workersLostTotal += loss;
            col.brood = std::max(0.0f, col.brood -
                col.brood * 0.25f * dt);
            col.foodReserves = std::max(0.0f,
                col.foodReserves * (1.0f - 0.05f * dt));
            col.nectarReserves = std::min(col.foodReserves,
                col.nectarReserves * (1.0f - 0.05f * dt));
            col.pollenReserves = std::min(col.foodReserves,
                col.pollenReserves * (1.0f - 0.05f * dt));
            col.stress = clamp01(col.stress + 0.05f * dt);
            if (col.workers < 0.5f) {
                col.active = false;
                ++state_.deaths;
            }
            continue;
        }
        col.dormant = false;
        col.activityLevel = clamp01(act * (0.45f + 0.55f * col.health) *
            (0.65f + 0.35f * std::min(1.0f, col.workers / 80.0f)));
        col.behavior = static_cast<std::uint8_t>(
            InvertebrateBehavior::ColonyForaging);
        float foodGain = 0.0f;
        bool foundForage = false;
        std::size_t targetCell = 0u;
        std::size_t targetPlant = 0u;
        glm::vec2 targetPos{0.0f};
        if (p.isPollinator()) {
            const auto& compatible = hostPlantIndices_[col.speciesIndex];
            if (chooseFlowerTarget(col.nestPosition.x, col.nestPosition.y,
                                   col.foragingRadiusMeters, p, compatible,
                                   targetCell, targetPlant, targetPos)) {
                const std::size_t slotsPerCell = std::max<std::size_t>(
                    1u, ecologySpeciesCount_);
                const std::size_t slot = ecologySpeciesCount_ > 0u
                    ? targetCell * slotsPerCell + targetPlant
                    : targetCell * slotsPerCell;
                const float res = slot < state_.flowerResource.size()
                    ? clamp01(state_.flowerResource[slot]) : 0.0f;
                if (res > 0.02f) {
                    foundForage = true;
                    const float gain = col.workers * p.colonyForageRate * dt *
                        2.2f * act * (0.35f + 0.65f * res) *
                        (0.5f + 0.5f * col.health);
                    foodGain = std::max(0.0f, gain);
                    if (slot < state_.flowerResource.size()) {
                        state_.flowerResource[slot] = std::max(0.0f,
                            state_.flowerResource[slot] -
                            std::min(state_.flowerResource[slot],
                                     0.02f + foodGain * 0.02f));
                    }
                    const float deposit = foodGain * p.pollinationEfficiency *
                                          0.35f;
                    if (deposit > 0.0f) {
                        queuePollination(targetCell, targetPlant, deposit);
                        col.pollinationDepositedTotal += deposit;
                    }
                    state_.flowerVisitsTotal += 1.0;
                    ++state_.flowerVisitsCount;
                    if (targetCell < cellFlowerVisits_.size())
                        cellFlowerVisits_[targetCell] += 1.0f;
                }
            }
        }
        if (!foundForage && (p.isPredator() || p.isDecomposer())) {
            // Ants and predatory colonies forage prey and decomposer resources
            // within their territory (bounded, aggregated workers).
            if (p.isPredator()) {
                const auto& preyList = preyIndices_[col.speciesIndex];
                for (InsectPopulation& pop : state_.populations) {
                    if (!pop.active || pop.count == 0u) continue;
                    if (std::find(preyList.begin(), preyList.end(),
                                  pop.speciesIndex) == preyList.end())
                        continue;
                    const float dx = pop.center.x - col.nestPosition.x;
                    const float dz = pop.center.y - col.nestPosition.y;
                    if (dx * dx + dz * dz >
                        col.foragingRadiusMeters * col.foragingRadiusMeters)
                        continue;
                    const InvertebrateSpeciesProfile& preyP =
                        profiles_[pop.speciesIndex];
                    const float frac = std::min(0.06f,
                        p.predationRate * dt * act * 1.2f);
                    std::uint32_t killed = static_cast<std::uint32_t>(
                        std::floor(static_cast<float>(pop.count) * frac));
                    if (killed == 0u && frac > 0.02f) killed = 1u;
                    killed = std::min(killed, pop.count);
                    if (killed == 0u) continue;
                    pop.count -= killed;
                    pop.totalBiomassKg = static_cast<float>(pop.count) *
                                         preyP.bodyMassKg;
                    const float biomass = static_cast<float>(killed) *
                                          preyP.bodyMassKg;
                    state_.predationBiomassTotal += biomass;
                    state_.foodWebTransfers += 1.0;
                    foodGain += std::min(1.5f, 0.05f + biomass * 150.0f);
                    foundForage = true;
                    if (pop.count == 0u) pop.active = false;
                    break;
                }
            }
            if (!foundForage) {
                std::size_t decCell = 0u;
                glm::vec2 decPos{0.0f};
                if (chooseDecomposerTarget(col.nestPosition.x,
                                           col.nestPosition.y,
                                           col.foragingRadiusMeters, decCell,
                                           decPos)) {
                    foundForage = true;
                    foodGain = col.workers * p.colonyForageRate * dt * 1.6f *
                               act * (0.4f + 0.6f *
                                   (decCell < cellSoilActivity_.size()
                                        ? cellSoilActivity_[decCell] : 0.2f));
                    const float scavengeKg = foodGain * 0.015f;
                    PendingImpact impact;
                    impact.decomposeLitter = scavengeKg * 0.7f;
                    impact.decomposeDeadwood = scavengeKg * 0.3f;
                    impact.nutrientMineralized = scavengeKg * 0.05f;
                    impact.organicCarbonDeposit = scavengeKg * 0.2f;
                    impact.soilDisturbance = clamp01(scavengeKg * 0.5f);
                    queueImpact(decCell, impact);
                }
            }
        }
        if (!foundForage && !p.isPollinator() && !p.isPredator() &&
            !p.isDecomposer()) {
            foodGain = col.workers * p.colonyForageRate * dt * 0.8f * act *
                       clamp01(env.habitatSuitability);
        }
        if (foundForage && foodGain > 0.0f) {
            col.foodCollectedTotalKg += foodGain;
            col.nectarReserves += foodGain * 0.55f;
            col.pollenReserves += foodGain * 0.45f;
            col.foodReserves = std::min(col.foodCapacity,
                col.foodReserves + foodGain);
        }
        // Metabolic upkeep and brood/worker recruitment.
        const float upkeep = (1.0f + col.workers * 0.01f) * dt * 4.0f *
                             (0.6f + 0.4f * act);
        const float consumedFood = std::min(col.foodReserves, upkeep);
        col.foodReserves -= consumedFood;
        const float foodRatio = upkeep > 1.0e-5f ? consumedFood / upkeep : 1.0f;
        if (col.foodReserves > 1.0e-4f) {
            const float nectarShare = col.nectarReserves /
                std::max(1.0e-4f, col.nectarReserves + col.pollenReserves);
            col.nectarReserves = col.foodReserves * nectarShare;
            col.pollenReserves = col.foodReserves * (1.0f - nectarShare);
        } else {
            col.nectarReserves = 0.0f;
            col.pollenReserves = 0.0f;
        }
        const float stressFood = clamp01(1.0f - foodRatio);
        col.stress = clamp01(col.stress +
            ((1.0f - act) * 0.28f + stressFood * 0.45f - 0.22f * act) *
                dt * 3.0f);
        if (foodRatio > 0.65f) {
            const float broodTarget = col.workers * 0.22f;
            if (col.brood < broodTarget) {
                const float add = std::min(broodTarget - col.brood,
                    p.colonyBroodRate * col.workers * dt * 2.0f * act);
                col.brood += std::max(0.0f, add);
                col.foodReserves = std::max(0.0f,
                    col.foodReserves - add * 0.015f);
            }
            if (col.brood > 1.0f && col.foodReserves > 1.0f &&
                col.workers < p.colonyMaxWorkers) {
                const float newWorkers = std::min(
                    col.brood, std::min(
                        col.workers * p.colonyBroodRate * dt * 2.0f,
                        p.colonyMaxWorkers - col.workers));
                if (newWorkers > 0.0f) {
                    col.workers += newWorkers;
                    col.brood = std::max(0.0f, col.brood - newWorkers);
                    col.foodReserves = std::max(0.0f,
                        col.foodReserves - newWorkers * 0.03f);
                    state_.births += static_cast<std::uint64_t>(
                        std::max(0.0f, std::floor(newWorkers)));
                }
            }
        } else {
            col.brood = std::max(0.0f, col.brood -
                col.brood * 0.30f * dt * (1.0f - foodRatio));
        }
        const float loss = col.workers * p.colonyMortalityRate * dt *
            (0.65f + 1.6f * col.stress + 0.5f * (1.0f - act));
        col.workers = std::max(0.0f, col.workers - loss);
        col.workersLostTotal += loss;
        col.health = clamp01(col.health +
            (0.09f * act - 0.12f * col.stress -
             0.10f * stressFood) * dt * 3.0f);
        if (col.workers < 0.5f || col.health <= 0.01f) {
            col.active = false;
            ++state_.deaths;
            continue;
        }
        // Colony fission/swarming when mature, food-rich and space remains.
        if (col.workers >= p.colonyMaxWorkers * p.colonySwarmThreshold &&
            col.foodReserves > col.foodCapacity * 0.45f &&
            static_cast<int>(state_.colonies.size()) < config_.maxColonies) {
            const std::uint64_t h = splitmix64(
                static_cast<std::uint64_t>(config_.seed) ^
                (col.id * 0x9E3779B97F4A7C15ull) ^
                static_cast<std::uint64_t>(state_.stepsCompleted + 1));
            const float ang = hash01(h) * 2.0f * kPi;
            const float dist = std::clamp(col.foragingRadiusMeters *
                (0.20f + 0.25f * hash01(hashCombine(h, 3u))),
                4.0f, 0.5f * col.foragingRadiusMeters);
            glm::vec2 nest = col.nestPosition +
                glm::vec2(std::cos(ang), std::sin(ang)) * dist;
            nest.x = std::clamp(nest.x, mn.x + 1.0f, mx.x - 1.0f);
            nest.y = std::clamp(nest.y, mn.z + 1.0f, mx.z - 1.0f);
            InsectColony daughter;
            daughter.id = state_.nextColonyId++;
            daughter.speciesIndex = col.speciesIndex;
            daughter.regionIndex = static_cast<std::uint32_t>(
                regionIndex(nest.x, nest.y));
            daughter.nestPosition = nest;
            daughter.center = nest;
            const std::size_t dcell = cellIndex(nest.x, nest.y);
            daughter.nestElevationMeters = dcell < cellEnv_.size()
                ? cellEnv_[dcell].elevationMeters : col.nestElevationMeters;
            daughter.workers = std::max(1.0f, col.workers * 0.42f);
            daughter.reproductiveIndividuals = 1.0f;
            daughter.brood = std::max(1.0f, col.brood * 0.40f);
            daughter.foodCapacity = p.colonyFoodCapacity;
            daughter.foodReserves = col.foodReserves * 0.42f;
            daughter.nectarReserves = col.nectarReserves * 0.42f;
            daughter.pollenReserves = col.pollenReserves * 0.42f;
            daughter.health = clamp01(col.health * 0.92f);
            daughter.foragingRadiusMeters = p.colonyForagingRadiusMeters;
            daughter.territoryRadiusMeters = p.colonyForagingRadiusMeters;
            daughter.activityLevel = col.activityLevel;
            daughter.behavior = static_cast<std::uint8_t>(
                InvertebrateBehavior::ColonyForaging);
            daughter.representation = static_cast<std::uint8_t>(
                InvertebrateRepresentation::Colony);
            daughter.active = true;
            col.workers *= 0.58f;
            col.brood *= 0.60f;
            col.foodReserves *= 0.58f;
            col.nectarReserves *= 0.58f;
            col.pollenReserves *= 0.58f;
            col.swarmTimer = 0.20f;
            state_.colonies.push_back(daughter);
            ++state_.colonySwarms;
            state_.foodWebTransfers += 0.0;
        }
    }
    state_.colonies.erase(std::remove_if(state_.colonies.begin(),
        state_.colonies.end(),
        [](const InsectColony& c) { return !c.active; }),
        state_.colonies.end());
}

void InsectEcologyWorld::Impl::updatePopulations(float dt) {
    if (state_.populations.empty()) return;
    const std::size_t sCount = profiles_.size();
    const float cellArea = cellAreaKm2();
    for (std::size_t i = 0; i < state_.populations.size(); ++i) {
        InsectPopulation& pop = state_.populations[i];
        if (!pop.active || pop.count == 0u) continue;
        if (pop.speciesIndex >= sCount ||
            !speciesEnabled(pop.speciesIndex)) {
            pop.active = false;
            continue;
        }
        const InvertebrateSpeciesProfile& p = profiles_[pop.speciesIndex];
        std::size_t cell = cellIndex(pop.center.x, pop.center.y);
        InsectEnvironmentSample env;
        if (cell < cellEnv_.size()) env = cellEnv_[cell];
        else sampleEnvironment(pop.center.x, pop.center.y, env);
        const float act = activityFactor(p, env);
        const float count = static_cast<float>(pop.count);
        float stepPressure = 0.0f;
        if (act > 0.04f) {
            if (p.isHerbivore()) {
                const float base = p.feedingRateKgPerDay * kDaysPerYear * dt *
                    config_.herbivoryScale * act * count * 0.5f *
                    (0.45f + 0.55f * clamp01(pop.meanHealth));
                if (base > 0.0f) {
                    PendingImpact impact;
                    impact.leaf = base * p.leafHerbivoryRate;
                    impact.flower = base * p.flowerHerbivoryRate * 0.55f;
                    impact.fruit = base * p.fruitHerbivoryRate * 0.55f;
                    impact.root = clamp01(p.rootHerbivoryRate * dt * 0.25f *
                                          config_.herbivoryScale * act);
                    stepPressure = impact.leaf + impact.flower + impact.fruit;
                    queueImpact(cell, impact);
                }
            }
            if (p.isPollinator()) {
                std::size_t outCell = 0u, outPlant = 0u;
                glm::vec2 outPos{0.0f};
                if (chooseFlowerTarget(pop.center.x, pop.center.y,
                                       p.forageRangeMeters, p,
                                       hostPlantIndices_[pop.speciesIndex],
                                       outCell, outPlant, outPos)) {
                    const float visitors = std::min(count, 50.0f);
                    const float deposit = std::min(0.20f,
                        visitors * p.pollinationEfficiency * 0.004f * act);
                    queuePollination(outCell, outPlant, deposit);
                    pop.pollinationDeposited += deposit;
                    state_.flowerVisitsTotal += static_cast<double>(visitors);
                    state_.flowerVisitsCount += static_cast<std::uint64_t>(
                        std::max(0.0f, std::floor(visitors)));
                    if (outCell < cellFlowerVisits_.size())
                        cellFlowerVisits_[outCell] += visitors;
                    const std::size_t slotsPerCell = std::max<std::size_t>(
                        1u, ecologySpeciesCount_);
                    const std::size_t slot = ecologySpeciesCount_ > 0u
                        ? outCell * slotsPerCell + outPlant
                        : outCell * slotsPerCell;
                    if (slot < state_.flowerResource.size())
                        state_.flowerResource[slot] = std::max(0.0f,
                            state_.flowerResource[slot] -
                            std::min(state_.flowerResource[slot],
                                     visitors * 0.0015f));
                }
            }
            if (p.isDecomposer()) {
                const float base = p.feedingRateKgPerDay * kDaysPerYear * dt *
                    config_.decompositionScale * act * count *
                    std::max(0.05f, p.decompositionRate) * 1.5f;
                if (base > 0.0f) {
                    PendingImpact impact;
                    impact.decomposeLitter = base * 0.70f;
                    impact.decomposeDeadwood = base * 0.30f;
                    impact.nutrientMineralized =
                        base * p.mineralizationFraction * 0.5f;
                    impact.organicCarbonDeposit =
                        base * p.organicCarbonFraction * 0.5f;
                    impact.soilDisturbance =
                        clamp01(base * p.soilDisturbanceRate * 0.05f);
                    queueImpact(cell, impact);
                }
            }
            if (p.isPredator()) {
                const auto& preyList = preyIndices_[pop.speciesIndex];
                for (InsectPopulation& prey : state_.populations) {
                    if (&prey == &pop || !prey.active || prey.count == 0u)
                        continue;
                    if (std::find(preyList.begin(), preyList.end(),
                                  prey.speciesIndex) == preyList.end())
                        continue;
                    const float dx = prey.center.x - pop.center.x;
                    const float dz = prey.center.y - pop.center.y;
                    if (dx * dx + dz * dz >
                        p.forageRangeMeters * p.forageRangeMeters)
                        continue;
                    const float frac = std::min(0.08f,
                        p.predationRate * dt * 1.5f * act);
                    std::uint32_t killed = static_cast<std::uint32_t>(
                        std::floor(static_cast<float>(prey.count) * frac));
                    if (killed == 0u && frac > 0.02f) killed = 1u;
                    killed = std::min(killed, prey.count);
                    if (killed == 0u) continue;
                    const InvertebrateSpeciesProfile& preyP =
                        profiles_[prey.speciesIndex];
                    prey.count -= killed;
                    prey.totalBiomassKg = static_cast<float>(prey.count) *
                                          preyP.bodyMassKg;
                    const float biomass = static_cast<float>(killed) *
                                          preyP.bodyMassKg;
                    state_.predationBiomassTotal += biomass;
                    state_.foodWebTransfers += 1.0;
                    pop.meanEnergy = clamp01(pop.meanEnergy +
                        std::min(0.25f, 0.04f + biomass * 150.0f));
                    if (prey.count == 0u) prey.active = false;
                    break;
                }
            }
        }
        pop.feedingPressureKg = pop.feedingPressureKg *
            std::max(0.0f, 1.0f - 2.0f * dt) + stepPressure;
        // Population dynamics with bounded logistic growth.
        float hostFactor = 0.5f;
        if (ecology_ && ecology_->valid()) {
            const std::size_t hosts = hostPlantIndices_[pop.speciesIndex].size();
            if (hosts > 0u) {
                float b = 0.0f;
                for (std::uint32_t e : hostPlantIndices_[pop.speciesIndex]) {
                    const std::size_t slot = cell * ecologySpeciesCount_ + e;
                    if (slot < cellPlantBiomass_.size())
                        b = std::max(b, cellPlantBiomass_[slot]);
                }
                hostFactor = clamp01(b / 1.5f);
            }
        } else {
            hostFactor = clamp01(cellFlowerAvailability_[cell] * 1.5f);
        }
        if (p.isDecomposer()) {
            hostFactor = clamp01(0.25f + 0.75f *
                ((cellLitterKg_[cell] + cellDeadwoodKg_[cell]) / 2.0f));
        }
        const float baseCarry = std::max(4.0f,
            p.baseDensityPerSquareKm * cellArea * 4.0f);
        const float cap = std::max(1.0f, std::min(
            p.maxPopulationPerCell * 0.5f, baseCarry) *
            (0.25f + 0.75f * hostFactor) *
            (0.5f + 0.5f * clamp01(env.habitatSuitability)));
        float births = 0.0f;
        float deaths = 0.0f;
        if (act > 0.04f) {
            const float r = p.growthRate * act * 1.5f *
                (1.0f - count / std::max(1.0f, cap));
            if (r > 0.0f) births = count * r * dt;
            deaths = count * p.mortalityRate * dt * 1.5f *
                (0.5f + 1.5f * pop.meanStress + 0.5f * (1.0f - act));
            pop.meanEnergy = clamp01(pop.meanEnergy +
                (p.isPollinator() ? 0.10f : 0.04f) * act * dt * 4.0f -
                0.05f * dt * 2.0f);
            pop.meanHealth = clamp01(pop.meanHealth +
                (0.04f * act - 0.06f * pop.meanStress) * dt * 4.0f);
        } else {
            deaths = count * std::max(0.05f, p.mortalityRate * 0.35f) *
                     dt * 2.0f;
            pop.meanEnergy = clamp01(pop.meanEnergy - 0.10f * dt * 4.0f);
            pop.meanHealth = clamp01(pop.meanHealth - 0.05f * dt * 4.0f);
        }
        pop.meanStress = clamp01(pop.meanStress +
            ((1.0f - act) * 0.25f - 0.20f * act) * dt * 3.0f);
        pop.reproductionAccumulator += births - deaths;
        if (pop.reproductionAccumulator >= 1.0f) {
            const std::uint32_t add = static_cast<std::uint32_t>(
                std::floor(pop.reproductionAccumulator));
            pop.reproductionAccumulator -= static_cast<float>(add);
            const std::uint32_t maxCount = static_cast<std::uint32_t>(
                std::max(1.0f, std::min(
                    p.maxPopulationPerCell,
                    std::max(cap * 1.5f, 4.0f))));
            const std::uint32_t newCount = std::min(
                maxCount, pop.count + add);
            state_.births += newCount - pop.count;
            pop.count = newCount;
        } else if (pop.reproductionAccumulator <= -1.0f) {
            const std::uint32_t sub = static_cast<std::uint32_t>(
                std::floor(-pop.reproductionAccumulator));
            pop.reproductionAccumulator += static_cast<float>(sub);
            const std::uint32_t lost = std::min(pop.count, sub);
            pop.count -= lost;
            state_.deaths += lost;
        }
        if (pop.count == 0u) {
            pop.active = false;
            continue;
        }
        pop.totalBiomassKg = static_cast<float>(pop.count) * p.bodyMassKg;
        pop.meanAgeYears += dt * (p.maturityYears < p.generationYears
            ? 0.5f : 1.0f);
        pop.elevationMeters = env.elevationMeters;
        pop.cellCol = static_cast<int>(cell) % cols_;
        pop.cellRow = static_cast<int>(cell) / cols_;
        if (pop.meanHealth <= 0.01f) pop.active = false;
    }
    state_.populations.erase(std::remove_if(state_.populations.begin(),
        state_.populations.end(),
        [](const InsectPopulation& p) { return !p.active; }),
        state_.populations.end());
}

void InsectEcologyWorld::Impl::updateSoil(float dt, float elapsed) {
    (void)dt;
    if (!(elapsed > 0.0f) || !config_.soilProcessesEnabled) return;
    const std::size_t cells = cellCount();
    const std::size_t sCount = profiles_.size();
    if (state_.soilCells.size() != cells) return;
    if (cellDecompositionRatePersistent_.size() != cells)
        cellDecompositionRatePersistent_.assign(cells, 0.0f);
    // Staggered bounded soil work: small worlds update every cell each soil
    // interval; large worlds update a rotating chunk using per-cell elapsed
    // time so aggregate decomposition demand is preserved without O(cells)
    // ecological impact calls on a single step.
    std::size_t budget = cells;
    if (cells > 1024u) {
        budget = std::min<std::size_t>(
            2048u, std::max<std::size_t>(512u, cells / 4u));
    }
    if (cells > 0u) state_.soilCursor %= static_cast<std::uint32_t>(cells);
    for (std::size_t k = 0; k < budget && k < cells; ++k) {
        const std::size_t c = state_.soilCursor % cells;
        state_.soilCursor = static_cast<std::uint32_t>(
            (state_.soilCursor + 1u) % cells);
        if (c >= cellEnv_.size()) continue;
        const InsectEnvironmentSample& env = cellEnv_[c];
        SoilBiotaCell& sc = state_.soilCells[c];
        float elapsedCell = elapsed;
        if (sc.lastUpdateYear >= 0.0f) {
            elapsedCell = std::max(
                0.0f, static_cast<float>(state_.timeYears) -
                          sc.lastUpdateYear);
            if (!(elapsedCell > 0.0f)) elapsedCell = elapsed;
        }
        elapsedCell = std::min(elapsedCell,
                               std::max(1.0f, elapsed * 16.0f));
        const float litter = c < cellLitterKg_.size() ? cellLitterKg_[c] : 0.0f;
        const float wood = c < cellDeadwoodKg_.size() ? cellDeadwoodKg_[c] : 0.0f;
        const float organic = clamp01((litter + 0.7f * wood) / 2.0f);
        float totalDecompositionRate = 0.0f;
        PendingImpact cellImpact;
        for (std::size_t s = 0; s < sCount; ++s) {
            if (!soilSpecies_[s] || !speciesEnabled(s)) continue;
            const InvertebrateSpeciesProfile& p = profiles_[s];
            const float speciesScale = std::clamp(
                config_.speciesPopulationScale[s], 0.0f, 5.0f);
            if (!(speciesScale > 0.0f)) continue;
            const std::size_t slot = soilSlot(c, s);
            if (slot >= state_.soilSpeciesBiomass.size()) continue;
            float biomass = std::max(0.0f, state_.soilSpeciesBiomass[slot]);
            float scale = config_.soilActivityScale * speciesScale;
            if (p.category == InvertebrateCategory::FungiMycorrhiza)
                scale *= config_.fungalActivityScale;
            if (!(scale > 0.0f)) {
                state_.soilSpeciesBiomass[slot] = 0.0f;
                continue;
            }
            const float act = activityFactor(p, env);
            const float carry = p.baseSoilBiomassKgPerCell * scale *
                (0.45f + 0.55f * organic) *
                (0.35f + 0.65f * env.habitatSuitability);
            if (biomass <= 0.0f && carry > 0.0f && elapsed > 0.0f) {
                biomass = std::min(carry * 0.1f, 0.05f * scale);
            }
            const float growth = biomass * p.growthRate * act *
                (1.0f - biomass / std::max(1.0e-4f, carry)) *
                elapsedCell * 2.0f;
            const float death = biomass * p.mortalityRate *
                (0.35f + 0.65f * (1.0f - act)) * elapsedCell * 0.5f;
            const float maxBiomass = std::max(1.0e-4f,
                std::max(carry * 1.5f, biomass * 1.15f));
            biomass = std::clamp(biomass + growth - death, 0.0f, maxBiomass);
            state_.soilSpeciesBiomass[slot] = biomass;
            const float rate = biomass * p.decompositionRate *
                p.decompositionEfficiency * act *
                config_.decompositionScale * 0.35f;
            totalDecompositionRate += rate;
            const float decomposed = rate * elapsedCell;
            if (decomposed > 0.0f) {
                cellImpact.decomposeLitter += decomposed * 0.70f;
                cellImpact.decomposeDeadwood += decomposed * 0.30f;
                cellImpact.nutrientMineralized +=
                    decomposed * p.mineralizationFraction * 0.5f;
                cellImpact.organicCarbonDeposit +=
                    decomposed * p.organicCarbonFraction * 0.5f;
                sc.mineralizedNutrientKg += decomposed *
                    p.mineralizationFraction;
            }
            const float disturbance = biomass * p.soilDisturbanceRate *
                act * elapsedCell * 0.02f;
            if (disturbance > 0.0f) {
                cellImpact.soilDisturbance += disturbance;
                sc.soilDisturbance = clamp01(sc.soilDisturbance + disturbance);
            }
        }
        cellDecompositionRatePersistent_[c] = std::max(
            0.0f, totalDecompositionRate);
        sc.lastUpdateYear = static_cast<float>(state_.timeYears);
        sc.moisture = env.moisture;
        sc.temperatureC = env.temperatureC;
        sc.elevationMeters = env.elevationMeters;
        sc.organicCarbonKg = cellOrganicCarbonKg_[c];
        if (!cellImpact.empty()) queueImpact(c, cellImpact);
    }
}

void InsectEcologyWorld::Impl::updateNetwork(float dt, float elapsed) {
    (void)dt;
    if (!config_.mycorrhizalEnabled) return;
    std::size_t networkS = profiles_.size();
    for (std::size_t s = 0; s < profiles_.size(); ++s) {
        if (networkSpecies_[s] && speciesEnabled(s)) {
            networkS = s;
            break;
        }
    }
    if (networkS >= profiles_.size()) return;
    const InvertebrateSpeciesProfile& p = profiles_[networkS];
    const std::size_t cells = cellCount();
    if (state_.networkNodes.empty() && elapsed > 0.0f) {
        // Recover/build nodes if a deserialized or reset world has none.
        const auto& hostList = hostPlantIndices_[networkS];
        for (std::size_t c = 0; c < cells; ++c) {
            if (static_cast<int>(state_.networkNodes.size()) >=
                config_.maxNetworkNodes)
                break;
            if (c >= cellEnv_.size() || !cellEnv_[c].valid) continue;
            const float suit = habitatSuitability(p, cellEnv_[c]);
            if (suit <= 0.05f) continue;
            const glm::vec2 center = cellCenter(
                static_cast<int>(c) % cols_, static_cast<int>(c) / cols_);
            std::uint32_t host = 0xFFFFFFFFu;
            float hostBiomass = 0.0f;
            if (ecology_ && ecology_->valid() && !hostList.empty()) {
                for (std::uint32_t e : hostList) {
                    if (e >= ecology_->profiles().size()) continue;
                    const float b = std::max(0.0f,
                        ecology_->speciesBiomassAt(center.x, center.y, e));
                    if (b > hostBiomass) { hostBiomass = b; host = e; }
                }
            }
            const float hostFactor = (ecology_ && ecology_->valid())
                ? std::min(1.0f, hostBiomass / 1.5f) : 0.5f;
            if (ecology_ && ecology_->valid() && !hostList.empty() &&
                hostFactor < 0.02f)
                continue;
            MycorrhizalNetworkNode node;
            node.id = state_.nextNodeId++;
            node.cellCol = static_cast<int>(c) % cols_;
            node.cellRow = static_cast<int>(c) / cols_;
            node.position = center;
            node.elevationMeters = cellEnv_[c].elevationMeters;
            node.hostSpeciesIndex = host;
            node.compatibility = clamp01(p.mycorrhizalCompatibility);
            node.colonization = clamp01(0.15f + 0.25f * suit * hostFactor);
            node.fungalBiomassKg = p.baseSoilBiomassKgPerCell *
                config_.mycorrhizalNetworkScale * config_.fungalActivityScale *
                node.colonization * (0.4f + 0.6f * hostFactor);
            node.moisture = cellEnv_[c].moisture;
            node.active = true;
            state_.networkNodes.push_back(node);
        }
    }
    std::map<std::uint64_t, std::size_t> idToIndex;
    for (std::size_t i = 0; i < state_.networkNodes.size(); ++i)
        idToIndex[state_.networkNodes[i].id] = i;
    const float scale = config_.mycorrhizalNetworkScale *
                        config_.fungalActivityScale;
    for (std::size_t i = 0; i < state_.networkNodes.size(); ++i) {
        MycorrhizalNetworkNode& node = state_.networkNodes[i];
        if (!node.active) continue;
        const std::size_t c = cellIndex(node.position.x, node.position.y);
        if (c >= cells) { node.active = false; continue; }
        const InsectEnvironmentSample& env = cellEnv_[c];
        const float act = activityFactor(p, env);
        float hostFactor = 0.5f;
        if (ecology_ && ecology_->valid() &&
            node.hostSpeciesIndex < ecology_->profiles().size()) {
            const float b = std::max(0.0f, ecology_->speciesBiomassAt(
                node.position.x, node.position.y, node.hostSpeciesIndex));
            hostFactor = clamp01(b / 1.5f);
        }
        node.moisture = env.moisture;
        node.activity = clamp01(act * (0.35f + 0.65f * node.colonization) *
                                (0.4f + 0.6f * hostFactor));
        if (elapsed > 0.0f) {
            const float growth = p.networkGrowthRate * act *
                (0.4f + 0.6f * hostFactor) *
                (1.0f - node.colonization) * elapsed;
            const float decay = p.networkDecayRate *
                (0.4f + 0.6f * (1.0f - act)) * node.colonization *
                elapsed * 2.0f;
            node.colonization = clamp01(node.colonization + growth - decay);
            node.ageYears += elapsed;
            const float targetBiomass = p.baseSoilBiomassKgPerCell *
                scale * node.compatibility * node.colonization *
                (0.5f + 0.5f * hostFactor) * 2.0f;
            const float blend = clamp01(p.networkGrowthRate * act *
                                        elapsed * 2.0f);
            node.fungalBiomassKg = std::max(0.0f,
                node.fungalBiomassKg +
                (targetBiomass - node.fungalBiomassKg) * blend -
                node.fungalBiomassKg * p.networkDecayRate *
                    (1.0f - act) * elapsed);
            if (node.colonization < 0.015f && hostFactor < 0.02f) {
                node.active = false;
                node.fungalBiomassKg = 0.0f;
                continue;
            }
            const float nutrientBoost = node.fungalBiomassKg *
                p.nutrientExchangeRate * node.activity * elapsed * 0.05f;
            const float healthBoost = node.fungalBiomassKg * 0.0035f *
                node.activity * elapsed;
            if (nutrientBoost > 0.0f || healthBoost > 0.0f) {
                PendingImpact impact;
                impact.mycorrhizalNutrient = nutrientBoost;
                impact.plantHealth = healthBoost;
                queueImpact(c, impact);
            }
        }
    }
    // Update existing edges and build local spatial connectivity.
    using EdgeKey = std::pair<std::uint64_t, std::uint64_t>;
    std::map<EdgeKey, std::size_t> edgeIndex;
    for (std::size_t i = 0; i < state_.networkEdges.size(); ++i) {
        MycorrhizalNetworkEdge& e = state_.networkEdges[i];
        if (!e.active) continue;
        const EdgeKey key(std::min(e.nodeA, e.nodeB),
                          std::max(e.nodeA, e.nodeB));
        edgeIndex[key] = i;
        auto itA = idToIndex.find(e.nodeA);
        auto itB = idToIndex.find(e.nodeB);
        const bool both = itA != idToIndex.end() && itB != idToIndex.end() &&
                          state_.networkNodes[itA->second].active &&
                          state_.networkNodes[itB->second].active;
        if (both) {
            const MycorrhizalNetworkNode& a =
                state_.networkNodes[itA->second];
            const MycorrhizalNetworkNode& b =
                state_.networkNodes[itB->second];
            const float dx = a.position.x - b.position.x;
            const float dz = a.position.y - b.position.y;
            const float radius = p.networkEdgeRadiusMeters * 1.25f;
            if (dx * dx + dz * dz <= radius * radius) {
                if (elapsed > 0.0f) {
                    e.strength = clamp01(e.strength +
                        p.networkGrowthRate * elapsed *
                        std::min(a.activity, b.activity) *
                        (0.5f + 0.5f * std::min(a.colonization,
                                               b.colonization)));
                    e.ageYears += elapsed;
                }
                continue;
            }
        }
        if (elapsed > 0.0f) {
            e.strength = std::max(0.0f, e.strength -
                p.networkDecayRate * elapsed * 2.0f);
            if (e.strength <= 0.02f) e.active = false;
        } else {
            e.active = both;
        }
    }
    state_.networkEdges.erase(std::remove_if(state_.networkEdges.begin(),
        state_.networkEdges.end(),
        [](const MycorrhizalNetworkEdge& e) {
            return !e.active || e.strength <= 0.02f;
        }), state_.networkEdges.end());
    edgeIndex.clear();
    for (std::size_t i = 0; i < state_.networkEdges.size(); ++i) {
        const MycorrhizalNetworkEdge& e = state_.networkEdges[i];
        edgeIndex[{std::min(e.nodeA, e.nodeB),
                   std::max(e.nodeA, e.nodeB)}] = i;
    }
    if (state_.networkNodes.size() < 2u ||
        static_cast<int>(state_.networkEdges.size()) >=
            config_.maxNetworkEdges)
        return;
    // Spatial buckets by grid cell for bounded neighbor search.
    std::vector<std::vector<std::uint32_t>> buckets(cells);
    for (std::size_t i = 0; i < state_.networkNodes.size(); ++i) {
        const MycorrhizalNetworkNode& n = state_.networkNodes[i];
        if (!n.active) continue;
        const std::size_t c = cellIndex(n.position.x, n.position.y);
        if (c < cells) buckets[c].push_back(static_cast<std::uint32_t>(i));
    }
    const int radiusCells = std::max(1, static_cast<int>(
        std::ceil(p.networkEdgeRadiusMeters / std::max(1.0f, step_))));
    const float radius2 = p.networkEdgeRadiusMeters *
                          p.networkEdgeRadiusMeters;
    for (std::size_t i = 0; i < state_.networkNodes.size(); ++i) {
        if (static_cast<int>(state_.networkEdges.size()) >=
            config_.maxNetworkEdges)
            break;
        const MycorrhizalNetworkNode& a = state_.networkNodes[i];
        if (!a.active || a.colonization < 0.03f) continue;
        const int acol = a.cellCol;
        const int arow = a.cellRow;
        struct Candidate { float dist2; std::uint32_t index; };
        std::vector<Candidate> candidates;
        for (int row = std::max(0, arow - radiusCells);
             row <= std::min(rows_ - 1, arow + radiusCells); ++row) {
            for (int col2 = std::max(0, acol - radiusCells);
                 col2 <= std::min(cols_ - 1, acol + radiusCells); ++col2) {
                const std::size_t c = static_cast<std::size_t>(row) * cols_ +
                                      col2;
                for (std::uint32_t j : buckets[c]) {
                    if (j == i) continue;
                    const MycorrhizalNetworkNode& b = state_.networkNodes[j];
                    if (!b.active || b.colonization < 0.03f) continue;
                    const float dx = b.position.x - a.position.x;
                    const float dz = b.position.y - a.position.y;
                    const float d2 = dx * dx + dz * dz;
                    if (d2 > radius2) continue;
                    if (edgeIndex.find({std::min(a.id, b.id),
                                        std::max(a.id, b.id)}) !=
                        edgeIndex.end())
                        continue;
                    candidates.push_back({d2, j});
                }
            }
        }
        std::sort(candidates.begin(), candidates.end(),
            [&](const Candidate& x, const Candidate& y) {
                if (x.dist2 != y.dist2) return x.dist2 < y.dist2;
                return state_.networkNodes[x.index].id <
                       state_.networkNodes[y.index].id;
            });
        const std::size_t maxPerNode = 3u;
        std::size_t added = 0u;
        for (const Candidate& cand : candidates) {
            if (added >= maxPerNode ||
                static_cast<int>(state_.networkEdges.size()) >=
                    config_.maxNetworkEdges)
                break;
            const MycorrhizalNetworkNode& b =
                state_.networkNodes[cand.index];
            const EdgeKey key(std::min(a.id, b.id), std::max(a.id, b.id));
            if (edgeIndex.find(key) != edgeIndex.end()) continue;
            MycorrhizalNetworkEdge e;
            e.nodeA = key.first;
            e.nodeB = key.second;
            e.strength = clamp01(0.12f +
                0.20f * std::min(a.colonization, b.colonization) *
                (0.4f + 0.6f * std::min(a.activity, b.activity)));
            e.ageYears = 0.0f;
            e.active = true;
            const std::size_t idx = state_.networkEdges.size();
            state_.networkEdges.push_back(e);
            edgeIndex[key] = idx;
            ++added;
        }
    }
}

void InsectEcologyWorld::Impl::updateFlowersConsumption(float dt) {
    if (!(dt > 0.0f)) return;
    const std::size_t cells = cellCount();
    const std::size_t slotsPerCell = std::max<std::size_t>(
        1u, ecologySpeciesCount_);
    const std::size_t expected = cells * slotsPerCell;
    if (state_.flowerResource.size() != expected)
        state_.flowerResource.resize(expected, 0.0f);
    if (cellFlowerPotential_.size() != expected)
        cellFlowerPotential_.resize(expected, 0.0f);
    const float interval = std::max(1.0e-4f,
                                    config_.flowerUpdateIntervalYears);
    const float rate = clamp01(dt / interval) * 0.60f;
    for (std::size_t slot = 0; slot < expected; ++slot) {
        const float target = clamp01(cellFlowerPotential_[slot]);
        float res = clamp01(state_.flowerResource[slot]);
        res += (target - res) * rate;
        state_.flowerResource[slot] = clamp01(res);
    }
    if (syntheticPollinationService_.size() == cells) {
        const float decay = std::max(0.0f, 1.0f - 2.0f * dt);
        for (float& v : syntheticPollinationService_) v *= decay;
    }
}

// ── Time stepping ─────────────────────────────────────────────────────────
bool InsectEcologyWorld::Impl::runStepImpl(int stepNumber) {
    if (!initialized_ || !valid_) return false;
    state_.timeYears += stepYears_;
    state_.stepsCompleted = stepNumber;
    refreshCellEnvironments();
    for (float& v : cellFlowerVisits_) v *= 0.90f;
    state_.flowerTimer += stepYears_;
    if (state_.flowerTimer >= config_.flowerUpdateIntervalYears - 1.0e-6f) {
        refreshFlowersAndPlants();
        state_.flowerTimer = 0.0f;
    }
    updateFlowersConsumption(stepYears_);
    state_.soilTimer += stepYears_;
    state_.networkTimer += stepYears_;
    const bool runSoil = config_.soilProcessesEnabled &&
        state_.soilTimer >= config_.soilUpdateIntervalYears - 1.0e-6f;
    const bool runNetwork = config_.mycorrhizalEnabled &&
        state_.networkTimer >= config_.networkUpdateIntervalYears - 1.0e-6f;
    const float soilElapsed = runSoil ? state_.soilTimer : 0.0f;
    const float networkElapsed = runNetwork ? state_.networkTimer : 0.0f;
    if (runSoil) state_.soilTimer = 0.0f;
    if (runNetwork) state_.networkTimer = 0.0f;
    rebuildCellIndex();
    updateIndividuals(stepYears_);
    updateColonies(stepYears_);
    updatePopulations(stepYears_);
    if (runSoil) updateSoil(stepYears_, soilElapsed);
    if (runNetwork) updateNetwork(stepYears_, networkElapsed);
    flushPendingImpacts();
    state_.revision++;
    rebuildDerived();
    return true;
}

// ── Metrics, sampling and inspection ──────────────────────────────────────
InsectMetrics InsectEcologyWorld::Impl::computeMetricsImpl() const {
    InsectMetrics m;
    m.valid = true;
    m.stateRevision = state_.revision;
    m.timeYears = state_.timeYears;
    const std::size_t sCount = profiles_.size();
    const std::size_t cells = cellCount();
    m.speciesCounts.assign(sCount, 0u);
    m.speciesBiomassKg.assign(sCount, 0.0f);
    const std::size_t eCount = ecologySpeciesCount_;

    for (const InsectIndividual& ind : state_.individuals) {
        if (!ind.active || ind.speciesIndex >= sCount) continue;
        const InvertebrateSpeciesProfile& p = profiles_[ind.speciesIndex];
        ++m.individualCount;
        ++m.totalInsects;
        const float b = std::max(0.0f, p.bodyMassKg);
        m.insectBiomassKg += b;
        m.speciesCounts[ind.speciesIndex] += 1u;
        m.speciesBiomassKg[ind.speciesIndex] += b;
        if (p.isPollinator()) {
            m.pollinatorBiomassKg += b;
            ++m.pollinatorPopulation;
        }
        if (p.isHerbivore()) m.herbivoreBiomassKg += b;
        if (p.isPredator()) m.predatorBiomassKg += b;
        if (p.isDecomposer()) m.decomposerBiomassKg += b;
    }
    for (const InsectColony& col : state_.colonies) {
        if (!col.active || col.speciesIndex >= sCount) continue;
        const InvertebrateSpeciesProfile& p = profiles_[col.speciesIndex];
        const std::uint32_t workers = static_cast<std::uint32_t>(
            std::max(0.0f, std::round(col.workers)));
        ++m.colonyCount;
        m.totalInsects += workers;
        m.speciesCounts[col.speciesIndex] += workers;
        const float b = col.workers * std::max(0.0f, p.bodyMassKg);
        m.speciesBiomassKg[col.speciesIndex] += b;
        m.insectBiomassKg += b;
        m.colonyWorkers += col.workers;
        m.colonyFoodReserves += col.foodReserves;
        m.meanColonyHealth += col.health * std::max(1.0f, col.workers);
        if (p.isPollinator()) {
            m.pollinatorBiomassKg += b;
            m.pollinatorPopulation += col.workers;
        }
        if (p.isHerbivore()) m.herbivoreBiomassKg += b;
        if (p.isPredator()) m.predatorBiomassKg += b;
        if (p.isDecomposer()) m.decomposerBiomassKg += b;
    }
    if (m.colonyWorkers > 0.0f)
        m.meanColonyHealth /= std::max(1.0f, m.colonyWorkers);
    for (const InsectPopulation& pop : state_.populations) {
        if (!pop.active || pop.speciesIndex >= sCount) continue;
        const InvertebrateSpeciesProfile& p = profiles_[pop.speciesIndex];
        ++m.populationCount;
        m.totalInsects += pop.count;
        m.speciesCounts[pop.speciesIndex] += pop.count;
        const float b = std::max(0.0f, pop.totalBiomassKg);
        m.speciesBiomassKg[pop.speciesIndex] += b;
        m.insectBiomassKg += b;
        if (p.isPollinator()) {
            m.pollinatorBiomassKg += b;
            m.pollinatorPopulation += static_cast<float>(pop.count);
        }
        if (p.isHerbivore()) m.herbivoreBiomassKg += b;
        if (p.isPredator()) m.predatorBiomassKg += b;
        if (p.isDecomposer()) m.decomposerBiomassKg += b;
    }
    for (const SoilBiotaCell& sc : state_.soilCells) {
        m.microbialBiomassKg += sc.microbialBiomassKg;
        m.fungalBiomassKg += sc.saprotrophicFungalBiomassKg +
                             sc.mycorrhizalFungalBiomassKg;
        m.earthwormBiomassKg += sc.earthwormBiomassKg;
        m.soilOrganismActivity += clamp01(
            0.40f * sc.microbialActivity + 0.35f * sc.fungalActivity +
            0.25f * sc.earthwormActivity);
        m.decompositionRate += sc.decompositionRateKgPerYear;
    }
    for (const MycorrhizalNetworkNode& node : state_.networkNodes) {
        if (!node.active) continue;
        m.mycorrhizalBiomassKg += std::max(0.0f, node.fungalBiomassKg);
        m.mycorrhizalNodes += 1.0f;
    }
    for (const MycorrhizalNetworkEdge& edge : state_.networkEdges)
        if (edge.active && edge.strength > 0.02f) m.mycorrhizalEdges += 1.0f;
    for (std::size_t c = 0; c < cells; ++c) {
        m.pollinatorActivity += cellPollinatorActivity_[c];
        m.pollinationService += cellPollinationService_[c];
        m.pollinationSuccess += cellPollinationSuccess_[c];
        m.flowerAvailability += cellFlowerAvailability_[c];
        m.herbivoryPressure += cellHerbivory_[c];
        m.mycorrhizalConnectivity += cellMycorrhizalConnectivity_[c];
        m.organicMatterTurnover += cellOrganicTurnover_[c];
        m.foodWebConnectivity += cellFoodWeb_[c];
        m.plantReproductiveSuccess += cellPlantReproductiveSuccess_[c];
    }
    if (cells > 0u) {
        const float inv = 1.0f / static_cast<float>(cells);
        m.pollinatorActivity *= inv;
        m.pollinationService *= inv;
        m.pollinationSuccess *= inv;
        m.flowerAvailability *= inv;
        m.soilOrganismActivity *= inv;
        m.mycorrhizalConnectivity *= inv;
        m.organicMatterTurnover *= inv;
        m.foodWebConnectivity *= inv;
        m.plantReproductiveSuccess *= inv;
    }
    m.flowerVisits = static_cast<float>(state_.flowerVisitsTotal);
    m.flowerVisitationRate = m.flowerVisits /
        std::max(0.01f, static_cast<float>(state_.timeYears));
    m.leafConsumedKg = static_cast<float>(state_.leafConsumedTotal);
    m.flowerConsumedKg = static_cast<float>(state_.flowerConsumedTotal);
    m.decompositionKg = static_cast<float>(state_.decompositionTotal);
    m.nutrientMineralizationKg =
        static_cast<float>(state_.mineralizationTotal);
    m.organicCarbonAccumulationKg =
        static_cast<float>(state_.organicCarbonTotal);
    m.wildlifeConsumedBiomassKg =
        static_cast<float>(state_.wildlifeConsumedTotal);
    m.predationBiomassKg =
        static_cast<float>(state_.predationBiomassTotal);
    m.colonyDensity = static_cast<float>(m.colonyCount) /
                      std::max(1.0e-5f, worldAreaKm2());
    float richness = 0.0f;
    double shannon = 0.0;
    std::uint64_t countTotal = 0u;
    for (std::uint32_t c : m.speciesCounts) countTotal += c;
    for (std::size_t s = 0; s < sCount; ++s) {
        if (m.speciesCounts[s] > 0u || m.speciesBiomassKg[s] > 1.0e-7f)
            richness += 1.0f;
        if (m.speciesCounts[s] > 0u && countTotal > 0u) {
            const double p = static_cast<double>(m.speciesCounts[s]) /
                             static_cast<double>(countTotal);
            if (p > 0.0) shannon -= p * std::log(p);
        }
    }
    m.insectRichness = richness;
    m.insectDiversity = static_cast<float>(shannon);
    m.foodWebLinks = static_cast<float>(totalFoodWebLinks_);
    m.births = static_cast<std::size_t>(state_.births);
    m.deaths = static_cast<std::size_t>(state_.deaths);
    m.flowerVisitsCount = static_cast<std::size_t>(state_.flowerVisitsCount);
    m.colonySwarms = static_cast<std::size_t>(state_.colonySwarms);
    for (std::uint8_t r : state_.regionRepresentation) {
        if (r == static_cast<std::uint8_t>(
                InvertebrateRepresentation::Individual))
            ++m.detailedRegions;
        else
            ++m.aggregateRegions;
    }
    (void)eCount;
    return m;
}

// ── Public API: lifecycle and simulation ──────────────────────────────────
InsectEcologyWorld::InsectEcologyWorld()
    : impl_(std::make_unique<Impl>()) {}
InsectEcologyWorld::~InsectEcologyWorld() = default;
InsectEcologyWorld::InsectEcologyWorld(InsectEcologyWorld&&) noexcept = default;
InsectEcologyWorld& InsectEcologyWorld::operator=(
    InsectEcologyWorld&&) noexcept = default;

bool InsectEcologyWorld::initialize(
    const InsectEcologyConfig& config,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation, EcologicalWorld* ecology,
    std::vector<InvertebrateSpeciesProfile> profiles) {
    Impl& d = *impl_;
    d.initialized_ = false;
    d.valid_ = false;
    d.lastError_.clear();
    if (!environment || !environment->valid()) {
        d.lastError_ = "insect ecology initialization requires a valid environment";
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
    d.worldId_ = makeWorldId(d.config_.seed, d.bounds_, d.regionSize_, d.step_);
    d.profiles_ = profiles.empty() ? defaultInvertebrateSpeciesProfiles()
                                   : std::move(profiles);
    if (d.profiles_.empty()) {
        d.lastError_ = "insect ecology initialization requires species profiles";
        return false;
    }
    for (InvertebrateSpeciesProfile& p : d.profiles_) p.sanitize();
    d.stepYears_ = d.config_.effectiveTimeStepYears();
    d.resolveRelationships();
    if (ecology && ecology->valid()) {
        if (d.config_.pollinationGating) ecology->setPollinationRequired(true);
    }
    d.state_ = Impl::StateData{};
    d.state_.flowerResource.clear();
    d.state_.soilTimer = d.config_.soilUpdateIntervalYears;
    d.state_.networkTimer = d.config_.networkUpdateIntervalYears;
    d.state_.flowerTimer = d.config_.flowerUpdateIntervalYears;
    d.envDirty_ = true;
    d.cellEnv_.clear();
    d.cellEnvBaseValid_.clear();
    d.cellBaseMoisture_.clear();
    d.refreshCellEnvironments();
    d.refreshFlowersAndPlants();
    d.resetCellCaches();
    // Rebuild cell caches once so spawn can use plant/environment data.
    d.rebuildDerived();
    d.spawnInitialPopulation();
    d.applyRepresentationTransitions();
    d.valid_ = true;
    d.initialized_ = true;
    d.paused_ = false;
    d.cancelled_ = false;
    d.checkpoints_.clear();
    d.metricsCache_.clear();
    d.rebuildDerived();
    if (d.config_.initialSimulationYears > 0.0f) {
        if (!simulateYears(d.config_.initialSimulationYears)) {
            d.valid_ = false;
            d.initialized_ = false;
            return false;
        }
        // Recompute ecology-derived caches at the saved initial boundary so
        // reset/replay starts from a cache state consistent with the restored
        // coupled ecology snapshot.
        d.refreshCellEnvironments();
        d.refreshFlowersAndPlants();
        d.rebuildDerived();
    }
    d.initialState_ = d.state_;
    d.initialEcologyState_ = (d.ecology_ && d.ecology_->valid())
        ? d.ecology_->serialize() : std::string{};
    return true;
}

bool InsectEcologyWorld::valid() const { return impl_ && impl_->valid_; }
const InsectEcologyConfig& InsectEcologyWorld::config() const {
    return impl_->config_;
}
const BoundingBox& InsectEcologyWorld::bounds() const {
    return impl_->bounds_;
}
const std::string& InsectEcologyWorld::worldId() const {
    return impl_->worldId_;
}
std::string InsectEcologyWorld::regionId() const { return impl_->worldId_; }
std::string InsectEcologyWorld::regionId(int col, int row) const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s:%d:%d",
                  impl_->worldId_.c_str(), col, row);
    return std::string(buf);
}
std::string InsectEcologyWorld::regionIdAt(float x, float z) const {
    if (!impl_->valid_) return {};
    return regionId(impl_->regionCol(x), impl_->regionRow(z));
}
int InsectEcologyWorld::regionCols() const { return impl_->regionCols_; }
int InsectEcologyWorld::regionRows() const { return impl_->regionRows_; }
int InsectEcologyWorld::regionIndexAt(float x, float z) const {
    if (!impl_->valid_) return -1;
    return impl_->regionIndex(x, z);
}
float InsectEcologyWorld::regionSizeMeters() const {
    return impl_->regionSize_;
}
float InsectEcologyWorld::waterLevelMeters() const {
    return impl_->waterLevel_;
}
const std::vector<InvertebrateSpeciesProfile>&
InsectEcologyWorld::profiles() const {
    return impl_->profiles_;
}
const InvertebrateSpeciesProfile* InsectEcologyWorld::profileAt(
    std::size_t index) const {
    if (index >= impl_->profiles_.size()) return nullptr;
    return &impl_->profiles_[index];
}
bool InsectEcologyWorld::profileEnabled(std::size_t index) const {
    return impl_->speciesEnabled(index);
}
std::size_t InsectEcologyWorld::enabledProfileCount() const {
    return impl_->enabledSpeciesCount();
}
double InsectEcologyWorld::currentTimeYears() const {
    return impl_->state_.timeYears;
}
int InsectEcologyWorld::currentStep() const {
    return impl_->state_.stepsCompleted;
}
double InsectEcologyWorld::effectiveTimeStepYears() const {
    return impl_->stepYears_;
}
std::uint64_t InsectEcologyWorld::stateRevision() const {
    return impl_->state_.revision;
}
bool InsectEcologyWorld::step() {
    Impl& d = *impl_;
    if (!d.initialized_ || !d.valid_) return false;
    if (d.paused_) {
        d.lastError_ = "insect ecology simulation is paused";
        return false;
    }
    return d.runStepImpl(d.state_.stepsCompleted + 1);
}
bool InsectEcologyWorld::simulateYears(
    float years, const std::atomic<bool>* cancel,
    const std::function<void(const InsectProgress&)>& progress) {
    Impl& d = *impl_;
    if (!d.initialized_ || !d.valid_) return false;
    if (d.paused_) {
        d.lastError_ = "insect ecology simulation is paused";
        return false;
    }
    if (!std::isfinite(years) || years <= 0.0f) return true;
    const int steps = std::max(1, static_cast<int>(
        std::llround(static_cast<double>(years) / d.stepYears_)));
    d.cancelled_ = false;
    for (int i = 0; i < steps; ++i) {
        if (cancel && cancel->load()) {
            d.cancelled_ = true;
            d.lastError_ = "insect ecology simulation cancelled";
            return false;
        }
        if (d.paused_) {
            d.lastError_ = "insect ecology simulation paused";
            return false;
        }
        if (!d.runStepImpl(d.state_.stepsCompleted + 1)) return false;
        if (progress) {
            InsectProgress p;
            p.valid = true;
            p.running = i + 1 < steps;
            p.paused = d.paused_;
            p.cancelled = d.cancelled_;
            p.step = d.state_.stepsCompleted;
            p.timeYears = d.state_.timeYears;
            p.progress = static_cast<float>(i + 1) / static_cast<float>(steps);
            p.process = "insect-ecology";
            p.message = "simulating insect ecology";
            progress(p);
        }
    }
    return true;
}
void InsectEcologyWorld::pause() { impl_->paused_ = true; }
void InsectEcologyWorld::resume() { impl_->paused_ = false; }
bool InsectEcologyWorld::paused() const { return impl_->paused_; }
bool InsectEcologyWorld::cancelled() const { return impl_->cancelled_; }
const std::string& InsectEcologyWorld::lastError() const {
    return impl_->lastError_;
}
bool InsectEcologyWorld::reset() {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    d.state_ = d.initialState_;
    if (d.ecology_ && d.ecology_->valid() &&
        !d.initialEcologyState_.empty()) {
        (void)d.ecology_->deserialize(d.initialEcologyState_,
                                      d.environment_, d.surfaceFormation_,
                                      nullptr, d.ecology_->profiles());
    }
    d.paused_ = false;
    d.cancelled_ = false;
    d.lastError_.clear();
    d.metricsCache_.clear();
    d.pendingImpact_.assign(d.cellCount(), PendingImpact{});
    d.pendingPollination_.assign(d.cellCount() * std::max<std::size_t>(
        1u, d.ecologySpeciesCount_), 0.0f);
    d.cellFlowerVisits_.assign(d.cellCount(), 0.0f);
    d.refreshCellEnvironments();
    d.refreshFlowersAndPlants();
    d.rebuildDerived();
    return true;
}
bool InsectEcologyWorld::replay(
    const std::atomic<bool>* cancel,
    const std::function<void(const InsectProgress&)>& progress) {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    const int targetSteps = d.state_.stepsCompleted;
    d.state_ = d.initialState_;
    if (d.ecology_ && d.ecology_->valid() &&
        !d.initialEcologyState_.empty()) {
        (void)d.ecology_->deserialize(d.initialEcologyState_,
                                      d.environment_, d.surfaceFormation_,
                                      nullptr, d.ecology_->profiles());
    }
    d.paused_ = false;
    d.cancelled_ = false;
    d.lastError_.clear();
    d.metricsCache_.clear();
    d.refreshCellEnvironments();
    d.rebuildDerived();
    int done = 0;
    const int total = std::max(0, targetSteps - d.state_.stepsCompleted);
    while (d.state_.stepsCompleted < targetSteps) {
        if (cancel && cancel->load()) {
            d.cancelled_ = true;
            d.lastError_ = "insect ecology replay cancelled";
            return false;
        }
        if (!d.runStepImpl(d.state_.stepsCompleted + 1)) return false;
        ++done;
        if (progress) {
            InsectProgress p;
            p.valid = true;
            p.running = done < total;
            p.step = d.state_.stepsCompleted;
            p.timeYears = d.state_.timeYears;
            p.progress = total > 0
                ? static_cast<float>(done) / static_cast<float>(total) : 1.0f;
            p.process = "insect-ecology-replay";
            p.message = "replaying insect ecology";
            progress(p);
        }
    }
    return true;
}
bool InsectEcologyWorld::createCheckpoint(const std::string& name) {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    std::string serialized;
    if (!d.writeJson(serialized)) return false;
    const std::string cpName = name.empty() ? "manual" : name;
    for (InsectCheckpoint& cp : d.checkpoints_) {
        if (cp.name == cpName) {
            cp.timeYears = d.state_.timeYears;
            cp.step = d.state_.stepsCompleted;
            cp.serializedState = std::move(serialized);
            return true;
        }
    }
    InsectCheckpoint cp;
    cp.name = cpName;
    cp.timeYears = d.state_.timeYears;
    cp.step = d.state_.stepsCompleted;
    cp.serializedState = std::move(serialized);
    d.checkpoints_.push_back(std::move(cp));
    while (d.checkpoints_.size() > kMaxCheckpoints)
        d.checkpoints_.erase(d.checkpoints_.begin());
    return true;
}
bool InsectEcologyWorld::restoreCheckpoint(const std::string& name) {
    Impl& d = *impl_;
    if (!d.initialized_) return false;
    for (const InsectCheckpoint& cp : d.checkpoints_) {
        if (cp.name != name) continue;
        const Impl::StateData savedInitial = d.initialState_;
        const std::vector<InsectCheckpoint> savedCheckpoints = d.checkpoints_;
        if (!d.readJson(cp.serializedState, d.environment_,
                        d.surfaceFormation_, d.ecology_, true)) {
            return false;
        }
        d.initialState_ = savedInitial;
        d.checkpoints_ = savedCheckpoints;
        d.metricsCache_.clear();
        return true;
    }
    d.lastError_ = "insect ecology checkpoint not found: " + name;
    return false;
}
bool InsectEcologyWorld::removeCheckpoint(const std::string& name) {
    Impl& d = *impl_;
    auto it = std::remove_if(d.checkpoints_.begin(), d.checkpoints_.end(),
        [&](const InsectCheckpoint& cp) { return cp.name == name; });
    if (it == d.checkpoints_.end()) return false;
    d.checkpoints_.erase(it, d.checkpoints_.end());
    return true;
}
std::vector<std::string> InsectEcologyWorld::checkpointNames() const {
    std::vector<std::string> names;
    names.reserve(impl_->checkpoints_.size());
    for (const InsectCheckpoint& cp : impl_->checkpoints_)
        names.push_back(cp.name);
    return names;
}
const std::vector<InsectCheckpoint>& InsectEcologyWorld::checkpoints() const {
    return impl_->checkpoints_;
}
const std::vector<InsectIndividual>& InsectEcologyWorld::individuals() const {
    return impl_->state_.individuals;
}
const std::vector<InsectColony>& InsectEcologyWorld::colonies() const {
    return impl_->state_.colonies;
}
const std::vector<InsectPopulation>& InsectEcologyWorld::populations() const {
    return impl_->state_.populations;
}
const std::vector<SoilBiotaCell>& InsectEcologyWorld::soilCells() const {
    return impl_->state_.soilCells;
}
const std::vector<MycorrhizalNetworkNode>&
InsectEcologyWorld::networkNodes() const {
    return impl_->state_.networkNodes;
}
const std::vector<MycorrhizalNetworkEdge>&
InsectEcologyWorld::networkEdges() const {
    return impl_->state_.networkEdges;
}
const std::vector<InsectDisturbanceRecord>&
InsectEcologyWorld::disturbanceHistory() const {
    return impl_->state_.disturbances;
}
std::size_t InsectEcologyWorld::individualCount() const {
    return impl_->state_.individuals.size();
}
std::size_t InsectEcologyWorld::colonyCount() const {
    return impl_->state_.colonies.size();
}
std::size_t InsectEcologyWorld::populationCount() const {
    return impl_->state_.populations.size();
}
std::size_t InsectEcologyWorld::totalInsectPopulation() const {
    std::size_t total = 0u;
    for (const InsectIndividual& ind : impl_->state_.individuals)
        if (ind.active) ++total;
    for (const InsectColony& col : impl_->state_.colonies)
        if (col.active) total += static_cast<std::size_t>(
            std::max(0.0f, std::round(col.workers)));
    for (const InsectPopulation& pop : impl_->state_.populations)
        if (pop.active) total += pop.count;
    return total;
}
float InsectEcologyWorld::totalBiomassKg() const {
    float total = 0.0f;
    const auto& d = *impl_;
    for (const InsectIndividual& ind : d.state_.individuals) {
        if (!ind.active || ind.speciesIndex >= d.profiles_.size()) continue;
        total += std::max(0.0f, d.profiles_[ind.speciesIndex].bodyMassKg);
    }
    for (const InsectColony& col : d.state_.colonies) {
        if (!col.active || col.speciesIndex >= d.profiles_.size()) continue;
        total += col.workers * std::max(0.0f,
            d.profiles_[col.speciesIndex].bodyMassKg);
    }
    for (const InsectPopulation& pop : d.state_.populations) {
        if (!pop.active) continue;
        total += std::max(0.0f, pop.totalBiomassKg);
    }
    return total;
}
float InsectEcologyWorld::pollinatorActivity() const {
    const auto m = computeMetrics();
    return m.pollinatorActivity;
}
float InsectEcologyWorld::pollinationSuccess() const {
    const auto m = computeMetrics();
    return m.pollinationSuccess;
}
float InsectEcologyWorld::soilOrganismActivity() const {
    const auto m = computeMetrics();
    return m.soilOrganismActivity;
}
float InsectEcologyWorld::mycorrhizalConnectivity() const {
    const auto m = computeMetrics();
    return m.mycorrhizalConnectivity;
}

InsectMetrics InsectEcologyWorld::computeMetrics() const {
    Impl& d = *impl_;
    const std::string key = "full:" + std::to_string(d.state_.revision);
    auto it = d.metricsCache_.find(key);
    if (it != d.metricsCache_.end()) {
        ++d.metricsCacheHits_;
        return it->second.second;
    }
    InsectMetrics m = d.computeMetricsImpl();
    d.metricsCache_[key] = {d.state_.revision, m};
    if (d.metricsCache_.size() > 16u) d.metricsCache_.erase(d.metricsCache_.begin());
    return m;
}
void InsectEcologyWorld::clearMetricsCache() const {
    impl_->metricsCache_.clear();
    impl_->metricsCacheHits_ = 0u;
}
std::size_t InsectEcologyWorld::metricsCacheHits() const {
    return impl_->metricsCacheHits_;
}

// ── Spatial sampling, inspection and controls ─────────────────────────────
bool InsectEcologyWorld::sample(float x, float z, InsectSample& out) const {
    out = InsectSample{};
    const Impl& d = *impl_;
    if (!d.valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    int col = 0, row = 0;
    if (!d.cellCoords(x, z, col, row)) return false;
    const std::size_t c = static_cast<std::size_t>(row) * d.cols_ + col;
    if (c >= d.cellCount()) return false;
    out.valid = true;
    out.cellCol = col;
    out.cellRow = row;
    if (c < d.cellEnv_.size()) {
        out.elevationMeters = d.cellEnv_[c].elevationMeters;
        out.temperatureC = d.cellEnv_[c].temperatureC;
        out.moisture = d.cellEnv_[c].moisture;
        out.season = d.cellEnv_[c].season;
    }
    out.flowerAvailability = c < d.cellFlowerAvailability_.size()
        ? d.cellFlowerAvailability_[c] : 0.0f;
    const std::size_t eCount = d.ecologySpeciesCount_;
    const std::size_t slotsPerCell = std::max<std::size_t>(1u, eCount);
    if (eCount > 0u && d.ecology_ && d.ecology_->valid()) {
        const auto& ep = d.ecology_->profiles();
        float nectarSum = 0.0f, pollenSum = 0.0f, prodSum = 0.0f;
        std::uint32_t flowering = 0u;
        for (std::size_t e = 0; e < eCount && e < ep.size(); ++e) {
            if (!ep[e].hasFlowers()) continue;
            const std::size_t slot = c * slotsPerCell + e;
            const float res = slot < d.state_.flowerResource.size()
                ? clamp01(d.state_.flowerResource[slot]) : 0.0f;
            const float pot = slot < d.cellFlowerPotential_.size()
                ? clamp01(d.cellFlowerPotential_[slot]) : 0.0f;
            if (res > 0.02f || pot > 0.02f) ++flowering;
            const float weight = std::max(0.01f,
                ep[e].flowerNectarProduction + ep[e].flowerPollenProduction);
            nectarSum += res * ep[e].flowerNectarProduction * weight;
            pollenSum += res * ep[e].flowerPollenProduction * weight;
            prodSum += weight * weight;
        }
        out.floweringPlantSpecies = flowering;
        if (prodSum > 1.0e-6f) {
            out.nectarAvailability = clamp01(nectarSum / prodSum);
            out.pollenAvailability = clamp01(pollenSum / prodSum);
        }
    } else {
        out.nectarAvailability = out.flowerAvailability * 0.8f;
        out.pollenAvailability = out.flowerAvailability * 0.7f;
        out.floweringPlantSpecies = out.flowerAvailability > 0.05f ? 1u : 0u;
    }
    if (c < d.cellIndividuals_.size()) {
        out.insectIndividuals = static_cast<std::uint32_t>(
            d.cellIndividuals_[c].size());
    }
    if (c < d.cellPopulations_.size()) {
        out.insectPopulations = static_cast<std::uint32_t>(
            d.cellPopulations_[c].size());
    }
    if (c < d.cellColonies_.size()) {
        out.colonies = static_cast<std::uint32_t>(d.cellColonies_[c].size());
        for (std::uint32_t idx : d.cellColonies_[c]) {
            if (idx >= d.state_.colonies.size()) continue;
            const InsectColony& colony = d.state_.colonies[idx];
            if (!colony.active) continue;
            out.colonyWorkers += colony.workers;
            out.colonyFoodReserves += colony.foodReserves;
        }
    }
    if (c < d.cellInsectBiomass_.size())
        out.insectBiomassKg = d.cellInsectBiomass_[c];
    if (c < d.cellPollinatorBiomass_.size())
        out.pollinatorBiomassKg = d.cellPollinatorBiomass_[c];
    if (c < d.cellPollinatorActivity_.size())
        out.pollinatorActivity = clamp01(d.cellPollinatorActivity_[c]);
    if (c < d.cellFlowerVisits_.size())
        out.flowerVisitation = d.cellFlowerVisits_[c];
    if (c < d.cellPollinationService_.size())
        out.pollinationService = clamp01(d.cellPollinationService_[c]);
    if (c < d.cellPollinationSuccess_.size())
        out.pollinationSuccess = clamp01(d.cellPollinationSuccess_[c]);
    if (c < d.cellHerbivory_.size()) {
        out.herbivoryPressure = d.cellHerbivory_[c];
        out.leafConsumedKg = d.cellHerbivory_[c] * 0.82f;
        out.flowerConsumedKg = d.cellHerbivory_[c] * 0.18f;
    }
    if (c < d.state_.soilCells.size()) {
        const SoilBiotaCell& sc = d.state_.soilCells[c];
        out.microbialBiomassKg = sc.microbialBiomassKg;
        out.fungalBiomassKg = sc.saprotrophicFungalBiomassKg +
                              sc.mycorrhizalFungalBiomassKg;
        out.earthwormBiomassKg = sc.earthwormBiomassKg;
        out.mycorrhizalBiomassKg = sc.mycorrhizalFungalBiomassKg;
        out.soilOrganismActivity = clamp01(
            0.40f * sc.microbialActivity + 0.35f * sc.fungalActivity +
            0.25f * sc.earthwormActivity);
        out.decompositionRate = sc.decompositionRateKgPerYear;
    }
    if (c < d.cellMycorrhizalConnectivity_.size())
        out.mycorrhizalConnectivity = clamp01(
            d.cellMycorrhizalConnectivity_[c]);
    if (c < d.cellOrganicTurnover_.size())
        out.organicMatterTurnover = clamp01(d.cellOrganicTurnover_[c]);
    if (c < d.cellOrganicCarbonKg_.size())
        out.organicCarbonKg = d.cellOrganicCarbonKg_[c];
    if (c < d.cellFoodWeb_.size())
        out.foodWebConnectivity = clamp01(d.cellFoodWeb_[c]);
    if (c < d.cellPlantReproductiveSuccess_.size())
        out.plantReproductiveSuccess = clamp01(
            d.cellPlantReproductiveSuccess_[c]);
    float richness = 0.0f;
    if (c < d.cellIndividuals_.size()) {
        for (std::uint32_t idx : d.cellIndividuals_[c])
            if (idx < d.state_.individuals.size()) richness += 0.0f;
    }
    // Species richness local to the cell: guilds present plus soil fields.
    bool anyInsect = out.insectBiomassKg > 0.0f;
    richness = (anyInsect ? 1.0f : 0.0f) +
               (out.fungalBiomassKg > 0.0f ? 1.0f : 0.0f) +
               (out.microbialBiomassKg > 0.0f ? 1.0f : 0.0f) +
               (out.earthwormBiomassKg > 0.0f ? 1.0f : 0.0f);
    out.insectRichness = richness;
    const int region = d.regionIndex(x, z);
    if (region >= 0 && static_cast<std::size_t>(region) <
            d.state_.regionRepresentation.size())
        out.representation = d.state_.regionRepresentation[
            static_cast<std::size_t>(region)];
    return true;
}

bool InsectEcologyWorld::inspectNearest(
    float x, float z, float maxDistanceMeters, InsectInspection& out) const {
    out = InsectInspection{};
    const Impl& d = *impl_;
    if (!d.valid_ || !std::isfinite(x) || !std::isfinite(z) ||
        !std::isfinite(maxDistanceMeters) || maxDistanceMeters < 0.0f)
        return false;
    const glm::vec2 query(x, z);
    float bestDist = maxDistanceMeters;
    int bestKind = -1;
    std::size_t bestIndex = 0u;
    auto consider = [&](glm::vec2 p, int kind, std::size_t index) {
        const float dist = glm::length(p - query);
        if (dist <= bestDist) {
            bestDist = dist;
            bestKind = kind;
            bestIndex = index;
        }
    };
    for (std::size_t i = 0; i < d.state_.individuals.size(); ++i) {
        const InsectIndividual& ind = d.state_.individuals[i];
        if (ind.active) consider(ind.position, 0, i);
    }
    for (std::size_t i = 0; i < d.state_.colonies.size(); ++i) {
        const InsectColony& col = d.state_.colonies[i];
        if (col.active) consider(col.nestPosition, 1, i);
    }
    for (std::size_t i = 0; i < d.state_.populations.size(); ++i) {
        const InsectPopulation& pop = d.state_.populations[i];
        if (pop.active && pop.count > 0u) consider(pop.center, 2, i);
    }
    for (std::size_t i = 0; i < d.state_.networkNodes.size(); ++i) {
        const MycorrhizalNetworkNode& node = d.state_.networkNodes[i];
        if (node.active) consider(node.position, 3, i);
    }
    if (bestKind < 0) {
        // Location inspection falls back to the local soil/network cell.
        int col = 0, row = 0;
        if (!d.cellCoords(x, z, col, row)) return false;
        const std::size_t c = static_cast<std::size_t>(row) * d.cols_ + col;
        if (c >= d.cellCount()) return false;
        out.valid = true;
        out.entityKind = 3u;
        out.entityId = static_cast<std::uint64_t>(c + 1u);
        out.position = d.cellCenter(col, row);
        if (c < d.cellEnv_.size()) {
            out.elevationMeters = d.cellEnv_[c].elevationMeters;
            out.temperatureC = d.cellEnv_[c].temperatureC;
            out.moisture = d.cellEnv_[c].moisture;
            out.habitatSuitability = d.cellEnv_[c].habitatSuitability;
        }
        out.flowerAvailability = c < d.cellFlowerAvailability_.size()
            ? d.cellFlowerAvailability_[c] : 0.0f;
        out.pollinationService = c < d.cellPollinationService_.size()
            ? d.cellPollinationService_[c] : 0.0f;
        if (c < d.state_.soilCells.size()) {
            const SoilBiotaCell& sc = d.state_.soilCells[c];
            out.microbialActivity = sc.microbialActivity;
            out.fungalActivity = sc.fungalActivity;
            out.earthwormActivity = sc.earthwormActivity;
            out.decompositionRate = sc.decompositionRateKgPerYear;
            out.organicCarbonKg = sc.organicCarbonKg;
            out.biomassKg = sc.microbialBiomassKg +
                            sc.saprotrophicFungalBiomassKg +
                            sc.mycorrhizalFungalBiomassKg +
                            sc.earthwormBiomassKg;
        }
        out.mycorrhizalConnectivity = c < d.cellMycorrhizalConnectivity_.size()
            ? d.cellMycorrhizalConnectivity_[c] : 0.0f;
        return true;
    }
    auto fillCell = [&](InsectInspection& ins, glm::vec2 p) {
        const std::size_t c = d.cellIndex(p.x, p.y);
        if (c < d.cellEnv_.size()) {
            ins.temperatureC = d.cellEnv_[c].temperatureC;
            ins.moisture = d.cellEnv_[c].moisture;
            ins.habitatSuitability = d.cellEnv_[c].habitatSuitability;
        }
        ins.flowerAvailability = c < d.cellFlowerAvailability_.size()
            ? d.cellFlowerAvailability_[c] : 0.0f;
        ins.pollinationService = c < d.cellPollinationService_.size()
            ? d.cellPollinationService_[c] : 0.0f;
        ins.mycorrhizalConnectivity = c < d.cellMycorrhizalConnectivity_.size()
            ? d.cellMycorrhizalConnectivity_[c] : 0.0f;
    };
    out.valid = true;
    out.entityKind = static_cast<std::uint8_t>(bestKind);
    if (bestKind == 0) {
        const InsectIndividual& ind = d.state_.individuals[bestIndex];
        out.entityId = ind.id;
        out.speciesIndex = ind.speciesIndex;
        out.regionIndex = ind.regionIndex;
        out.position = ind.position;
        out.elevationMeters = ind.elevationMeters;
        out.ageYears = ind.ageYears;
        out.health = ind.health;
        out.energy = ind.energy;
        out.hydration = ind.hydration;
        out.stress = ind.stress;
        out.behavior = ind.behavior;
        out.colonyId = ind.colonyId;
        out.flowerVisits = ind.flowerVisits;
        out.pollinationDeposited = ind.pollinationDeposited;
        out.feedingPressureKg = ind.feedingPressureKg;
        if (ind.speciesIndex < d.profiles_.size()) {
            const auto& p = d.profiles_[ind.speciesIndex];
            out.isPollinator = p.isPollinator();
            out.isHerbivore = p.isHerbivore();
            out.isPredator = p.isPredator();
            out.isDecomposer = p.isDecomposer();
        }
        fillCell(out, ind.position);
    } else if (bestKind == 1) {
        const InsectColony& col = d.state_.colonies[bestIndex];
        out.entityId = col.id;
        out.speciesIndex = col.speciesIndex;
        out.regionIndex = col.regionIndex;
        out.position = col.nestPosition;
        out.elevationMeters = col.nestElevationMeters;
        out.ageYears = col.ageYears;
        out.health = col.health;
        out.stress = col.stress;
        out.behavior = col.behavior;
        out.workers = col.workers;
        out.brood = col.brood;
        out.foodReserves = col.foodReserves;
        out.biomassKg = col.workers * (col.speciesIndex < d.profiles_.size()
            ? d.profiles_[col.speciesIndex].bodyMassKg : 0.0f);
        if (col.speciesIndex < d.profiles_.size()) {
            const auto& p = d.profiles_[col.speciesIndex];
            out.isPollinator = p.isPollinator();
            out.isHerbivore = p.isHerbivore();
            out.isPredator = p.isPredator();
            out.isDecomposer = p.isDecomposer();
        }
        fillCell(out, col.nestPosition);
    } else if (bestKind == 2) {
        const InsectPopulation& pop = d.state_.populations[bestIndex];
        out.entityId = pop.id;
        out.speciesIndex = pop.speciesIndex;
        out.regionIndex = pop.regionIndex;
        out.position = pop.center;
        out.elevationMeters = pop.elevationMeters;
        out.ageYears = pop.meanAgeYears;
        out.health = pop.meanHealth;
        out.energy = pop.meanEnergy;
        out.stress = pop.meanStress;
        out.count = static_cast<float>(pop.count);
        out.biomassKg = pop.totalBiomassKg;
        out.pollinationDeposited = pop.pollinationDeposited;
        out.feedingPressureKg = pop.feedingPressureKg;
        if (pop.speciesIndex < d.profiles_.size()) {
            const auto& p = d.profiles_[pop.speciesIndex];
            out.isPollinator = p.isPollinator();
            out.isHerbivore = p.isHerbivore();
            out.isPredator = p.isPredator();
            out.isDecomposer = p.isDecomposer();
        }
        fillCell(out, pop.center);
    } else {
        const MycorrhizalNetworkNode& node = d.state_.networkNodes[bestIndex];
        out.entityId = node.id;
        out.regionIndex = static_cast<std::uint32_t>(
            d.regionIndex(node.position.x, node.position.y));
        out.position = node.position;
        out.elevationMeters = node.elevationMeters;
        out.ageYears = node.ageYears;
        out.biomassKg = node.fungalBiomassKg;
        out.mycorrhizalColonization = node.colonization;
        fillCell(out, node.position);
    }
    return true;
}

bool InsectEcologyWorld::inspectIndividual(
    std::uint64_t id, InsectInspection& out) const {
    out = InsectInspection{};
    const Impl& d = *impl_;
    if (!d.valid_) return false;
    for (const InsectIndividual& ind : d.state_.individuals) {
        if (ind.id != id || !ind.active) continue;
        out.valid = true;
        out.entityKind = 0u;
        out.entityId = ind.id;
        out.speciesIndex = ind.speciesIndex;
        out.regionIndex = ind.regionIndex;
        out.position = ind.position;
        out.elevationMeters = ind.elevationMeters;
        out.ageYears = ind.ageYears;
        out.health = ind.health;
        out.energy = ind.energy;
        out.hydration = ind.hydration;
        out.stress = ind.stress;
        out.behavior = ind.behavior;
        out.colonyId = ind.colonyId;
        out.flowerVisits = ind.flowerVisits;
        out.pollinationDeposited = ind.pollinationDeposited;
        out.feedingPressureKg = ind.feedingPressureKg;
        const std::size_t c = d.cellIndex(ind.position.x, ind.position.y);
        if (c < d.cellEnv_.size()) {
            out.temperatureC = d.cellEnv_[c].temperatureC;
            out.moisture = d.cellEnv_[c].moisture;
            out.habitatSuitability = d.cellEnv_[c].habitatSuitability;
        }
        if (c < d.cellFlowerAvailability_.size())
            out.flowerAvailability = d.cellFlowerAvailability_[c];
        if (c < d.cellPollinationService_.size())
            out.pollinationService = d.cellPollinationService_[c];
        if (c < d.cellMycorrhizalConnectivity_.size())
            out.mycorrhizalConnectivity = d.cellMycorrhizalConnectivity_[c];
        if (ind.speciesIndex < d.profiles_.size()) {
            const auto& p = d.profiles_[ind.speciesIndex];
            out.isPollinator = p.isPollinator();
            out.isHerbivore = p.isHerbivore();
            out.isPredator = p.isPredator();
            out.isDecomposer = p.isDecomposer();
        }
        return true;
    }
    return false;
}

bool InsectEcologyWorld::inspectColony(
    std::uint64_t id, InsectInspection& out) const {
    out = InsectInspection{};
    const Impl& d = *impl_;
    if (!d.valid_) return false;
    for (const InsectColony& col : d.state_.colonies) {
        if (col.id != id || !col.active) continue;
        out.valid = true;
        out.entityKind = 1u;
        out.entityId = col.id;
        out.speciesIndex = col.speciesIndex;
        out.regionIndex = col.regionIndex;
        out.position = col.nestPosition;
        out.elevationMeters = col.nestElevationMeters;
        out.ageYears = col.ageYears;
        out.health = col.health;
        out.stress = col.stress;
        out.behavior = col.behavior;
        out.workers = col.workers;
        out.brood = col.brood;
        out.foodReserves = col.foodReserves;
        out.biomassKg = col.workers * (col.speciesIndex < d.profiles_.size()
            ? d.profiles_[col.speciesIndex].bodyMassKg : 0.0f);
        const std::size_t c = d.cellIndex(col.nestPosition.x,
                                          col.nestPosition.y);
        if (c < d.cellEnv_.size()) {
            out.temperatureC = d.cellEnv_[c].temperatureC;
            out.moisture = d.cellEnv_[c].moisture;
            out.habitatSuitability = d.cellEnv_[c].habitatSuitability;
        }
        if (c < d.cellFlowerAvailability_.size())
            out.flowerAvailability = d.cellFlowerAvailability_[c];
        if (c < d.cellPollinationService_.size())
            out.pollinationService = d.cellPollinationService_[c];
        if (c < d.cellMycorrhizalConnectivity_.size())
            out.mycorrhizalConnectivity = d.cellMycorrhizalConnectivity_[c];
        if (col.speciesIndex < d.profiles_.size()) {
            const auto& p = d.profiles_[col.speciesIndex];
            out.isPollinator = p.isPollinator();
            out.isHerbivore = p.isHerbivore();
            out.isPredator = p.isPredator();
            out.isDecomposer = p.isDecomposer();
        }
        return true;
    }
    return false;
}

float InsectEcologyWorld::flowerAvailabilityAt(float x, float z) const {
    const Impl& d = *impl_;
    if (!d.valid_ || !std::isfinite(x) || !std::isfinite(z)) return 0.0f;
    const std::size_t c = d.cellIndex(x, z);
    return c < d.cellFlowerAvailability_.size()
        ? d.cellFlowerAvailability_[c] : 0.0f;
}
float InsectEcologyWorld::pollinationServiceAt(float x, float z) const {
    const Impl& d = *impl_;
    if (!d.valid_ || !std::isfinite(x) || !std::isfinite(z)) return 0.0f;
    const std::size_t c = d.cellIndex(x, z);
    return c < d.cellPollinationService_.size()
        ? d.cellPollinationService_[c] : 0.0f;
}
float InsectEcologyWorld::soilOrganicCarbonAt(float x, float z) const {
    const Impl& d = *impl_;
    if (!d.valid_ || !std::isfinite(x) || !std::isfinite(z)) return 0.0f;
    const std::size_t c = d.cellIndex(x, z);
    if (c < d.cellOrganicCarbonKg_.size())
        return d.cellOrganicCarbonKg_[c];
    return 0.0f;
}

bool InsectEcologyWorld::applyDisturbance(
    const EcologicalDisturbanceEvent& event) {
    Impl& d = *impl_;
    if (!d.valid_ || !d.initialized_) return false;
    if (!std::isfinite(event.center.x) || !std::isfinite(event.center.y) ||
        !std::isfinite(event.radiusMeters) || event.radiusMeters <= 0.0f ||
        !std::isfinite(event.intensity))
        return false;
    const float intensity = std::clamp(event.intensity, 0.0f, 1.0f);
    const float radius = event.radiusMeters;
    const float radius2 = radius * radius;
    InsectDisturbanceRecord rec;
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
    for (std::size_t i = 0; i < d.state_.individuals.size(); ++i) {
        InsectIndividual& ind = d.state_.individuals[i];
        if (!ind.active) continue;
        const glm::vec2 diff = ind.position - event.center;
        const float dist2 = glm::dot(diff, diff);
        if (dist2 > radius2) continue;
        const float falloff = 1.0f - 0.65f *
            (std::sqrt(dist2) / radius);
        ++rec.affected;
        ind.stress = clamp01(ind.stress + intensity * 0.65f * falloff);
        if (drought) {
            ind.hydration = clamp01(ind.hydration -
                                    0.18f * intensity * falloff);
            ind.health = clamp01(ind.health - 0.08f * intensity * falloff);
            ind.behavior = static_cast<std::uint8_t>(
                InvertebrateBehavior::SeekingShelter);
            ind.targetPosition = ind.homeCenter;
            continue;
        }
        if (lethal) {
            const std::uint64_t h = hashCombine(
                splitmix64(static_cast<std::uint64_t>(event.seed) ^
                           static_cast<std::uint64_t>(event.id) ^
                           0x494E5345435444ull),
                ind.id);
            const float prob = intensity * 0.55f * falloff *
                (event.type == EcosystemDisturbanceType::Fire ? 1.15f : 1.0f);
            if (hash01(h) < prob) {
                const float b = ind.speciesIndex < d.profiles_.size()
                    ? d.profiles_[ind.speciesIndex].bodyMassKg : 0.0f;
                d.killIndividual(i, "disturbance");
                rec.mortalityBiomassKg += b;
            } else {
                ind.behavior = static_cast<std::uint8_t>(
                    InvertebrateBehavior::SeekingShelter);
                glm::vec2 away = diff;
                if (glm::length(away) < 1.0e-4f) away = ind.heading;
                if (glm::length(away) < 1.0e-4f) away = glm::vec2(1, 0);
                away = glm::normalize(away);
                ind.targetPosition = ind.position +
                    away * std::max(10.0f, radius * 0.5f);
            }
        } else {
            ind.behavior = static_cast<std::uint8_t>(
                InvertebrateBehavior::SeekingShelter);
            glm::vec2 away = diff;
            if (glm::length(away) < 1.0e-4f) away = ind.heading;
            if (glm::length(away) < 1.0e-4f) away = glm::vec2(1, 0);
            away = glm::normalize(away);
            ind.targetPosition = ind.position +
                away * std::max(10.0f, radius * 0.5f);
        }
    }
    for (InsectColony& col : d.state_.colonies) {
        if (!col.active) continue;
        const glm::vec2 diff = col.nestPosition - event.center;
        const float dist2 = glm::dot(diff, diff);
        if (dist2 > radius2) continue;
        const float falloff = 1.0f - 0.65f * (std::sqrt(dist2) / radius);
        rec.affected += static_cast<std::size_t>(
            std::max(0.0f, std::round(col.workers)));
        col.stress = clamp01(col.stress + intensity * 0.7f * falloff);
        col.alarmLevel = clamp01(std::max(col.alarmLevel,
                                          intensity * 0.9f * falloff));
        col.health = clamp01(col.health - 0.10f * intensity * falloff);
        col.foodReserves = std::max(0.0f,
            col.foodReserves * (1.0f - 0.15f * intensity * falloff));
        if (lethal || drought) {
            const float lossFrac = (lethal ? 0.22f : 0.08f) * intensity *
                                   falloff;
            const float lost = col.workers * lossFrac;
            col.workers = std::max(0.0f, col.workers - lost);
            col.workersLostTotal += lost;
            rec.mortalityBiomassKg += lost *
                (col.speciesIndex < d.profiles_.size()
                     ? d.profiles_[col.speciesIndex].bodyMassKg : 0.0f);
        }
        col.dormant = col.dormant || col.workers < 1.0f;
        if (col.workers < 0.5f || col.health <= 0.01f) {
            col.active = false;
            ++d.state_.deaths;
        }
    }
    for (InsectPopulation& pop : d.state_.populations) {
        if (!pop.active || pop.count == 0u) continue;
        const glm::vec2 diff = pop.center - event.center;
        const float dist2 = glm::dot(diff, diff);
        if (dist2 > radius2) continue;
        const float falloff = 1.0f - 0.65f * (std::sqrt(dist2) / radius);
        rec.affected += pop.count;
        pop.meanStress = clamp01(pop.meanStress +
                                 intensity * 0.6f * falloff);
        if (drought) {
            pop.meanHealth = clamp01(pop.meanHealth -
                                     0.06f * intensity * falloff);
            pop.meanEnergy = clamp01(pop.meanEnergy -
                                     0.12f * intensity * falloff);
        } else if (lethal) {
            const std::uint32_t lost = static_cast<std::uint32_t>(
                std::floor(static_cast<float>(pop.count) * intensity *
                           0.55f * falloff));
            const std::uint32_t remove = std::min(pop.count, lost);
            if (remove > 0u) {
                const float b = pop.speciesIndex < d.profiles_.size()
                    ? d.profiles_[pop.speciesIndex].bodyMassKg : 0.0f;
                pop.count -= remove;
                pop.totalBiomassKg = static_cast<float>(pop.count) * b;
                rec.mortalityBiomassKg += static_cast<float>(remove) * b;
                d.state_.deaths += remove;
            }
            if (pop.count == 0u) pop.active = false;
        }
    }
    for (SoilBiotaCell& sc : d.state_.soilCells) {
        const glm::vec2 diff = sc.center - event.center;
        if (glm::dot(diff, diff) > radius2) continue;
        sc.soilDisturbance = clamp01(sc.soilDisturbance + intensity * 0.5f);
        sc.microbialActivity = clamp01(sc.microbialActivity *
                                       (1.0f - 0.25f * intensity));
        sc.fungalActivity = clamp01(sc.fungalActivity *
                                    (1.0f - 0.30f * intensity));
        sc.earthwormActivity = clamp01(sc.earthwormActivity *
                                       (1.0f - 0.35f * intensity));
    }
    for (MycorrhizalNetworkNode& node : d.state_.networkNodes) {
        if (!node.active) continue;
        const glm::vec2 diff = node.position - event.center;
        if (glm::dot(diff, diff) > radius2) continue;
        const float falloff = 1.0f - 0.65f *
            (std::sqrt(glm::dot(diff, diff)) / radius);
        node.colonization = clamp01(node.colonization -
                                    0.25f * intensity * falloff);
        node.fungalBiomassKg = std::max(0.0f,
            node.fungalBiomassKg * (1.0f - 0.25f * intensity * falloff));
        ++rec.affected;
    }
    d.state_.individuals.erase(std::remove_if(d.state_.individuals.begin(),
        d.state_.individuals.end(),
        [](const InsectIndividual& ind) { return !ind.active; }),
        d.state_.individuals.end());
    d.state_.colonies.erase(std::remove_if(d.state_.colonies.begin(),
        d.state_.colonies.end(),
        [](const InsectColony& col) { return !col.active; }),
        d.state_.colonies.end());
    d.state_.populations.erase(std::remove_if(d.state_.populations.begin(),
        d.state_.populations.end(),
        [](const InsectPopulation& pop) { return !pop.active; }),
        d.state_.populations.end());
    d.state_.disturbances.push_back(rec);
    if (d.state_.disturbances.size() > kMaxDisturbances)
        d.state_.disturbances.erase(d.state_.disturbances.begin());
    d.state_.revision++;
    d.metricsCache_.clear();
    d.refreshCellEnvironments();
    d.rebuildDerived();
    return true;
}

void InsectEcologyWorld::setClimateForcing(
    float temperatureOffsetC, float precipitationScale, float moistureScale,
    float extraDroughtStress) {
    Impl& d = *impl_;
    d.state_.climateTemperatureOffsetC = std::clamp(
        std::isfinite(temperatureOffsetC) ? temperatureOffsetC : 0.0f,
        -25.0f, 25.0f);
    d.state_.climatePrecipitationScale = std::clamp(
        std::isfinite(precipitationScale) ? precipitationScale : 1.0f,
        0.1f, 4.0f);
    d.state_.climateMoistureScale = std::clamp(
        std::isfinite(moistureScale) ? moistureScale : 1.0f, 0.1f, 4.0f);
    d.state_.climateDroughtStress = std::clamp(
        std::isfinite(extraDroughtStress) ? extraDroughtStress : 0.0f,
        0.0f, 1.0f);
    d.state_.revision++;
    d.metricsCache_.clear();
    d.envDirty_ = true;
    d.refreshCellEnvironments();
    d.rebuildDerived();
}
float InsectEcologyWorld::climateTemperatureOffsetC() const {
    return impl_->state_.climateTemperatureOffsetC;
}
float InsectEcologyWorld::climatePrecipitationScale() const {
    return impl_->state_.climatePrecipitationScale;
}
float InsectEcologyWorld::climateMoistureScale() const {
    return impl_->state_.climateMoistureScale;
}
float InsectEcologyWorld::climateDroughtStress() const {
    return impl_->state_.climateDroughtStress;
}

InvertebrateRepresentation InsectEcologyWorld::representationAt(
    float x, float z) const {
    const Impl& d = *impl_;
    if (!d.valid_) return InvertebrateRepresentation::Individual;
    const int region = d.regionIndex(x, z);
    if (region < 0 || static_cast<std::size_t>(region) >=
            d.state_.regionRepresentation.size())
        return InvertebrateRepresentation::Individual;
    return static_cast<InvertebrateRepresentation>(
        d.state_.regionRepresentation[static_cast<std::size_t>(region)]);
}
InvertebrateRepresentation InsectEcologyWorld::representationAtRegion(
    int regionIndex) const {
    const Impl& d = *impl_;
    if (regionIndex < 0 || static_cast<std::size_t>(regionIndex) >=
            d.state_.regionRepresentation.size())
        return InvertebrateRepresentation::Individual;
    return static_cast<InvertebrateRepresentation>(
        d.state_.regionRepresentation[static_cast<std::size_t>(regionIndex)]);
}
bool InsectEcologyWorld::setRegionRepresentation(
    int regionIndex, InvertebrateRepresentation representation) {
    Impl& d = *impl_;
    if (!d.valid_ || regionIndex < 0 ||
        static_cast<std::size_t>(regionIndex) >= d.regionCount())
        return false;
    if (representation != InvertebrateRepresentation::Individual &&
        representation != InvertebrateRepresentation::SpatialPopulation)
        return false;
    const bool ok = d.convertRegion(regionIndex, representation);
    if (ok) {
        d.state_.regionLoaded[static_cast<std::size_t>(regionIndex)] =
            representation == InvertebrateRepresentation::Individual ? 1u : 0u;
        d.refreshCellEnvironments();
        d.rebuildDerived();
    }
    return ok;
}
void InsectEcologyWorld::setDetailFocus(
    glm::vec2 center, float detailedRadiusMeters, float cohortRadiusMeters) {
    Impl& d = *impl_;
    if (!std::isfinite(center.x) || !std::isfinite(center.y)) return;
    d.config_.detailCenterX = std::clamp(center.x, -65536.0f, 65536.0f);
    d.config_.detailCenterZ = std::clamp(center.y, -65536.0f, 65536.0f);
    d.config_.detailedRadiusMeters = std::clamp(
        std::isfinite(detailedRadiusMeters) ? detailedRadiusMeters : 512.0f,
        0.0f, 8192.0f);
    d.config_.cohortRadiusMeters = std::clamp(
        std::isfinite(cohortRadiusMeters) ? cohortRadiusMeters : 1536.0f,
        d.config_.detailedRadiusMeters, 16384.0f);
    d.applyRepresentationTransitions();
    d.refreshCellEnvironments();
    d.rebuildDerived();
}
bool InsectEcologyWorld::setRegionLoaded(int regionIndex, bool loaded) {
    Impl& d = *impl_;
    if (!d.valid_ || regionIndex < 0 ||
        static_cast<std::size_t>(regionIndex) >= d.regionCount())
        return false;
    d.state_.regionLoaded[static_cast<std::size_t>(regionIndex)] =
        loaded ? 1u : 0u;
    d.applyRepresentationTransitions();
    d.refreshCellEnvironments();
    d.rebuildDerived();
    return true;
}

// ── Render snapshot and wildlife food-web provider ────────────────────────
std::shared_ptr<const InsectRenderSnapshot>
InsectEcologyWorld::createRenderSnapshot() const {
    const Impl& d = *impl_;
    auto snap = std::make_shared<InsectRenderSnapshot>();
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
    const std::size_t est = d.state_.individuals.size() +
                            d.state_.colonies.size() * 2u +
                            d.state_.populations.size();
    snap->items_.reserve(est);
    const float timePhase = static_cast<float>(d.state_.timeYears * 365.25);
    for (const InsectIndividual& ind : d.state_.individuals) {
        if (!ind.active || ind.speciesIndex >= d.profiles_.size() ||
            !d.speciesEnabled(ind.speciesIndex))
            continue;
        const InvertebrateSpeciesProfile& p = d.profiles_[ind.speciesIndex];
        InsectRenderItem item;
        item.id = ind.id;
        item.speciesIndex = ind.speciesIndex;
        item.position = ind.position;
        item.previousPosition = ind.previousPosition;
        item.elevationMeters = ind.elevationMeters;
        item.altitudeMeters = ind.altitudeMeters;
        item.groundNormal = ind.groundNormal;
        item.heading = ind.heading;
        item.speedMps = ind.speedMps;
        item.wingPhase = std::fmod(timePhase *
            (8.0f + 12.0f * clamp01(p.flightSpeedMps / 6.0f)) +
            static_cast<float>(ind.id % 13u), 2.0f * kPi);
        item.behavior = ind.behavior;
        item.kind = 0u;
        item.scale = std::clamp(0.75f + 0.35f * ind.health, 0.5f, 1.25f);
        item.bodyLengthMeters = p.bodyLengthMeters;
        item.bodyHeightMeters = p.bodyHeightMeters;
        item.wingSpanMeters = p.wingSpanMeters;
        item.hasWings = p.hasWings;
        item.swarming = p.swarming;
        item.hasTrail = p.hasWings && ind.speedMps > 0.25f;
        item.aggregateCount = 1u;
        snap->items_.push_back(item);
    }
    for (const InsectColony& col : d.state_.colonies) {
        if (!col.active || col.speciesIndex >= d.profiles_.size() ||
            !d.speciesEnabled(col.speciesIndex))
            continue;
        const InvertebrateSpeciesProfile& p = d.profiles_[col.speciesIndex];
        InsectRenderItem entrance;
        entrance.id = (1ull << 62u) | col.id;
        entrance.speciesIndex = col.speciesIndex;
        entrance.position = col.nestPosition;
        entrance.previousPosition = col.nestPosition;
        entrance.elevationMeters = col.nestElevationMeters;
        entrance.altitudeMeters = 0.0f;
        entrance.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
        const float ang = static_cast<float>(col.id % 360u) *
                          (kPi / 180.0f);
        entrance.heading = glm::vec2(std::cos(ang), std::sin(ang));
        entrance.behavior = col.behavior;
        entrance.kind = 1u;
        entrance.scale = 1.0f;
        entrance.bodyLengthMeters = std::max(0.08f, p.bodyLengthMeters * 2.0f);
        entrance.bodyHeightMeters = std::max(0.05f, p.bodyHeightMeters * 2.0f);
        entrance.wingSpanMeters = 0.0f;
        entrance.hasWings = false;
        entrance.swarming = false;
        entrance.aggregateCount = static_cast<std::uint32_t>(
            std::max(1.0f, std::round(col.workers)));
        snap->items_.push_back(entrance);
        if (col.workers > 12.0f && col.activityLevel > 0.15f) {
            const float orbit = std::min(col.foragingRadiusMeters * 0.15f,
                                         18.0f);
            const float phase = static_cast<float>(
                std::fmod(d.state_.timeYears * 4.0 + col.id * 0.7, 1.0));
            const float a = phase * 2.0f * kPi;
            InsectRenderItem swarm;
            swarm.id = (2ull << 62u) | col.id;
            swarm.speciesIndex = col.speciesIndex;
            swarm.position = col.nestPosition +
                glm::vec2(std::cos(a), std::sin(a)) * orbit;
            swarm.previousPosition = col.nestPosition;
            const std::size_t sc = d.cellIndex(swarm.position.x,
                                               swarm.position.y);
            swarm.elevationMeters = sc < d.cellEnv_.size()
                ? d.cellEnv_[sc].elevationMeters
                : col.nestElevationMeters;
            swarm.altitudeMeters = p.hasWings ? 0.4f : 0.05f;
            swarm.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
            swarm.heading = glm::vec2(-std::sin(a), std::cos(a));
            swarm.speedMps = 0.4f + col.activityLevel;
            swarm.wingPhase = std::fmod(timePhase * 16.0f +
                                        static_cast<float>(col.id), 2.0f * kPi);
            swarm.behavior = col.behavior;
            swarm.kind = 2u;
            swarm.scale = 1.0f;
            swarm.bodyLengthMeters = p.bodyLengthMeters;
            swarm.bodyHeightMeters = p.bodyHeightMeters;
            swarm.wingSpanMeters = p.wingSpanMeters;
            swarm.hasWings = p.hasWings;
            swarm.swarming = true;
            swarm.aggregateCount = static_cast<std::uint32_t>(
                std::max(1.0f, std::min(col.workers, 80.0f)));
            snap->items_.push_back(swarm);
        }
    }
    for (const InsectPopulation& pop : d.state_.populations) {
        if (!pop.active || pop.count == 0u ||
            pop.speciesIndex >= d.profiles_.size() ||
            !d.speciesEnabled(pop.speciesIndex))
            continue;
        const InvertebrateSpeciesProfile& p = d.profiles_[pop.speciesIndex];
        InsectRenderItem item;
        item.id = (3ull << 62u) | pop.id;
        item.speciesIndex = pop.speciesIndex;
        item.position = pop.center;
        item.previousPosition = pop.center;
        item.elevationMeters = pop.elevationMeters;
        item.altitudeMeters = p.hasWings ? 0.35f : 0.0f;
        item.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
        const float ang = static_cast<float>(pop.id % 360u) *
                          (kPi / 180.0f);
        item.heading = glm::vec2(std::cos(ang), std::sin(ang));
        item.speedMps = 0.15f;
        item.wingPhase = std::fmod(timePhase * 10.0f +
                                   static_cast<float>(pop.id), 2.0f * kPi);
        item.behavior = static_cast<std::uint8_t>(
            p.isPollinator() ? InvertebrateBehavior::Foraging :
            p.isHerbivore() ? InvertebrateBehavior::Feeding :
            p.isDecomposer() ? InvertebrateBehavior::Scavenging :
            InvertebrateBehavior::Resting);
        item.kind = 2u;
        item.scale = 1.0f;
        item.bodyLengthMeters = p.bodyLengthMeters;
        item.bodyHeightMeters = p.bodyHeightMeters;
        item.wingSpanMeters = p.wingSpanMeters;
        item.hasWings = p.hasWings;
        item.swarming = p.swarming || pop.count > 8u;
        item.aggregateCount = pop.count;
        snap->items_.push_back(item);
    }
    return snap;
}

namespace {
bool wildlifeConsumesProfile(const InvertebrateSpeciesProfile& p,
                             const std::string& wildlifeSpeciesId) {
    if (wildlifeSpeciesId.empty()) return false;
    return std::find(p.consumedByWildlifeSpeciesIds.begin(),
                     p.consumedByWildlifeSpeciesIds.end(),
                     wildlifeSpeciesId) !=
           p.consumedByWildlifeSpeciesIds.end();
}
} // namespace

float InsectEcologyWorld::availableInsectBiomassKg(
    float x, float z, const std::string& wildlifeSpeciesId) const {
    const Impl& d = *impl_;
    if (!d.valid_ || !std::isfinite(x) || !std::isfinite(z) ||
        wildlifeSpeciesId.empty())
        return 0.0f;
    int col = 0, row = 0;
    if (!d.cellCoords(x, z, col, row)) return 0.0f;
    float total = 0.0f;
    for (int rr = std::max(0, row - 1); rr <= std::min(d.rows_ - 1, row + 1);
         ++rr) {
        for (int cc = std::max(0, col - 1);
             cc <= std::min(d.cols_ - 1, col + 1); ++cc) {
            const std::size_t c = static_cast<std::size_t>(rr) * d.cols_ + cc;
            if (c < d.cellIndividuals_.size()) {
                for (std::uint32_t idx : d.cellIndividuals_[c]) {
                    if (idx >= d.state_.individuals.size()) continue;
                    const InsectIndividual& ind = d.state_.individuals[idx];
                    if (!ind.active || ind.speciesIndex >= d.profiles_.size())
                        continue;
                    const auto& p = d.profiles_[ind.speciesIndex];
                    if (wildlifeConsumesProfile(p, wildlifeSpeciesId))
                        total += std::max(0.0f, p.bodyMassKg);
                }
            }
            if (c < d.cellPopulations_.size()) {
                for (std::uint32_t idx : d.cellPopulations_[c]) {
                    if (idx >= d.state_.populations.size()) continue;
                    const InsectPopulation& pop = d.state_.populations[idx];
                    if (!pop.active || pop.speciesIndex >= d.profiles_.size())
                        continue;
                    const auto& p = d.profiles_[pop.speciesIndex];
                    if (wildlifeConsumesProfile(p, wildlifeSpeciesId))
                        total += std::max(0.0f, pop.totalBiomassKg);
                }
            }
            if (c < d.cellColonies_.size()) {
                for (std::uint32_t idx : d.cellColonies_[c]) {
                    if (idx >= d.state_.colonies.size()) continue;
                    const InsectColony& col2 = d.state_.colonies[idx];
                    if (!col2.active ||
                        col2.speciesIndex >= d.profiles_.size())
                        continue;
                    const auto& p = d.profiles_[col2.speciesIndex];
                    if (wildlifeConsumesProfile(p, wildlifeSpeciesId))
                        total += col2.workers * std::max(0.0f, p.bodyMassKg) *
                                 0.10f;
                }
            }
            for (std::size_t s = 0; s < d.profiles_.size(); ++s) {
                if (!d.soilSpecies_[s] || !d.speciesEnabled(s)) continue;
                const auto& p = d.profiles_[s];
                if (!wildlifeConsumesProfile(p, wildlifeSpeciesId)) continue;
                const std::size_t slot = d.soilSlot(c, s);
                if (slot < d.state_.soilSpeciesBiomass.size())
                    total += 0.05f * std::max(
                        0.0f, d.state_.soilSpeciesBiomass[slot]);
            }
        }
    }
    return std::max(0.0f, total);
}

float InsectEcologyWorld::consumeInsectBiomassKg(
    float x, float z, const std::string& wildlifeSpeciesId,
    float demandKg) {
    Impl& d = *impl_;
    if (!d.valid_ || !std::isfinite(x) || !std::isfinite(z) ||
        wildlifeSpeciesId.empty() || !std::isfinite(demandKg) ||
        demandKg <= 0.0f)
        return 0.0f;
    int col = 0, row = 0;
    if (!d.cellCoords(x, z, col, row)) return 0.0f;
    float remaining = demandKg;
    float actual = 0.0f;
    for (int rr = std::max(0, row - 1); rr <= std::min(d.rows_ - 1, row + 1);
         ++rr) {
        for (int cc = std::max(0, col - 1);
             cc <= std::min(d.cols_ - 1, col + 1); ++cc) {
            if (!(remaining > 1.0e-8f)) break;
            const std::size_t c = static_cast<std::size_t>(rr) * d.cols_ + cc;
            // Populations first (small prey biomass quanta).
            if (c < d.cellPopulations_.size()) {
                for (std::uint32_t idx : d.cellPopulations_[c]) {
                    if (!(remaining > 1.0e-8f)) break;
                    if (idx >= d.state_.populations.size()) continue;
                    InsectPopulation& pop = d.state_.populations[idx];
                    if (!pop.active || pop.count == 0u ||
                        pop.speciesIndex >= d.profiles_.size())
                        continue;
                    const auto& p = d.profiles_[pop.speciesIndex];
                    if (!wildlifeConsumesProfile(p, wildlifeSpeciesId))
                        continue;
                    const float mass = std::max(1.0e-9f, p.bodyMassKg);
                    const std::uint32_t take = static_cast<std::uint32_t>(
                        std::min<float>(static_cast<float>(pop.count),
                            std::floor(remaining / mass)));
                    if (take == 0u) continue;
                    pop.count -= take;
                    pop.totalBiomassKg = static_cast<float>(pop.count) * mass;
                    const float got = static_cast<float>(take) * mass;
                    actual += got;
                    remaining -= got;
                    d.state_.deaths += take;
                    if (pop.count == 0u) pop.active = false;
                }
            }
            // Individuals.
            if (c < d.cellIndividuals_.size()) {
                for (std::uint32_t idx : d.cellIndividuals_[c]) {
                    if (!(remaining > 1.0e-8f)) break;
                    if (idx >= d.state_.individuals.size()) continue;
                    InsectIndividual& ind = d.state_.individuals[idx];
                    if (!ind.active || ind.speciesIndex >= d.profiles_.size())
                        continue;
                    const auto& p = d.profiles_[ind.speciesIndex];
                    if (!wildlifeConsumesProfile(p, wildlifeSpeciesId))
                        continue;
                    const float mass = std::max(1.0e-9f, p.bodyMassKg);
                    if (remaining + 1.0e-9f < mass) continue;
                    ind.active = false;
                    ++d.state_.deaths;
                    actual += mass;
                    remaining -= mass;
                }
            }
            // Colony forager fraction.
            if (c < d.cellColonies_.size()) {
                for (std::uint32_t idx : d.cellColonies_[c]) {
                    if (!(remaining > 1.0e-8f)) break;
                    if (idx >= d.state_.colonies.size()) continue;
                    InsectColony& col2 = d.state_.colonies[idx];
                    if (!col2.active ||
                        col2.speciesIndex >= d.profiles_.size())
                        continue;
                    const auto& p = d.profiles_[col2.speciesIndex];
                    if (!wildlifeConsumesProfile(p, wildlifeSpeciesId))
                        continue;
                    const float mass = std::max(1.0e-9f, p.bodyMassKg);
                    const float maxTake = col2.workers * 0.10f;
                    const float want = std::min(maxTake,
                        remaining / mass);
                    if (!(want > 0.0f)) continue;
                    col2.workers = std::max(0.0f, col2.workers - want);
                    col2.workersLostTotal += want;
                    const float got = want * mass;
                    actual += got;
                    remaining -= got;
                    if (col2.workers < 0.5f) col2.active = false;
                }
            }
            // Decomposer-associated soil resources (bounded fraction).
            for (std::size_t s = 0; s < d.profiles_.size(); ++s) {
                if (!(remaining > 1.0e-8f)) break;
                if (!d.soilSpecies_[s] || !d.speciesEnabled(s)) continue;
                const auto& p = d.profiles_[s];
                if (!wildlifeConsumesProfile(p, wildlifeSpeciesId)) continue;
                const std::size_t slot = d.soilSlot(c, s);
                if (slot >= d.state_.soilSpeciesBiomass.size()) continue;
                const float available = 0.05f *
                    std::max(0.0f, d.state_.soilSpeciesBiomass[slot]);
                const float take = std::min(available, remaining);
                if (!(take > 0.0f)) continue;
                d.state_.soilSpeciesBiomass[slot] = std::max(0.0f,
                    d.state_.soilSpeciesBiomass[slot] - take);
                actual += take;
                remaining -= take;
            }
        }
    }
    if (actual > 0.0f) {
        d.state_.wildlifeConsumedTotal += actual;
        d.state_.foodWebTransfers += 1.0;
        d.state_.revision++;
        d.metricsCache_.clear();
        d.state_.individuals.erase(std::remove_if(
            d.state_.individuals.begin(), d.state_.individuals.end(),
            [](const InsectIndividual& ind) { return !ind.active; }),
            d.state_.individuals.end());
        d.state_.colonies.erase(std::remove_if(
            d.state_.colonies.begin(), d.state_.colonies.end(),
            [](const InsectColony& col2) { return !col2.active; }),
            d.state_.colonies.end());
        d.state_.populations.erase(std::remove_if(
            d.state_.populations.begin(), d.state_.populations.end(),
            [](const InsectPopulation& pop) { return !pop.active; }),
            d.state_.populations.end());
        d.refreshCellEnvironments();
        d.rebuildDerived();
    }
    return actual;
}

// ── Serialization, deserialization and memory accounting ───────────────────
bool InsectEcologyWorld::Impl::writeJson(std::string& out) const {
    out.clear();
    if (!initialized_ || !valid_) return false;
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setNumber(root, "version", 1.0);
    setString(root, "worldId", worldId_);
    documentJsonSetMember(root, "config", config_.toJson());

    geojson::Value st;
    st.type = geojson::Value::Type::Object;
    setNumber(st, "timeYears", state_.timeYears);
    setNumber(st, "stepsCompleted", state_.stepsCompleted);
    setNumber(st, "flowerTimer", state_.flowerTimer);
    setNumber(st, "soilTimer", state_.soilTimer);
    setNumber(st, "networkTimer", state_.networkTimer);
    setNumber(st, "soilCursor", static_cast<double>(state_.soilCursor));
    setNumber(st, "revision", static_cast<double>(state_.revision));
    setNumber(st, "nextIndividualId", state_.nextIndividualId);
    setNumber(st, "nextColonyId", state_.nextColonyId);
    setNumber(st, "nextPopulationId", state_.nextPopulationId);
    setNumber(st, "nextNodeId", state_.nextNodeId);
    setNumber(st, "nextDisturbanceId", state_.nextDisturbanceId);
    setNumber(st, "climateTemperatureOffsetC",
              state_.climateTemperatureOffsetC);
    setNumber(st, "climatePrecipitationScale",
              state_.climatePrecipitationScale);
    setNumber(st, "climateMoistureScale", state_.climateMoistureScale);
    setNumber(st, "climateDroughtStress", state_.climateDroughtStress);
    setNumber(st, "flowerVisitsTotal", state_.flowerVisitsTotal);
    setNumber(st, "pollinationDepositedTotal",
              state_.pollinationDepositedTotal);
    setNumber(st, "pollinationSuccessVisits",
              state_.pollinationSuccessVisits);
    setNumber(st, "leafConsumedTotal", state_.leafConsumedTotal);
    setNumber(st, "flowerConsumedTotal", state_.flowerConsumedTotal);
    setNumber(st, "decompositionTotal", state_.decompositionTotal);
    setNumber(st, "mineralizationTotal", state_.mineralizationTotal);
    setNumber(st, "organicCarbonTotal", state_.organicCarbonTotal);
    setNumber(st, "predationBiomassTotal", state_.predationBiomassTotal);
    setNumber(st, "wildlifeConsumedTotal", state_.wildlifeConsumedTotal);
    setNumber(st, "foodWebTransfers", state_.foodWebTransfers);
    setNumber(st, "births", static_cast<double>(state_.births));
    setNumber(st, "deaths", static_cast<double>(state_.deaths));
    setNumber(st, "colonySwarms", static_cast<double>(state_.colonySwarms));
    setNumber(st, "flowerVisitsCount",
              static_cast<double>(state_.flowerVisitsCount));

    auto numberArray = [](std::initializer_list<double> values) {
        geojson::Value arr;
        arr.type = geojson::Value::Type::Array;
        arr.array.reserve(values.size());
        for (double v : values) {
            geojson::Value n;
            n.type = geojson::Value::Type::Number;
            n.number = v;
            arr.array.push_back(std::move(n));
        }
        return arr;
    };
    auto appendRow = [&](geojson::Value& list,
                         std::initializer_list<double> values) {
        list.array.push_back(numberArray(values));
    };

    geojson::Value individuals;
    individuals.type = geojson::Value::Type::Array;
    individuals.array.reserve(state_.individuals.size());
    for (const InsectIndividual& i : state_.individuals) {
        appendRow(individuals, {
            static_cast<double>(i.id), static_cast<double>(i.speciesIndex),
            static_cast<double>(i.regionIndex),
            static_cast<double>(i.colonyId), i.position.x, i.position.y,
            i.previousPosition.x, i.previousPosition.y, i.elevationMeters,
            i.groundNormal.x, i.groundNormal.y, i.groundNormal.z,
            i.heading.x, i.heading.y, i.velocity.x, i.velocity.y,
            i.speedMps, i.altitudeMeters, i.ageYears, i.health, i.energy,
            i.hydration, i.stress, i.activityTimer, i.flowerVisitCooldown,
            static_cast<double>(i.behavior), i.homeCenter.x, i.homeCenter.y,
            i.homeRadiusMeters, i.targetPosition.x, i.targetPosition.y,
            i.targetSpeciesIndex == 0xFFFFFFFFu
                ? -1.0 : static_cast<double>(i.targetSpeciesIndex),
            i.targetEntityId == 0xFFFFFFFFFFFFFFFFull
                ? -1.0 : static_cast<double>(i.targetEntityId),
            i.carriedPollen,
            static_cast<double>(i.lastFlowerSpecies), i.flowerVisits,
            i.pollinationDeposited, i.feedingPressureKg,
            i.reproductionTimer, i.active ? 1.0 : 0.0});
    }
    documentJsonSetMember(st, "individuals", std::move(individuals));

    geojson::Value colonies;
    colonies.type = geojson::Value::Type::Array;
    colonies.array.reserve(state_.colonies.size());
    for (const InsectColony& c : state_.colonies) {
        appendRow(colonies, {
            static_cast<double>(c.id), static_cast<double>(c.speciesIndex),
            static_cast<double>(c.regionIndex), c.nestPosition.x,
            c.nestPosition.y, c.nestElevationMeters, c.center.x, c.center.y,
            c.workers, c.reproductiveIndividuals, c.brood, c.nectarReserves,
            c.pollenReserves, c.foodReserves, c.foodCapacity, c.health,
            c.stress, c.ageYears, c.foragingRadiusMeters,
            c.territoryRadiusMeters, c.activityLevel, c.alarmLevel,
            c.foodCollectedTotalKg, c.pollinationDepositedTotal,
            c.workersLostTotal, c.swarmTimer,
            static_cast<double>(c.behavior),
            static_cast<double>(c.representation), c.dormant ? 1.0 : 0.0,
            c.active ? 1.0 : 0.0});
    }
    documentJsonSetMember(st, "colonies", std::move(colonies));

    geojson::Value populations;
    populations.type = geojson::Value::Type::Array;
    populations.array.reserve(state_.populations.size());
    for (const InsectPopulation& p : state_.populations) {
        appendRow(populations, {
            static_cast<double>(p.id), static_cast<double>(p.speciesIndex),
            static_cast<double>(p.regionIndex), static_cast<double>(p.cellCol),
            static_cast<double>(p.cellRow), p.center.x, p.center.y,
            p.elevationMeters, static_cast<double>(p.count),
            p.totalBiomassKg, p.meanAgeYears, p.meanHealth, p.meanEnergy,
            p.meanStress, p.feedingPressureKg, p.pollinationDeposited,
            p.reproductionAccumulator, static_cast<double>(p.representation),
            p.active ? 1.0 : 0.0});
    }
    documentJsonSetMember(st, "populations", std::move(populations));

    geojson::Value soilCells;
    soilCells.type = geojson::Value::Type::Array;
    soilCells.array.reserve(state_.soilCells.size());
    for (const SoilBiotaCell& c : state_.soilCells) {
        appendRow(soilCells, {
            static_cast<double>(c.cellCol), static_cast<double>(c.cellRow),
            c.center.x, c.center.y, c.elevationMeters, c.moisture,
            c.temperatureC, c.microbialBiomassKg,
            c.saprotrophicFungalBiomassKg, c.mycorrhizalFungalBiomassKg,
            c.earthwormBiomassKg, c.microbialActivity, c.fungalActivity,
            c.earthwormActivity, c.decompositionRateKgPerYear,
            c.mineralizedNutrientKg, c.organicCarbonKg, c.soilDisturbance,
            c.lastUpdateYear});
    }
    documentJsonSetMember(st, "soilCells", std::move(soilCells));
    setNumberArray(st, "soilSpeciesBiomass", state_.soilSpeciesBiomass);

    geojson::Value nodes;
    nodes.type = geojson::Value::Type::Array;
    nodes.array.reserve(state_.networkNodes.size());
    for (const MycorrhizalNetworkNode& n : state_.networkNodes) {
        appendRow(nodes, {
            static_cast<double>(n.id), static_cast<double>(n.cellCol),
            static_cast<double>(n.cellRow), n.position.x, n.position.y,
            n.elevationMeters,
            n.hostSpeciesIndex == 0xFFFFFFFFu
                ? -1.0 : static_cast<double>(n.hostSpeciesIndex),
            n.colonization, n.fungalBiomassKg, n.activity, n.compatibility,
            n.moisture, n.ageYears, n.active ? 1.0 : 0.0});
    }
    documentJsonSetMember(st, "networkNodes", std::move(nodes));

    geojson::Value edges;
    edges.type = geojson::Value::Type::Array;
    edges.array.reserve(state_.networkEdges.size());
    for (const MycorrhizalNetworkEdge& e : state_.networkEdges) {
        appendRow(edges, {
            static_cast<double>(e.nodeA), static_cast<double>(e.nodeB),
            e.strength, e.ageYears, e.active ? 1.0 : 0.0});
    }
    documentJsonSetMember(st, "networkEdges", std::move(edges));

    geojson::Value disturbances;
    disturbances.type = geojson::Value::Type::Array;
    disturbances.array.reserve(state_.disturbances.size());
    for (const InsectDisturbanceRecord& r : state_.disturbances) {
        appendRow(disturbances, {
            static_cast<double>(r.id), static_cast<double>(r.type),
            r.timeYears, r.center.x, r.center.y, r.radiusMeters,
            r.intensity, static_cast<double>(r.affected),
            r.mortalityBiomassKg});
    }
    documentJsonSetMember(st, "disturbances", std::move(disturbances));
    setNumberArray(st, "flowerResource", state_.flowerResource);
    std::vector<float> regionRep;
    regionRep.reserve(state_.regionRepresentation.size());
    for (std::uint8_t v : state_.regionRepresentation)
        regionRep.push_back(static_cast<float>(v));
    setNumberArray(st, "regionRepresentation", regionRep);
    std::vector<float> regionLoaded;
    regionLoaded.reserve(state_.regionLoaded.size());
    for (std::uint8_t v : state_.regionLoaded)
        regionLoaded.push_back(static_cast<float>(v));
    setNumberArray(st, "regionLoaded", regionLoaded);
    documentJsonSetMember(root, "state", std::move(st));
    out = documentJsonString(root);
    return !out.empty();
}

bool InsectEcologyWorld::Impl::readJson(
    const std::string& json,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation, EcologicalWorld* ecology,
    bool keepCheckpoints) {
    (void)keepCheckpoints;
    initialized_ = false;
    valid_ = false;
    lastError_.clear();
    if (!environment || !environment->valid()) {
        lastError_ = "insect ecology deserialization requires a valid environment";
        return false;
    }
    geojson::Value root = documentJsonParseOrNull(json);
    if (!root.isObject()) {
        lastError_ = "insect ecology serialized state is not valid JSON";
        return false;
    }
    double version = 0.0;
    if (!documentJsonReadNumber(root, "version", version) ||
        std::llround(version) != 1) {
        lastError_ = "unsupported insect ecology serialization version";
        return false;
    }
    environment_ = std::move(environment);
    surfaceFormation_ = surfaceFormation;
    ecology_ = ecology;
    if (const geojson::Value* cfgNode = root.find("config");
        cfgNode && cfgNode->isObject())
        config_.fromJson(*cfgNode);
    config_.sanitize();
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
    stepYears_ = config_.effectiveTimeStepYears();
    worldId_ = makeWorldId(config_.seed, bounds_, regionSize_, step_);
    std::string serializedWorldId;
    if (documentJsonReadString(root, "worldId", serializedWorldId) &&
        !serializedWorldId.empty() && serializedWorldId != worldId_) {
        lastError_ = "insect ecology world id mismatch";
        return false;
    }
    resolveRelationships();
    if (ecology_ && ecology_->valid() && config_.pollinationGating)
        ecology_->setPollinationRequired(true);
    const geojson::Value* st = root.find("state");
    if (!st || !st->isObject()) {
        lastError_ = "insect ecology serialized state missing";
        return false;
    }
    state_ = StateData{};
    auto readScalar = [&](const char* key, double def) {
        double v = def;
        if (!documentJsonReadNumber(*st, key, v) || !std::isfinite(v))
            return def;
        return v;
    };
    state_.timeYears = std::max(0.0, readScalar("timeYears", 0.0));
    state_.stepsCompleted = static_cast<int>(std::max(0.0,
        std::round(readScalar("stepsCompleted", 0.0))));
    state_.revision = static_cast<std::uint64_t>(std::max(0.0,
        std::round(readScalar("revision", 0.0))));
    state_.flowerTimer = static_cast<float>(std::max(0.0,
        readScalar("flowerTimer", config_.flowerUpdateIntervalYears)));
    state_.soilTimer = static_cast<float>(std::max(0.0,
        readScalar("soilTimer", config_.soilUpdateIntervalYears)));
    state_.networkTimer = static_cast<float>(std::max(0.0,
        readScalar("networkTimer", config_.networkUpdateIntervalYears)));
    state_.soilCursor = static_cast<std::uint32_t>(std::max(0.0,
        std::round(readScalar("soilCursor", 0.0))));
    state_.nextIndividualId = static_cast<std::uint32_t>(std::max(1.0,
        std::round(readScalar("nextIndividualId", 1.0))));
    state_.nextColonyId = static_cast<std::uint32_t>(std::max(1.0,
        std::round(readScalar("nextColonyId", 1.0))));
    state_.nextPopulationId = static_cast<std::uint32_t>(std::max(1.0,
        std::round(readScalar("nextPopulationId", 1.0))));
    state_.nextNodeId = static_cast<std::uint32_t>(std::max(1.0,
        std::round(readScalar("nextNodeId", 1.0))));
    state_.nextDisturbanceId = static_cast<std::uint32_t>(std::max(1.0,
        std::round(readScalar("nextDisturbanceId", 1.0))));
    state_.climateTemperatureOffsetC =
        static_cast<float>(readScalar("climateTemperatureOffsetC", 0.0));
    state_.climatePrecipitationScale =
        static_cast<float>(readScalar("climatePrecipitationScale", 1.0));
    state_.climateMoistureScale =
        static_cast<float>(readScalar("climateMoistureScale", 1.0));
    state_.climateDroughtStress =
        static_cast<float>(readScalar("climateDroughtStress", 0.0));
    state_.flowerVisitsTotal = readScalar("flowerVisitsTotal", 0.0);
    state_.pollinationDepositedTotal =
        readScalar("pollinationDepositedTotal", 0.0);
    state_.pollinationSuccessVisits =
        readScalar("pollinationSuccessVisits", 0.0);
    state_.leafConsumedTotal = readScalar("leafConsumedTotal", 0.0);
    state_.flowerConsumedTotal = readScalar("flowerConsumedTotal", 0.0);
    state_.decompositionTotal = readScalar("decompositionTotal", 0.0);
    state_.mineralizationTotal = readScalar("mineralizationTotal", 0.0);
    state_.organicCarbonTotal = readScalar("organicCarbonTotal", 0.0);
    state_.predationBiomassTotal = readScalar("predationBiomassTotal", 0.0);
    state_.wildlifeConsumedTotal = readScalar("wildlifeConsumedTotal", 0.0);
    state_.foodWebTransfers = readScalar("foodWebTransfers", 0.0);
    state_.births = static_cast<std::uint64_t>(std::max(0.0,
        std::round(readScalar("births", 0.0))));
    state_.deaths = static_cast<std::uint64_t>(std::max(0.0,
        std::round(readScalar("deaths", 0.0))));
    state_.colonySwarms = static_cast<std::uint64_t>(std::max(0.0,
        std::round(readScalar("colonySwarms", 0.0))));
    state_.flowerVisitsCount = static_cast<std::uint64_t>(std::max(0.0,
        std::round(readScalar("flowerVisitsCount", 0.0))));

    auto getRowValue = [](const geojson::Value& row, std::size_t index,
                          double& out) {
        if (!row.isArray() || index >= row.array.size()) return false;
        const geojson::Value& v = row.array[index];
        if (v.type != geojson::Value::Type::Number ||
            !std::isfinite(v.number))
            return false;
        out = v.number;
        return true;
    };
    auto parseRows = [&](const char* key,
                         const std::function<bool(const geojson::Value&,
                                                  std::size_t)>& fn) {
        const geojson::Value* node = st->find(key);
        if (!node) return true;
        if (!node->isArray()) return false;
        for (std::size_t i = 0; i < node->array.size(); ++i) {
            const geojson::Value& row = node->array[i];
            if (!row.isArray() || !fn(row, i)) {
                lastError_ = std::string("malformed insect ecology array: ") +
                             key;
                return false;
            }
        }
        return true;
    };
    bool ok = true;
    ok = ok && parseRows("individuals",
        [&](const geojson::Value& row, std::size_t) {
            if (!row.isArray() || row.array.size() < 40u) return false;
            double v[40];
            for (int i = 0; i < 40; ++i)
                if (!getRowValue(row, static_cast<std::size_t>(i), v[i]))
                    return false;
            InsectIndividual ind;
            ind.id = static_cast<std::uint64_t>(std::max(0.0, v[0]));
            ind.speciesIndex = static_cast<std::uint32_t>(std::max(0.0, v[1]));
            ind.regionIndex = static_cast<std::uint32_t>(std::max(0.0, v[2]));
            ind.colonyId = static_cast<std::uint64_t>(std::max(0.0, v[3]));
            ind.position = {static_cast<float>(v[4]), static_cast<float>(v[5])};
            ind.previousPosition = {static_cast<float>(v[6]),
                                    static_cast<float>(v[7])};
            ind.elevationMeters = static_cast<float>(v[8]);
            ind.groundNormal = {static_cast<float>(v[9]),
                                static_cast<float>(v[10]),
                                static_cast<float>(v[11])};
            ind.heading = {static_cast<float>(v[12]), static_cast<float>(v[13])};
            ind.velocity = {static_cast<float>(v[14]), static_cast<float>(v[15])};
            ind.speedMps = static_cast<float>(v[16]);
            ind.altitudeMeters = static_cast<float>(v[17]);
            ind.ageYears = static_cast<float>(v[18]);
            ind.health = clamp01(static_cast<float>(v[19]));
            ind.energy = clamp01(static_cast<float>(v[20]));
            ind.hydration = clamp01(static_cast<float>(v[21]));
            ind.stress = clamp01(static_cast<float>(v[22]));
            ind.activityTimer = static_cast<float>(v[23]);
            ind.flowerVisitCooldown = static_cast<float>(v[24]);
            ind.behavior = static_cast<std::uint8_t>(
                std::clamp(static_cast<int>(std::lround(v[25])), 0, 9));
            ind.homeCenter = {static_cast<float>(v[26]), static_cast<float>(v[27])};
            ind.homeRadiusMeters = std::max(0.1f, static_cast<float>(v[28]));
            ind.targetPosition = {static_cast<float>(v[29]),
                                  static_cast<float>(v[30])};
            ind.targetSpeciesIndex = v[31] < 0.0 ? 0xFFFFFFFFu :
                static_cast<std::uint32_t>(std::llround(v[31]));
            ind.targetEntityId = v[32] < 0.0 ? 0xFFFFFFFFFFFFFFFFull :
                static_cast<std::uint64_t>(std::llround(v[32]));
            ind.carriedPollen = clamp01(static_cast<float>(v[33]));
            ind.lastFlowerSpecies = static_cast<int>(std::lround(v[34]));
            ind.flowerVisits = std::max(0.0f, static_cast<float>(v[35]));
            ind.pollinationDeposited =
                std::max(0.0f, static_cast<float>(v[36]));
            ind.feedingPressureKg = std::max(0.0f, static_cast<float>(v[37]));
            ind.reproductionTimer = static_cast<float>(v[38]);
            ind.active = v[39] != 0.0;
            if (ind.speciesIndex >= profiles_.size()) ind.active = false;
            state_.individuals.push_back(ind);
            return true;
        });
    ok = ok && parseRows("colonies",
        [&](const geojson::Value& row, std::size_t) {
            if (!row.isArray() || row.array.size() < 30u) return false;
            double v[30];
            for (int i = 0; i < 30; ++i)
                if (!getRowValue(row, static_cast<std::size_t>(i), v[i]))
                    return false;
            InsectColony c;
            c.id = static_cast<std::uint64_t>(std::max(0.0, v[0]));
            c.speciesIndex = static_cast<std::uint32_t>(std::max(0.0, v[1]));
            c.regionIndex = static_cast<std::uint32_t>(std::max(0.0, v[2]));
            c.nestPosition = {static_cast<float>(v[3]), static_cast<float>(v[4])};
            c.nestElevationMeters = static_cast<float>(v[5]);
            c.center = {static_cast<float>(v[6]), static_cast<float>(v[7])};
            c.workers = std::max(0.0f, static_cast<float>(v[8]));
            c.reproductiveIndividuals = std::max(0.0f, static_cast<float>(v[9]));
            c.brood = std::max(0.0f, static_cast<float>(v[10]));
            c.nectarReserves = std::max(0.0f, static_cast<float>(v[11]));
            c.pollenReserves = std::max(0.0f, static_cast<float>(v[12]));
            c.foodReserves = std::max(0.0f, static_cast<float>(v[13]));
            c.foodCapacity = std::max(0.1f, static_cast<float>(v[14]));
            c.health = clamp01(static_cast<float>(v[15]));
            c.stress = clamp01(static_cast<float>(v[16]));
            c.ageYears = std::max(0.0f, static_cast<float>(v[17]));
            c.foragingRadiusMeters = std::max(2.0f, static_cast<float>(v[18]));
            c.territoryRadiusMeters = std::max(2.0f, static_cast<float>(v[19]));
            c.activityLevel = clamp01(static_cast<float>(v[20]));
            c.alarmLevel = clamp01(static_cast<float>(v[21]));
            c.foodCollectedTotalKg = std::max(0.0f, static_cast<float>(v[22]));
            c.pollinationDepositedTotal =
                std::max(0.0f, static_cast<float>(v[23]));
            c.workersLostTotal = std::max(0.0f, static_cast<float>(v[24]));
            c.swarmTimer = std::max(0.0f, static_cast<float>(v[25]));
            c.behavior = static_cast<std::uint8_t>(
                std::clamp(static_cast<int>(std::lround(v[26])), 0, 9));
            c.representation = static_cast<std::uint8_t>(
                std::clamp(static_cast<int>(std::lround(v[27])), 0, 4));
            c.dormant = v[28] != 0.0;
            c.active = v[29] != 0.0;
            if (c.speciesIndex >= profiles_.size() || c.workers < 0.5f)
                c.active = false;
            state_.colonies.push_back(c);
            return true;
        });
    ok = ok && parseRows("populations",
        [&](const geojson::Value& row, std::size_t) {
            if (!row.isArray() || row.array.size() < 19u) return false;
            double v[19];
            for (int i = 0; i < 19; ++i)
                if (!getRowValue(row, static_cast<std::size_t>(i), v[i]))
                    return false;
            InsectPopulation p;
            p.id = static_cast<std::uint64_t>(std::max(0.0, v[0]));
            p.speciesIndex = static_cast<std::uint32_t>(std::max(0.0, v[1]));
            p.regionIndex = static_cast<std::uint32_t>(std::max(0.0, v[2]));
            p.cellCol = static_cast<int>(std::lround(v[3]));
            p.cellRow = static_cast<int>(std::lround(v[4]));
            p.center = {static_cast<float>(v[5]), static_cast<float>(v[6])};
            p.elevationMeters = static_cast<float>(v[7]);
            p.count = static_cast<std::uint32_t>(std::max(0.0, v[8]));
            p.totalBiomassKg = std::max(0.0f, static_cast<float>(v[9]));
            p.meanAgeYears = std::max(0.0f, static_cast<float>(v[10]));
            p.meanHealth = clamp01(static_cast<float>(v[11]));
            p.meanEnergy = clamp01(static_cast<float>(v[12]));
            p.meanStress = clamp01(static_cast<float>(v[13]));
            p.feedingPressureKg = std::max(0.0f, static_cast<float>(v[14]));
            p.pollinationDeposited = std::max(0.0f, static_cast<float>(v[15]));
            p.reproductionAccumulator = static_cast<float>(v[16]);
            p.representation = static_cast<std::uint8_t>(
                std::clamp(static_cast<int>(std::lround(v[17])), 0, 4));
            p.active = v[18] != 0.0 && p.count > 0u;
            if (p.speciesIndex >= profiles_.size()) p.active = false;
            state_.populations.push_back(p);
            return true;
        });
    std::size_t parsedSoilCells = 0u;
    ok = ok && parseRows("soilCells",
        [&](const geojson::Value& row, std::size_t) {
            if (!row.isArray() || row.array.size() < 19u) return false;
            double v[19];
            for (int i = 0; i < 19; ++i)
                if (!getRowValue(row, static_cast<std::size_t>(i), v[i]))
                    return false;
            SoilBiotaCell c;
            c.cellCol = static_cast<int>(std::lround(v[0]));
            c.cellRow = static_cast<int>(std::lround(v[1]));
            c.center = {static_cast<float>(v[2]), static_cast<float>(v[3])};
            c.elevationMeters = static_cast<float>(v[4]);
            c.moisture = clamp01(static_cast<float>(v[5]));
            c.temperatureC = static_cast<float>(v[6]);
            c.microbialBiomassKg = std::max(0.0f, static_cast<float>(v[7]));
            c.saprotrophicFungalBiomassKg =
                std::max(0.0f, static_cast<float>(v[8]));
            c.mycorrhizalFungalBiomassKg =
                std::max(0.0f, static_cast<float>(v[9]));
            c.earthwormBiomassKg = std::max(0.0f, static_cast<float>(v[10]));
            c.microbialActivity = clamp01(static_cast<float>(v[11]));
            c.fungalActivity = clamp01(static_cast<float>(v[12]));
            c.earthwormActivity = clamp01(static_cast<float>(v[13]));
            c.decompositionRateKgPerYear =
                std::max(0.0f, static_cast<float>(v[14]));
            c.mineralizedNutrientKg =
                std::max(0.0f, static_cast<float>(v[15]));
            c.organicCarbonKg = std::max(0.0f, static_cast<float>(v[16]));
            c.soilDisturbance = clamp01(static_cast<float>(v[17]));
            c.lastUpdateYear = static_cast<float>(v[18]);
            state_.soilCells.push_back(c);
            ++parsedSoilCells;
            return true;
        });
    ok = ok && parseRows("networkNodes",
        [&](const geojson::Value& row, std::size_t) {
            if (!row.isArray() || row.array.size() < 14u) return false;
            double v[14];
            for (int i = 0; i < 14; ++i)
                if (!getRowValue(row, static_cast<std::size_t>(i), v[i]))
                    return false;
            MycorrhizalNetworkNode n;
            n.id = static_cast<std::uint64_t>(std::max(0.0, v[0]));
            n.cellCol = static_cast<int>(std::lround(v[1]));
            n.cellRow = static_cast<int>(std::lround(v[2]));
            n.position = {static_cast<float>(v[3]), static_cast<float>(v[4])};
            n.elevationMeters = static_cast<float>(v[5]);
            n.hostSpeciesIndex = v[6] < 0.0 ? 0xFFFFFFFFu :
                static_cast<std::uint32_t>(std::llround(v[6]));
            n.colonization = clamp01(static_cast<float>(v[7]));
            n.fungalBiomassKg = std::max(0.0f, static_cast<float>(v[8]));
            n.activity = clamp01(static_cast<float>(v[9]));
            n.compatibility = clamp01(static_cast<float>(v[10]));
            n.moisture = clamp01(static_cast<float>(v[11]));
            n.ageYears = std::max(0.0f, static_cast<float>(v[12]));
            n.active = v[13] != 0.0;
            state_.networkNodes.push_back(n);
            return true;
        });
    ok = ok && parseRows("networkEdges",
        [&](const geojson::Value& row, std::size_t) {
            if (!row.isArray() || row.array.size() < 5u) return false;
            double v[5];
            for (int i = 0; i < 5; ++i)
                if (!getRowValue(row, static_cast<std::size_t>(i), v[i]))
                    return false;
            MycorrhizalNetworkEdge e;
            e.nodeA = static_cast<std::uint64_t>(std::max(0.0, v[0]));
            e.nodeB = static_cast<std::uint64_t>(std::max(0.0, v[1]));
            e.strength = clamp01(static_cast<float>(v[2]));
            e.ageYears = std::max(0.0f, static_cast<float>(v[3]));
            e.active = v[4] != 0.0;
            state_.networkEdges.push_back(e);
            return true;
        });
    ok = ok && parseRows("disturbances",
        [&](const geojson::Value& row, std::size_t) {
            if (!row.isArray() || row.array.size() < 9u) return false;
            double v[9];
            for (int i = 0; i < 9; ++i)
                if (!getRowValue(row, static_cast<std::size_t>(i), v[i]))
                    return false;
            InsectDisturbanceRecord r;
            r.id = static_cast<std::uint32_t>(std::max(0.0, v[0]));
            r.type = static_cast<std::uint8_t>(std::clamp(
                static_cast<int>(std::lround(v[1])), 0, 4));
            r.timeYears = static_cast<float>(v[2]);
            r.center = {static_cast<float>(v[3]), static_cast<float>(v[4])};
            r.radiusMeters = static_cast<float>(v[5]);
            r.intensity = static_cast<float>(v[6]);
            r.affected = static_cast<std::size_t>(std::max(0.0, v[7]));
            r.mortalityBiomassKg = static_cast<float>(v[8]);
            state_.disturbances.push_back(r);
            return true;
        });
    if (!ok) {
        state_ = StateData{};
        return false;
    }
    const std::size_t cells = cellCount();
    const std::size_t sCount = profiles_.size();
    const std::size_t slotsPerCell = std::max<std::size_t>(
        1u, ecologySpeciesCount_);
    auto readFloats = [&](const char* key, std::vector<float>& out) {
        std::vector<float> values;
        if (!readNumberArray(*st, key, values)) return;
        out = std::move(values);
    };
    readFloats("soilSpeciesBiomass", state_.soilSpeciesBiomass);
    state_.soilSpeciesBiomass.resize(cells * std::max<std::size_t>(1u, sCount),
                                     0.0f);
    readFloats("flowerResource", state_.flowerResource);
    state_.flowerResource.resize(cells * slotsPerCell, 0.0f);
    for (float& v : state_.flowerResource) v = clamp01(v);
    std::vector<float> regionRep;
    readFloats("regionRepresentation", regionRep);
    state_.regionRepresentation.assign(regionCount(),
        static_cast<std::uint8_t>(InvertebrateRepresentation::Individual));
    for (std::size_t i = 0; i < regionRep.size() && i < regionCount(); ++i)
        state_.regionRepresentation[i] = static_cast<std::uint8_t>(
            std::clamp(static_cast<int>(std::lround(regionRep[i])),
                       0, static_cast<int>(InvertebrateRepresentation::Count) - 1));
    std::vector<float> regionLoaded;
    readFloats("regionLoaded", regionLoaded);
    state_.regionLoaded.assign(regionCount(), 1u);
    for (std::size_t i = 0; i < regionLoaded.size() && i < regionCount(); ++i)
        state_.regionLoaded[i] = regionLoaded[i] != 0.0f ? 1u : 0u;

    cellEnv_.clear();
    cellEnvBaseValid_.clear();
    cellBaseMoisture_.clear();
    refreshCellEnvironments();
    state_.soilCells.resize(cells);
    for (std::size_t c = 0; c < cells; ++c) {
        SoilBiotaCell& sc = state_.soilCells[c];
        if (c >= parsedSoilCells) {
            sc.cellCol = static_cast<int>(c) % cols_;
            sc.cellRow = static_cast<int>(c) / cols_;
            sc.center = cellCenter(sc.cellCol, sc.cellRow);
            if (c < cellEnv_.size()) {
                sc.elevationMeters = cellEnv_[c].elevationMeters;
                sc.moisture = cellEnv_[c].moisture;
                sc.temperatureC = cellEnv_[c].temperatureC;
            }
        }
    }
    // Ensure stable IDs remain unique after restoration.
    std::uint64_t maxIndividualId = 0u, maxColonyId = 0u, maxPopId = 0u,
                  maxNodeId = 0u, maxDisturbanceId = 0u;
    for (const InsectIndividual& i : state_.individuals)
        maxIndividualId = std::max(maxIndividualId, i.id);
    for (const InsectColony& c : state_.colonies)
        maxColonyId = std::max(maxColonyId, c.id);
    for (const InsectPopulation& p : state_.populations)
        maxPopId = std::max(maxPopId, p.id);
    for (const MycorrhizalNetworkNode& n : state_.networkNodes)
        maxNodeId = std::max(maxNodeId, n.id);
    for (const InsectDisturbanceRecord& r : state_.disturbances)
        maxDisturbanceId = std::max(maxDisturbanceId,
                                    static_cast<std::uint64_t>(r.id));
    state_.nextIndividualId = static_cast<std::uint32_t>(std::max<
        std::uint64_t>(state_.nextIndividualId, maxIndividualId + 1u));
    state_.nextColonyId = static_cast<std::uint32_t>(std::max<
        std::uint64_t>(state_.nextColonyId, maxColonyId + 1u));
    state_.nextPopulationId = static_cast<std::uint32_t>(std::max<
        std::uint64_t>(state_.nextPopulationId, maxPopId + 1u));
    state_.nextNodeId = static_cast<std::uint32_t>(std::max<
        std::uint64_t>(state_.nextNodeId, maxNodeId + 1u));
    state_.nextDisturbanceId = static_cast<std::uint32_t>(std::max<
        std::uint64_t>(state_.nextDisturbanceId, maxDisturbanceId + 1u));

    pendingImpact_.assign(cells, PendingImpact{});
    pendingPollination_.assign(cells * slotsPerCell, 0.0f);
    syntheticPollinationService_.assign(cells, 0.0f);
    cellDecompositionRatePersistent_.assign(cells, 0.0f);
    for (std::size_t c = 0; c < cells; ++c)
        cellDecompositionRatePersistent_[c] =
            state_.soilCells[c].decompositionRateKgPerYear;
    paused_ = false;
    cancelled_ = false;
    metricsCache_.clear();
    metricsCacheHits_ = 0u;
    envDirty_ = true;
    refreshFlowersAndPlants();
    rebuildDerived();
    valid_ = true;
    initialized_ = true;
    return true;
}

std::string InsectEcologyWorld::serialize() const {
    std::string out;
    if (!impl_->writeJson(out)) return {};
    return out;
}
bool InsectEcologyWorld::deserialize(
    const std::string& json,
    std::shared_ptr<const EnvironmentalField> environment,
    const SurfaceFormationField* surfaceFormation, EcologicalWorld* ecology,
    std::vector<InvertebrateSpeciesProfile> profiles) {
    Impl& d = *impl_;
    if (profiles.empty()) profiles = defaultInvertebrateSpeciesProfiles();
    for (InvertebrateSpeciesProfile& p : profiles) p.sanitize();
    d.profiles_ = std::move(profiles);
    const bool ok = d.readJson(json, std::move(environment), surfaceFormation,
                               ecology, false);
    if (ok) {
        d.initialState_ = d.state_;
        d.initialEcologyState_ = (d.ecology_ && d.ecology_->valid())
            ? d.ecology_->serialize() : std::string{};
        d.checkpoints_.clear();
    }
    return ok;
}
std::size_t InsectEcologyWorld::memoryBytes() const {
    const Impl& d = *impl_;
    std::size_t bytes = sizeof(*this) + sizeof(Impl);
    bytes += d.state_.individuals.capacity() * sizeof(InsectIndividual);
    bytes += d.state_.colonies.capacity() * sizeof(InsectColony);
    bytes += d.state_.populations.capacity() * sizeof(InsectPopulation);
    bytes += d.state_.soilCells.capacity() * sizeof(SoilBiotaCell);
    bytes += d.state_.soilSpeciesBiomass.capacity() * sizeof(float);
    bytes += d.state_.networkNodes.capacity() * sizeof(MycorrhizalNetworkNode);
    bytes += d.state_.networkEdges.capacity() * sizeof(MycorrhizalNetworkEdge);
    bytes += d.state_.flowerResource.capacity() * sizeof(float);
    bytes += d.state_.disturbances.capacity() * sizeof(InsectDisturbanceRecord);
    bytes += d.state_.regionRepresentation.capacity();
    bytes += d.state_.regionLoaded.capacity();
    bytes += d.initialState_.individuals.capacity() * sizeof(InsectIndividual);
    bytes += d.initialState_.colonies.capacity() * sizeof(InsectColony);
    bytes += d.initialState_.populations.capacity() * sizeof(InsectPopulation);
    bytes += d.initialState_.soilCells.capacity() * sizeof(SoilBiotaCell);
    bytes += d.initialState_.soilSpeciesBiomass.capacity() * sizeof(float);
    bytes += d.initialState_.networkNodes.capacity() *
             sizeof(MycorrhizalNetworkNode);
    bytes += d.initialState_.networkEdges.capacity() *
             sizeof(MycorrhizalNetworkEdge);
    bytes += d.initialState_.flowerResource.capacity() * sizeof(float);
    for (const InsectCheckpoint& cp : d.checkpoints_)
        bytes += cp.name.capacity() + cp.serializedState.capacity();
    bytes += d.profiles_.capacity() * sizeof(InvertebrateSpeciesProfile);
    for (const InvertebrateSpeciesProfile& p : d.profiles_)
        bytes += p.id.capacity() + p.commonName.capacity() +
                 p.scientificName.capacity() +
                 (p.hostPlantSpeciesIds.capacity() +
                  p.preySpeciesIds.capacity() +
                  p.consumedByWildlifeSpeciesIds.capacity()) *
                     sizeof(std::string);
    bytes += d.cellEnv_.capacity() * sizeof(InsectEnvironmentSample);
    bytes += (d.cellPlantBiomass_.capacity() + d.cellFlowerPotential_.capacity() +
              d.cellFlowerVisits_.capacity() +
              d.cellPollinationSuccess_.capacity() +
              d.cellPollinationService_.capacity() +
              d.cellHerbivory_.capacity() + d.cellDecomposition_.capacity() +
              d.cellPollinatorActivity_.capacity() +
              d.cellPollinatorBiomass_.capacity() +
              d.cellInsectBiomass_.capacity() +
              d.cellColonyCount_.capacity() + d.cellSoilActivity_.capacity() +
              d.cellFungalBiomass_.capacity() +
              d.cellOrganicTurnover_.capacity() +
              d.cellMycorrhizalConnectivity_.capacity() +
              d.cellFoodWeb_.capacity() +
              d.cellPlantReproductiveSuccess_.capacity() +
              d.cellFlowerAvailability_.capacity() +
              d.cellLitterKg_.capacity() + d.cellDeadwoodKg_.capacity() +
              d.cellOrganicCarbonKg_.capacity() +
              d.cellSoilNutrient_.capacity() +
              d.cellSoilDisturbance_.capacity()) * sizeof(float);
    return bytes;
}
