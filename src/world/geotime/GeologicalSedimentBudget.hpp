#pragma once

#include <cstdint>

// Deterministic approximate sediment budget summary derived from the existing
// GeologicalState fields and event records. Units are cubic metres in the
// simulation grid; values are coarse approximations, not calibrated mass
// balance. `approxMassBalanceErrorMeters3` exposes the residual between
// removed, deposited, retained loose sediment and exported sediment.
struct GeologicalSedimentBudget {
    bool valid = false;
    double cellAreaMeters2 = 0.0;
    double erodedVolumeMeters3 = 0.0;
    double weatheredVolumeMeters3 = 0.0;
    double transportedVolumeMeters3 = 0.0;
    double depositedVolumeMeters3 = 0.0;
    double retainedTemporaryStorageMeters3 = 0.0;
    double exportedVolumeMeters3 = 0.0;
    double approxMassBalanceErrorMeters3 = 0.0;
    double eventErodedVolumeMeters3 = 0.0;
    double eventDepositedVolumeMeters3 = 0.0;
    std::uint64_t eventCount = 0;
};
