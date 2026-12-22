#include "src/ui/widgets/weather/WeatherTabs.hpp"
#include "src/ui/widgets/weather/Context.hpp"

#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/PrecipitationKind.hpp"
#include "src/world/weather/PrecipitationSettings.hpp"
#include "src/world/weather/SurfaceWaterSettings.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/ui/widgets/components/FilePicker.hpp"
#include "src/world/weather/document/WeatherDocumentLibrary.hpp"
#include "src/world/weather/document/WeatherDocument.hpp"
#include "src/ui/widgets/weather/components/LightWidget.hpp"
#include "src/ui/widgets/weather/components/SkyWidget.hpp"
#include "src/ui/widgets/weather/components/NightWidget.hpp"
#include "src/ui/widgets/weather/components/StarWidget.hpp"
#include "src/ui/widgets/weather/components/MoonWidget.hpp"
#include "src/ui/widgets/weather/components/AuroraWidget.hpp"
#include "src/ui/widgets/weather/components/CloudWidget.hpp"
#include "src/ui/widgets/weather/components/AtmosphereWidget.hpp"
#include "src/ui/widgets/weather/components/AtmosphericSdfWidget.hpp"
#include "src/ui/widgets/weather/components/WaterWidget.hpp"
#include "src/ui/widgets/weather/components/WindWidget.hpp"
#include "src/ui/widgets/weather/components/WindParticlesWidget.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr float kColWidth = ImGuiComponents::kColumnWidth;

const char* kAtmosphericSdfTypeNames[] = {
    "Sphere", "Box", "Capsule", "Octahedron", "Pyramid", "Torus", "Cone",
    "Cylinder", "Tapered Cylinder", "Tapered Capsule", "SVG Extrusion",
    "Tetrahedron", "Prism"
};
constexpr int kAtmosphericSdfTypeCount = 13;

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

float apparentMoonDiameterDeg(const MoonSettings& moon) {
    const float phase = glm::radians(moon.orbitPhaseDeg);
    const float minDistance = kMoonRadiusKm * 1.01f;
    const float meanDistance = std::max(moon.distanceKm, minDistance);
    const float variation = std::max(moon.distanceVariationKm, 0.0f);
    const float distance = std::max(meanDistance - variation * std::cos(phase),
                                    minDistance);
    return glm::degrees(2.0f * std::asin(kMoonRadiusKm / distance));
}

} // namespace

namespace weather_ui {

void drawWeatherTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    ImGui::TextWrapped(
        "One look drives the whole environment: sun direction/colour/intensity, "
        "day and night sky, the Milky Way, moon and aurora, cloud colour/coverage, "
        "fog, water tint, the shared wind field, the dynamic ground snow and the "
        "procedural dust volume. The other tabs edit the same values directly "
        "for hand tuning.");
    ImGui::Separator();

    bool enabled = weather.enabled();
    if (ImGui::Checkbox("Weather System Enabled", &enabled)) {
        weather.setEnabled(enabled);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Off = the weather system stops writing to the settings blocks.\n"
        "The Light/Sky/Clouds/Atmosphere/Atmospheric SDF/Water/Wind/Snow/Dust tabs keep full manual control.");

    if (weather.hasWeatherProfile()) {
        const WeatherClimateSnapshot& climate = weather.climateSnapshot();
        ImGui::Text("Climate: %s  Phase: %s  %04d-%02d-%02d %05.2fh  Day Duration %.1f min/day  Speed %.2fx",
                    weather.weatherDocument()->metadata.name.c_str(),
                    climate.phaseName.c_str(), climate.year, climate.month,
                    climate.day, climate.hour, weather.dayDurationMinutes(),
                    weather.simulationSpeed());
        ImGui::Text("Temperature %.1f C  Humidity %.0f%%  Wind %.1f m/s  Precip %.2f  Cloud %.0f%%  %s",
                    climate.temperatureC, climate.relativeHumidity * 100.0f,
                    climate.windSpeedMps, climate.precipitationIntensity,
                    climate.cloudCoverage * 100.0f,
                    climate.solar.daylightPhase);
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Season");
    for (int i = 0; i < weather::kSeasonCount; ++i) {
        if (i > 0) ImGui::SameLine();
        if (ToggleButton(weather::kSeasonNames[i],
                         static_cast<int>(weather.season()) == i)) {
            weather.setSeason(static_cast<weather::Season>(i));
        }
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Season Slide");
    float seasonSlide = weather.seasonScroll();
    ImGui::SetNextItemWidth(360.0f);
    if (ImGui::SliderFloat("##SeasonSlide", &seasonSlide, 0.0f,
                           static_cast<float>(weather::kSeasonCount), "%.2f",
                           ImGuiSliderFlags_AlwaysClamp)) {
        weather.setSeasonScroll(seasonSlide);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Drag or use the mouse wheel over this slider to blend continuously\n"
        "between the four season peaks. The Season buttons above snap back to\n"
        "an exact peak; Time of Day and Weather stay independent.");
    ImGui::TextDisabled(
        "0 Spring  -  1 Summer  -  2 Autumn  -  3 Winter  -  4 Spring");
    {
        const float scroll = weather.seasonScroll();
        int first = static_cast<int>(std::floor(scroll));
        if (first >= weather::kSeasonCount) first = weather::kSeasonCount - 1;
        const int second = (first + 1) % weather::kSeasonCount;
        const float blend = scroll - static_cast<float>(first);
        if (blend < 0.01f) {
            ImGui::TextDisabled("Blend: %s peak",
                                weather::kSeasonNames[first]);
        } else {
            ImGui::TextDisabled("Blend: %s -> %s (%.0f%%)",
                                weather::kSeasonNames[first],
                                weather::kSeasonNames[second],
                                blend * 100.0f);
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
    ImGui::Text("Snow: %s, amount %.2f, air %.1f°C, depth %.2f m, temp jitter %.1f°C",
                target.snow.enabled ? "on" : "off", target.snow.amount,
                target.snow.temperatureC, target.snow.maxHeight,
                target.snow.temperatureJitterC);
    ImGui::Text("Dust: %s, density %.2f, height %.0f m, coverage %.2f",
                target.dust.enabled ? "on" : "off", target.dust.density,
                target.dust.height, target.dust.coverage);
    ImGui::Text("Night: intensity %.2f, horizon (%.2f, %.2f, %.2f)",
                target.night.intensity, target.night.horizon.r,
                target.night.horizon.g, target.night.horizon.b);
    ImGui::Text("Stars: intensity %.2f, real map %s (%.2fx)",
                target.stars.intensity, target.stars.mapEnabled ? "on" : "off",
                target.stars.mapIntensity);
    const MoonSettings& liveMoon = ctx.moon.settings();
    ImGui::Text("Moon: %.0f km, %.3f° physical, illusion max %.2fx, orbit %s",
                target.moon.distanceKm,
                apparentMoonDiameterDeg(liveMoon),
                liveMoon.illusionEnabled ? liveMoon.illusionMaxMagnification : 1.0f,
                target.moon.autoOrbit ? "on" : "off");
    ImGui::Text("Moonlight: %s, intensity %.2fx, phase curve %s, shadows %s",
                liveMoon.moonlightEnabled ? "on" : "off",
                liveMoon.moonlightIntensity,
                liveMoon.moonlightPhaseIntensity ? "radiometric" : "linear",
                liveMoon.moonlightShadows ? "on" : "off");
    ImGui::Text("Aurora: %s, type %s, intensity %.2f, iterations %d",
                target.aurora.enabled ? "enabled" : "disabled",
                kAuroraTypeNames[std::clamp(static_cast<int>(target.aurora.type),
                                            0, kAuroraTypeCount - 1)],
                target.aurora.intensity, target.aurora.iterations);
    if (target.aurora.enabled && target.sunElevationDeg > 0.0f) {
        ImGui::TextDisabled(
            "  Aurora is night-only: select Night below (or lower the sun in "
            "the Lights tab) to see it.");
    }
    {
        const AtmosphericSdfSettings& sdf = ctx.atmosphericSdf.currentSettings();
        const int sdfType = std::clamp(sdf.sdfType, 0,
                                       kAtmosphericSdfTypeCount - 1);
        ImGui::Text("Atmospheric SDF: %s, type %s, %s brush %d, spacing %.0f m, opacity %.2f",
                    sdf.enabled ? "enabled" : "disabled",
                    kAtmosphericSdfTypeNames[sdfType],
                    sdf.surfaceMode == AtmosphericSdfSurfaceMode::Water
                        ? "water" : "solid",
                    sdf.brushIndex, sdf.spacing, sdf.opacity);
    }
    ImGui::TextDisabled(
        "Season owns the colour identity; Time of Day positions/tints the sun; "
        "Weather modulates cloud/fog/wind/snow/dust. Edit the bases in the Season, "
        "Snow and Dust tabs, the night/stars/moon/aurora in their own tabs.");
    ImGui::TextDisabled(
        "Atmospheric SDF is an independent live post-process layer: it is not "
        "blended by Season/Weather or stored in WeatherSystem State; edit it "
        "in the Atmospheric SDF tab.");
}

void drawClimateTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    const WeatherClimateSnapshot& snap = weather.climateSnapshot();
    const WeatherDocument* document = weather.weatherDocument();

    ImGui::TextWrapped(
        "Scene climate profile and deterministic simulation clock. The "
        "profile controls monthly/daily climatology, seasonal phases, weather "
        "and aurora scheduling and the visual environment palettes. Day "
        "duration is scene-owned and independent from simulation speed.");
    ImGui::Separator();

    if (!document) {
        ImGui::TextDisabled("No .vkweather profile is attached to this scene.");
    } else {
        ImGui::Text("Climate: %s (%s)", document->metadata.name.c_str(),
                    document->metadata.id.c_str());
        for (const std::string& code : document->metadata.classificationCodes)
            ImGui::SameLine(), ImGui::TextDisabled("[%s]", code.c_str());
        ImGui::TextWrapped("%s", document->metadata.description.c_str());
        std::string regions;
        for (size_t i = 0; i < document->metadata.regions.size(); ++i) {
            if (i) regions += ", ";
            regions += document->metadata.regions[i];
        }
        ImGui::TextDisabled("Regions: %s", regions.c_str());
        ImGui::Text("Phase: %s (%s)   Month: %d   Weather: %s",
                    snap.phaseName.c_str(), snap.phaseType.c_str(),
                    snap.month,
                    weather::kPresetNames[std::clamp(
                        static_cast<int>(snap.preset), 0,
                        weather::kPresetCount - 1)]);
        ImGui::Text("Date: %04d-%02d-%02d   Time: %02d:%02d   Day %05.2f",
                    snap.year, snap.month, snap.day,
                    static_cast<int>(snap.hour),
                    static_cast<int>((snap.hour - std::floor(snap.hour)) * 60.0f),
                    snap.dayOfYear + 1.0);
        ImGui::Text("Temp %.1f C (%.1f..%.1f)  Humidity %.0f%%  Wind %.1f m/s (gust %.1f) dir %.0f",
                    snap.temperatureC, snap.minTemperatureC, snap.maxTemperatureC,
                    snap.relativeHumidity * 100.0f, snap.windSpeedMps,
                    snap.windGustMps, snap.windDirectionDeg);
        ImGui::Text("Cloud %.0f%%  Precip %.2f mm/h (rain %.2f snow %.2f)  Visibility %.1f km",
                    snap.cloudCoverage * 100.0f, snap.precipitationMmPerHour,
                    snap.rainIntensity, snap.snowIntensity, snap.visibilityKm);
        ImGui::Text("Daylight: %s  Sun %.1f deg el / %.0f deg az  Day %.2f h",
                    snap.solar.daylightPhase, snap.solar.sunElevationDeg,
                    snap.solar.sunAzimuthDeg, snap.solar.daylightHours);
        if (snap.solar.polarDay)
            ImGui::TextDisabled("Polar day: no sunset");
        else if (snap.solar.polarNight)
            ImGui::TextDisabled("Polar night: no sunrise");
        else
            ImGui::Text("Sunrise %02d:%02d  Sunset %02d:%02d  Until event %.0f min",
                        static_cast<int>(snap.solar.sunriseHour),
                        static_cast<int>((snap.solar.sunriseHour -
                                          std::floor(snap.solar.sunriseHour)) * 60.0f),
                        static_cast<int>(snap.solar.sunsetHour),
                        static_cast<int>((snap.solar.sunsetHour -
                                          std::floor(snap.solar.sunsetHour)) * 60.0f),
                        snap.solar.isDay ? snap.solar.timeUntilSunsetMinutes
                                         : snap.solar.timeUntilSunriseMinutes);
        if (!snap.activeWeatherEvent.empty())
            ImGui::Text("Event: %s (%.0f%%, %.0f min remaining)",
                        snap.activeWeatherEvent.c_str(),
                        snap.weatherEventIntensity * 100.0f,
                        snap.eventRemainingSeconds / 60.0);
        ImGui::Text("Aurora: suitability %.2f  activity %.2f  visibility %.2f  intensity %.2f  probability %.2f  %s",
                    snap.auroraSuitability, snap.auroraGeomagneticActivity,
                    snap.auroraVisibility, snap.auroraIntensity,
                    snap.auroraProbability,
                    snap.auroraEventActive ? "EVENT" : "idle");
    }

    ImGui::SeparatorText("Climate Profile Library");
    if (ctx.weatherLibrary && !ctx.weatherLibrary->empty()) {
        const WeatherDocument* current = document;
        const char* preview = current ? current->metadata.name.c_str() : "<none>";
        ImGui::SetNextItemWidth(360.0f);
        if (ImGui::BeginCombo("Installed Profile", preview)) {
            for (size_t i = 0; i < ctx.weatherLibrary->documents().size(); ++i) {
                const WeatherDocument& candidate = ctx.weatherLibrary->documents()[i];
                const bool selected = current && current->metadata.id == candidate.metadata.id;
                if (ImGui::Selectable((candidate.metadata.name + " (" +
                                       candidate.metadata.id + ")").c_str(), selected)) {
                    WeatherProfileReference ref = weather.weatherProfileReference();
                    const SettingsDocument settings = SettingsDocument::loadActive();
                    const std::string* filename = ctx.weatherLibrary->filenameFor(&candidate);
                    ref.path = settings.documentPath(
                        SettingsDocumentKind::Weather,
                        filename ? *filename : candidate.metadata.id +
                            settingsDocumentKindExtension(SettingsDocumentKind::Weather));
                    ref.profileId = candidate.metadata.id;
                    ref.enabled = true;
                    std::string error;
                    if (weather.applyWeatherProfile(candidate, ref,
                            weather.weatherSimulation().config(), false, &error)) {
                        weather.setWeatherProfilePath(ref.path);
                        if (ctx.climateStatus) {
                            *ctx.climateStatus = "Selected climate: " + candidate.metadata.name;
                            if (ctx.climateStatusError) *ctx.climateStatusError = false;
                        }
                    } else if (ctx.climateStatus) {
                        *ctx.climateStatus = "Climate selection failed: " + error;
                        if (ctx.climateStatusError) *ctx.climateStatusError = true;
                    }
                }
            }
            ImGui::EndCombo();
        }
    } else {
        ImGui::TextDisabled("Weather document library not loaded.");
    }

    ImGui::SeparatorText("Simulation Clock");
    float duration = weather.dayDurationMinutes();
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::DragFloat("Day Duration", &duration, 0.25f,
                         WeatherSimulationConfig::kMinDayDurationMinutes,
                         WeatherSimulationConfig::kMaxDayDurationMinutes,
                         "%.1f min/day")) {
        weather.setDayDurationMinutes(duration);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(default 24 min/day; 24 simulated hours)");
    float speed = weather.simulationSpeed();
    ImGui::SetNextItemWidth(180.0f);
    if (ImGui::DragFloat("Simulation Speed", &speed, 0.05f, 0.0f, 100.0f,
                         "%.2fx")) {
        weather.setSimulationSpeed(speed);
    }
    int simYear = snap.year, simMonth = snap.month, simDay = snap.day;
    ImGui::SetNextItemWidth(100.0f);
    ImGui::InputInt("Year", &simYear);
    ImGui::SameLine(); ImGui::SetNextItemWidth(70.0f);
    ImGui::InputInt("Month", &simMonth);
    ImGui::SameLine(); ImGui::SetNextItemWidth(70.0f);
    ImGui::InputInt("Day", &simDay);
    ImGui::SameLine();
    if (ImGui::Button("Set Date")) weather.setSimulatedDate(simYear, simMonth, simDay);
    float simHour = static_cast<float>(snap.hour);
    ImGui::SetNextItemWidth(140.0f);
    if (ImGui::DragFloat("Time (hours)", &simHour, 0.05f, 0.0f, 23.99f, "%.2f")) {
        // Applied on release/change; continuous update keeps the clock usable.
        weather.setSimulatedTime(simHour);
    }
    if (weather.simulationPaused()) {
        if (ImGui::Button("Resume")) weather.resumeSimulation();
    } else {
        if (ImGui::Button("Pause")) weather.pauseSimulation();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset")) weather.resetSimulation();
    bool autoAdvance = weather.autoAdvance();
    if (ImGui::Checkbox("Auto Advance", &autoAdvance)) weather.setAutoAdvance(autoAdvance);
    ImGui::SameLine();
    bool autoWeather = weather.autoWeather();
    if (ImGui::Checkbox("Automatic Weather", &autoWeather)) weather.setAutoWeather(autoWeather);
    ImGui::SameLine();
    bool autoAstro = weather.autoAstronomy();
    if (ImGui::Checkbox("Automatic Day/Night", &autoAstro)) weather.setAutoAstronomy(autoAstro);
    ImGui::TextDisabled("Status: %s  base %.1f min/day  speed %.2fx  elapsed %.1f sim h",
                        weather.simulationPaused() ? "PAUSED" : "running",
                        weather.dayDurationMinutes(), weather.simulationSpeed(),
                        weather.simulatedSeconds() / 3600.0);

    ImGui::SeparatorText("Manual Overrides");
    int manualPresetIndex = static_cast<int>(weather.weatherSimulation().manualPreset());
    if (ImGui::Combo("Manual Weather Preset", &manualPresetIndex,
                     weather::kPresetNames, weather::kPresetCount)) {
        weather.setPreset(static_cast<weather::Preset>(manualPresetIndex));
    }
    if (ImGui::Button("Use Manual Weather")) weather.setManualWeatherOverride(true);
    ImGui::SameLine();
    if (ImGui::Button("Return to Automatic Weather"))
        weather.returnToAutomaticWeather();
    ImGui::SameLine();
    bool manualAurora = weather.manualAuroraOverride();
    if (ImGui::Checkbox("Manual Aurora Override", &manualAurora))
        weather.setManualAuroraOverride(manualAurora);

    if (ctx.importPath && ctx.exportPath && ctx.exportId && ctx.exportName &&
        ctx.climateStatus) {
        static FilePicker importPicker("Import Weather Profile",
            settingsDocumentKindExtension(SettingsDocumentKind::Weather));
        static FilePicker exportPicker("Export Weather Profile",
            settingsDocumentKindExtension(SettingsDocumentKind::Weather));
        ImGui::SeparatorText("Import / Export Weather Profile");
        ImGuiComponents::InputTextField("Import Path", ctx.importPath,
                                        ctx.importPathSize);
        ImGui::SameLine();
        if (ImGui::Button("Browse Import...")) {
            importPicker.open(ctx.importPath, false, "Mode: Import Weather Profile");
        }
        ImGui::SameLine();
        if (ImGui::Button("Import Profile")) {
            WeatherDocument imported;
            std::string error;
            if (!imported.loadFromFile(ctx.importPath, &error)) {
                *ctx.climateStatus = "Import failed: " + error;
                if (ctx.climateStatusError) *ctx.climateStatusError = true;
            } else {
                WeatherProfileReference ref;
                ref.path = ctx.importPath;
                ref.profileId = imported.metadata.id;
                ref.enabled = true;
                ref.autoAdvance = true;
                if (weather.applyWeatherProfile(imported, ref,
                        weather.weatherSimulation().config(), false, &error)) {
                    weather.setWeatherProfilePath(ctx.importPath);
                    *ctx.climateStatus = "Imported profile: " + imported.metadata.id;
                    if (ctx.climateStatusError) *ctx.climateStatusError = false;
                } else {
                    *ctx.climateStatus = "Import apply failed: " + error;
                    if (ctx.climateStatusError) *ctx.climateStatusError = true;
                }
            }
        }
        ImGuiComponents::InputTextField("New Profile ID", ctx.exportId, ctx.exportIdSize);
        ImGuiComponents::InputTextField("New Profile Name", ctx.exportName, ctx.exportNameSize);
        ImGuiComponents::InputTextField("Export Path", ctx.exportPath, ctx.exportPathSize);
        ImGui::SameLine();
        if (ImGui::Button("Browse Export...")) {
            exportPicker.open(ctx.exportPath, true, "Mode: Export Weather Profile");
        }
        {
            std::filesystem::path chosen;
            if (importPicker.render(chosen)) {
                const std::string text = chosen.generic_string();
                std::snprintf(ctx.importPath, ctx.importPathSize, "%s", text.c_str());
            }
            if (exportPicker.render(chosen)) {
                const std::string text = chosen.generic_string();
                std::snprintf(ctx.exportPath, ctx.exportPathSize, "%s", text.c_str());
            }
        }
        if (ImGui::Button("Export Current Climate")) {
            bool builtInTarget = false;
            if (ctx.weatherLibrary) {
                const std::filesystem::path target(ctx.exportPath);
                builtInTarget = ctx.weatherLibrary->findByFilename(
                                    target.filename().string()) != nullptr;
            }
            if (builtInTarget) {
                *ctx.climateStatus =
                    "Refusing to overwrite a built-in weather profile; choose a new path";
                if (ctx.climateStatusError) *ctx.climateStatusError = true;
            } else {
                WeatherDocument exported;
                std::string error;
                if (!weather.exportCurrentAsWeatherDocument(
                        ctx.exportId, ctx.exportName, exported)) {
                    *ctx.climateStatus = "Export failed: current weather document invalid";
                    if (ctx.climateStatusError) *ctx.climateStatusError = true;
                } else if (!exported.saveToFile(ctx.exportPath, &error)) {
                    *ctx.climateStatus = "Export failed: " + error;
                    if (ctx.climateStatusError) *ctx.climateStatusError = true;
                } else {
                    *ctx.climateStatus = "Exported " + exported.metadata.id +
                                         " to " + ctx.exportPath;
                    if (ctx.climateStatusError) *ctx.climateStatusError = false;
                }
            }
        }
        if (ctx.climateStatusError)
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                               ctx.climateStatus->c_str());
        else
            ImGui::TextDisabled("%s", ctx.climateStatus->c_str());
    }
}

void drawSeasonTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    int seasonIndex = static_cast<int>(weather.season());
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::Combo("Season", &seasonIndex, weather::kSeasonNames,
                     weather::kSeasonCount)) {
        weather.setSeason(static_cast<weather::Season>(seasonIndex));
    }
    ImGui::SameLine();
    ImGui::Checkbox("Live Preview", &ctx.livePreview);
    ImGuiHelpers::SetTooltipIfHovered(
        "Apply palette edits to the scene immediately.\n"
        "Off = tweak values, then press Apply Now.");
    ImGui::SameLine();
    if (ImGui::Button("Apply Now")) weather.applyImmediately();
    ImGui::SameLine();
    if (ImGui::Button("Reset Season")) weather.resetSeason(weather.season());

    ImGui::TextDisabled(
        "Base values for %s. Time of Day adds warmth/sun tint and Weather "
        "modulates clouds, fog, water, wind, snow, dust and aurora on top.",
        weather::kSeasonNames[static_cast<int>(weather.season())]);
    ImGui::Separator();

    weather::State& s = weather.activeSeasonState();
    bool edited = false;

    auto colorField = [&](const char* label, glm::vec3& value, const char* tip = nullptr) {
        edited |= ImGuiComponents::ColorEdit3Field(label, &value.x, tip);
    };
    auto floatField = [&](const char* label, float* value, float min, float max,
                          const char* format, const char* tip = nullptr,
                          ImGuiSliderFlags flags = 0) {
        edited |= ImGuiComponents::SliderFloatField(label, value, min, max, format,
                                                    tip, flags);
    };
    auto boolField = [&](const char* label, bool* value, const char* tip = nullptr) {
        edited |= ImGuiComponents::CheckboxField(label, value, tip);
    };

    std::vector<ColumnSection> sections;
    sections.reserve(11);

    // 0: Sun
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Sun");
        ImGuiComponents::ColSeparator();
        colorField("Sun Color", s.sunColor,
                   "Base direct-light colour. Time of Day tints this warm at\n"
                   "dawn/sunset and cold at night.");
        floatField("Sun Intensity", &s.sunIntensity, 0.0f, 4.0f, "%.2f",
                   "Direct-light strength. Also scales the sky sun disc.");
        ImGui::TextDisabled("Direction: Weather tab -> Time of Day,");
        ImGui::TextDisabled("or the Lights tab.");
    });

    // 1: Day sky
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Day Sky");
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
        ImGuiHelpers::SectionTitle("Night Sky");
        ImGuiComponents::ColSeparator();
        colorField("Night Horizon", s.night.horizon);
        colorField("Night Zenith", s.night.zenith);
        floatField("Night Intensity", &s.night.intensity, 0.0f, 1.0f, "%.2f");
        floatField("Star Intensity", &s.stars.intensity, 0.0f, 2.0f, "%.2f",
                   "Procedural star field, also gated by the day factor.");
    });

    // 3: Milky Way
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Milky Way");
        ImGuiComponents::ColSeparator();
        boolField("Star Map", &s.stars.mapEnabled,
                  "Use the real equirectangular all-sky photo instead of the\n"
                  "procedural star lattice.");
        floatField("Star Map Intensity", &s.stars.mapIntensity, 0.0f, 4.0f, "%.2f",
                   "Radiance multiplier on the photo.");
        floatField("Galactic Tilt", &s.stars.mapTiltDeg, -90.0f, 90.0f, "%.1f deg",
                   "Inclination of the galactic plane (real mid-latitude: 62.6°).");
        floatField("Star Map Yaw", &s.stars.mapYawDeg, 0.0f, 360.0f, "%.1f deg",
                   "Spin of the celestial sphere around the zenith.");
    });

    // 4: Moon
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Moon");
        ImGuiComponents::ColSeparator();
        boolField("Moon Enabled", &s.moon.enabled);
        floatField("Moon Azimuth", &s.moon.azimuthDeg, 0.0f, 360.0f, "%.1f deg",
                   "Base position. The live orbit phase is added on top.");
        floatField("Moon Elevation", &s.moon.elevationDeg, -10.0f, 90.0f, "%.1f deg",
                   "Base position; the orbit inclination wobbles it.");
        floatField("Distance", &s.moon.distanceKm, 350000.0f, 450000.0f, "%.0f km",
                   "Real mean distance 384400 km -> ~0.52° apparent diameter.\n"
                   "Apparent size is derived from the lunar radius / distance.");
        floatField("Distance Variation", &s.moon.distanceVariationKm, 0.0f,
                   30000.0f, "%.0f km",
                   "Orbital eccentricity: the moon is larger at perigee.\n"
                   "Real perigee/apogee span is ~42000 km.");
        boolField("Auto Orbit", &s.moon.autoOrbit,
                  "Advance the live orbital phase with the real sidereal month\n"
                  "(scaled by Orbit Speed). The phase itself is on the Moon tab.");
        floatField("Orbit Speed", &s.moon.orbitSpeed, 0.0f, 1000.0f, "%.2fx",
                   "Time multiplier on the 27.32-day sidereal month.\n"
                   "1 = real time; raise it to watch the moon move.");
        floatField("Orbit Inclination", &s.moon.orbitInclinationDeg, 0.0f, 20.0f,
                   "%.2f deg",
                   "Vertical wobble of the orbit; the real lunar inclination is 5.145°.");
        floatField("Moon Brightness", &s.moon.brightness, 0.0f, 4.0f, "%.2f");
        floatField("Moon Earthshine", &s.moon.earthshine, 0.0f, 0.2f, "%.3f");
        colorField("Moon Tint", s.moon.tint,
                   "Surface albedo tint of the lit lunar disc.");
    });

    // 5: Aurora
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Aurora");
        ImGuiComponents::ColSeparator();
        boolField("Aurora Enabled", &s.aurora.enabled,
                  "Master toggle for the aurora ribbons in this palette.");
        int auroraType = std::clamp(static_cast<int>(s.aurora.type), 0,
                                    kAuroraTypeCount - 1);
        if (ImGui::Combo("Aurora Type", &auroraType, kAuroraTypeNames,
                         kAuroraTypeCount)) {
            s.aurora.type = static_cast<AuroraType>(auroraType);
            edited = true;
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Aurora pattern: IFS Fractal, Ridged Noise, Plasma Curtain,\n"
            "Plasma Vortex or Vertical Volumetric.");
        floatField("Aurora Intensity", &s.aurora.intensity, 0.0f, 3.0f, "%.2f",
                   "Overall ribbon radiance multiplier.");
        floatField("Aurora Speed", &s.aurora.speed, 0.0f, 5.0f, "%.2f",
                   "Temporal evolution rate of the curtain folds.");
        floatField("Aurora Coverage", &s.aurora.coverage, 0.0f, 1.0f, "%.2f",
                   "Fraction of the sky the ribbon field fills.");
        floatField("Aurora Height", &s.aurora.height, 0.05f, 1.0f, "%.2f",
                   "Vertical extent of the ribbons above the horizon.");
        floatField("Aurora Twist", &s.aurora.twist, 0.0f, 4.0f, "%.2f",
                   "Strength of the twist term folded into the affine transforms.");
        floatField("Aurora Glow", &s.aurora.glow, 0.0f, 1.0f, "%.2f",
                   "Soft halo around each ribbon.");
        edited |= ImGuiComponents::SliderIntField(
            "IFS Iterations", &s.aurora.iterations, 8, 48, "%d",
            "Chaos-game folding iterations (clamped 8..48).");
        s.aurora.iterations = std::clamp(s.aurora.iterations, 8, 48);
        colorField("Aurora Color Low", s.aurora.colorLow,
                   "Ribbon colour near the low/horizon end.");
        colorField("Aurora Color High", s.aurora.colorHigh,
                   "Ribbon colour near the high/zenith end.");
        if (s.aurora.enabled && ctx.weather.computeTarget().sunElevationDeg > 0.0f) {
            ImGui::TextDisabled(
                "Aurora is night-only: select Night in the Weather tab to see it.");
        }
        ImGui::TextDisabled("The immediate live editor is the Aurora tab.");
    });

    // 6: Clouds
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Clouds");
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

    // 7: Fog / scattering
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Fog & Scattering");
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

    // 8: Water
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Water");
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

    // 9: Wind
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Wind");
        ImGuiComponents::ColSeparator();
        floatField("Peak Speed", &s.windAmplitude, 0.0f, 50.0f, "%.1f m/s",
                   "Peak speed of the shared fBm field (src/world/vegetation/clouds/water).");
        floatField("Evolution", &s.windSpeed, 0.0f, 10.0f, "%.2f",
                   "Temporal evolution multiplier of the shared field.");
        ImGui::TextDisabled("The full field is in the Wind tab.");
        ImGui::TextDisabled("Ground snow is in the Snow tab.");
    });

    // 10: Foliage
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Foliage");
        ImGuiComponents::ColSeparator();
        colorField("Foliage Tint", s.foliageTint,
                   "Season colour for grass blades, grass-kind materials and\n"
                   "tree foliage. It replaces the albedo hue while keeping\n"
                   "the texture's luminance detail.");
        floatField("Tint Strength", &s.foliageTintStrength, 0.0f, 1.0f, "%.2f",
                   "0 = authored vegetation colour, 1 = full seasonal colour.");
        ImGui::TextDisabled("Tree trunks and rocks keep their own colour.");
    });

    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {
        190.0f, 290.0f, 230.0f, 360.0f, 300.0f,
        420.0f, 620.0f, 430.0f, 210.0f, 210.0f, 150.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    if (edited && ctx.livePreview && weather.enabled()) {
        weather.notifySeasonEdited();
    }
}

void drawSnowTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    weather::State& s = weather.activeSeasonState();
    weather::SnowSettings& snow = s.snow;
    bool edited = false;

    ImGui::TextWrapped(
        "Dynamic snow is a procedural SDF layer on top of the rendered "
        "surface, never a texture in the octree. Air temperature falls with "
        "altitude; snow appears around 0°C, is complete below the freeze "
        "point, and is gone above the melt point. A noise field makes the "
        "snow line organic, the surface normal keeps steep faces bare, and "
        "the height offset is what the raymarch/shadow field sees.");
    ImGui::Separator();

    int seasonIndex = static_cast<int>(weather.season());
    ImGui::SetNextItemWidth(200.0f);
    if (ImGui::Combo("Season", &seasonIndex, weather::kSeasonNames,
                     weather::kSeasonCount)) {
        weather.setSeason(static_cast<weather::Season>(seasonIndex));
    }
    ImGui::SameLine();
    ImGui::Checkbox("Live Preview", &ctx.livePreview);
    ImGui::SameLine();
    if (ImGui::Button("Apply Now")) weather.applyImmediately();
    ImGui::TextDisabled(
        "Editing the %s snow palette. Weather presets multiply the amount "
        "and shift the temperature (Snow forces the layer on).",
        weather::kSeasonNames[static_cast<int>(weather.season())]);
    ImGui::Separator();

    auto floatField = [&](const char* label, float* value, float min, float max,
                          const char* format, const char* tip = nullptr,
                          ImGuiSliderFlags flags = 0) {
        edited |= ImGuiComponents::SliderFloatField(label, value, min, max, format,
                                                    tip, flags);
    };
    auto boolField = [&](const char* label, bool* value, const char* tip = nullptr) {
        edited |= ImGuiComponents::CheckboxField(label, value, tip);
    };

    std::vector<ColumnSection> sections;
    sections.reserve(4);

    // 0: Coverage / temperature
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Coverage & Temperature");
        ImGuiComponents::ColSeparator();
        boolField("Snow Enabled", &snow.enabled,
                  "Master gate for the dynamic snow field.");
        floatField("Amount", &snow.amount, 0.0f, 2.0f, "%.2f",
                   "Accumulation multiplier: coverage and SDF depth.");
        floatField("Air Temperature", &snow.temperatureC, -40.0f, 40.0f, "%.1f °C",
                   "Air temperature at the reference altitude.\n"
                   "Around 0°C the organic snow line appears.");
        floatField("Lapse Rate", &snow.lapseRateCPerKm, 0.0f, 12.0f, "%.2f °C/km",
                   "Temperature drop with altitude (real troposphere ~6.5°C/km).");
        floatField("Reference Altitude", &snow.referenceAltitude, -500.0f, 6000.0f,
                   "%.0f m", "World height where Air Temperature applies.");
        floatField("Melt Temp", &snow.meltTempC, -10.0f, 10.0f, "%.1f °C",
                   "No snow at or above this temperature.");
        floatField("Freeze Temp", &snow.freezeTempC, -20.0f, 0.0f, "%.1f °C",
                   "Complete temperature coverage at or below this point.");
        floatField("Temp Jitter", &snow.temperatureJitterC, 0.0f, 10.0f, "%.1f °C",
                   "Organic temperature variation; makes the snow line wavy.");
    });

    // 1: Shape / slope / SDF height
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Shape & SDF Height");
        ImGuiComponents::ColSeparator();
        floatField("Max Height", &snow.maxHeight, 0.0f, 10.0f, "%.2f m",
                   "Maximum outward SDF offset of the snow surface.");
        floatField("Slope Start", &snow.slopeStart, 0.0f, 1.0f, "%.2f",
                   "cos(angle) where snow begins to stick. 0.55 ≈ 57°.");
        floatField("Slope Full", &snow.slopeFull, 0.0f, 1.0f, "%.2f",
                   "cos(angle) for full snow cover. 0.78 ≈ 39°.");
        floatField("Noise Scale", &snow.noiseScale, 0.0002f, 0.2f, "%.5f 1/m",
                   "Organic feature scale. 0.008 ≈ 125 m; smaller = larger\n"
                   "snow patches. Also sets the SDF march feature band.",
                   ImGuiSliderFlags_Logarithmic);
        ImGui::TextDisabled("Snow height is folded into the SDF as");
        ImGui::TextDisabled("F = terrain - snowHeight(normal), so it has");
        ImGui::TextDisabled("real depth, shadows and occlusion.");
    });

    // 2: Appearance
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Appearance");
        ImGuiComponents::ColSeparator();
        edited |= ImGuiComponents::ColorEdit3Field(
            "Snow Color", &snow.color.x,
            "Albedo of the snow surface. Slightly blue-white reads as colder.");
        floatField("Roughness", &snow.roughness, 0.0f, 1.0f, "%.2f",
                   "Snow roughness; high values remove sharp highlights.");
        ImGui::TextDisabled("The base material tints through as coverage");
        ImGui::TextDisabled("drops, so patch edges stay organic.");
    });

    // 3: Live preview at altitude
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Altitude Preview");
        ImGuiComponents::ColSeparator();
        ImGui::TextDisabled("Temperature at this altitude:");
        const float altitudes[4] = {0.0f, 1000.0f, 2000.0f, 3000.0f};
        for (int i = 0; i < 4; ++i) {
            const float t = snow.temperatureC -
                snow.lapseRateCPerKm * (altitudes[i] - snow.referenceAltitude) * 0.001f;
            ImGui::Text("  %4.0f m: %6.1f °C", altitudes[i], t);
        }
        ImGui::TextDisabled("Snow line moves as the season air");
        ImGui::TextDisabled("temperature or the lapse rate changes.");
    });

    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {440.0f, 300.0f, 180.0f, 180.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    if (edited && ctx.livePreview && weather.enabled()) {
        weather.notifySeasonEdited();
    }
}

void drawDustTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    weather::State& s = weather.activeSeasonState();
    weather::DustSettings& dust = s.dust;
    bool edited = false;

    ImGui::TextWrapped(
        "Dust is a procedural post-process volume: 3D noise, FBM, turbulence "
        "and animated domain warping, never particles. Density and streak "
        "motion are driven by the current shared wind velocity and host wind "
        "drift, and the volume is composited before the atmosphere.");
    ImGui::Separator();

    int seasonIndex = static_cast<int>(weather.season());
    ImGui::SetNextItemWidth(200.0f);
    if (ImGui::Combo("Season", &seasonIndex, weather::kSeasonNames,
                     weather::kSeasonCount)) {
        weather.setSeason(static_cast<weather::Season>(seasonIndex));
    }
    ImGui::SameLine();
    ImGui::Checkbox("Live Preview", &ctx.livePreview);
    ImGui::SameLine();
    if (ImGui::Button("Apply Now")) weather.applyImmediately();
    ImGui::TextDisabled(
        "Editing the %s dust palette. Weather presets and transitions blend "
        "this block (Storm and Fog enable dust).",
        weather::kSeasonNames[static_cast<int>(weather.season())]);
    ImGui::Separator();

    auto floatField = [&](const char* label, float* value, float min, float max,
                          const char* format, const char* tip = nullptr,
                          ImGuiSliderFlags flags = 0) {
        edited |= ImGuiComponents::SliderFloatField(label, value, min, max, format,
                                                    tip, flags);
    };
    auto intField = [&](const char* label, int* value, int min, int max,
                        const char* format, const char* tip = nullptr) {
        edited |= ImGuiComponents::SliderIntField(label, value, min, max, format, tip);
    };
    auto boolField = [&](const char* label, bool* value, const char* tip = nullptr) {
        edited |= ImGuiComponents::CheckboxField(label, value, tip);
    };

    std::vector<ColumnSection> sections;
    sections.reserve(4);

    // 0: Density / appearance
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Density & Appearance");
        ImGuiComponents::ColSeparator();
        boolField("Dust Enabled", &dust.enabled,
                  "Master gate for the procedural dust volume. Off by default;\n"
                  "the Storm and Fog weather presets enable it.");
        floatField("Density", &dust.density, 0.0f, 2.0f, "%.2f",
                   "Overall dust optical density (0 = clear, 2 = thick).");
        floatField("Coverage", &dust.coverage, 0.0f, 1.0f, "%.2f",
                   "Fraction of the layer volume filled by dust; lower values\n"
                   "leave thinner wisps and clear gaps.");
        floatField("Brightness", &dust.brightness, 0.0f, 3.0f, "%.2f",
                   "Radiance multiplier on the dust colour.");
        edited |= ImGuiComponents::ColorEdit3Field(
            "Dust Color", &dust.color.x,
            "Scattered colour of the dust volume. Warm ochre reads as sand or\n"
            "road dust; grey reads as haze or smoke.");
    });

    // 1: Layer / heights
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Layer & Heights");
        ImGuiComponents::ColSeparator();
        floatField("Base Height", &dust.baseHeight, -500.0f, 5000.0f, "%.0f m",
                   "World Y of the ground reference the dust layer rests on.");
        floatField("Height", &dust.height, 1.0f, 500.0f, "%.0f m",
                   "Thickness of the ground-hugging dust layer. Dust fades out\n"
                   "toward the top of this band.");
        ImGui::TextDisabled("Dust hugs the base height and thins with");
        ImGui::TextDisabled("altitude across the layer thickness.");
    });

    // 2: Noise / motion
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Noise & Motion");
        ImGuiComponents::ColSeparator();
        floatField("Noise Scale", &dust.noiseScale, 0.0005f, 0.2f, "%.5f 1/m",
                   "Feature scale of the 3D noise. Smaller = larger, softer\n"
                   "dust banks; larger = fine striations and wisps.",
                   ImGuiSliderFlags_Logarithmic);
        intField("Octaves", &dust.octaves, 1, 6, "%d",
                 "FBM octave count (1 = smooth base noise, 6 = fine detail).");
        floatField("Turbulence", &dust.turbulence, 0.0f, 1.0f, "%.2f",
                   "Strength of the turbulence term folded into the FBM field.");
        floatField("Domain Warp", &dust.domainWarp, 0.0f, 4.0f, "%.2f",
                   "Animated domain-warping offset applied to the noise\n"
                   "coordinates; bends streaks into swirling dust.");
        floatField("Speed", &dust.speed, 0.0f, 5.0f, "%.2f",
                   "Temporal evolution rate of the noise and domain warping.");
        floatField("Wind Response", &dust.windResponse, 0.0f, 4.0f, "%.2f",
                   "How strongly the shared wind velocity and host wind drift\n"
                   "advect the dust streaks (0 = static volume).");
    });

    // 3: Quality
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Quality");
        ImGuiComponents::ColSeparator();
        intField("Steps", &dust.steps, 8, 64, "%d",
                 "Raymarch step count through the dust volume (8..64).\n"
                 "Higher = smoother volume and finer shadows, more GPU cost.");
        floatField("Max Distance", &dust.maxDistance, 10.0f, 2000.0f, "%.0f m",
                   "Maximum distance from the camera the dust volume is\n"
                   "raymarched to.");
        ImGui::TextDisabled("Procedural 3D noise + FBM + turbulence,");
        ImGui::TextDisabled("animated with domain warping; no particles.");
    });

    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {360.0f, 220.0f, 560.0f, 240.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    // Defensive clamps: hand-typed values or old scene bundles cannot push the
    // volume into degenerate ranges.
    dust.density = std::max(dust.density, 0.0f);
    dust.coverage = std::clamp(dust.coverage, 0.0f, 1.0f);
    dust.height = std::max(dust.height, 0.1f);
    dust.noiseScale = std::max(dust.noiseScale, 1.0e-5f);
    dust.octaves = std::clamp(dust.octaves, 1, 6);
    dust.turbulence = std::clamp(dust.turbulence, 0.0f, 1.0f);
    dust.domainWarp = std::clamp(dust.domainWarp, 0.0f, 4.0f);
    dust.windResponse = std::clamp(dust.windResponse, 0.0f, 4.0f);
    dust.speed = std::clamp(dust.speed, 0.0f, 5.0f);
    dust.steps = std::clamp(dust.steps, 8, 64);
    dust.maxDistance = std::max(dust.maxDistance, 1.0f);
    dust.brightness = std::max(dust.brightness, 0.0f);
    dust.color = glm::max(dust.color, glm::vec3(0.0f));

    if (edited && ctx.livePreview && weather.enabled()) {
        weather.notifySeasonEdited();
    }
}

void drawLightTab(Context& ctx) { ctx.light.renderContent(); }
void drawSkyTab(Context& ctx) { ctx.sky.renderContent(); }
void drawNightTab(Context& ctx) { ctx.night.renderContent(); }
void drawStarTab(Context& ctx) { ctx.stars.renderContent(); }
void drawMoonTab(Context& ctx) { ctx.moon.renderContent(); }
void drawAuroraTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    if (weather.hasWeatherProfile()) {
        const WeatherClimateSnapshot& snap = weather.climateSnapshot();
        ImGui::TextWrapped(
            "Climate-aware aurora: suitability comes from the profile and "
            "geomagnetic latitude; deterministic geomagnetic activity and "
            "night/cloud/visibility attenuation drive events.");
        ImGui::Text("Suitability %.2f  Activity %.2f  Visibility %.2f  Intensity %.2f",
                    snap.auroraSuitability, snap.auroraGeomagneticActivity,
                    snap.auroraVisibility, snap.auroraIntensity);
        ImGui::Text("Event: %s  Event Probability %.2f  Type: %s",
                    snap.auroraEventActive ? "ACTIVE" : "idle",
                    snap.auroraProbability,
                    kAuroraTypeNames[std::clamp(
                        static_cast<int>(snap.auroraType), 0,
                        kAuroraTypeCount - 1)]);
        bool manual = weather.manualAuroraOverride();
        if (ImGui::Checkbox("Manual Aurora Override (artistic/test)", &manual))
            weather.setManualAuroraOverride(manual);
        ImGui::Separator();
    }
    if (ctx.aurora.renderContent()) {
        // The live Aurora tab is an immediate editor; keep the active season
        // palette in sync so a type/enable/colour choice survives a later
        // time-of-day, weather or season transition. Editing manually enables
        // the override so the climate scheduler does not overwrite the look.
        if (weather.hasWeatherProfile()) weather.setManualAuroraOverride(true);
        weather.activeSeasonState().aurora = ctx.aurora.currentSettings();
        weather.notifySeasonEdited();
    }
    if (weather.enabled() &&
        weather.computeTarget().sunElevationDeg > 0.0f) {
        ImGui::Separator();
        ImGui::TextWrapped(
            "Aurora is night-only: lower the sun or switch Time of Day to Night "
            "to see the selected pattern.");
        if (ImGui::Button("Switch to Night")) {
            weather.setTimeOfDay(weather::TimeOfDay::Night);
        }
    }
}
void drawCloudsTab(Context& ctx) { ctx.clouds.renderContent(); }
void drawAtmosphereTab(Context& ctx) { ctx.atmosphere.renderContent(); }
void drawAtmosphericSdfTab(Context& ctx) { ctx.atmosphericSdf.renderContent(); }
void drawWaterTab(Context& ctx) { ctx.water.renderContent(); }
void drawWindTab(Context& ctx) { ctx.wind.renderContent(); }
void drawWindParticlesTab(Context& ctx) { ctx.windParticles.renderContent(); }

void drawPrecipitationTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    weather::PrecipitationSettings& p = weather.precipitationSettings();
    weather::SurfaceWaterSettings& w = weather.surfaceWaterSettings();

    ImGui::TextWrapped(
        "Thunderstorm, GPU rain and dynamic surface water. The condition selector "
        "drives the smoothed target fields; every slider below edits the live "
        "block directly and takes effect on the next frame.");
    ImGui::Separator();

    bool weatherEnabled = weather.enabled();
    if (ImGui::Checkbox("Weather System Enabled", &weatherEnabled))
        weather.setEnabled(weatherEnabled);

    // Condition selector row.
    ImGui::TextUnformatted("Precipitation Condition");
    for (int i = 0; i < weather::kPrecipitationKindCount; ++i) {
        if (i % 4 != 0) ImGui::SameLine();
        if (ToggleButton(weather::kPrecipitationKindDisplayNames[i],
                         static_cast<int>(p.kind) == i)) {
            weather.setPrecipitationKind(static_cast<weather::PrecipitationKind>(i), true);
        }
    }

    ImGui::Spacing();
    bool automatic = p.automatic;
    if (ImGui::Checkbox("Automatic Weather (follow climate/preset)", &automatic))
        weather.setAutomaticPrecipitation(automatic);
    ImGui::SameLine();
    if (ImGui::Button("Restore Automatic")) {
        p.manualIntensity = -1.0f;
        weather.setAutomaticPrecipitation(true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Apply Manual Preset"))
        weather.setPrecipitationKind(p.kind, true);
    ImGuiHelpers::SetTooltipIfHovered(
        "Manual selection holds the chosen condition until Automatic Weather is restored.");

    ImGui::Text("Approach Rain Intensity: %.3f  (target %.3f)  %s",
                p.rainIntensity,
                weather.precipitationTarget().rainIntensity,
                p.automatic ? "[automatic]" : "[manual]");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear Intensity Override"))
        weather.setPrecipitationIntensityOverride(-1.0f);

    ImGui::Separator();
    ImGui::TextUnformatted("Rain & Wind");
    float rainIntensity = p.rainIntensity;
    if (ImGui::SliderFloat("Rain Intensity", &rainIntensity, 0.0f, 4.0f, "%.2f",
                           ImGuiSliderFlags_AlwaysClamp)) {
        weather.setPrecipitationIntensityOverride(rainIntensity);
    }
    ImGuiHelpers::SetTooltipIfHovered("Manual rain intensity override 0..4 (0 = dry).");
    ImGuiComponents::SliderFloatField("Particle Density", &p.particleDensity, 0.0f, 1.5f,
        "%.3f", "Visual streak count and GPU rain particle density multiplier.");
    ImGuiComponents::SliderFloatField("Rain Velocity (m/s)", &p.rainVelocity, 0.5f, 30.0f,
        "%.3f", "Baseline raindrop fall velocity before gravity/wind integration.");
    ImGuiComponents::SliderFloatField("Drop Size", &p.dropSize, 0.2f, 4.0f,
        "%.3f", "Visual raindrop streak scale multiplier.");
    ImGuiComponents::SliderFloatField("Wind Direction (deg)", &p.windDirectionDeg, 0.0f, 360.0f,
        "%.3f", "Manual precipitation wind bias; the shared weather wind is added.");
    ImGuiComponents::SliderFloatField("Wind Strength", &p.windStrength, 0.0f, 4.0f,
        "%.3f", "Multiplier on the shared wind field influence over raindrops.");
    ImGuiComponents::SliderFloatField("Wind Turbulence", &p.windTurbulence, 0.0f, 1.5f,
        "%.3f", "Per-drop direction/speed jitter and gustiness.");

    ImGui::Separator();
    ImGui::TextUnformatted("Storm & Atmosphere");
    ImGuiComponents::SliderFloatField("Cloud Coverage", &p.cloudCoverage, 0.0f, 2.5f,
        "%.3f", "Cloud coverage intent/multiplier for storm conditions.");
    ImGuiComponents::SliderFloatField("Cloud Darkness", &p.cloudDarkness, 0.0f, 1.0f,
        "%.3f", "Manual storm cloud darkening 0..1.");
    ImGuiComponents::SliderFloatField("Visibility Scale", &p.visibilityScale, 0.05f, 1.0f,
        "%.3f", "Atmospheric visibility multiplier (0.05 = dense storm haze/rain).");

    ImGui::Separator();
    ImGui::TextUnformatted("Lightning & Thunder");
    ImGuiComponents::SliderFloatField("Lightning Frequency (Hz)", &p.lightningFrequency, 0.0f, 5.0f,
        "%.3f", "Average strike rate. Strike timing is deterministic and jittered.");
    ImGuiComponents::SliderFloatField("Lightning Intensity", &p.lightningIntensity, 0.0f, 4.0f,
        "%.3f", "Flash envelope and procedural bolt intensity multiplier.");
    ImGuiComponents::SliderFloatField("Lightning Duration (s)", &p.lightningDuration, 0.03f, 2.0f,
        "%.3f", "Strike lifetime (includes multi-pulse sub-flashes).");
    ImGuiComponents::SliderFloatField("Bolt Width", &p.boltWidth, 0.2f, 4.0f,
        "%.3f", "Procedural lightning bolt thickness multiplier.");
    ImGuiComponents::SliderFloatField("Thunder Volume", &p.thunderVolume, 0.0f, 1.0f,
        "%.3f", "Distance-delayed one-shot thunder volume.");
    ImGui::Checkbox("Thunder Audio", &p.thunderAudioEnabled);
    ImGuiHelpers::SetTooltipIfHovered(
        "Play distance-delayed thunder one-shots through the audio engine (skipped\n"
        "in deterministic offline rendering and when no audio device is available).");
    const weather::LightningRuntime& rt = weather.lightningRuntime();
    ImGui::TextDisabled("Strikes emitted: %u  Thunder events: %u  Active: %s",
                        rt.totalStrikes, rt.totalThunderEvents,
                        rt.strike.active ? "yes" : "no");

    ImGui::Separator();
    ImGui::TextUnformatted("Dynamic Surface Water & Wet Materials");
    ImGui::Checkbox("Surface Water Simulation Enabled", &w.enabled);
    ImGui::Checkbox("Precipitation Enabled", &p.enabled);
    ImGuiComponents::SliderFloatField("Accumulation Rate", &w.accumulationRate, 0.0f, 8.0f,
        "%.3f", "Rainfall-to-standing-water flux multiplier.");
    ImGuiComponents::SliderFloatField("Evaporation Rate", &w.evaporationRate, 0.0f, 0.2f,
        "%.3f", "Explicit evaporation loss (per second fraction).");
    ImGuiComponents::SliderFloatField("Surface Retention", &w.retention, 0.0f, 1.0f,
        "%.3f", "Flat-ground retention capacity; steep faces drain smoothly from it.");
    ImGuiComponents::SliderFloatField("Runoff", &w.runoff, 0.0f, 4.0f,
        "%.3f", "Excess water and downhill gravity-driven runoff gain.");
    ImGuiComponents::SliderFloatField("Flow Resistance", &w.flowResistance, 0.02f, 2.0f,
        "%.3f", "Inverse flow conductance between neighbouring cells.");
    ImGuiComponents::SliderFloatField("Drainage Rate", &w.drainageRate, 0.0f, 0.2f,
        "%.3f", "Explicit steep-surface drainage loss.");
    ImGuiComponents::SliderFloatField("Puddle Threshold (m)", &w.puddleThreshold, 0.0002f, 0.1f,
        "%.3f", "Standing-depth shading scale in metres (continuous, not a hard cutoff).");
    ImGuiComponents::SliderFloatField("Puddle Sensitivity", &w.puddleSensitivity, 0.1f, 6.0f,
        "%.3f", "Visual puddle coverage ramp sensitivity.");
    ImGuiComponents::SliderFloatField("Ripple Intensity", &w.rippleIntensity, 0.0f, 3.0f,
        "%.3f", "Rain-impact ripple ring amplitude on puddles and water layers.");
    ImGuiComponents::SliderFloatField("Wetness Response", &w.wetnessResponse, 0.0f, 3.0f,
        "%.3f", "Wet-film accumulation speed and material darkening/reflection response.");
    ImGuiComponents::SliderFloatField("Wetness Drying Rate", &w.wetnessDryingRate, 0.0f, 4.0f,
        "%.3f", "Wetness drying rate per second when rain stops.");
    ImGuiComponents::SliderFloatField("Max Depth (m)", &w.maxDepth, 0.01f, 2.0f,
        "%.3f", "Safety clamp for standing-water depth.");

    ImGui::Spacing();
    ImGui::TextDisabled("Simulation Grid");
    ImGuiComponents::SliderFloatField("Cell Size (m)", &w.cellSize, 0.5f, 4.0f,
        "%.3f", "Surface-water cell resolution in metres.");
    ImGuiComponents::SliderIntField("Tile Cells", &w.tileCells, 8, 32,
        "%d", "Cells per sparse tile edge.");
    ImGuiComponents::SliderIntField("Pool Tiles X", &w.poolTilesX, 1, 48,
        "%d", "Toroidal tile pool width (changes take effect on next reset).");
    ImGuiComponents::SliderIntField("Pool Tiles Z", &w.poolTilesZ, 1, 48,
        "%d", "Toroidal tile pool depth (changes take effect on next reset).");
    weather::clampPrecipitationSettings(p);
    weather::clampSurfaceWaterSettings(w);
}

} // namespace weather_ui
