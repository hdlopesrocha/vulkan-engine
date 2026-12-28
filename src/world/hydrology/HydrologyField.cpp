#include "src/world/hydrology/HydrologyField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <queue>
#include <unordered_set>
#include <utility>

#include "src/core/math/Perlin2D.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/linear/LinearFeatureControlPoint.hpp"
#include "src/world/linear/LinearFeatureCurve.hpp"

namespace {

constexpr float kPriorityFloodEpsilon = 1.0e-4f;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kFlowDeltaEpsilon = 1.0e-6f;
constexpr std::uint32_t kLowIdMask = 0x7fffffffu;
constexpr std::uint32_t kHighIdBit = 0x80000000u;

inline float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

inline float mixValue(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0 + 1.0e-8f))
        return value >= edge1 ? 1.0f : 0.0f;
    const float t = clamp01((value - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

std::uint64_t worldHash(float x, float z, std::uint32_t seed) {
    const std::uint32_t xb = static_cast<std::uint32_t>(
        std::llround(static_cast<double>(x) * 16.0));
    const std::uint32_t zb = static_cast<std::uint32_t>(
        std::llround(static_cast<double>(z) * 16.0));
    return mix64(((static_cast<std::uint64_t>(xb) << 32) |
                  static_cast<std::uint64_t>(zb)) ^
                 (static_cast<std::uint64_t>(seed) *
                  0x9e3779b97f4a7c15ull));
}

std::uint32_t stableId(std::uint64_t key, std::unordered_set<std::uint32_t>& used,
                       bool highBit = false) {
    std::uint32_t id = static_cast<std::uint32_t>(mix64(key) & kLowIdMask);
    if (highBit) id |= kHighIdBit;
    if (id == 0u) id = highBit ? kHighIdBit : 1u;
    while (used.find(id) != used.end()) {
        ++id;
        if ((id & kLowIdMask) == 0u) id = (highBit ? kHighIdBit : 0u) | 1u;
    }
    used.insert(id);
    return id;
}

constexpr std::array<int, 8> kDx = {1, 1, 0, -1, -1, -1, 0, 1};
constexpr std::array<int, 8> kDz = {0, 1, 1, 1, 0, -1, -1, -1};

bool isBoundaryCell(int col, int row, int cols, int rows) {
    return col == 0 || row == 0 || col == cols - 1 || row == rows - 1;
}

struct FlowQueueItem {
    float level = 0.0f;
    std::uint32_t cell = 0u;
};

struct FlowQueueGreater {
    bool operator()(const FlowQueueItem& a, const FlowQueueItem& b) const {
        if (a.level != b.level) return a.level > b.level;
        return a.cell > b.cell;
    }
};

float soilInfiltration(SoilClass soil) {
    switch (soil) {
        case SoilClass::Bedrock: return 0.05f;
        case SoilClass::ThinSoil: return 0.22f;
        case SoilClass::Sandy: return 0.78f;
        case SoilClass::Gravelly: return 0.82f;
        case SoilClass::Alluvial: return 0.58f;
        case SoilClass::Loam: return 0.50f;
        case SoilClass::Count:
        default: return 0.35f;
    }
}

float geologicalInfiltration(GeologicalClass geology) {
    switch (geology) {
        case GeologicalClass::ExposedRock: return 0.06f;
        case GeologicalClass::Sedimentary: return 0.26f;
        case GeologicalClass::Soil: return 0.55f;
        case GeologicalClass::Sand: return 0.76f;
        case GeologicalClass::Gravel: return 0.80f;
        case GeologicalClass::AlluvialDeposit: return 0.68f;
        case GeologicalClass::Unknown:
        case GeologicalClass::Count:
        default: return 0.42f;
    }
}

float formationRetention(GeologicalFormationClass formation) {
    switch (formation) {
        case GeologicalFormationClass::Lowland: return 0.60f;
        case GeologicalFormationClass::Basin: return 0.86f;
        case GeologicalFormationClass::MountainRange: return 0.18f;
        case GeologicalFormationClass::RidgeBelt: return 0.24f;
        case GeologicalFormationClass::Escarpment: return 0.32f;
        case GeologicalFormationClass::Valley: return 0.76f;
        case GeologicalFormationClass::StrataBench: return 0.46f;
        case GeologicalFormationClass::Unknown:
        case GeologicalFormationClass::Count:
        default: return 0.45f;
    }
}

HydrologyChannelClass classifyChannel(int strahlerOrder, float areaMeters2,
                                      float minChannelArea) {
    const float ratio = areaMeters2 / std::max(minChannelArea, 1.0f);
    if (strahlerOrder <= 1)
        return ratio < 1.5f ? HydrologyChannelClass::HeadwaterStream
                            : HydrologyChannelClass::Stream;
    if (strahlerOrder == 2) return HydrologyChannelClass::Tributary;
    if (strahlerOrder == 3) return HydrologyChannelClass::River;
    return HydrologyChannelClass::MainRiver;
}

// Grid boundary of a 4-connected lake cell set, chained into the largest
// closed loop (outer shoreline) in world metres.
std::vector<glm::vec2> buildShoreline(
    const std::vector<std::uint32_t>& cells,
    const std::vector<std::uint8_t>& componentMask, int cols, int rows,
    float step, const glm::vec2& gridMin) {
    struct Edge {
        int x = 0;
        int z = 0;
    };
    auto cellOf = [cols](int col, int row) {
        return static_cast<std::size_t>(row) * static_cast<std::size_t>(cols) +
               static_cast<std::size_t>(col);
    };
    auto inside = [&](int col, int row) {
        if (col < 0 || row < 0 || col >= cols || row >= rows) return false;
        return componentMask[cellOf(col, row)] != 0;
    };
    // Directed lattice edges keyed by start corner (doubled lattice coords).
    std::unordered_map<std::uint64_t, std::vector<Edge>> outgoing;
    auto cornerKey = [](int x, int z) {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) |
               static_cast<std::uint64_t>(static_cast<std::uint32_t>(z));
    };
    auto addEdge = [&](int x0, int z0, int x1, int z1) {
        outgoing[cornerKey(x0, z0)].push_back(Edge{x1, z1});
    };
    for (std::uint32_t cell : cells) {
        const int col = static_cast<int>(cell % static_cast<std::uint32_t>(cols));
        const int row = static_cast<int>(cell / static_cast<std::uint32_t>(cols));
        const int x0 = 2 * col - 1;
        const int x1 = 2 * col + 1;
        const int z0 = 2 * row - 1;
        const int z1 = 2 * row + 1;
        if (!inside(col, row - 1)) addEdge(x0, z0, x1, z0);
        if (!inside(col + 1, row)) addEdge(x1, z0, x1, z1);
        if (!inside(col, row + 1)) addEdge(x1, z1, x0, z1);
        if (!inside(col - 1, row)) addEdge(x0, z1, x0, z0);
    }
    std::vector<glm::vec2> best;
    double bestArea = -1.0;
    std::size_t guard = 0;
    const std::size_t maxGuard =
        outgoing.size() * 4u + cells.size() * 16u + 64u;
    while (!outgoing.empty() && guard++ < maxGuard) {
        // Pick the smallest remaining key deterministically.
        auto firstIt = outgoing.end();
        for (auto it = outgoing.begin(); it != outgoing.end(); ++it) {
            if (firstIt == outgoing.end() || it->first < firstIt->first)
                firstIt = it;
        }
        if (firstIt == outgoing.end()) break;
        const std::uint64_t startKey = firstIt->first;
        int cx = static_cast<int>(startKey >> 32);
        int cz = static_cast<int>(startKey & 0xffffffffu);
        std::vector<glm::vec2> loop;
        std::size_t loopGuard = 0;
        while (loopGuard++ < maxGuard) {
            const std::uint64_t key = cornerKey(cx, cz);
            auto it = outgoing.find(key);
            if (it == outgoing.end() || it->second.empty()) break;
            Edge next = it->second.back();
            it->second.pop_back();
            if (it->second.empty()) outgoing.erase(it);
            loop.emplace_back(
                gridMin.x + 0.5f * step * static_cast<float>(cx),
                gridMin.y + 0.5f * step * static_cast<float>(cz));
            cx = next.x;
            cz = next.z;
            if (cornerKey(cx, cz) == startKey) break;
        }
        if (loop.size() < 3) continue;
        double twiceArea = 0.0;
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const glm::vec2& a = loop[i];
            const glm::vec2& b = loop[(i + 1) % loop.size()];
            twiceArea += static_cast<double>(a.x) * b.y -
                         static_cast<double>(b.x) * a.y;
        }
        const double area = std::fabs(twiceArea) * 0.5;
        if (area > bestArea) {
            bestArea = area;
            best = std::move(loop);
        }
    }
    return best;
}

bool descendingPathToBoundary(const std::vector<float>& heights, int cols,
                              int rows, std::uint32_t startCell) {
    if (startCell == std::numeric_limits<std::uint32_t>::max())
        return false;
    const int startCol = static_cast<int>(startCell % static_cast<std::uint32_t>(cols));
    const int startRow = static_cast<int>(startCell / static_cast<std::uint32_t>(cols));
    if (isBoundaryCell(startCol, startRow, cols, rows)) return true;
    const std::size_t n = heights.size();
    std::vector<std::uint8_t> visited(n, 0u);
    std::vector<std::uint32_t> stack;
    stack.push_back(startCell);
    visited[startCell] = 1u;
    while (!stack.empty()) {
        const std::uint32_t cur = stack.back();
        stack.pop_back();
        const int col = static_cast<int>(cur % static_cast<std::uint32_t>(cols));
        const int row = static_cast<int>(cur / static_cast<std::uint32_t>(cols));
        if (isBoundaryCell(col, row, cols, rows)) return true;
        const float hCur = heights[cur];
        for (int dir = 0; dir < 8; ++dir) {
            const int nc = col + kDx[static_cast<std::size_t>(dir)];
            const int nr = row + kDz[static_cast<std::size_t>(dir)];
            if (nc < 0 || nr < 0 || nc >= cols || nr >= rows) continue;
            const std::size_t ni =
                static_cast<std::size_t>(nr) * static_cast<std::size_t>(cols) +
                static_cast<std::size_t>(nc);
            if (visited[ni]) continue;
            if (heights[ni] >= hCur - 1.0e-4f) continue;
            visited[ni] = 1u;
            stack.push_back(static_cast<std::uint32_t>(ni));
        }
    }
    return false;
}

} // namespace

HydrologyField::HydrologyField() { config_.sanitize(); }

HydrologyField::HydrologyField(
    std::shared_ptr<const HeightFunction> terrain,
    const EnvironmentalField* environmentField, const BoundingBox& bounds,
    float waterLevelMeters, const HydrologyConfig& config,
    const HydrologyRunoffInput* climateRunoffInput)
    : config_(config), bounds_(bounds) {
    config_.sanitize();
    waterLevel_ = std::isfinite(waterLevelMeters) ? waterLevelMeters : 0.0f;
    build(std::move(terrain), environmentField, waterLevel_,
          climateRunoffInput);
}

void HydrologyField::build(std::shared_ptr<const HeightFunction> terrain,
                           const EnvironmentalField* environmentField,
                           float waterLevelMeters,
                           const HydrologyRunoffInput* climateRunoffInput) {
    valid_ = false;
    if (!terrain) return;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float width = mx.x - mn.x;
    const float depth = mx.z - mn.z;
    step_ = config_.resolutionMeters;
    if (!(width > 0.0f) || !(depth > 0.0f) || !(mx.y >= mn.y) ||
        !(step_ > 0.0f)) {
        return;
    }
    cols_ = std::max(2, static_cast<int>(std::ceil(width / step_)) + 1);
    rows_ = std::max(2, static_cast<int>(std::ceil(depth / step_)) + 1);
    const std::size_t n =
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
    const float cellArea = step_ * step_;
    const glm::vec2 gridMin(mn.x, mn.z);
    auto cellX = [&](int col) {
        return mn.x + static_cast<float>(col) * step_;
    };
    auto cellZ = [&](int row) {
        return mn.z + static_cast<float>(row) * step_;
    };
    auto cellIndex = [&](int col, int row) -> std::uint32_t {
        return static_cast<std::uint32_t>(
            static_cast<std::size_t>(row) *
                static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(col));
    };
    auto sampleHeight = [&](float x, float z) -> float {
        const float gx = std::clamp((x - mn.x) / step_, 0.0f,
                                    static_cast<float>(cols_ - 1));
        const float gz = std::clamp((z - mn.z) / step_, 0.0f,
                                    static_cast<float>(rows_ - 1));
        const int c0 = std::min(cols_ - 2, static_cast<int>(std::floor(gx)));
        const int r0 = std::min(rows_ - 2, static_cast<int>(std::floor(gz)));
        const float tx = clamp01(gx - static_cast<float>(c0));
        const float tz = clamp01(gz - static_cast<float>(r0));
        const float h00 = heights_[
            static_cast<std::size_t>(r0) * static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0)];
        const float h10 = heights_[
            static_cast<std::size_t>(r0) * static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0 + 1)];
        const float h01 = heights_[
            static_cast<std::size_t>(r0 + 1) * static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0)];
        const float h11 = heights_[
            static_cast<std::size_t>(r0 + 1) * static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0 + 1)];
        return mixValue(mixValue(h00, h10, tx), mixValue(h01, h11, tx), tz);
    };

    heights_.assign(n, 0.0f);
    slope_.assign(n, 0.0f);
    runoff_.assign(n, 0.0f);
    accumulation_.assign(n, 0.0f);
    channelPotential_.assign(n, 0.0f);
    relativeFlow_.assign(n, 0.0f);
    waterDistance_.assign(n, 0.0f);
    waterProximity_.assign(n, 0.0f);
    hydrologyMoisture_.assign(n, 0.0f);
    wetland_.assign(n, 0.0f);
    flood_.assign(n, 0.0f);
    drainageDensity_.assign(n, 0.0f);
    erosion_.assign(n, 0.0f);
    sediment_.assign(n, 0.0f);
    width_.assign(n, 0.0f);
    flowDirection_.assign(n, 8u);
    channelMember_.assign(n, 0u);
    lakeCell_.assign(n, 0u);
    ocean_.assign(n, 0u);
    closedBasin_.assign(n, 0u);
    strahler_.assign(n, 0u);
    channelClass_.assign(n, 0u);
    wetnessClass_.assign(n, 0u);
    downstream_.assign(n, kInvalidCell);
    watershedId_.assign(n, 0u);
    drainageBasinId_.assign(n, 0u);
    lakeId_.assign(n, 0u);
    channelSegmentId_.assign(n, 0u);
    riverId_.assign(n, 0u);
    receivingRiverId_.assign(n, 0u);
    rivers_.clear();
    lakes_.clear();
    riverById_.clear();
    lakeById_.clear();
    channelCellCount_ = 0u;
    lakeCellCount_ = 0u;
    closedBasinCellCount_ = 0u;
    oceanCellCount_ = 0u;

    std::vector<float> baseMoisture(n, 0.0f);
    std::vector<float> valleyScore(n, 0.0f);
    std::vector<float> curvature(n, 0.0f);
    std::vector<float> rockHardness(n, 0.5f);
    std::vector<float> rockExposure(n, 0.0f);
    std::vector<float> soilDepthMeters(n, 0.0f);
    std::vector<float> retention(n, 0.5f);

    const EnvironmentProperty envMask =
        EnvironmentProperty::Elevation | EnvironmentProperty::Slope |
        EnvironmentProperty::Curvature | EnvironmentProperty::RidgeValley |
        EnvironmentProperty::GeologicalClass |
        EnvironmentProperty::RockExposure |
        EnvironmentProperty::RockHardness | EnvironmentProperty::SoilClass |
        EnvironmentProperty::SoilDepth | EnvironmentProperty::Moisture |
        EnvironmentProperty::FormationClass |
        EnvironmentProperty::FormationStructure;
    const float environmentalMaxSoilDepth =
        environmentField ? std::max(environmentField->config().maxSoilDepthMeters,
                                    0.1f)
                         : 2.5f;
    const float geologicalStrength = config_.geologicalInfluenceStrength;
    bool envUsable = environmentField && environmentField->valid();
    const bool climateInputUsable =
        climateRunoffInput && climateRunoffInput->valid() &&
        climateRunoffInput->gridWidth == cols_ &&
        climateRunoffInput->gridHeight == rows_ &&
        std::fabs(climateRunoffInput->cellStepMeters - step_) <= 1.0e-4f &&
        std::fabs(climateRunoffInput->originXZ.x - mn.x) <= 1.0e-3f &&
        std::fabs(climateRunoffInput->originXZ.y - mn.z) <= 1.0e-3f;
    for (int row = 0; row < rows_; ++row) {
        const float z = cellZ(row);
        for (int col = 0; col < cols_; ++col) {
            const float x = cellX(col);
            const std::size_t i =
                static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(cols_) +
                static_cast<std::size_t>(col);
            EnvironmentFieldSample sample;
            bool sampled = envUsable &&
                           environmentField->sample(x, z, envMask, sample);
            // The terrain argument is always the routing/world surface of
            // record; the environmental field contributes derived geology /
            // soil / moisture properties and never overrides terrain heights.
            float h = terrain->getHeightAt(x, z);
            if (!std::isfinite(h)) h = waterLevelMeters;
            heights_[i] = h;
            if (sampled) {
                slope_[i] = std::isfinite(sample.slope) ? sample.slope : 0.0f;
                valleyScore[i] = std::isfinite(sample.valleyScore)
                                     ? clamp01(sample.valleyScore)
                                     : 0.0f;
                curvature[i] = std::isfinite(sample.curvaturePerMeter)
                                   ? sample.curvaturePerMeter
                                   : 0.0f;
                rockHardness[i] = std::isfinite(sample.rockHardness)
                                      ? clamp01(sample.rockHardness)
                                      : 0.5f;
                rockExposure[i] = std::isfinite(sample.rockExposure)
                                      ? clamp01(sample.rockExposure)
                                      : 0.0f;
                soilDepthMeters[i] = std::isfinite(sample.soilDepthMeters)
                                         ? std::max(0.0f,
                                                    sample.soilDepthMeters)
                                         : 0.0f;
                baseMoisture[i] = std::isfinite(sample.moisture)
                                      ? clamp01(sample.moisture)
                                      : 0.25f;
                const float soilNorm =
                    clamp01(soilDepthMeters[i] / environmentalMaxSoilDepth);
                const float rawInfiltration = clamp01(
                    0.30f * soilNorm +
                    0.30f * soilInfiltration(sample.soilClass) +
                    0.25f * geologicalInfiltration(sample.geologicalClass) +
                    0.15f * formationRetention(
                                sample.geologicalFormation.formation));
                const float rawRunoff = 1.0f - rawInfiltration;
                runoff_[i] = clamp01(mixValue(0.75f, rawRunoff,
                                              geologicalStrength));
                retention[i] = clamp01(mixValue(0.5f, rawInfiltration,
                                                geologicalStrength));
            } else {
                slope_[i] = 0.0f;
                valleyScore[i] = 0.0f;
                curvature[i] = 0.0f;
                baseMoisture[i] = 0.25f;
                runoff_[i] = mixValue(0.75f, 0.65f, geologicalStrength);
                retention[i] = mixValue(0.5f, 0.35f, geologicalStrength);
            }
            if (climateInputUsable) {
                const float rain =
                    clamp01(climateRunoffInput->rainRunoff[i]);
                const float melt =
                    clamp01(climateRunoffInput->snowmeltRunoff[i]);
                const float soil =
                    clamp01(climateRunoffInput->soilMoisture[i]);
                const float climateRunoff =
                    clamp01(0.65f * rain + 0.35f * melt);
                const float baseRunoff = clamp01(runoff_[i]);
                const float modulated = clamp01(
                    baseRunoff * (0.45f + 0.55f * climateRunoff) +
                    0.35f * climateRunoff + 0.10f * soil);
                runoff_[i] = clamp01(mixValue(
                    baseRunoff, modulated,
                    clamp01(climateRunoffInput->strength)));
            }
            ocean_[i] =
                heights_[i] <= waterLevelMeters + config_.coastalMarginMeters
                    ? 1u
                    : 0u;
            if (ocean_[i]) ++oceanCellCount_;
        }
    }
    if (!envUsable) {
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i =
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(cols_) +
                    static_cast<std::size_t>(col);
                const std::size_t left =
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(cols_) +
                    static_cast<std::size_t>(std::max(0, col - 1));
                const std::size_t right =
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(cols_) +
                    static_cast<std::size_t>(std::min(cols_ - 1, col + 1));
                const std::size_t up =
                    static_cast<std::size_t>(std::max(0, row - 1)) *
                        static_cast<std::size_t>(cols_) +
                    static_cast<std::size_t>(col);
                const std::size_t down =
                    static_cast<std::size_t>(std::min(rows_ - 1, row + 1)) *
                        static_cast<std::size_t>(cols_) +
                    static_cast<std::size_t>(col);
                const float gx =
                    (heights_[right] - heights_[left]) /
                    (step_ * (col == 0 || col == cols_ - 1 ? 1.0f : 2.0f));
                const float gz =
                    (heights_[down] - heights_[up]) /
                    (step_ * (row == 0 || row == rows_ - 1 ? 1.0f : 2.0f));
                slope_[i] = std::sqrt(gx * gx + gz * gz);
            }
        }
    }

    std::vector<float> filled(n, 0.0f);
    std::vector<float> spill(n, 0.0f);
    std::vector<std::uint32_t> popOrder;
    popOrder.reserve(n);
    std::vector<std::uint32_t> sortedByHeight;
    const bool rawSinks =
        config_.depressionMode == HydrologyDepressionMode::RawSinks;
    if (rawSinks) {
        filled = heights_;
        spill = heights_;
        sortedByHeight.resize(n);
        std::iota(sortedByHeight.begin(), sortedByHeight.end(), 0u);
        std::sort(sortedByHeight.begin(), sortedByHeight.end(),
                  [&](std::uint32_t a, std::uint32_t b) {
                      if (heights_[a] != heights_[b])
                          return heights_[a] > heights_[b];
                      return a < b;
                  });
    } else {
        std::vector<std::uint8_t> visited(n, 0u);
        std::priority_queue<FlowQueueItem, std::vector<FlowQueueItem>,
                            FlowQueueGreater>
            open;
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                if (!isBoundaryCell(col, row, cols_, rows_)) continue;
                const std::uint32_t idx = cellIndex(col, row);
                visited[idx] = 1u;
                filled[idx] = heights_[idx];
                spill[idx] = heights_[idx];
                open.push(FlowQueueItem{filled[idx], idx});
            }
        }
        while (!open.empty()) {
            const FlowQueueItem item = open.top();
            open.pop();
            const std::uint32_t cur = item.cell;
            popOrder.push_back(cur);
            const int col =
                static_cast<int>(cur % static_cast<std::uint32_t>(cols_));
            const int row =
                static_cast<int>(cur / static_cast<std::uint32_t>(cols_));
            for (int dir = 0; dir < 8; ++dir) {
                const int nc = col + kDx[static_cast<std::size_t>(dir)];
                const int nr = row + kDz[static_cast<std::size_t>(dir)];
                if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_) continue;
                const std::uint32_t nb = cellIndex(nc, nr);
                if (visited[nb]) continue;
                visited[nb] = 1u;
                const float h = heights_[nb];
                if (h <= filled[cur]) {
                    filled[nb] = filled[cur] + kPriorityFloodEpsilon;
                    spill[nb] = spill[cur];
                } else {
                    filled[nb] = h;
                    spill[nb] = h;
                }
                open.push(FlowQueueItem{filled[nb], nb});
            }
        }
    }

    // Dominant steepest-descent D8 direction (used for connectivity and
    // watershed propagation under both D8 and MFD accumulation).
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            const std::uint32_t cur = cellIndex(col, row);
            if (isBoundaryCell(col, row, cols_, rows_)) {
                flowDirection_[cur] = 8u;
                downstream_[cur] = kInvalidCell;
                continue;
            }
            float bestSlope = 0.0f;
            int bestNeighbor = -1;
            int bestDir = -1;
            for (int dir = 0; dir < 8; ++dir) {
                const int nc = col + kDx[static_cast<std::size_t>(dir)];
                const int nr = row + kDz[static_cast<std::size_t>(dir)];
                if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_) continue;
                const std::uint32_t nb = cellIndex(nc, nr);
                const float delta = filled[cur] - filled[nb];
                if (!(delta > kFlowDeltaEpsilon)) continue;
                const float dist =
                    (kDx[static_cast<std::size_t>(dir)] != 0 &&
                     kDz[static_cast<std::size_t>(dir)] != 0)
                        ? step_ * 1.41421356237f
                        : step_;
                const float slopeValue = delta / dist;
                if (slopeValue > bestSlope + 1.0e-7f ||
                    (std::fabs(slopeValue - bestSlope) <= 1.0e-7f &&
                     (bestNeighbor < 0 ||
                      nb < static_cast<std::uint32_t>(bestNeighbor)))) {
                    bestSlope = slopeValue;
                    bestNeighbor = static_cast<int>(nb);
                    bestDir = dir;
                }
            }
            if (bestNeighbor >= 0) {
                downstream_[cur] = static_cast<std::uint32_t>(bestNeighbor);
                flowDirection_[cur] = static_cast<std::uint8_t>(bestDir);
            } else {
                downstream_[cur] = kInvalidCell;
                flowDirection_[cur] = 8u;
            }
        }
    }

    // Upstream->downstream processing order for accumulation and channel
    // connectivity; downstream->upstream is its reverse.
    auto forEachUpstreamCell = [&](auto&& fn) {
        if (rawSinks) {
            for (std::uint32_t idx : sortedByHeight) fn(idx);
        } else {
            for (auto it = popOrder.rbegin(); it != popOrder.rend(); ++it)
                fn(*it);
        }
    };
    auto forEachDownstreamCell = [&](auto&& fn) {
        if (rawSinks) {
            for (auto it = sortedByHeight.rbegin();
                 it != sortedByHeight.rend(); ++it)
                fn(*it);
        } else {
            for (std::uint32_t idx : popOrder) fn(idx);
        }
    };

    accumulation_.assign(n, cellArea);
    forEachUpstreamCell([&](std::uint32_t idx) {
        const int col = static_cast<int>(idx % static_cast<std::uint32_t>(cols_));
        const int row = static_cast<int>(idx / static_cast<std::uint32_t>(cols_));
        if (config_.flowAlgorithm == HydrologyFlowAlgorithm::D8) {
            const std::uint32_t dst = downstream_[idx];
            if (dst != kInvalidCell) accumulation_[dst] += accumulation_[idx];
            return;
        }
        float weightSum = 0.0f;
        std::array<float, 8> weights{};
        std::array<std::uint32_t, 8> targets{};
        int count = 0;
        for (int dir = 0; dir < 8; ++dir) {
            const int nc = col + kDx[static_cast<std::size_t>(dir)];
            const int nr = row + kDz[static_cast<std::size_t>(dir)];
            if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_) continue;
            const std::uint32_t nb = cellIndex(nc, nr);
            const float delta = filled[idx] - filled[nb];
            if (!(delta > kFlowDeltaEpsilon)) continue;
            const float dist =
                (kDx[static_cast<std::size_t>(dir)] != 0 &&
                 kDz[static_cast<std::size_t>(dir)] != 0)
                    ? step_ * 1.41421356237f
                    : step_;
            const float slopeValue = delta / dist;
            float weight = std::pow(std::max(slopeValue, 0.0f),
                                    config_.flowExponent);
            if (!(weight > 0.0f) || !std::isfinite(weight)) weight = 0.0f;
            if (!(weight > 0.0f)) continue;
            weights[static_cast<std::size_t>(count)] = weight;
            targets[static_cast<std::size_t>(count)] = nb;
            weightSum += weight;
            ++count;
        }
        if (weightSum > 0.0f) {
            for (int k = 0; k < count; ++k) {
                accumulation_[targets[static_cast<std::size_t>(k)]] +=
                    accumulation_[idx] *
                    (weights[static_cast<std::size_t>(k)] / weightSum);
            }
        } else if (downstream_[idx] != kInvalidCell) {
            accumulation_[downstream_[idx]] += accumulation_[idx];
        }
    });

    // Deterministic watershed roots and labels (root = map-boundary cell or
    // terminal interior sink). Root ids hash world position + seed and are
    // assigned in sorted root order, independent of routing order.
    std::vector<std::uint32_t> roots;
    for (std::uint32_t idx = 0; idx < static_cast<std::uint32_t>(n); ++idx) {
        if (downstream_[idx] == kInvalidCell) roots.push_back(idx);
    }
    std::sort(roots.begin(), roots.end());
    std::unordered_set<std::uint32_t> usedWatershedIds;
    std::unordered_map<std::uint32_t, std::uint32_t> rootIdByCell;
    rootIdByCell.reserve(roots.size());
    for (std::uint32_t root : roots) {
        const int col =
            static_cast<int>(root % static_cast<std::uint32_t>(cols_));
        const int row =
            static_cast<int>(root / static_cast<std::uint32_t>(cols_));
        const std::uint32_t id =
            stableId(worldHash(cellX(col), cellZ(row), config_.seed) ^
                         0x5741544552534845ull,
                     usedWatershedIds) &
            kLowIdMask;
        rootIdByCell[root] = id;
    }
    forEachDownstreamCell([&](std::uint32_t idx) {
        if (downstream_[idx] == kInvalidCell) {
            watershedId_[idx] = rootIdByCell[idx];
        } else {
            watershedId_[idx] = watershedId_[downstream_[idx]];
            if (watershedId_[idx] == 0u)
                watershedId_[idx] = rootIdByCell[roots.front()];
        }
        drainageBasinId_[idx] = watershedId_[idx];
    });

    // Lake identification: retained depressions are explicit basin records;
    // original terrain is never flattened.
    const bool preserveLakes =
        config_.depressionMode == HydrologyDepressionMode::PreserveBasins;
    const float minLakeDepth =
        mixValue(2.0f, 0.25f, config_.lakeSensitivity);
    const float minLakeArea =
        mixValue(150000.0f, 5000.0f, config_.lakeSensitivity);
    std::vector<float> lakeDepth(n, 0.0f);
    for (std::size_t i = 0; i < n; ++i) {
        lakeDepth[i] = std::max(0.0f, spill[i] - heights_[i]);
    }
    if (preserveLakes) {
        std::vector<std::uint8_t> candidate(n, 0u);
        for (std::size_t i = 0; i < n; ++i) {
            if (ocean_[i]) continue;
            if (lakeDepth[i] >= minLakeDepth) candidate[i] = 1u;
        }
        std::vector<std::uint8_t> visited(n, 0u);
        std::vector<std::uint8_t> componentMask(n, 0u);
        std::vector<std::uint32_t> stack;
        std::unordered_set<std::uint32_t> usedLakeIds;
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::uint32_t start = cellIndex(col, row);
                if (!candidate[start] || visited[start]) continue;
                std::vector<std::uint32_t> cells;
                stack.clear();
                stack.push_back(start);
                visited[start] = 1u;
                while (!stack.empty()) {
                    const std::uint32_t cur = stack.back();
                    stack.pop_back();
                    cells.push_back(cur);
                    const int cc =
                        static_cast<int>(cur % static_cast<std::uint32_t>(cols_));
                    const int cr =
                        static_cast<int>(cur / static_cast<std::uint32_t>(cols_));
                    const int dx4[4] = {1, -1, 0, 0};
                    const int dz4[4] = {0, 0, 1, -1};
                    for (int k = 0; k < 4; ++k) {
                        const int nc = cc + dx4[k];
                        const int nr = cr + dz4[k];
                        if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_)
                            continue;
                        const std::uint32_t nb = cellIndex(nc, nr);
                        if (candidate[nb] && !visited[nb]) {
                            visited[nb] = 1u;
                            stack.push_back(nb);
                        }
                    }
                }
                const float area = static_cast<float>(cells.size()) * cellArea;
                if (cells.size() < 2 || area < minLakeArea) continue;
                float spillLevel = -std::numeric_limits<float>::max();
                float minBed = std::numeric_limits<float>::max();
                glm::vec2 center(0.0f);
                for (std::uint32_t cell : cells) {
                    spillLevel = std::max(spillLevel, spill[cell]);
                    minBed = std::min(minBed, heights_[cell]);
                    const int cc = static_cast<int>(
                        cell % static_cast<std::uint32_t>(cols_));
                    const int cr = static_cast<int>(
                        cell / static_cast<std::uint32_t>(cols_));
                    center += glm::vec2(cellX(cc), cellZ(cr));
                }
                center /= static_cast<float>(cells.size());
                const float maxDepth = std::max(0.0f, spillLevel - minBed);
                float surface = std::max(
                    minBed + 0.01f,
                    spillLevel - std::min(0.10f, 0.20f * maxDepth));
                if (!(surface > minBed + 1.0e-4f)) surface = minBed + 0.01f;
                float volume = 0.0f;
                for (std::uint32_t cell : cells) {
                    volume += std::max(0.0f, surface - heights_[cell]) *
                              cellArea;
                }
                const std::uint32_t id =
                    stableId(worldHash(center.x, center.y, config_.seed) ^
                                 0x4C414B4521ull,
                             usedLakeIds, true);
                for (std::uint32_t cell : cells) {
                    lakeCell_[cell] = 1u;
                    lakeId_[cell] = id;
                }
                for (std::uint32_t cell : cells) componentMask[cell] = 1u;
                std::vector<glm::vec2> shoreline = buildShoreline(
                    cells, componentMask, cols_, rows_, step_, gridMin);
                for (std::uint32_t cell : cells) componentMask[cell] = 0u;
                std::uint32_t outletCell = kInvalidCell;
                float lowestFilled = std::numeric_limits<float>::max();
                for (std::uint32_t cell : cells) {
                    const int cc = static_cast<int>(
                        cell % static_cast<std::uint32_t>(cols_));
                    const int cr = static_cast<int>(
                        cell / static_cast<std::uint32_t>(cols_));
                    for (int dir = 0; dir < 8; ++dir) {
                        const int nc = cc + kDx[static_cast<std::size_t>(dir)];
                        const int nr = cr + kDz[static_cast<std::size_t>(dir)];
                        if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_)
                            continue;
                        const std::uint32_t nb = cellIndex(nc, nr);
                        if (lakeId_[nb] == id) continue;
                        const float level = filled[nb];
                        if (outletCell == kInvalidCell ||
                            level < lowestFilled - 1.0e-6f ||
                            (std::fabs(level - lowestFilled) <= 1.0e-6f &&
                             nb < outletCell)) {
                            lowestFilled = level;
                            outletCell = nb;
                        }
                    }
                }
                bool closed = outletCell == kInvalidCell;
                if (!closed) {
                    // A lake whose outlet cell reaches the map boundary via
                    // strictly descending original terrain has a surface
                    // outflow; only basins with no descending outlet path are
                    // terminal/closed depressions.
                    closed = !descendingPathToBoundary(
                        heights_, cols_, rows_, outletCell);
                }
                HydrologyLake lake;
                lake.id = id;
                lake.watershedId = watershedId_[cells.front()];
                lake.drainageBasinId = id;
                lake.outletCell = outletCell;
                lake.closedBasin = closed;
                lake.center = center;
                lake.spillElevation = spillLevel;
                lake.waterSurfaceElevation = surface;
                lake.minBedElevation = minBed;
                lake.maxDepthMeters = maxDepth;
                lake.areaSquareMeters = area;
                lake.volumeCubicMeters = volume;
                lake.shoreline = std::move(shoreline);
                lake.lakeClass =
                    closed
                        ? HydrologyLakeClass::ClosedBasin
                        : (area >= minLakeArea * 2.5f
                               ? HydrologyLakeClass::Lake
                               : HydrologyLakeClass::Pond);
                for (std::uint32_t cell : cells) {
                    drainageBasinId_[cell] = id;
                    if (closed) closedBasin_[cell] = 1u;
                }
                lakes_.push_back(std::move(lake));
                ++lakeCellCount_;
            }
        }
    }

    // Channel initiation from contributing area, slope, valley position,
    // runoff/geology and headwater threshold. Lake/ocean cells are excluded.
    const float minChannelArea =
        std::max(config_.minChannelContributingAreaMeters2, 1.0f);
    for (std::size_t i = 0; i < n; ++i) {
        if (ocean_[i] || lakeCell_[i]) {
            channelPotential_[i] = 0.0f;
            continue;
        }
        const float areaRatio = accumulation_[i] / minChannelArea;
        const float effectiveRatio =
            areaRatio * (0.55f + 0.45f * clamp01(runoff_[i]));
        const float areaTerm = smoothstep(0.65f, 1.25f, effectiveRatio);
        const float slopeTerm = smoothstep(0.01f, 0.25f, slope_[i]);
        const float valleyTerm = clamp01(
            0.5f + 0.5f * clamp01(valleyScore[i] + 0.35f * curvature[i]));
        const float headAreaTerm = smoothstep(
            config_.headwaterThreshold * 0.8f,
            config_.headwaterThreshold * 1.4f, effectiveRatio);
        const float headwaterSignal =
            headAreaTerm *
            clamp01(0.35f + 0.50f * slopeTerm + 0.15f * valleyTerm);
        const float potential = clamp01(
            0.65f * areaTerm *
                (0.65f + 0.20f * slopeTerm + 0.15f * clamp01(runoff_[i])) +
            0.35f * headwaterSignal * (0.75f + 0.25f * slopeTerm));
        channelPotential_[i] = potential;
        const bool rawMember =
            potential >= 0.50f || effectiveRatio >= 1.0f ||
            (headAreaTerm >= 0.50f && slopeTerm >= 0.25f &&
             valleyTerm >= 0.55f);
        if (rawMember) channelMember_[i] = 1u;
    }
    // Downstream continuity: any initiated channel keeps flowing through
    // non-ocean/non-lake cells until it reaches a lake, sea or map outlet.
    forEachUpstreamCell([&](std::uint32_t idx) {
        if (!channelMember_[idx]) return;
        const std::uint32_t dst = downstream_[idx];
        if (dst == kInvalidCell || ocean_[dst] || lakeCell_[dst]) return;
        if (!channelMember_[dst]) {
            channelMember_[dst] = 1u;
            channelPotential_[dst] =
                std::max(channelPotential_[dst], 0.50f);
        }
    });

    // Strahler stream order and deterministic channel classes.
    std::vector<std::uint8_t> maxUpOrder(n, 0u);
    std::vector<std::uint8_t> maxUpCount(n, 0u);
    forEachUpstreamCell([&](std::uint32_t idx) {
        if (!channelMember_[idx]) return;
        std::uint8_t order = 1u;
        if (maxUpOrder[idx] >= 1u) {
            order = maxUpCount[idx] >= 2u
                        ? static_cast<std::uint8_t>(
                              std::min<int>(15, maxUpOrder[idx] + 1))
                        : maxUpOrder[idx];
        }
        strahler_[idx] = order;
        const std::uint32_t dst = downstream_[idx];
        if (dst != kInvalidCell && channelMember_[dst]) {
            if (order > maxUpOrder[dst]) {
                maxUpOrder[dst] = order;
                maxUpCount[dst] = 1u;
            } else if (order == maxUpOrder[dst] &&
                       maxUpCount[dst] < 255u) {
                ++maxUpCount[dst];
            }
        }
    });
    std::vector<std::uint32_t> upChannelCount(n, 0u);
    for (std::uint32_t idx = 0; idx < static_cast<std::uint32_t>(n); ++idx) {
        if (!channelMember_[idx]) continue;
        const std::uint32_t dst = downstream_[idx];
        if (dst != kInvalidCell && channelMember_[dst])
            ++upChannelCount[dst];
        channelClass_[idx] = static_cast<std::uint8_t>(
            classifyChannel(strahler_[idx], accumulation_[idx],
                            minChannelArea));
        riverId_[idx] = watershedId_[idx];
        ++channelCellCount_;
    }
    const float minWidth = config_.minRiverWidthMeters;
    const float maxWidth = config_.maxRiverWidthMeters;
    for (std::uint32_t idx = 0; idx < static_cast<std::uint32_t>(n); ++idx) {
        if (!channelMember_[idx]) continue;
        const float ratio =
            std::max(accumulation_[idx] / minChannelArea, 1.0f);
        float widthValue =
            minWidth +
            config_.riverWidthScale * config_.headwaterWidthMeters *
                std::pow(ratio, config_.riverWidthGrowth);
        widthValue = std::clamp(widthValue, minWidth, maxWidth);
        if (upChannelCount[idx] >= 2u) {
            widthValue = std::min(
                maxWidth,
                widthValue * (1.0f + config_.confluenceWidening));
        }
        width_[idx] = widthValue;
    }

    // Extract connected river segments between sources, confluences, lake
    // inlets/outlets and map outlets.
    std::vector<std::vector<std::uint32_t>> rawSegments;
    for (std::uint32_t start = 0; start < static_cast<std::uint32_t>(n);
         ++start) {
        if (!channelMember_[start]) continue;
        if (upChannelCount[start] == 1u) continue;
        const std::uint32_t firstDst = downstream_[start];
        const bool hasDownstreamChannel =
            firstDst != kInvalidCell && channelMember_[firstDst];
        // A confluence with no downstream channel cell is the terminal node
        // shared as the end of upstream segments; do not emit an isolated
        // zero-length segment for it.
        if (upChannelCount[start] >= 2u && !hasDownstreamChannel) continue;
        std::vector<std::uint32_t> cells;
        cells.push_back(start);
        std::uint32_t cur = start;
        std::size_t guard = 0;
        while (guard++ < n) {
            const std::uint32_t dst = downstream_[cur];
            if (dst == kInvalidCell || !channelMember_[dst]) break;
            cells.push_back(dst);
            if (upChannelCount[dst] != 1u) break;
            cur = dst;
        }
        rawSegments.push_back(std::move(cells));
    }
    // Single-cell dangling channels (e.g. a headwater cell that drains
    // directly into a lake/sea) are not centerline segments; keep them as
    // channel-member cells but do not emit degenerate zero-length geometry.
    rawSegments.erase(
        std::remove_if(rawSegments.begin(), rawSegments.end(),
                       [](const std::vector<std::uint32_t>& cells) {
                           return cells.size() < 2u;
                       }),
        rawSegments.end());
    std::unordered_set<std::uint32_t> usedSegmentIds;
    std::vector<std::uint32_t> segStartCell;
    std::vector<std::uint32_t> segEndCell;
    for (const auto& cells : rawSegments) {
        const std::uint32_t startCell = cells.front();
        const std::uint32_t endCell = cells.back();
        HydrologyRiverSegment segment;
        segment.upstreamCell = startCell;
        segment.downstreamCell = endCell;
        segment.watershedId = watershedId_[endCell];
        segment.riverId = riverId_[endCell];
        segment.drainageBasinId = drainageBasinId_[endCell];
        int maxOrder = 0;
        for (std::uint32_t cell : cells) {
            maxOrder = std::max(maxOrder, static_cast<int>(strahler_[cell]));
        }
        segment.strahlerOrder = maxOrder;
        segment.channelClass = classifyChannel(
            maxOrder, accumulation_[endCell], minChannelArea);
        segment.upstreamAreaMeters2 = accumulation_[endCell];
        segment.id =
            stableId(worldHash(cellX(static_cast<int>(
                                   startCell % static_cast<std::uint32_t>(cols_))),
                               cellZ(static_cast<int>(
                                   startCell /
                                   static_cast<std::uint32_t>(cols_))),
                               config_.seed) ^
                         worldHash(cellX(static_cast<int>(
                                      endCell % static_cast<std::uint32_t>(cols_))),
                                   cellZ(static_cast<int>(
                                      endCell /
                                      static_cast<std::uint32_t>(cols_))),
                                   config_.seed) ^
                         (static_cast<std::uint64_t>(segment.watershedId)
                          << 16) ^
                         0x5249564552534547ull,
                     usedSegmentIds, false) &
            kLowIdMask;
        if (cells.size() >= 2) {
            std::vector<LinearFeatureControlPoint> controls;
            controls.reserve(cells.size());
            float defaultWidth = 0.0f;
            for (std::uint32_t cell : cells) {
                const int col = static_cast<int>(
                    cell % static_cast<std::uint32_t>(cols_));
                const int row = static_cast<int>(
                    cell / static_cast<std::uint32_t>(cols_));
                LinearFeatureControlPoint cp;
                cp.position = glm::vec3(cellX(col), 0.0f, cellZ(row));
                cp.width = width_[cell];
                cp.up = glm::vec3(0.0f, 1.0f, 0.0f);
                controls.push_back(cp);
                defaultWidth += width_[cell];
            }
            defaultWidth = std::max(
                defaultWidth / static_cast<float>(cells.size()), minWidth);
            LinearFeatureCurve curve(controls, defaultWidth);
            const std::size_t sampleCount = std::clamp<std::size_t>(
                cells.size() * 2u, 2u, 128u);
            const float length =
                curve.valid() ? curve.lengthMeters() : 0.0f;
            if (curve.valid() && length > 1.0e-4f) {
                segment.points.reserve(sampleCount + 1u);
                float prevElevation = heights_[cells.front()];
                float prevDistance = 0.0f;
                double widthSum = 0.0;
                for (std::size_t i = 0; i <= sampleCount; ++i) {
                    const float t =
                        static_cast<float>(i) /
                        static_cast<float>(sampleCount);
                    LinearFeatureFrame frame;
                    if (!curve.sampleNormalized(t, frame)) continue;
                    float elevation = sampleHeight(frame.position.x,
                                                   frame.position.y);
                    if (!std::isfinite(elevation))
                        elevation = prevElevation;
                    if (i > 0) elevation = std::min(elevation, prevElevation);
                    const float ds = std::max(frame.distance - prevDistance,
                                              0.0f);
                    const float slopeValue =
                        ds > 1.0e-5f
                            ? std::max(0.0f,
                                       (prevElevation - elevation) / ds)
                            : 0.0f;
                    const int col = std::clamp(
                        static_cast<int>(std::lround(
                            (frame.position.x - mn.x) / step_)),
                        0, cols_ - 1);
                    const int row = std::clamp(
                        static_cast<int>(std::lround(
                            (frame.position.y - mn.z) / step_)),
                        0, rows_ - 1);
                    const std::uint32_t nearest = cellIndex(col, row);
                    HydrologyRiverPoint pt;
                    pt.position = frame.position;
                    pt.elevation = elevation;
                    pt.distance = frame.distance;
                    pt.width = std::clamp(frame.width, minWidth, maxWidth);
                    pt.flowAccumulation = accumulation_[nearest];
                    pt.relativeDischarge =
                        accumulation_[nearest] * clamp01(runoff_[nearest]);
                    pt.slope = slopeValue;
                    pt.confluenceWidening =
                        upChannelCount[nearest] >= 2u
                            ? 1.0f + config_.confluenceWidening
                            : 1.0f;
                    segment.minWidthMeters =
                        segment.points.empty() || segment.minWidthMeters <= 0.0f
                            ? pt.width
                            : std::min(segment.minWidthMeters, pt.width);
                    segment.maxWidthMeters =
                        std::max(segment.maxWidthMeters, pt.width);
                    segment.maxSlope =
                        std::max(segment.maxSlope, pt.slope);
                    widthSum += pt.width;
                    segment.points.push_back(pt);
                    prevElevation = elevation;
                    prevDistance = frame.distance;
                }
                segment.lengthMeters = length;
                if (!segment.points.empty()) {
                    segment.minWidthMeters =
                        std::min(segment.minWidthMeters, segment.maxWidthMeters);
                    segment.meanWidthMeters = static_cast<float>(
                        widthSum / static_cast<double>(segment.points.size()));
                }
            }
        }
        if (segment.points.empty()) {
            const std::uint32_t cell = cells.front();
            const int col = static_cast<int>(
                cell % static_cast<std::uint32_t>(cols_));
            const int row = static_cast<int>(
                cell / static_cast<std::uint32_t>(cols_));
            HydrologyRiverPoint pt;
            pt.position = glm::vec2(cellX(col), cellZ(row));
            pt.elevation = heights_[cell];
            pt.width = width_[cell];
            pt.flowAccumulation = accumulation_[cell];
            pt.relativeDischarge = accumulation_[cell] * clamp01(runoff_[cell]);
            segment.points.push_back(pt);
            segment.minWidthMeters = pt.width;
            segment.maxWidthMeters = pt.width;
            segment.meanWidthMeters = pt.width;
        }
        const float maxAccum = *std::max_element(accumulation_.begin(),
                                                  accumulation_.end());
        segment.relativeFlowStrength = clamp01(
            maxAccum > 0.0f
                ? std::log1p(accumulation_[endCell]) /
                      std::log1p(maxAccum)
                : 0.0f);
        segStartCell.push_back(startCell);
        segEndCell.push_back(endCell);
        rivers_.push_back(std::move(segment));
    }
    // Assign cell->segment ownership (junction cells belong to the downstream
    // segment) and link upstream/downstream segment ids.
    for (std::size_t s = 0; s < rawSegments.size(); ++s) {
        const auto& cells = rawSegments[s];
        for (std::size_t k = 0; k < cells.size(); ++k) {
            const std::uint32_t cell = cells[k];
            const bool last = k + 1 == cells.size();
            if (last && downstream_[cell] != kInvalidCell &&
                channelMember_[downstream_[cell]]) {
                continue;
            }
            channelSegmentId_[cell] = rivers_[s].id;
        }
    }
    std::unordered_map<std::uint32_t, std::size_t> segmentStartingAt;
    for (std::size_t s = 0; s < rivers_.size(); ++s) {
        segmentStartingAt[segStartCell[s]] = s;
    }
    for (std::size_t s = 0; s < rivers_.size(); ++s) {
        const auto downIt = segmentStartingAt.find(segEndCell[s]);
        if (downIt != segmentStartingAt.end() && downIt->second != s) {
            const std::uint32_t downId = rivers_[downIt->second].id;
            if (std::find(rivers_[s].downstreamSegmentIds.begin(),
                          rivers_[s].downstreamSegmentIds.end(),
                          downId) == rivers_[s].downstreamSegmentIds.end()) {
                rivers_[s].downstreamSegmentIds.push_back(downId);
                rivers_[downIt->second].upstreamSegmentIds.push_back(
                    rivers_[s].id);
            }
        }
    }
    // Resolve lake outlet segments by following the filled-surface downstream
    // path from each lake outlet until a channel segment or map outlet.
    for (HydrologyLake& lake : lakes_) {
        if (lake.outletCell == kInvalidCell) continue;
        std::uint32_t cur = lake.outletCell;
        std::size_t guard = 0;
        while (cur != kInvalidCell && guard++ < n) {
            if (channelSegmentId_[cur] != 0u) {
                lake.outletSegmentId = channelSegmentId_[cur];
                break;
            }
            const std::uint32_t dst = downstream_[cur];
            if (dst == kInvalidCell || lakeId_[dst] != 0u) break;
            cur = dst;
        }
        lake.drainageBasinId = lake.id;
    }
    for (std::size_t i = 0; i < rivers_.size(); ++i) {
        riverById_[rivers_[i].id] = i;
    }
    for (std::size_t i = 0; i < lakes_.size(); ++i) {
        lakeById_[lakes_[i].id] = i;
    }

    // Water distance via deterministic multi-source Dijkstra over the grid.
    const std::size_t totalCells = n;
    std::vector<float> distance(totalCells,
                                std::numeric_limits<float>::max());
    using DistNode = std::pair<float, std::uint32_t>;
    struct DistGreater {
        bool operator()(const DistNode& a, const DistNode& b) const {
            if (a.first != b.first) return a.first > b.first;
            return a.second > b.second;
        }
    };
    std::priority_queue<DistNode, std::vector<DistNode>, DistGreater> distQueue;
    for (std::uint32_t idx = 0; idx < static_cast<std::uint32_t>(n); ++idx) {
        const bool water =
            ocean_[idx] || lakeCell_[idx] || channelMember_[idx];
        if (water) {
            distance[idx] = 0.0f;
            distQueue.push({0.0f, idx});
        }
    }
    const float noWaterDistance =
        std::sqrt(width * width + depth * depth);
    if (distQueue.empty()) {
        for (float& value : distance) value = noWaterDistance;
    } else {
        while (!distQueue.empty()) {
            const DistNode top = distQueue.top();
            distQueue.pop();
            if (top.first > distance[top.second] + 1.0e-6f) continue;
            const int col = static_cast<int>(
                top.second % static_cast<std::uint32_t>(cols_));
            const int row = static_cast<int>(
                top.second / static_cast<std::uint32_t>(cols_));
            for (int dir = 0; dir < 8; ++dir) {
                const int nc = col + kDx[static_cast<std::size_t>(dir)];
                const int nr = row + kDz[static_cast<std::size_t>(dir)];
                if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_) continue;
                const std::uint32_t nb = cellIndex(nc, nr);
                const float edge =
                    (kDx[static_cast<std::size_t>(dir)] != 0 &&
                     kDz[static_cast<std::size_t>(dir)] != 0)
                        ? step_ * 1.41421356237f
                        : step_;
                const float candidate = top.first + edge;
                if (candidate + 1.0e-6f < distance[nb]) {
                    distance[nb] = candidate;
                    distQueue.push({candidate, nb});
                }
            }
        }
        for (float& value : distance) {
            if (!std::isfinite(value) || value > noWaterDistance)
                value = noWaterDistance;
        }
    }
    const float moistureDistance =
        std::max(config_.moistureInfluenceDistance, 1.0f);
    for (std::size_t i = 0; i < n; ++i) {
        waterDistance_[i] = distance[i];
        waterProximity_[i] =
            distance[i] <= 1.0e-5f ? 1.0f
                                   : std::exp(-distance[i] / moistureDistance);
        waterProximity_[i] = clamp01(waterProximity_[i]);
    }

    // Local drainage density from a 5x5 channel-coverage window using a 2D
    // integral image for O(1) per-cell queries.
    const int stride = cols_ + 1;
    std::vector<int> prefix(
        static_cast<std::size_t>(rows_ + 1) *
            static_cast<std::size_t>(cols_ + 1), 0);
    for (int r = 0; r < rows_; ++r) {
        int rowSum = 0;
        for (int c = 0; c < cols_; ++c) {
            rowSum += channelMember_[cellIndex(c, r)] ? 1 : 0;
            prefix[static_cast<std::size_t>(r + 1) *
                       static_cast<std::size_t>(stride) +
                   static_cast<std::size_t>(c + 1)] =
                prefix[static_cast<std::size_t>(r) *
                           static_cast<std::size_t>(stride) +
                       static_cast<std::size_t>(c + 1)] +
                rowSum;
        }
    }
    auto prefixAt = [&](int r, int c) -> int {
        r = std::clamp(r, 0, rows_);
        c = std::clamp(c, 0, cols_);
        return prefix[static_cast<std::size_t>(r) *
                          static_cast<std::size_t>(stride) +
                      static_cast<std::size_t>(c)];
    };

    const float maxAccum =
        n > 0 ? *std::max_element(accumulation_.begin(), accumulation_.end())
              : 0.0f;
    const float erosionStrength = config_.erosionInfluenceStrength;
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            const std::size_t i =
                static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(cols_) +
                static_cast<std::size_t>(col);
            const float accum = accumulation_[i];
            const float accumNorm =
                maxAccum > 0.0f
                    ? clamp01(std::log1p(accum) / std::log1p(maxAccum))
                    : 0.0f;
            const float watProx = waterProximity_[i];
            const float flat =
                1.0f - smoothstep(0.02f, 0.20f, slope_[i]);
            const float basinDepth = lakeDepth[i];
            const float depressionRetention =
                preserveLakes ? clamp01(basinDepth / 2.5f) * flat : 0.0f;
            const float retentionValue = clamp01(retention[i]);
            const float wetRaw = clamp01(
                0.35f * flat * watProx +
                0.25f * flat * retentionValue +
                0.20f * watProx *
                    clamp01(accum / std::max(minChannelArea * 2.0f, 1.0f)) +
                0.20f * depressionRetention);
            const float wetlandValue = clamp01(
                wetRaw * (0.55f + 0.90f * config_.wetlandSensitivity));
            const float floodValue = clamp01(
                (0.55f * watProx + 0.25f * flat) *
                    (0.40f + 0.60f * watProx) +
                0.20f * flat * accumNorm + 0.10f * depressionRetention);
            const bool waterBody =
                ocean_[i] || lakeCell_[i] || channelMember_[i];
            const float moistureValue =
                waterBody
                    ? 1.0f
                    : clamp01(0.45f * baseMoisture[i] +
                              0.35f * watProx + 0.20f * wetlandValue);
            const float resistance =
                1.0f - 0.60f * geologicalStrength * rockHardness[i];
            const float streamPower =
                std::pow(accumNorm, 0.55f) * clamp01(slope_[i]) *
                clamp01(runoff_[i]) * clamp01(resistance);
            const float erosionValue =
                clamp01(streamPower *
                        (0.25f + 0.75f * clamp01(erosionStrength)));
            const float sedimentValue = clamp01(
                accumNorm * flat * (0.45f + 0.55f * wetlandValue) *
                (0.25f + 0.75f * clamp01(erosionStrength)));
            wetland_[i] = wetlandValue;
            flood_[i] = floodValue;
            hydrologyMoisture_[i] = moistureValue;
            erosion_[i] = erosionValue;
            sediment_[i] = sedimentValue;
            relativeFlow_[i] =
                maxAccum > 0.0f
                    ? clamp01(std::log1p(accum) / std::log1p(maxAccum))
                    : 0.0f;
            const int r0 = std::max(0, row - 2);
            const int r1 = std::min(rows_, row + 3);
            const int c0 = std::max(0, col - 2);
            const int c1 = std::min(cols_, col + 3);
            const int count =
                (r1 - r0) * (c1 - c0);
            const int channelCount =
                prefixAt(r1, c1) - prefixAt(r0, c1) -
                prefixAt(r1, c0) + prefixAt(r0, c0);
            drainageDensity_[i] =
                count > 0
                    ? clamp01(static_cast<float>(channelCount) /
                              static_cast<float>(count) * 2.0f)
                    : 0.0f;
            if (waterBody) {
                wetnessClass_[i] =
                    static_cast<std::uint8_t>(HydrologyWetnessClass::OpenWater);
            } else if (wetlandValue >= 0.60f) {
                wetnessClass_[i] =
                    static_cast<std::uint8_t>(HydrologyWetnessClass::Wetland);
            } else if (floodValue >= 0.55f) {
                wetnessClass_[i] =
                    static_cast<std::uint8_t>(HydrologyWetnessClass::FloodProne);
            } else if (watProx >= 0.25f || moistureValue >= 0.55f) {
                wetnessClass_[i] = static_cast<std::uint8_t>(
                    HydrologyWetnessClass::MoistRiparian);
            } else {
                wetnessClass_[i] =
                    static_cast<std::uint8_t>(HydrologyWetnessClass::Dry);
            }
        }
    }

    // Closed-basin handling for raw-sink mode: any watershed rooted at an
    // interior sink is marked closed. PreserveBasins marks lake basin cells.
    if (rawSinks) {
        std::unordered_set<std::uint32_t> closedWatersheds;
        for (std::uint32_t root : roots) {
            const int col =
                static_cast<int>(root % static_cast<std::uint32_t>(cols_));
            const int row =
                static_cast<int>(root / static_cast<std::uint32_t>(cols_));
            if (!isBoundaryCell(col, row, cols_, rows_))
                closedWatersheds.insert(watershedId_[root]);
        }
        for (std::size_t i = 0; i < n; ++i) {
            if (closedWatersheds.find(watershedId_[i]) !=
                closedWatersheds.end()) {
                closedBasin_[i] = 1u;
            }
        }
    }
    closedBasinCellCount_ = 0u;
    for (std::size_t i = 0; i < n; ++i)
        if (closedBasin_[i]) ++closedBasinCellCount_;

    // Receiving river id: channel cells report their river; non-channel cells
    // inherit the first downstream river/stream encountered.
    forEachDownstreamCell([&](std::uint32_t idx) {
        if (channelMember_[idx]) {
            receivingRiverId_[idx] =
                riverId_[idx] != 0u ? riverId_[idx] : watershedId_[idx];
        } else {
            const std::uint32_t dst = downstream_[idx];
            receivingRiverId_[idx] =
                dst != kInvalidCell ? receivingRiverId_[dst] : 0u;
        }
    });

    valid_ = true;
}

bool HydrologyField::sampleCell(std::size_t cellIndex,
                                HydrologySample& out) const {
    out = HydrologySample{};
    if (!valid_ || cellIndex >= heights_.size()) return false;
    out.valid = true;
    out.elevationMeters = heights_[cellIndex];
    out.slope = slope_[cellIndex];
    out.flowDirection =
        flowDirection_[cellIndex] <= 8u
            ? static_cast<HydrologyFlowDirection>(flowDirection_[cellIndex])
            : HydrologyFlowDirection::Outlet;
    out.flowAccumulation = accumulation_[cellIndex];
    out.watershedId = watershedId_[cellIndex];
    out.drainageBasinId = drainageBasinId_[cellIndex];
    out.strahlerOrder = strahler_[cellIndex];
    out.channelClass =
        channelClass_[cellIndex] <
                static_cast<std::uint8_t>(HydrologyChannelClass::Count)
            ? static_cast<HydrologyChannelClass>(channelClass_[cellIndex])
            : HydrologyChannelClass::HeadwaterStream;
    out.channelSegmentId = channelSegmentId_[cellIndex];
    out.riverId = riverId_[cellIndex];
    out.receivingRiverId = receivingRiverId_[cellIndex];
    out.lakeId = lakeId_[cellIndex];
    out.channelInitiationPotential = channelPotential_[cellIndex];
    out.riverWidthMeters = width_[cellIndex];
    out.relativeFlowStrength = relativeFlow_[cellIndex];
    out.runoffPotential = runoff_[cellIndex];
    out.waterDistanceMeters = waterDistance_[cellIndex];
    out.waterProximity = waterProximity_[cellIndex];
    out.hydrologyMoisture = hydrologyMoisture_[cellIndex];
    out.wetlandSuitability = wetland_[cellIndex];
    out.floodSusceptibility = flood_[cellIndex];
    out.drainageDensity = drainageDensity_[cellIndex];
    out.erosionPotential = erosion_[cellIndex];
    out.sedimentPotential = sediment_[cellIndex];
    out.wetnessClass =
        wetnessClass_[cellIndex] <
                static_cast<std::uint8_t>(HydrologyWetnessClass::Count)
            ? static_cast<HydrologyWetnessClass>(wetnessClass_[cellIndex])
            : HydrologyWetnessClass::Dry;
    out.channelMember = channelMember_[cellIndex] != 0u;
    out.lake = lakeCell_[cellIndex] != 0u;
    out.closedBasin = closedBasin_[cellIndex] != 0u;
    out.wetland = out.wetlandSuitability >= 0.60f;
    out.ocean = ocean_[cellIndex] != 0u;
    out.waterBody = out.ocean || out.lake || out.channelMember;
    return true;
}

bool HydrologyField::sample(float x, float z, HydrologySample& out) const {
    out = HydrologySample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    const glm::vec3 mn = bounds_.getMin();
    const float gx = std::clamp(
        (x - mn.x) / step_, 0.0f, static_cast<float>(cols_ - 1));
    const float gz = std::clamp(
        (z - mn.z) / step_, 0.0f, static_cast<float>(rows_ - 1));
    const int c0 = std::min(cols_ - 2, static_cast<int>(std::floor(gx)));
    const int r0 = std::min(rows_ - 2, static_cast<int>(std::floor(gz)));
    const float tx = clamp01(gx - static_cast<float>(c0));
    const float tz = clamp01(gz - static_cast<float>(r0));
    const int nc = std::clamp(
        static_cast<int>(std::lround(gx)), 0, cols_ - 1);
    const int nr = std::clamp(
        static_cast<int>(std::lround(gz)), 0, rows_ - 1);
    const std::size_t nearest =
        static_cast<std::size_t>(nr) *
            static_cast<std::size_t>(cols_) +
        static_cast<std::size_t>(nc);
    auto bilinear = [&](const std::vector<float>& field) -> float {
        const float f00 = field[
            static_cast<std::size_t>(r0) *
                static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0)];
        const float f10 = field[
            static_cast<std::size_t>(r0) *
                static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0 + 1)];
        const float f01 = field[
            static_cast<std::size_t>(r0 + 1) *
                static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0)];
        const float f11 = field[
            static_cast<std::size_t>(r0 + 1) *
                static_cast<std::size_t>(cols_) +
            static_cast<std::size_t>(c0 + 1)];
        return mixValue(mixValue(f00, f10, tx), mixValue(f01, f11, tx), tz);
    };

    out.valid = true;
    out.elevationMeters = bilinear(heights_);
    out.slope = bilinear(slope_);
    out.flowDirection =
        flowDirection_[nearest] <= 8u
            ? static_cast<HydrologyFlowDirection>(flowDirection_[nearest])
            : HydrologyFlowDirection::Outlet;
    out.flowAccumulation = bilinear(accumulation_);
    out.watershedId = watershedId_[nearest];
    out.drainageBasinId = drainageBasinId_[nearest];
    out.strahlerOrder = strahler_[nearest];
    out.channelClass =
        channelClass_[nearest] <
                static_cast<std::uint8_t>(HydrologyChannelClass::Count)
            ? static_cast<HydrologyChannelClass>(channelClass_[nearest])
            : HydrologyChannelClass::HeadwaterStream;
    out.channelSegmentId = channelSegmentId_[nearest];
    out.riverId = riverId_[nearest];
    out.receivingRiverId = receivingRiverId_[nearest];
    out.lakeId = lakeId_[nearest];
    out.channelInitiationPotential = bilinear(channelPotential_);
    out.riverWidthMeters = bilinear(width_);
    out.relativeFlowStrength = bilinear(relativeFlow_);
    out.runoffPotential = bilinear(runoff_);
    out.waterDistanceMeters = bilinear(waterDistance_);
    out.waterProximity = bilinear(waterProximity_);
    out.hydrologyMoisture = bilinear(hydrologyMoisture_);
    out.wetlandSuitability = bilinear(wetland_);
    out.floodSusceptibility = bilinear(flood_);
    out.drainageDensity = bilinear(drainageDensity_);
    out.erosionPotential = bilinear(erosion_);
    out.sedimentPotential = bilinear(sediment_);
    out.wetnessClass =
        wetnessClass_[nearest] <
                static_cast<std::uint8_t>(HydrologyWetnessClass::Count)
            ? static_cast<HydrologyWetnessClass>(wetnessClass_[nearest])
            : HydrologyWetnessClass::Dry;
    out.channelMember = channelMember_[nearest] != 0u;
    out.lake = lakeCell_[nearest] != 0u;
    out.closedBasin = closedBasin_[nearest] != 0u;
    out.wetland =
        bilinear(wetland_) >= 0.60f;
    out.ocean = ocean_[nearest] != 0u;
    out.waterBody = out.ocean || out.lake || out.channelMember;
    return true;
}

bool HydrologyField::traceDownstream(float x, float z, std::size_t maxSteps,
                                     std::vector<glm::vec2>& outPath,
                                     bool* outReachedBoundary) const {
    outPath.clear();
    if (outReachedBoundary) *outReachedBoundary = false;
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z) || maxSteps == 0u)
        return false;
    const glm::vec3 mn = bounds_.getMin();
    const int col = std::clamp(
        static_cast<int>(std::lround((x - mn.x) / step_)), 0, cols_ - 1);
    const int row = std::clamp(
        static_cast<int>(std::lround((z - mn.z) / step_)), 0, rows_ - 1);
    std::uint32_t cur = static_cast<std::uint32_t>(
        static_cast<std::size_t>(row) * static_cast<std::size_t>(cols_) +
        static_cast<std::size_t>(col));
    std::uint32_t last = cur;
    for (std::size_t step = 0; step < maxSteps; ++step) {
        const int cc =
            static_cast<int>(cur % static_cast<std::uint32_t>(cols_));
        const int cr = static_cast<int>(cur / static_cast<std::uint32_t>(cols_));
        outPath.emplace_back(mn.x + static_cast<float>(cc) * step_,
                             mn.z + static_cast<float>(cr) * step_);
        last = cur;
        const std::uint32_t dst = downstream_[cur];
        if (dst == kInvalidCell || dst == cur) break;
        cur = dst;
    }
    if (outReachedBoundary) {
        const int lc =
            static_cast<int>(last % static_cast<std::uint32_t>(cols_));
        const int lr = static_cast<int>(last / static_cast<std::uint32_t>(cols_));
        *outReachedBoundary =
            isBoundaryCell(lc, lr, cols_, rows_);
    }
    return true;
}

bool HydrologyField::traceUpstream(float x, float z, std::size_t maxCells,
                                   std::vector<glm::vec2>& outPath) const {
    outPath.clear();
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z) || maxCells == 0u)
        return false;
    const glm::vec3 mn = bounds_.getMin();
    const int col = std::clamp(
        static_cast<int>(std::lround((x - mn.x) / step_)), 0, cols_ - 1);
    const int row = std::clamp(
        static_cast<int>(std::lround((z - mn.z) / step_)), 0, rows_ - 1);
    std::uint32_t start = static_cast<std::uint32_t>(
        static_cast<std::size_t>(row) * static_cast<std::size_t>(cols_) +
        static_cast<std::size_t>(col));
    std::vector<std::uint8_t> visited(heights_.size(), 0u);
    std::vector<std::uint32_t> queue;
    queue.reserve(std::min<std::size_t>(maxCells, heights_.size()));
    queue.push_back(start);
    visited[start] = 1u;
    std::size_t head = 0u;
    while (head < queue.size() && outPath.size() < maxCells) {
        const std::uint32_t cur = queue[head++];
        const int cc =
            static_cast<int>(cur % static_cast<std::uint32_t>(cols_));
        const int cr = static_cast<int>(cur / static_cast<std::uint32_t>(cols_));
        outPath.emplace_back(mn.x + static_cast<float>(cc) * step_,
                             mn.z + static_cast<float>(cr) * step_);
        for (int dir = 0; dir < 8; ++dir) {
            const int nc = cc + kDx[static_cast<std::size_t>(dir)];
            const int nr = cr + kDz[static_cast<std::size_t>(dir)];
            if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_) continue;
            const std::uint32_t nb = static_cast<std::uint32_t>(
                static_cast<std::size_t>(nr) *
                    static_cast<std::size_t>(cols_) +
                static_cast<std::size_t>(nc));
            if (visited[nb] || downstream_[nb] != cur) continue;
            visited[nb] = 1u;
            queue.push_back(nb);
        }
    }
    return true;
}

const HydrologyRiverSegment* HydrologyField::riverSegmentById(
    std::uint32_t id) const {
    const auto it = riverById_.find(id);
    return it == riverById_.end() ? nullptr : &rivers_[it->second];
}

const HydrologyLake* HydrologyField::lakeById(std::uint32_t id) const {
    const auto it = lakeById_.find(id);
    return it == lakeById_.end() ? nullptr : &lakes_[it->second];
}

std::size_t HydrologyField::memoryBytes() const {
    std::size_t bytes = sizeof(*this);
    const auto addFloats = [&](const std::vector<float>& v) {
        bytes += v.capacity() * sizeof(float);
    };
    const auto addBytes = [&](const std::vector<std::uint8_t>& v) {
        bytes += v.capacity() * sizeof(std::uint8_t);
    };
    const auto addWords = [&](const std::vector<std::uint32_t>& v) {
        bytes += v.capacity() * sizeof(std::uint32_t);
    };
    addFloats(heights_);
    addFloats(slope_);
    addFloats(accumulation_);
    addFloats(channelPotential_);
    addFloats(relativeFlow_);
    addFloats(runoff_);
    addFloats(waterDistance_);
    addFloats(waterProximity_);
    addFloats(hydrologyMoisture_);
    addFloats(wetland_);
    addFloats(flood_);
    addFloats(drainageDensity_);
    addFloats(erosion_);
    addFloats(sediment_);
    addFloats(width_);
    addBytes(flowDirection_);
    addBytes(channelMember_);
    addBytes(lakeCell_);
    addBytes(ocean_);
    addBytes(closedBasin_);
    addBytes(strahler_);
    addBytes(channelClass_);
    addBytes(wetnessClass_);
    addWords(downstream_);
    addWords(watershedId_);
    addWords(drainageBasinId_);
    addWords(lakeId_);
    addWords(channelSegmentId_);
    addWords(riverId_);
    addWords(receivingRiverId_);
    bytes += rivers_.capacity() * sizeof(HydrologyRiverSegment);
    for (const HydrologyRiverSegment& segment : rivers_) {
        bytes += segment.points.capacity() * sizeof(HydrologyRiverPoint);
        bytes += segment.upstreamSegmentIds.capacity() * sizeof(std::uint32_t);
        bytes += segment.downstreamSegmentIds.capacity() * sizeof(std::uint32_t);
    }
    bytes += lakes_.capacity() * sizeof(HydrologyLake);
    for (const HydrologyLake& lake : lakes_) {
        bytes += lake.shoreline.capacity() * sizeof(glm::vec2);
    }
    bytes += riverById_.bucket_count() *
             sizeof(std::unordered_map<std::uint32_t, std::size_t>::value_type);
    bytes += lakeById_.bucket_count() *
             sizeof(std::unordered_map<std::uint32_t, std::size_t>::value_type);
    return bytes;
}
