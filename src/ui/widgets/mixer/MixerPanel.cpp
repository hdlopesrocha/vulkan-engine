#include "src/ui/widgets/mixer/MixerPanel.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#include "src/geometry/materials/MaterialGroup.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/geometry/materials/TextureMaterialMixer.hpp"
#include "src/geometry/materials/TerrainGroupEntry.hpp"
#include "src/geometry/materials/TerrainGroupMixer.hpp"
#include "src/ui/widgets/components/PaginatedTexturePicker.hpp"
#include "src/ui/widgets/textures/components/MaterialGroupEditor.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/ui/widgets/mixer/components/MaskPreview.hpp"
#include "src/ui/widgets/mixer/components/MaterialPicker.hpp"
#include "src/ui/widgets/mixer/components/MixerNoiseControls.hpp"

namespace mixer_ui {
namespace {

enum Kind { GroupKind = 0, TerrainKind = 1, TextureKind = 2 };

GroupMixerSettings& maskFor(Context& ctx, uint32_t id) {
    auto [it, inserted] = ctx.maskSettings.try_emplace(id);
    if (inserted) it->second = GroupMixerSettings{};
    return it->second;
}

uint32_t groupMaterial(const MaterialMixLibrary& library, uint32_t groupId) {
    if (groupId >= library.groupCount()) return 0;
    const MaterialGroup& group = library.group(groupId);
    return group.variations.empty() ? 0 : group.variations.front().materialIndex;
}

} // namespace

bool drawMixerPanel(Context& ctx) {
    bool changed = false;
    const size_t groupCount = ctx.library.groupCount();
    const size_t terrainCount = ctx.library.terrainMixerCount();
    const size_t textureCount = ctx.library.textureMixerCount();

    const auto albedo = [&ctx](uint32_t material) -> ImTextureID {
        if (!ctx.textures || material >= ctx.textures->layerAmount) return 0;
        return ctx.textures->getImTexture(material, 0);
    };

    ImGui::SeparatorText("Mixer navigator");
    if (ImGui::Button("New group mixer")) {
        MaterialGroup group;
        group.name = "Group Mixer " + std::to_string(groupCount);
        group.variations = {{3u, 1.0f, 0.0f, 0}, {8u, 1.0f, 0.0f, 0}};
        ctx.selectedKind = GroupKind;
        ctx.selectedMixer = static_cast<int>(ctx.library.addGroup(std::move(group)));
        return true;
    }
    ImGui::SameLine();
    if (ImGui::Button("New terrain mixer")) {
        TerrainGroupMixer mixer;
        mixer.name = "Terrain Mixer " + std::to_string(terrainCount);
        mixer.groups = {{0u, 0u, 1.0f, 0},
                        {std::min<uint32_t>(1u, static_cast<uint32_t>(groupCount)), 0u, 1.0f, 0}};
        ctx.selectedKind = TerrainKind;
        ctx.selectedMixer = static_cast<int>(ctx.library.addTerrainMixer(std::move(mixer)));
        return true;
    }
    ImGui::SameLine();
    if (ImGui::Button("New texture mixer")) {
        TextureMaterialMixer mixer;
        mixer.name = "Texture Mixer " + std::to_string(textureCount);
        mixer.addMaterial(3u, 0.5f);
        mixer.addMaterial(8u, 0.5f);
        mixer.normalize();
        ctx.selectedKind = TextureKind;
        ctx.selectedMixer = static_cast<int>(ctx.library.addTextureMixer(mixer));
        maskFor(ctx, static_cast<uint32_t>(ctx.selectedMixer));
        return true;
    }

    // Same paginated picker as the Textures panel, with mask tiles instead of
    // texture images: three rows per page and page navigation.
    struct Tile {
        int kind;
        size_t index;
        std::string label;
        const GroupMixerSettings* mask;
        uint32_t source;
        uint32_t target;
        size_t entries;
    };
    std::vector<Tile> tiles;
    for (size_t i = 0; i < groupCount; ++i) {
        const MaterialGroup& g = ctx.library.group(static_cast<uint32_t>(i));
        const uint32_t src = groupMaterial(ctx.library, g.id);
        const uint32_t dst = g.variations.size() > 1 ? g.variations[1].materialIndex : src;
        tiles.push_back({GroupKind, i, "G: " + g.name, &g.mixer, src, dst, g.variations.size()});
    }
    for (size_t i = 0; i < terrainCount; ++i) {
        const TerrainGroupMixer& m = ctx.library.terrainMixer(static_cast<uint32_t>(i));
        const uint32_t a = m.groups.empty() ? 0 : m.groups[0].group;
        const uint32_t b = m.groups.size() > 1 ? m.groups[1].group : a;
        tiles.push_back({TerrainKind, i, "T: " + m.name, &m.mixer,
                         groupMaterial(ctx.library, a), groupMaterial(ctx.library, b),
                         m.groups.size()});
    }
    for (size_t i = 0; i < textureCount; ++i) {
        const TextureMaterialMixer& m = ctx.library.textureMixer(static_cast<uint32_t>(i));
        const uint32_t a = m.entries.empty() ? 0 : m.entries[0].material;
        const uint32_t b = m.entries.size() > 1 ? m.entries[1].material : a;
        tiles.push_back({TextureKind, i, "M: " + m.name,
                         &maskFor(ctx, static_cast<uint32_t>(i)), a, b, m.entries.size()});
    }

    size_t selected = 0;
    for (size_t i = 0; i < tiles.size(); ++i) {
        if (tiles[i].kind == ctx.selectedKind &&
            tiles[i].index == static_cast<size_t>(std::max(0, ctx.selectedMixer))) {
            selected = i;
            break;
        }
    }
    std::vector<std::string> navLabels;
    navLabels.reserve(tiles.size());
    for (const Tile& t : tiles)
        navLabels.push_back(t.label + " (" + std::to_string(t.entries) + ")");
    const auto labelAt = [&navLabels](size_t i) -> const char* { return navLabels[i].c_str(); };
    const auto drawMask = [&tiles, &ctx](size_t i, const ImVec2& pos, const ImVec2& max) {
        const Tile& t = tiles[i];
        MaskPreview::drawTile(ImGui::GetWindowDrawList(), pos, max, *t.mask,
                              ctx.noise, ctx.heights, t.source, t.target);
    };
    if (PaginatedTexturePicker::render("mixerNavigator", tiles.size(),
            selected, ctx.navigatorPage, {}, labelAt, drawMask, 56.0f, 3)) {
        ctx.selectedKind = tiles[selected].kind;
        ctx.selectedMixer = static_cast<int>(tiles[selected].index);
    }

    const size_t kindCount = ctx.selectedKind == GroupKind ? groupCount
        : ctx.selectedKind == TerrainKind ? terrainCount : textureCount;
    if (kindCount == 0) {
        ImGui::TextDisabled("No mixer of this kind yet.");
        return changed;
    }
    if (ctx.selectedMixer < 0 || static_cast<size_t>(ctx.selectedMixer) >= kindCount)
        ctx.selectedMixer = 0;
    const uint32_t index = static_cast<uint32_t>(ctx.selectedMixer);

    GroupMixerSettings* mask = nullptr;
    uint32_t source = 0, target = 0;
    std::string name;
    if (ctx.selectedKind == GroupKind) {
        MaterialGroup& g = ctx.library.group(index);
        name = g.name; mask = &g.mixer;
        if (g.variations.empty()) g.variations.push_back({3u, 1.0f, 0.0f, 0});
        if (g.variations.size() == 1) g.variations.push_back({8u, 1.0f, 0.0f, 0});
        source = g.variations[0].materialIndex;
        target = g.variations[1].materialIndex;
    } else if (ctx.selectedKind == TerrainKind) {
        TerrainGroupMixer& m = ctx.library.terrainMixer(index);
        name = m.name; mask = &m.mixer;
        while (m.groups.size() < 2)
            m.groups.push_back({std::min<uint32_t>(1u, static_cast<uint32_t>(groupCount)), 0u, 1.0f, 0});
        source = m.groups[0].group;
        target = m.groups[1].group;
    } else {
        TextureMaterialMixer& m = ctx.library.textureMixer(index);
        name = m.name; mask = &maskFor(ctx, index);
        while (m.entries.size() < 2) m.addMaterial(m.entries.empty() ? 3u : 8u, 1.0f);
        source = m.entries[0].material;
        target = m.entries[1].material;
    }

    ImGui::SeparatorText("Selected mixer");
    std::array<char, 128> nameBuffer{};
    std::snprintf(nameBuffer.data(), nameBuffer.size(), "%s", name.c_str());
    if (ImGui::InputText("Name", nameBuffer.data(), nameBuffer.size())) {
        const std::string renamed = nameBuffer.data();
        if (ctx.selectedKind == GroupKind) ctx.library.group(index).name = renamed;
        else if (ctx.selectedKind == TerrainKind) ctx.library.terrainMixer(index).name = renamed;
        else ctx.library.textureMixer(index).name = renamed;
        changed = true;
    }

    if (!ctx.textures) {
        ImGui::TextDisabled("No texture array bound.");
        return changed;
    }

    // Source and target in two columns.
    const char* labels[] = {ctx.selectedKind == TerrainKind ? "Source group" : "Source material",
                            ctx.selectedKind == TerrainKind ? "Target group" : "Target material"};
    ImGui::Columns(2, "mixerSides", true);
    for (size_t side = 0; side < 2; ++side) {
        uint32_t material = source;
        uint32_t groupId = 0;
        bool isGroup = ctx.selectedKind == TerrainKind;
        ImGui::SeparatorText(labels[side]);
        if (MaterialPicker::draw(labels[side], *ctx.textures, ctx.library,
                                 material, groupId, isGroup, ctx.pickerPages[side])) {
            if (ctx.selectedKind == GroupKind) {
                ctx.library.group(index).variations[side].materialIndex = material;
            } else if (ctx.selectedKind == TerrainKind) {
                ctx.library.terrainMixer(index).groups[side].group = groupId;
                ctx.library.terrainMixer(index).groups[side].primaryMaterial = material;
            } else {
                auto& e = ctx.library.textureMixer(index).entries[side];
                e.material = material; e.group = groupId; e.flags = isGroup ? 1u : 0u;
            }
            changed = true;
        }
        ImGui::NextColumn();
    }
    ImGui::Columns(1);

    // Every authored field of the selected record.
    if (ctx.selectedKind == GroupKind) {
        MaterialGroupEditor::draw("groupAspects", ctx.library.group(index),
                                  static_cast<uint32_t>(ctx.materialIndex),
                                  albedo, changed);
    } else if (ctx.selectedKind == TerrainKind) {
        TerrainGroupMixer& m = ctx.library.terrainMixer(index);
        ImGui::SeparatorText("Terrain group entries");
        for (size_t i = 0; i < m.groups.size(); ++i) {
            auto& e = m.groups[i];
            ImGui::PushID(static_cast<int>(i));
            int groupId = static_cast<int>(e.group), primary = static_cast<int>(e.primaryMaterial);
            int flags = static_cast<int>(e.flags);
            changed |= ImGui::DragInt("Group", &groupId, 1.0f, 0,
                                      static_cast<int>(groupCount));
            changed |= ImGui::DragInt("Primary", &primary, 1.0f, 0,
                                      static_cast<int>(ctx.textures->layerAmount));
            changed |= ImGui::SliderFloat("Weight", &e.weight, 0.0f, 1.0f);
            changed |= ImGui::DragInt("Flags", &flags, 1.0f, 0, 15);
            if (m.groups.size() > 1 && ImGui::Button("Remove")) {
                m.groups.erase(m.groups.begin() + static_cast<ptrdiff_t>(i));
                changed = true; ImGui::PopID(); break;
            }
            e.group = static_cast<uint32_t>(std::max(0, groupId));
            e.primaryMaterial = static_cast<uint32_t>(std::max(0, primary));
            e.flags = static_cast<uint32_t>(std::clamp(flags, 0, 15));
            ImGui::PopID();
        }
        if (m.groups.size() < TerrainGroupMixer::kMaxGroups &&
            ImGui::Button("Add group entry")) {
            m.groups.push_back({0u, 0u, 1.0f, 0});
            changed = true;
        }
        changed |= MixerNoiseControls::draw("terrainMask", *mask);
    } else {
        TextureMaterialMixer& m = ctx.library.textureMixer(index);
        ImGui::SeparatorText("Texture mixer entries");
        for (size_t i = 0; i < m.entries.size(); ++i) {
            auto& e = m.entries[i];
            ImGui::PushID(static_cast<int>(i));
            int material = static_cast<int>(e.material);
            changed |= ImGui::DragInt("Material", &material, 1.0f, 0,
                                      static_cast<int>(ctx.textures->layerAmount));
            changed |= ImGui::SliderFloat("Weight", &e.weight, 0.0f, 1.0f);
            int groupId = static_cast<int>(e.group), flags = static_cast<int>(e.flags);
            changed |= ImGui::DragInt("Group", &groupId, 1.0f, 0,
                                      static_cast<int>(groupCount));
            changed |= ImGui::DragInt("Flags", &flags, 1.0f, 0, 15);
            changed |= ImGui::DragFloat4("Vegetation", &e.vegetation.x, 0.01f, 0.0f, 1.0f);
            changed |= ImGui::DragFloat4("Tint canopy", &e.tintCanopy.x, 0.01f, 0.0f, 2.0f);
            e.material = static_cast<uint32_t>(std::max(0, material));
            e.group = static_cast<uint32_t>(std::max(0, groupId));
            e.flags = static_cast<uint32_t>(std::clamp(flags, 0, 15));
            if (m.entries.size() > 1 && ImGui::Button("Remove")) {
                m.removeMaterial(e.material);
                changed = true; ImGui::PopID(); break;
            }
            ImGui::PopID();
        }
        if (m.entries.size() < TextureMaterialMixer::kMaxContributions &&
            ImGui::Button("Add entry")) {
            m.addMaterial(static_cast<uint32_t>(ctx.materialIndex), 1.0f);
            m.normalize();
            changed = true;
        }
        changed |= MixerNoiseControls::draw("textureMask", *mask);
    }

    ImGui::SeparatorText("Mask preview (black = source, white = target)");
    MaskPreview::draw("selectedMask", *mask, ctx.noise, ctx.heights, source, target, 128.0f);
    return changed;
}

} // namespace mixer_ui
