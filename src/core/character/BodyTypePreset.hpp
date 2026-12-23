#pragma once

#include <cstdint>

#include <cstddef>

// Body-composition archetype preset applied to fat distribution and muscle
// volume controls. Values are artistic/anatomical approximations, not clinical
// body-fat categories.
enum class BodyTypePreset : uint32_t {
    VeryLean = 0,
    Athletic,
    Muscular,
    Average,
    Overweight,
    Obese,
    NaturallyBroad,
    NaturallyNarrow,
    Count
};

inline constexpr size_t kBodyTypePresetCount =
    static_cast<size_t>(BodyTypePreset::Count);

const char* bodyTypePresetKey(BodyTypePreset preset);
const char* bodyTypePresetDisplayName(BodyTypePreset preset);
bool bodyTypePresetFromKey(const char* key, BodyTypePreset& out);
