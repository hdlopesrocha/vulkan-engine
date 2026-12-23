#pragma once

#include <cstdint>
#include <string_view>

// Analytic wave-spectrum shaping model. Legacy is the original single-sine
// Gerstner train; the other models redistribute explicit band energies with a
// standard spectrum envelope (no FFT is used).
enum class WaterWaveSpectrumModel : uint32_t {
    Legacy = 0,
    PiersonMoskowitz = 1,
    Jonswap = 2,
    Phillips = 3,
};

inline constexpr const char* kWaterWaveSpectrumModelNames[] = {
    "Legacy",
    "Pierson-Moskowitz",
    "JONSWAP",
    "Phillips",
};

inline constexpr uint32_t kWaterWaveSpectrumModelCount = 4u;

inline const char* waterWaveSpectrumModelName(WaterWaveSpectrumModel model) {
    const uint32_t index = static_cast<uint32_t>(model);
    return index < kWaterWaveSpectrumModelCount
        ? kWaterWaveSpectrumModelNames[index]
        : kWaterWaveSpectrumModelNames[0];
}

inline WaterWaveSpectrumModel waterWaveSpectrumModelFromInt(int value) {
    if (value <= 0 || value >= static_cast<int>(kWaterWaveSpectrumModelCount))
        return WaterWaveSpectrumModel::Legacy;
    return static_cast<WaterWaveSpectrumModel>(value);
}

inline WaterWaveSpectrumModel waterWaveSpectrumModelFromName(
    std::string_view value) {
    if (value == "1" || value == "pierson-moskowitz" ||
        value == "pierson_moskowitz" || value == "pm")
        return WaterWaveSpectrumModel::PiersonMoskowitz;
    if (value == "2" || value == "jonswap")
        return WaterWaveSpectrumModel::Jonswap;
    if (value == "3" || value == "phillips")
        return WaterWaveSpectrumModel::Phillips;
    return WaterWaveSpectrumModel::Legacy;
}
