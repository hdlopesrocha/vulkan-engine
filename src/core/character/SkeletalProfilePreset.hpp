#pragma once

#include <cstddef>
#include <cstdint>

// Adult human skeletal morphology preset. Custom is the backward-compatible
// neutral baseline; Male and Female load population-based reference
// anthropometric values into the editable SkeletalMorphology fields.
enum class SkeletalProfilePreset : uint32_t {
    Custom = 0,
    Male,
    Female,
    Count
};

inline constexpr size_t kSkeletalProfilePresetCount =
    static_cast<size_t>(SkeletalProfilePreset::Count);

const char* skeletalProfilePresetKey(SkeletalProfilePreset preset);
const char* skeletalProfilePresetDisplayName(SkeletalProfilePreset preset);
bool skeletalProfilePresetFromKey(const char* key,
                                  SkeletalProfilePreset& out);
float skeletalProfileReferenceStatureMeters(SkeletalProfilePreset preset);
