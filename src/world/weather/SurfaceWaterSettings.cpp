#include "src/world/weather/SurfaceWaterSettings.hpp"

#include <algorithm>
#include <cmath>

namespace weather {
namespace {
float approachf(float cur, float target, float dt, float tau) {
    if (tau <= 1.0e-4f) return target;
    const float alpha = 1.0f - std::exp(-std::max(dt, 0.0f) / tau);
    return cur + (target - cur) * std::clamp(alpha, 0.0f, 1.0f);
}
} // namespace

void clampSurfaceWaterSettings(SurfaceWaterSettings& s) {
    s.cellSize = std::clamp(s.cellSize, 0.5f, 4.0f);
    s.accumulationRate = std::clamp(s.accumulationRate, 0.0f, 8.0f);
    s.evaporationRate = std::clamp(s.evaporationRate, 0.0f, 0.2f);
    s.drainageRate = std::clamp(s.drainageRate, 0.0f, 0.2f);
    s.retention = std::clamp(s.retention, 0.0f, 1.0f);
    s.runoff = std::clamp(s.runoff, 0.0f, 4.0f);
    s.flowResistance = std::clamp(s.flowResistance, 0.02f, 2.0f);
    s.puddleThreshold = std::clamp(s.puddleThreshold, 0.0002f, 0.1f);
    s.puddleSensitivity = std::clamp(s.puddleSensitivity, 0.1f, 6.0f);
    s.rippleIntensity = std::clamp(s.rippleIntensity, 0.0f, 3.0f);
    s.rippleDamping = std::clamp(s.rippleDamping, 0.05f, 12.0f);
    s.wetnessResponse = std::clamp(s.wetnessResponse, 0.0f, 3.0f);
    s.wetnessDryingRate = std::clamp(s.wetnessDryingRate, 0.0f, 4.0f);
    s.wetnessCapacity = std::clamp(s.wetnessCapacity, 0.05f, 1.0f);
    s.maxDepth = std::clamp(s.maxDepth, 0.01f, 2.0f);
    s.windExposure = std::clamp(s.windExposure, 0.0f, 4.0f);
    s.tileCells = std::clamp(s.tileCells, 8, 32);
    s.poolTilesX = std::clamp(s.poolTilesX, 1, 64);
    s.poolTilesZ = std::clamp(s.poolTilesZ, 1, 64);
}

void approachSurfaceWaterSettings(SurfaceWaterSettings& cur,
                                  const SurfaceWaterSettings& target,
                                  float dtSeconds, float tauSeconds) {
    cur.enabled = target.enabled;
    cur.cellSize = approachf(cur.cellSize, target.cellSize, dtSeconds, tauSeconds);
    cur.accumulationRate = approachf(cur.accumulationRate, target.accumulationRate, dtSeconds, tauSeconds);
    cur.evaporationRate = approachf(cur.evaporationRate, target.evaporationRate, dtSeconds, tauSeconds);
    cur.drainageRate = approachf(cur.drainageRate, target.drainageRate, dtSeconds, tauSeconds);
    cur.retention = approachf(cur.retention, target.retention, dtSeconds, tauSeconds);
    cur.runoff = approachf(cur.runoff, target.runoff, dtSeconds, tauSeconds);
    cur.flowResistance = approachf(cur.flowResistance, target.flowResistance, dtSeconds, tauSeconds);
    cur.puddleThreshold = approachf(cur.puddleThreshold, target.puddleThreshold, dtSeconds, tauSeconds);
    cur.puddleSensitivity = approachf(cur.puddleSensitivity, target.puddleSensitivity, dtSeconds, tauSeconds);
    cur.rippleIntensity = approachf(cur.rippleIntensity, target.rippleIntensity, dtSeconds, tauSeconds);
    cur.rippleDamping = approachf(cur.rippleDamping, target.rippleDamping, dtSeconds, tauSeconds);
    cur.wetnessResponse = approachf(cur.wetnessResponse, target.wetnessResponse, dtSeconds, tauSeconds);
    cur.wetnessDryingRate = approachf(cur.wetnessDryingRate, target.wetnessDryingRate, dtSeconds, tauSeconds);
    cur.wetnessCapacity = approachf(cur.wetnessCapacity, target.wetnessCapacity, dtSeconds, tauSeconds);
    cur.maxDepth = approachf(cur.maxDepth, target.maxDepth, dtSeconds, tauSeconds);
    cur.windExposure = approachf(cur.windExposure, target.windExposure, dtSeconds, tauSeconds);
    cur.tileCells = target.tileCells;
    cur.poolTilesX = target.poolTilesX;
    cur.poolTilesZ = target.poolTilesZ;
    clampSurfaceWaterSettings(cur);
}

} // namespace weather
