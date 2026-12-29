#pragma once

#include <cstdint>
#include <vector>

#include "src/world/hydrology/HydrologyChannelClass.hpp"
#include "src/world/hydrology/HydrologyRiverPoint.hpp"

// Connected drainage network segment between junctions, sources, lake inlets/
// outlets or map outlets. Stable id is derived deterministically from seed and
// endpoint world/grid identity; upstream/downstream segment ids preserve
// confluences. `riverId` is the associated watershed/connected river tree id.
struct HydrologyRiverSegment {
    std::uint32_t id = 0u;
    std::uint32_t riverId = 0u;
    std::uint32_t watershedId = 0u;
    std::uint32_t drainageBasinId = 0u;
    std::uint32_t upstreamCell = 0u;
    std::uint32_t downstreamCell = 0u;
    int strahlerOrder = 1;
    HydrologyChannelClass channelClass =
        HydrologyChannelClass::HeadwaterStream;
    std::vector<std::uint32_t> upstreamSegmentIds;
    std::vector<std::uint32_t> downstreamSegmentIds;
    std::vector<HydrologyRiverPoint> points;
    float lengthMeters = 0.0f;
    float minWidthMeters = 0.0f;
    float maxWidthMeters = 0.0f;
    float meanWidthMeters = 0.0f;
    float upstreamAreaMeters2 = 0.0f;
    float relativeFlowStrength = 0.0f;
    float maxSlope = 0.0f;
    // Phase 13 dynamic network/meander/sediment fields (defaults preserve
    // Phase 5 behavior for static hydrology extraction).
    float depthMeters = 1.0f;
    float dischargeProxy = 0.0f;
    float sedimentLoadProxy = 0.0f;
    float meanCurvature = 0.0f;
    float migrationDistanceMeters = 0.0f;
    float maxMigrationPerStepMeters = 0.0f;
    int cutoffCount = 0;
    bool isDistributary = false;
    bool sourceRegion = false;
    std::uint32_t sourceWatershedId = 0u;
    float provenanceResistance = 0.55f;
};
