#include "src/ui/widgets/textures/MaterialsTab.hpp"

#include <string>
#include <iostream>
#include <algorithm>
#include <cfloat>
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/MaterialEditor.hpp"
#include "src/ui/widgets/components/PaginatedTexturePicker.hpp"
#include "src/ui/widgets/components/SecondarySdfControls.hpp"
#include "src/ui/widgets/components/SurfaceEffectStackEditor.hpp"
#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/render/passes/video/VideoTextureService.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"

namespace {
constexpr float kPreviewSize = 256.0f;
constexpr float kPreviewColumnWidth = 360.0f;


// One preview tab: label/id, picker wiring and (for maps with array debug
// members) the optional "Log info" diagnostics. The table preserves the
// original per-tab ImGui labels and picker ids exactly.
struct PreviewTab {
    const char* label;
    const char* pickerId;
    const char* chooseLabel;
    int mapIndex;
    const char* logMapName;      // null: this tab has no "Log info" button
    const char* logFieldName;
    TextureImage TextureArrayManager::*array;
    VkSampler TextureArrayManager::*sampler;
};

const PreviewTab kPreviewTabs[] = {
    { "Albedo",    "PickerAlbedo",    "Choose Albedo",    0, "Albedo", "albedo", &TextureArrayManager::albedoArray, &TextureArrayManager::albedoSampler },
    { "Normal",    "PickerNormal",    "Choose Normal",    1, "Normal", "normal", &TextureArrayManager::normalArray, &TextureArrayManager::normalSampler },
    { "Height",    "PickerHeight",    "Choose Height",    2, "Height", "bump",   &TextureArrayManager::bumpArray,   &TextureArrayManager::bumpSampler },
    { "Roughness", "PickerRoughness", "Choose Roughness", 3, nullptr,  nullptr,  nullptr, nullptr },
    { "AO",        "PickerAO",        "Choose AO",        4, nullptr,  nullptr,  nullptr, nullptr },
};
}

bool textures_ui::drawMaterialsTab(Context& ctx) {
    TextureArrayManager* arrayManager = &ctx.textures;
    std::vector<MaterialProperties>* materials = &ctx.materials;
    size_t& currentIndex = ctx.materialIndex;
    auto& onMaterialChanged = ctx.onMaterialChanged;
    auto& videoSlotNamesProvider = ctx.videoSlotNamesProvider;
    auto& videoPreviewProvider = ctx.videoPreviewProvider;

    size_t tc = materials->size();
    if (tc == 0) {
        ImGui::Text("No textures loaded");
        return false;
    }
    if (currentIndex >= tc) currentIndex = 0;

    bool materialDirty = false;

    std::vector<ColumnSection> sections;
    sections.reserve(6);

    sections.push_back({[&]() {
        ImGui::Text("Preview");
        ImGuiComponents::ColSeparator(kPreviewColumnWidth);
        static const char* kMapNames[] = {"Albedo", "Normal", "Height", "Roughness", "AO"};
        ImGuiComponents::SelectionMenuField("Preview Map", &ctx.previewMap, kMapNames,
                           static_cast<int>(std::size(kPreviewTabs)),
                           "Choose which material texture map to inspect.",
                           kPreviewColumnWidth);
        const int tabIndex = std::clamp(ctx.previewMap, 0,
                                        static_cast<int>(std::size(kPreviewTabs)) - 1);
        ctx.previewMap = tabIndex;
        const PreviewTab& tab = kPreviewTabs[tabIndex];
        MaterialProperties& previewMat = (*materials)[currentIndex];
        const bool videoMat = previewMat.kind == MaterialKind::Video && videoPreviewProvider;
        const int map = tab.mapIndex;
        if (videoMat && (map == 1 || map == 2)) {
            ImGui::TextDisabled("Video materials derive only roughness; normal and height previews are not stored.");
        } else {
            ImTextureID tex = 0;
            if (videoMat) {
                if (map <= 3) {
                    const uint32_t slot = static_cast<uint32_t>(std::max(0, previewMat.textureIndex));
                    tex = videoPreviewProvider(slot, map);
                }
            } else {
                tex = arrayManager->getImTexture(currentIndex, map);
            }
            if (tex) {
                ImGui::Image(tex, ImVec2(kPreviewColumnWidth - 16.0f, kPreviewColumnWidth - 16.0f));
            } else {
                ImGui::Text("Texture preview not available");
                if (!videoMat && ImGui::Button("Recreate descriptor")) {
                    arrayManager->getImTexture(currentIndex, map);
                }
                if (tab.logMapName) {
                    ImGui::SameLine();
                    if (ImGui::Button("Log info")) {
                        std::cerr << "[TextureViewer] Preview NULL: layer=" << currentIndex
                                  << " map=" << tab.logMapName
                                  << " layerInitialized=" << (arrayManager->isLayerInitialized(static_cast<uint32_t>(currentIndex)) ? 1 : 0)
                                  << " layerAmount=" << arrayManager->layerAmount
                                  << " " << tab.logFieldName << ".image=" << (void*)(arrayManager->*tab.array).image
                                  << " " << tab.logFieldName << "Sampler=" << (void*)(arrayManager->*tab.sampler)
                                  << std::endl;
                    }
                }
            }
        }

        ImGui::Spacing();
        ImGuiComponents::ColSeparator();
        ImGui::Spacing();
        if (videoMat) {
            ImGui::TextDisabled(
                "Video material: albedo is the live video slot and roughness is "
                "derived from the current frame. Normal/height maps are not stored.");
            if (map > 3) {
                ImGui::TextDisabled("AO keeps the material default for video.");
            }
            if (map == 0 && videoSlotNamesProvider) {
                const std::vector<std::string> slots = videoSlotNamesProvider();
                if (!slots.empty()) {
                    ImGui::Spacing();
                    ImGui::TextDisabled("Video slots (click a clip to assign it):");
                    for (uint32_t s = 0; s < slots.size(); ++s) {
                        ImTextureID clipTex = videoPreviewProvider(s, 0);
                        ImGui::PushID(static_cast<int>(s));
                        if (clipTex) {
                            if (ImGui::ImageButton("clip", clipTex, ImVec2(48.0f, 48.0f))) {
                                previewMat.textureIndex = static_cast<int>(s);
                                materialDirty = true;
                            }
                        } else {
                            ImGui::Button("empty");
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", slots[s].c_str());
                        ImGui::PopID();
                        if ((s + 1) % 6 != 0) ImGui::SameLine();
                    }
                }
            }
        } else {
            ImGuiComponents::FieldLabel(tab.chooseLabel, "Click a thumbnail to select this texture layer.");
            size_t idx = currentIndex;
            if (PaginatedTexturePicker::render(
                    tab.pickerId, arrayManager->layerAmount, idx,
                    ctx.pickerPages[tabIndex],
                    [&, map](size_t l) { return arrayManager->getImTexture(l, map); },
                    {}, {}, 56.0f, 4, kPreviewColumnWidth)) {
                currentIndex = idx;
            }
        }
    }, kPreviewColumnWidth});

    sections.push_back({[&]() {
        ImGui::Text("Material");
        ImGuiComponents::ColSeparator();
        MaterialProperties& mat = (*materials)[currentIndex];
        std::vector<std::string> slotNames;
        if (videoSlotNamesProvider) slotNames = videoSlotNamesProvider();
        if (MaterialEditor::render(mat, slotNames, "tex_mat", false)) materialDirty = true;
    }, ImGuiComponents::kColumnWidth, true});

    sections.push_back({[&]() {
        ImGui::Text("Normal / Tangent Adjustments");
        ImGuiComponents::ColSeparator();
        MaterialProperties& mat = (*materials)[currentIndex];
        if (ImGuiComponents::CheckboxField("Flip Normal Y (green)", &mat.normalFlipY)) materialDirty = true;
        if (ImGuiComponents::CheckboxField("Swap Normal X/Z (R <-> B)", &mat.normalSwapXZ)) materialDirty = true;
    }});

    sections.push_back({[&]() {
        ImGui::Text("Lighting");
        ImGuiComponents::ColSeparator();
        MaterialProperties& mat = (*materials)[currentIndex];
        if (ImGuiComponents::SliderFloatField("Ambient Factor", &mat.ambientFactor, 0.0f, 1.0f, "%.2f")) materialDirty = true;
        if (ImGuiComponents::SliderFloatField("Specular Strength", &mat.specularStrength, 0.0f, 2.0f, "%.2f")) materialDirty = true;
        if (ImGuiComponents::SliderFloatField("Shininess", &mat.shininess, 1.0f, 256.0f, "%.0f")) materialDirty = true;
        if (ImGuiComponents::SliderFloatField("Reflection Strength", &mat.reflectionStrength, 0.0f, 1.0f, "%.2f")) materialDirty = true;
        if (ImGuiComponents::SliderFloatField("Roughness Factor", &mat.roughnessFactor, 0.0f, 1.0f, "%.2f")) materialDirty = true;
        if (ImGuiComponents::SliderFloatField("AO Factor", &mat.aoFactor, 0.0f, 1.0f, "%.2f")) materialDirty = true;
        if (ImGuiComponents::CheckboxField("Enable Ambient Occlusion", &mat.useAO)) materialDirty = true;
    }});

    sections.push_back({[&]() {
        ImGui::Text("Mapping / Displacement");
        ImGuiComponents::ColSeparator();
        MaterialProperties& mat = (*materials)[currentIndex];
        {
            int selection = std::clamp(
                static_cast<int>(mat.surfaceMappingMode), 0,
                static_cast<int>(kSurfaceMappingModeCount) - 1);
            ImGuiComponents::FieldLabel("Surface Mapping",
                "Coordinate generator for this material's Triplanar vertices.\n"
                "Organic and natural materials default to SDF Surface-Following;\n"
                "other materials default to Triplanar.");
            ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
            if (ImGui::Combo("##SurfaceMappingMode", &selection,
                             kSurfaceMappingModeNames,
                             static_cast<int>(kSurfaceMappingModeCount))) {
                mat.surfaceMappingMode =
                    surfaceMappingModeFromInt(selection);
                materialDirty = true;
            }
        }
        if (ImGuiComponents::CheckboxField("Enable Tessellation & Bump Mapping", &mat.mappingMode)) materialDirty = true;
        if (ImGuiComponents::CheckboxField("Invert Height (mirror V)", &mat.invertHeight)) materialDirty = true;
        if (ImGuiComponents::CheckboxField("Invert Width (mirror U)", &mat.invertWidth)) materialDirty = true;
        if (mat.mappingMode) {
            int tess = static_cast<int>(mat.tessLevel + 0.5f);
            if (ImGuiComponents::SliderIntField("Tessellation Level", &tess, 1, 64)) {
                mat.tessLevel = static_cast<float>(tess);
                materialDirty = true;
            }
            if (ImGuiComponents::SliderFloatField("Tess Height Scale", &mat.tessHeightScale, 0.0f, 64.0f, "%.3f")) materialDirty = true;
            ImGui::Spacing();
            ImGui::TextUnformatted("True raymarched displacement");
            bool dispEnabled = mat.displacementStrength > 0.0f;
            if (ImGuiComponents::CheckboxField("Enable Raymarched Displacement", &dispEnabled,
                    "Folds a real height offset into the octree SDF. The raymarcher intersects "
                    "and refines the displaced zero set, so silhouettes, depth and shadows change.\n"
                    "Independent of tessellation; the legacy tessellation height bump above is "
                    "unchanged when this is off.")) {
                mat.displacementStrength = dispEnabled ? 1.0f : 0.0f;
                if (dispEnabled && mat.displacementPattern == 0 && mat.displacementAmplitude == 0.0f)
                    mat.displacementAmplitude = 1.0f;
                if (dispEnabled && mat.displacementPattern > 0 && mat.displacementPatternDisplacement == 0.0f)
                    mat.displacementPatternDisplacement = 8.0f;
                materialDirty = true;
            }
            if (mat.displacementStrength > 0.0f) {
                int source = std::clamp(mat.displacementPattern, 0,
                                        secondary_sdf::kCount - 1);
                if (ImGui::Combo("Displacement Source", &source,
                                 secondary_sdf::kNames, secondary_sdf::kCount)) {
                    mat.displacementPattern = source;
                    mat.voronoiGeometric = (source == 4);
                    if (source > 0 && mat.displacementPatternDisplacement == 0.0f)
                        mat.displacementPatternDisplacement = 8.0f;
                    materialDirty = true;
                }
                if (mat.displacementPattern == 0) {
                    if (ImGuiComponents::SliderFloatField("Displacement Amplitude", &mat.displacementAmplitude,
                            -64.0f, 64.0f, "%.3f",
                            "Signed world-unit offset at the height extremes. Negative inverts the "
                            "height field (peaks become pits).")) materialDirty = true;
                    if (ImGuiComponents::SliderFloatField("Displacement Frequency", &mat.displacementFrequency,
                            0.001f, 64.0f, "%.3f",
                            "UV multiplier on top of the painted per-vertex texture scale. Also "
                            "sets the feature wavelength used by the conservative march.",
                            ImGuiSliderFlags_Logarithmic)) materialDirty = true;
                    if (ImGuiComponents::SliderFloatField("Displacement Offset", &mat.displacementOffset,
                            -1.0f, 1.0f, "%.3f",
                            "Normalized height bias added before the amplitude (+0.5 raises the "
                            "neutral surface by half the amplitude).")) materialDirty = true;
                    if (ImGuiComponents::SliderFloatField("Displacement Bounds", &mat.displacementBounds,
                            0.0f, 64.0f, "%.3f",
                            "Optional clamp on |displacement| in world units. 0 = |amplitude| * strength.")) materialDirty = true;
                    if (ImGuiComponents::SliderIntField("Displacement Texture", &mat.displacementTexture,
                            -2, static_cast<int>(materials->size()) - 1,
                            "Height source: -1 = this material's own height texture, "
                            "-2 = procedural world-space Perlin displacement, otherwise another "
                            "material index resolved through the brush map.")) materialDirty = true;
                } else {
                    static const char* operationNames[] = {
                        "Displace (surface offset)", "Union", "Intersection", "Subtraction"
                    };
                    int operation = static_cast<int>(mat.displacementPatternOperation);
                    if (ImGui::Combo("SDF Operation", &operation, operationNames,
                                     IM_ARRAYSIZE(operationNames))) {
                        mat.displacementPatternOperation =
                            static_cast<SecondarySdfOperation>(std::clamp(operation, 0, 3));
                        materialDirty = true;
                    }
                    ImGuiHelpers::SetTooltipIfHovered(
                        "How the secondary SDF combines with the primary octree SDF:\n"
                        "Displace folds the pattern into the surface; Union/Intersection/\n"
                        "Subtraction evaluate the pattern as a CSG solid.");
                    const bool voronoi = (mat.displacementPattern == 4);
                    if (voronoi) {
                        if (ImGuiComponents::SliderFloatField("Voronoi Border Width", &mat.displacementPatternDisplacement,
                                0.0f, 64.0f, "%.3f",
                                "World-unit gap carved between the animated 3D cells. "
                                "The cells are solid; the borders are the gaps."))
                            materialDirty = true;
                        if (ImGuiComponents::SliderFloatField("Voronoi Cell Size", &mat.displacementPatternRepeat,
                                0.01f, 1000.0f, "%.3f",
                                "World-unit size of one animated 3D cell. Larger values create "
                                "fewer, larger fragments.",
                                ImGuiSliderFlags_Logarithmic)) materialDirty = true;
                        ImGui::TextDisabled("GPU-evaluated cells: animated by segment time/velocity.");
                    } else {
                        if (ImGuiComponents::SliderFloatField("SDF Displacement Scale", &mat.displacementPatternDisplacement,
                                -64.0f, 64.0f, "%.3f",
                                "World-unit secondary-SDF scale. In Displace mode it is the peak "
                                "surface offset (negative recesses); in CSG modes it sets the "
                                "secondary feature size.")) materialDirty = true;
                        if (ImGuiComponents::SliderFloatField("SDF Repeat Scale", &mat.displacementPatternRepeat,
                                0.01f, 1000.0f, "%.3f",
                                "World-unit size of one scale cell. Larger values create fewer, larger scales.",
                                ImGuiSliderFlags_Logarithmic)) materialDirty = true;
                    }
                    materialDirty |= SecondarySdfControls::drawPrimitiveGeometry(
                        mat.displacementPattern, "materialPrimitive",
                        &mat.displacementPatternRadius,
                        &mat.displacementPatternHeight,
                        &mat.displacementPatternTopRadius,
                        &mat.displacementPatternVariation,
                        &mat.displacementPatternCaps,
                        &mat.displacementPatternAxis,
                        &mat.displacementPatternAxisMode,
                        /*allowBrushAxis=*/false);
                    materialDirty |= SecondarySdfControls::drawBlendControls(
                        mat.displacementPattern, "materialBlend",
                        &mat.displacementPatternTarget,
                        &mat.displacementPatternBlend,
                        &mat.displacementPatternBlendEasing,
                        &mat.displacementPatternBlendRamp,
                        &mat.displacementPatternBlendRampOffset,
                        &mat.displacementPatternBlendRampLength,
                        &mat.displacementPatternTargetRadius,
                        &mat.displacementPatternTargetHeight,
                        &mat.displacementPatternTargetTopRadius,
                        mat.displacementPatternRadius,
                        mat.displacementPatternHeight,
                        mat.displacementPatternTopRadius);
                    ImGui::TextDisabled("Segment: t %.3f s  |v| %.2f m/s  intensity %.2f",
                                        mat.displacementSegmentTime,
                                        glm::length(mat.displacementSegmentVelocity),
                                        mat.displacementSegmentIntensity);
                    if (ImGui::DragFloat3("Segment Velocity", &mat.displacementSegmentVelocity.x, 0.5f))
                        materialDirty = true;
                    if (ImGuiComponents::SliderFloatField("Segment Intensity", &mat.displacementSegmentIntensity,
                            0.0f, 1.0f, "%.2f",
                            "Dragging-controller magnitude; scales the SDF displacement.")) materialDirty = true;
                    if (ImGuiComponents::SliderFloatField("Segment Time", &mat.displacementSegmentTime,
                            0.0f, 100000.0f, "%.3f",
                            "Application time at the stamp; the shader animates from this point.")) materialDirty = true;
                }
                if (ImGuiComponents::SliderFloatField("Displacement Strength", &mat.displacementStrength,
                        0.0f, 1.0f, "%.2f",
                        "Blend between the undisplaced surface (0) and the full displacement (1).")) materialDirty = true;
            }
            ImGui::TextUnformatted("Distance-based range");
            int minLvl = static_cast<int>(mat.tessMinLevel + 0.5f);
            int maxLvl = static_cast<int>(mat.tessMaxLevel + 0.5f);
            if (ImGuiComponents::SliderIntField("Tess Min Level", &minLvl, 1, 64)) {
                mat.tessMinLevel = static_cast<float>(minLvl);
                materialDirty = true;
            }
            if (ImGuiComponents::SliderIntField("Tess Max Level", &maxLvl, 1, 64)) {
                mat.tessMaxLevel = static_cast<float>(maxLvl);
                materialDirty = true;
            }
        }
    }});

    static std::vector<float> cachedH;
    const std::vector<float> estimates = {
        500.0f,                    // Preview + 4-row paginated selector
        ImGuiComponents::EstimateSectionHeight(7),  // Material (new column)
        ImGuiComponents::EstimateSectionHeight(4),
        ImGuiComponents::EstimateSectionHeight(7),
        ImGuiComponents::EstimateSectionHeight(8),
    };
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    bool surfaceEffectsDirty = false;
    if (ctx.surfaceEffects &&
        currentIndex < ctx.surfaceEffects->size()) {
        SurfaceEffectStack& stack = ctx.surfaceEffects->stack(currentIndex);
        if (SurfaceEffectStackEditor::render(stack, ctx.materials.size(), false)) {
            ctx.surfaceEffects->markChanged();
            surfaceEffectsDirty = true;
        }
    }
    if (materialDirty && onMaterialChanged) onMaterialChanged(currentIndex);
    if (surfaceEffectsDirty && ctx.onSurfaceEffectsChanged)
        ctx.onSurfaceEffectsChanged(currentIndex);
    return false;
}
