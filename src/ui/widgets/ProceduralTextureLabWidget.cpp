#include "src/ui/widgets/ProceduralTextureLabWidget.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include <imgui.h>

#include "src/geometry/procedural/lab/LabCompositionMath.hpp"
#include "src/geometry/procedural/lab/LabPreset.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialGenerator.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/ProceduralTextureSourceMetrics.hpp"
#include "src/geometry/procedural/ProceduralTextureStudioCatalog.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/ui/widgets/ProceduralSettingsEditor.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

namespace {

std::string lowerCopy(const char* text) {
    std::string s = text ? text : "";
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string sanitizeStem(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (std::isalnum(c) || c == '-' || c == '_') out.push_back(static_cast<char>(c));
        else if (std::isspace(c)) out.push_back('_');
    }
    if (out.empty()) out = "preset";
    return out;
}

int previewDebugId(LabPreviewMode mode) {
    switch (mode) {
        case LabPreviewMode::Final: return 0;
        case LabPreviewMode::Albedo: return static_cast<int>(DebugMode::Albedo);
        case LabPreviewMode::Normal: return static_cast<int>(DebugMode::ShadingNormal);
        case LabPreviewMode::HeightRelief:
            return static_cast<int>(DebugMode::LabHeightRelief);
        case LabPreviewMode::Roughness: return static_cast<int>(DebugMode::Roughness);
        case LabPreviewMode::Metallic:
            return static_cast<int>(DebugMode::LabMetallic);
        case LabPreviewMode::AmbientOcclusion:
            return static_cast<int>(DebugMode::AmbientOcclusion);
        case LabPreviewMode::MaterialDistribution:
            return static_cast<int>(DebugMode::LabMaterialDistribution);
        case LabPreviewMode::SdfGeometry:
            return static_cast<int>(DebugMode::LabSdfGeometry);
        case LabPreviewMode::NoiseVisualization:
            return static_cast<int>(DebugMode::LabNoiseVisualization);
        default: return 0;
    }
}

}  // namespace

ProceduralTextureLabWidget::ProceduralTextureLabWidget(
    ProceduralTextureLabState* state, ProceduralMaterialGenerator* generator,
    TextureArrayManager* textures, Settings* settings,
    EditedCallback onEdited, OrbitCallback onOrbit, ZoomCallback onZoom,
    ResetCameraCallback onResetCamera)
    : Widget("Procedural Texture Lab", WidgetCategory::Materials, u8"\uf1b2"),
      state_(state), generator_(generator), textures_(textures),
      settings_(settings), onEdited_(std::move(onEdited)),
      onOrbit_(std::move(onOrbit)), onZoom_(std::move(onZoom)),
      onResetCamera_(std::move(onResetCamera)) {
    open_ = true;
    refreshUserPresets();
}

void ProceduralTextureLabWidget::setSceneActive(bool active) {
    sceneActive_ = active;
    if (active) {
        refreshUserPresets();
        applyPreviewDebugMode();
    }
}

void ProceduralTextureLabWidget::applyPreviewDebugMode() {
    if (!state_ || !settings_) return;
    // An explicit headless debug-view override (VULKAN_DEBUG_MODE) must
    // survive Lab scene activation and preset loads so diagnostics such as
    // the SVSO virtual views are not replaced by the Lab preview mode.
    if (std::getenv("VULKAN_DEBUG_MODE") != nullptr) return;
    settings_->debugMode = previewDebugId(state_->previewMode);
}

void ProceduralTextureLabWidget::notifyEdited(bool geometryRebuild) {
    if (!state_) return;
    state_->touch();
    if (onEdited_) onEdited_(geometryRebuild);
}

void ProceduralTextureLabWidget::refreshUserPresets() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories("lab_presets", ec);
    userPresetFiles_.clear();
    if (fs::exists("lab_presets", ec)) {
        for (const auto& entry : fs::directory_iterator("lab_presets", ec)) {
            if (!entry.is_regular_file()) continue;
            if (entry.path().extension() == ".ptlab")
                userPresetFiles_.push_back(entry.path().stem().string());
        }
    }
    std::sort(userPresetFiles_.begin(), userPresetFiles_.end());
    if (userPresetIndex_ >= static_cast<int>(userPresetFiles_.size()))
        userPresetIndex_ = static_cast<int>(userPresetFiles_.size()) - 1;
}

std::string ProceduralTextureLabWidget::userPresetPath(const std::string& name) const {
    return "lab_presets/" + sanitizeStem(name) + ".ptlab";
}

bool ProceduralTextureLabWidget::loadBuiltInPreset(int index) {
    const auto& presets = builtInLabPresets();
    if (index < 0 || index >= static_cast<int>(presets.size()) || !state_) return false;
    *state_ = presets[static_cast<size_t>(index)].state;
    state_->touch();
    currentUserFile_.clear();
    std::snprintf(presetName_, sizeof(presetName_), "%s", presets[static_cast<size_t>(index)].name.c_str());
    statusMessage_ = "Loaded built-in preset: " + presets[static_cast<size_t>(index)].name;
    applyPreviewDebugMode();
    notifyEdited(true);
    return true;
}

bool ProceduralTextureLabWidget::loadUserPreset(const std::string& fileStem) {
    if (!state_) return false;
    const std::string path = "lab_presets/" + fileStem + ".ptlab";
    LabPreset preset;
    std::string error;
    if (!loadLabPreset(preset, path, &error)) {
        statusMessage_ = "Load failed: " + error;
        return false;
    }
    *state_ = preset.state;
    state_->touch();
    std::snprintf(presetName_, sizeof(presetName_), "%s", preset.name.c_str());
    currentUserFile_ = path;
    statusMessage_ = "Loaded preset: " + preset.name + " (" + path + ")";
    applyPreviewDebugMode();
    notifyEdited(true);
    return true;
}

bool ProceduralTextureLabWidget::saveCurrentPreset(const std::string& name) {
    if (!state_) return false;
    const std::string clean = name.empty() ? "Preset" : name;
    LabPreset preset;
    preset.name = clean;
    preset.state = *state_;
    preset.builtIn = false;
    std::string error;
    const std::string path = userPresetPath(clean);
    if (!saveLabPreset(preset, path, &error)) {
        statusMessage_ = "Save failed: " + error;
        return false;
    }
    currentUserFile_ = path;
    std::snprintf(presetName_, sizeof(presetName_), "%s", clean.c_str());
    refreshUserPresets();
    for (size_t i = 0; i < userPresetFiles_.size(); ++i) {
        if (userPresetFiles_[i] == sanitizeStem(clean)) {
            userPresetIndex_ = static_cast<int>(i);
            break;
        }
    }
    statusMessage_ = "Saved preset: " + path + " (v" + std::to_string(kLabPresetVersion) + ")";
    return true;
}

bool ProceduralTextureLabWidget::deleteCurrentUserPreset() {
    namespace fs = std::filesystem;
    if (currentUserFile_.empty()) {
        statusMessage_ = "Select a saved user preset to delete.";
        return false;
    }
    std::error_code ec;
    if (!fs::remove(currentUserFile_, ec) || ec) {
        statusMessage_ = "Delete failed: " + currentUserFile_;
        return false;
    }
    statusMessage_ = "Deleted preset: " + currentUserFile_;
    currentUserFile_.clear();
    refreshUserPresets();
    userPresetIndex_ = -1;
    return true;
}

bool ProceduralTextureLabWidget::renameCurrentUserPreset(const std::string& newName) {
    namespace fs = std::filesystem;
    if (newName.empty() || !state_) return false;
    const std::string oldPath = currentUserFile_;
    if (!oldPath.empty()) {
        const std::string newPath = userPresetPath(newName);
        if (newPath != oldPath) {
            LabPreset preset;
            preset.name = newName;
            preset.state = *state_;
            std::string error;
            if (!saveLabPreset(preset, newPath, &error)) {
                statusMessage_ = "Rename failed: " + error;
                return false;
            }
            std::error_code ec;
            fs::remove(oldPath, ec);
        }
    }
    const bool ok = saveCurrentPreset(newName);
    if (ok) statusMessage_ = "Renamed preset to: " + newName;
    return ok;
}

bool ProceduralTextureLabWidget::duplicateCurrentPreset() {
    if (!state_) return false;
    std::string copyName = std::string(presetName_) + " Copy";
    std::string path = userPresetPath(copyName);
    int suffix = 2;
    while (std::filesystem::exists(path) && suffix < 100) {
        copyName = std::string(presetName_) + " Copy " + std::to_string(suffix++);
        path = userPresetPath(copyName);
    }
    LabPreset preset;
    preset.name = copyName;
    preset.state = *state_;
    std::string error;
    if (!saveLabPreset(preset, path, &error)) {
        statusMessage_ = "Duplicate failed: " + error;
        return false;
    }
    refreshUserPresets();
    statusMessage_ = "Duplicated preset as: " + copyName;
    return true;
}

void ProceduralTextureLabWidget::restoreDefaults() {
    if (!state_) return;
    *state_ = ProceduralTextureLabState{};
    state_->touch();
    std::snprintf(presetName_, sizeof(presetName_), "Rock Sand Water");
    currentUserFile_.clear();
    statusMessage_ = "Restored lab defaults (Rock to Water plane).";
    applyPreviewDebugMode();
    notifyEdited(true);
}

void ProceduralTextureLabWidget::randomize() {
    if (!state_) return;
    randomizeLabPreset(*state_, 7001u + randomizeCounter_ * 7919u);
    ++randomizeCounter_;
    statusMessage_ = "Randomized distribution/material/studio parameters.";
    notifyEdited(false);
}

void ProceduralTextureLabWidget::render() {
    if (!sceneActive_ || !state_) return;
    if (generator_ && generator_->ready()) generator_->requestThumbnails();
    state_->selectedEntry = state_->entries.empty()
        ? 0u : std::min(state_->selectedEntry,
                        static_cast<uint32_t>(state_->entries.size() - 1u));

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float px = vp->WorkPos.x;
    const float py = vp->WorkPos.y + ImGui::GetFrameHeight() + 22.0f;
    const float W = std::max(vp->WorkSize.x, 640.0f);
    const float H = std::max(vp->WorkSize.y - ImGui::GetFrameHeight() - 24.0f, 420.0f);
    const float leftW = std::clamp(W * 0.21f, 270.0f, 360.0f);
    const float rightW = std::clamp(W * 0.30f, 330.0f, 470.0f);
    const float bottomH = 188.0f;
    const float topH = 92.0f;
    const float contentH = H - bottomH;

    const ImGuiWindowFlags panelFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::SetNextWindowPos(ImVec2(px, py), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(leftW, contentH), ImGuiCond_Always);
    if (ImGui::Begin("##LabLeftPanel", nullptr, panelFlags)) drawLibrary();
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(px + W - rightW, py), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(rightW, contentH), ImGuiCond_Always);
    if (ImGui::Begin("##LabRightPanel", nullptr, panelFlags)) drawRightPanel();
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(px, py + contentH), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(W, bottomH), ImGuiCond_Always);
    if (ImGui::Begin("##LabBottomPanel", nullptr, panelFlags)) drawBottomPanel();
    ImGui::End();

    drawTopToolbar(px + leftW, py, W - leftW - rightW, topH);
    drawViewportInput(px + leftW, py + topH, W - leftW - rightW,
                      contentH - topH);

    if (geometryEditPending_ && !ImGui::IsAnyItemActive()) {
        geometryEditPending_ = false;
        notifyEdited(true);
    }
}

void ProceduralTextureLabWidget::drawLibrary() {
    ImGuiHelpers::SectionTitle("Material Library");
    ImGui::TextDisabled("113 procedural materials - GPU thumbnails");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##lab_search", "Search name / family / subtype...",
                             searchBuf_, sizeof(searchBuf_));
    std::string currentFamily = familyFilter_ < 0
        ? "All families"
        : proceduralTextureFamilyName(static_cast<ProceduralTextureFamily>(familyFilter_));
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##lab_family_filter", currentFamily.c_str())) {
        if (ImGui::Selectable("All families", familyFilter_ < 0)) familyFilter_ = -1;
        for (uint32_t f = 0; f < kProceduralTextureFamilyCount; ++f) {
            const char* name = proceduralTextureFamilyName(static_cast<ProceduralTextureFamily>(f));
            if (ImGui::Selectable(name, familyFilter_ == static_cast<int>(f)))
                familyFilter_ = static_cast<int>(f);
        }
        ImGui::EndCombo();
    }

    const std::string query = lowerCopy(searchBuf_);
    std::vector<uint32_t> filtered;
    filtered.reserve(kProceduralTextureBaseCount);
    for (uint32_t base = 0; base < kProceduralTextureBaseCount; ++base) {
        const ProceduralTextureInfo* info = proceduralTextureInfo(base);
        if (!info) continue;
        if (familyFilter_ >= 0 && static_cast<int>(info->family) != familyFilter_)
            continue;
        if (!query.empty()) {
            std::string hay = lowerCopy(info->name) + " " +
                lowerCopy(proceduralTextureFamilyName(info->family)) + " " +
                lowerCopy(proceduralTextureSubtypeName(info->family,
                                                       info->defaultSubtype));
            if (hay.find(query) == std::string::npos) continue;
        }
        filtered.push_back(base);
    }
    selectedLibraryBase_ = std::clamp(selectedLibraryBase_, 0u,
                                     kProceduralTextureBaseCount - 1u);
    ImGui::TextDisabled("%zu matching material(s)", filtered.size());
    const float previewArea = 168.0f;
    const float listH = std::max(120.0f, ImGui::GetContentRegionAvail().y - previewArea);
    if (ImGui::BeginChild("##lab_library_list", ImVec2(0.0f, listH), true)) {
        if (generator_ && generator_->ready()) generator_->requestThumbnails();
        const bool thumbs = generator_ && generator_->thumbnailsReady();
        for (uint32_t base : filtered) {
            const ProceduralTextureInfo* info = proceduralTextureInfo(base);
            ImGui::PushID(static_cast<int>(base));
            ImTextureID thumb = 0;
            if (thumbs)
                thumb = reinterpret_cast<ImTextureID>(
                    generator_->thumbnailDescriptorSet(base));
            if (thumb) {
                ImGui::Image(thumb, ImVec2(28.0f, 28.0f));
                ImGui::SameLine();
            }
            char label[160];
            std::snprintf(label, sizeof(label), "%3u  %-30s  %s", base,
                          info ? info->name : "?",
                          info ? proceduralTextureFamilyName(info->family) : "?");
            if (ImGui::Selectable(label, base == selectedLibraryBase_))
                selectedLibraryBase_ = base;
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    const uint32_t base = selectedLibraryBase_;
    const ProceduralTextureInfo* info = proceduralTextureInfo(base);
    const ProceduralTextureFamily family = info ? info->family : ProceduralTextureFamily::Ground;
    ImGui::Separator();
    ImGui::Text("%u: %s", base, info ? info->name : "?");
    ImGui::TextDisabled("%s / %s", proceduralTextureFamilyName(family),
                        proceduralTextureSubtypeName(family, info ? info->defaultSubtype : 0u));
    const float thumbSize = 72.0f;
    ImTextureID loadedTex = textures_ ? textures_->getImTexture(base, 0) : 0;
    ImTextureID procTex = 0;
    if (generator_ && generator_->ready() && generator_->thumbnailsReady())
        procTex = reinterpret_cast<ImTextureID>(generator_->thumbnailDescriptorSet(base));
    if (loadedTex) ImGui::Image(loadedTex, ImVec2(thumbSize, thumbSize));
    else ImGui::Dummy(ImVec2(thumbSize, thumbSize));
    ImGui::SameLine();
    if (procTex) ImGui::Image(procTex, ImVec2(thumbSize, thumbSize));
    else ImGui::Dummy(ImVec2(thumbSize, thumbSize));
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::TextDisabled("Loaded texture");
    ImGui::TextDisabled("Procedural GPU");
    ImGui::TextDisabled("%s", generator_ && generator_->ready()
        ? (generator_->thumbnailsReady() ? "thumbnails ready" : "generating thumbnails...")
        : "generator unavailable");
    ImGui::EndGroup();

    const bool full = state_->entries.size() >= kLabMaxCompositionEntries;
    if (full) ImGui::BeginDisabled();
    if (ImGui::Button("Add to Composition", ImVec2(-1.0f, 0.0f))) {
        if (state_->addMaterial(base)) {
            statusMessage_ = "Added " + std::string(info ? info->name : "material") +
                             " to composition.";
            notifyEdited(false);
        }
    }
    if (full) ImGui::EndDisabled();
    if (full) ImGui::TextDisabled("Composition is full (max %u stored entries).",
                                  kLabMaxCompositionEntries);
    if (!statusMessage_.empty()) ImGui::TextWrapped("%s", statusMessage_.c_str());
}

void ProceduralTextureLabWidget::drawCompositionList() {
    ImGuiHelpers::SectionTitle("Composition Entries");
    ImGui::TextDisabled("Stored entries %zu / %u  |  max active %u",
                        state_->entries.size(), kLabMaxCompositionEntries,
                        state_->distribution.maxActiveMaterials);
    if (ImGui::BeginChild("##lab_entries", ImVec2(0.0f, 156.0f), true)) {
        for (uint32_t i = 0; i < state_->entries.size(); ++i) {
            LabCompositionEntry& e = state_->entries[i];
            ImGui::PushID(static_cast<int>(i));
            bool enabled = e.enabled;
            if (ImGui::Checkbox("##enabled", &enabled)) {
                e.enabled = enabled;
                notifyEdited(false);
            }
            ImGui::SameLine();
            const ProceduralTextureInfo* info = proceduralTextureInfo(e.baseMaterial);
            char label[160];
            std::snprintf(label, sizeof(label),
                          "%s  [%u]  weight %.2f  region %.2f-%.2f%s",
                          info ? info->name : "?", e.baseMaterial, e.amount,
                          e.region.x, e.region.y,
                          e.enabled ? "" : " (disabled)");
            if (ImGui::Selectable(label, state_->selectedEntry == i))
                state_->select(i);
            ImGui::SameLine();
            if (ImGui::SmallButton("Dup")) {
                if (state_->duplicateEntry(i) >= 0) {
                    statusMessage_ = "Duplicated composition entry.";
                    notifyEdited(false);
                } else {
                    statusMessage_ = "Composition is full.";
                }
                ImGui::PopID();
                break;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Del")) {
                if (state_->removeEntry(i)) {
                    statusMessage_ = "Removed composition entry.";
                    notifyEdited(false);
                }
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    LabCompositionEntry* e = state_->selected();
    if (!e) return;
    ImGui::PushID("##selected_composition_entry");
    const ProceduralTextureInfo* info = proceduralTextureInfo(e->baseMaterial);
    ImGui::Text("Selected: %s [%u]", info ? info->name : "?", e->baseMaterial);
    bool changed = false;
    changed |= ImGuiComponents::SliderFloatField(
        "Weight", &e->amount, 0.0f, 4.0f, "%.2f",
        "Relative coverage weight. Normalized independently from the internal "
        "primary/secondary/joint/accent percentages; 0 removes it from coverage.");
    changed |= ImGuiComponents::DragFloat2Field(
        "Biome Region (Start / End)", &e->region.x, 0.005f, 0.0f, 1.0f, "%.3f",
        "Drag the left/right biome band bounds on the test plane X axis (0 = left, 1 = right).");
    changed |= ImGuiComponents::SliderFloat2Field(
        "Biome Interval Sliders", &e->region.x, 0.0f, 1.0f, "%.2f",
        "Slider form of the biome band start/end interval.");
    {
        const float width = std::max(0.01f, e->region.y - e->region.x);
        const float center = 0.5f * (e->region.x + e->region.y);
        float size = width;
        float centerEdit = center;
        if (ImGuiComponents::DragFloatField(
                "Biome Size (Width)", &size, 0.005f, 0.02f, 1.0f, "%.3f",
                "Drag the biome band width; the start bound stays fixed.")) {
            e->region.y = std::clamp(e->region.x + size, e->region.x + 0.01f, 1.0f);
            changed = true;
        }
        if (ImGuiComponents::DragFloatField(
                "Biome Center", &centerEdit, 0.005f, 0.0f, 1.0f, "%.3f",
                "Drag the band center while preserving its width.")) {
            const float half = 0.5f * width;
            e->region.x = std::clamp(centerEdit - half, 0.0f, 1.0f - width);
            e->region.y = std::clamp(e->region.x + width, 0.0f, 1.0f);
            changed = true;
        }
    }
    if (changed) {
        e->region.x = std::clamp(e->region.x, 0.0f, 1.0f);
        e->region.y = std::clamp(e->region.y, 0.0f, 1.0f);
        if (e->region.y < e->region.x + 0.01f) {
            e->region.y = std::min(1.0f, e->region.x + 0.01f);
            if (e->region.y <= e->region.x)
                e->region.x = std::max(0.0f, e->region.y - 0.01f);
        }
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Biome Intensity", &e->regionIntensity, 0.0f, 1.0f, "%.2f",
        "Contribution strength of this material inside its biome region.");
    changed |= ImGuiComponents::SliderFloatField(
        "Biome Edge Softness", &e->regionSoftness, 0.0f, 1.0f, "%.2f",
        "Feather width of this biome band boundary, combined with the organic warp noise.");
    changed |= ImGuiComponents::SliderFloatField(
        "Entry Mapping Scale", &e->scale, 0.1f, 6.0f, "%.2f",
        "Multiplier on the pattern tile frequency for this material instance.");
    changed |= ImGuiComponents::SliderFloatField(
        "Blend Intensity", &e->blendIntensity, 0.0f, 1.0f, "%.2f",
        "Strength of the spatial transition noise for this entry.");
    changed |= ImGuiComponents::SliderFloatField(
        "Blend Softness", &e->blendSoftness, 0.0f, 1.0f, "%.2f",
        "Width/softness of this entry's transition boundary.");
    changed |= ImGuiComponents::SliderFloatField(
        "Random Variation", &e->randomVariation, 0.0f, 1.0f, "%.2f",
        "Per-entry spatial weight variation.");
    int seed = static_cast<int>(e->settings.seed % 1000000u);
    if (ImGuiComponents::SliderIntField(
            "Independent Seed", &seed, 0, 999999, "%d",
            "Independent material seed for this instance (duplicates keep separate copies).")) {
        e->settings.seed = static_cast<uint32_t>(std::max(0, seed));
        changed = true;
    }
    if (ImGui::SmallButton("Randomize This Seed")) {
        randomizeCounter_++;
        e->settings.seed = (7001u + randomizeCounter_ * 7919u) % 1000000u;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset Entry Parameters")) {
        state_->resetEntry(state_->selectedEntry);
        changed = true;
    }
    ImGui::PopID();
    if (changed) notifyEdited(false);
}

void ProceduralTextureLabWidget::drawDistribution() {
    if (!ImGui::CollapsingHeader("Distribution / Noise / Coverage",
                                 ImGuiTreeNodeFlags_DefaultOpen))
        return;
    LabDistributionSettings& d = state_->distribution;
    bool changed = false;
    ImGui::TextWrapped(
        "Biome bands run left to right along the test plane X axis. Each entry's "
        "Biome Region sets its normalized interval and Biome Intensity its "
        "strength; Domain Warp and Transition Softness drive the organic edges.");
    const char* styles[] = {"Smooth Blend", "Organic Transitions",
                            "Sharp Transitions", "Noise-Driven Patches"};
    int style = std::clamp(static_cast<int>(d.style), 0, 3);
    ImGui::SetNextItemWidth(300.0f);
    if (ImGui::Combo("Transition Style", &style, styles, 4)) {
        d.style = static_cast<LabDistributionStyle>(style);
        changed = true;
    }
    const char* algos[] = {"Perlin fBm", "Voronoi Cells", "Periodic Wave"};
    int algo = std::clamp(static_cast<int>(d.noiseAlgorithm), 0, 2);
    ImGui::SetNextItemWidth(300.0f);
    if (ImGui::Combo("Noise Algorithm", &algo, algos, 3)) {
        d.noiseAlgorithm = static_cast<LabNoiseAlgorithm>(algo);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Noise Scale", &d.noiseScale, 0.002f, 0.15f, "%.4f",
        "Spatial frequency (1 / metre) of the distribution noise.");
    changed |= ImGuiComponents::SliderFloatField(
        "Noise Frequency", &d.frequency, 1.0f, 10.0f, "%.2f",
        "Base lattice frequency of the selected noise algorithm.");
    const bool perlin = d.noiseAlgorithm == LabNoiseAlgorithm::PerlinFbm;
    const bool voronoi = d.noiseAlgorithm == LabNoiseAlgorithm::Voronoi;
    ImGui::BeginDisabled(!perlin);
    int octaves = d.octaves;
    if (ImGuiComponents::SliderIntField("Octaves", &octaves, 1, 6, "%d",
            "Perlin fBm octave count.")) {
        d.octaves = std::clamp(octaves, 1, 6);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Persistence", &d.persistence, 0.0f, 1.0f, "%.2f",
        "Perlin fBm amplitude falloff per octave.");
    ImGui::EndDisabled();
    changed |= ImGuiComponents::SliderFloatField(
        "Domain Warp", &d.domainWarp, 0.0f, 4.0f, "%.2f",
        "Organic coordinate warp applied before noise evaluation.");
    ImGui::BeginDisabled(!voronoi);
    changed |= ImGuiComponents::SliderFloatField(
        "Cell Jitter", &d.cellJitter, 0.0f, 1.0f, "%.2f",
        "Voronoi site jitter within each cell.");
    ImGui::EndDisabled();
    changed |= ImGuiComponents::SliderFloatField(
        "Contrast", &d.contrast, 0.1f, 4.0f, "%.2f",
        "Noise contrast around 0.5.");
    changed |= ImGuiComponents::SliderFloatField(
        "Transition Softness", &d.transitionSoftness, 0.0f, 1.0f, "%.2f",
        "Global transition band softness (combined with per-entry softness).");
    int seed = static_cast<int>(d.seed % 1000000u);
    if (ImGuiComponents::SliderIntField("Distribution Seed", &seed, 0, 999999, "%d",
            "Deterministic seed for the spatial distribution noise.")) {
        d.seed = static_cast<uint32_t>(std::max(0, seed));
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Unassigned / Background Coverage", &d.backgroundCoverage, 0.0f, 1.0f, "%.2f",
        "Explicit background share not covered by any material entry.");
    changed |= ImGuiComponents::ColorEdit3Field(
        "Background Colour", &d.backgroundColor.x,
        "Unassigned/background surface albedo.");
    changed |= ImGuiComponents::SliderFloatField(
        "Background Roughness", &d.backgroundRoughness, 0.02f, 1.0f, "%.2f",
        "Unassigned/background surface roughness.");
    changed |= ImGuiComponents::SliderFloatField(
        "Background Metallic", &d.backgroundMetallic, 0.0f, 1.0f, "%.2f",
        "Unassigned/background surface metallic response.");
    int maxActive = static_cast<int>(std::clamp(d.maxActiveMaterials, 1u,
                                                kLabMaxCompositionEntries));
    if (ImGuiComponents::SliderIntField(
            "Max Active Materials", &maxActive, 1,
            static_cast<int>(kLabMaxCompositionEntries), "%d",
            "Configurable bound on evaluated composition entries. The strongest "
            "entries by amount are selected deterministically.")) {
        d.maxActiveMaterials = static_cast<uint32_t>(maxActive);
        changed = true;
    }
    ImGui::TextDisabled("Coverage model is separate from internal material fractions.");
    if (changed) notifyEdited(false);
    ImGui::Spacing();
}

void ProceduralTextureLabWidget::drawMapping() {
    if (!ImGui::CollapsingHeader("Mapping / Viewer")) return;
    bool changed = false;
    LabViewerSettings& v = state_->viewer;
    changed |= ImGuiComponents::SliderFloatField(
        "Material Mapping Scale", &v.mappingScale, 0.05f, 8.0f, "%.2f",
        "Global src/render/scene/world/object-space mapping scale for pattern and distribution noise.");
    const char* spaces[] = {"World Space", "Object Space"};
    int space = static_cast<int>(v.mappingSpace);
    if (ImGui::Combo("Mapping Space", &space, spaces, 2)) {
        v.mappingSpace = static_cast<LabMappingSpace>(std::clamp(space, 0, 1));
        changed = true;
    }
    ImGui::Text("Object mapping follows body rotation/scale; world mapping stays fixed.");
    if (changed) notifyEdited(false);
    ImGui::Spacing();
}

void ProceduralTextureLabWidget::drawStudio() {
    if (!ImGui::CollapsingHeader("Studio Lighting")) return;
    LabStudioSettings& s = state_->studio;
    bool changed = false;
    auto drawLight = [&](const char* name, LabStudioLight& l) {
        ImGui::PushID(name);
        ImGui::TextUnformatted(name);
        if (ImGui::Checkbox("Enabled", &l.enabled)) changed = true;
        ImGui::SameLine();
        int kind = l.point ? 1 : 0;
        const char* kinds[] = {"Directional", "Point"};
        if (ImGui::Combo("Type", &kind, kinds, 2)) {
            l.point = kind == 1;
            changed = true;
        }
        if (ImGuiComponents::SliderFloatField("Intensity", &l.intensity, 0.0f,
                                               l.point ? 2000.0f : 8.0f, "%.2f"))
            changed = true;
        if (ImGuiComponents::ColorEdit3Field("Colour", &l.color.x)) changed = true;
        if (l.point) {
            if (ImGuiComponents::SliderFloat3Field("Position", &l.position.x,
                                                    -600.0f, 600.0f, "%.1f"))
                changed = true;
            if (ImGuiComponents::SliderFloatField("Range", &l.range, 0.0f, 3000.0f,
                                                   "%.1f"))
                changed = true;
        } else {
            if (ImGuiComponents::SliderFloatField("Azimuth", &l.azimuthDeg,
                                                   0.0f, 360.0f, "%.1f"))
                changed = true;
            if (ImGuiComponents::SliderFloatField("Elevation", &l.elevationDeg,
                                                   -10.0f, 90.0f, "%.1f"))
                changed = true;
        }
        ImGui::PopID();
    };
    drawLight("Key Light", s.key);
    drawLight("Fill Light", s.fill);
    drawLight("Rim Light", s.rim);
    if (ImGuiComponents::SliderFloatField("Rig Rotation", &s.rigRotationDeg, 0.0f,
                                           360.0f, "%.1f",
                                           "Rotates all directional studio lights around the object."))
        changed = true;
    if (ImGuiComponents::ColorEdit3Field("Ambient Colour", &s.ambientColor.x))
        changed = true;
    if (ImGuiComponents::SliderFloatField("Ambient Intensity", &s.ambientIntensity,
                                           0.0f, 2.0f, "%.2f"))
        changed = true;
    if (ImGuiComponents::ColorEdit3Field("Background / Environment Colour",
                                         &s.backgroundColor.x))
        changed = true;
    if (ImGuiComponents::ColorEdit3Field("Zenith Colour", &s.zenithColor.x))
        changed = true;
    if (ImGuiComponents::CheckboxField("Studio Shadows", &s.shadows)) changed = true;
    if (changed) notifyEdited(false);
    ImGui::Spacing();
}

void ProceduralTextureLabWidget::drawSdfGraphStudio() {
    LabCompositionEntry* e = state_->selected();
    if (!e) return;
    ImGui::PushID(static_cast<int>(e->instanceId) * 31 + 7);
    ImGui::Separator();
    ImGuiHelpers::SectionTitle("GPU SDF Graph Studio");
    const ProceduralTextureStudioDefinition* def =
        proceduralTextureStudioDefinition(e->baseMaterial);
    bool changed = false;
    bool resetToDefinition = false;

    ImGui::Checkbox("Enable SDF Graph", &e->graphEnabled);
    ImGui::SameLine();
    if (ImGui::Button("Reset Graph to Definition")) {
        if (def) {
            e->graph = def->graph;
            e->graphEdited = false;
            e->graphEnabled = true;
            selectedGraphNode_ = 0;
            selectedGraphMaterial_ = 0;
            changed = true;
            resetToDefinition = true;
            statusMessage_ = "Restored SDF graph: " + def->name;
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", e->graphEdited ? "custom graph" : "catalogue graph");

    if (def) {
        ImGui::Text("Studio Definition: %s [%u]", def->name.c_str(), def->id);
        ImGui::TextDisabled("%s / %s  |  %s tier  |  score %.2f",
                            def->category.c_str(), def->subtype.c_str(),
                            proceduralTextureQualityTierName(def->quality.tier),
                            def->quality.authoringScore);
        ImGui::TextDisabled(
            "nodes %u  geo %u  csg %u  noise %u  realism %u  materials %u  |  maps %u (anomalies %u)",
            def->quality.graphNodeCount, def->quality.geometryNodes,
            def->quality.csgNodes, def->quality.noiseNodes,
            def->quality.realismNodes, def->quality.materialSlotsUsed,
            def->quality.mapCount, def->quality.mapAnomalyCount);
        if (ImGui::CollapsingHeader("Texture Definition / Reference Maps")) {
            ImGui::TextWrapped("%s", def->description.c_str());
            ImGui::TextDisabled("Source: %s | technique %s | wet target %.2f",
                                def->source.wetnessCategory ? def->source.wetnessCategory : "",
                                proceduralCompositionTechniqueName(def->source.recommendedTechnique),
                                def->source.wetnessTarget);
            ImGui::TextDisabled(
                "Measured: Y %.3f±%.3f | height σ %.3f G %.1f | tilt %.1f° | rough %.2f | occ %.2f | cavity %.2f",
                def->source.luminanceMean, def->source.luminanceStd,
                def->source.heightStd, def->source.gradientRms,
                def->source.normalTiltMeanDeg, def->source.roughnessMean,
                def->source.occlusionMean, def->source.cavityStrength);
            ImGui::TextDisabled("Rationale: %s",
                                def->source.techniqueRationale ? def->source.techniqueRationale : "");
            ImGui::TextDisabled("Notes: %s",
                                def->source.compositionNotes ? def->source.compositionNotes : "");
            for (const ProceduralTextureReferenceMap& r : def->referenceMaps) {
                ImGui::TextDisabled("  %s  %ux%u  %s%s%s",
                                    r.mapName.c_str(), r.width, r.height,
                                    r.role.c_str(),
                                    r.derivedFromSpec ? " [SPEC-derived]" : "",
                                    r.generatedFallback ? " [generated]" : "");
            }
            ImGui::TextDisabled("Validation: %s", def->validationSummary.c_str());
        }
    }

    // Multi-scale factors consumed by the GPU graph domain/noise evaluation.
    ImGui::TextUnformatted("Multi-scale Geometry Layers");
    if (ImGui::SliderFloat("Macro Scale", &e->graph.macroScale, 0.25f, 8.0f, "%.2f"))
        changed = true;
    if (ImGui::SliderFloat("Medium Scale", &e->graph.mediumScale, 1.0f, 24.0f, "%.2f"))
        changed = true;
    if (ImGui::SliderFloat("Micro Scale", &e->graph.microScale, 2.0f, 64.0f, "%.2f"))
        changed = true;

    // Reusable node library add/remove/reorder controls.
    const char* scaleNames[3] = {"Macro", "Medium", "Micro"};
    if (e->graph.nodes.empty()) e->graph.nodes.push_back(
        makeProceduralSdfGraphNode(ProceduralSdfNodeOp::RoundBox));
    selectedGraphNode_ = std::clamp(selectedGraphNode_, 0,
                                    static_cast<int>(e->graph.nodes.size()) - 1);
    ImGui::Separator();
    ImGui::TextDisabled("Reusable Node Graph (%zu / %u nodes)",
                        e->graph.nodes.size(), kProceduralSdfGraphMaxNodes);
    static std::vector<const char*> opNames;
    if (static_cast<uint32_t>(opNames.size()) != kProceduralSdfNodeOpCount) {
        opNames.clear();
        for (uint32_t i = 0; i < kProceduralSdfNodeOpCount; ++i)
            opNames.push_back(proceduralSdfNodeOpName(
                static_cast<ProceduralSdfNodeOp>(i)));
    }
    addGraphNodeOp_ = std::clamp(addGraphNodeOp_, 0,
                                 static_cast<int>(kProceduralSdfNodeOpCount) - 1);
    ImGui::SetNextItemWidth(190.0f);
    ImGui::Combo("##graph_add_op", &addGraphNodeOp_, opNames.data(),
                 static_cast<int>(opNames.size()));
    ImGui::SameLine();
    if (ImGui::Button("Add Node")) {
        const ProceduralSdfNodeOp op =
            static_cast<ProceduralSdfNodeOp>(addGraphNodeOp_);
        const uint32_t inputA =
            proceduralSdfNodeOpRequiredInputs(op) > 0
                ? (e->graph.outputNode != kProceduralSdfNoInput
                       ? e->graph.outputNode
                       : kProceduralSdfNoInput)
                : kProceduralSdfNoInput;
        const uint32_t idx = addProceduralSdfGraphNode(
            e->graph, op, 1u, inputA, kProceduralSdfNoInput);
        if (idx != kProceduralSdfNoInput) {
            e->graph.outputNode = idx;
            selectedGraphNode_ = static_cast<int>(idx);
            changed = true;
            statusMessage_ = std::string("Added graph node: ") +
                             proceduralSdfNodeOpName(op);
        } else {
            statusMessage_ = "Graph node limit reached (24).";
        }
    }

    if (ImGui::BeginChild("##graph_node_list", ImVec2(0.0f, 132.0f), true)) {
        for (uint32_t i = 0; i < e->graph.nodes.size(); ++i) {
            ProceduralSdfGraphNode& n = e->graph.nodes[i];
            ImGui::PushID(static_cast<int>(i));
            bool enabled = n.enabled;
            if (ImGui::Checkbox("##en", &enabled)) {
                n.enabled = enabled;
                changed = true;
            }
            ImGui::SameLine();
            char label[160];
            std::snprintf(label, sizeof(label), "%2u  %-20s %-6s M%u",
                          i, proceduralSdfNodeOpName(n.op),
                          scaleNames[std::clamp(n.scaleLevel, 0u, 2u)],
                          n.material);
            if (ImGui::Selectable(label, selectedGraphNode_ == static_cast<int>(i)))
                selectedGraphNode_ = static_cast<int>(i);
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    if (selectedGraphNode_ >= 0 &&
        selectedGraphNode_ < static_cast<int>(e->graph.nodes.size())) {
        ProceduralSdfGraphNode& n =
            e->graph.nodes[static_cast<size_t>(selectedGraphNode_)];
        ImGui::TextDisabled("Node %d — %s", selectedGraphNode_,
                            proceduralSdfNodeOpDescription(n.op));
        int op = static_cast<int>(n.op);
        if (ImGui::Combo("Op", &op, opNames.data(),
                         static_cast<int>(opNames.size()))) {
            n.op = static_cast<ProceduralSdfNodeOp>(
                std::clamp(op, 0, static_cast<int>(kProceduralSdfNodeOpCount) - 1));
            changed = true;
        }
        int level = static_cast<int>(n.scaleLevel);
        if (ImGui::Combo("Scale Layer", &level, scaleNames, 3)) {
            n.scaleLevel = static_cast<uint32_t>(std::clamp(level, 0, 2));
            changed = true;
        }
        const char* materialRoles[6] = {
            "Primary", "Secondary", "Joint / Crevice", "Accent / Moss",
            "Wet / Water", "Special / Rust / Crystal"};
        int mat = static_cast<int>(n.material);
        if (ImGui::Combo("Node Material", &mat, materialRoles, 6)) {
            n.material = static_cast<uint32_t>(std::clamp(mat, 0, 5));
            changed = true;
        }
        int seed = static_cast<int>(n.seed);
        if (ImGui::DragInt("Node Seed", &seed, 1, 0, 100000)) {
            n.seed = static_cast<uint32_t>(std::max(seed, 0));
            changed = true;
        }
        int maxInput = static_cast<int>(e->graph.nodes.size()) - 1;
        int inA = n.inputA == kProceduralSdfNoInput ? -1 : static_cast<int>(n.inputA);
        int inB = n.inputB == kProceduralSdfNoInput ? -1 : static_cast<int>(n.inputB);
        if (ImGui::SliderInt("Input A", &inA, -1, maxInput, inA < 0 ? "none" : "%d")) {
            n.inputA = inA < 0 ? kProceduralSdfNoInput : static_cast<uint32_t>(inA);
            changed = true;
        }
        if (ImGui::SliderInt("Input B", &inB, -1, maxInput, inB < 0 ? "none" : "%d")) {
            n.inputB = inB < 0 ? kProceduralSdfNoInput : static_cast<uint32_t>(inB);
            changed = true;
        }
        if (ImGui::DragFloat4("Params A", n.paramsA, 0.01f, -8.0f, 64.0f, "%.3f"))
            changed = true;
        if (ImGui::DragFloat4("Params B", n.paramsB, 0.01f, -8.0f, 64.0f, "%.3f"))
            changed = true;
        ImGui::TextDisabled("%s / %s / %s / %s",
                            proceduralSdfNodeParamName(n.op, 0, 0),
                            proceduralSdfNodeParamName(n.op, 0, 1),
                            proceduralSdfNodeParamName(n.op, 0, 2),
                            proceduralSdfNodeParamName(n.op, 0, 3));
        if (ImGui::Button("Duplicate Node")) {
            const uint32_t idx = addProceduralSdfGraphNode(
                e->graph, n.op, n.material, n.inputA, n.inputB);
            if (idx != kProceduralSdfNoInput) {
                ProceduralSdfGraphNode& copy = e->graph.nodes.back();
                copy = n;
                copy.seed = n.seed + 17u;
                e->graph.outputNode = idx;
                selectedGraphNode_ = static_cast<int>(idx);
                changed = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Move Up")) {
            if (moveProceduralSdfGraphNode(e->graph,
                    static_cast<uint32_t>(selectedGraphNode_), -1)) {
                --selectedGraphNode_;
                changed = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Move Down")) {
            if (moveProceduralSdfGraphNode(e->graph,
                    static_cast<uint32_t>(selectedGraphNode_), 1)) {
                ++selectedGraphNode_;
                changed = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete Node")) {
            if (removeProceduralSdfGraphNode(
                    e->graph, static_cast<uint32_t>(selectedGraphNode_))) {
                selectedGraphNode_ = std::clamp(
                    selectedGraphNode_, 0,
                    static_cast<int>(e->graph.nodes.size()) - 1);
                changed = true;
            }
        }
        int output = e->graph.outputNode == kProceduralSdfNoInput
                         ? -1
                         : static_cast<int>(e->graph.outputNode);
        if (ImGui::SliderInt("Graph Output", &output, 0,
                             static_cast<int>(e->graph.nodes.size()) - 1,
                             output < 0 ? "none" : "node %d")) {
            e->graph.outputNode = output < 0
                                      ? kProceduralSdfNoInput
                                      : static_cast<uint32_t>(output);
            changed = true;
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Per-Node Materials");
    selectedGraphMaterial_ = std::clamp(selectedGraphMaterial_, 0, 5);
    for (int m = 0; m < 6; ++m) {
        ProceduralSdfGraphMaterial& mat =
            e->graph.materials[static_cast<size_t>(m)];
        ImGui::PushID(m);
        ImGui::Text("Slot %d", m);
        if (ImGui::ColorEdit3("Albedo", &mat.albedo.x)) changed = true;
        if (ImGui::SliderFloat("Rough", &mat.roughness, 0.02f, 1.0f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Metal", &mat.metallic, 0.0f, 1.0f, "%.2f"))
            changed = true;
        if (ImGui::SliderFloat("Wet", &mat.wetness, 0.0f, 1.0f, "%.2f"))
            changed = true;
        ImGui::PopID();
    }

    ImGui::Separator();
    ImGui::SliderInt("Reuse Graph Source Pack", &graphLibraryBase_, 0,
                     static_cast<int>(kProceduralTextureBaseCount) - 1);
    if (ImGui::Button("Load Graph from Pack")) {
        if (copyProceduralTextureStudioGraph(
                static_cast<uint32_t>(graphLibraryBase_), e->graph)) {
            e->graphEdited = static_cast<uint32_t>(graphLibraryBase_) != e->baseMaterial;
            selectedGraphNode_ = 0;
            changed = true;
            resetToDefinition = true;
            const ProceduralTextureInfo* src =
                proceduralTextureInfo(static_cast<uint32_t>(graphLibraryBase_));
            statusMessage_ = std::string("Reused graph from ") +
                             (src ? src->name : "pack");
        }
    }

    ProceduralSdfGraphValidation validation;
    validateProceduralSdfGraph(e->graph, &validation);
    if (validation.valid) {
        ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.52f, 1.0f),
                           "Graph valid (%s, score %.2f)",
                           validation.complete ? "complete" : "incomplete",
                           validation.qualityScore);
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.38f, 1.0f),
                           "Graph invalid (%zu error(s))",
                           validation.errors.size());
    }
    for (size_t i = 0; i < validation.errors.size() && i < 3; ++i)
        ImGui::TextWrapped("Error: %s", validation.errors[i].c_str());
    for (size_t i = 0; i < validation.warnings.size() && i < 3; ++i)
        ImGui::TextWrapped("Warning: %s", validation.warnings[i].c_str());

    ImGui::PopID();
    if (changed) {
        if (!resetToDefinition) e->graphEdited = true;
        state_->touch();
        notifyEdited(false);
    }
    ImGui::Spacing();
}

void ProceduralTextureLabWidget::drawSelectedMaterial() {
    LabCompositionEntry* e = state_->selected();
    if (!e) return;
    ImGui::PushID(static_cast<int>(e->instanceId));
    ImGui::Separator();
    const ProceduralTextureInfo* info = proceduralTextureInfo(e->baseMaterial);
    const ProceduralTextureFamily family = info ? info->family
                                                : ProceduralTextureFamily::Ground;
    ImGuiHelpers::SectionTitle("Selected Material Parameters");
    ImGui::TextDisabled("%s [%u] instance #%u",
                        info ? info->name : "?", e->baseMaterial, e->instanceId);
    bool changed = false;
    drawProceduralSettingsEditor(e->settings, family, changed);
    ImGui::PopID();
    if (changed) notifyEdited(false);
}

void ProceduralTextureLabWidget::drawRightPanel() {
    if (!state_) return;
    ImGui::BeginChild("##lab_right_scroll", ImVec2(0.0f, 0.0f), false);
    drawCompositionList();
    drawDistribution();
    drawMapping();
    drawSdfGraphStudio();
    drawStudio();
    drawSelectedMaterial();
    ImGui::EndChild();
}

void ProceduralTextureLabWidget::drawTopToolbar(float x, float y, float w, float h) {
    ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    if (!ImGui::Begin("##LabTopToolbar", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus)) {
        ImGui::End();
        return;
    }
    LabViewerSettings& v = state_->viewer;
    bool geometryChanged = false;
    bool materialChanged = false;

    ImGui::TextDisabled("3D Viewer  |  Left-drag orbit  -  Wheel zoom  -  Right-drag rotate object");
    ImGui::SetNextItemWidth(180.0f);
    const char* shapeNames[static_cast<uint32_t>(LabShape::Count)];
    for (uint32_t i = 0; i < static_cast<uint32_t>(LabShape::Count); ++i)
        shapeNames[i] = labShapeName(static_cast<LabShape>(i));
    int shape = static_cast<int>(v.shape);
    if (ImGui::Combo("Shape", &shape, shapeNames,
                     static_cast<int>(LabShape::Count))) {
        v.shape = static_cast<LabShape>(shape);
        geometryChanged = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f);
    if (ImGui::SliderFloat("Object Scale", &v.objectScale, 0.3f, 3.0f, "%.2f"))
        geometryChanged = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    if (ImGui::SliderFloat("Rot Y", &v.objectRotationDeg.x, -180.0f, 180.0f, "%.1f"))
        geometryChanged = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    if (ImGui::SliderFloat("Rot X", &v.objectRotationDeg.y, -180.0f, 180.0f, "%.1f"))
        geometryChanged = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    if (ImGui::SliderFloat("Rot Z", &v.objectRotationDeg.z, -180.0f, 180.0f, "%.1f"))
        geometryChanged = true;
    ImGui::SameLine();
    if (ImGui::Button("Reset Object")) {
        v.objectScale = 1.0f;
        v.objectRotationDeg = glm::vec3(0.0f);
        geometryChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Camera")) {
        if (onResetCamera_) onResetCamera_();
    }

    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::SliderFloat("Map Scale", &v.mappingScale, 0.05f, 8.0f, "%.2f"))
        materialChanged = true;
    ImGui::SameLine();
    const char* spaces[] = {"World Space", "Object Space"};
    int space = static_cast<int>(v.mappingSpace);
    ImGui::SetNextItemWidth(140.0f);
    if (ImGui::Combo("Mapping", &space, spaces, 2)) {
        v.mappingSpace = static_cast<LabMappingSpace>(std::clamp(space, 0, 1));
        materialChanged = true;
    }
    ImGui::SameLine();
    const char* previewNames[static_cast<uint32_t>(LabPreviewMode::Count)];
    for (uint32_t i = 0; i < static_cast<uint32_t>(LabPreviewMode::Count); ++i)
        previewNames[i] = labPreviewModeName(static_cast<LabPreviewMode>(i));
    int preview = static_cast<int>(state_->previewMode);
    ImGui::SetNextItemWidth(190.0f);
    if (ImGui::Combo("Preview", &preview, previewNames,
                     static_cast<int>(LabPreviewMode::Count))) {
        state_->previewMode = static_cast<LabPreviewMode>(preview);
        applyPreviewDebugMode();
        materialChanged = true;
    }

    if (geometryChanged) {
        state_->touch();
        if (!ImGui::IsAnyItemActive()) notifyEdited(true);
        else geometryEditPending_ = true;
    } else if (materialChanged) {
        notifyEdited(false);
    }
    ImGui::End();
}

void ProceduralTextureLabWidget::drawViewportInput(float x, float y, float w, float h) {
    if (w <= 10.0f || h <= 10.0f) return;
    ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse;
    if (!ImGui::Begin("##LabViewportInput", nullptr, flags)) {
        ImGui::End();
        return;
    }
    const ImVec2 size = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("##lab_orbit_area", size,
                           ImGuiButtonFlags_MouseButtonLeft |
                           ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
        const float factor = ImGui::GetIO().MouseWheel > 0.0f ? 0.90f : 1.11f;
        if (onZoom_) onZoom_(factor);
    }
    const ImVec2 delta = ImGui::GetIO().MouseDelta;
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (onOrbit_) onOrbit_(-delta.x * 0.35f, -delta.y * 0.35f);
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        state_->viewer.objectRotationDeg.x += delta.x * 0.45f;
        state_->viewer.objectRotationDeg.y += delta.y * 0.45f;
        state_->viewer.objectRotationDeg.x = std::clamp(
            state_->viewer.objectRotationDeg.x, -180.0f, 180.0f);
        state_->viewer.objectRotationDeg.y = std::clamp(
            state_->viewer.objectRotationDeg.y, -180.0f, 180.0f);
        objectDragging_ = true;
    }
    if (objectDragging_ && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
        objectDragging_ = false;
        notifyEdited(true);
    }
    ImGui::End();
}

void ProceduralTextureLabWidget::drawPresets() {
    const auto& builtIns = builtInLabPresets();
    ImGui::SetNextItemWidth(190.0f);
    builtInPresetIndex_ = std::clamp(builtInPresetIndex_, 0,
                                     static_cast<int>(builtIns.size()) - 1);
    const char* builtInName = builtIns.empty() ? "None"
        : builtIns[static_cast<size_t>(builtInPresetIndex_)].name.c_str();
    if (ImGui::BeginCombo("##lab_builtin_preset", builtInName)) {
        for (int i = 0; i < static_cast<int>(builtIns.size()); ++i) {
            if (ImGui::Selectable(builtIns[static_cast<size_t>(i)].name.c_str(),
                                  builtInPresetIndex_ == i))
                builtInPresetIndex_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Built-In")) loadBuiltInPreset(builtInPresetIndex_);
    ImGui::SameLine();

    ImGui::SetNextItemWidth(170.0f);
    const char* userLabel = (userPresetIndex_ >= 0 &&
                             userPresetIndex_ < static_cast<int>(userPresetFiles_.size()))
        ? userPresetFiles_[static_cast<size_t>(userPresetIndex_)].c_str() : "User presets...";
    if (ImGui::BeginCombo("##lab_user_preset", userLabel)) {
        for (int i = 0; i < static_cast<int>(userPresetFiles_.size()); ++i) {
            if (ImGui::Selectable(userPresetFiles_[static_cast<size_t>(i)].c_str(),
                                  userPresetIndex_ == i))
                userPresetIndex_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Load User")) {
        if (userPresetIndex_ >= 0 &&
            userPresetIndex_ < static_cast<int>(userPresetFiles_.size()))
            loadUserPreset(userPresetFiles_[static_cast<size_t>(userPresetIndex_)]);
        else statusMessage_ = "No user preset selected.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Duplicate")) duplicateCurrentPreset();
    ImGui::SameLine();
    if (ImGui::Button("Delete")) deleteCurrentUserPreset();
    ImGui::SameLine();
    if (ImGui::Button("Restore Defaults")) restoreDefaults();
    ImGui::SameLine();
    if (ImGui::Button("Randomize")) randomize();

    ImGui::SetNextItemWidth(190.0f);
    ImGui::InputText("Preset Name", presetName_, sizeof(presetName_));
    ImGui::SameLine();
    if (ImGui::Button("Save")) saveCurrentPreset(presetName_);
    ImGui::SameLine();
    if (ImGui::Button("Save Overrides")) {
        saveCurrentPreset(presetName_);
        statusMessage_ = "Saved current overrides to preset: " + std::string(presetName_);
    }
    ImGui::SameLine();
    if (ImGui::Button("Rename")) {
        std::snprintf(renameBuf_, sizeof(renameBuf_), "%s", presetName_);
        ImGui::OpenPopup("##lab_rename_popup");
    }
    if (ImGui::BeginPopup("##lab_rename_popup")) {
        ImGui::InputText("New Name", renameBuf_, sizeof(renameBuf_));
        if (ImGui::Button("Apply Rename")) {
            renameCurrentUserPreset(renameBuf_);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void ProceduralTextureLabWidget::drawProfiling() {
    const LabDistributionSettings& d = state_->distribution;
    float maxRelief = 0.0f;
    for (const LabCompositionEntry& e : state_->entries) {
        if (!e.enabled || !e.settings.sdfEnabled || e.amount <= 1.0e-6f) continue;
        maxRelief = std::max(maxRelief,
            std::clamp(e.settings.sdfRelief, 0.0f, 8.0f) *
            std::clamp(e.settings.relief, 0.0f, 2.0f) *
            std::clamp(e.settings.bumpAmplitude, 0.0f, 2.0f));
    }
    ImGui::Text("Preset: %s  |  Preview: %s  |  Status: %s",
                presetName_, labPreviewModeName(state_->previewMode),
                status_.c_str());
    ImGui::Text("Active entries: %u / %u (limit %u)  |  stored %zu / %u  |  background %.2f  |  max relief %.2f m",
                profile_.activeEntries, profile_.maxActive,
                d.maxActiveMaterials, state_->entries.size(),
                kLabMaxCompositionEntries, d.backgroundCoverage, maxRelief);
    ImGui::Text("GPU profile: frame %.2f ms | solid pass %.2f ms | octree traverse %.2f ms | shade %.2f ms",
                profile_.gpuFrameMs, profile_.solidPassMs,
                profile_.traversalMs, profile_.shadingMs);
    ImGui::Text("CPU update %.2f ms | table pack %.3f ms | upload %.3f ms | %llu upload(s), %llu B total, last %llu B (%llu entries)",
                profile_.cpuUpdateMs, profile_.packMs, profile_.uploadMs,
                static_cast<unsigned long long>(profile_.uploads),
                static_cast<unsigned long long>(profile_.uploadBytes),
                static_cast<unsigned long long>(profile_.lastUploadBytes),
                static_cast<unsigned long long>(profile_.lastChangedEntries));
    ImGui::SameLine();
    ImGui::TextDisabled("| Debug mode %d | Thumbs: %s",
                        settings_ ? settings_->debugMode : 0,
                        generator_ && generator_->ready()
                            ? (generator_->thumbnailsReady() ? "ready" : "publishing")
                            : "n/a");
    if (!statusMessage_.empty()) ImGui::TextWrapped("Lab: %s", statusMessage_.c_str());
}

void ProceduralTextureLabWidget::drawBottomPanel() {
    drawPresets();
    ImGui::Separator();
    drawProfiling();
}
