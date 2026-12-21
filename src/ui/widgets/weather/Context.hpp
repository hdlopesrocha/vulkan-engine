#pragma once

#include <cstddef>
#include <string>

namespace weather { class WeatherSystem; }
class WeatherDocumentLibrary;
class LightWidget;
class SkyWidget;
class NightWidget;
class StarWidget;
class MoonWidget;
class AuroraWidget;
class CloudWidget;
class AtmosphereWidget;
class AtmosphericSdfWidget;
class WaterWidget;
class WindWidget;
class WindParticlesWidget;

namespace weather_ui {

// Borrowed references to the live weather blocks and the shared panels,
// assembled by WeatherWidget::render() for the tab draw functions.
struct Context {
    weather::WeatherSystem& weather;
    LightWidget& light;
    SkyWidget& sky;
    NightWidget& night;
    StarWidget& stars;
    MoonWidget& moon;
    AuroraWidget& aurora;
    CloudWidget& clouds;
    AtmosphereWidget& atmosphere;
    AtmosphericSdfWidget& atmosphericSdf;
    WaterWidget& water;
    WindWidget& wind;
    WindParticlesWidget& windParticles;
    bool& livePreview;
    const WeatherDocumentLibrary* weatherLibrary = nullptr;
    char* importPath = nullptr;
    size_t importPathSize = 0;
    char* exportId = nullptr;
    size_t exportIdSize = 0;
    char* exportName = nullptr;
    size_t exportNameSize = 0;
    char* exportPath = nullptr;
    size_t exportPathSize = 0;
    std::string* climateStatus = nullptr;
    bool* climateStatusError = nullptr;
};

} // namespace weather_ui
