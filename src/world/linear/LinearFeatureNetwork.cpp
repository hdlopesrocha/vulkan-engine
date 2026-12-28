#include "src/world/linear/LinearFeatureNetwork.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "src/core/math/Perlin2D.hpp"

namespace {

constexpr std::uint64_t kMixSalt = 0x9e3779b97f4a7c15ull;

std::uint64_t mix64(std::uint64_t value) {
    value += kMixSalt;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

std::uint64_t binKey(std::int64_t x, std::int64_t z) {
    return mix64(static_cast<std::uint64_t>(x) ^
                 (static_cast<std::uint64_t>(z) * 0x9e3779b97f4a7c15ull));
}

std::int64_t binCoordinate(float value, float binSize) {
    const double scaled = static_cast<double>(value) /
                          static_cast<double>(binSize);
    const double floored = std::floor(scaled);
    if (!std::isfinite(floored)) return 0;
    return static_cast<std::int64_t>(floored);
}

float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0 + 1.0e-8f)) return value >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float finiteHeight(float value) {
    return std::isfinite(value) ? value : 0.0f;
}

} // namespace

std::shared_ptr<const LinearFeatureNetwork> LinearFeatureNetwork::build(
    const LinearFeatureConfig& rawConfig,
    std::shared_ptr<const HeightFunction> baseTerrain,
    const BoundingBox& mapBounds, float waterLevelMeters) {
    if (!baseTerrain) return nullptr;
    LinearFeatureConfig config = rawConfig;
    config.sanitize();
    if (!config.enabled || config.features.empty()) return nullptr;
    auto network = std::make_shared<LinearFeatureNetwork>();
    network->config_ = config;
    network->baseTerrain_ = std::move(baseTerrain);
    network->mapBounds_ = mapBounds;
    network->waterLevel_ =
        std::isfinite(waterLevelMeters) ? waterLevelMeters : 0.0f;
    network->features_ = config.features;
    network->curves_.resize(network->features_.size());
    network->profiles_.resize(network->features_.size());
    network->influenceRadii_.assign(network->features_.size(), 0.0f);
    for (std::size_t i = 0; i < network->features_.size(); ++i) {
        if (!network->buildFeature(i)) {
            // Keep the feature entry but mark it invalid; valid() requires at
            // least one evaluable curve.
            continue;
        }
    }
    network->buildSpatialIndex();
    network->valid_ = false;
    for (std::size_t i = 0; i < network->curves_.size(); ++i) {
        if (network->curves_[i] && network->curves_[i]->valid() &&
            network->profiles_[i].valid()) {
            network->valid_ = true;
            break;
        }
    }
    if (!network->valid_) return nullptr;
    return network;
}

bool LinearFeatureNetwork::buildFeature(std::size_t index) {
    if (index >= features_.size()) return false;
    LinearFeature& feature = features_[index];
    feature.sanitize();
    auto curve = std::make_shared<LinearFeatureCurve>(
        feature.controlPoints, feature.style.width);
    if (!curve->valid()) return false;
    LinearFeatureVerticalProfile profile;
    if (!profile.build(*curve, *baseTerrain_, feature.style)) return false;
    curves_[index] = std::move(curve);
    profiles_[index] = std::move(profile);
    influenceRadii_[index] = featureInfluenceRadius(index);
    return true;
}

float LinearFeatureNetwork::featureInfluenceRadius(std::size_t index) const {
    if (index >= features_.size()) return 0.0f;
    const LinearFeature& feature = features_[index];
    const LinearFeatureStyle& style = feature.style;
    float halfWidth = style.width * 0.5f;
    for (const LinearFeatureControlPoint& point : feature.controlPoints) {
        if (point.width > 0.0f)
            halfWidth = std::max(halfWidth, point.width * 0.5f);
    }
    const float cutRun = style.maxCutDepth * style.cutRunPerRise;
    const float fillRun = style.maxFillHeight * style.fillRunPerRise;
    const float variationMax =
        std::min(2.5f, style.vegetationFalloffMeters * 0.40f);
    const float clearanceRun =
        style.vegetationClearanceMeters + variationMax +
        style.vegetationFalloffMeters;
    return halfWidth + style.shoulderWidth +
           std::max({cutRun, fillRun, clearanceRun,
                     style.paintMarginMeters}) +
           2.0f;
}

void LinearFeatureNetwork::insertFeatureSegments(
    std::size_t index,
    std::unordered_map<std::uint64_t, std::vector<BinEntry>>& bins,
    std::size_t& entryCount) const {
    if (index >= curves_.size() || !curves_[index]) return;
    const LinearFeatureCurve& curve = *curves_[index];
    const auto& positions = curve.supportPositions();
    if (positions.size() < 2) return;
    const float radius = influenceRadii_[index];
    for (std::size_t segment = 0; segment + 1 < positions.size(); ++segment) {
        const glm::vec2 a = positions[segment];
        const glm::vec2 b = positions[segment + 1];
        const float minX = std::min(a.x, b.x) - radius;
        const float maxX = std::max(a.x, b.x) + radius;
        const float minZ = std::min(a.y, b.y) - radius;
        const float maxZ = std::max(a.y, b.y) + radius;
        const std::int64_t x0 = binCoordinate(minX, kSpatialBinSize);
        const std::int64_t x1 = binCoordinate(maxX, kSpatialBinSize);
        const std::int64_t z0 = binCoordinate(minZ, kSpatialBinSize);
        const std::int64_t z1 = binCoordinate(maxZ, kSpatialBinSize);
        // Guard pathological huge-radius features from exploding the index.
        if ((x1 - x0 + 1) * (z1 - z0 + 1) > 4096) continue;
        for (std::int64_t bz = z0; bz <= z1; ++bz) {
            for (std::int64_t bx = x0; bx <= x1; ++bx) {
                bins[binKey(bx, bz)].push_back(
                    BinEntry{static_cast<std::uint32_t>(index),
                             static_cast<std::uint32_t>(segment)});
                ++entryCount;
            }
        }
    }
}

void LinearFeatureNetwork::buildSpatialIndex() {
    bins_.clear();
    spatialEntryCount_ = 0;
    for (std::size_t i = 0; i < curves_.size(); ++i) {
        insertFeatureSegments(i, bins_, spatialEntryCount_);
    }
}

void LinearFeatureNetwork::candidateFeatures(
    float x, float z, std::array<std::uint32_t, 128>& candidates,
    std::size_t& count) const {
    count = 0;
    if (!std::isfinite(x) || !std::isfinite(z)) return;
    const std::int64_t bx = binCoordinate(x, kSpatialBinSize);
    const std::int64_t bz = binCoordinate(z, kSpatialBinSize);
    const auto found = bins_.find(binKey(bx, bz));
    if (found == bins_.end()) return;
    for (const BinEntry& entry : found->second) {
        bool duplicate = false;
        for (std::size_t i = 0; i < count; ++i) {
            if (candidates[i] == entry.featureIndex) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        if (count < candidates.size()) {
            candidates[count++] = entry.featureIndex;
        } else {
            // Extremely dense overlap: fall back to deterministic full scan.
            count = 0;
            for (std::size_t i = 0; i < features_.size() &&
                                   i < candidates.size();
                 ++i) {
                candidates[count++] = static_cast<std::uint32_t>(i);
            }
            return;
        }
    }
}

const LinearFeature* LinearFeatureNetwork::featureAt(
    std::size_t index) const {
    return index < features_.size() ? &features_[index] : nullptr;
}

const LinearFeatureCurve* LinearFeatureNetwork::curveAt(
    std::size_t index) const {
    return index < curves_.size() ? curves_[index].get() : nullptr;
}

const LinearFeatureVerticalProfile* LinearFeatureNetwork::profileAt(
    std::size_t index) const {
    return index < profiles_.size() ? &profiles_[index] : nullptr;
}

bool LinearFeatureNetwork::sampleFeature(std::size_t featureIndex, float s,
                                         LinearFeatureSample& out) const {
    out = LinearFeatureSample{};
    if (!valid_ || featureIndex >= features_.size() ||
        !curves_[featureIndex] || !profiles_[featureIndex].valid() ||
        !std::isfinite(s)) {
        return false;
    }
    const LinearFeature& feature = features_[featureIndex];
    LinearFeatureFrame frame;
    if (!curves_[featureIndex]->sampleAtDistance(s, frame)) return false;
    float terrain = 0.0f, desired = 0.0f, adapted = 0.0f, grade = 0.0f,
          cutFill = 0.0f;
    if (!profiles_[featureIndex].sample(s, terrain, desired, adapted, grade,
                                        cutFill)) {
        return false;
    }
    const glm::vec2 tangent = frame.tangent;
    const glm::vec3 forward = glm::normalize(
        glm::vec3(tangent.x, grade, tangent.y));
    glm::vec3 upHint = frame.up;
    upHint -= forward * glm::dot(upHint, forward);
    if (glm::dot(upHint, upHint) < 1.0e-8f)
        upHint = glm::vec3(0.0f, 1.0f, 0.0f) -
                 forward * forward.y;
    if (glm::dot(upHint, upHint) < 1.0e-8f)
        upHint = glm::vec3(0.0f, 0.0f, 1.0f);
    upHint = glm::normalize(upHint);
    glm::vec3 lateral = glm::cross(forward, upHint);
    if (glm::dot(lateral, lateral) < 1.0e-8f) {
        lateral = glm::vec3(frame.lateral.x, 0.0f, frame.lateral.y);
    } else {
        lateral = glm::normalize(lateral);
    }
    const glm::vec3 up = glm::normalize(glm::cross(lateral, forward));
    if (!std::isfinite(adapted) || !std::isfinite(tangent.x) ||
        !std::isfinite(tangent.y) || !std::isfinite(frame.position.x) ||
        !std::isfinite(frame.position.y)) {
        return false;
    }
    out.valid = true;
    out.featureIndex = featureIndex;
    out.featureId = feature.id;
    out.distance = frame.distance;
    out.normalized = frame.normalized;
    out.position = glm::vec3(frame.position.x, adapted, frame.position.y);
    out.forward = forward;
    out.lateral = lateral;
    out.up = up;
    out.width = frame.width;
    out.shoulderWidth = feature.style.shoulderWidth;
    out.terrainElevation = terrain;
    out.desiredElevation = desired;
    out.adaptedElevation = adapted;
    out.grade = grade;
    out.cutFillMeters = cutFill;
    return true;
}

bool LinearFeatureNetwork::sampleFeatureNormalized(
    std::size_t featureIndex, float t, LinearFeatureSample& out) const {
    if (!valid_ || featureIndex >= curves_.size() || !curves_[featureIndex] ||
        !std::isfinite(t)) {
        out = LinearFeatureSample{};
        return false;
    }
    return sampleFeature(featureIndex,
                         std::clamp(t, 0.0f, 1.0f) *
                             curves_[featureIndex]->lengthMeters(),
                         out);
}

bool LinearFeatureNetwork::evaluateHit(std::size_t index, float x, float z,
                                       LinearFeatureHit& out) const {
    out = LinearFeatureHit{};
    if (index >= features_.size() || !curves_[index] || !profiles_[index].valid())
        return false;
    const LinearFeature& feature = features_[index];
    const LinearFeatureStyle& style = feature.style;
    float s = 0.0f, lateral = 0.0f, centerDistance = 0.0f;
    LinearFeatureFrame frame;
    if (!curves_[index]->closestPoint(glm::vec2(x, z), centerDistance,
                                      lateral, s, &frame)) {
        return false;
    }
    float terrain = 0.0f, desired = 0.0f, adapted = 0.0f, grade = 0.0f,
          cutFill = 0.0f;
    if (!profiles_[index].sample(s, terrain, desired, adapted, grade,
                                 cutFill)) {
        return false;
    }
    const float halfWidth = std::max(frame.width, 0.05f) * 0.5f;
    const float shoulder = style.shoulderWidth;
    const float radialDistance = centerDistance;
    const glm::vec2 deltaXZ =
        glm::vec2(x - frame.position.x, z - frame.position.y);
    const float lateralDot = glm::dot(deltaXZ, frame.lateral);
    const float lateralSign = lateralDot >= 0.0f ? 1.0f : -1.0f;
    const float baseAtPoint = terrainHeightAt(x, z);
    const float curvature = curves_[index]->curvatureAtDistance(s);
    // Camber crowns both halves downward from the centreline; optional banking
    // adds a signed crossfall (superelevation) proportional to horizontal
    // curvature, tilting the two halves in opposite directions.
    const float bankCross = std::clamp(curvature * 40.0f, -1.0f, 1.0f) *
                            style.banking * style.maxBankingCrossfall;
    const float crown = std::clamp(style.camber, 0.0f, 0.5f);
    const float edgeY =
        adapted - crown * halfWidth - bankCross * lateralSign * halfWidth;
    const float shoulderOuterY =
        edgeY - style.shoulderOutwardSlope * shoulder;
    const float shoulderEnd = halfWidth + shoulder;
    float targetSurface = baseAtPoint;
    float evaluatedCutFill = 0.0f;
    float weight = 0.0f;
    bool insideRoad = false;
    bool insideShoulder = false;
    bool insideInfluence = false;
    if (radialDistance <= halfWidth) {
        targetSurface =
            adapted - crown * radialDistance - bankCross * lateral;
        evaluatedCutFill = targetSurface - baseAtPoint;
        weight = 1.0f;
        insideRoad = true;
        insideShoulder = true;
        insideInfluence = true;
    } else if (radialDistance <= shoulderEnd) {
        targetSurface =
            edgeY - style.shoulderOutwardSlope * (radialDistance - halfWidth);
        evaluatedCutFill = targetSurface - baseAtPoint;
        weight = 1.0f;
        insideShoulder = true;
        insideInfluence = true;
    } else {
        // Runout fades the cut/fill delta already clamped to the configured
        // limits so the influence stays inside a bounded conservative radius,
        // even against cliffs. The elevation at the shoulder boundary matches
        // the clamped shoulder delta continuously.
        const float edgeDelta = std::clamp(
            shoulderOuterY - baseAtPoint, -style.maxCutDepth,
            style.maxFillHeight);
        const float runPerRise =
            edgeDelta < 0.0f ? style.cutRunPerRise : style.fillRunPerRise;
        const float runout = std::fabs(edgeDelta) * runPerRise;
        const float d = radialDistance - shoulderEnd;
        if (runout > 1.0e-4f && d < runout) {
            const float fade = smoothstep(0.0f, runout, d);
            evaluatedCutFill = edgeDelta * (1.0f - fade);
            targetSurface = baseAtPoint + evaluatedCutFill;
            weight = 1.0f - fade;
            insideInfluence = true;
        }
    }
    out.valid = true;
    out.featureIndex = static_cast<std::uint32_t>(index);
    out.featureId = feature.id;
    out.s = s;
    out.lateral = lateral;
    out.absLateral = radialDistance;
    out.distance = radialDistance;
    out.width = frame.width;
    out.shoulderWidth = shoulder;
    out.terrainElevation = baseAtPoint;
    out.desiredCenterElevation = desired;
    out.roadCenterElevation = adapted;
    out.roadSurfaceElevation = targetSurface;
    out.cutFillMeters = evaluatedCutFill;
    out.influenceWeight = weight;
    out.influenceRadius = influenceRadii_[index];
    out.grade = grade;
    out.surface = style.surface;
    out.insideRoad = insideRoad;
    out.insideShoulder = insideShoulder;
    out.insideInfluence = insideInfluence;
    return true;
}

bool LinearFeatureNetwork::closestPointOnFeature(
    std::size_t featureIndex, float x, float z, LinearFeatureHit& out) const {
    return evaluateHit(featureIndex, x, z, out);
}

bool LinearFeatureNetwork::closestPoint(float x, float z,
                                        LinearFeatureHit& out) const {
    out = LinearFeatureHit{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    std::array<std::uint32_t, 128> candidates{};
    std::size_t count = 0;
    candidateFeatures(x, z, candidates, count);
    bool found = false;
    float bestDistance = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < count; ++i) {
        LinearFeatureHit hit;
        if (!evaluateHit(candidates[i], x, z, hit)) continue;
        if (!found || hit.absLateral < bestDistance ||
            (hit.absLateral == bestDistance &&
             hit.featureIndex < out.featureIndex)) {
            found = true;
            bestDistance = hit.absLateral;
            out = hit;
        }
    }
    return found;
}

float LinearFeatureNetwork::terrainHeightAt(float x, float z) const {
    if (!baseTerrain_ || !std::isfinite(x) || !std::isfinite(z)) return 0.0f;
    return finiteHeight(baseTerrain_->getHeightAt(x, z));
}

float LinearFeatureNetwork::heightDeltaAt(float x, float z,
                                          float baseHeight) const {
    if (!valid_ || !config_.terrainModificationEnabled ||
        !std::isfinite(x) || !std::isfinite(z) || !std::isfinite(baseHeight)) {
        return 0.0f;
    }
    std::array<std::uint32_t, 128> candidates{};
    std::size_t count = 0;
    candidateFeatures(x, z, candidates, count);
    float weighted = 0.0f;
    float totalWeight = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t index = candidates[i];
        if (index >= features_.size()) continue;
        const LinearFeatureStyle& style = features_[index].style;
        if (!style.modifyTerrain || style.terrainAdaptation <= 0.0f) continue;
        LinearFeatureHit hit;
        if (!evaluateHit(index, x, z, hit) || !hit.insideInfluence ||
            hit.influenceWeight <= 0.0f) {
            continue;
        }
        float delta = hit.cutFillMeters;
        delta = std::clamp(delta, -style.maxCutDepth, style.maxFillHeight);
        delta *= style.terrainAdaptation;
        weighted += delta * hit.influenceWeight;
        totalWeight += hit.influenceWeight;
    }
    if (!(totalWeight > 1.0e-6f)) return 0.0f;
    const float delta = weighted / totalWeight;
    return std::isfinite(delta) ? delta : 0.0f;
}

float LinearFeatureNetwork::modifiedHeightAt(float x, float z) const {
    const float base = terrainHeightAt(x, z);
    if (!valid_ || !config_.terrainModificationEnabled) return base;
    const float delta = heightDeltaAt(x, z, base);
    const float result = base + delta;
    return std::isfinite(result) ? result : base;
}

float LinearFeatureNetwork::vegetationClearanceAt(float x, float z) const {
    if (!valid_ || !config_.vegetationClearanceEnabled ||
        !std::isfinite(x) || !std::isfinite(z)) {
        return 1.0f;
    }
    std::array<std::uint32_t, 128> candidates{};
    std::size_t count = 0;
    candidateFeatures(x, z, candidates, count);
    float clearanceFactor = 1.0f;
    bool any = false;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t index = candidates[i];
        if (index >= features_.size()) continue;
        const LinearFeatureStyle& style = features_[index].style;
        if (!style.clearVegetation) continue;
        if (!curves_[index] || !curves_[index]->valid()) continue;
        float s = 0.0f, lateral = 0.0f, centerDistance = 0.0f;
        LinearFeatureFrame frame;
        if (!curves_[index]->closestPoint(glm::vec2(x, z), centerDistance,
                                          lateral, s, &frame)) {
            continue;
        }
        any = true;
        const float halfWidth = std::max(frame.width, 0.05f) * 0.5f;
        const float edge = halfWidth + style.shoulderWidth;
        const std::uint64_t idSeed =
            mix64(features_[index].id ^ 0x51ed270bu);
        const float seedX = static_cast<float>(idSeed & 0xffffu) * 0.0137f;
        const float seedZ =
            static_cast<float>((idSeed >> 16) & 0xffffu) * 0.0113f;
        const float edgeNoise =
            0.5f + 0.5f * Perlin2D::sample(
                glm::vec2(x / 23.0f + seedX, z / 23.0f + seedZ));
        const float variation =
            (edgeNoise - 0.5f) *
            std::min(2.5f, style.vegetationFalloffMeters * 0.40f);
        const float clearEdge =
            edge + style.vegetationClearanceMeters +
            std::max(variation, -style.vegetationClearanceMeters * 0.5f);
        const float radialDistance = centerDistance;
        float factor = 1.0f;
        if (radialDistance <= clearEdge) {
            factor = 0.0f;
        } else if (radialDistance <
                   clearEdge + style.vegetationFalloffMeters) {
            factor = smoothstep(
                clearEdge, clearEdge + style.vegetationFalloffMeters,
                radialDistance);
        }
        clearanceFactor = std::min(clearanceFactor, factor);
    }
    if (!any) return 1.0f;
    return std::clamp(clearanceFactor, 0.0f, 1.0f);
}

bool LinearFeatureNetwork::featureInfluenceBounds(
    std::size_t featureIndex, glm::vec2& minOut, glm::vec2& maxOut) const {
    if (featureIndex >= features_.size() ||
        featureIndex >= curves_.size() || !curves_[featureIndex]) {
        return false;
    }
    const auto& positions = curves_[featureIndex]->supportPositions();
    if (positions.empty()) return false;
    glm::vec2 mn = positions.front();
    glm::vec2 mx = positions.front();
    for (const glm::vec2& p : positions) {
        mn = glm::min(mn, p);
        mx = glm::max(mx, p);
    }
    const float radius = influenceRadii_[featureIndex];
    minOut = mn - glm::vec2(radius);
    maxOut = mx + glm::vec2(radius);
    return true;
}

bool LinearFeatureNetwork::networkInfluenceBounds(glm::vec2& minOut,
                                                  glm::vec2& maxOut) const {
    bool found = false;
    for (std::size_t i = 0; i < features_.size(); ++i) {
        glm::vec2 mn, mx;
        if (!featureInfluenceBounds(i, mn, mx)) continue;
        if (!found) {
            minOut = mn;
            maxOut = mx;
            found = true;
        } else {
            minOut = glm::min(minOut, mn);
            maxOut = glm::max(maxOut, mx);
        }
    }
    return found;
}

std::size_t LinearFeatureNetwork::memoryBytes() const {
    std::size_t bytes = sizeof(*this);
    bytes += features_.capacity() * sizeof(LinearFeature);
    for (const LinearFeature& feature : features_) {
        bytes += feature.controlPoints.capacity() *
                 sizeof(LinearFeatureControlPoint);
        bytes += feature.name.capacity();
    }
    bytes += curves_.capacity() * sizeof(std::shared_ptr<const LinearFeatureCurve>);
    for (const auto& curve : curves_) {
        if (!curve) continue;
        bytes += sizeof(*curve);
        bytes += curve->supportPositions().capacity() * sizeof(glm::vec2);
        bytes += curve->supportDistances().capacity() * sizeof(float);
        bytes += curve->supportWidths().capacity() * sizeof(float);
        bytes += curve->supportUps().capacity() * sizeof(glm::vec3);
        bytes += curve->controlPoints().capacity() *
                 sizeof(LinearFeatureControlPoint);
    }
    bytes += profiles_.capacity() * sizeof(LinearFeatureVerticalProfile);
    for (const LinearFeatureVerticalProfile& profile : profiles_) {
        bytes += profile.points().capacity() * sizeof(LinearFeatureProfilePoint);
    }
    bytes += influenceRadii_.capacity() * sizeof(float);
    bytes += bins_.bucket_count() * sizeof(decltype(bins_)::value_type);
    for (const auto& kv : bins_) {
        bytes += kv.second.capacity() * sizeof(BinEntry);
    }
    return bytes;
}

std::shared_ptr<const LinearFeatureNetwork> LinearFeatureNetwork::
    withUpdatedFeature(const LinearFeature& updated) const {
    if (!valid_) return nullptr;
    LinearFeatureConfig config = config_;
    bool replaced = false;
    for (LinearFeature& feature : config.features) {
        if (feature.id == updated.id) {
            feature = updated;
            feature.sanitize();
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        LinearFeature appended = updated;
        appended.sanitize();
        config.features.push_back(std::move(appended));
        config.sanitize();
        return build(config, baseTerrain_, mapBounds_, waterLevel_);
    }

    auto network = std::make_shared<LinearFeatureNetwork>();
    network->config_ = config;
    network->baseTerrain_ = baseTerrain_;
    network->mapBounds_ = mapBounds_;
    network->waterLevel_ = waterLevel_;
    network->features_ = config.features;
    network->curves_ = curves_;
    network->profiles_ = profiles_;
    network->influenceRadii_ = influenceRadii_;
    network->valid_ = valid_;
    for (std::size_t i = 0; i < network->features_.size(); ++i) {
        if (network->features_[i].id != updated.id) continue;
        if (!network->buildFeature(i)) {
            network->curves_[i].reset();
            network->profiles_[i] = LinearFeatureVerticalProfile{};
            network->influenceRadii_[i] = 0.0f;
        }
        break;
    }
    network->buildSpatialIndex();
    network->valid_ = false;
    for (std::size_t i = 0; i < network->curves_.size(); ++i) {
        if (network->curves_[i] && network->curves_[i]->valid() &&
            network->profiles_[i].valid()) {
            network->valid_ = true;
            break;
        }
    }
    return network->valid_ ? network : nullptr;
}
