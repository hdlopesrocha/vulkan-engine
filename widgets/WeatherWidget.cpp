#include "WeatherWidget.hpp"

#include "LightWidget.hpp"
#include "SkyWidget.hpp"
#include "CloudWidget.hpp"
#include "AtmosphereWidget.hpp"
#include "WaterWidget.hpp"
#include "WindWidget.hpp"
#include "components/ColumnLayout.hpp"
#include "components/ImGuiHelpers.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr float kColWidth = ImGuiComponents::kColumnWidth;

// A button that reads as "selected" while `active` is true. Used for the
// season / time-of-day / weather rows so the current look is obvious without
// opening a combo.
bool ToggleButton(const char* label, bool active) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    const bool pressed = ImGui::Button(label);
    if (active) ImGui::PopStyleColor(2);
    return pressed;
}

} // namespace

WeatherWidget::WeatherWidget(weather::WeatherSystem& weatherSystem,
                             Light& light,
                             SkySettings& sky,
                             CloudSettings& clouds,
                             AtmosphereSettings& atmosphere,
                             WaterRenderer* waterRenderer,
                             std::vector<WaterSettings>* waterParams,
                             VegetationRenderer* vegetationRenderer,
                             Settings* settings)
    : Widget("Weather", u8"\uf185"), weather(weatherSystem) {
    lightWidget = std::make_unique<LightWidget>(&light);
    skyWidget = std::make_unique<SkyWidget>(sky);
    cloudWidget = std::make_unique<CloudWidget>(clouds);
    atmosphereWidget = std::make_unique<AtmosphereWidget>(atmosphere);
    waterWidget = std::make_unique<WaterWidget>(waterRenderer, waterParams);
    windWidget = std::make_unique<WindWidget>(vegetationRenderer, settings);
}

WeatherWidget::~WeatherWidget() = default;

void WeatherWidget::render() {
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &isOpen,
                                                 ImVec2(1360.0f, 760.0f));
    if (!wg.visible()) return;

    if (ImGui::BeginTabBar("##WeatherTabs", ImGuiTabBarFlags_Reorderable)) {
        if (ImGui::BeginTabItem("Weather")) {
            renderWeatherTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Season")) {
            renderSeasonTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Light")) {
            lightWidget->renderContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sky")) {
            skyWidget->renderContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Stars")) {
            skyWidget->renderStarsContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Clouds")) {
            cloudWidget->renderContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Atmosphere")) {
            atmosphereWidget->renderContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Water")) {
            waterWidget->renderContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Wind")) {
            windWidget->renderContent();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

void WeatherWidget::renderWeatherTab() {
    ImGui::TextWrapped(
        "One look drives the whole environment: sun direction/colour/intensity, "
        "day and night sky, the Milky Way and moon, cloud colour/coverage, fog, "
        "water tint and the shared wind field. The other tabs edit the same "
        "values directly for hand tuning.");
    ImGui::Separator();

    bool enabled = weather.enabled();
    if (ImGui::Checkbox("Weather System Enabled", &enabled)) {
        weather.setEnabled(enabled);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Off = the weather system stops writing to the settings blocks.\n"
        "The Light/Sky/Clouds/Atmosphere/Water/Wind tabs keep full manual control.");

    ImGui::Spacing();
    ImGui::TextUnformatted("Season");
    for (int i = 0; i < weather::kSeasonCount; ++i) {
        if (i > 0) ImGui::SameLine();
        if (ToggleButton(weather::kSeasonNames[i],
                         static_cast<int>(weather.season()) == i)) {
            weather.setSeason(static_cast<weather::Season>(i));
        }
    }

    ImGui::TextUnformatted("Time of Day");
    for (int i = 0; i < weather::kTimeOfDayCount; ++i) {
        if (i > 0) ImGui::SameLine();
        if (ToggleButton(weather::kTimeOfDayNames[i],
                         static_cast<int>(weather.timeOfDay()) == i)) {
            weather.setTimeOfDay(static_cast<weather::TimeOfDay>(i));
        }
    }

    ImGui::TextUnformatted("Weather");
    for (int i = 0; i < weather::kPresetCount; ++i) {
        if (i > 0) ImGui::SameLine();
        if (ToggleButton(weather::kPresetNames[i],
                         static_cast<int>(weather.preset()) == i)) {
            weather.setPreset(static_cast<weather::Preset>(i));
        }
    }

    ImGui::Spacing();
    ImGui::Separator();

    float transition = weather.transitionSeconds();
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::SliderFloat("Transition", &transition, 0.0f, 10.0f, "%.1f s")) {
        weather.setTransitionSeconds(transition);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Blend time for a season/time/weather change. 0 = instant.");
    if (weather.transitioning()) {
        ImGui::SameLine();
        ImGui::ProgressBar(weather.transitionProgress(), ImVec2(180.0f, 0.0f));
    }

    if (ImGui::Button("Re-apply Look")) weather.apply();
    ImGuiHelpers::SetTooltipIfHovered(
        "Recompute the selected Season + Weather + Time of Day and blend from\n"
        "the CURRENT scene values (picks up manual tab edits as the start).");
    ImGui::SameLine();
    if (ImGui::Button("Apply Immediately")) weather.applyImmediately();

    ImGui::Separator();
    const weather::State target = weather.computeTarget();
    ImGui::Text("Active: %s / %s / %s",
                weather::kSeasonNames[static_cast<int>(weather.season())],
                weather::kPresetNames[static_cast<int>(weather.preset())],
                weather::kTimeOfDayNames[static_cast<int>(weather.timeOfDay())]);
    ImGui::Text("Sun: elevation %.0f°, colour (%.2f, %.2f, %.2f), intensity %.2f",
                target.sunElevationDeg, target.sunColor.r, target.sunColor.g,
                target.sunColor.b, target.sunIntensity);
    ImGui::Text("Clouds: %.0f%% / %.0f%% / %.0f%% coverage, tint (%.2f, %.2f, %.2f), exposure %.2f",
                target.lowCoverage * 100.0f, target.midCoverage * 100.0f,
                target.highCoverage * 100.0f, target.cloudTint.r, target.cloudTint.g,
                target.cloudTint.b, target.cloudExposure);
    ImGui::Text("Air: fog %.2e/m, scattering %.2fx, wind peak %.1f m/s",
                target.fogDensity, target.scatteringScale, target.windAmplitude);
    ImGui::TextDisabled(
        "Season owns the colour identity; Time of Day positions/tints the sun; "
        "Weather modulates cloud/fog/wind. Edit the bases in the Season tab.");
}

void WeatherWidget::renderSeasonTab() {
    int seasonIndex = static_cast<int>(weather.season());
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::Combo("Season", &seasonIndex, weather::kSeasonNames,
                     weather::kSeasonCount)) {
        weather.setSeason(static_cast<weather::Season>(seasonIndex));
    }
    ImGui::SameLine();
    ImGui::Checkbox("Live Preview", &livePreview);
    ImGuiHelpers::SetTooltipIfHovered(
        "Apply palette edits to the scene immediately.\n"
        "Off = tweak values, then press Apply Now.");
    ImGui::SameLine();
    if (ImGui::Button("Apply Now")) weather.applyImmediately();
    ImGui::SameLine();
    if (ImGui::Button("Reset Season")) weather.resetSeason(weather.season());

    ImGui::TextDisabled(
        "Base values for %s. Time of Day adds warmth/sun tint and Weather "
        "modulates clouds, fog, water and wind on top.",
        weather::kSeasonNames[static_cast<int>(weather.season())]);
    ImGui::Separator();

    weather::State& s = weather.activeSeasonState();
    bool edited = false;

    auto colorField = [&](const char* label, glm::vec3& value, const char* tip = nullptr) {
        edited |= ImGuiComponents::ColorEdit3Field(label, &value.x, tip);
    };
    auto floatField = [&](const char* label, float* value, float min, float max,
                          const char* format, const char* tip = nullptr) {
        edited |= ImGuiComponents::SliderFloatField(label, value, min, max, format, tip);
    };
    auto boolField = [&](const char* label, bool* value, const char* tip = nullptr) {
        edited |= ImGuiComponents::CheckboxField(label, value, tip);
    };

    std::vector<ImGuiComponents::ColumnSection> sections;
    sections.reserve(9);

    // 0: Sun
    sections.emplace_back([&]() {
        ImGui::Text("Sun");
        ImGuiComponents::ColSeparator();
        colorField("Sun Color", s.sunColor,
                   "Base direct-light colour. Time of Day tints this warm at\n"
                   "dawn/sunset and cold at night.");
        floatField("Sun Intensity", &s.sunIntensity, 0.0f, 4.0f, "%.2f",
                   "Direct-light strength. Also scales the sky sun disc.");
        ImGui::TextDisabled("Direction: Weather tab -> Time of Day,");
        ImGui::TextDisabled("or the Light tab.");
    });

    // 1: Day sky
    sections.emplace_back([&]() {
        ImGui::Text("Day Sky");
        ImGuiComponents::ColSeparator();
        colorField("Horizon", s.skyHorizon,
                   "Day gradient at the horizon (the haze band).");
        colorField("Zenith", s.skyZenith,
                   "Day gradient straight up.");
        floatField("Warmth", &s.skyWarmth, 0.0f, 1.0f, "%.2f",
                   "How strongly a low sun reddens the horizon.");
        floatField("Exponent", &s.skyExponent, 0.1f, 5.0f, "%.2f",
                   "Gradient falloff between horizon and zenith.");
        floatField("Sun Flare", &s.sunFlare, 0.0f, 2.0f, "%.2f",
                   "Sun disc/glow strength.");
    });

    // 2: Night sky
    sections.emplace_back([&]() {
        ImGui::Text("Night Sky");
        ImGuiComponents::ColSeparator();
        colorField("Night Horizon", s.nightHorizon);
        colorField("Night Zenith", s.nightZenith);
        floatField("Night Intensity", &s.nightIntensity, 0.0f, 1.0f, "%.2f");
        floatField("Star Intensity", &s.starIntensity, 0.0f, 2.0f, "%.2f",
                   "Procedural star field, also gated by the day factor.");
    });

    // 3: Milky Way
    sections.emplace_back([&]() {
        ImGui::Text("Milky Way");
        ImGuiComponents::ColSeparator();
        boolField("Star Map", &s.starMapEnabled,
                  "Use the real equirectangular all-sky photo instead of the\n"
                  "procedural star lattice.");
        floatField("Star Map Intensity", &s.starMapIntensity, 0.0f, 4.0f, "%.2f",
                   "Radiance multiplier on the photo.");
        floatField("Galactic Tilt", &s.starMapTiltDeg, -90.0f, 90.0f, "%.1f deg",
                   "Inclination of the galactic plane (real mid-latitude: 62.6°).");
        floatField("Star Map Yaw", &s.starMapYawDeg, 0.0f, 360.0f, "%.1f deg",
                   "Spin of the celestial sphere around the zenith.");
    });

    // 4: Moon
    sections.emplace_back([&]() {
        ImGui::Text("Moon");
        ImGuiComponents::ColSeparator();
        boolField("Moon Enabled", &s.moonEnabled);
        floatField("Moon Azimuth", &s.moonAzimuthDeg, 0.0f, 360.0f, "%.1f deg");
        floatField("Moon Elevation", &s.moonElevationDeg, -10.0f, 90.0f, "%.1f deg");
        floatField("Moon Diameter", &s.moonAngularDiameterDeg, 0.1f, 2.0f, "%.2f deg");
        floatField("Moon Brightness", &s.moonBrightness, 0.0f, 4.0f, "%.2f");
        floatField("Moon Earthshine", &s.moonEarthshine, 0.0f, 0.2f, "%.3f");
        colorField("Moon Tint", s.moonTint,
                   "Surface albedo tint of the lit lunar disc.");
    });

    // 5: Clouds
    sections.emplace_back([&]() {
        ImGui::Text("Clouds");
        ImGuiComponents::ColSeparator();
        colorField("Cloud Tint", s.cloudTint,
                   "Final cloud radiance multiplier: warm white, storm grey or\n"
                   "cold blue. The Weather tab modulates this per preset.");
        floatField("Exposure", &s.cloudExposure, 0.1f, 3.0f, "%.2f");
        floatField("Density Scale", &s.cloudDensityScale, 0.0f, 3.0f, "%.2f");
        floatField("Low Coverage", &s.lowCoverage, 0.0f, 1.0f, "%.2f");
        floatField("Mid Coverage", &s.midCoverage, 0.0f, 1.0f, "%.2f");
        floatField("High Coverage", &s.highCoverage, 0.0f, 1.0f, "%.2f");
        floatField("Low Density", &s.lowDensity, 0.0f, 3.0f, "%.2f");
        floatField("Mid Density", &s.midDensity, 0.0f, 3.0f, "%.2f");
        floatField("High Density", &s.highDensity, 0.0f, 3.0f, "%.2f");
        floatField("Shadow Strength", &s.cloudShadowStrength, 0.0f, 1.0f, "%.2f");
        floatField("Silver Lining", &s.cloudSilverLining, 0.0f, 2.0f, "%.2f");
        floatField("Ambient Boost", &s.cloudAmbientBoost, 0.0f, 1.0f, "%.2f");
        floatField("Forward g", &s.cloudSunForwardG, -0.9f, 0.9f, "%.2f");
    });

    // 6: Fog / scattering
    sections.emplace_back([&]() {
        ImGui::Text("Fog & Scattering");
        ImGuiComponents::ColSeparator();
        colorField("Fog Color", s.fogColor,
                   "Ambient fog tint; keep it near the horizon colour.");
        float logDensity = std::log10(std::max(s.fogDensity, 1.0e-7f));
        ImGuiComponents::FieldLabel("Density", "Extinction at the reference altitude (1/m).");
        ImGui::SetNextItemWidth(kColWidth);
        if (ImGui::SliderFloat("##Season Fog Density", &logDensity, -7.0f, -1.0f, "1e%.1f/m")) {
            s.fogDensity = std::pow(10.0f, logDensity);
            edited = true;
        }
        float logDistance = std::log10(std::max(s.fogDistanceDensity, 1.0e-8f));
        ImGuiComponents::FieldLabel("Distance Density", "Altitude-independent haze (1/m).");
        ImGui::SetNextItemWidth(kColWidth);
        if (ImGui::SliderFloat("##Season Fog Distance", &logDistance, -8.0f, -3.0f, "1e%.1f/m")) {
            s.fogDistanceDensity = std::pow(10.0f, logDistance);
            edited = true;
        }
        floatField("Scattering", &s.scatteringScale, 0.0f, 8.0f, "%.2fx");
        floatField("Sun Scattering", &s.sunScattering, 0.0f, 6.0f, "%.2f");
        floatField("Ambient Tint", &s.ambientTinting, 0.0f, 1.0f, "%.2f");
    });

    // 7: Water
    sections.emplace_back([&]() {
        ImGui::Text("Water");
        ImGuiComponents::ColSeparator();
        edited |= ImGuiComponents::SliderFloat3Field("Water Tint", &s.waterTint.x,
            0.0f, 2.0f, "%.2f",
            "Multiplies every layer's authored water colour (1 = unchanged).\n"
            "Preserves green/mirror demo layers while the whole sea cools\n"
            "or warms. Per-layer colours are in the Water tab.");
        edited |= ImGuiComponents::SliderFloat3Field("Caustic Tint", &s.causticTint.x,
            0.0f, 2.0f, "%.2f",
            "Multiplies each layer's authored caustic colour.");
        floatField("Reflection Scale", &s.waterReflectionScale, 0.0f, 2.0f, "%.2f",
                   "Multiplier on each layer's authored reflection strength.");
        ImGui::TextDisabled("Per-layer editing stays in the Water tab.");
    });

    // 8: Wind
    sections.emplace_back([&]() {
        ImGui::Text("Wind");
        ImGuiComponents::ColSeparator();
        floatField("Peak Speed", &s.windAmplitude, 0.0f, 50.0f, "%.1f m/s",
                   "Peak speed of the shared fBm field (vegetation/clouds/water).");
        floatField("Evolution", &s.windSpeed, 0.0f, 10.0f, "%.2f",
                   "Temporal evolution multiplier of the shared field.");
        ImGui::TextDisabled("The full field is in the Wind tab.");
    });

    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {
        190.0f, 290.0f, 230.0f, 250.0f, 300.0f,
        620.0f, 430.0f, 210.0f, 190.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    if (edited && livePreview && weather.enabled()) {
        weather.notifySeasonEdited();
    }
}
