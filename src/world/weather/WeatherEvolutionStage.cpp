#include "src/world/weather/WeatherEvolutionStage.hpp"

const char* weatherEvolutionStageName(WeatherEvolutionStage stage) {
    switch (stage) {
        case WeatherEvolutionStage::Clear: return "clear";
        case WeatherEvolutionStage::CumulusForming: return "cumulus-forming";
        case WeatherEvolutionStage::FairCumulus: return "fair-cumulus";
        case WeatherEvolutionStage::ToweringCumulus: return "towering-cumulus";
        case WeatherEvolutionStage::Cumulonimbus: return "cumulonimbus";
        case WeatherEvolutionStage::Thunderstorm: return "thunderstorm";
        case WeatherEvolutionStage::Dissipating: return "dissipating";
        case WeatherEvolutionStage::Overcast: return "overcast";
        case WeatherEvolutionStage::Count: break;
    }
    return "clear";
}

const char* weatherEvolutionStageDisplayName(WeatherEvolutionStage stage) {
    switch (stage) {
        case WeatherEvolutionStage::Clear: return "Clear";
        case WeatherEvolutionStage::CumulusForming: return "Cumulus Forming";
        case WeatherEvolutionStage::FairCumulus: return "Fair Cumulus";
        case WeatherEvolutionStage::ToweringCumulus: return "Towering Cumulus";
        case WeatherEvolutionStage::Cumulonimbus: return "Cumulonimbus";
        case WeatherEvolutionStage::Thunderstorm: return "Thunderstorm";
        case WeatherEvolutionStage::Dissipating: return "Dissipating";
        case WeatherEvolutionStage::Overcast: return "Overcast";
        case WeatherEvolutionStage::Count: break;
    }
    return "Clear";
}
