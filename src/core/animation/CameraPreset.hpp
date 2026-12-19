#pragma once

enum class CameraPreset {
    CinematicFlythrough = 0,
    Orbit,
    SlowDolly,
    LandscapeReveal,
    ForestFlight,
    SunriseSunset,
    CloseUp,
    WideEstablishingShot,
    Count
};

inline const char* cameraPresetName(CameraPreset preset) {
    switch (preset) {
        case CameraPreset::CinematicFlythrough: return "Cinematic Flythrough";
        case CameraPreset::Orbit: return "Orbit";
        case CameraPreset::SlowDolly: return "Slow Dolly";
        case CameraPreset::LandscapeReveal: return "Landscape Reveal";
        case CameraPreset::ForestFlight: return "Forest Flight";
        case CameraPreset::SunriseSunset: return "Sunrise/Sunset";
        case CameraPreset::CloseUp: return "Close-up";
        case CameraPreset::WideEstablishingShot: return "Wide Establishing Shot";
        case CameraPreset::Count: break;
    }
    return "Preset";
}
