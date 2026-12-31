#include "src/geometry/octree/traversal/CameraPriorityEvaluator.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace {

using dvec3 = glm::dvec3;

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(static_cast<double>(v.x)) &&
           std::isfinite(static_cast<double>(v.y)) &&
           std::isfinite(static_cast<double>(v.z));
}

double normalizeZero(double value) {
    return value == 0.0 ? 0.0 : value;
}

double dot3(const dvec3& a, const dvec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

std::uint32_t quantizedDistanceBand(double squaredDistance) {
    if (!(squaredDistance > 0.0)) return 0u;
    const double scaled = squaredDistance * 1024.0;
    const double maxValue =
        static_cast<double>(std::numeric_limits<std::uint64_t>::max());
    if (!std::isfinite(scaled) || scaled >= maxValue) return 64u;
    const std::uint64_t quantized = static_cast<std::uint64_t>(scaled);
    if (quantized == 0u) return 0u;
    return static_cast<std::uint32_t>(std::bit_width(quantized));
}

std::int32_t quantizedDepthBand(double minDepth) {
    const double scaled = minDepth * 64.0;
    if (!std::isfinite(scaled))
        return scaled < 0.0 ? std::numeric_limits<std::int32_t>::min()
                            : std::numeric_limits<std::int32_t>::max();
    if (scaled <= static_cast<double>(
                      std::numeric_limits<std::int32_t>::min()))
        return std::numeric_limits<std::int32_t>::min();
    if (scaled >= static_cast<double>(
                      std::numeric_limits<std::int32_t>::max()))
        return std::numeric_limits<std::int32_t>::max();
    return static_cast<std::int32_t>(std::llround(scaled));
}

double axisDistance(double boundMin, double boundMax, double camera) {
    if (camera < boundMin) return boundMin - camera;
    if (camera > boundMax) return camera - boundMax;
    return 0.0;
}

} // namespace

double CameraPriorityEvaluator::exactSquaredAabbDistance(
    const glm::dvec3& cameraPosition, const glm::vec3& boundsMin,
    const glm::vec3& boundsMax) {
    const dvec3 camera = cameraPosition;
    const dvec3 min(boundsMin);
    const dvec3 max(boundsMax);
    const double dx = axisDistance(min.x, max.x, camera.x);
    const double dy = axisDistance(min.y, max.y, camera.y);
    const double dz = axisDistance(min.z, max.z, camera.z);
    return normalizeZero(dx * dx + dy * dy + dz * dz);
}

void CameraPriorityEvaluator::depthInterval(
    const CameraPrioritySnapshot& snapshot, const glm::vec3& boundsMin,
    const glm::vec3& boundsMax, double& minDepth, double& maxDepth) {
    if (!snapshot.valid() || !finiteVec3(boundsMin) ||
        !finiteVec3(boundsMax)) {
        minDepth = 0.0;
        maxDepth = 0.0;
        return;
    }
    const dvec3 min(boundsMin);
    const dvec3 max(boundsMax);
    const dvec3 center = 0.5 * (min + max);
    const dvec3 half = 0.5 * (max - min);
    const dvec3 forward = snapshot.forward();
    const double centerDepth =
        dot3(center - snapshot.position(), forward);
    const double depthExtent = std::fabs(forward.x) * half.x +
                               std::fabs(forward.y) * half.y +
                               std::fabs(forward.z) * half.z;
    minDepth = normalizeZero(centerDepth - depthExtent);
    maxDepth = normalizeZero(centerDepth + depthExtent);
}

FrustumClassification CameraPriorityEvaluator::classifyAabb(
    const CameraPrioritySnapshot& snapshot, const glm::vec3& boundsMin,
    const glm::vec3& boundsMax) {
    if (!snapshot.valid() || !finiteVec3(boundsMin) ||
        !finiteVec3(boundsMax))
        return FrustumClassification::Outside;
    const dvec3 min(boundsMin);
    const dvec3 max(boundsMax);
    const dvec3 center = 0.5 * (min + max);
    const dvec3 half = 0.5 * (max - min);
    bool anyCrossingOrTouch = false;
    for (const glm::dvec4& plane : snapshot.frustumPlanes()) {
        const double centerDistance = plane.x * center.x + plane.y * center.y +
                                      plane.z * center.z + plane.w;
        const double radius = std::fabs(plane.x) * half.x +
                              std::fabs(plane.y) * half.y +
                              std::fabs(plane.z) * half.z;
        const double maxDistance = centerDistance + radius;
        const double minDistance = centerDistance - radius;
        if (maxDistance < -CameraPrioritySnapshot::kFrustumTolerance)
            return FrustumClassification::Outside;
        if (minDistance <= CameraPrioritySnapshot::kFrustumTolerance)
            anyCrossingOrTouch = true;
    }
    return anyCrossingOrTouch ? FrustumClassification::Intersecting
                              : FrustumClassification::Inside;
}

double CameraPriorityEvaluator::projectedPixelFootprint(
    const CameraPrioritySnapshot& snapshot, const glm::vec3& boundsMin,
    const glm::vec3& boundsMax, double minCameraDepth) {
    if (!snapshot.valid() || !finiteVec3(boundsMin) ||
        !finiteVec3(boundsMax))
        return 0.0;
    const double maxProjectedPixels = snapshot.maxProjectedPixels();
    const dvec3 min(boundsMin);
    const dvec3 max(boundsMax);
    const dvec3 half = 0.5 * (max - min);
    double footprint = maxProjectedPixels;
    if (snapshot.projectionType() == CameraProjectionType::Perspective) {
        if (minCameraDepth > snapshot.nearPlane()) {
            const dvec3 cameraPosition = snapshot.position();
            const dvec3 forward = snapshot.forward();
            const dvec3 up = snapshot.up();
            const dvec3 right = snapshot.right();
            double minU = std::numeric_limits<double>::infinity();
            double maxU = -std::numeric_limits<double>::infinity();
            double minV = std::numeric_limits<double>::infinity();
            double maxV = -std::numeric_limits<double>::infinity();
            bool stable = true;
            for (int ix = 0; ix < 2 && stable; ++ix)
                for (int iy = 0; iy < 2 && stable; ++iy)
                    for (int iz = 0; iz < 2 && stable; ++iz) {
                        const dvec3 corner(ix ? max.x : min.x,
                                           iy ? max.y : min.y,
                                           iz ? max.z : min.z);
                        const dvec3 rel = corner - cameraPosition;
                        const double depth = dot3(rel, forward);
                        if (!std::isfinite(depth) ||
                            depth <= snapshot.nearPlane()) {
                            stable = false;
                            break;
                        }
                        const double u = dot3(rel, right) / depth *
                                         snapshot.focalPixelsX();
                        const double v = dot3(rel, up) / depth *
                                         snapshot.focalPixelsY();
                        if (!std::isfinite(u) || !std::isfinite(v)) {
                            stable = false;
                            break;
                        }
                        minU = std::min(minU, u);
                        maxU = std::max(maxU, u);
                        minV = std::min(minV, v);
                        maxV = std::max(maxV, v);
                    }
            if (stable) {
                const double width = maxU - minU;
                const double height = maxV - minV;
                if (std::isfinite(width) && std::isfinite(height)) {
                    footprint = std::max(width, height);
                    if (footprint < 0.0) footprint = 0.0;
                    if (footprint > maxProjectedPixels)
                        footprint = maxProjectedPixels;
                } else {
                    footprint = maxProjectedPixels;
                }
            } else {
                footprint = maxProjectedPixels;
            }
        } else {
            footprint = maxProjectedPixels;
        }
    } else {
        const dvec3 right = snapshot.right();
        const dvec3 up = snapshot.up();
        const double extentRight = std::fabs(right.x) * half.x +
                                   std::fabs(right.y) * half.y +
                                   std::fabs(right.z) * half.z;
        const double extentUp = std::fabs(up.x) * half.x +
                                std::fabs(up.y) * half.y +
                                std::fabs(up.z) * half.z;
        const double width = 2.0 * extentRight * snapshot.focalPixelsX();
        const double height = 2.0 * extentUp * snapshot.focalPixelsY();
        if (std::isfinite(width) && std::isfinite(height)) {
            footprint = std::max(width, height);
            if (footprint < 0.0) footprint = 0.0;
            if (footprint > maxProjectedPixels) footprint = maxProjectedPixels;
        } else {
            footprint = maxProjectedPixels;
        }
    }
    return normalizeZero(footprint);
}

CellPriority CameraPriorityEvaluator::evaluate(
    const CellPriorityInput& input) const {
    const auto invalid = [&](CameraPriorityStatus status) {
        CellPriority result;
        result.valid_ = false;
        result.status_ = status;
        result.snapshotId_ = snapshot_.valid() ? snapshot_.snapshotId() : 0u;
        result.morton_ = input.morton;
        result.layerId_ = input.layerId;
        result.workId_ = input.workId;
        result.fairnessAgeBucket_ = input.fairnessAgeBucket;
        return result;
    };

    if (!snapshot_.valid())
        return invalid(CameraPriorityStatus::InvalidSnapshot);
    if (input.layerId == CellPriorityInput::kInvalidLayerId)
        return invalid(CameraPriorityStatus::InvalidLayerId);
    if (input.workId == CellPriorityInput::kInvalidWorkId)
        return invalid(CameraPriorityStatus::InvalidWorkId);
    if (!finiteVec3(input.boundsMin) || !finiteVec3(input.boundsMax))
        return invalid(CameraPriorityStatus::NonFiniteBounds);
    if (input.boundsMin.x > input.boundsMax.x ||
        input.boundsMin.y > input.boundsMax.y ||
        input.boundsMin.z > input.boundsMax.z)
        return invalid(CameraPriorityStatus::InvertedBounds);
    if (!std::isfinite(input.currentEdgeLength) ||
        !std::isfinite(input.desiredEdgeLength) ||
        input.currentEdgeLength <= 0.0 || input.desiredEdgeLength <= 0.0)
        return invalid(CameraPriorityStatus::InvalidDetail);
    if (!std::isfinite(input.lodTargetScale) || input.lodTargetScale <= 0.0)
        return invalid(CameraPriorityStatus::InvalidLodScale);
    const double targetPixelSize =
        snapshot_.lodPixels() * input.lodTargetScale;
    if (!std::isfinite(targetPixelSize) || targetPixelSize <= 0.0)
        return invalid(CameraPriorityStatus::InvalidLodScale);
    const std::uint8_t readinessValue =
        static_cast<std::uint8_t>(input.readiness);
    if (readinessValue > static_cast<std::uint8_t>(CellReadiness::CapPruned))
        return invalid(CameraPriorityStatus::InvalidReadiness);

    const double squaredDistance = exactSquaredAabbDistance(
        snapshot_.position(), input.boundsMin, input.boundsMax);
    double minDepth = 0.0;
    double maxDepth = 0.0;
    depthInterval(snapshot_, input.boundsMin, input.boundsMax, minDepth,
                  maxDepth);
    const FrustumClassification frustum =
        classifyAabb(snapshot_, input.boundsMin, input.boundsMax);
    const double footprint = projectedPixelFootprint(
        snapshot_, input.boundsMin, input.boundsMax, minDepth);

    const double footprintRatio =
        footprint > 0.0 ? footprint / targetPixelSize : 0.0;
    const double edgeRatio =
        input.currentEdgeLength > input.desiredEdgeLength
            ? input.currentEdgeLength / input.desiredEdgeLength
            : 1.0;
    double deficitRatio = std::max({1.0, footprintRatio, edgeRatio});
    if (!std::isfinite(deficitRatio) ||
        deficitRatio > kDetailRatioSaturation)
        deficitRatio = kDetailRatioSaturation;
    if (deficitRatio < 1.0) deficitRatio = 1.0;
    const double levelValue =
        std::floor((deficitRatio - 1.0) / kDetailBandStep);
    const std::uint32_t level = levelValue <= 0.0
        ? 0u
        : (levelValue >= static_cast<double>(kDetailBandMax)
               ? kDetailBandMax
               : static_cast<std::uint32_t>(levelValue));
    const std::uint32_t detailBand = kDetailBandMax - level;
    const double screenSpaceErrorPixels =
        normalizeZero(std::max(0.0, footprint - targetPixelSize));

    CellPriority result;
    result.valid_ = true;
    result.status_ = CameraPriorityStatus::Ok;
    result.snapshotId_ = snapshot_.snapshotId();
    result.morton_ = input.morton;
    result.layerId_ = input.layerId;
    result.workId_ = input.workId;
    result.frustumClassification_ = frustum;
    result.squaredAabbDistance_ = squaredDistance;
    result.minCameraDepth_ = minDepth;
    result.maxCameraDepth_ = maxDepth;
    result.projectedPixelFootprint_ = footprint;
    result.currentEdgeLength_ = normalizeZero(input.currentEdgeLength);
    result.desiredEdgeLength_ = normalizeZero(input.desiredEdgeLength);
    result.lodTargetScale_ = normalizeZero(input.lodTargetScale);
    result.targetPixelSize_ = normalizeZero(targetPixelSize);
    result.detailDeficitRatio_ = deficitRatio;
    result.screenSpaceErrorPixels_ = screenSpaceErrorPixels;
    result.readiness_ = input.readiness;
    result.visibilityBand_ = static_cast<std::uint32_t>(frustum);
    result.detailDeficitBand_ = detailBand;
    result.distanceBand_ = quantizedDistanceBand(squaredDistance);
    result.depthBand_ = quantizedDepthBand(minDepth);
    result.readinessBand_ = static_cast<std::uint32_t>(readinessValue);
    result.fairnessAgeBucket_ = input.fairnessAgeBucket;
    return result;
}
