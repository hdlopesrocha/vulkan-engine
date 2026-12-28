#pragma once

#include <cstdint>

// World-space landscape-evolution sample. Heights/depths are in metres.
// erosionDepth and depositionHeight are cumulative magnitudes; net height
// change is final - initial. All values are deterministic approximations from
// the CPU landscape evolution model, not physically calibrated geology.
struct ErosionSample {
    bool valid = false;
    float initialHeightMeters = 0.0f;
    float finalHeightMeters = 0.0f;
    float deltaHeightMeters = 0.0f;
    float erosionDepthMeters = 0.0f;
    float depositionHeightMeters = 0.0f;
    float netHeightChangeMeters = 0.0f;
    float hydraulicErosionMeters = 0.0f;
    float thermalErosionMeters = 0.0f;
    float thermalDepositionMeters = 0.0f;
    float weatheringMeters = 0.0f;
    float riverIncisionMeters = 0.0f;
    float alluvialDepositMeters = 0.0f;
    float sedimentTransportPotential = 0.0f;
    float sedimentDeposited = 0.0f;
    float geologicalResistance = 0.5f;
    float rockExposure = 0.0f;
    float soilDepthMeters = 0.0f;
    float slope = 0.0f;
    float initialSlope = 0.0f;
    float channelInfluence = 0.0f;
    float hydrologicalInfluence = 0.0f;
    std::uint8_t geologicalLayerId = 0u;
    std::uint8_t exposedBedrock = 0u;
    bool channelMember = false;
    bool depositionZone = false;
};
