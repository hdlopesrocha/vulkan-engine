#include "src/ui/widgets/ProceduralSettingsEditor.hpp"
#include "src/geometry/procedural/ProceduralCoordinateSpace.hpp"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

bool drawProceduralSettingsEditor(ProceduralTextureSettings& s,
                                  ProceduralTextureFamily family,
                                  bool& changed) {
    bool any = false;
    const float width = 360.0f;

    auto group = [&](const char* title, bool defaultOpen, auto&& body) {
        if (!ImGui::CollapsingHeader(title,
                defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0))
            return;
        ImGui::PushID(title);
        ImGui::Indent(8.0f);
        body();
        ImGui::Unindent(8.0f);
        ImGui::PopID();
        ImGui::Spacing();
    };

    auto sliderF = [&](const char* label, float* value, float lo, float hi,
                       const char* fmt, const char* help) {
        ImGui::PushItemWidth(width);
        if (ImGuiComponents::SliderFloatField(label, value, lo, hi, fmt, help)) {
            changed = true;
            any = true;
        }
        ImGui::PopItemWidth();
    };
    auto color3 = [&](const char* label, float* color, const char* help) {
        ImGui::PushItemWidth(width);
        if (ImGuiComponents::ColorEdit3Field(label, color, help)) {
            changed = true;
            any = true;
        }
        ImGui::PopItemWidth();
    };

    group("Identity / Family / Seed", true, [&] {
        const uint32_t subtypeCount = proceduralTextureSubtypeCount(family);
        if (subtypeCount > 0) {
            const uint32_t sub = std::min(s.subtype, subtypeCount - 1u);
            ImGui::Text("Family: %s", proceduralTextureFamilyName(family));
            ImGui::SetNextItemWidth(width);
            if (ImGui::BeginCombo("##lab_subtype",
                                  proceduralTextureSubtypeName(family, sub))) {
                for (uint32_t i = 0; i < subtypeCount; ++i) {
                    const bool selected = i == sub;
                    if (ImGui::Selectable(
                            proceduralTextureSubtypeName(family, i), selected)) {
                        s.subtype = i;
                        changed = true;
                        any = true;
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            ImGuiHelpers::SetTooltipIfHovered(
                "Subtype inside the material family.");
        }
        int seed = static_cast<int>(s.seed % 1000000u);
        ImGui::SetNextItemWidth(width);
        if (ImGuiComponents::SliderIntField("Seed", &seed, 0, 999999, "%d",
                           "Independent deterministic seed for this material instance.")) {
            s.seed = static_cast<uint32_t>(std::max(0, seed));
            changed = true;
            any = true;
        }
    });

    group("Colours", true, [&] {
        color3("Primary Colour", &s.primaryColor.x, "Main structural colour.");
        color3("Secondary Colour", &s.secondaryColor.x, "Secondary component colour.");
        color3("Joint / Crevice Colour", &s.jointColor.x, "Joint, grout and crevice colour.");
        color3("Accent Colour", &s.accentColor.x, "Moss, rust, lichen or pattern accent colour.");
        sliderF("Colour Variation", &s.colorVariation, 0.0f, 1.0f, "%.2f",
                "Low-frequency primary/secondary colour variation.");
        sliderF("Secondary Mix", &s.secondaryMix, 0.0f, 1.0f, "%.2f",
                "Coverage of the secondary component.");
        sliderF("Joint Tint", &s.jointTint, 0.0f, 1.0f, "%.2f",
                "Joint colour bleed into faces.");
        sliderF("Accent Amount", &s.accentAmount, 0.0f, 1.0f, "%.2f",
                "Coverage of accent/moss/rust/glaze.");
    });

    group("Continuous 3D Coordinates", true, [&] {
        static const char* spaces[] = {"World (continuous 3D)", "Local (material frame)"};
        int space = static_cast<int>(s.coordinateSpace);
        ImGui::PushItemWidth(width);
        if (ImGui::Combo("Coordinate Space", &space, spaces, 2)) {
            s.coordinateSpace = static_cast<ProceduralCoordinateSpace>(std::clamp(space, 0, 1));
            changed = true; any = true;
        }
        ImGui::PopItemWidth();
        sliderF("Coordinate Frequency", &s.coordinateFrequency, 0.05f, 16.0f, "%.2f",
                "Multiplier on the continuous 3D world/local tile frequency.");
        ImGui::PushItemWidth(width);
        if (ImGui::DragFloat3("Local Origin (m)", &s.coordinateOrigin.x, 0.05f,
                              -10000.0f, 10000.0f, "%.2f")) {
            changed = true; any = true;
        }
        ImGui::PopItemWidth();
        sliderF("Local Yaw (deg)", &s.coordinateYawDeg, -180.0f, 180.0f, "%.1f",
                "Rotation around +Y for material-local coordinates.");
    });

    group("True SDF Displacement", true, [&] {
        ImGui::PushItemWidth(width);
        bool enabled = s.sdfEnabled;
        if (ImGui::Checkbox("Enable True SDF Displacement", &enabled)) {
            s.sdfEnabled = enabled; changed = true; any = true;
        }
        ImGui::PopItemWidth();
        sliderF("Positive Gain", &s.displacementPositive, 0.0f, 2.0f, "%.2f",
                "Independent outward displacement gain.");
        sliderF("Negative Gain", &s.displacementNegative, 0.0f, 2.0f, "%.2f",
                "Independent inward/cavity displacement gain.");
        sliderF("Overall Strength", &s.displacementStrength, 0.0f, 1.5f, "%.2f",
                "Global displacement strength multiplier.");
        sliderF("Amplitude / SDF Relief (m)", &s.sdfRelief, 0.0f, 8.0f, "%.2f",
                "Physical relief amplitude in metres.");
        sliderF("Detail Scale", &s.displacementDetailScale, 0.25f, 3.36f, "%.2f",
                "Multi-scale detail frequency multiplier.");
        sliderF("Noise Intensity", &s.displacementNoiseIntensity, 0.0f, 1.0f, "%.2f",
                "Large/medium/small/fine detail displacement intensity.");
        int scales = static_cast<int>(s.displacementScales);
        ImGui::PushItemWidth(width);
        if (ImGuiComponents::SliderIntField("Detail Scales", &scales, 1, 4, "%d",
                "Number of active multi-scale detail layers.")) {
            s.displacementScales = static_cast<uint32_t>(std::clamp(scales, 1, 4));
            changed = true; any = true;
        }
        ImGui::PopItemWidth();
        sliderF("Blend Influence", &s.displacementInfluence, 0.0f, 1.0f, "%.2f",
                "How strongly displacement follows material blend weights.");
    });

    group("Pattern / Structure", true, [&] {
        sliderF("Pattern Scale", &s.patternScale, 1.0f, 24.0f, "%.2f",
                "Cells, rows or tiles per tile coordinate.");
        sliderF("Pattern Aspect", &s.patternAspect, 0.15f, 4.0f, "%.2f",
                "Cell width / height ratio.");
        sliderF("Joint Width", &s.jointWidth, 0.005f, 0.35f, "%.3f",
                "Junction / mortar / seam width.");
        sliderF("Joint Depth", &s.jointDepth, 0.0f, 1.5f, "%.2f",
                "Junction / seam recess depth.");
        sliderF("Detail Scale", &s.detailScale, 1.0f, 16.0f, "%.2f",
                "Medium-detail feature frequency.");
        sliderF("Domain Warp", &s.warp, 0.0f, 2.0f, "%.2f",
                "Pattern coordinate warp / irregularity.");
        sliderF("Erosion", &s.erosion, 0.0f, 1.0f, "%.2f",
                "Edge chipping and noise erosion.");
        sliderF("Relief Scale", &s.relief, 0.0f, 2.0f, "%.2f",
                "Main structure height scale.");
        sliderF("Bump Amplitude", &s.bumpAmplitude, 0.0f, 2.0f, "%.2f",
                "Bump/relief contrast multiplier.");
        sliderF("Strata Scale", &s.strataScale, 1.0f, 24.0f, "%.2f",
                "Strata / banding frequency.");
        sliderF("Bevel", &s.bevel, 0.0f, 1.0f, "%.2f",
                "Edge rounding / bevel softness.");
        sliderF("Edge Wear", &s.edgeWear, 0.0f, 1.0f, "%.2f",
                "Brightened edge wear.");
    });

    group("Imperfections", false, [&] {
        sliderF("Grain Scale", &s.grainScale, 2.0f, 48.0f, "%.2f",
                "Fine grain / speckle frequency.");
        sliderF("Porosity", &s.porosity, 0.0f, 1.0f, "%.2f",
                "Pores, pits and voids.");
        sliderF("Cracks", &s.crackAmount, 0.0f, 1.0f, "%.2f",
                "Crack / fracture coverage.");
        sliderF("Moss / Lichen", &s.mossAmount, 0.0f, 1.0f, "%.2f",
                "Moss/lichen growth coverage.");
        sliderF("Micro Detail", &s.microDetail, 0.0f, 1.0f, "%.2f",
                "Fine micro-surface detail contribution.");
        sliderF("Roughness Variation", &s.roughnessVariation, 0.0f, 1.0f, "%.2f",
                "Spatial roughness breakup.");
    });

    group("PBR Surface Response", true, [&] {
        sliderF("Roughness", &s.roughness, 0.02f, 1.0f, "%.2f",
                "Base roughness [0.02..1].");
        sliderF("Shininess", &s.shininess, 0.0f, 1.0f, "%.2f",
                "Specular emphasis.");
        sliderF("Metallic", &s.metallic, 0.0f, 1.0f, "%.2f",
                "Metallic response; blended and visualized independently.");
        sliderF("Wetness", &s.wetness, 0.0f, 1.0f, "%.2f",
                "Wet films and puddles in recesses.");
        sliderF("AO Strength", &s.aoStrength, 0.0f, 1.0f, "%.2f",
                "Cavity / junction ambient occlusion.");
        sliderF("Glaze", &s.glaze, 0.0f, 1.0f, "%.2f",
                "Glaze / polish layer.");
    });

    group("Large-Scale Variation", false, [&] {
        sliderF("Macro Scale", &s.macroScale, 0.25f, 8.0f, "%.2f",
                "Low-frequency regional variation.");
        sliderF("Fiber Scale", &s.fiberScale, 1.0f, 32.0f, "%.2f",
                "Fiber / directional detail frequency.");
        sliderF("Cell Jitter", &s.cellJitter, 0.0f, 1.0f, "%.2f",
                "Voronoi cell / feature irregularity.");
        sliderF("Hue Jitter", &s.hueJitter, 0.0f, 1.0f, "%.2f",
                "Per-cell hue/value variation.");
    });

    group("3D SDF Composition", true, [&] {
        sliderF("Primary Fraction %", &s.primaryFraction, 0.0f, 100.0f, "%.1f",
                "Internal primary structural SDF percentage (independent from composition coverage).");
        sliderF("Secondary Fraction %", &s.secondaryFraction, 0.0f, 100.0f, "%.1f",
                "Internal secondary component percentage.");
        sliderF("Joint Fraction %", &s.jointFraction, 0.0f, 100.0f, "%.1f",
                "Internal joint/crevice percentage.");
        sliderF("Accent Fraction %", &s.accentFraction, 0.0f, 100.0f, "%.1f",
                "Internal accent/moss/rust percentage.");
        sliderF("Organic Blend", &s.organicBlend, 0.0f, 1.0f, "%.2f",
                "Organic widening/noising of internal component boundaries.");
        sliderF("SDF Relief (m)", &s.sdfRelief, 0.0f, 8.0f, "%.2f",
                "Physical world-space 3D SDF relief depth in metres.");
        ImGui::PushItemWidth(width);
        const char* techniques[] = {"Union of SDFs", "Intersection of SDFs",
                                    "Surface Shift"};
        int technique = std::clamp(static_cast<int>(s.technique), 0, 2);
        if (ImGui::Combo("Composition Technique", &technique, techniques, 3)) {
            s.technique = static_cast<ProceduralCompositionTechnique>(technique);
            changed = true;
            any = true;
        }
        bool enabled = s.sdfEnabled;
        if (ImGui::Checkbox("3D SDF Enabled", &enabled)) {
            s.sdfEnabled = enabled;
            changed = true;
            any = true;
        }
        ImGui::PopItemWidth();
        ImGuiHelpers::SetTooltipIfHovered(
            "Per-material live 3D SDF switch. Disabling every entry's SDF falls "
            "back to the loaded texture path for comparison.");
    });

    return any;
}
