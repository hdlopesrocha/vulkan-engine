#pragma once

// Weather-panel tab content, kept out of WeatherWidget so the window shell is
// only the tab bar and the sub-panels can be edited/tested independently.
namespace weather { class WeatherSystem; }
class LightWidget;
class SkyWidget;
class CloudWidget;
class AtmosphereWidget;
class WaterWidget;
class WindWidget;
class WindParticlesWidget;

namespace weather_ui {

struct Context {
    weather::WeatherSystem& weather;
    LightWidget& light;
    SkyWidget& sky;
    CloudWidget& clouds;
    AtmosphereWidget& atmosphere;
    WaterWidget& water;
    WindWidget& wind;
    WindParticlesWidget& windParticles;
    bool& livePreview;
};

void drawWeatherTab(Context& ctx);
void drawSeasonTab(Context& ctx);
void drawSnowTab(Context& ctx);

// Thin tab wrappers around the shared panels.
void drawLightTab(Context& ctx);
void drawSkyTab(Context& ctx);
void drawStarsTab(Context& ctx);
void drawCloudsTab(Context& ctx);
void drawAtmosphereTab(Context& ctx);
void drawWaterTab(Context& ctx);
void drawWindTab(Context& ctx);
void drawWindParticlesTab(Context& ctx);

} // namespace weather_ui
