#include "src/ui/widgets/weather/WeatherTabs.hpp"
#include "src/ui/widgets/weather/Context.hpp"

#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/PrecipitationKind.hpp"
#include "src/world/weather/PrecipitationSettings.hpp"
#include "src/world/weather/SurfaceWaterSettings.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/WeatherLabModel.hpp"
#include "src/world/weather/WeatherEvolution.hpp"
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


void drawWeatherLabTab(Context& ctx) {
    weather::WeatherSystem& weather = ctx.weather;
    WeatherEvolution& evolution = weather.weatherEvolution();
    WeatherEvolutionSettings& es = evolution.settings();
    WeatherEvolutionState& st = evolution.state();
    WeatherLabModel& lab = weather.weatherLab();

    static float mapCenterX = 0.0f;
    static float mapCenterZ = 0.0f;
    static float mapZoom = 1.05f;
    static int fieldMode = 4;
    static int addType = static_cast<int>(WeatherRegionType::LowPressure);
    static bool drawFrontMode = false;
    static int dragRegion = -1;
    static bool dragExtent = false;
    static bool panning = false;
    static float probeX = 0.0f;
    static float probeZ = 0.0f;
    static int checkpointIndex = 0;
    static char path[256] = "weather_lab.vkweatherlab";
    static std::string status = "Ready";

    const char* fieldNames[] = {
        "Temperature (C)", "Relative Humidity (%)", "Pressure (hPa)",
        "Wind Speed (m/s)", "Vertical Motion (-1..1)", "Stability (0..1)",
        "Convection (0..1.2)", "Cloud Coverage (0..1)",
        "Cloud Development (0..1)", "Precip Potential (0..1)",
        "Precip Rate (mm/h)", "Storm Intensity (0..1)",
        "Surface Wetness (0..1)"};
    constexpr int kFieldCount = 13;
    const float fieldMin[kFieldCount] = {-20.0f, 0.0f, 970.0f, 0.0f, -1.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    const float fieldMax[kFieldCount] = {40.0f, 100.0f, 1030.0f, 25.0f, 1.0f,
        1.0f, 1.2f, 1.0f, 1.0f, 1.0f, 4.0f, 1.0f, 1.0f};
    const char* modeNames[kWeatherEvolutionModeCount]{};
    for (int i = 0; i < kWeatherEvolutionModeCount; ++i) {
        modeNames[i] = weatherEvolutionModeDisplayName(
            static_cast<WeatherEvolutionMode>(i));
    }

    auto ensureAssisted = [&]() {
        if (es.mode == WeatherEvolutionMode::Natural) {
            es.mode = WeatherEvolutionMode::Assisted;
            weather.applyWeatherEvolutionSettings(es, false);
            status = "Switched to Assisted mode for manual systems";
        }
    };

    ImGui::TextWrapped(
        "Weather & Climate Lab: edit atmospheric boundary conditions, weather "
        "systems and evolving experiments. Regions below drive the shared "
        "WeatherEvolution / cloud renderer; cloud morphology overrides live "
        "in the Clouds tab (simulation retains ownership of natural clouds).");
    if (es.mode == WeatherEvolutionMode::Disabled) {
        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.25f, 1.0f),
            "Evolution Disabled: lab systems do not affect the renderer.");
    } else if (es.mode == WeatherEvolutionMode::Natural) {
        ImGui::TextColored(ImVec4(0.65f, 0.85f, 1.0f, 1.0f),
            "Natural mode: systems are authored boundary conditions; manual edits switch to Assisted.");
    } else if (es.mode == WeatherEvolutionMode::DirectOverride) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f),
            "Direct Override: atmosphere is rapidly forced toward authored targets for controlled experiments.");
    }
    ImGui::Separator();

    // ── Top controls: mode / scenario / timeline ─────────────────────────
    int modeIndex = std::clamp(static_cast<int>(es.mode), 0,
                               kWeatherEvolutionModeCount - 1);
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::Combo("Mode", &modeIndex, modeNames,
                     kWeatherEvolutionModeCount)) {
        es.mode = static_cast<WeatherEvolutionMode>(modeIndex);
        weather.applyWeatherEvolutionSettings(es, false);
    }
    ImGui::SameLine();
    static int scenarioIndex = 0;
    scenarioIndex = std::clamp(scenarioIndex, 0, kWeatherScenarioCount - 1);
    ImGui::SetNextItemWidth(220.0f);
    ImGui::Combo("Scenario", &scenarioIndex, kWeatherScenarioNames,
                 kWeatherScenarioCount);
    ImGui::SameLine();
    if (ImGui::Button("Apply Scenario")) {
        WeatherEvolutionSettings next = es;
        applyWeatherScenario(
            static_cast<WeatherScenario>(scenarioIndex), next);
        weather.applyWeatherEvolutionSettings(next, true);
        es = evolution.settings();
        status = "Scenario applied (evolving)";
    }
    ImGui::SameLine();
    bool paused = weather.simulationPaused();
    if (ImGui::Checkbox("Pause", &paused)) weather.setSimulationPaused(paused);
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        weather.resetWeatherEvolution();
        status = "Evolution reset";
    }
    ImGui::SameLine();
    if (ImGui::Button("Step +1")) {
        const float scale = std::max(es.timeScale, 0.01f);
        const float realDt = es.fixedStepSeconds / scale;
        lab.applyForcing(evolution, realDt);
        evolution.update(realDt, 15.0f, 0.5f, 4.0f, 1.0f, 1.0f, false);
        weather.syncWeatherEvolutionDynamics();
        status = "Advanced one fixed step";
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::SliderFloat("Time Speed", &es.timeScale, 0.0f, 20.0f, "%.1fx");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::SliderFloat("Fixed Step", &es.fixedStepSeconds, 0.05f, 2.0f, "%.2fs");

    // ── Map + controls side by side ──────────────────────────────────────
    const float mapPx = 470.0f;
    ImGui::BeginChild("##WeatherLabMap", ImVec2(mapPx, mapPx), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float pxPerKm = mapZoom;
        auto worldToScreen = [&](float x, float z) {
            return ImVec2(origin.x + mapPx * 0.5f + (x - mapCenterX) * pxPerKm,
                          origin.y + mapPx * 0.5f + (z - mapCenterZ) * pxPerKm);
        };
        auto screenToWorld = [&](ImVec2 p) {
            return glm::vec2(mapCenterX + (p.x - origin.x - mapPx * 0.5f) / pxPerKm,
                             mapCenterZ + (p.y - origin.y - mapPx * 0.5f) / pxPerKm);
        };
        auto fieldValue = [&](const WeatherLabSample& s) {
            switch (fieldMode) {
                case 0: return s.temperatureC;
                case 1: return s.humidity * 100.0f;
                case 2: return s.pressureHpa;
                case 3: return s.windSpeed;
                case 4: return s.verticalMotion;
                case 5: return s.stability;
                case 6: return s.convection;
                case 7: return s.cloudCoverage;
                case 8: return s.cloudDevelopment;
                case 9: return s.precipitationPotential;
                case 10: return s.precipitationRate;
                case 11: return s.stormIntensity;
                default: return s.surfaceWetness;
            }
        };
        auto fieldColor = [](float v) {
            v = std::clamp(v, 0.0f, 1.0f);
            if (v < 0.5f) {
                const float t = v * 2.0f;
                return ImVec4(0.10f + 0.35f * t, 0.25f + 0.55f * t,
                              0.65f + 0.25f * t, 0.52f);
            }
            const float t = (v - 0.5f) * 2.0f;
            return ImVec4(0.45f + 0.50f * t, 0.80f - 0.35f * t,
                          0.90f - 0.85f * t, 0.52f);
        };

        ImGui::InvisibleButton("##mapCanvas", ImVec2(mapPx, mapPx));
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 mouse = ImGui::GetIO().MousePos;

        // Field heatmap sampled from live simulation + regions (diagnostic).
        const int grid = 24;
        const float cell = mapPx / static_cast<float>(grid);
        const float fMin = fieldMin[std::clamp(fieldMode, 0, kFieldCount - 1)];
        const float fMax = fieldMax[std::clamp(fieldMode, 0, kFieldCount - 1)];
        const float fSpan = std::max(fMax - fMin, 1.0e-4f);
        for (int gz = 0; gz < grid; ++gz) {
            for (int gx = 0; gx < grid; ++gx) {
                const glm::vec2 w = screenToWorld(
                    ImVec2(origin.x + (gx + 0.5f) * cell,
                           origin.y + (gz + 0.5f) * cell));
                const WeatherLabSample s =
                    lab.sampleAtmosphere(st, w.x, w.y, 0.0f);
                const float v = (fieldValue(s) - fMin) / fSpan;
                ImVec2 a = ImVec2(origin.x + gx * cell, origin.y + gz * cell);
                dl->AddRectFilled(a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f),
                                  ImGui::GetColorU32(fieldColor(v)));
            }
        }
        // Wind vector arrows (8x8 = 64 samples).
        for (int iz = 0; iz < 8; ++iz) {
            for (int ix = 0; ix < 8; ++ix) {
                ImVec2 sp(origin.x + (ix + 0.5f) * mapPx / 8.0f,
                          origin.y + (iz + 0.5f) * mapPx / 8.0f);
                glm::vec2 w = screenToWorld(sp);
                WeatherLabSample s = lab.sampleAtmosphere(st, w.x, w.y, 0.0f);
                if (s.windSpeed > 0.2f) {
                    float rad = glm::radians(s.windDirDeg);
                    float len = 7.0f + 10.0f * std::clamp(s.windSpeed / 15.0f, 0.0f, 1.4f);
                    ImVec2 tip(sp.x + std::cos(rad) * len, sp.y + std::sin(rad) * len);
                    dl->AddLine(sp, tip, IM_COL32(190, 235, 255, 200), 1.4f);
                    dl->AddCircleFilled(tip, 2.0f, IM_COL32(230, 250, 255, 220));
                }
            }
        }

        // Regions (systems) and fronts.
        for (int ri = 0; ri < static_cast<int>(lab.regions().size()); ++ri) {
            const WeatherRegion& r = lab.regions()[static_cast<size_t>(ri)];
            const bool sel = (lab.selectedIndex() == ri);
            ImU32 col = IM_COL32(160, 200, 255, 230);
            if (r.type == WeatherRegionType::HighPressure) col = IM_COL32(110, 180, 255, 230);
            else if (r.type == WeatherRegionType::LowPressure) col = IM_COL32(255, 130, 110, 230);
            else if (r.type == WeatherRegionType::ColdFront) col = IM_COL32(80, 160, 255, 255);
            else if (r.type == WeatherRegionType::WarmFront) col = IM_COL32(255, 110, 90, 255);
            else if (r.type == WeatherRegionType::StationaryFront) col = IM_COL32(220, 190, 120, 255);
            else if (r.type == WeatherRegionType::OccludedFront) col = IM_COL32(200, 120, 255, 255);
            else if (r.type == WeatherRegionType::StormCell) col = IM_COL32(230, 70, 230, 255);
            else if (r.type == WeatherRegionType::ConvectiveCell) col = IM_COL32(255, 180, 90, 255);
            else if (r.type == WeatherRegionType::PrecipitationRegion) col = IM_COL32(80, 210, 200, 255);
            else if (r.type == WeatherRegionType::WindZone) col = IM_COL32(180, 240, 140, 255);
            if (!r.enabled) col = (col & 0x00FFFFFFu) | (90u << 24);
            const ImU32 selCol = sel ? IM_COL32(255, 245, 120, 255) : col;

            if (weatherRegionIsFront(r.type)) {
                // Draw polyline if points exist; otherwise a normal-aligned
                // curve with curvature bowing. A translucent band visualises
                // authored front width and ticks mark the direction normal.
                const ImU32 bandCol = (selCol & 0x00FFFFFFu) | (38u << 24);
                const float bandPx = std::max(2.0f, std::min(r.widthKm * pxPerKm, 240.0f));
                if (r.pointCount >= 2) {
                    for (int p = 0; p + 1 < r.pointCount; ++p) {
                        ImVec2 a = worldToScreen(r.points[static_cast<size_t>(p)].x,
                                                 r.points[static_cast<size_t>(p)].y);
                        ImVec2 b = worldToScreen(r.points[static_cast<size_t>(p + 1)].x,
                                                 r.points[static_cast<size_t>(p + 1)].y);
                        dl->AddLine(a, b, bandCol, bandPx);
                        dl->AddLine(a, b, selCol, sel ? 3.0f : 2.0f);
                        const float dx = b.x - a.x, dy = b.y - a.y;
                        const float len = std::sqrt(dx * dx + dy * dy);
                        if (len > 12.0f) {
                            const ImVec2 dir(dx / len, dy / len);
                            const ImVec2 nrm(-dir.y, dir.x);
                            for (float t = 8.0f; t < len; t += 26.0f) {
                                ImVec2 q(a.x + dir.x * t, a.y + dir.y * t);
                                dl->AddLine(q, ImVec2(q.x + nrm.x * 7.0f,
                                                      q.y + nrm.y * 7.0f),
                                            selCol, 1.6f);
                            }
                        }
                    }
                    for (int p = 0; p < r.pointCount; ++p) {
                        ImVec2 a = worldToScreen(r.points[static_cast<size_t>(p)].x,
                                                 r.points[static_cast<size_t>(p)].y);
                        dl->AddCircleFilled(a, 4.0f, selCol);
                    }
                } else {
                    const float rad = glm::radians(r.directionDeg);
                    const glm::vec2 n(std::cos(rad), std::sin(rad));
                    const glm::vec2 t(-n.y, n.x);
                    const int seg = 12;
                    ImVec2 prev{};
                    for (int i = 0; i <= seg; ++i) {
                        const float u = (static_cast<float>(i) / seg - 0.5f) * 2.0f * r.extentKm;
                        const float bow = r.curvature * 0.35f * r.extentKm *
                                          (1.0f - u * u / std::max(r.extentKm * r.extentKm, 1.0f));
                        const float px = r.xKm + t.x * u + n.x * bow;
                        const float pz = r.zKm + t.y * u + n.y * bow;
                        ImVec2 cur = worldToScreen(px, pz);
                        if (i > 0) {
                            dl->AddLine(prev, cur, bandCol, bandPx);
                            dl->AddLine(prev, cur, selCol, sel ? 3.0f : 2.0f);
                        }
                        prev = cur;
                    }
                    // Normal motion ticks at the midpoint.
                    const ImVec2 cs = worldToScreen(r.xKm, r.zKm);
                    const ImVec2 ns = worldToScreen(r.xKm + n.x * 30.0f,
                                                    r.zKm + n.y * 30.0f);
                    dl->AddLine(cs, ns, selCol, 1.8f);
                    dl->AddCircleFilled(ns, 2.5f, selCol);
                }
                ImVec2 cs = worldToScreen(r.xKm, r.zKm);
                dl->AddCircle(cs, 5.0f, selCol, 12, 2.0f);
            } else {
                const float radiusPx = r.extentKm * pxPerKm;
                ImVec2 cs = worldToScreen(r.xKm, r.zKm);
                dl->AddCircle(cs, radiusPx, selCol, 40, sel ? 2.6f : 1.5f);
                if (r.type == WeatherRegionType::StormCell ||
                    r.type == WeatherRegionType::ConvectiveCell) {
                    dl->AddCircleFilled(cs, std::max(4.0f, radiusPx * 0.18f),
                                        (selCol & 0x00FFFFFFu) | (70u << 24));
                    dl->AddCircle(cs, std::max(3.0f, radiusPx * 0.55f),
                                  (selCol & 0x00FFFFFFu) | (130u << 24), 28, 1.4f);
                } else if (r.type == WeatherRegionType::HighPressure) {
                    dl->AddLine(ImVec2(cs.x - 7, cs.y), ImVec2(cs.x + 7, cs.y), selCol, 2.0f);
                    dl->AddLine(ImVec2(cs.x, cs.y - 7), ImVec2(cs.x, cs.y + 7), selCol, 2.0f);
                } else if (r.type == WeatherRegionType::LowPressure) {
                    dl->AddLine(ImVec2(cs.x - 7, cs.y), ImVec2(cs.x + 7, cs.y), selCol, 2.0f);
                } else if (r.type == WeatherRegionType::WindZone) {
                    const float wx = r.windX, wz = r.windZ;
                    const float wlen = std::sqrt(wx * wx + wz * wz);
                    const float rad = wlen > 0.01f ? std::atan2(wz, wx)
                                                   : glm::radians(r.directionDeg);
                    const float len = std::max(18.0f, r.extentKm * pxPerKm * 0.5f);
                    dl->AddLine(cs, ImVec2(cs.x + std::cos(rad) * len,
                                           cs.y + std::sin(rad) * len), selCol, 2.2f);
                } else if (r.type == WeatherRegionType::PrecipitationRegion) {
                    dl->AddCircle(cs, std::max(3.0f, radiusPx * 0.62f),
                                  (selCol & 0x00FFFFFFu) | (150u << 24), 28, 1.4f);
                }
            }
            ImVec2 labelPos = worldToScreen(r.xKm, r.zKm);
            labelPos.x += 8.0f; labelPos.y -= 8.0f;
            char label[112];
            std::snprintf(label, sizeof(label), "%s %.0f%%",
                          weatherRegionTypeDisplayName(r.type),
                          r.strength * 100.0f);
            dl->AddText(ImVec2(labelPos.x + 1, labelPos.y + 1),
                        IM_COL32(0, 0, 0, 200), label);
            dl->AddText(labelPos, selCol, label);
        }
        // Map centre marker / probe cursor.
        ImVec2 cc = worldToScreen(mapCenterX, mapCenterZ);
        dl->AddLine(ImVec2(cc.x - 6, cc.y), ImVec2(cc.x + 6, cc.y),
                    IM_COL32(255, 255, 255, 160), 1.0f);
        dl->AddLine(ImVec2(cc.x, cc.y - 6), ImVec2(cc.x, cc.y + 6),
                    IM_COL32(255, 255, 255, 160), 1.0f);
        ImVec2 probeScreen = worldToScreen(probeX, probeZ);
        dl->AddCircle(probeScreen, 7.0f, IM_COL32(255, 230, 60, 230), 16, 2.0f);
        dl->AddLine(ImVec2(probeScreen.x - 9, probeScreen.y),
                    ImVec2(probeScreen.x + 9, probeScreen.y),
                    IM_COL32(255, 230, 60, 230), 1.0f);

        dl->AddRect(origin, ImVec2(origin.x + mapPx, origin.y + mapPx),
                    IM_COL32(120, 130, 140, 255));
        ImGui::SetCursorPos(ImVec2(8.0f, 6.0f));
        ImGui::TextColored(ImVec4(1, 1, 1, 0.88f),
                           "Map %.0f x %.0f km  (%.1f px/km)  centre (%.0f, %.0f) km",
                           mapPx / pxPerKm, mapPx / pxPerKm, pxPerKm,
                           mapCenterX, mapCenterZ);
        if (drawFrontMode) {
            ImGui::SetCursorPos(ImVec2(8.0f, 24.0f));
            ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.35f, 1.0f),
                               "FRONT DRAW MODE: click map to add control points (right click clears)");
        }
        // Field legend with min/max units.
        const ImVec2 leg(origin.x + 10.0f, origin.y + mapPx - 36.0f);
        for (int i = 0; i < 24; ++i) {
            const float t0 = static_cast<float>(i) / 24.0f;
            const float t1 = static_cast<float>(i + 1) / 24.0f;
            dl->AddRectFilled(ImVec2(leg.x + i * 3.0f, leg.y),
                              ImVec2(leg.x + (i + 1) * 3.0f, leg.y + 10.0f),
                              ImGui::GetColorU32(fieldColor(t0)));
            (void)t1;
        }
        char legend[128];
        std::snprintf(legend, sizeof(legend), "%s  %.2g .. %.2g",
                      fieldNames[std::clamp(fieldMode, 0, kFieldCount - 1)],
                      fMin, fMax);
        dl->AddText(ImVec2(leg.x, leg.y + 12.0f), IM_COL32(0, 0, 0, 200), legend);
        dl->AddText(ImVec2(leg.x + 1.0f, leg.y + 13.0f),
                    IM_COL32(240, 245, 250, 235), legend);

        // Map interaction: select/move/edit systems, draw fronts, pan, zoom.
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) panning = true;
        if (panning) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                mapCenterX -= delta.x / pxPerKm;
                mapCenterZ -= delta.y / pxPerKm;
            } else {
                panning = false;
            }
        }
        if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
            const glm::vec2 before = screenToWorld(mouse);
            const float newZoom = std::clamp(
                mapZoom * (ImGui::GetIO().MouseWheel > 0.0f ? 1.12f : (1.0f / 1.12f)),
                0.12f, 8.0f);
            mapZoom = newZoom;
            pxPerKm = newZoom;
            mapCenterX = before.x - (mouse.x - origin.x - mapPx * 0.5f) / pxPerKm;
            mapCenterZ = before.y - (mouse.y - origin.y - mapPx * 0.5f) / pxPerKm;
        }
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            const glm::vec2 w = screenToWorld(mouse);
            probeX = w.x;
            probeZ = w.y;
            if (drawFrontMode) {
                WeatherRegion* sel = lab.selected();
                if (!sel || !weatherRegionIsFront(sel->type)) {
                    WeatherRegionType frontType =
                        static_cast<WeatherRegionType>(addType);
                    if (!weatherRegionIsFront(frontType)) {
                        frontType = WeatherRegionType::ColdFront;
                    }
                    ensureAssisted();
                    lab.addRegion(frontType, w.x, w.y);
                    sel = lab.selected();
                }
                if (sel && sel->pointCount < 8) {
                    sel->points[static_cast<size_t>(sel->pointCount)] = w;
                    ++sel->pointCount;
                    sel->sanitize();
                    status = "Front point added";
                }
            } else {
                int picked = -1;
                bool pickedExtent = false;
                auto segDist2 = [](const glm::vec2& p, const glm::vec2& a,
                                   const glm::vec2& b) {
                    const glm::vec2 ab = b - a;
                    const float len2 = ab.x * ab.x + ab.y * ab.y;
                    float t = 0.0f;
                    if (len2 > 1.0e-6f) {
                        t = std::clamp(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) /
                                           len2, 0.0f, 1.0f);
                    }
                    const float dx = p.x - (a.x + ab.x * t);
                    const float dy = p.y - (a.y + ab.y * t);
                    return dx * dx + dy * dy;
                };
                for (int ri = static_cast<int>(lab.regions().size()) - 1; ri >= 0; --ri) {
                    const WeatherRegion& r = lab.regions()[static_cast<size_t>(ri)];
                    const float dx = w.x - r.xKm;
                    const float dz = w.y - r.zKm;
                    const float dist = std::sqrt(dx * dx + dz * dz);
                    if (weatherRegionIsFront(r.type)) {
                        bool hit = false;
                        if (r.pointCount >= 2) {
                            const float tol = std::max(r.widthKm * 0.4f, 12.0f);
                            for (int p = 0; p + 1 < r.pointCount; ++p) {
                                if (segDist2(w, r.points[static_cast<size_t>(p)],
                                             r.points[static_cast<size_t>(p + 1)]) <=
                                    tol * tol) {
                                    hit = true;
                                    break;
                                }
                            }
                        } else {
                            const float rad = glm::radians(r.directionDeg);
                            const glm::vec2 n(std::cos(rad), std::sin(rad));
                            const glm::vec2 t(-n.y, n.x);
                            const float dn = dx * n.x + dz * n.y;
                            const float dt = dx * t.x + dz * t.y;
                            hit = std::fabs(dn) < std::max(r.widthKm * 0.5f, 12.0f) &&
                                  std::fabs(dt) < r.extentKm * 1.05f;
                        }
                        if (hit) {
                            picked = ri;
                            break;
                        }
                    } else {
                        if (dist <= std::max(r.extentKm, 12.0f)) {
                            picked = ri;
                            pickedExtent = (dist > r.extentKm * 0.86f);
                            break;
                        }
                    }
                }
                lab.select(picked);
                dragRegion = picked;
                dragExtent = pickedExtent;
            }
        }
        if (dragRegion >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
            !drawFrontMode) {
            if (dragRegion < static_cast<int>(lab.regions().size())) {
                const glm::vec2 w = screenToWorld(mouse);
                WeatherRegion& r = lab.regions()[static_cast<size_t>(dragRegion)];
                if (dragExtent) {
                    const float dx = w.x - r.xKm;
                    const float dz = w.y - r.zKm;
                    r.extentKm = std::max(5.0f, std::sqrt(dx * dx + dz * dz));
                    r.widthKm = r.extentKm;
                } else {
                    const float dx = w.x - r.xKm;
                    const float dz = w.y - r.zKm;
                    r.xKm = w.x;
                    r.zKm = w.y;
                    for (int p = 0; p < r.pointCount; ++p) {
                        r.points[static_cast<size_t>(p)].x += dx;
                        r.points[static_cast<size_t>(p)].y += dz;
                    }
                }
                r.sanitize();
            }
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            dragRegion = -1;
            dragExtent = false;
        }
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            if (WeatherRegion* sel = lab.selected()) {
                if (sel->pointCount > 0) {
                    sel->pointCount = 0;
                    sel->sanitize();
                    status = "Front points cleared";
                }
            }
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##WeatherLabControls", ImVec2(0, mapPx), true);
    {
        ImGui::TextUnformatted("Atmospheric Conditions");
        ImGuiComponents::SliderFloatField("Humidity", &es.humidity, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Temp Offset", &es.temperatureOffsetC, -20.0f, 20.0f, "%.1f C");
        ImGuiComponents::SliderFloatField("Pressure Offset", &es.pressureOffsetHpa, -80.0f, 80.0f, "%.0f hPa");
        ImGuiComponents::SliderFloatField("Stability", &es.stability, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Updraft", &es.verticalMotion, -1.0f, 1.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Convection", &es.convectiveActivity, 0.0f, 1.5f, "%.2f");
        ImGuiComponents::SliderFloatField("Wind Shear", &es.windShear, 0.0f, 1.5f, "%.2f");
        ImGuiComponents::SliderFloatField("Precip Potential", &es.precipitationPotential, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Storm Potential", &es.stormDevelopment, 0.0f, 1.0f, "%.2f");
        es.sanitize();

        ImGui::Separator();
        ImGui::Text("Weather Systems (%d / 16)",
                    static_cast<int>(lab.regions().size()));
        ImGui::SetNextItemWidth(140.0f);
        ImGui::Combo("Add Type", &addType, kWeatherRegionTypeNames,
                     kWeatherRegionTypeCount);
        ImGui::SameLine();
        if (ImGui::Button("Add")) {
            ensureAssisted();
            lab.addRegion(static_cast<WeatherRegionType>(addType),
                          mapCenterX, mapCenterZ);
            status = "System added";
        }
        ImGui::SameLine();
        if (ImGui::Button("Duplicate")) {
            ensureAssisted();
            if (lab.duplicateSelected() >= 0) status = "System duplicated";
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete")) {
            if (lab.removeSelected()) status = "System deleted";
        }
        ImGui::Checkbox("Draw Front (click map adds points)", &drawFrontMode);
        ImGui::SameLine();
        ImGui::Checkbox("Show Storm", &es.stormEnabled);
        ImGui::SliderFloat("Zoom", &mapZoom, 0.12f, 8.0f, "%.2f px/km");
        ImGui::SameLine();
        if (ImGui::Button("Center Selected")) {
            if (const WeatherRegion* sel = lab.selected()) {
                mapCenterX = sel->xKm;
                mapCenterZ = sel->zKm;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Center Origin")) { mapCenterX = 0.0f; mapCenterZ = 0.0f; }
        ImGui::TextDisabled("Map: left=select/drag, middle-drag=pan, wheel=zoom");

        if (!lab.regions().empty()) {
            ImGui::BeginChild("##WeatherLabRegionList", ImVec2(0, 72), true);
            for (int ri = 0; ri < static_cast<int>(lab.regions().size()); ++ri) {
                WeatherRegion& r = lab.regions()[static_cast<size_t>(ri)];
                ImGui::PushID(ri);
                ImGui::Checkbox("##enabled", &r.enabled);
                ImGui::SameLine();
                char line[128];
                std::snprintf(line, sizeof(line), "%s  %s  (%.0f, %.0f km)",
                              weatherRegionTypeDisplayName(r.type),
                              r.name.c_str(), r.xKm, r.zKm);
                if (ImGui::Selectable(line, lab.selectedIndex() == ri,
                                      ImGuiSelectableFlags_AllowOverlap)) {
                    lab.select(ri);
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
        }

        if (WeatherRegion* sel = lab.selected()) {
            ImGui::Separator();
            ImGui::Text("Selected System");
            char nameBuf[64];
            std::snprintf(nameBuf, sizeof(nameBuf), "%s", sel->name.c_str());
            if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
                sel->name = nameBuf;
                sel->sanitize();
            }
            int selType = std::clamp(static_cast<int>(sel->type), 0,
                                     kWeatherRegionTypeCount - 1);
            if (ImGui::Combo("Type", &selType, kWeatherRegionTypeNames,
                             kWeatherRegionTypeCount)) {
                const WeatherRegionType newType =
                    static_cast<WeatherRegionType>(selType);
                const bool wasFront = weatherRegionIsFront(sel->type);
                const bool isFront = weatherRegionIsFront(newType);
                WeatherRegion converted = WeatherRegion::make(newType, sel->xKm,
                                                              sel->zKm);
                converted.name = sel->name;
                converted.enabled = sel->enabled;
                if (wasFront && isFront) {
                    converted.points = sel->points;
                    converted.pointCount = sel->pointCount;
                    converted.curvature = sel->curvature;
                }
                *sel = converted;
                sel->sanitize();
            }
            ImGui::Checkbox("Enabled", &sel->enabled);
            ImGuiComponents::SliderFloatField("Pos X km", &sel->xKm, -1000.0f, 1000.0f, "%.0f");
            ImGuiComponents::SliderFloatField("Pos Z km", &sel->zKm, -1000.0f, 1000.0f, "%.0f");
            ImGuiComponents::SliderFloatField("Extent km", &sel->extentKm, 5.0f, 600.0f, "%.0f");
            ImGuiComponents::SliderFloatField("Width km", &sel->widthKm, 5.0f, 600.0f, "%.0f");
            ImGuiComponents::SliderFloatField("Strength", &sel->strength, 0.0f, 1.5f, "%.2f");
            ImGuiComponents::SliderFloatField("Direction", &sel->directionDeg, 0.0f, 360.0f, "%.0f");
            ImGuiComponents::SliderFloatField("Speed km/h", &sel->speedKmh, 0.0f, 150.0f, "%.0f");
            ImGuiComponents::SliderFloatField("Temp Delta", &sel->temperatureDeltaC, -20.0f, 20.0f, "%.1f C");
            ImGuiComponents::SliderFloatField("Humidity Delta", &sel->humidityDelta, -0.6f, 0.6f, "%.2f");
            ImGuiComponents::SliderFloatField("Pressure Delta", &sel->pressureDeltaHpa, -40.0f, 40.0f, "%.0f hPa");
            ImGuiComponents::SliderFloatField("Updraft Delta", &sel->verticalMotion, -1.0f, 1.0f, "%.2f");
            ImGuiComponents::SliderFloatField("Convection Delta", &sel->convectionDelta, -0.5f, 1.0f, "%.2f");
            ImGuiComponents::SliderFloatField("Precip Delta", &sel->precipitationDelta, -0.5f, 1.0f, "%.2f");
            ImGuiComponents::SliderFloatField("Wind X", &sel->windX, -30.0f, 30.0f, "%.1f");
            ImGuiComponents::SliderFloatField("Wind Z", &sel->windZ, -30.0f, 30.0f, "%.1f");
            ImGuiComponents::SliderFloatField("Curvature", &sel->curvature, -1.0f, 1.0f, "%.2f");
            if (weatherRegionIsFront(sel->type)) {
                ImGui::Text("Front points: %d / 8", sel->pointCount);
                if (ImGui::Button("Clear Points")) {
                    sel->pointCount = 0;
                    status = "Front points cleared";
                }
            }
            sel->sanitize();
        } else {
            ImGui::TextDisabled("Click a system on the map or add one.");
        }

        ImGui::Separator();
        ImGui::TextUnformatted("Timeline / Checkpoints / Experiments");
        ImGui::SetNextItemWidth(100.0f);
        int seedLow = static_cast<int>(es.seed & 0x7fffffffull);
        if (ImGui::InputInt("Seed", &seedLow)) {
            es.seed = static_cast<uint64_t>(
                static_cast<uint32_t>(seedLow) & 0x7fffffffu) | 1ull;
            weather.applyWeatherEvolutionSettings(es, false);
        }
        if (ImGui::Button("Capture Checkpoint")) {
            lab.captureCheckpoint(evolution, "Checkpoint");
            checkpointIndex = static_cast<int>(lab.checkpoints().size()) - 1;
            status = "Checkpoint captured";
        }
        ImGui::SameLine();
        if (!lab.checkpoints().empty() && ImGui::Button("Restore Last")) {
            lab.restoreCheckpoint(lab.checkpoints().size() - 1, evolution);
            weather.syncWeatherEvolutionDynamics();
            status = "Checkpoint restored";
        }
        if (!lab.checkpoints().empty()) {
            checkpointIndex = std::clamp(
                checkpointIndex, 0,
                static_cast<int>(lab.checkpoints().size()) - 1);
            ImGui::SetNextItemWidth(180.0f);
            const char* cpName = lab.checkpoints()[static_cast<size_t>(checkpointIndex)].name.c_str();
            if (ImGui::BeginCombo("Checkpoint", cpName)) {
                for (int i = 0; i < static_cast<int>(lab.checkpoints().size()); ++i) {
                    const bool selected = (i == checkpointIndex);
                    if (ImGui::Selectable(
                            lab.checkpoints()[static_cast<size_t>(i)].name.c_str(),
                            selected)) {
                        checkpointIndex = i;
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Button("Restore Selected")) {
                lab.restoreCheckpoint(static_cast<size_t>(checkpointIndex), evolution);
                weather.syncWeatherEvolutionDynamics();
                status = "Checkpoint restored";
            }
        }
        if (ImGui::Button("Capture A")) { lab.captureExperiment(0, evolution); status = "Experiment A captured"; }
        ImGui::SameLine();
        if (ImGui::Button("Apply A")) { if (lab.applyExperiment(0, evolution)) { weather.syncWeatherEvolutionDynamics(); status = "Experiment A applied"; } }
        ImGui::SameLine();
        if (ImGui::Button("Capture B")) { lab.captureExperiment(1, evolution); status = "Experiment B captured"; }
        ImGui::SameLine();
        if (ImGui::Button("Apply B")) { if (lab.applyExperiment(1, evolution)) { weather.syncWeatherEvolutionDynamics(); status = "Experiment B applied"; } }
        const WeatherLabExperiment& expA = lab.experiment(0);
        const WeatherLabExperiment& expB = lab.experiment(1);
        if (expA.valid && expB.valid) {
            const WeatherLabSample a = lab.sampleAtmosphere(expA.state, probeX, probeZ, 0.0f);
            const WeatherLabSample b = lab.sampleAtmosphere(expB.state, probeX, probeZ, 0.0f);
            ImGui::Text("Compare at probe (A | B | diff):");
            ImGui::Text("  T %.1f | %.1f | %+.1f C", a.temperatureC, b.temperatureC, b.temperatureC - a.temperatureC);
            ImGui::Text("  Humidity %.2f | %.2f | %+.2f", a.humidity, b.humidity, b.humidity - a.humidity);
            ImGui::Text("  Pressure %.1f | %.1f | %+.1f hPa", a.pressureHpa, b.pressureHpa, b.pressureHpa - a.pressureHpa);
            ImGui::Text("  Stability %.2f | %.2f | %+.2f", a.stability, b.stability, b.stability - a.stability);
            ImGui::Text("  Cloud dev %.2f | %.2f | %+.2f", a.cloudDevelopment, b.cloudDevelopment, b.cloudDevelopment - a.cloudDevelopment);
            ImGui::Text("  Convection %.2f | %.2f | %+.2f", a.convection, b.convection, b.convection - a.convection);
            ImGui::Text("  Precip pot %.2f | %.2f | %+.2f", a.precipitationPotential, b.precipitationPotential, b.precipitationPotential - a.precipitationPotential);
            ImGui::Text("  Precip rate %.2f | %.2f | %+.2f mm/h", a.precipitationRate, b.precipitationRate, b.precipitationRate - a.precipitationRate);
            ImGui::Text("  Storm %.2f | %.2f | %+.2f", a.stormIntensity, b.stormIntensity, b.stormIntensity - a.stormIntensity);
            ImGui::Text("  Visibility %.1f | %.1f | %+.1f km", a.visibilityKm, b.visibilityKm, b.visibilityKm - a.visibilityKm);
            ImGui::Text("  Wetness %.2f | %.2f | %+.2f", a.surfaceWetness, b.surfaceWetness, b.surfaceWetness - a.surfaceWetness);
        } else {
            ImGui::TextDisabled("Capture A and B to compare experiments numerically.");
        }
        {
            char scenarioBuf[72];
            std::snprintf(scenarioBuf, sizeof(scenarioBuf), "%s",
                          lab.name().c_str());
            if (ImGui::InputText("Scenario Name", scenarioBuf,
                                 sizeof(scenarioBuf))) {
                lab.setName(scenarioBuf);
            }
        }
        ImGui::SetNextItemWidth(210.0f);
        ImGui::InputText("Scenario Path", path, sizeof(path));
        if (ImGui::Button("Save Scenario")) {
            std::string err;
            status = lab.saveScenario(path, evolution, &err) ? "Saved scenario" : ("Save failed: " + err);
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Scenario")) {
            std::string err;
            status = lab.loadScenario(path, evolution, &err) ? "Loaded scenario" : ("Load failed: " + err);
            weather.applyWeatherEvolutionSettings(evolution.settings(), false);
            weather.syncWeatherEvolutionDynamics();
        }
        ImGui::TextDisabled("%s", status.c_str());
    }
    ImGui::EndChild();

    // ── Diagnostics row: overlay selector + local sample + cross-section ──
    ImGui::SetNextItemWidth(240.0f);
    ImGui::Combo("Field Overlay", &fieldMode, fieldNames, kFieldCount);
    ImGui::SameLine();
    ImGui::Text("Stage: %s | H %.0f%% T %.1f C P %.0f hPa | Conv %.2f Dev %.2f Rain %.2f Storm %.2f Vis %.1f km",
                weatherEvolutionStageDisplayName(st.stage),
                st.humidity * 100.0f, st.temperatureC, st.pressureHpa,
                st.convection, st.cloudDevelopment, st.precipitationRate,
                st.stormIntensity, st.visibilityKm);
    const WeatherLabSample probe =
        lab.sampleAtmosphere(st, probeX, probeZ, 0.0f);
    ImGui::Text("Probe (%.0f, %.0f km): T %.1f C  RH %.0f%%  P %.0f hPa  wind %.1f m/s @ %.0f deg  updraft %.2f  cloud %.2f  precip %.2f  vis %.1f km",
                probeX, probeZ, probe.temperatureC, probe.humidity * 100.0f,
                probe.pressureHpa, probe.windSpeed, probe.windDirDeg,
                probe.verticalMotion, probe.cloudCoverage,
                probe.precipitationRate, probe.visibilityKm);

    // Vertical cross-section at probe XZ (0..12 km) drawn as diagnostic curves.
    const float crossW = std::max(360.0f, ImGui::GetContentRegionAvail().x);
    const float crossH = 210.0f;
    ImGui::BeginChild("##WeatherLabCross", ImVec2(crossW, crossH), true);
    {
        ImVec2 o = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 plotMin(o.x + 48.0f, o.y + 10.0f);
        const ImVec2 plotMax(o.x + crossW - 12.0f, o.y + crossH - 24.0f);
        dl->AddRectFilled(plotMin, plotMax, IM_COL32(14, 19, 25, 255));
        dl->AddRect(plotMin, plotMax, IM_COL32(90, 100, 110, 255));
        // Altitude grid (x axis is altitude 0..12 km).
        const char* altLabels[] = {"0", "3", "6", "9", "12 km"};
        for (int i = 0; i < 5; ++i) {
            const float u = static_cast<float>(i) / 4.0f;
            const float x = plotMin.x + u * (plotMax.x - plotMin.x);
            dl->AddLine(ImVec2(x, plotMin.y), ImVec2(x, plotMax.y),
                        IM_COL32(70, 80, 92, 120), 1.0f);
            const ImVec2 ts = ImGui::CalcTextSize(altLabels[i]);
            dl->AddText(ImVec2(x - ts.x * 0.5f, plotMax.y + 5.0f),
                        IM_COL32(200, 210, 220, 220), altLabels[i]);
        }
        for (int i = 0; i < 5; ++i) {
            const float v = static_cast<float>(i) / 4.0f;
            const float y = plotMax.y - v * (plotMax.y - plotMin.y);
            dl->AddLine(ImVec2(plotMin.x, y), ImVec2(plotMax.x, y),
                        IM_COL32(60, 70, 82, 90), 1.0f);
        }
        const std::vector<WeatherLabSample> prof =
            lab.sampleCrossSection(st, probeX, probeZ, 12000.0f, 64);
        auto plotPoint = [&](size_t i, float norm) {
            const float u = static_cast<float>(i) /
                            static_cast<float>(prof.size() - 1);
            const float v = std::clamp(norm, 0.0f, 1.0f);
            return ImVec2(plotMin.x + u * (plotMax.x - plotMin.x),
                          plotMax.y - v * (plotMax.y - plotMin.y));
        };
        auto plotCurve = [&](ImU32 col, auto normFn, float thickness) {
            ImVec2 prev{};
            for (size_t i = 0; i < prof.size(); ++i) {
                ImVec2 pt = plotPoint(i, normFn(prof[i]));
                if (i > 0) dl->AddLine(prev, pt, col, thickness);
                prev = pt;
            }
        };
        // Cloud coverage as a translucent area along the bottom of the plot.
        const ImU32 cloudFill = IM_COL32(225, 233, 245, 38);
        for (size_t i = 0; i + 1 < prof.size(); ++i) {
            const float c0 = std::clamp(prof[i].cloudCoverage, 0.0f, 1.0f) * 0.35f;
            const float c1 = std::clamp(prof[i + 1].cloudCoverage, 0.0f, 1.0f) * 0.35f;
            const ImVec2 p0 = plotPoint(i, 0.0f);
            const ImVec2 p1 = plotPoint(i + 1, 0.0f);
            const ImVec2 q0 = plotPoint(i, c0);
            const ImVec2 q1 = plotPoint(i + 1, c1);
            dl->AddQuadFilled(p0, p1, q1, q0, cloudFill);
        }
        plotCurve(IM_COL32(255, 170, 80, 255), [](const WeatherLabSample& s) {
            return (s.temperatureC + 20.0f) / 60.0f;
        }, 1.8f);
        plotCurve(IM_COL32(90, 190, 255, 255), [](const WeatherLabSample& s) {
            return s.humidity;
        }, 1.8f);
        plotCurve(IM_COL32(238, 240, 246, 255), [](const WeatherLabSample& s) {
            return s.cloudDevelopment;
        }, 1.8f);
        plotCurve(IM_COL32(90, 235, 160, 255), [](const WeatherLabSample& s) {
            return s.precipitationPotential;
        }, 1.8f);
        plotCurve(IM_COL32(205, 120, 255, 255), [](const WeatherLabSample& s) {
            return s.verticalMotion * 0.5f + 0.5f;
        }, 1.4f);
        plotCurve(IM_COL32(255, 120, 110, 255), [](const WeatherLabSample& s) {
            return s.convection / 1.2f;
        }, 1.4f);
        // Wind arrows along a lower band (direction + speed 0..20 m/s).
        for (size_t i = 4; i < prof.size(); i += 8) {
            const ImVec2 p = plotPoint(i, 0.08f);
            const float rad = glm::radians(prof[i].windDirDeg);
            const float len = 5.0f + 11.0f *
                std::clamp(prof[i].windSpeed / 20.0f, 0.0f, 1.0f);
            dl->AddLine(p, ImVec2(p.x + std::cos(rad) * len,
                                  p.y + std::sin(rad) * len),
                        IM_COL32(255, 230, 120, 230), 1.5f);
        }
        // Cloud base/top markers from the diagnostic coverage threshold.
        float cloudBase = -1.0f, cloudTop = -1.0f;
        for (const WeatherLabSample& s : prof) {
            if (s.cloudCoverage >= 0.45f) {
                if (cloudBase < 0.0f) cloudBase = s.altitudeM;
                cloudTop = s.altitudeM;
            }
        }
        if (cloudBase >= 0.0f) {
            const float xb = plotMin.x + (cloudBase / 12000.0f) *
                                      (plotMax.x - plotMin.x);
            const float xt = plotMin.x + (cloudTop / 12000.0f) *
                                      (plotMax.x - plotMin.x);
            dl->AddLine(ImVec2(xb, plotMin.y), ImVec2(xb, plotMax.y),
                        IM_COL32(220, 230, 245, 150), 1.0f);
            dl->AddLine(ImVec2(xt, plotMin.y), ImVec2(xt, plotMax.y),
                        IM_COL32(220, 230, 245, 150), 1.0f);
        }
        char title[192];
        if (cloudBase >= 0.0f) {
            std::snprintf(title, sizeof(title),
                "Vertical cross-section at (%.0f, %.0f km): cloud base %.1f km / top %.1f km",
                probeX, probeZ, cloudBase * 0.001f, cloudTop * 0.001f);
        } else {
            std::snprintf(title, sizeof(title),
                "Vertical cross-section at (%.0f, %.0f km): no cloud layer above threshold",
                probeX, probeZ);
        }
        dl->AddText(ImVec2(o.x + 6.0f, o.y + 2.0f),
                    IM_COL32(240, 244, 250, 240), title);
        dl->AddText(ImVec2(plotMin.x + 4.0f, plotMax.y - 18.0f),
                    IM_COL32(255, 180, 90, 235), "T");
        dl->AddText(ImVec2(plotMin.x + 18.0f, plotMax.y - 18.0f),
                    IM_COL32(90, 190, 255, 235), "RH");
        dl->AddText(ImVec2(plotMin.x + 42.0f, plotMax.y - 18.0f),
                    IM_COL32(238, 240, 246, 235), "Cloud");
        dl->AddText(ImVec2(plotMin.x + 84.0f, plotMax.y - 18.0f),
                    IM_COL32(90, 235, 160, 235), "Ppot");
        dl->AddText(ImVec2(plotMin.x + 122.0f, plotMax.y - 18.0f),
                    IM_COL32(205, 120, 255, 235), "Vert");
        dl->AddText(ImVec2(plotMin.x + 158.0f, plotMax.y - 18.0f),
                    IM_COL32(255, 120, 110, 235), "Conv");
        dl->AddText(ImVec2(plotMin.x + 194.0f, plotMax.y - 18.0f),
                    IM_COL32(255, 230, 120, 235), "Wind");
        ImGui::Dummy(ImVec2(crossW, crossH));
    }
    ImGui::EndChild();
}


} // namespace weather_ui
