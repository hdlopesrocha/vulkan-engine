#include "src/world/weather/WeatherScenario.hpp"

#include <cctype>

const char* const kWeatherScenarioNames[kWeatherScenarioCount] = {
    "Clear Conditions",
    "Fair Weather Cumulus",
    "Overcast",
    "Incoming Cold Front",
    "Warm and Humid",
    "Developing Thunderstorms",
    "Mature Thunderstorm",
    "Widespread Rain",
    "Clearing After Rain",
};

const char* weatherScenarioName(WeatherScenario scenario) {
    const int i = static_cast<int>(scenario);
    if (i < 0 || i >= kWeatherScenarioCount) return "clear";
    static const char* const names[kWeatherScenarioCount] = {
        "clear", "fair-cumulus", "overcast", "incoming-cold-front",
        "warm-humid", "developing-thunderstorms", "mature-thunderstorm",
        "widespread-rain", "clearing-after-rain"};
    return names[i];
}

const char* weatherScenarioDisplayName(WeatherScenario scenario) {
    const int i = static_cast<int>(scenario);
    if (i < 0 || i >= kWeatherScenarioCount) return "Clear Conditions";
    return kWeatherScenarioNames[i];
}

bool weatherScenarioFromString(const std::string& text,
                               WeatherScenario& out) {
    std::string key;
    for (unsigned char c : text) {
        if (c == ' ' || c == '_' || c == '-' || c == '\t') continue;
        key.push_back(static_cast<char>(std::tolower(c)));
    }
    if (key == "clear" || key == "clearconditions" || key == "clearsky" ||
        key == "0") {
        out = WeatherScenario::ClearConditions; return true;
    }
    if (key == "faircumulus" || key == "fairweathercumulus" ||
        key == "fair" || key == "scatteredcumulus" || key == "1") {
        out = WeatherScenario::FairWeatherCumulus; return true;
    }
    if (key == "overcast" || key == "cloudy" || key == "2") {
        out = WeatherScenario::Overcast; return true;
    }
    if (key == "incomingcoldfront" || key == "coldfront" || key == "front" ||
        key == "3") {
        out = WeatherScenario::IncomingColdFront; return true;
    }
    if (key == "warmhumid" || key == "warmandhumid" || key == "warm" ||
        key == "4") {
        out = WeatherScenario::WarmAndHumid; return true;
    }
    if (key == "developingthunderstorms" || key == "developingstorm" ||
        key == "developing" || key == "5") {
        out = WeatherScenario::DevelopingThunderstorms; return true;
    }
    if (key == "maturethunderstorm" || key == "maturestorm" ||
        key == "thunderstorm" || key == "6") {
        out = WeatherScenario::MatureThunderstorm; return true;
    }
    if (key == "widespreadrain" || key == "rain" || key == "7") {
        out = WeatherScenario::WidespreadRain; return true;
    }
    if (key == "clearingafterrain" || key == "clearing" || key == "8") {
        out = WeatherScenario::ClearingAfterRain; return true;
    }
    return false;
}

void applyWeatherScenario(WeatherScenario scenario,
                          WeatherEvolutionSettings& settings) {
    // Preserve simulation timing/seed/mode selection except where scenarios
    // explicitly turn evolution on (Natural mode) for immediate observation.
    const float timeScale = settings.timeScale;
    const float fixedStep = settings.fixedStepSeconds;
    const int maxSubSteps = settings.maxSubSteps;
    const uint64_t seed = settings.seed;
    const bool autoPrecip = settings.autoPrecipitation;

    settings = WeatherEvolutionSettings{};
    settings.timeScale = timeScale > 0.0f ? timeScale : 1.0f;
    settings.fixedStepSeconds = fixedStep;
    settings.maxSubSteps = maxSubSteps;
    settings.seed = seed;
    settings.autoPrecipitation = autoPrecip;
    settings.mode = WeatherEvolutionMode::Natural;

    switch (scenario) {
        case WeatherScenario::ClearConditions:
            settings.humidity = 0.22f;
            settings.temperatureOffsetC = 0.0f;
            settings.pressureOffsetHpa = 4.0f;
            settings.stability = 0.85f;
            settings.verticalMotion = -0.10f;
            settings.convectiveActivity = 0.12f;
            settings.cloudFormationRate = 0.55f;
            settings.cloudGrowthRate = 0.55f;
            settings.cloudDissipationRate = 1.50f;
            settings.precipitationPotential = 0.04f;
            settings.stormDevelopment = 0.04f;
            settings.windShear = 0.25f;
            settings.frontEnabled = false;
            settings.stormEnabled = false;
            break;
        case WeatherScenario::FairWeatherCumulus:
            settings.humidity = 0.54f;
            settings.temperatureOffsetC = 1.0f;
            settings.pressureOffsetHpa = 1.0f;
            settings.stability = 0.56f;
            settings.verticalMotion = 0.06f;
            settings.convectiveActivity = 0.46f;
            settings.cloudFormationRate = 1.0f;
            settings.cloudGrowthRate = 1.0f;
            settings.cloudDissipationRate = 0.85f;
            settings.precipitationPotential = 0.14f;
            settings.stormDevelopment = 0.16f;
            settings.windShear = 0.40f;
            settings.frontEnabled = false;
            settings.stormEnabled = true;
            settings.stormInitialStrength = 0.0f;
            break;
        case WeatherScenario::Overcast:
            settings.humidity = 0.86f;
            settings.temperatureOffsetC = -1.0f;
            settings.pressureOffsetHpa = -2.0f;
            settings.stability = 0.78f;
            settings.verticalMotion = 0.0f;
            settings.convectiveActivity = 0.22f;
            settings.cloudFormationRate = 1.25f;
            settings.cloudGrowthRate = 0.75f;
            settings.cloudDissipationRate = 0.55f;
            settings.precipitationPotential = 0.26f;
            settings.stormDevelopment = 0.08f;
            settings.windShear = 0.30f;
            settings.frontEnabled = false;
            settings.stormEnabled = false;
            break;
        case WeatherScenario::IncomingColdFront:
            settings.humidity = 0.62f;
            settings.temperatureOffsetC = -2.0f;
            settings.pressureOffsetHpa = -3.0f;
            settings.stability = 0.42f;
            settings.verticalMotion = 0.14f;
            settings.convectiveActivity = 0.58f;
            settings.cloudFormationRate = 1.15f;
            settings.cloudGrowthRate = 1.10f;
            settings.cloudDissipationRate = 0.85f;
            settings.precipitationPotential = 0.48f;
            settings.stormDevelopment = 0.36f;
            settings.windShear = 0.78f;
            settings.frontEnabled = true;
            settings.frontDirectionDeg = 0.0f;
            settings.frontSpeedKmh = 35.0f;
            settings.frontWidthKm = 95.0f;
            settings.frontStrength = 0.95f;
            settings.frontInitialPositionKm = -160.0f;
            settings.stormEnabled = true;
            settings.stormInitialStrength = 0.0f;
            break;
        case WeatherScenario::WarmAndHumid:
            settings.humidity = 0.82f;
            settings.temperatureOffsetC = 6.0f;
            settings.pressureOffsetHpa = -1.0f;
            settings.stability = 0.34f;
            settings.verticalMotion = 0.18f;
            settings.convectiveActivity = 0.70f;
            settings.cloudFormationRate = 1.35f;
            settings.cloudGrowthRate = 1.30f;
            settings.cloudDissipationRate = 0.55f;
            settings.precipitationPotential = 0.55f;
            settings.stormDevelopment = 0.50f;
            settings.windShear = 0.50f;
            settings.frontEnabled = false;
            settings.stormEnabled = true;
            settings.stormInitialStrength = 0.0f;
            break;
        case WeatherScenario::DevelopingThunderstorms:
            settings.humidity = 0.80f;
            settings.temperatureOffsetC = 4.0f;
            settings.pressureOffsetHpa = -6.0f;
            settings.stability = 0.20f;
            settings.verticalMotion = 0.42f;
            settings.convectiveActivity = 0.92f;
            settings.cloudFormationRate = 1.35f;
            settings.cloudGrowthRate = 1.50f;
            settings.cloudDissipationRate = 0.40f;
            settings.precipitationPotential = 0.78f;
            settings.stormDevelopment = 0.82f;
            settings.windShear = 0.90f;
            settings.frontEnabled = false;
            settings.stormEnabled = true;
            settings.stormInitialStrength = 0.05f;
            settings.stormRadiusKm = 140.0f;
            break;
        case WeatherScenario::MatureThunderstorm:
            settings.humidity = 0.90f;
            settings.temperatureOffsetC = 2.0f;
            settings.pressureOffsetHpa = -10.0f;
            settings.stability = 0.10f;
            settings.verticalMotion = 0.68f;
            settings.convectiveActivity = 1.0f;
            settings.cloudFormationRate = 1.5f;
            settings.cloudGrowthRate = 1.6f;
            settings.cloudDissipationRate = 0.30f;
            settings.precipitationPotential = 1.0f;
            settings.stormDevelopment = 1.0f;
            settings.windShear = 1.10f;
            settings.frontEnabled = false;
            settings.stormEnabled = true;
            settings.stormInitialStrength = 0.88f;
            settings.stormRadiusKm = 165.0f;
            break;
        case WeatherScenario::WidespreadRain:
            settings.humidity = 0.90f;
            settings.temperatureOffsetC = -1.0f;
            settings.pressureOffsetHpa = -5.0f;
            settings.stability = 0.55f;
            settings.verticalMotion = 0.12f;
            settings.convectiveActivity = 0.52f;
            settings.cloudFormationRate = 1.30f;
            settings.cloudGrowthRate = 1.0f;
            settings.cloudDissipationRate = 0.50f;
            settings.precipitationPotential = 0.90f;
            settings.stormDevelopment = 0.35f;
            settings.windShear = 0.50f;
            settings.frontEnabled = true;
            settings.frontDirectionDeg = 90.0f;
            settings.frontSpeedKmh = 12.0f;
            settings.frontWidthKm = 520.0f;
            settings.frontStrength = 0.80f;
            settings.frontInitialPositionKm = 0.0f;
            settings.stormEnabled = true;
            settings.stormInitialStrength = 0.25f;
            settings.stormRadiusKm = 300.0f;
            break;
        case WeatherScenario::ClearingAfterRain:
            settings.humidity = 0.58f;
            settings.temperatureOffsetC = 0.0f;
            settings.pressureOffsetHpa = 3.0f;
            settings.stability = 0.66f;
            settings.verticalMotion = -0.16f;
            settings.convectiveActivity = 0.22f;
            settings.cloudFormationRate = 0.60f;
            settings.cloudGrowthRate = 0.50f;
            settings.cloudDissipationRate = 1.55f;
            settings.precipitationPotential = 0.10f;
            settings.stormDevelopment = 0.06f;
            settings.windShear = 0.30f;
            settings.frontEnabled = false;
            settings.stormEnabled = false;
            break;
        case WeatherScenario::Count:
            break;
    }
    settings.sanitize();
}
