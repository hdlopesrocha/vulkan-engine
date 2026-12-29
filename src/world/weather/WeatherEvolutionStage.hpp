#pragma once

// Classified cloud/weather development stage derived from the continuous
// evolution state (diagnostic/UI/readout; rendering consumes the continuous
// fields so stage changes never cause a visual jump).
enum class WeatherEvolutionStage : int {
    Clear = 0,
    CumulusForming,
    FairCumulus,
    ToweringCumulus,
    Cumulonimbus,
    Thunderstorm,
    Dissipating,
    Overcast,
    Count
};

inline constexpr int kWeatherEvolutionStageCount =
    static_cast<int>(WeatherEvolutionStage::Count);

const char* weatherEvolutionStageName(WeatherEvolutionStage stage);
const char* weatherEvolutionStageDisplayName(WeatherEvolutionStage stage);
