#pragma once

// Optional Phase 12 geological-resistance/erosion-rate modifier consumed by
// the existing ErosionField. It lets strata/fault/weathering/volcanic history
// modulate resistance and rate without duplicating the erosion solver. Values
// are dimensionless multipliers centered on 1; null preserves legacy behavior
// exactly.
class ErosionResistanceProvider {
public:
    virtual ~ErosionResistanceProvider() = default;
    // Higher values make rock more resistant to weathering/erosion.
    virtual float geologicalResistanceMultiplier(float x, float z) const = 0;
    // Higher values increase erosion/deposition susceptibility (for example
    // fractured fault zones or unconsolidated sediment).
    virtual float erosionRateScale(float x, float z) const = 0;
};
