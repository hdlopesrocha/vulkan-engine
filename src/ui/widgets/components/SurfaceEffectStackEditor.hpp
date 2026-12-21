#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <imgui.h>

#include "src/geometry/materials/SurfaceEffectPreset.hpp"
#include "src/geometry/materials/SurfaceEffectStack.hpp"

// Reusable Surface Effects list/inspector/preset editor for one material slot.
// The caller owns the SurfaceEffectStack and dispatches GPU uploads when the
// returned changed flag is true. Transient preview fields live on the stack
// and are consumed by the GPU packer.
struct SurfaceEffectStackEditor {
    static bool colorBadge(const SurfaceEffectLayer& layer,
                           ImVec4& outColor, const char*& outTag) {
        if (layer.isGeometric()) {
            outColor = ImVec4(1.0f, 0.56f, 0.22f, 1.0f);
            outTag = "GEOMETRIC SDF";
            return true;
        }
        if (layer.type == SurfaceEffectType::Graph) {
            outColor = ImVec4(0.95f, 0.80f, 0.25f, 1.0f);
            outTag = "PROCEDURAL GRAPH";
            return true;
        }
        if (layer.type == SurfaceEffectType::MaterialLayer) {
            outColor = ImVec4(0.35f, 0.78f, 0.95f, 1.0f);
            outTag = "MATERIAL LAYER";
            return true;
        }
        outColor = ImVec4(0.55f, 0.90f, 0.55f, 1.0f);
        outTag = "APPEARANCE";
        return false;
    }

    static bool channelRow(const char* name, SurfaceEffectChannelSettings& ch,
                           int materialCount) {
        bool changed = false;
        ImGui::PushID(name);
        changed |= ImGui::Checkbox("##on", &ch.enabled);
        ImGui::SameLine();
        ImGui::TextUnformatted(name);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(72.0f);
        changed |= ImGui::SliderFloat("Int", &ch.intensity, 0.0f, 2.0f, "%.2f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(72.0f);
        changed |= ImGui::SliderFloat("Cov", &ch.coverage, 0.0f, 1.0f, "%.2f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(72.0f);
        changed |= ImGui::DragFloat("Scale", &ch.scale, 0.01f, 0.01f, 8.0f, "%.2f");
        int blend = static_cast<int>(ch.blendMode);
        if (ImGui::BeginCombo("Blend##ch", surfaceEffectBlendModeName(ch.blendMode))) {
            for (uint32_t i = 0; i < kSurfaceEffectBlendModeCount; ++i) {
                const auto mode = static_cast<SurfaceEffectBlendMode>(i);
                if (ImGui::Selectable(surfaceEffectBlendModeName(mode), blend == static_cast<int>(i))) {
                    ch.blendMode = mode;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(84.0f);
        int mat = ch.materialIndex;
        if (ImGui::InputInt("Mat", &mat)) {
            ch.materialIndex = materialCount > 0
                ? std::clamp(mat, -1, static_cast<int>(materialCount) - 1)
                : std::clamp(mat, -1, 4095);
            changed = true;
        }
        ImGui::PopID();
        return changed;
    }

    static bool render(SurfaceEffectStack& stack, size_t materialCount,
                       bool locked = false) {
        static int selectedLayer = -1;
        static int addType = static_cast<int>(SurfaceEffectType::Scratches);
        static int presetIndex = 0;
        static char userPresetName[96] = "My Surface Preset";
        static int userPresetIndex = 0;
        static int userPresetCount = 0;
        static std::vector<std::string> userPresetPaths;
        static int refreshCounter = 0;
        bool changed = false;
        if (!ImGui::CollapsingHeader("Surface Effects")) return false;
        ImGui::BeginDisabled(locked);

        const auto& builtIns = builtInSurfaceEffectPresets();
        // ── Preset browser ────────────────────────────────────────────────
        if (ImGui::CollapsingHeader("Presets")) {
            if (presetIndex < 0 || presetIndex >= static_cast<int>(builtIns.size()))
                presetIndex = 0;
            if (!builtIns.empty() &&
                ImGui::BeginCombo("Built-in Preset", builtIns[static_cast<size_t>(presetIndex)].name.c_str())) {
                for (int i = 0; i < static_cast<int>(builtIns.size()); ++i) {
                    if (ImGui::Selectable(builtIns[static_cast<size_t>(i)].name.c_str(),
                                          presetIndex == i))
                        presetIndex = i;
                }
                ImGui::EndCombo();
            }
            if (!builtIns.empty()) {
                ImGui::TextDisabled("%s", builtIns[static_cast<size_t>(presetIndex)].description.c_str());
                if (ImGui::Button("Apply Preset")) {
                    if (applySurfaceEffectPreset(stack,
                                                builtIns[static_cast<size_t>(presetIndex)], false)) {
                        selectedLayer = static_cast<int>(stack.layers.size()) - 1;
                        changed = true;
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Replace With Preset")) {
                    if (applySurfaceEffectPreset(stack,
                                                builtIns[static_cast<size_t>(presetIndex)], true)) {
                        selectedLayer = stack.layers.empty() ? -1
                            : static_cast<int>(stack.layers.size()) - 1;
                        changed = true;
                    }
                }
            }
            ImGui::Separator();
            ImGui::InputText("User Preset Name", userPresetName, sizeof(userPresetName));
            if (ImGui::Button("Save User Preset")) {
                SurfaceEffectPreset p;
                p.name = userPresetName;
                p.description = "User surface-effect preset";
                p.layers = stack.layers;
                if (!p.layers.empty()) {
                    std::string safe;
                    for (const char* c = p.name.c_str(); *c; ++c) {
                        const unsigned char ch = static_cast<unsigned char>(*c);
                        safe.push_back((std::isalnum(ch) || ch == '-' || ch == '_') ? static_cast<char>(ch) : '_');
                    }
                    if (safe.empty()) safe = "preset";
                    const std::string path = "surface_presets/" + safe + ".json";
                    std::string error;
                    if (!saveSurfaceEffectPresetFile(path, p, &error))
                        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), "%s", error.c_str());
                    else
                        ++refreshCounter;
                }
            }
            if (++refreshCounter > 30) refreshCounter = 0;
            if (refreshCounter == 0 || userPresetPaths.empty()) {
                userPresetPaths = listUserSurfaceEffectPresets("surface_presets");
                userPresetCount = static_cast<int>(userPresetPaths.size());
                userPresetIndex = std::clamp(userPresetIndex, 0, std::max(0, userPresetCount - 1));
            }
            if (userPresetCount > 0) {
                const std::string leaf = std::filesystem::path(
                    userPresetPaths[static_cast<size_t>(userPresetIndex)]).filename().string();
                if (ImGui::BeginCombo("User Preset", leaf.c_str())) {
                    for (int i = 0; i < userPresetCount; ++i) {
                        const std::string n = std::filesystem::path(
                            userPresetPaths[static_cast<size_t>(i)]).filename().string();
                        if (ImGui::Selectable(n.c_str(), userPresetIndex == i))
                            userPresetIndex = i;
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::Button("Load User Preset")) {
                    SurfaceEffectPreset p;
                    std::string error;
                    if (loadSurfaceEffectPresetFile(
                            userPresetPaths[static_cast<size_t>(userPresetIndex)], p, &error)) {
                        if (applySurfaceEffectPreset(stack, p, false)) changed = true;
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Remove User Preset")) {
                    std::error_code ec;
                    std::filesystem::remove(
                        userPresetPaths[static_cast<size_t>(userPresetIndex)], ec);
                    ++refreshCounter;
                }
            }
        }

        // ── Preview controls ──────────────────────────────────────────────
        if (ImGui::CollapsingHeader("Preview")) {
            changed |= ImGui::Checkbox("Original (Bypass All Effects)", &stack.previewBypass);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("Disable Geometry", &stack.previewDisableGeometry);
            changed |= ImGui::Checkbox("Mask-Only Preview", &stack.previewMaskOnly);
            bool onlySelected = stack.previewOnlyLayer >= 0;
            if (ImGui::Checkbox("Preview Selected Layer Only", &onlySelected)) {
                stack.previewOnlyLayer = onlySelected ? std::max(selectedLayer, 0) : -1;
                changed = true;
            }
            if (stack.previewOnlyLayer >= static_cast<int>(stack.layers.size()))
                stack.previewOnlyLayer = -1;
            if (ImGui::Button("Clear Preview State")) {
                stack.clearPreview();
                changed = true;
            }
        }

        // ── Layer list ────────────────────────────────────────────────────
        int reorderFrom = -1, reorderTo = -1;
        int duplicateIndex = -1, removeIndex = -1;
        ImGui::TextUnformatted("Layer Stack (execution order)");
        if (stack.layers.empty())
            ImGui::TextDisabled("No surface effects. Add a layer or apply a preset.");
        for (int i = 0; i < static_cast<int>(stack.layers.size()); ++i) {
            SurfaceEffectLayer& layer = stack.layers[static_cast<size_t>(i)];
            ImGui::PushID(i);
            if (ImGui::Checkbox("##enabled", &layer.enabled)) changed = true;
            ImGui::SameLine();
            const bool selected = selectedLayer == i;
            char label[192];
            ImVec4 badge;
            const char* tag = "";
            colorBadge(layer, badge, tag);
            std::snprintf(label, sizeof(label), "%s##layer", layer.name.c_str());
            if (ImGui::Selectable(label, selected, ImGuiSelectableFlags_AllowDoubleClick,
                                   ImVec2(170.0f, 0.0f))) {
                selectedLayer = i;
            }
            ImGui::SameLine();
            ImGui::TextColored(badge, "%s", surfaceEffectTypeName(layer.type));
            ImGui::SameLine();
            ImGui::TextDisabled("%s", tag);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::SliderFloat("##intensity", &layer.intensity, 0.0f, 2.0f, "%.2f"))
                changed = true;
            if (layer.materialIndex >= 0) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.35f, 0.78f, 0.95f, 1.0f), "M%d", layer.materialIndex);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Up") && i > 0) { reorderFrom = i; reorderTo = i - 1; }
            ImGui::SameLine();
            if (ImGui::SmallButton("Dn") &&
                i + 1 < static_cast<int>(stack.layers.size())) {
                reorderFrom = i; reorderTo = i + 1;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Dup")) duplicateIndex = i;
            ImGui::SameLine();
            if (ImGui::SmallButton("Del")) removeIndex = i;
            ImGui::PopID();
        }
        if (reorderFrom >= 0 && stack.moveLayer(static_cast<size_t>(reorderFrom),
                                                static_cast<size_t>(reorderTo))) {
            selectedLayer = reorderTo;
            changed = true;
        }
        if (duplicateIndex >= 0 && stack.duplicateLayer(static_cast<size_t>(duplicateIndex))) {
            selectedLayer = duplicateIndex + 1;
            changed = true;
        }
        if (removeIndex >= 0 && stack.removeLayer(static_cast<size_t>(removeIndex))) {
            if (stack.layers.empty()) selectedLayer = -1;
            else selectedLayer = std::min(selectedLayer,
                static_cast<int>(stack.layers.size()) - 1);
            changed = true;
        }

        // ── Add layer ─────────────────────────────────────────────────────
        std::vector<const char*> typeNames;
        std::vector<int> typeValues;
        for (uint32_t i = 1; i < kSurfaceEffectTypeCount; ++i) {
            const auto t = static_cast<SurfaceEffectType>(i);
            typeNames.push_back(surfaceEffectTypeName(t));
            typeValues.push_back(static_cast<int>(i));
        }
        if (addType < 1 || addType >= static_cast<int>(kSurfaceEffectTypeCount))
            addType = 1;
        if (ImGui::BeginCombo("New Layer Type",
                              surfaceEffectTypeName(static_cast<SurfaceEffectType>(addType)))) {
            for (int i = 0; i < static_cast<int>(typeNames.size()); ++i) {
                if (ImGui::Selectable(typeNames[static_cast<size_t>(i)], addType == typeValues[static_cast<size_t>(i)]))
                    addType = typeValues[static_cast<size_t>(i)];
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("Add Layer")) {
            stack.addLayer(static_cast<SurfaceEffectType>(addType));
            selectedLayer = static_cast<int>(stack.layers.size()) - 1;
            changed = true;
        }
        if (ImGui::Button("Clear Stack")) {
            stack.clear();
            selectedLayer = -1;
            changed = true;
        }
        if (selectedLayer >= static_cast<int>(stack.layers.size())) selectedLayer = -1;

        // ── Inspector ─────────────────────────────────────────────────────
        if (selectedLayer >= 0) {
            SurfaceEffectLayer& l = stack.layers[static_cast<size_t>(selectedLayer)];
            ImGui::Separator();
            ImGui::Text("Inspecting: %s", l.name.c_str());
            if (ImGui::CollapsingHeader("General", ImGuiTreeNodeFlags_DefaultOpen)) {
                char nameBuf[96];
                std::snprintf(nameBuf, sizeof(nameBuf), "%s", l.name.c_str());
                if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
                    l.name = nameBuf;
                    changed = true;
                }
                const int previousType = static_cast<int>(l.type);
                if (ImGui::BeginCombo("Type", surfaceEffectTypeName(l.type))) {
                    for (int i = 0; i < static_cast<int>(typeNames.size()); ++i) {
                        if (ImGui::Selectable(typeNames[static_cast<size_t>(i)],
                                              static_cast<int>(l.type) == typeValues[static_cast<size_t>(i)])) {
                            l.type = static_cast<SurfaceEffectType>(typeValues[static_cast<size_t>(i)]);
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                if (static_cast<int>(l.type) != previousType) {
                    const std::string keepName = l.name;
                    l.setTypeDefaults();
                    l.name = keepName;
                    changed = true;
                }
                changed |= ImGui::Checkbox("Enabled", &l.enabled);
                int mode = static_cast<int>(l.mode);
                const bool supportsGeo = surfaceEffectTypeSupportsGeometry(l.type);
                const char* modes[2] = {"Appearance (Visual)", "Geometric SDF"};
                if (supportsGeo && l.type != SurfaceEffectType::SmoothSdf) {
                    if (ImGui::Combo("Execution Mode", &mode, modes, 2)) {
                        l.mode = static_cast<SurfaceEffectMode>(mode);
                        changed = true;
                    }
                } else {
                    ImGui::TextDisabled("Execution: %s",
                        l.type == SurfaceEffectType::SmoothSdf
                            ? "Geometric SDF (Smooth SDF)"
                            : "Surface Appearance (visual only)");
                }
                int space = static_cast<int>(l.space);
                const char* spaces[4] = {"World 3D", "Surface Mapping",
                                         "Object / Local", "Triplanar"};
                if (ImGui::Combo("Coordinates", &space, spaces, 4)) {
                    l.space = static_cast<SurfaceEffectSpace>(
                        std::clamp(space, 0, 3));
                    changed = true;
                }
                changed |= ImGui::DragFloat("Intensity", &l.intensity, 0.01f, 0.0f, 2.0f);
                changed |= ImGui::DragFloat3("Spatial Scale (m)", &l.spatialScale.x, 0.01f, 0.001f, 20.0f);
                changed |= ImGui::DragFloat("Frequency", &l.frequency, 0.02f, 0.01f, 32.0f);
                changed |= ImGui::SliderFloat("Threshold", &l.threshold, 0.0f, 1.0f);
                changed |= ImGui::DragFloat("Edge Width", &l.edgeWidth, 0.002f, 0.001f, 0.8f);
                changed |= ImGui::DragFloat("Blend Amount", &l.blendAmount, 0.01f, 0.0f, 1.0f);
                int blend = static_cast<int>(l.blendMode);
                if (ImGui::BeginCombo("Layer Blend", surfaceEffectBlendModeName(l.blendMode))) {
                    for (uint32_t i = 0; i < kSurfaceEffectBlendModeCount; ++i) {
                        const auto bm = static_cast<SurfaceEffectBlendMode>(i);
                        if (ImGui::Selectable(surfaceEffectBlendModeName(bm), blend == static_cast<int>(i))) {
                            l.blendMode = bm;
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                int seed = static_cast<int>(l.seed);
                if (ImGui::InputInt("Seed", &seed)) {
                    l.seed = static_cast<uint32_t>(std::max(0, seed));
                    changed = true;
                }
                changed |= ImGui::DragFloat3("Direction", &l.direction.x, 0.02f, -4.0f, 4.0f);
                changed |= ImGui::DragFloat3("Orientation", &l.orientation.x, 0.02f, -4.0f, 4.0f);
                changed |= ImGui::ColorEdit3("Tint", &l.tint.x);
                changed |= ImGui::ColorEdit3("Emissive Colour", &l.emissiveColor.x);
                changed |= ImGui::DragFloat("Height Scale (m)", &l.heightScale, 0.0002f, 0.0f, 0.2f);
            }
            if (ImGui::CollapsingHeader("SDF Mask")) {
                int mask = static_cast<int>(l.maskType);
                if (ImGui::BeginCombo("Mask Type", surfaceEffectMaskTypeName(l.maskType))) {
                    for (uint32_t i = 0; i < kSurfaceEffectMaskTypeCount; ++i) {
                        const auto mt = static_cast<SurfaceEffectMaskType>(i);
                        if (ImGui::Selectable(surfaceEffectMaskTypeName(mt), mask == static_cast<int>(i))) {
                            l.maskType = mt;
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                if (l.maskType != SurfaceEffectMaskType::None) {
                    changed |= ImGui::DragFloat("Mask Radius", &l.maskRadius, 0.01f, 0.001f, 20.0f);
                    changed |= ImGui::DragFloat("Mask Length", &l.maskLength, 0.01f, 0.001f, 20.0f);
                    changed |= ImGui::DragFloat("Mask Width", &l.maskWidth, 0.01f, 0.001f, 20.0f);
                    changed |= ImGui::DragFloat("Mask Height", &l.maskHeight, 0.01f, 0.001f, 20.0f);
                    changed |= ImGui::DragFloat("Mask Repeat", &l.maskRepeat, 0.01f, 0.01f, 64.0f);
                    changed |= ImGui::DragFloat("Mask Density", &l.maskDensity, 0.01f, 0.0f, 4.0f);
                    changed |= ImGui::SliderFloat("Mask Threshold", &l.maskThreshold, 0.0f, 1.0f);
                    changed |= ImGui::DragFloat("Mask Edge Width", &l.maskEdge, 0.002f, 0.001f, 0.8f);
                    changed |= ImGui::SliderFloat("Mask Variation", &l.maskVariation, 0.0f, 1.0f);
                    changed |= ImGui::SliderFloat("Mask Warp", &l.maskWarp, 0.0f, 4.0f);
                    changed |= ImGui::DragFloat3("Mask Direction", &l.maskDirection.x, 0.02f, -4.0f, 4.0f);
                    changed |= ImGui::DragFloat3("Mask Orientation", &l.maskOrientation.x, 0.02f, -4.0f, 4.0f);
                    if (l.maskType == SurfaceEffectMaskType::Graph) {
                        int g = l.maskGraphIndex;
                        if (ImGui::InputInt("Mask Graph Index", &g)) {
                            l.maskGraphIndex = g;
                            changed = true;
                        }
                    }
                }
            }
            if (ImGui::CollapsingHeader("Material & Graph Source")) {
                int mat = l.materialIndex;
                if (ImGui::InputInt("Additional Material Index (-1 none)", &mat)) {
                    l.materialIndex = materialCount > 0
                        ? std::clamp(mat, -1, static_cast<int>(materialCount) - 1)
                        : std::clamp(mat, -1, 4095);
                    changed = true;
                }
                int graph = l.graphIndex;
                if (ImGui::InputInt("Procedural Graph Index (-1 none)", &graph)) {
                    l.graphIndex = graph;
                    changed = true;
                }
                changed |= ImGui::Checkbox("Graph From Lab Entry Table", &l.graphEntryTable);
                for (int c = 0; c < 8; ++c) {
                    ImGui::SeparatorText(surfaceEffectChannelName(c));
                    changed |= channelRow(surfaceEffectChannelName(c),
                                          l.channels.at(c), materialCount);
                }
            }
            if (ImGui::CollapsingHeader("Geometry")) {
                if (surfaceEffectTypeSupportsGeometry(l.type)) {
                    bool affect = l.isGeometric();
                    if (ImGui::Checkbox("Affect Geometry (Geometric SDF)", &affect)) {
                        l.mode = affect ? SurfaceEffectMode::Geometric : SurfaceEffectMode::Visual;
                        if (!affect && l.type == SurfaceEffectType::SmoothSdf) {
                            l.type = SurfaceEffectType::Erosion;
                        }
                        l.clamp();
                        changed = true;
                    }
                } else {
                    ImGui::TextDisabled("This effect type is surface appearance only.");
                }
                const bool geo = l.isGeometric();
                ImGui::BeginDisabled(!geo);
                int op = static_cast<int>(l.geometryOperation);
                if (ImGui::BeginCombo("Geometry Operation", surfaceEffectGeometryOperationName(l.geometryOperation))) {
                    for (uint32_t i = 0; i < kSurfaceEffectGeometryOperationCount; ++i) {
                        const auto o = static_cast<SurfaceEffectGeometryOperation>(i);
                        if (ImGui::Selectable(surfaceEffectGeometryOperationName(o), op == static_cast<int>(i))) {
                            l.geometryOperation = o;
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                changed |= ImGui::DragFloat("Depth (m, + carves)", &l.depth, 0.0005f, -0.1f, 0.1f);
                changed |= ImGui::DragFloat("Max Displacement Bound (m)", &l.maxBound, 0.001f, 0.0f, 0.25f);
                changed |= ImGui::DragFloat("Feature Wavelength (m)", &l.wavelength, 0.002f, 0.002f, 5.0f);
                changed |= ImGui::DragFloat("Lipschitz Bound", &l.lipschitz, 0.05f, 1.0f, 64.0f);
                changed |= ImGui::DragFloat("Smooth CSG Width (m)", &l.smoothness, 0.001f, 0.0001f, 0.2f);
                ImGui::EndDisabled();
            }
            if (ImGui::CollapsingHeader("LOD / Filtering")) {
                changed |= ImGui::SliderFloat("LOD Scale (pixels)", &l.lodScale, 0.25f, 8.0f);
                changed |= ImGui::SliderFloat("LOD Bias (octaves)", &l.lodBias, -4.0f, 4.0f);
                ImGui::TextDisabled("Sub-pixel features fade continuously; fixed noise octaves use Nyquist filtering.");
            }
            std::string validationError;
            if (!l.validate(&validationError))
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.30f, 1.0f), "Validation: %s", validationError.c_str());
        }
        ImGui::EndDisabled();
        return changed;
    }
};
