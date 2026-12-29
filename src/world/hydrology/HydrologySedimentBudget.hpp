#pragma once

// Bulk-volume sediment accounting (m^3, using grid-cell bulk volume proxies,
// not calibrated dry mass). Deposited + exported cannot exceed eroded supply;
// balanceErrorMeters3 tracks residual numerical/accounting error.
struct HydrologySedimentBudget {
    double erodedVolumeMeters3 = 0.0;
    double depositedVolumeMeters3 = 0.0;
    double exportedVolumeMeters3 = 0.0;
    double remainingSuspendedVolumeMeters3 = 0.0;
    double importedSedimentVolumeMeters3 = 0.0;
    double balanceErrorMeters3 = 0.0;
    double channelDepositionMeters3 = 0.0;
    double floodDepositionMeters3 = 0.0;
    double pointBarDepositionMeters3 = 0.0;
    double deltaDepositionMeters3 = 0.0;
    double coastalRedistributionMeters3 = 0.0;
    double lakeDepositionMeters3 = 0.0;
    double bankErosionMeters3 = 0.0;
    double channelIncisionMeters3 = 0.0;
    double existingSolverErodedMeters3 = 0.0;
    double existingSolverDepositedMeters3 = 0.0;
    double existingSolverExportedMeters3 = 0.0;
};
