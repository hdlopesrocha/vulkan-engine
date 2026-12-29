#pragma once

#include <string>

// Cloud morphology archetypes selectable per altitude tier. The numeric value
// is mirrored into SkyUniform::*Morphology.x and decoded in Clouds.glsl.
// Entries can be appended without changing earlier values; the shader treats
// unknown/out-of-range values as Cumulus.
enum class CloudMorphologyProfile : int {
    Cumulus = 0,
    ToweringCumulus = 1,
    Cumulonimbus = 2,
    Stratocumulus = 3,
    Stratus = 4,
    Cirrus = 5,
    Count
};

inline constexpr int kCloudMorphologyProfileCount =
    static_cast<int>(CloudMorphologyProfile::Count);

// Display names, parallel to CloudMorphologyProfile. Null-terminated strings,
// count = kCloudMorphologyProfileCount.
extern const char* const kCloudMorphologyProfileNames[kCloudMorphologyProfileCount];

// Stable lowercase slug ("cumulus", "towering-cumulus", "cumulonimbus",
// "stratocumulus", "stratus", "cirrus") for scene/config serialization.
const char* cloudMorphologyProfileSlug(CloudMorphologyProfile profile);
const char* cloudMorphologyProfileDisplayName(CloudMorphologyProfile profile);

// Case-insensitive parser accepting display names, slugs, optional spaces or
// underscores, and numeric ids "0".."5". Returns false and leaves `out`
// untouched when unrecognised.
bool cloudMorphologyProfileFromString(const std::string& text,
                                      CloudMorphologyProfile& out);
