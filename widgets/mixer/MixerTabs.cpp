#include "MixerTabs.hpp"

#include <imgui.h>

#include <algorithm>
#include <string>

#include "../../materials/GroupMixerSettings.hpp"
#include "../../materials/MaterialMixLibrary.hpp"
#include "../../materials/TextureMaterialMixer.hpp"
#include "components/MixerNoiseControls.hpp"

namespace mixer_ui {

GroupMixerSettings* Context::selectedSettings() const {
    if (targetKind == 0) {
        if (targetIndex < 0 || static_cast<size_t>(targetIndex) >= library.groupCount())
            return nullptr;
        return &library.group(static_cast<uint32_t>(targetIndex)).mixer;
    }
    if (targetIndex < 0 || static_cast<size_t>(targetIndex) >= library.terrainMixerCount())
        return nullptr;
    return &library.terrainMixer(static_cast<uint32_t>(targetIndex)).mixer;
}

bool drawMixersTab(Context& context) {
    BrushEntry* entry = context.entry;
    if (!entry) {
        ImGui::TextDisabled("Select a brush entry to assign a mixer.");
        return false;
    }
    bool changed = false;
    ImGui::TextDisabled("Reusable Texture Mixer (material ids + normalized weights)");
    int mixerId = entry->textureMixerId;
    if (ImGui::InputInt("Mixer id", &mixerId)) {
        entry->textureMixerId = std::clamp(mixerId, -1,
            static_cast<int>(context.library.textureMixerCount()) - 1);
        if (entry->textureMixerId >= 0)
            entry->textureMixerBrush = context.library.bindTextureMixer(
                static_cast<uint32_t>(entry->textureMixerId));
        changed = true;
    }
    if (ImGui::SliderFloat("Stroke blend with existing mixer",
                           &entry->textureMixerBlend, 0.0f, 1.0f, "%.3f"))
        changed = true;
    if (ImGui::Button("Create / use Grass 50 + Sand 50 mixer")) {
        TextureMaterialMixer mixer;
        mixer.name = "Grass 50 / Sand 50";
        mixer.addMaterial(3u, 0.5f);
        mixer.addMaterial(8u, 0.5f);
        mixer.normalize();
        const int id = context.library.getOrCreateTextureMixer(mixer);
        if (id >= 0) {
            entry->textureMixerId = id;
            entry->textureMixerBrush = context.library.bindTextureMixer(
                static_cast<uint32_t>(id));
            changed = true;
        }
    }
    ImGui::SeparatorText("Shared mixers");
    for (size_t i = 0; i < context.library.textureMixerCount(); ++i) {
        const TextureMaterialMixer& mixer =
            context.library.textureMixer(static_cast<uint32_t>(i));
        const std::string label = std::to_string(i) + ": " + mixer.name;
        if (!ImGui::CollapsingHeader(label.c_str())) continue;
        for (const TextureMaterialMixer::Entry& e : mixer.entries)
            ImGui::Text("material %u  weight %.3f", e.material, e.weight);
    }
    return changed;
}

bool drawNoiseTab(Context& context) {
    ImGui::TextDisabled("Both mixing levels share the same noise settings.");
    static const char* kTargets[] = {"Material Group", "Terrain Mixer"};
    if (ImGui::Combo("Target", &context.targetKind, kTargets, 2))
        context.targetIndex = 0;
    const int maxIndex = context.targetKind == 0
                             ? static_cast<int>(context.library.groupCount()) - 1
                             : static_cast<int>(context.library.terrainMixerCount()) - 1;
    context.targetIndex = std::clamp(context.targetIndex, 0, std::max(0, maxIndex));
    ImGui::InputInt("Index", &context.targetIndex);
    context.targetIndex = std::clamp(context.targetIndex, 0, std::max(0, maxIndex));

    GroupMixerSettings* settings = context.selectedSettings();
    if (!settings) {
        ImGui::TextDisabled("No mixer at this index.");
        return false;
    }
    return MixerNoiseControls::draw("mixerNoise", *settings);
}

} // namespace mixer_ui
