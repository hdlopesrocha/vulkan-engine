#include "src/ui/widgets/weather/components/CloudWidget.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/world/weather/WeatherEvolution.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

CloudWidget::CloudWidget(CloudSettings& settingsRef,
                         weather::WeatherSystem* weatherSystem)
    : Widget("Cloud Layers", WidgetCategory::World, u8"\uf0c2"),
      settings(settingsRef), weather(weatherSystem) {}

void CloudWidget::setWeatherSystem(weather::WeatherSystem* weatherSystem) {
    weather = weatherSystem;
}

namespace {
// Full-width controls line up with the shared column packer.
constexpr float kSettingsColWidth = ImGuiComponents::kColumnWidth;
} // namespace

void CloudWidget::render() {
    // Same window setup as Settings: resizable, horizontal scrollbar only for
    // column overflow, mouse wheel never scrolls vertically.
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void CloudWidget::renderContent() {
    // ---- Sections: each must be self-contained (header + controls) so it can
    // ---- be moved as a whole into another column when the current one fills up.
    std::vector<ColumnSection> sections;
    sections.reserve(8);

    auto drawMorphology = [this](const char* tableId,
                                 CloudMorphologySettings& morphology) {
        ImGui::PushID(tableId);
        ImGuiComponents::FieldLabel(
            "Profile",
            "Morphology archetype: Cumulus, Towering Cumulus, Cumulonimbus,\n"
            "Stratocumulus, Stratus or Cirrus. Shapes the hierarchical SDF.");
        int profileIndex = std::clamp(
            static_cast<int>(morphology.profile), 0,
            kCloudMorphologyProfileCount - 1);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##Morphology Profile", &profileIndex,
                         kCloudMorphologyProfileNames,
                         kCloudMorphologyProfileCount)) {
            morphology.profile =
                static_cast<CloudMorphologyProfile>(profileIndex);
        }
        ImGuiComponents::SliderFloatField(
            "Formation Scale", &morphology.formationScale, 0.35f, 2.0f, "%.2f",
            "Overall formation footprint/spacing multiplier\n"
            "(0.35..2.0). Larger = broader, more connected formations.");
        ImGuiComponents::SliderFloatField(
            "Vertical Dev", &morphology.verticalDevelopment, 0.0f, 1.5f, "%.2f",
            "Vertical growth multiplier (0..1.5). Drives tower height and\n"
            "upper-level structure on top of the profile archetype.");
        ImGuiComponents::SliderFloatField(
            "Lobe Scale", &morphology.lobeScale, 0.4f, 1.8f, "%.2f",
            "Size of medium growth lobes and protrusions.");
        ImGuiComponents::SliderFloatField(
            "Complexity", &morphology.structuralComplexity, 0.0f, 1.0f, "%.2f",
            "Structural complexity (0..1): more growth lobes and secondary\n"
            "protrusions; 0 approaches a single smooth volume.");
        ImGuiComponents::SliderFloatField(
            "Anvil Dev", &morphology.anvilDevelopment, 0.0f, 1.0f, "%.2f",
            "High-altitude anvil spread (0..1). Applied by the Cumulonimbus\n"
            "profile; other profiles ignore it.");
        ImGuiComponents::SliderFloatField(
            "Edge Erosion", &morphology.edgeErosion, 0.0f, 1.0f, "%.2f",
            "Fine inward-only boundary erosion (0 = crisp, 1 = wispy).\n"
            "Density remains inside the conservative SDF envelope.");
        ImGuiComponents::SliderFloatField(
            "Internal Density", &morphology.internalDensityVariation,
            0.0f, 1.0f, "%.2f",
            "Core/periphery density contrast and internal variation\n"
            "(0 = uniform, 1 = strong dense cores and soft edges).");
        if (ImGui::SmallButton("Reset Profile Defaults")) {
            morphology = CloudMorphologySettings::forProfile(morphology.profile);
        }
        ImGuiComponents::TooltipOnHover(
            "Reset this tier's morphology parameters to the selected\n"
            "profile's sensible defaults.");
        ImGui::PopID();
    };

    // 0: Master
    sections.emplace_back([this]() {
        ImGui::Text("Master");
        ImGuiComponents::ColSeparator();
        ImGui::Checkbox("Clouds Enabled", &settings.enabled);
        ImGuiComponents::TooltipOnHover("Master toggle for volumetric clouds (sky + shadows + reflections).\nAlso gated by Settings 'Clouds' toggle; Minimal preset disables.");
        ImGuiComponents::FieldLabel("Density Scale", "Global extinction multiplier for all tiers.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Density Scale", &settings.densityScale, 0.0f, 3.0f, "%.2f");
        ImGuiComponents::FieldLabel("Shadow Strength", "How strongly clouds darken terrain/water/vegetation.\n0 = clouds visible but cast no shadow.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Shadow Strength", &settings.shadowStrength, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("How strongly clouds darken terrain/water/vegetation.\n0 = clouds visible but cast no shadow.");
        ImGuiComponents::FieldLabel("Exposure", "Cloud brightness multiplier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Exposure", &settings.exposure, 0.1f, 3.0f, "%.2f");
        ImGuiComponents::FieldLabel("Raymarch Steps", "Steps per slab in the fullscreen sky pass (equirect uses half).\nMore = denser, slower.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("##Raymarch Steps", &settings.raymarchSteps, 4, 24);
        ImGuiComponents::TooltipOnHover("Steps per slab in the fullscreen sky pass (equirect uses half).\nMore = denser, slower.");
        ImGuiComponents::FieldLabel("Light Steps", "Steps toward the sun per sample (self-shadowing inside clouds).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("##Light Steps", &settings.lightSteps, 1, 6);
        ImGuiComponents::TooltipOnHover("Steps toward the sun per sample (self-shadowing inside clouds).");
    });

    // 1: Low clouds (~2 km)
    sections.emplace_back([this, &drawMorphology]() {
        ImGui::Text("Low Clouds (~2 km)");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Stratus, stratocumulus, cumulus. Fog = low cloud at ground.");
        ImGui::Checkbox("Low Enabled", &settings.lowEnabled);
        ImGuiComponents::FieldLabel("Low Coverage", "0 = clear, 1 = overcast.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Low Coverage", &settings.lowCoverage, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::FieldLabel("Low Density", "Extinction multiplier for this tier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Low Density", &settings.lowDensity, 0.0f, 3.0f, "%.2f");
        ImGuiComponents::FieldLabel("Low Scale", "Horizontal feature scale (1/m). Smaller = larger cloud masses.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Low Scale", &settings.lowScale, 0.00005f, 0.002f, "%.6f");
        ImGuiComponents::TooltipOnHover("Horizontal feature scale (1/m). Smaller = larger cloud masses.");
        ImGuiComponents::FieldLabel("Low Base (m)", "Slab base height above origin.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Low Base (m)", &settings.lowBaseHeight, 0.0f, 4000.0f, "%.0f");
        ImGuiComponents::FieldLabel("Low Thick (m)", "Slab thickness.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Low Thick (m)", &settings.lowThickness, 50.0f, 1500.0f, "%.0f");
        ImGuiComponents::FieldLabel("Low Wind Mul", "Multiplier on global wind for this tier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Low Wind Mul", &settings.lowWindSpeedMul, 0.0f, 4.0f, "%.2f");
        drawMorphology("low", settings.lowMorphology);
    });

    // 2: Mid clouds (2-7 km)
    sections.emplace_back([this, &drawMorphology]() {
        ImGui::Text("Mid Clouds (2-7 km)");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Altocumulus, altostratus (water/ice mix).");
        ImGui::Checkbox("Mid Enabled", &settings.midEnabled);
        ImGuiComponents::FieldLabel("Mid Coverage", "0 = clear, 1 = overcast.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Mid Coverage", &settings.midCoverage, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::FieldLabel("Mid Density", "Extinction multiplier for this tier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Mid Density", &settings.midDensity, 0.0f, 3.0f, "%.2f");
        ImGuiComponents::FieldLabel("Mid Scale", "Horizontal feature scale (1/m).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Mid Scale", &settings.midScale, 0.00005f, 0.002f, "%.6f");
        ImGuiComponents::FieldLabel("Mid Base (m)", "Slab base height above origin.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Mid Base (m)", &settings.midBaseHeight, 2000.0f, 7000.0f, "%.0f");
        ImGuiComponents::FieldLabel("Mid Thick (m)", "Slab thickness.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Mid Thick (m)", &settings.midThickness, 100.0f, 2000.0f, "%.0f");
        ImGuiComponents::FieldLabel("Mid Wind Mul", "Multiplier on global wind for this tier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Mid Wind Mul", &settings.midWindSpeedMul, 0.0f, 5.0f, "%.2f");
        drawMorphology("mid", settings.midMorphology);
    });

    // 3: High clouds (5-13 km)
    sections.emplace_back([this, &drawMorphology]() {
        ImGui::Text("High Clouds (5-13 km)");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Cirrus, cirrocumulus, cirrostratus (ice crystals, streaky).");
        ImGui::Checkbox("High Enabled", &settings.highEnabled);
        ImGuiComponents::FieldLabel("High Coverage", "0 = clear, 1 = overcast.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##High Coverage", &settings.highCoverage, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::FieldLabel("High Density", "Extinction multiplier for this tier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##High Density", &settings.highDensity, 0.0f, 3.0f, "%.2f");
        ImGuiComponents::FieldLabel("High Scale", "Horizontal feature scale (1/m).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##High Scale", &settings.highScale, 0.00005f, 0.002f, "%.6f");
        ImGuiComponents::FieldLabel("High Base (m)", "Slab base height above origin.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##High Base (m)", &settings.highBaseHeight, 5000.0f, 13000.0f, "%.0f");
        ImGuiComponents::FieldLabel("High Thick (m)", "Slab thickness.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##High Thick (m)", &settings.highThickness, 100.0f, 2500.0f, "%.0f");
        ImGuiComponents::FieldLabel("High Wind Mul", "Multiplier on global wind for this tier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##High Wind Mul", &settings.highWindSpeedMul, 0.0f, 6.0f, "%.2f");
        drawMorphology("high", settings.highMorphology);
    });

    // 4: Wind / Animation
    sections.emplace_back([this]() {
        ImGui::Text("Wind / Animation");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("Wind Response", "Cloud drift gain on the shared wind field: the bulk motion integrates the same 3D fBm wind velocity the src/world/vegetation/water sample, with the local gust/tornado shear on top. 0 = clouds ignore wind.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Wind Response", &settings.windResponse, 0.0f, 10.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Cloud drift gain on the shared wind field: the bulk motion integrates the same 3D fBm wind velocity the src/world/vegetation/water sample, with the local gust/tornado shear on top. 0 = clouds ignore wind.");
        ImGuiComponents::FieldLabel("Time Scale", "Animation speed multiplier.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Time Scale", &settings.timeScale, 0.0f, 4.0f, "%.2f");
        ImGuiComponents::FieldLabel("Detail", "Edge erosion detail (second noise octave). 0 = smooth puffs.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Detail", &settings.detailStrength, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Edge erosion detail (second noise octave). 0 = smooth puffs.");
    });

    // 5: Lighting
    sections.emplace_back([this]() {
        ImGui::Text("Lighting");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::ColorEdit3Field("Cloud Tint", &settings.cloudTint.x,
            "Multiplies the final cloud radiance: the artist cloud colour.\n"
            "Warm white = sunny, grey-blue = rain/storm, cold blue = winter.\n"
            "The Season/Weather tabs drive this; edit here for a custom look.");
        ImGuiComponents::SliderFloatField(
            "Direct Light", &settings.directLightIntensity, 0.0f, 3.0f, "%.2f",
            "Sunlight scattering response inside the cloud (0 = no direct sun).");
        ImGuiComponents::SliderFloatField(
            "Scattering g", &settings.sunForwardG, -0.9f, 0.9f, "%.2f",
            "Henyey-Greenstein anisotropy: 0 = isotropic, >0 = forward\n"
            "scattering, <0 = backward. Profile scales it per cloud family.");
        ImGuiComponents::SliderFloatField(
            "Multiple Scatter", &settings.multipleScattering, 0.0f, 1.0f,
            "%.2f",
            "Optical-depth-dependent multi-order diffusion fill. Softens\n"
            "dense cores without raising uniform ambient.");
        ImGuiComponents::SliderFloatField(
            "Internal Atten", &settings.internalLightAttenuation, 0.0f, 2.5f,
            "%.2f",
            "Scales self-shadow optical depth in the sunlight/Moonlight\n"
            "marches (1 = physical, 0 = no internal shadowing).");
        ImGuiComponents::SliderFloatField(
            "Density Light", &settings.densityLightingResponse, 0.0f, 1.0f,
            "%.2f",
            "How strongly local density modulates direct vs diffuse\n"
            "light response.");
        ImGuiComponents::SliderFloatField(
            "Silver Lining", &settings.silverLining, 0.0f, 2.0f, "%.2f",
            "Forward-scattered brightening through thin cloud boundaries\n"
            "(derived from SDF thinness and sunlight transmittance).");
        ImGuiComponents::SliderFloatField(
            "Ambient Sky", &settings.ambientSkyContribution, 0.0f, 2.0f,
            "%.2f",
            "Sky/altitude-dependent ambient illumination (horizon vs zenith\n"
            "sky, with physical atmosphere tint when enabled).");
        ImGuiComponents::SliderFloatField(
            "Ambient Boost", &settings.ambientBoost, 0.0f, 1.0f, "%.2f",
            "Existing ambient lift multiplier inside clouds.");
        ImGuiComponents::SliderFloatField(
            "Moonlight", &settings.moonlightContribution, 0.0f, 2.0f, "%.2f",
            "Derived physical Moonlight scattering contribution at night.");
        ImGuiComponents::SliderFloatField(
            "Lightning", &settings.lightningIllumination, 0.0f, 3.0f, "%.2f",
            "Localized storm-lightning illumination inside cloud volumes.");
        ImGui::TextDisabled("Cloud Shadows");
        ImGuiComponents::SliderFloatField(
            "Shadow Depth", &settings.cloudShadowOpticalDepth, 0.0f, 2.0f,
            "%.2f",
            "Optical-depth multiplier for cloud shadows: thicker/denser\n"
            "clouds and lower sun attenuate more; 0 = no shadow darkening.");
        ImGuiComponents::SliderFloatField(
            "Shadow Floor", &settings.cloudShadowOverlapFloor, 0.0f, 0.5f,
            "%.2f",
            "Minimum fair-weather transmittance under overlapping cloud\n"
            "layers, preventing completely black terrain in storms.");
    });

    // 6: Dynamic weather / cloud evolution (Phase 3)
    sections.emplace_back([this]() {
        ImGui::Text("Weather Evolution");
        ImGuiComponents::ColSeparator();
        if (!weather) {
            ImGui::TextWrapped(
                "Bind a scene WeatherSystem to edit dynamic cloud evolution.");
            return;
        }
        WeatherEvolution& evolution = weather->weatherEvolution();
        WeatherEvolutionSettings& es = evolution.settings();
        const WeatherEvolutionState& st = evolution.state();
        ImGui::PushID("weather-evolution");

        const char* modeNames[kWeatherEvolutionModeCount]{};
        for (int i = 0; i < kWeatherEvolutionModeCount; ++i) {
            modeNames[i] = weatherEvolutionModeDisplayName(
                static_cast<WeatherEvolutionMode>(i));
        }
        int modeIndex = std::clamp(static_cast<int>(es.mode), 0,
                                   kWeatherEvolutionModeCount - 1);
        ImGuiComponents::FieldLabel(
            "Mode",
            "Disabled = legacy weather; Natural = conditions evolve from the\n"
            "boundary conditions; Assisted = include user interventions;\n"
            "Direct Override = forced experimental conditions.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##Evolution Mode", &modeIndex, modeNames,
                         kWeatherEvolutionModeCount)) {
            es.mode = static_cast<WeatherEvolutionMode>(modeIndex);
            weather->applyWeatherEvolutionSettings(es, false);
        }

        static int scenarioChoice = 0;
        scenarioChoice = std::clamp(scenarioChoice, 0,
                                    kWeatherScenarioCount - 1);
        ImGuiComponents::FieldLabel(
            "Scenario",
            "Select evolving starting conditions (not a frozen look).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::Combo("##Weather Scenario", &scenarioChoice,
                     kWeatherScenarioNames,
                     kWeatherScenarioCount);
        if (ImGui::SmallButton("Apply Scenario (Reset)")) {
            WeatherEvolutionSettings next = es;
            applyWeatherScenario(
                static_cast<WeatherScenario>(scenarioChoice), next);
            weather->applyWeatherEvolutionSettings(next, true);
        }
        ImGuiComponents::TooltipOnHover(
            "Apply the selected scenario as evolving initial conditions\n"
            "and reset the evolution state.");

        ImGuiComponents::SliderFloatField(
            "Evo Time Scale", &es.timeScale, 0.0f, 20.0f, "%.2fx",
            "Simulated seconds per real second for the fixed-step evolution.");
        ImGuiComponents::SliderFloatField(
            "Fixed Step", &es.fixedStepSeconds, 0.05f, 2.0f, "%.2fs",
            "Fixed deterministic evolution step (frame-rate independent).");
        bool paused = weather->simulationPaused();
        if (ImGui::Checkbox("Pause Simulation", &paused)) {
            weather->setSimulationPaused(paused);
        }
        if (ImGui::SmallButton("Reset Evolution")) {
            weather->resetWeatherEvolution();
        }
        ImGuiComponents::TooltipOnHover(
            "Reset altitude/cloud/front/storm state to the current settings'\n"
            "initial conditions.");
        int seedLow = static_cast<int>(es.seed & 0x7fffffffull);
        ImGuiComponents::FieldLabel("Seed", "Deterministic evolution RNG seed.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::InputInt("##Evolution Seed", &seedLow)) {
            es.seed = static_cast<uint64_t>(
                          static_cast<uint32_t>(seedLow) & 0x7fffffffu) |
                      1ull;
            weather->applyWeatherEvolutionSettings(es, false);
        }

        ImGui::TextDisabled("Atmospheric Conditions");
        ImGuiComponents::SliderFloatField(
            "Humidity", &es.humidity, 0.0f, 1.0f, "%.2f",
            "Relative humidity boundary condition (0 dry, 1 saturated).");
        ImGuiComponents::SliderFloatField(
            "Temp Offset", &es.temperatureOffsetC, -20.0f, 20.0f, "%.1f C",
            "Offset added to the ambient/climate temperature.");
        ImGuiComponents::SliderFloatField(
            "Pressure Offset", &es.pressureOffsetHpa, -80.0f, 80.0f, "%.0f hPa",
            "Offset added to standard pressure (1013 hPa).");
        ImGuiComponents::SliderFloatField(
            "Stability", &es.stability, 0.0f, 1.0f, "%.2f",
            "Atmospheric stability: 0 unstable/convective, 1 stable.");
        ImGuiComponents::SliderFloatField(
            "Vertical Motion", &es.verticalMotion, -1.0f, 1.0f, "%.2f",
            "Manual vertical-motion bias (updraft > 0, downdraft < 0).");
        ImGuiComponents::SliderFloatField(
            "Convection", &es.convectiveActivity, 0.0f, 1.5f, "%.2f",
            "Convective activity driving towers and storm growth.");
        ImGuiComponents::SliderFloatField(
            "Wind Shear", &es.windShear, 0.0f, 1.5f, "%.2f",
            "Vertical wind shear/outflow parameter.");

        ImGui::TextDisabled("Development & Precipitation");
        ImGuiComponents::SliderFloatField(
            "Formation Rate", &es.cloudFormationRate, 0.1f, 4.0f, "%.2f",
            "Cloud-water formation rate.");
        ImGuiComponents::SliderFloatField(
            "Growth Rate", &es.cloudGrowthRate, 0.1f, 4.0f, "%.2f",
            "Cloud development / vertical organisation growth rate.");
        ImGuiComponents::SliderFloatField(
            "Dissipation Rate", &es.cloudDissipationRate, 0.1f, 4.0f, "%.2f",
            "Evaporation / structural dissipation rate.");
        ImGuiComponents::SliderFloatField(
            "Precip Potential", &es.precipitationPotential, 0.0f, 1.0f,
            "%.2f", "Precipitation efficiency potential (requires cloud water).");
        ImGuiComponents::SliderFloatField(
            "Storm Development", &es.stormDevelopment, 0.0f, 1.0f, "%.2f",
            "Convective storm development potential.");
        ImGui::Checkbox("Auto Precipitation", &es.autoPrecipitation);
        ImGuiComponents::TooltipOnHover(
            "Let the evolution drive the existing precipitation/lightning\n"
            "targets when automatic precipitation is active.");

        ImGui::TextDisabled("Front / Storm Cell");
        ImGui::Checkbox("Front Enabled", &es.frontEnabled);
        if (es.frontEnabled) {
            ImGuiComponents::SliderFloatField(
                "Front Dir", &es.frontDirectionDeg, -180.0f, 180.0f, "%.0f deg",
                "Front normal direction in world XZ (degrees).");
            ImGuiComponents::SliderFloatField(
                "Front Speed", &es.frontSpeedKmh, 0.0f, 150.0f, "%.0f km/h",
                "Front propagation speed along its normal.");
            ImGuiComponents::SliderFloatField(
                "Front Width", &es.frontWidthKm, 10.0f, 600.0f, "%.0f km",
                "Front influence half-width.");
            ImGuiComponents::SliderFloatField(
                "Front Strength", &es.frontStrength, 0.0f, 1.0f, "%.2f",
                "Front humidity/convection/coverage influence.");
        }
        ImGui::Checkbox("Storm Enabled", &es.stormEnabled);
        if (es.stormEnabled) {
            ImGuiComponents::SliderFloatField(
                "Storm Radius", &es.stormRadiusKm, 20.0f, 800.0f, "%.0f km",
                "Storm-cell spatial influence radius.");
            ImGuiComponents::SliderFloatField(
                "Storm Init", &es.stormInitialStrength, 0.0f, 1.0f, "%.2f",
                "Initial storm strength on reset (then evolves).");
        }
        es.sanitize();

        ImGui::TextWrapped(
            "Stage: %s | H %.0f%% | T %.1f C | P %.0f hPa",
            weatherEvolutionStageDisplayName(st.stage),
            st.humidity * 100.0f, st.temperatureC, st.pressureHpa);
        ImGui::TextWrapped(
            "Wind %.1f,%.1f m/s | Conv %.2f | Dev %.2f | Rain %.2f | Storm %.2f | Vis %.1f km",
            st.windX, st.windZ, st.convection, st.cloudDevelopment,
            st.precipitationRate, st.stormIntensity, st.visibilityKm);
        ImGui::TextWrapped(
            "Front %.0f km / %.2f | Storm cell %.0f,%.0f km",
            st.frontPositionKm, st.frontStrength,
            st.stormCenterXKm, st.stormCenterZKm);
        ImGui::PopID();
    });

    // 7: Multi-scale LOD (Phase 5)
    sections.emplace_back([this]() {
        ImGui::Text("Scale LOD");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::SliderFloatField(
            "Feature Pixels", &settings.lodFeaturePixels, 0.25f, 12.0f,
            "%.2f px",
            "Projected feature-size threshold in pixels. Features covering\n"
            "fewer pixels fade smoothly; larger far clouds keep detail.");
        ImGuiComponents::SliderFloatField(
            "Transition Width", &settings.lodTransitionWidth, 0.1f, 1.8f,
            "%.2f",
            "Half-width of the smooth LOD transition band (wider = gentler,\n"
            "more temporally stable; narrow = sharper transition).");
        ImGuiComponents::SliderFloatField(
            "Close Detail", &settings.lodCloseDetail, 0.05f, 1.0f, "%.2f",
            "How far close-up micro protrusions / fine erosion persist with\n"
            "distance (1 = full detail over a larger range).");
        ImGuiComponents::SliderFloatField(
            "Medium Detail", &settings.lodMediumDetail, 0.05f, 1.0f, "%.2f",
            "How far meso growth lobes/towers stay resolved (1 = keep\n"
            "secondary convective lobes farther away).");
        ImGuiComponents::SliderFloatField(
            "Distant Quality", &settings.lodDistantQuality, 0.0f, 1.0f,
            "%.2f",
            "Simplification authority at long range: 0 drops meso/micro/fine\n"
            "sooner, 1 preserves more detail farther away.");
        ImGuiComponents::SliderFloatField(
            "Shadow Detail", &settings.shadowDetail, 0.0f, 1.0f, "%.2f",
            "Stable shadow silhouette detail (meso contribution; micro/fine\n"
            "are never used for projected shadows).");
        ImGui::TextWrapped(
            "LOD is a continuous projected-pixel filter over the same\n"
            "hierarchical volumes: macro/anvil always remain, meso/micro\n"
            "collapse smoothly into parents, fine noise is band-limited.\n"
            "Debug views: 189 factors, 190 projected pixels, 191 transition\n"
            "bands, 192 hierarchy.");
    });

    // ---- Packing: best-fit over the last frame's measured section heights.
    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {260.0f, 720.0f, 720.0f,
                                                 720.0f, 220.0f, 540.0f,
                                                 760.0f, 520.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);
}
