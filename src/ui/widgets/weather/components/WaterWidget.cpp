#include "src/ui/widgets/weather/components/WaterWidget.hpp"
#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/world/weather/WaterProfiles.hpp"

WaterWidget::WaterWidget(WaterRenderer* renderer_, std::vector<WaterSettings>* params_)
    : Widget("Water Appearance", WidgetCategory::World, u8"\uf043"), renderer(renderer_), params(params_) {
    open_ = false;
}

void WaterWidget::render() {
    if (!renderer || !params) return;

    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void WaterWidget::renderContent() {

    if (!renderer || !params) return;

    uint32_t count = static_cast<uint32_t>(params->size());
    if (count == 0) return;
    if (currentLayer < 0) currentLayer = 0;
    if ((uint32_t)currentLayer >= count) currentLayer = static_cast<int>(count - 1);

    WaterSettings &layerParams = (*params)[currentLayer];
    WaterProfiles::clamp(layerParams);

    std::vector<ColumnSection> sections;
    sections.reserve(16);

    sections.push_back({[&]() {
        ImGui::Text("Water Layer");
        ImGuiComponents::ColSeparator();
        if (count > 1) {
            ImGui::Text("Layer %d / %d", currentLayer, static_cast<int>(count - 1));
            if (ImGui::Button("Prev") && currentLayer > 0) { currentLayer--; }
            ImGui::SameLine();
            if (ImGui::Button("Next") && currentLayer + 1 < static_cast<int>(count)) { currentLayer++; }
            ImGuiComponents::FieldLabel("Layer Index", "Water layer to edit (0-based).");
            ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
            ImGui::PushID("Layer Index");
            ImGui::SliderInt("##v", &currentLayer, 0, static_cast<int>(count - 1));
            ImGui::PopID();
        } else {
            ImGui::TextWrapped("Single water layer (index 0).");
        }
        WaterSettings& lp = (*params)[currentLayer];
        int profileIndex = static_cast<int>(lp.environmentProfile);
        if (ImGuiComponents::ComboField("Environment Profile", &profileIndex,
                kWaterEnvironmentProfileNames,
                static_cast<int>(kWaterEnvironmentProfileCount),
                "Load a complete coherent water environment preset (waves, shoreline, "
                "optics, foam, flow, rain/wind response). Every value stays editable "
                "after loading. Custom keeps the current authored values.")) {
            WaterProfiles::apply(lp, waterEnvironmentProfileFromInt(profileIndex),
                                 lp.subProfile);
        }
        int subIndex = static_cast<int>(lp.subProfile);
        if (ImGuiComponents::ComboField("Sub-Profile", &subIndex,
                kWaterSubProfileNames, static_cast<int>(kWaterSubProfileCount),
                "Optional characteristic applied on top of the environment profile "
                "(rocky/sandy coast, calm/breeze/strong lake, sea regional character, "
                "fast/wide/shallow rocky river, cascade/plunge waterfall).")) {
            WaterProfiles::apply(lp, lp.environmentProfile,
                                 waterSubProfileFromInt(subIndex));
        }
        if (ImGuiComponents::ButtonField("Reset to Profile",
                ImVec2(ImGuiComponents::kColumnWidth, 0.0f),
                "Reload the selected environment profile + sub-profile preset.")) {
            WaterProfiles::apply(lp, lp.environmentProfile, lp.subProfile);
        }
        ImGui::TextWrapped("%s", WaterProfiles::summary(lp.environmentProfile));
    }});

    sections.push_back({[&]() {
        ImGui::Text("Environment");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Colour, depth fade, transparency, absorption, turbidity "
                           "and scattering. Manual colour controls remain authoritative.");
        ImGuiComponents::ColorEdit3Field("Deep Water Color", &layerParams.waterColor.x,
            "Deep-water colour tint (fades with depth and weather tint).");
        ImGuiComponents::ColorEdit3Field("Shallow Color", &layerParams.shallowColor.x,
            "Shallow-water colour mixed toward the deep colour over Shallow Color Depth.");
        ImGuiComponents::SliderFloatField("Shallow Color Depth (m)", &layerParams.shallowColorDepth, 0.0f, 32.0f, "%.2f",
            "Depth over which shallowColor blends into the deep waterColor. 0 = legacy single tint.");
        ImGuiComponents::SliderFloatField("Tint Shore Fade (m)", &layerParams.tintShoreFadeDepth, 0.0f, 8.0f, "%.2f",
            "Water depth over which the tint fades to 0 at the waterline.");
        ImGuiComponents::SliderFloatField("Transparency", &layerParams.transparency, 0.0f, 1.0f);
        ImGuiComponents::SliderFloatField("Water Tint", &layerParams.waterTint, 0.0f, 1.0f);
        ImGuiComponents::SliderFloatField("Depth Falloff", &layerParams.depthFalloff, 0.0f, 4.0f, "%.3f");
        ImGuiComponents::SliderFloat3Field("Absorption (RGB)", &layerParams.absorption.x, 0.0f, 2.0f, "%.3f",
            "Beer-Lambert absorption coefficients per unit scale (red absorbs fastest in clear water).");
        ImGuiComponents::SliderFloatField("Absorption Scale", &layerParams.absorptionScale, 0.0f, 4.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Turbidity", &layerParams.turbidity, 0.0f, 1.0f, "%.3f",
            "Suspended particle turbidity: hides the bed and shifts toward the turbidity colour.");
        ImGuiComponents::ColorEdit3Field("Turbidity Color", &layerParams.turbidityColor.x,
            "Sediment/suspended-particle scattering colour (brown river, green coast, grey storm).");
        ImGuiComponents::SliderFloatField("Suspended Particles", &layerParams.suspendedParticleDensity, 0.0f, 4.0f, "%.3f",
            "Per-metre suspended-particle density/extinction.");
        ImGuiComponents::SliderFloatField("Underwater Visibility (m)", &layerParams.underwaterVisibility, 0.0f, 128.0f, "%.1f",
            "Exponential visibility limit for the refracted water column. 0 = legacy unlimited.");
        ImGuiComponents::ColorEdit3Field("Scatter Color", &layerParams.scatteringColor.x,
            "Body/volumetric scattering tint.");
        ImGuiComponents::SliderFloatField("Scatter Scale", &layerParams.scatteringScale, 0.0f, 4.0f, "%.2f");
    }});

    sections.push_back({[&]() {
        ImGui::Text("Waves");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Multi-scale analytic Gerstner spectrum: large swell, wind "
                           "waves, ripples and high-frequency detail, plus cross-swell, "
                           "directional spread and wave groups driven by the shared wind.");
        ImGuiComponents::CheckboxField("Enable Waves", &layerParams.enableWaves,
            "Master toggle for wind/spectral wave displacement and normal detail.");
        int modelIndex = static_cast<int>(layerParams.waveSpectrumModel);
        if (ImGuiComponents::ComboField("Spectrum Model", &modelIndex,
                kWaterWaveSpectrumModelNames,
                static_cast<int>(kWaterWaveSpectrumModelCount),
                "Legacy = original single Gerstner swell. Pierson-Moskowitz / JONSWAP / "
                "Phillips redistribute the explicit band energies analytically (no FFT).")) {
            layerParams.waveSpectrumModel = waterWaveSpectrumModelFromInt(modelIndex);
        }
        ImGuiComponents::SliderIntField("Wave Component Count", &layerParams.waveComponentCount, 1, 4,
            "%d", "Number of active spectral bands (swell, wind waves, ripples, detail).");
        ImGuiComponents::SliderFloatField("Wave Height (m)", &layerParams.waveAmplitude, 0.0f, 64.0f, "%.2f",
            "Overall authored wave height in metres, scaled by the wind response below.");
        ImGuiComponents::SliderFloatField("Wave Speed (m/s)", &layerParams.waveSpeed, 0.0f, 40.0f, "%.2f",
            "Legacy single-band phase speed and fallback for band 0.");
        ImGuiComponents::SliderFloatField("Wave Period (m)", &layerParams.wavePeriod, 5.0f, 4096.0f, "%.1f",
            "Legacy crest spacing / fallback for band 0 wavelength.",
            ImGuiSliderFlags_Logarithmic);
        ImGuiComponents::SliderFloatField("Wave Steepness", &layerParams.waveSteepness, 0.0f, 0.95f, "%.2f",
            "Gerstner pinch Q: crests sharpen and lean forward; 0 = sine.");
        ImGuiComponents::SliderFloatField("Crest Sharpness", &layerParams.waveCrestSharpness, 1.0f, 4.0f, "%.2f",
            "Exponent on the wave profile (1 = plain Gerstner, higher = spikier crests).");
        ImGuiComponents::SliderFloatField("Wave Direction (deg)", &layerParams.shoreWaveAngle, 0.0f, 360.0f, "%.1f",
            "Fallback/current-relative propagation direction: 0=+Z, 90=+X, 180=-Z, 270=-X.");
        ImGuiComponents::SliderFloatField("Directional Spread (rad)", &layerParams.waveDirectionalSpread, 0.0f, 1.5f, "%.2f",
            "Angular spread of the spectral side lobes: irregular crests instead of parallel lines.");
        ImGuiComponents::SliderFloatField("Cross-Swell Ratio", &layerParams.waveCrossSwellRatio, 0.0f, 1.0f, "%.2f",
            "Amplitude of an independent rotated cross-swell train relative to the main swell.");
        ImGuiComponents::SliderFloatField("Cross-Swell Angle (deg)", &layerParams.waveCrossSwellAngleDeg, -180.0f, 180.0f, "%.1f");
        ImGuiComponents::SliderFloatField("Wave Grouping", &layerParams.waveGrouping, 0.0f, 1.0f, "%.2f",
            "Slow wave-group envelope modulation (sets of larger and smaller waves).");
        ImGuiComponents::SliderFloatField("Phase Variation", &layerParams.wavePhaseVariation, 0.0f, 1.0f, "%.2f",
            "Deterministic phase warp that breaks repeating sine patterns.");
        ImGui::TextUnformatted("Per-Band Spectrum");
        ImGuiComponents::SliderIntField("Band Index", &selectedWaveBand, 0, 3);
        selectedWaveBand = std::clamp(selectedWaveBand, 0, 3);
        WaterWaveBand& band = layerParams.waveBands[static_cast<size_t>(selectedWaveBand)];
        ImGuiComponents::SliderFloatField("Band Wavelength (m)", &band.wavelength, 0.2f, 2048.0f, "%.2f",
            "Component wavelength in metres.", ImGuiSliderFlags_Logarithmic);
        ImGuiComponents::SliderFloatField("Band Amplitude", &band.amplitude, 0.0f, 4.0f, "%.3f",
            "Relative amplitude weight multiplied by Wave Height.");
        ImGuiComponents::SliderFloatField("Band Speed (m/s)", &band.speed, -1.0f, 80.0f, "%.2f",
            "Phase speed; <= 0 uses deep-water dispersion sqrt(g/k).");
        ImGuiComponents::SliderFloatField("Band Steepness", &band.steepness, 0.0f, 0.92f, "%.2f");
        ImGuiComponents::SliderFloatField("Band Direction (deg)", &band.directionOffsetDeg, -180.0f, 180.0f, "%.1f",
            "Direction offset from the local wind/wave direction.");
        ImGuiComponents::SliderFloatField("Band Spread (rad)", &band.spread, 0.0f, 1.5f, "%.2f");
        ImGuiComponents::SliderFloatField("Band Phase (rad)", &band.phase, -12.0f, 12.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Band Weight", &band.weight, 0.0f, 2.0f, "%.2f",
            "Environmental (wind/weather) amplitude response weight.");
        ImGui::TextUnformatted("Wind Drive");
        ImGuiComponents::SliderFloatField("Wind Response", &layerParams.windWaveResponse, 0.0f, 1.0f, "%.2f",
            "1 = wind speed scales wave height (calm air = flat); 0 = constant authored height.");
        ImGuiComponents::SliderFloatField("Wind Reference (m/s)", &layerParams.windWaveReference, 1.0f, 40.0f, "%.1f",
            "Wind speed at which the saturating amplitude response reaches ~63%.");
        ImGuiComponents::SliderFloatField("Wind Direction Influence", &layerParams.waveWindDirectionInfluence, 0.0f, 1.0f, "%.2f",
            "How strongly the local shared wind steers wave direction (0 = authored direction).");
        ImGuiComponents::SliderFloatField("Wind Spread Influence", &layerParams.waveWindSpreadInfluence, 0.0f, 2.0f, "%.2f",
            "How much wind speed adds angular spread.");
        ImGuiComponents::SliderFloatField("Shallow Blend (m)", &layerParams.windWaveShallowBlend, 0.0f, 400.0f, "%.1f",
            "Legacy shallow direction/magnitude blend depth (0 = derive from shore fade).");
        ImGuiComponents::SliderFloatField("Shore Gradient Step", &layerParams.shoreGradientStep, 0.0f, 64.0f, "%.1f",
            "Legacy screen-texel shore gradient sampling step.");
    }});

    sections.push_back({[&]() {
        ImGui::Text("Shoreline");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::SliderFloatField("Shoaling Strength", &layerParams.shoreShoalingStrength, 0.0f, 1.0f, "%.2f",
            "Green's-law-like height growth/bending in shallow water before breaking.");
        ImGuiComponents::SliderFloatField("Breaking Depth (m)", &layerParams.shoreBreakingDepth, 0.1f, 16.0f, "%.2f",
            "Local water depth where waves steepen/break into whitewater.");
        ImGuiComponents::SliderFloatField("Breaking Steepness", &layerParams.shoreBreakingSteepness, 0.05f, 1.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Refraction Strength", &layerParams.shoreRefractionStrength, 0.0f, 1.0f, "%.2f",
            "Bends wave crests toward the shore direction in shallow water.");
        ImGuiComponents::SliderFloatField("Run-Up Height (m)", &layerParams.shoreRunupHeight, 0.0f, 4.0f, "%.2f",
            "Swash run-up excursion up the shoreline (0 = legacy contact line).");
        ImGuiComponents::SliderFloatField("Backwash Strength", &layerParams.shoreBackwashStrength, 0.0f, 1.0f, "%.2f",
            "Strength of the retreating backwash sheet/foam.");
        ImGuiComponents::SliderFloatField("Swash Period (s)", &layerParams.shoreSwashPeriod, 1.0f, 30.0f, "%.1f",
            "Period of the run-up/backwash and secondary wave cycle.");
        ImGuiComponents::SliderFloatField("Secondary Wave", &layerParams.shoreSecondaryWave, 0.0f, 1.0f, "%.2f",
            "Irregular secondary bores/spacing in the surf zone.");
        ImGuiComponents::SliderFloatField("Wet Sand Foam", &layerParams.shoreWetSandFoam, 0.0f, 1.0f, "%.2f",
            "Trailing wet/foam band left behind the run-up/backwash.");
        ImGuiComponents::SliderFloatField("Shore Foam Strength", &layerParams.foamShoreStrength, 0.0f, 2.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Contact Width (m)", &layerParams.foamContactWidth, 0.05f, 32.0f, "%.2f",
            "Depth band of the final foam line where water meets solid.");
        ImGuiComponents::SliderFloatField("Contact Amount", &layerParams.foamContactAmount, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Contact Opacity", &layerParams.foamContactAlpha, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Contact Pulse Floor", &layerParams.foamContactFloor, 0.0f, 1.0f, "%.3f");
    }});

    sections.push_back({[&]() {
        ImGui::Text("Surface Detail");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::SliderFloatField("Ripple Height (m)", &layerParams.rippleHeight, 0.0f, 4.0f, "%.3f",
            "Height of the per-pixel ripple field; the shading normal derives from it.");
        ImGuiComponents::SliderFloatField("Ripple Scale", &layerParams.surfaceRippleScale, 0.1f, 8.0f, "%.2f",
            "Spatial frequency multiplier of the ripple field.");
        ImGuiComponents::SliderFloatField("Ripple Intensity", &layerParams.surfaceRippleIntensity, 0.0f, 3.0f, "%.2f",
            "Ripple height/roughness multiplier.");
        ImGuiComponents::SliderFloatField("Small Wave Detail", &layerParams.smallWaveDetail, 0.0f, 2.5f, "%.2f",
            "Finest spectral band / micro-chop detail factor.");
        ImGuiComponents::SliderFloatField("Surface Roughness", &layerParams.surfaceRoughness, 0.0f, 1.0f, "%.2f",
            "Reflection/refraction micro-roughness driven by wind response.");
        ImGuiComponents::SliderFloatField("Noise Period", &layerParams.noisePeriod, 0.25f, 4096.0f, "%.3f",
            "Chop/ripple feature period (world units).", ImGuiSliderFlags_Logarithmic);
        ImGuiComponents::SliderIntField("Noise Octaves", &layerParams.noiseOctaves, 1, 8);
        ImGuiComponents::SliderFloatField("Noise Persistence", &layerParams.noisePersistence, 0.1f, 0.9f);
        ImGuiComponents::SliderFloatField("Noise Lacunarity", &layerParams.noiseLacunarity, 1.0f, 4.0f);
        ImGuiComponents::SliderFloatField("Noise Time Speed", &layerParams.noiseTimeSpeed, 0.0f, 5.0f);
    }});

    sections.push_back({[&]() {
        ImGui::Text("Foam");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::CheckboxField("Enable Foam", &layerParams.enableFoam);
        ImGuiComponents::ColorEdit3Field("Foam Color", &layerParams.foamColor.x);
        ImGuiComponents::SliderFloatField("Foam Amount", &layerParams.foamColorAmount, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Whitecap Threshold", &layerParams.foamWhitecapThreshold, 0.0f, 1.0f, "%.3f",
            "Steepness/height threshold for open-water wind whitecaps.");
        ImGuiComponents::SliderFloatField("Whitecap Strength", &layerParams.foamWhitecapStrength, 0.0f, 1.0f, "%.3f",
            "Open-water whitecap amount (independent of the shore mask).");
        ImGuiComponents::SliderFloatField("Breaking Strength", &layerParams.foamBreakingStrength, 0.0f, 1.0f, "%.3f",
            "Breaking/curling crest whitewater amount.");
        ImGuiComponents::SliderFloatField("Turbulence Foam", &layerParams.foamTurbulenceStrength, 0.0f, 1.0f, "%.3f",
            "Flow/rapids/waterfall/obstacle turbulence foam.");
        ImGuiComponents::SliderFloatField("Foam Spread", &layerParams.foamSpread, 0.1f, 3.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Splash Strength", &layerParams.foamSplashStrength, 0.0f, 1.0f, "%.3f",
            "Rain/waterfall splash whitewater amount.");
        ImGuiComponents::SliderFloatField("Crest Threshold", &layerParams.foamCrestThreshold, 0.0f, 0.99f, "%.3f");
        ImGuiComponents::SliderFloatField("Trail Lag", &layerParams.foamTrailPhase, 0.0f, 2.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Foam Decay", &layerParams.foamDecay, 0.0f, 0.5f, "%.4f");
        ImGuiComponents::SliderFloatField("Foam Edge", &layerParams.foamEdge, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Foam Coverage", &layerParams.foamCoverage, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Foam Noise Period", &layerParams.foamNoisePeriod, 1.0f, 4096.0f, "%.2f",
            "Foam breakup feature period (world units).", ImGuiSliderFlags_Logarithmic);
        ImGuiComponents::SliderFloatField("Foam Noise Speed", &layerParams.foamNoiseSpeed, 0.0f, 2.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Foam Noise Amount", &layerParams.foamNoiseAmount, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Foam Mask Floor", &layerParams.foamMaskFloor, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Foam Diffuse Floor", &layerParams.foamDiffuseFloor, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Foam Ambient", &layerParams.foamAmbient, 0.0f, 1.0f, "%.3f");
    }});

    sections.push_back({[&]() {
        ImGui::Text("Optical");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::CheckboxField("Enable Reflection", &layerParams.enableReflection);
        ImGuiComponents::SliderFloatField("Reflection Strength", &layerParams.reflectionStrength, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Fresnel Power", &layerParams.fresnelPower, 1.0f, 10.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Fresnel F0", &layerParams.fresnelF0, 0.0f, 0.25f, "%.3f",
            "Normal-incidence reflectance (physical water ~0.02).");
        ImGuiComponents::CheckboxField("Uniform Reflection (no Fresnel)", &layerParams.uniformReflection);
        ImGuiComponents::SliderFloatField("Reflection Roughness", &layerParams.reflectionRoughness, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Refraction Roughness", &layerParams.refractionRoughness, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Specular Intensity", &layerParams.specularIntensity, 0.0f, 10.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Specular Power", &layerParams.specularPower, 8.0f, 512.0f, "%.0f");
        ImGuiComponents::SliderFloatField("Glitter Intensity", &layerParams.glitterIntensity, 0.0f, 5.0f, "%.3f");
        ImGuiComponents::CheckboxField("Enable Refraction", &layerParams.enableRefraction);
        ImGuiComponents::SliderFloatField("Refraction Strength", &layerParams.refractionStrength, 0.0f, 1.0f);
        ImGuiComponents::SliderFloatField("Water IOR", &layerParams.ior, 1.0f, 1.6f, "%.3f");
        ImGuiComponents::SliderFloatField("Max Thickness (m)", &layerParams.maxThickness, 1.0f, 512.0f, "%.1f");
        ImGuiComponents::SliderFloatField("Shore Fade Depth", &layerParams.shoreFadeDepth, 0.0f, 2.0f, "%.2f");
        ImGuiComponents::ColorEdit3Field("Caustic Color", &layerParams.causticColor.x);
        ImGuiComponents::SliderFloatField("Caustic Intensity", &layerParams.causticIntensity, 0.0f, 4.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Caustic Softness", &layerParams.causticSoftness, 0.02f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Caustic Depth Scale", &layerParams.causticDepthScale, 0.0f, 4.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Caustic Speed", &layerParams.causticSpeed, 0.0f, 4.0f, "%.2f");
        ImGuiComponents::CheckboxField("Enable Volumetric", &layerParams.enableVolumetric);
        ImGuiComponents::ColorEdit3Field("Volumetric Color", &layerParams.volumetricColor.x);
        ImGuiComponents::SliderFloatField("Volumetric Strength", &layerParams.volumetricStrength, 0.0f, 2.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Volumetric Density", &layerParams.volumetricDensity, 0.0f, 2.0f, "%.4f");
        ImGuiComponents::SliderFloatField("Volumetric Anisotropy", &layerParams.volumetricPhaseG, -0.95f, 0.95f, "%.3f");
        ImGuiComponents::CheckboxField("Enable Blur", &layerParams.enableBlur);
        ImGuiComponents::SliderFloatField("Blur Max Radius (px)", &layerParams.blurRadius, 0.0f, 32.0f, "%.1f");
        ImGuiComponents::SliderFloatField("Blur Depth Rate (px/m)", &layerParams.blurDepthScale, 0.0f, 4.0f, "%.3f");
    }});

    sections.push_back({[&]() {
        ImGui::Text("Flow");
        ImGuiComponents::ColSeparator();
        int flowIndex = static_cast<int>(layerParams.flowMode);
        if (ImGuiComponents::ComboField("Flow Mode", &flowIndex,
                kWaterFlowModeNames, static_cast<int>(kWaterFlowModeCount),
                "Still = wind waves only. River = dominant current + chop + sediment. "
                "Rapids = steep fast turbulent flow. Waterfall = steep/vertical sheet flow.")) {
            layerParams.flowMode = waterFlowModeFromInt(flowIndex);
        }
        ImGuiComponents::SliderFloatField("Flow Speed (m/s)", &layerParams.flowSpeed, 0.0f, 20.0f, "%.2f",
            "Dominant current speed used for advection, chop and foam.");
        ImGuiComponents::SliderFloatField("Flow Direction (deg)", &layerParams.flowDirectionDeg, 0.0f, 360.0f, "%.1f",
            "Current direction: 0=+Z, 90=+X, 180=-Z, 270=-X.");
        ImGuiComponents::SliderFloatField("Flow Turbulence", &layerParams.flowTurbulence, 0.0f, 3.0f, "%.2f",
            "Intensity of localized turbulent chop/whitewater.");
        ImGuiComponents::SliderFloatField("Obstacle Interaction", &layerParams.flowObstacleInteraction, 0.0f, 3.0f, "%.2f",
            "Localized foam/turbulence around rocks and shallow obstacles.");
        ImGuiComponents::SliderFloatField("Flow Sediment", &layerParams.flowSediment, 0.0f, 1.0f, "%.2f",
            "Flow-driven sediment/turbidity/colour mixing.");
        ImGuiComponents::SliderFloatField("Vertical Drop (m/s)", &layerParams.flowVerticalDrop, 0.0f, 20.0f, "%.2f",
            "Steep/vertical sheet speed for waterfalls/rapids.");
        ImGuiComponents::CheckboxField("Derive Flow From Terrain", &layerParams.deriveFlowFromTerrain,
            "Blend the authored current with a deterministic local terrain-slope proxy.");
        ImGuiComponents::CheckboxField("Enable Waves", &layerParams.enableWaves);
    }});

    sections.push_back({[&]() {
        ImGui::Text("Weather Response");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::SliderFloatField("Rain Response", &layerParams.rainResponse, 0.0f, 3.0f, "%.2f",
            "Scales rain ripple rings, chop and splash roughness.");
        ImGuiComponents::SliderFloatField("Rain Splash Strength", &layerParams.rainSplashStrength, 0.0f, 1.0f, "%.3f");
        ImGuiComponents::SliderFloatField("Wind Roughness Response", &layerParams.windRoughnessResponse, 0.0f, 2.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Wind Whitecap Response", &layerParams.windWhitecapResponse, 0.0f, 2.0f, "%.2f");
        ImGuiComponents::SliderFloatField("Shore Wave Fade (m)", &layerParams.shoreWaveFade, 0.0f, 512.0f, "%.1f");
        ImGuiComponents::SliderFloatField("Legacy Shore Slope", &layerParams.shoreWaveSlope, 0.0f, 0.5f, "%.4f");
        ImGuiComponents::SliderFloatField("Wind Shallow Blend (m)", &layerParams.windWaveShallowBlend, 0.0f, 400.0f, "%.1f");
    }});

    sections.push_back({[&]() {
        ImGui::Text("Quality / Performance");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::SliderIntField("Simulation Quality", &layerParams.simulationQuality, 0, 3, "%d",
            "Wave band/detail loop budget and ripple octaves.");
        ImGuiComponents::SliderIntField("Reflection Quality", &layerParams.reflectionQuality, 0, 2, "%d",
            "Reflection lobe step budget / distance cap quality.");
        ImGuiComponents::SliderIntField("Refraction Quality", &layerParams.refractionQuality, 0, 2, "%d",
            "Refraction lobe step budget and resolved thickness scale.");
        ImGuiComponents::SliderFloatField("Wave LOD Near (m)", &layerParams.waveLodDistance, 10.0f, 2000.0f, "%.1f",
            "Camera distance where wave/ripple detail starts to fade.");
        ImGuiComponents::SliderFloatField("Wave LOD Far (m)", &layerParams.waveLodFade, 20.0f, 8000.0f, "%.1f",
            "Camera distance where high-frequency wave bands are fully faded.");
        ImGuiComponents::SliderFloatField("Detail LOD Near (m)", &layerParams.tessNearDist, 1.0f, 500.0f, "%.1f",
            "Legacy tessellation near distance; now drives SDF water detail LOD.");
        ImGuiComponents::SliderFloatField("Detail LOD Far (m)", &layerParams.tessFarDist, 1.0f, 2000.0f, "%.1f");
        ImGuiComponents::SliderFloatField("Detail LOD Min", &layerParams.tessMinLevel, 0.0f, 32.0f, "%.1f");
        ImGuiComponents::SliderFloatField("Detail LOD Max", &layerParams.tessMaxLevel, 1.0f, 64.0f, "%.1f");
        ImGuiComponents::SliderFloatField("Detail LOD Mix", &layerParams.tessNoiseInfluence, 0.0f, 1.0f, "%.2f");
    }});

    static std::vector<float> cachedH;
    const std::vector<float> estimates = {
        ImGuiComponents::EstimateSectionHeight(5),
        ImGuiComponents::EstimateSectionHeight(13),
        ImGuiComponents::EstimateSectionHeight(28),
        ImGuiComponents::EstimateSectionHeight(13),
        ImGuiComponents::EstimateSectionHeight(10),
        ImGuiComponents::EstimateSectionHeight(20),
        ImGuiComponents::EstimateSectionHeight(25),
        ImGuiComponents::EstimateSectionHeight(9),
        ImGuiComponents::EstimateSectionHeight(8),
        ImGuiComponents::EstimateSectionHeight(9),
    };
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    WaterProfiles::clamp((*params)[currentLayer]);
    renderer->updateGPUParamsForLayer(static_cast<uint32_t>(currentLayer), (*params)[currentLayer]);
}
