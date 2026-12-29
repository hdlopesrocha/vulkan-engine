#pragma once

#include <cstdint>
#include <string>

#include "src/core/clothing/GarmentFitProfile.hpp"

// Independent metric fit parameters for one garment (rest-frame metres).
// Skin clearance, fabric thickness, additional ease/volume and regional
// allowances are independent controls: fabricThickness changes the shell wall
// thickness outward, while regional clearances move the inner wall away from
// the body/inner garment. Profile presets are data, not code branches.
struct GarmentFitParameters {
    float fabricThickness = 0.0014f;   // inner->outer shell wall thickness
    float skinClearance = 0.008f;      // base inner-wall gap from the body
    float chestClearance = 0.010f;
    float waistClearance = 0.010f;
    float hipClearance = 0.012f;
    float shoulderClearance = 0.006f;
    float upperArmClearance = 0.007f;
    float forearmClearance = 0.006f;
    float thighClearance = 0.009f;
    float kneeClearance = 0.009f;
    float calfClearance = 0.008f;
    float hemClearance = 0.010f;
    float easeAllowance = 0.012f;      // extra regional half-girth allowance
    float volume = 1.0f;               // torso/body fullness multiplier
    float sleeveVolume = 1.0f;         // sleeve fullness multiplier
    float waistHipAllowance = 0.004f;  // waist/hip additional half-width
    float hemFlare = 0.0f;             // extra hem radial flare (metres)
    float hemDrop = 0.0f;              // extra hem length below default (m)
    float collarHeight = 0.025f;       // collar/neck band height (metres)
    float collarOpenness = 0.0f;       // 0 closed .. 1 open front gap

    static GarmentFitParameters forProfile(GarmentFitProfile profile);
    void applyProfile(GarmentFitProfile profile);
    void sanitize();
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;
};

const char* garmentFitParameterKey(int fieldIndex);
int garmentFitParameterCount();
// Uniform access to a fit field by stable index (used by documents/UI/tests).
float garmentFitParameterValue(const GarmentFitParameters& fit, int fieldIndex);
void setGarmentFitParameter(GarmentFitParameters& fit, int fieldIndex,
                            float value);
int garmentFitParameterIndex(const char* key);
