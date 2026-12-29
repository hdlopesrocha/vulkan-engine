#pragma once

#include "src/ui/widgets/weather/Context.hpp"

// Weather-panel tab content, kept out of WeatherWidget so the window shell is
// only the tab bar and the sub-panels can be edited/tested independently.
namespace weather_ui {

void drawWeatherTab(Context& ctx);
void drawClimateTab(Context& ctx);
void drawSeasonTab(Context& ctx);
void drawSnowTab(Context& ctx);
void drawDustTab(Context& ctx);
void drawPrecipitationTab(Context& ctx);

// Thin tab wrappers around the shared panels.
void drawLightTab(Context& ctx);
void drawSkyTab(Context& ctx);
void drawNightTab(Context& ctx);
void drawStarTab(Context& ctx);
void drawMoonTab(Context& ctx);
void drawAuroraTab(Context& ctx);
void drawCloudsTab(Context& ctx);
void drawAtmosphereTab(Context& ctx);
void drawAtmosphericSdfTab(Context& ctx);
void drawWaterTab(Context& ctx);
void drawWindTab(Context& ctx);
void drawWindParticlesTab(Context& ctx);
void drawWeatherLabTab(Context& ctx);

} // namespace weather_ui
