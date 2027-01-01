#include "src/core/clothing/GarmentFitParameters.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace {

constexpr std::array<const char*, 20> kFitParameterKeys = {
    "fabricThickness", "skinClearance", "chestClearance", "waistClearance",
    "hipClearance", "shoulderClearance", "upperArmClearance",
    "forearmClearance", "thighClearance", "kneeClearance", "calfClearance",
    "hemClearance", "easeAllowance", "volume", "sleeveVolume",
    "waistHipAllowance", "hemFlare", "hemDrop", "collarHeight",
    "collarOpenness"};

struct FitRange {
    float lo;
    float hi;
};

constexpr float kThicknessLo = 0.0002f;
constexpr float kThicknessHi = 0.020f;
constexpr float kClearanceLo = 0.0f;
constexpr float kClearanceHi = 0.200f;
constexpr float kVolumeLo = 0.90f;
constexpr float kVolumeHi = 1.80f;

void clampFinite(float& value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) value = fallback;
    value = std::clamp(value, lo, hi);
}

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

}  // namespace

GarmentFitParameters GarmentFitParameters::forProfile(
    GarmentFitProfile profile) {
    GarmentFitParameters fit;
    fit.applyProfile(profile);
    return fit;
}

void GarmentFitParameters::applyProfile(GarmentFitProfile profile) {
    switch (profile) {
        case GarmentFitProfile::Fitted:
            *this = GarmentFitParameters{};
            fabricThickness = 0.0010f;
            skinClearance = 0.008f;
            chestClearance = 0.009f;
            waistClearance = 0.009f;
            hipClearance = 0.011f;
            shoulderClearance = 0.008f;
            upperArmClearance = 0.006f;
            forearmClearance = 0.005f;
            thighClearance = 0.008f;
            kneeClearance = 0.008f;
            calfClearance = 0.007f;
            hemClearance = 0.009f;
            easeAllowance = 0.008f;
            volume = 1.0f;
            sleeveVolume = 1.0f;
            waistHipAllowance = 0.0f;
            hemFlare = 0.0f;
            hemDrop = 0.0f;
            collarHeight = 0.022f;
            collarOpenness = 0.0f;
            break;
        case GarmentFitProfile::Regular:
            *this = GarmentFitParameters{};
            break;
        case GarmentFitProfile::Loose:
            *this = GarmentFitParameters{};
            fabricThickness = 0.0020f;
            skinClearance = 0.020f;
            chestClearance = 0.024f;
            waistClearance = 0.023f;
            hipClearance = 0.026f;
            shoulderClearance = 0.014f;
            upperArmClearance = 0.016f;
            forearmClearance = 0.013f;
            thighClearance = 0.022f;
            kneeClearance = 0.020f;
            calfClearance = 0.018f;
            hemClearance = 0.024f;
            easeAllowance = 0.030f;
            volume = 1.12f;
            sleeveVolume = 1.12f;
            waistHipAllowance = 0.020f;
            hemFlare = 0.010f;
            collarHeight = 0.028f;
            collarOpenness = 0.0f;
            break;
        case GarmentFitProfile::Oversized:
            *this = GarmentFitParameters{};
            fabricThickness = 0.0025f;
            skinClearance = 0.040f;
            chestClearance = 0.050f;
            waistClearance = 0.052f;
            hipClearance = 0.048f;
            shoulderClearance = 0.030f;
            upperArmClearance = 0.032f;
            forearmClearance = 0.026f;
            thighClearance = 0.038f;
            kneeClearance = 0.032f;
            calfClearance = 0.028f;
            hemClearance = 0.045f;
            easeAllowance = 0.060f;
            volume = 1.28f;
            sleeveVolume = 1.25f;
            waistHipAllowance = 0.040f;
            hemFlare = 0.025f;
            collarHeight = 0.032f;
            collarOpenness = 0.0f;
            break;
        case GarmentFitProfile::Count:
            *this = GarmentFitParameters{};
            break;
    }
    sanitize();
}

void GarmentFitParameters::sanitize() {
    clampFinite(fabricThickness, kThicknessLo, kThicknessHi, 0.0014f);
    clampFinite(skinClearance, kClearanceLo, kClearanceHi, 0.008f);
    clampFinite(chestClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(waistClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(hipClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(shoulderClearance, kClearanceLo, kClearanceHi,
                skinClearance);
    clampFinite(upperArmClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(forearmClearance, kClearanceLo, kClearanceHi,
                skinClearance);
    clampFinite(thighClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(kneeClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(calfClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(hemClearance, kClearanceLo, kClearanceHi, skinClearance);
    clampFinite(easeAllowance, 0.0f, 0.250f, 0.012f);
    clampFinite(volume, kVolumeLo, kVolumeHi, 1.0f);
    clampFinite(sleeveVolume, kVolumeLo, kVolumeHi, 1.0f);
    clampFinite(waistHipAllowance, 0.0f, 0.200f, 0.004f);
    clampFinite(hemFlare, 0.0f, 0.250f, 0.0f);
    clampFinite(hemDrop, -0.100f, 0.500f, 0.0f);
    clampFinite(collarHeight, 0.005f, 0.200f, 0.025f);
    clampFinite(collarOpenness, 0.0f, 1.0f, 0.0f);
}

bool GarmentFitParameters::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    auto finite = [](float v) { return std::isfinite(v); };
    const float values[] = {fabricThickness, skinClearance, chestClearance,
        waistClearance, hipClearance, shoulderClearance, upperArmClearance,
        forearmClearance, thighClearance, kneeClearance, calfClearance,
        hemClearance, easeAllowance, volume, sleeveVolume,
        waistHipAllowance, hemFlare, hemDrop, collarHeight, collarOpenness};
    for (float value : values)
        if (!finite(value)) return fail("fit parameters must be finite");
    if (fabricThickness < kThicknessLo || fabricThickness > kThicknessHi)
        return fail("fabricThickness out of range");
    for (float clearance : {skinClearance, chestClearance, waistClearance,
             hipClearance, shoulderClearance, upperArmClearance,
             forearmClearance, thighClearance, kneeClearance, calfClearance,
             hemClearance}) {
        if (clearance < kClearanceLo || clearance > kClearanceHi)
            return fail("skin clearance out of range");
    }
    if (easeAllowance < 0.0f || easeAllowance > 0.250f)
        return fail("easeAllowance out of range");
    if (volume < kVolumeLo || volume > kVolumeHi ||
        sleeveVolume < kVolumeLo || sleeveVolume > kVolumeHi)
        return fail("volume out of range");
    if (waistHipAllowance < 0.0f || waistHipAllowance > 0.200f)
        return fail("waistHipAllowance out of range");
    if (hemFlare < 0.0f || hemFlare > 0.250f)
        return fail("hemFlare out of range");
    if (hemDrop < -0.100f || hemDrop > 0.500f)
        return fail("hemDrop out of range");
    if (collarHeight < 0.005f || collarHeight > 0.200f)
        return fail("collarHeight out of range");
    if (collarOpenness < 0.0f || collarOpenness > 1.0f)
        return fail("collarOpenness out of range");
    return true;
}

uint64_t GarmentFitParameters::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    for (int i = 0; i < garmentFitParameterCount(); ++i) {
        const float v = garmentFitParameterValue(*this, i);
        hash = fnvMix(hash, &v, sizeof(v));
    }
    return hash;
}

const char* garmentFitParameterKey(int fieldIndex) {
    if (fieldIndex < 0 || fieldIndex >= garmentFitParameterCount())
        return "";
    return kFitParameterKeys[static_cast<size_t>(fieldIndex)];
}

int garmentFitParameterCount() {
    return static_cast<int>(kFitParameterKeys.size());
}

float garmentFitParameterValue(const GarmentFitParameters& fit,
                               int fieldIndex) {
    switch (fieldIndex) {
        case 0: return fit.fabricThickness;
        case 1: return fit.skinClearance;
        case 2: return fit.chestClearance;
        case 3: return fit.waistClearance;
        case 4: return fit.hipClearance;
        case 5: return fit.shoulderClearance;
        case 6: return fit.upperArmClearance;
        case 7: return fit.forearmClearance;
        case 8: return fit.thighClearance;
        case 9: return fit.kneeClearance;
        case 10: return fit.calfClearance;
        case 11: return fit.hemClearance;
        case 12: return fit.easeAllowance;
        case 13: return fit.volume;
        case 14: return fit.sleeveVolume;
        case 15: return fit.waistHipAllowance;
        case 16: return fit.hemFlare;
        case 17: return fit.hemDrop;
        case 18: return fit.collarHeight;
        case 19: return fit.collarOpenness;
        default: return 0.0f;
    }
}

void setGarmentFitParameter(GarmentFitParameters& fit, int fieldIndex,
                            float value) {
    float* target = nullptr;
    switch (fieldIndex) {
        case 0: target = &fit.fabricThickness; break;
        case 1: target = &fit.skinClearance; break;
        case 2: target = &fit.chestClearance; break;
        case 3: target = &fit.waistClearance; break;
        case 4: target = &fit.hipClearance; break;
        case 5: target = &fit.shoulderClearance; break;
        case 6: target = &fit.upperArmClearance; break;
        case 7: target = &fit.forearmClearance; break;
        case 8: target = &fit.thighClearance; break;
        case 9: target = &fit.kneeClearance; break;
        case 10: target = &fit.calfClearance; break;
        case 11: target = &fit.hemClearance; break;
        case 12: target = &fit.easeAllowance; break;
        case 13: target = &fit.volume; break;
        case 14: target = &fit.sleeveVolume; break;
        case 15: target = &fit.waistHipAllowance; break;
        case 16: target = &fit.hemFlare; break;
        case 17: target = &fit.hemDrop; break;
        case 18: target = &fit.collarHeight; break;
        case 19: target = &fit.collarOpenness; break;
        default: return;
    }
    *target = value;
    fit.sanitize();
}

int garmentFitParameterIndex(const char* key) {
    if (!key) return -1;
    for (int i = 0; i < garmentFitParameterCount(); ++i) {
        if (std::strcmp(kFitParameterKeys[static_cast<size_t>(i)], key) == 0)
            return i;
    }
    return -1;
}
