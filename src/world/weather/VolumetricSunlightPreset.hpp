#pragma once

// Built-in Volumetric Lighting starting points. A preset writes every
// preset-dependent field of VolumetricSunlightSettings; manual edits continue
// from the resulting values. The list order matches the UI combo and the
// headless VULKAN_VOLUMETRIC_PRESET selector.
enum class VolumetricSunlightPreset {
    Disabled = 0,
    SubtleClearAtmosphere,
    BrightSunlight,
    ForestSunbeams,
    IndoorWindowRays,
    MistyMorning,
    DenseFog,
    CinematicGodRays,
    Count
};
