#pragma once

#include <cstdint>

#include "src/world/hydrology/HydrologyChannelClass.hpp"
#include "src/world/hydrology/HydrologyFlowDirection.hpp"
#include "src/world/hydrology/HydrologyWetnessClass.hpp"

// World-space hydrological sample. All scalar "accumulation"/"area" values are
// contributing area in square metres (cell area added per grid cell); relative
// discharge/proxies are deterministic approximations, not calibrated flow.
struct HydrologySample {
    bool valid = false;
    float elevationMeters = 0.0f;
    float slope = 0.0f;
    HydrologyFlowDirection flowDirection = HydrologyFlowDirection::Outlet;
    float flowAccumulation = 0.0f; // contributing area, m^2
    std::uint32_t watershedId = 0u;
    std::uint32_t drainageBasinId = 0u;
    std::uint8_t strahlerOrder = 0u;
    HydrologyChannelClass channelClass =
        HydrologyChannelClass::HeadwaterStream;
    std::uint32_t channelSegmentId = 0u;
    std::uint32_t riverId = 0u;
    std::uint32_t receivingRiverId = 0u;
    std::uint32_t lakeId = 0u;
    float channelInitiationPotential = 0.0f;
    float riverWidthMeters = 0.0f;
    float relativeFlowStrength = 0.0f;
    float runoffPotential = 0.0f;
    float waterDistanceMeters = 0.0f;
    float waterProximity = 0.0f;
    float hydrologyMoisture = 0.0f;
    float wetlandSuitability = 0.0f;
    float floodSusceptibility = 0.0f;
    float drainageDensity = 0.0f;
    float erosionPotential = 0.0f;
    float sedimentPotential = 0.0f;
    HydrologyWetnessClass wetnessClass = HydrologyWetnessClass::Dry;
    bool channelMember = false;
    bool lake = false;
    bool closedBasin = false;
    bool wetland = false;
    bool waterBody = false;
    bool ocean = false;
};
