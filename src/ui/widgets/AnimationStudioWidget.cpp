#include "src/ui/widgets/AnimationStudioWidget.hpp"
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <imgui.h>

#include "src/core/animation/AnimationCommandRegistry.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/CameraPresetFactory.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

namespace {

bool inputString(const char* label, std::string& value, size_t maxLen = 512) {
    std::vector<char> buf(std::max<size_t>(64, maxLen), 0);
    const size_t n = std::min(value.size(), buf.size() - 1);
    std::memcpy(buf.data(), value.data(), n);
    const bool changed = ImGui::InputText(label, buf.data(), buf.size());
    if (changed) value = buf.data();
    return changed;
}

bool inputDouble(const char* label, double& value, double step = 0.0, double minV = 0.0,
                 double maxV = 0.0, const char* format = "%.4f") {
    float v = static_cast<float>(value);
    const bool changed = step > 0.0
        ? ImGui::DragFloat(label, &v, static_cast<float>(step),
                           static_cast<float>(minV), static_cast<float>(maxV), format)
        : ImGui::InputFloat(label, &v, 0.0f, 0.0f, format);
    if (changed) value = static_cast<double>(v);
    return changed;
}

const char* interpolationLabel(InterpolationMode mode) {
    switch (mode) {
        case InterpolationMode::Constant: return "Constant";
        case InterpolationMode::Linear: return "Linear";
        case InterpolationMode::Smoothstep: return "Smoothstep";
        case InterpolationMode::EaseIn: return "Ease In";
        case InterpolationMode::EaseOut: return "Ease Out";
        case InterpolationMode::EaseInOut: return "Ease In/Out";
        case InterpolationMode::CubicBezier: return "Cubic Bezier";
        case InterpolationMode::Hermite: return "Hermite";
        case InterpolationMode::CatmullRom: return "Catmull-Rom";
        case InterpolationMode::Inherit: return "Inherit (track default)";
    }
    return "Linear";
}

bool editAnimationValue(const char* id, AnimationValue& value) {
    bool changed = false;
    ImGui::PushID(id);
    switch (value.type) {
        case AnimationValueType::Float: {
            float v = value.component(0);
            if (ImGui::DragFloat("Value", &v, 0.05f)) { value.setComponent(0, v); changed = true; }
            break;
        }
        case AnimationValueType::Vec2: {
            float v[2] = {value.component(0), value.component(1)};
            if (ImGui::DragFloat2("Value", v, 0.05f)) {
                value.setComponent(0, v[0]); value.setComponent(1, v[1]); changed = true;
            }
            break;
        }
        case AnimationValueType::Vec3: {
            float v[3] = {value.component(0), value.component(1), value.component(2)};
            if (ImGui::DragFloat3("Value", v, 0.05f)) {
                value.setComponent(0, v[0]); value.setComponent(1, v[1]);
                value.setComponent(2, v[2]); changed = true;
            }
            break;
        }
        case AnimationValueType::Vec4:
        case AnimationValueType::Quat: {
            float v[4] = {value.component(0), value.component(1),
                          value.component(2), value.component(3)};
            if (ImGui::DragFloat4("Value", v, 0.01f)) {
                for (int i = 0; i < 4; ++i) value.setComponent(i, v[i]);
                if (value.type == AnimationValueType::Quat) value = value.normalized();
                changed = true;
            }
            break;
        }
        case AnimationValueType::Color: {
            float v[4] = {value.component(0), value.component(1),
                          value.component(2), value.component(3)};
            if (ImGui::ColorEdit4("Value", v)) {
                for (int i = 0; i < 4; ++i) value.setComponent(i, v[i]);
                changed = true;
            }
            break;
        }
        case AnimationValueType::Bool: {
            bool b = value.boolValue();
            if (ImGui::Checkbox("Value", &b)) {
                value = AnimationValue::fromBool(b); changed = true;
            }
            break;
        }
        case AnimationValueType::Int: {
            int i = value.intValue();
            if (ImGui::InputInt("Value", &i)) {
                value = AnimationValue::fromInt(i); changed = true;
            }
            break;
        }
    }
    ImGui::PopID();
    return changed;
}

}  // namespace

AnimationStudioWidget::AnimationStudioWidget(AnimationStudioUiHost* controller)
    : Widget("Animation Studio", WidgetCategory::Animation, u8"\uf008"),
      controller_(controller) {    const SettingsDocument appSettings = SettingsDocument::loadActive();
    projectPath_ = appSettings.documentPath(
        SettingsDocumentKind::Animation, "animation_project.vkanim");
    saveAsPath_ = projectPath_;
}

bool AnimationStudioWidget::selectionHas(int track, int key) const {
    for (const auto& s : selectedKeys_)
        if (s.first == track && s.second == key) return true;
    return false;
}

void AnimationStudioWidget::toggleSelection(int track, int key, bool additive) {
    if (!additive) selectedKeys_.clear();
    for (auto it = selectedKeys_.begin(); it != selectedKeys_.end(); ++it) {
        if (it->first == track && it->second == key) {
            if (additive) selectedKeys_.erase(it);
            return;
        }
    }
    selectedKeys_.emplace_back(track, key);
}

void AnimationStudioWidget::clearSelection() {
    selectedKeys_.clear();
}

void AnimationStudioWidget::sortAndValidateSelection(AnimationSequence& seq) {
    // Keyframe order can change after a drag/paste; selection is cleared for
    // changed tracks to avoid stale indices.
    for (AnimationTrack& track : seq.tracks) (void)track;
    selectedKeys_.clear();
}

void AnimationStudioWidget::deleteSelectedKeyframes() {
    if (!controller_) return;
    AnimationSequence& seq = controller_->project().activeSequence();
    // Delete per track from highest index to lowest.
    std::vector<std::pair<int, int>> sorted = selectedKeys_;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second > b.second;
    });
    for (const auto& [t, k] : sorted) {
        if (t >= 0 && t < static_cast<int>(seq.tracks.size())) {
            AnimationTrack& track = seq.tracks[static_cast<size_t>(t)];
            if (k >= 0 && k < static_cast<int>(track.keyframes.size()))
                track.removeKeyframe(k);
        }
    }
    clearSelection();
    localStatus_ = "Removed keyframes";
}

void AnimationStudioWidget::copySelectedKeyframes(const AnimationSequence& seq) {
    clipboard_.clear();
    double firstTime = 1e30;
    for (const auto& [t, k] : selectedKeys_) {
        if (t < 0 || t >= static_cast<int>(seq.tracks.size())) continue;
        const AnimationTrack& track = seq.tracks[static_cast<size_t>(t)];
        if (k < 0 || k >= static_cast<int>(track.keyframes.size())) continue;
        firstTime = std::min(firstTime, track.keyframes[static_cast<size_t>(k)].timeSeconds);
    }
    if (firstTime > 1e29) firstTime = 0.0;
    for (const auto& [t, k] : selectedKeys_) {
        if (t < 0 || t >= static_cast<int>(seq.tracks.size())) continue;
        const AnimationKeyframe& src = seq.tracks[static_cast<size_t>(t)].keyframes[static_cast<size_t>(k)];
        ClipboardKey c;
        c.timeSeconds = src.timeSeconds - firstTime;
        c.value = src.value;
        c.interpolation = src.interpolation;
        c.useCustomTangents = src.useCustomTangents;
        c.inTangent = src.inTangent;
        c.outTangent = src.outTangent;
        c.bezierIn = src.bezierIn;
        c.bezierOut = src.bezierOut;
        clipboard_.push_back(c);
    }
    if (!clipboard_.empty()) localStatus_ = "Copied " + std::to_string(clipboard_.size()) + " keyframe(s)";
}

void AnimationStudioWidget::pasteKeyframes(AnimationSequence& seq, int trackIndex) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(seq.tracks.size()) || clipboard_.empty()) return;
    AnimationTrack& track = seq.tracks[static_cast<size_t>(trackIndex)];
    const double baseTime = controller_->clock().timeForFrame(controller_->clock().frame());
    for (const ClipboardKey& c : clipboard_) {
        AnimationKeyframe key;
        key.timeSeconds = baseTime + c.timeSeconds;
        key.value = c.value;
        key.interpolation = c.interpolation;
        key.useCustomTangents = c.useCustomTangents;
        key.inTangent = c.inTangent;
        key.outTangent = c.outTangent;
        key.bezierIn = c.bezierIn;
        key.bezierOut = c.bezierOut;
        key.id = static_cast<int>(track.keyframes.size());
        track.keyframes.push_back(key);
    }
    track.sortKeyframes();
    clearSelection();
    localStatus_ = "Pasted keyframes";
}

void AnimationStudioWidget::duplicateSelectedKeyframes(AnimationSequence& seq, int trackIndex) {
    if (selectedKeys_.empty() || trackIndex < 0 ||
        trackIndex >= static_cast<int>(seq.tracks.size())) return;
    AnimationTrack& track = seq.tracks[static_cast<size_t>(trackIndex)];
    std::vector<double> times;
    for (const auto& [t, k] : selectedKeys_) {
        if (t == trackIndex && k >= 0 && k < static_cast<int>(track.keyframes.size()))
            times.push_back(track.keyframes[static_cast<size_t>(k)].timeSeconds);
    }
    if (times.empty()) return;
    double minT = *std::min_element(times.begin(), times.end());
    double maxT = *std::max_element(times.begin(), times.end());
    const double shift = std::max(controller_->clock().frameDurationSeconds(), (maxT - minT) + controller_->clock().frameDurationSeconds());
    std::vector<AnimationKeyframe> copies;
    for (const auto& [t, k] : selectedKeys_) {
        if (t != trackIndex || k < 0 || k >= static_cast<int>(track.keyframes.size())) continue;
        AnimationKeyframe c = track.keyframes[static_cast<size_t>(k)];
        c.timeSeconds += shift;
        c.id = static_cast<int>(track.keyframes.size() + copies.size());
        copies.push_back(c);
    }
    for (AnimationKeyframe& c : copies) track.keyframes.push_back(c);
    track.sortKeyframes();
    clearSelection();
    localStatus_ = "Duplicated keyframes";
    (void)minT;
}

void AnimationStudioWidget::render() {
    if (!controller_) return;
    controller_->refreshPropertyRegistryIfNeeded();
    ImGui::SetNextWindowSize(ImVec2(1560.0f, 940.0f), ImGuiCond_FirstUseEver);
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;

    const auto diag = controller_->diagnostics();
    const bool locked = diag.renderActive || diag.offlineSessionActive || diag.mp4Encoding;
    if (locked) {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.2f, 1.0f),
            "Animation render/encode active — scene editing is locked to a consistent snapshot.");
    }
    if (!localStatus_.empty()) {
        ImGui::TextColored(localStatusError_ ? ImVec4(1, 0.4f, 0.4f, 1) : ImVec4(0.4f, 0.9f, 0.5f, 1),
                           "%s", localStatus_.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Dismiss")) localStatus_.clear();
    }
    const std::string& ctrlStatus = controller_->statusMessage();
    if (!ctrlStatus.empty()) {
        ImGui::TextDisabled("Status: %s", ctrlStatus.c_str());
    }

    // Project/sequence editing (disabled during render).
    renderProjectSection(locked);
    renderSceneRecipeSection(locked);
    renderActionLogSection(locked);
    renderPlaybackSection(locked);
    renderSimulationSection(locked);
    renderDestructionSection(locked);
    renderRealBrickDestructionSection(locked);
    renderTimelineSection(locked);
    renderTrackInspectorSection(locked);
    renderModifiersSection(locked);
    renderCameraSection(locked);
    renderOverlaysSection(locked);
    renderAudioSection(locked);
    renderExportSection(locked);
    renderRenderSection();

    renderCameraPathOverlay();
}

void AnimationStudioWidget::renderProjectSection(bool locked) {
    if (!ImGui::CollapsingHeader("Project & Sequences", ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::BeginDisabled(locked);
    AnimationProject& project = controller_->project();
    inputString("Project Name", project.name);

    ImGui::SeparatorText("Sequences");
    int active = project.activeSequenceIndex;
    AnimationSequence& seq = project.activeSequence();
    std::string preview = seq.name;
    if (ImGui::BeginCombo("Active Sequence", preview.c_str())) {
        for (int i = 0; i < static_cast<int>(project.sequences.size()); ++i) {
            const bool sel = i == active;
            if (ImGui::Selectable(project.sequences[static_cast<size_t>(i)].name.c_str(), sel)) {
                project.activeSequenceIndex = i;
                controller_->configureClockForActiveSequence();
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Add Sequence")) {
        project.addSequence();
        project.activeSequenceIndex = static_cast<int>(project.sequences.size()) - 1;
        controller_->configureClockForActiveSequence();
    }
    ImGui::SameLine();
    if (ImGui::Button("Duplicate")) {
        project.duplicateSequence(project.activeSequenceIndex);
        controller_->configureClockForActiveSequence();
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete")) {
        project.removeSequence(project.activeSequenceIndex);
        controller_->configureClockForActiveSequence();
    }
    ImGui::SameLine();
    if (ImGui::Button("Move Up") && project.activeSequenceIndex > 0) {
        project.moveSequence(project.activeSequenceIndex, project.activeSequenceIndex - 1);
        controller_->configureClockForActiveSequence();
    }
    ImGui::SameLine();
    if (ImGui::Button("Move Down") &&
        project.activeSequenceIndex + 1 < static_cast<int>(project.sequences.size())) {
        project.moveSequence(project.activeSequenceIndex, project.activeSequenceIndex + 1);
        controller_->configureClockForActiveSequence();
    }
    ImGui::SeparatorText("Effect Animation Presets");
    if (ImGui::Button("Add Bullet Animation")) {
        std::string err;
        if (controller_->addBulletAnimationSequence(&err)) {
            localStatus_ = "Added Bullet Animation sequence";
            localStatusError_ = false;
        } else {
            localStatus_ = "Add failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Add Particle Physics")) {
        std::string err;
        if (controller_->addParticlePhysicsSequence(&err)) {
            localStatus_ = "Added Particle Physics sequence";
            localStatusError_ = false;
        } else {
            localStatus_ = "Add failed: " + err;
            localStatusError_ = true;
        }
    }
    if (ImGui::Button("Add Wall Destruction")) {
        std::string err;
        if (controller_->addWallDestructionSequence(&err)) {
            localStatus_ = "Added SDF Wall Destruction sequence";
            localStatusError_ = false;
        } else {
            localStatus_ = "Add failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Add Real Brick Wall")) {
        std::string err;
        if (controller_->addRealBrickWallDestructionSequence(&err)) {
            localStatus_ = "Added Real Brick Wall Destruction sequence";
            localStatusError_ = false;
        } else {
            localStatus_ = "Add failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::TextDisabled("Presets add editable camera + effect tracks owned by the sequence (no main-scene effects).");
    ImGui::TextDisabled("Per-sequence MP4 export writes under <output directory>/<sequence-slug>/ for unique paths.");

    AnimationSequence& cur = project.activeSequence();
    inputString("Sequence Name", cur.name);
    if (inputDouble("Sequence Duration (s)", cur.durationSeconds, 0.1, 0.1, 3600.0, "%.3f")) {
        controller_->configureClockForActiveSequence();
    }
    ImGui::Text("Combined timeline duration: %.3f s", project.combinedDuration());
    int transitionType = static_cast<int>(cur.transition.type);
    const char* transitionNames[] = {"Cut", "CrossFade"};
    if (ImGui::Combo("Outgoing Transition", &transitionType, transitionNames, 2))
        cur.transition.type = static_cast<SequenceTransition::Type>(transitionType);
    inputDouble("Transition Duration (s)", cur.transition.durationSeconds, 0.05, 0.0, 30.0, "%.2f");
    if (cur.transition.type == SequenceTransition::Type::CrossFade) {
        ImGui::TextDisabled("CrossFade overlaps the outgoing tail and incoming head; export dissolves the two rendered shots.");
    }

    ImGui::SeparatorText("Project File");
    inputString("Project Path", projectPath_);
    if (ImGui::Button("Browse Load...")) {
        projectPickerSave_ = false;
        projectPicker_.open(projectPath_, false, "Mode: Load Animation Project");
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Project")) {
        std::string err;
        if (controller_->saveProject(projectPath_, &err)) {
            localStatus_ = "Saved project to " + projectPath_;
            localStatusError_ = false;
        } else {
            localStatus_ = "Save failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Project")) {
        std::string err;
        if (controller_->loadProject(projectPath_, &err)) {
            localStatus_ = "Loaded project from " + projectPath_;
            localStatusError_ = false;
            featuresLoaded_ = false;
            recipeBufferLoaded_ = false;
            simulationBufferLoaded_ = false;
            actionEditLoaded_ = false;
            selectedActionIds_.clear();
            actionInspectId_.clear();
        } else {
            localStatus_ = "Load failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("New Project")) {
        controller_->newProject();
        localStatus_ = "New project created";
        localStatusError_ = false;
        featuresLoaded_ = false;
        recipeBufferLoaded_ = false;
        simulationBufferLoaded_ = false;
        actionEditLoaded_ = false;
        selectedActionIds_.clear();
        actionInspectId_.clear();
    }
    inputString("Save As (.vkanim)", saveAsPath_);
    if (ImGui::Button("Browse Save As...")) {
        projectPickerSave_ = true;
        projectPicker_.open(saveAsPath_, true, "Mode: Save Animation Project");
    }
    ImGui::SameLine();
    if (ImGui::Button("Save As")) {
        std::string err;
        if (controller_->saveProject(saveAsPath_, &err)) {
            projectPath_ = saveAsPath_;
            localStatus_ = "Saved project as " + saveAsPath_;
            localStatusError_ = false;
        } else {
            localStatus_ = "Save As failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    inputString("Portable Directory", portableDirectory_);
    if (ImGui::Button("Export Portable")) {
        std::string err;
        if (controller_->exportPortableProject(portableDirectory_, &err)) {
            localStatus_ = "Portable project exported to " + portableDirectory_;
            localStatusError_ = false;
        } else {
            localStatus_ = "Portable export failed: " + err;
            localStatusError_ = true;
        }
    }
    {
        std::filesystem::path chosen;
        if (projectPicker_.render(chosen)) {
            const std::string chosenText = chosen.generic_string();
            if (projectPickerSave_) saveAsPath_ = chosenText;
            else projectPath_ = chosenText;
        }
    }
    if (ImGui::Button("Validate Project")) {
        std::string err;
        std::vector<std::string> warnings;
        if (controller_->validateProject(&err, &warnings)) {
            localStatus_ = "Project valid" + (warnings.empty() ? std::string() : " (" + std::to_string(warnings.size()) + " warning(s))");
            localStatusError_ = false;
        } else {
            localStatus_ = "Validation failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Rebuild Scene")) {
        std::string err;
        if (controller_->rebuildFromRecipe(&err)) {
            localStatus_ = "Scene rebuilt from recipe + command log";
            localStatusError_ = false;
        } else {
            localStatus_ = "Rebuild failed: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Undo Command")) {
        std::string err;
        if (controller_->undoRuntimeCommand(&err)) { localStatus_ = "Command undone"; localStatusError_ = false; }
        else { localStatus_ = "Undo failed: " + err; localStatusError_ = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Redo Command")) {
        std::string err;
        if (controller_->redoRuntimeCommand(&err)) { localStatus_ = "Command redone"; localStatusError_ = false; }
        else { localStatus_ = "Redo failed: " + err; localStatusError_ = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Render Animation")) {
        if (controller_->startRender()) { localStatus_ = "Offline render started"; localStatusError_ = false; }
        else { localStatus_ = "Render failed: " + controller_->lastErrorMessage(); localStatusError_ = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Render Current Frame")) {
        if (controller_->renderCurrentFrame()) { localStatus_ = "Current frame render started"; localStatusError_ = false; }
        else { localStatus_ = "Render failed: " + controller_->lastErrorMessage(); localStatusError_ = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Render Active Sequence MP4")) {
        if (controller_->startRenderSequence(project.activeSequenceIndex, true)) {
            localStatus_ = "Active sequence MP4 render started";
            localStatusError_ = false;
        } else {
            localStatus_ = "Render failed: " + controller_->lastErrorMessage();
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Render All Sequences MP4")) {
        if (controller_->startRenderAllSequences(true)) {
            localStatus_ = "All sequences MP4 render queued";
            localStatusError_ = false;
        } else {
            localStatus_ = "Render failed: " + controller_->lastErrorMessage();
            localStatusError_ = true;
        }
    }
    ImGui::TextDisabled("%s", controller_->runtimeStatus().c_str());
    ImGui::SeparatorText("Scene Identity");
    inputString("Scene Title", project.sceneTitle);
    inputString("Scene Path", project.scenePath);
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderSceneRecipeSection(bool locked) {
    if (!ImGui::CollapsingHeader("Scene Recipe", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationProject& project = controller_->project();
    AnimationSceneRecipe& recipe = project.sceneRecipe;
    ImGui::BeginDisabled(locked);
    inputString("Recipe Scene Type", recipe.sceneType, 64);
    inputString("Recipe Scene Name", recipe.sceneName, 128);
    ImGui::DragFloat("World Size", &recipe.worldSize, 1.0f, 1.0f, 1000000.0f, "%.2f");
    ImGui::DragFloat("Chunk Size", &recipe.chunkSize, 1.0f, 0.125f, 1000000.0f, "%.2f");
    std::string seedText = std::to_string(recipe.seed);
    if (inputString("Recipe Seed", seedText, 32)) {
        try { recipe.seed = std::stoull(seedText); } catch (...) {}
    }
    ImGui::TextDisabled("Layers: %zu | Objects: %zu | Assets: %zu | Required features: %zu",
                        recipe.dynamicLayers.size(), recipe.objects.size(),
                        recipe.assets.assets.size(), recipe.requiredFeatures.size());
    if (!featuresLoaded_) {
        featuresBuffer_.clear();
        for (size_t i = 0; i < recipe.requiredFeatures.size(); ++i) {
            if (i) featuresBuffer_ += ", ";
            featuresBuffer_ += recipe.requiredFeatures[i];
        }
        featuresLoaded_ = true;
    }
    if (inputString("Required Features (comma separated)", featuresBuffer_, 512)) {
        recipe.requiredFeatures.clear();
        size_t start = 0;
        while (start <= featuresBuffer_.size()) {
            size_t comma = featuresBuffer_.find(',', start);
            std::string item = featuresBuffer_.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
            const size_t first = item.find_first_not_of(" \t");
            const size_t last = item.find_last_not_of(" \t");
            if (first != std::string::npos)
                recipe.requiredFeatures.push_back(item.substr(first, last - first + 1));
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
    }
    const char* blockNames[] = {"sceneConfiguration", "terrainConfiguration", "initialEnvironment",
                                "proceduralSeeds", "materials", "dependencyVersions"};
    if (ImGui::Combo("Recipe Block", &recipeBlockIndex_, blockNames, 6)) {
        recipeBufferLoaded_ = false;
    }
    auto blockAt = [&]() -> geojson::Value& {
        switch (recipeBlockIndex_) {
            case 0: return recipe.sceneConfiguration;
            case 1: return recipe.terrainConfiguration;
            case 2: return recipe.initialEnvironment;
            case 3: return recipe.proceduralSeeds;
            case 4: return recipe.materials;
            default: return recipe.dependencyVersions;
        }
    };
    if (!recipeBufferLoaded_) {
        recipeBlockBuffer_ = animationJsonString(blockAt());
        recipeBufferLoaded_ = true;
    }
    std::vector<char> buf(std::max<size_t>(4096, recipeBlockBuffer_.size() + 256), 0);
    std::memcpy(buf.data(), recipeBlockBuffer_.data(),
                std::min(recipeBlockBuffer_.size(), buf.size() - 1));
    if (ImGui::InputTextMultiline("Recipe Block JSON", buf.data(), buf.size(), ImVec2(-1.0f, 110.0f))) {
        recipeBlockBuffer_ = buf.data();
    }
    if (ImGui::Button("Apply Recipe Block JSON")) {
        geojson::Value parsed = animationJsonParseOrNull(recipeBlockBuffer_);
        if (!parsed.isObject()) {
            localStatus_ = "Recipe block JSON must be an object";
            localStatusError_ = true;
        } else {
            blockAt() = parsed;
            localStatus_ = "Updated scene recipe block";
            localStatusError_ = false;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Validate Recipe")) {
        std::string err;
        if (recipe.validate(&err)) {
            localStatus_ = "Scene recipe valid (no octree/GPU payload)";
            localStatusError_ = false;
        } else {
            localStatus_ = "Recipe invalid: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Rebuild From Recipe")) {
        std::string err;
        if (controller_->rebuildFromRecipe(&err)) {
            localStatus_ = "Rebuilt scene from recipe";
            localStatusError_ = false;
        } else {
            localStatus_ = "Rebuild failed: " + err;
            localStatusError_ = true;
        }
    }
    if (!recipe.assets.assets.empty()) {
        ImGui::SeparatorText("Asset Manifest");
        for (const AnimationAsset& asset : recipe.assets.assets) {
            ImGui::BulletText("%s  [%s]  %s%s", asset.key.c_str(), asset.type.c_str(),
                              asset.path.empty() ? "(procedural)" : asset.path.c_str(),
                              asset.required ? "  *required" : "");
        }
    }
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderActionLogSection(bool locked) {
    if (!ImGui::CollapsingHeader("Action Log (Commands)", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationProject& project = controller_->project();
    AnimationCommandLog& log = project.commandLog;
    static const AnimationCommandRegistry registry = AnimationCommandRegistry::withBuiltins();
    ImGui::BeginDisabled(locked);

    int recMode = static_cast<int>(controller_->recordingMode());
    const char* recNames[] = {"disabled", "user_operations", "all_scene_operations"};
    if (ImGui::Combo("Recording Mode", &recMode, recNames, 3))
        controller_->setRecordingMode(static_cast<AnimationRecordingMode>(recMode));
    ImGui::TextDisabled("%s", controller_->runtimeStatus().c_str());

    inputString("Search Actions", actionSearch_, 128);
    ImGui::SameLine();
    inputString("Target Filter", actionTargetFilter_, 96);
    ImGui::SameLine();
    inputString("Group Filter", actionGroupFilter_, 96);
    const std::vector<std::string> types = registry.types();
    std::vector<const char*> typeItems;
    typeItems.push_back("All Types");
    for (const std::string& t : types) typeItems.push_back(t.c_str());
    actionTypeFilter_ = std::clamp(actionTypeFilter_, 0, static_cast<int>(types.size()));
    ImGui::Combo("Type Filter", &actionTypeFilter_, typeItems.data(), static_cast<int>(typeItems.size()));
    const std::vector<std::string> categories = registry.categories();
    std::vector<const char*> categoryItems;
    categoryItems.push_back("All Categories");
    for (const std::string& category : categories) categoryItems.push_back(category.c_str());
    actionCategoryFilter_ = std::clamp(actionCategoryFilter_, 0, static_cast<int>(categories.size()));
    ImGui::Combo("Category Filter", &actionCategoryFilter_, categoryItems.data(),
                 static_cast<int>(categoryItems.size()));

    auto lower = [](std::string v) {
        std::transform(v.begin(), v.end(), v.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return v;
    };
    const std::string needle = lower(actionSearch_);
    auto matches = [&](const AnimationCommand& c) {
        if (actionTypeFilter_ > 0 && c.type != types[static_cast<size_t>(actionTypeFilter_ - 1)]) return false;
        if (actionCategoryFilter_ > 0) {
            const auto* entry = registry.find(c.type);
            if (!entry || entry->category != categories[static_cast<size_t>(actionCategoryFilter_ - 1)])
                return false;
        }
        if (!actionTargetFilter_.empty() && c.target.find(actionTargetFilter_) == std::string::npos) return false;
        if (!actionGroupFilter_.empty() && c.group.find(actionGroupFilter_) == std::string::npos) return false;
        if (!needle.empty()) {
            const std::string hay = lower(c.id + " " + c.type + " " + c.target + " " +
                                          c.description + " " + c.group);
            if (hay.find(needle) == std::string::npos) return false;
        }
        return true;
    };
    auto isSelected = [&](const std::string& id) {
        return std::find(selectedActionIds_.begin(), selectedActionIds_.end(), id) != selectedActionIds_.end();
    };
    auto toggleSelected = [&](const std::string& id, bool additive) {
        auto it = std::find(selectedActionIds_.begin(), selectedActionIds_.end(), id);
        if (it != selectedActionIds_.end()) {
            selectedActionIds_.erase(it);
            return;
        }
        if (!additive) selectedActionIds_.clear();
        selectedActionIds_.push_back(id);
        actionInspectId_ = id;
        actionEditLoaded_ = false;
    };
    auto rebuildAndSeek = [&]() -> bool {
        const int64_t frame = controller_->clock().frame();
        std::string err;
        if (!controller_->rebuildFromRecipe(&err)) {
            localStatus_ = "Rebuild failed: " + err;
            localStatusError_ = true;
            return false;
        }
        if (!controller_->seekToFrameDeterministic(frame, &err)) {
            localStatus_ = "Seek failed: " + err;
            localStatusError_ = true;
            return false;
        }
        controller_->setCurrentFrame(frame);
        localStatus_ = "Action log updated and rebuilt";
        localStatusError_ = false;
        return true;
    };

    // Structural actions on multi-selection.
    if (ImGui::Button("Select All Visible")) {
        for (const AnimationCommand& c : log.commands)
            if (matches(c) && !isSelected(c.id)) selectedActionIds_.push_back(c.id);
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Selection")) selectedActionIds_.clear();
    ImGui::SameLine();
    if (ImGui::Button("Duplicate") && !selectedActionIds_.empty()) {
        for (const std::string& id : selectedActionIds_) {
            std::string newId, err;
            if (!log.duplicate(id, &newId, &err)) {
                localStatus_ = "Duplicate failed: " + err;
                localStatusError_ = true;
                break;
            }
        }
        selectedActionIds_.clear();
        rebuildAndSeek();
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete Selected") && !selectedActionIds_.empty()) {
        for (const std::string& id : selectedActionIds_) log.remove(id);
        selectedActionIds_.clear();
        rebuildAndSeek();
    }
    ImGui::SameLine();
    if (ImGui::Button("Enable") && !selectedActionIds_.empty()) {
        for (const std::string& id : selectedActionIds_) log.setEnabled(id, true);
        rebuildAndSeek();
    }
    ImGui::SameLine();
    if (ImGui::Button("Disable") && !selectedActionIds_.empty()) {
        for (const std::string& id : selectedActionIds_) log.setEnabled(id, false);
        rebuildAndSeek();
    }
    ImGui::SameLine();
    if (ImGui::Button("Move Up")) {
        for (const std::string& id : selectedActionIds_) {
            const int idx = log.indexOf(id);
            if (idx > 0 && log.commands[static_cast<size_t>(idx)].timeSeconds ==
                          log.commands[static_cast<size_t>(idx - 1)].timeSeconds)
                log.moveToIndex(id, idx - 1);
        }
        rebuildAndSeek();
    }
    ImGui::SameLine();
    if (ImGui::Button("Move Down")) {
        const std::vector<std::string> ordered = log.idsInOrder();
        for (auto it = ordered.rbegin(); it != ordered.rend(); ++it) {
            if (!isSelected(*it)) continue;
            const int idx = log.indexOf(*it);
            if (idx >= 0 && idx + 1 < static_cast<int>(log.commands.size()) &&
                log.commands[static_cast<size_t>(idx)].timeSeconds ==
                log.commands[static_cast<size_t>(idx + 1)].timeSeconds)
                log.moveToIndex(*it, idx + 1);
        }
        rebuildAndSeek();
    }
    inputString("Group To Set", actionGroupValue_, 64);
    ImGui::SameLine();
    if (ImGui::Button("Set Group") && !selectedActionIds_.empty()) {
        for (const std::string& id : selectedActionIds_)
            if (AnimationCommand* c = log.find(id)) c->group = actionGroupValue_;
        rebuildAndSeek();
    }

    ImGui::SeparatorText("Commands (chronological: time, sequence, id)");
    if (ImGui::BeginChild("ActionLogList", ImVec2(0.0f, 210.0f), ImGuiChildFlags_Borders)) {
        for (size_t i = 0; i < log.commands.size(); ++i) {
            AnimationCommand& c = log.commands[i];
            if (!matches(c)) continue;
            ImGui::PushID(static_cast<int>(i));
            bool selected = isSelected(c.id);
            if (ImGui::Checkbox("##sel", &selected)) {
                if (selected) { if (!isSelected(c.id)) selectedActionIds_.push_back(c.id); actionInspectId_ = c.id; actionEditLoaded_ = false; }
                else selectedActionIds_.erase(std::remove(selectedActionIds_.begin(), selectedActionIds_.end(), c.id), selectedActionIds_.end());
            }
            ImGui::SameLine();
            ImGui::Text("%s  %7.3fs/f%-4lld  %-22s  %-18s  [%s]%s%s",
                        c.enabled ? "ON " : "off", c.timeSeconds,
                        static_cast<long long>(c.frameIndex), c.type.c_str(),
                        c.target.c_str(), animationCommandStatusName(c.status),
                        c.group.empty() ? "" : "  {", c.group.empty() ? "" : (c.group + "}").c_str());
            if (ImGui::IsItemClicked()) toggleSelected(c.id, ImGui::GetIO().KeyCtrl);
            ImGui::SameLine();
            if (ImGui::SmallButton("Inspect")) {
                actionInspectId_ = c.id;
                actionEditLoaded_ = false;
                if (!isSelected(c.id)) { selectedActionIds_.clear(); selectedActionIds_.push_back(c.id); }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Jump")) {
                const int64_t frame = c.frameIndex;
                controller_->setCurrentFrame(frame);
                localStatus_ = "Jumped to frame " + std::to_string(frame) + " (" + c.id + ")";
                localStatusError_ = false;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Execute")) {
                const AnimationCommand copy = c;
                std::string err;
                if (controller_->executeAnimationCommand(copy, &err)) {
                    localStatus_ = "Executed " + copy.id;
                    localStatusError_ = false;
                } else {
                    localStatus_ = "Execute failed: " + err;
                    localStatusError_ = true;
                }
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    if (!actionInspectId_.empty()) {
        if (const AnimationCommand* c = log.find(actionInspectId_)) {
            ImGui::SeparatorText("Inspect / Edit Command");
            ImGui::Text("ID: %s | Type: %s | Schema: v%u", c->id.c_str(), c->type.c_str(), c->schemaVersion);
            ImGui::Text("Time: %.6f s | Frame: %lld | Sequence: %llu | Seed: %llu",
                        c->timeSeconds, static_cast<long long>(c->frameIndex),
                        static_cast<unsigned long long>(c->sequence),
                        static_cast<unsigned long long>(c->randomSeed));
            ImGui::Text("Target: %s | Group: %s | Recorded: %s | Enabled: %s",
                        c->target.c_str(), c->group.c_str(), c->recorded ? "yes" : "no",
                        c->enabled ? "yes" : "no");
            ImGui::Text("Status: %s", animationCommandStatusName(c->status));
            if (!c->description.empty()) ImGui::Text("Description: %s", c->description.c_str());
            if (!c->dependencies.empty()) {
                std::string deps;
                for (const std::string& d : c->dependencies) { if (!deps.empty()) deps += ", "; deps += d; }
                ImGui::Text("Dependencies: %s", deps.c_str());
            }
            if (!c->validationInfo.empty()) ImGui::TextDisabled("Validation: %s", c->validationInfo.c_str());
            if (!c->error.empty())
                ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "Error: %s", c->error.c_str());
            if (!actionEditLoaded_ || actionEditId_ != c->id) {
                actionEditBuffer_ = animationJsonString(c->parameters);
                actionEditId_ = c->id;
                actionEditLoaded_ = true;
            }
            std::vector<char> editBuf(std::max<size_t>(2048, actionEditBuffer_.size() + 128), 0);
            std::memcpy(editBuf.data(), actionEditBuffer_.data(),
                        std::min(actionEditBuffer_.size(), editBuf.size() - 1));
            if (ImGui::InputTextMultiline("Parameters JSON##action", editBuf.data(), editBuf.size(),
                                          ImVec2(-1.0f, 90.0f))) {
                actionEditBuffer_ = editBuf.data();
            }
            if (ImGui::Button("Apply Command Edit")) {
                geojson::Value parsed = animationJsonParseOrNull(actionEditBuffer_);
                if (!parsed.isObject()) {
                    localStatus_ = "Command parameters JSON must be an object";
                    localStatusError_ = true;
                } else {
                    AnimationCommand updated = *c;
                    updated.parameters = parsed;
                    updated.status = AnimationCommandStatus::Pending;
                    updated.error.clear();
                    std::string err;
                    if (!log.edit(updated.id, updated, &err)) {
                        localStatus_ = "Edit failed: " + err;
                        localStatusError_ = true;
                    } else {
                        rebuildAndSeek();
                    }
                }
            }
        }
    }

    ImGui::SeparatorText("Submit New Command");
    const char* newTypeItems[256];
    const int typeCount = std::min<int>(static_cast<int>(types.size()), 256);
    for (int i = 0; i < typeCount; ++i) newTypeItems[i] = types[static_cast<size_t>(i)].c_str();
    int newTypeIdx = 0;
    for (int i = 0; i < typeCount; ++i) if (newCommandType_ == types[static_cast<size_t>(i)]) newTypeIdx = i;
    if (ImGui::BeginCombo("New Command Type", newCommandType_.c_str())) {
        for (int i = 0; i < typeCount; ++i) {
            if (ImGui::Selectable(newTypeItems[i], i == newTypeIdx))
                newCommandType_ = types[static_cast<size_t>(i)];
        }
        ImGui::EndCombo();
    }
    inputString("Command Target", newCommandTarget_, 96);
    inputDouble("Command Time (s)", newCommandTime_, 0.05, 0.0, 100000.0, "%.3f");
    inputDouble("Command Frame", newCommandFrame_, 1.0, 0.0, 1000000.0, "%.0f");
    inputString("Command Parameters JSON", newCommandParams_, 512);
    if (ImGui::Button("Submit Command")) {
        geojson::Value params = animationJsonParseOrNull(newCommandParams_);
        if (!params.isObject()) {
            localStatus_ = "Command parameters must be a JSON object";
            localStatusError_ = true;
        } else {
            AnimationCommand cmd;
            cmd.type = newCommandType_;
            cmd.target = newCommandTarget_;
            cmd.timeSeconds = newCommandTime_;
            cmd.frameIndex = static_cast<int64_t>(std::llround(newCommandFrame_));
            cmd.parameters = params;
            std::string err;
            if (controller_->submitAnimationCommand(std::move(cmd), &err)) {
                localStatus_ = "Submitted command " + newCommandType_;
                localStatusError_ = false;
            } else {
                localStatus_ = "Submit failed: " + err;
                localStatusError_ = true;
            }
        }
    }
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderPlaybackSection(bool locked) {
    if (!ImGui::CollapsingHeader("Playback & Clock", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationProject& project = controller_->project();
    AnimationClock& clock = controller_->clock();
    ImGui::BeginDisabled(locked);
    double fps = project.frameRate();
    if (ImGui::InputDouble("Frame Rate (FPS)", &fps, 0.0, 0.0, "%.4f")) {
        project.setFrameRate(std::clamp(fps, 1.0, 240.0));
        controller_->configureClockForActiveSequence();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(%lld/%lld)", static_cast<long long>(project.frameRateNumerator),
                        static_cast<long long>(project.frameRateDenominator));
    bool loop = project.looping;
    if (ImGui::Checkbox("Loop Playback", &loop)) controller_->setLooping(loop);

    const int64_t frameCount = clock.frameCount();
    int frameInt = static_cast<int>(clock.frame());
    const int maxFrame = std::max(0, static_cast<int>(frameCount) - 1);
    if (ImGui::DragInt("Current Frame", &frameInt, 0.25f, 0, maxFrame, "%d", ImGuiSliderFlags_AlwaysClamp)) {
        controller_->setCurrentFrame(frameInt);
    }
    ImGui::SameLine();
    ImGui::Text("Time: %.6f s", clock.time());
    ImGui::Text("Duration: %.3f s  |  Frames: %lld  |  Mode: %s",
                clock.duration(), static_cast<long long>(frameCount),
                controller_->previewEnabled() ? "Preview (deterministic time)" : "Real-time setup");

    double speed = clock.playbackRate();
    if (inputDouble("Playback Speed", speed, 0.1, 0.05, 16.0, "%.2f"))
        clock.setPlaybackRate(speed);
    ImGui::SameLine();
    ImGui::Text("Scrub (frame/time)");
    ImGui::SameLine();
    int scrub = frameInt;
    if (ImGui::SliderInt("Scrub##frame", &scrub, 0, maxFrame))
        controller_->setCurrentFrame(scrub);
    if (inputDouble("Go To Time (s)", scrubTime_, 0.05, 0.0,
                    std::max(0.0, clock.duration()), "%.3f")) {
        const int64_t targetFrame = clock.frameForTime(scrubTime_);
        controller_->setCurrentFrame(targetFrame);
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart")) { controller_->stop(); controller_->setCurrentFrame(0); }
    ImGui::SameLine();
    if (ImGui::Button("|< First")) controller_->goToFirstFrame();
    ImGui::SameLine();
    if (ImGui::Button("< Prev")) controller_->stepFrame(-1);
    ImGui::SameLine();
    if (ImGui::Button("Play")) controller_->play();
    ImGui::SameLine();
    if (ImGui::Button("Pause")) controller_->pause();
    ImGui::SameLine();
    if (ImGui::Button("Stop")) controller_->stop();
    ImGui::SameLine();
    if (ImGui::Button("Next >")) controller_->stepFrame(1);
    ImGui::SameLine();
    if (ImGui::Button("Last >|")) controller_->goToLastFrame();
    bool preview = controller_->previewEnabled();
    if (ImGui::Checkbox("Preview Animation (locks interactive editing)", &preview))
        controller_->setPreviewEnabled(preview);
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderSimulationSection(bool locked) {
    if (!ImGui::CollapsingHeader("Simulation Timeline", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationProject& project = controller_->project();
    AnimationSimulationConfig& sim = project.simulation;
    ImGui::BeginDisabled(locked);
    inputDouble("Fixed Time Step (s, 0 = frame duration)", sim.fixedTimeStep, 0.001, 0.0, 1.0, "%.5f");
    const double frameDuration = static_cast<double>(project.frameRateDenominator) /
                                 static_cast<double>(std::max<int64_t>(1, project.frameRateNumerator));
    ImGui::TextDisabled("Effective fixed step: %.6f s | seed: %llu",
                        sim.effectiveFixedTimeStep(frameDuration),
                        static_cast<unsigned long long>(sim.seed));
    std::string seedText = std::to_string(sim.seed);
    if (inputString("Simulation Seed", seedText, 32)) {
        try { sim.seed = std::stoull(seedText); } catch (...) {}
    }
    ImGui::Checkbox("Deterministic Fixed Step", &sim.deterministic);
    ImGui::SameLine();
    ImGui::Checkbox("Enable Logical Checkpoints", &sim.checkpointsEnabled);
    const char* blockNames[] = {"weather", "wind", "water", "clouds", "fog", "snow", "dayNight", "particles"};
    if (ImGui::Combo("Simulation Block", &simulationBlockIndex_, blockNames, 8))
        simulationBufferLoaded_ = false;
    auto blockAt = [&]() -> geojson::Value& {
        switch (simulationBlockIndex_) {
            case 0: return sim.weather;
            case 1: return sim.wind;
            case 2: return sim.water;
            case 3: return sim.clouds;
            case 4: return sim.fog;
            case 5: return sim.snow;
            case 6: return sim.dayNight;
            default: return sim.particles;
        }
    };
    if (!simulationBufferLoaded_) {
        simulationBlockBuffer_ = animationJsonString(blockAt());
        simulationBufferLoaded_ = true;
    }
    std::vector<char> buf(std::max<size_t>(2048, simulationBlockBuffer_.size() + 128), 0);
    std::memcpy(buf.data(), simulationBlockBuffer_.data(),
                std::min(simulationBlockBuffer_.size(), buf.size() - 1));
    if (ImGui::InputTextMultiline("Simulation Block JSON", buf.data(), buf.size(), ImVec2(-1.0f, 90.0f)))
        simulationBlockBuffer_ = buf.data();
    if (ImGui::Button("Apply Simulation Block JSON")) {
        geojson::Value parsed = animationJsonParseOrNull(simulationBlockBuffer_);
        if (!parsed.isObject()) {
            localStatus_ = "Simulation block JSON must be an object";
            localStatusError_ = true;
        } else {
            blockAt() = parsed;
            localStatus_ = "Updated simulation block";
            localStatusError_ = false;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Validate Simulation")) {
        std::string err;
        if (sim.validate(&err)) { localStatus_ = "Simulation config valid"; localStatusError_ = false; }
        else { localStatus_ = "Simulation invalid: " + err; localStatusError_ = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart Simulation Timeline")) {
        controller_->stop();
        controller_->setCurrentFrame(0);
        localStatus_ = "Simulation timeline restarted";
        localStatusError_ = false;
    }
    ImGui::TextDisabled("Weather/wind/water/cloud/fog/snow/day-night advance only by fixed steps and recorded seed.");
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderDestructionSection(bool locked) {
    if (!ImGui::CollapsingHeader("SDF Wall Destruction")) return;
    AnimationSequence& seq = controller_->project().activeSequence();
    SdfWallDestructionSettings& w = seq.wallDestruction;
    ImGui::BeginDisabled(locked);
    ImGui::Checkbox("Enable Wall Destruction", &w.enabled);
    ImGui::TextDisabled("Per-sequence settings (saved in the .vkanim). Use the Wall Destruction scene for the dedicated brick floor.");
    if (ImGui::CollapsingHeader("Wall & Projectile")) {
        ImGui::DragFloat("Wall Width", &w.wall.width, 0.05f, 0.5f, 20.0f, "%.2f m");
        ImGui::DragFloat("Wall Height", &w.wall.height, 0.05f, 0.4f, 12.0f, "%.2f m");
        ImGui::DragFloat("Wall Thickness", &w.wall.thickness, 0.01f, 0.18f, 1.5f, "%.2f m");
        ImGui::DragFloat("Brick Width", &w.wall.brickWidth, 0.01f, 0.08f, 1.5f, "%.2f m");
        ImGui::DragFloat("Brick Height", &w.wall.brickHeight, 0.005f, 0.05f, 0.8f, "%.2f m");
        ImGui::DragFloat("Mortar", &w.wall.mortar, 0.001f, 0.001f, 0.06f, "%.3f m");
        ImGui::DragFloat("Mortar Recess", &w.wall.mortarRecess, 0.001f, 0.0f, 0.05f, "%.3f m");
        ImGui::DragFloat("Brick Density", &w.wall.brickDensity, 5.0f, 200.0f, 8000.0f, "%.0f kg/m3");
        ImGui::DragFloat("Mortar Density", &w.wall.mortarDensity, 5.0f, 200.0f, 8000.0f, "%.0f kg/m3");
        ImGui::DragFloat("Wall Irregularity", &w.wall.irregularity, 0.01f, 0.0f, 1.0f);
        int wallSeed = static_cast<int>(w.wall.seed);
        if (ImGui::InputInt("Wall Seed", &wallSeed))
            w.wall.seed = static_cast<uint32_t>(std::max(0, wallSeed));
        ImGui::SeparatorText("Projectile Sphere");
        ImGui::DragFloat("Sphere Radius", &w.sphere.radius, 0.005f, 0.03f, 1.0f, "%.3f m");
        ImGui::DragFloat("Sphere Density", &w.sphere.density, 10.0f, 250.0f, 20000.0f, "%.0f kg/m3");
        ImGui::DragFloat3("Start Position", &w.sphere.startPosition.x, 0.05f, -20.0f, 20.0f);
        ImGui::DragFloat3("Initial Velocity", &w.sphere.initialVelocity.x, 0.05f, -60.0f, 60.0f);
    }
    if (ImGui::CollapsingHeader("Voronoi Fracture")) {
        ImGui::SliderInt("Seeds", &w.fracture.seedCount, 4, 128);
        ImGui::SliderInt("Mass Grid Resolution", &w.fracture.resolution, 8, 64);
        int fractureSeed = static_cast<int>(w.fracture.randomSeed);
        if (ImGui::InputInt("Fracture Seed", &fractureSeed))
            w.fracture.randomSeed = static_cast<uint32_t>(std::max(0, fractureSeed));
        ImGui::SliderFloat("Cell Irregularity", &w.fracture.irregularity, 0.0f, 1.0f);
        ImGui::SliderFloat("Material-Aware Strength", &w.fracture.materialAwareStrength, 0.0f, 1.0f);
        ImGui::DragFloat("Affected Width", &w.fracture.affectedWidth, 0.05f, 0.2f, w.wall.width, "%.2f m");
        ImGui::DragFloat("Affected Height", &w.fracture.affectedHeight, 0.05f, 0.2f, w.wall.height, "%.2f m");
        ImGui::SliderFloat("Impact Momentum Transfer", &w.fracture.impactImpulseFraction, 0.0f, 2.0f);
    }
    if (ImGui::CollapsingHeader("Physics")) {
        ImGui::DragFloat("Gravity", &w.physics.gravity, 0.05f, 0.0f, 50.0f, "%.2f m/s2");
        ImGui::SliderFloat("Fixed Frequency", &w.physics.simulationFrequency, 30.0f, 240.0f, "%.0f Hz");
        ImGui::SliderInt("Substeps", &w.physics.substeps, 1, 8);
        ImGui::SliderInt("Solver Iterations", &w.physics.solverIterations, 1, 32);
        ImGui::SliderFloat("Restitution", &w.physics.restitution, 0.0f, 1.0f);
        ImGui::SliderFloat("Static Friction", &w.physics.staticFriction, 0.0f, 1.5f);
        ImGui::SliderFloat("Dynamic Friction", &w.physics.dynamicFriction, 0.0f, 1.5f);
        ImGui::DragFloat("Contact Tolerance", &w.physics.contactTolerance, 0.0001f, 0.0001f, 0.02f, "%.4f m");
        ImGui::DragFloat("Sleep Linear Threshold", &w.physics.sleepingLinearThreshold, 0.005f, 0.001f, 1.0f);
        ImGui::DragFloat("Sleep Angular Threshold", &w.physics.sleepingAngularThreshold, 0.005f, 0.001f, 2.0f);
        ImGui::DragFloat("Sleep Time", &w.physics.sleepTime, 0.01f, 0.05f, 5.0f, "%.2f s");
        ImGui::Checkbox("Continuous Collision (sphere CCD)", &w.physics.continuousCollision);
    }
    if (ImGui::CollapsingHeader("Visual")) {
        ImGui::SliderFloat("Fragment Detail", &w.visual.fragmentDetail, 0.25f, 2.0f);
        ImGui::SliderFloat("Dust Intensity", &w.visual.dustIntensity, 0.0f, 2.0f);
        ImGui::SliderFloat("Secondary Debris", &w.visual.secondaryDebris, 0.0f, 2.0f);
        ImGui::SliderFloat("Shadow Quality", &w.visual.shadowQuality, 0.0f, 1.0f);
        ImGui::Checkbox("Dust Enabled", &w.visual.dustEnabled);
        ImGui::Checkbox("Debris Enabled", &w.visual.debrisEnabled);
        ImGui::Checkbox("Shadows Enabled", &w.visual.shadowsEnabled);
    }
    if (ImGui::Button("Validate Destruction Settings")) {
        w.clamp();
        std::string err;
        if (w.validate(&err)) {
            localStatus_ = "SDF destruction settings valid";
            localStatusError_ = false;
        } else {
            localStatus_ = "Invalid: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::TextDisabled("Fixed timestep: %.2f Hz x %d substep(s). Trigger fires only when the whole sphere is inside the wall SDF.",
                        w.physics.simulationFrequency, w.physics.substeps);
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderRealBrickDestructionSection(bool locked) {
    if (!ImGui::CollapsingHeader("Real Brick Wall Destruction (Individual Bricks)")) return;
    AnimationSequence& seq = controller_->project().activeSequence();
    SdfMasonryWallDestructionSettings& m = seq.realBrickDestruction;
    ImGui::BeginDisabled(locked);
    ImGui::Checkbox("Enable Real Brick Destruction", &m.enabled);
    ImGui::TextDisabled("Independent individual-brick masonry film (12 s / 360 frames). No Voronoi or arbitrary fragment subdivision.");
    if (ImGui::CollapsingHeader("Wall & Running Bond")) {
        ImGui::DragFloat("Wall Width", &m.wall.width, 0.05f, 0.6f, 12.0f, "%.2f m");
        ImGui::DragFloat("Wall Height", &m.wall.height, 0.05f, 0.5f, 8.0f, "%.2f m");
        ImGui::DragFloat("Wall Thickness", &m.wall.thickness, 0.005f, 0.05f, 0.8f, "%.3f m");
        ImGui::DragFloat("Brick Length", &m.wall.brickLength, 0.005f, 0.08f, 0.6f, "%.3f m");
        ImGui::DragFloat("Brick Height", &m.wall.brickHeight, 0.002f, 0.03f, 0.3f, "%.3f m");
        ImGui::DragFloat("Brick Depth", &m.wall.brickDepth, 0.002f, 0.04f, 0.8f, "%.3f m");
        ImGui::DragFloat("Mortar Joint", &m.wall.mortar, 0.001f, 0.002f, 0.04f, "%.3f m");
        ImGui::DragFloat("Mortar Recess", &m.wall.mortarRecess, 0.001f, 0.0f, 0.02f, "%.3f m");
        ImGui::DragFloat("Brick Density", &m.wall.brickDensity, 10.0f, 200.0f, 8000.0f, "%.0f kg/m3");
        ImGui::DragFloat("Brick Irregularity", &m.wall.irregularity, 0.01f, 0.0f, 1.0f);
        int wallSeed = static_cast<int>(m.wall.seed);
        if (ImGui::InputInt("Brick Seed", &wallSeed))
            m.wall.seed = static_cast<uint32_t>(std::max(0, wallSeed));
    }
    if (ImGui::CollapsingHeader("Projectile & Structure")) {
        ImGui::DragFloat("Sphere Radius", &m.sphere.radius, 0.005f, 0.05f, 2.0f, "%.3f m");
        ImGui::DragFloat("Sphere Density", &m.sphere.density, 25.0f, 250.0f, 20000.0f, "%.0f kg/m3");
        ImGui::DragFloat("Mortar Strength", &m.structure.mortarStrength, 0.01f, 0.05f, 4.0f);
        ImGui::DragFloat("Direct Impact Radius", &m.structure.directImpactRadius, 0.01f, 0.1f, 3.0f, "%.2f m");
        ImGui::DragFloat("Damage Radius", &m.structure.damageRadius, 0.02f, 0.1f, 8.0f, "%.2f m");
        ImGui::DragFloat("Crack Front Speed", &m.structure.crackSpeed, 0.01f, 0.05f, 8.0f, "%.2f m/s");
        ImGui::DragFloat("Support Loss Delay", &m.structure.supportDelay, 0.01f, 0.02f, 3.0f, "%.2f s");
        ImGui::DragFloat("Neighbour Load", &m.structure.neighborLoad, 0.01f, 0.0f, 2.0f);
        ImGui::DragFloat("Bond Failure Load", &m.structure.bondFailureLoad, 0.01f, 0.1f, 4.0f);
        int structSeed = static_cast<int>(m.structure.randomSeed);
        if (ImGui::InputInt("Structure Seed", &structSeed))
            m.structure.randomSeed = static_cast<uint32_t>(std::max(0, structSeed));
    }
    if (ImGui::CollapsingHeader("Physics & Debris")) {
        ImGui::DragFloat("Gravity", &m.physics.gravity, 0.05f, 0.0f, 50.0f, "%.2f m/s2");
        ImGui::SliderInt("Solver Iterations", &m.physics.solverIterations, 1, 32);
        ImGui::SliderFloat("Restitution", &m.physics.restitution, 0.0f, 1.0f);
        ImGui::SliderFloat("Static Friction", &m.physics.staticFriction, 0.0f, 1.5f);
        ImGui::SliderFloat("Dynamic Friction", &m.physics.dynamicFriction, 0.0f, 1.5f);
        ImGui::SliderFloat("Dust Intensity", &m.visual.dustIntensity, 0.0f, 2.0f);
        ImGui::SliderFloat("Secondary Debris", &m.visual.secondaryDebris, 0.0f, 2.0f);
        ImGui::Checkbox("Dust Enabled", &m.visual.dustEnabled);
        ImGui::Checkbox("Debris Enabled", &m.visual.debrisEnabled);
        ImGui::Checkbox("Shadows Enabled", &m.visual.shadowsEnabled);
    }
    if (ImGui::Button("Validate Masonry Settings")) {
        m.clamp();
        std::string err;
        if (m.validate(&err)) {
            localStatus_ = "Masonry destruction settings valid";
            localStatusError_ = false;
        } else {
            localStatus_ = "Invalid: " + err;
            localStatusError_ = true;
        }
    }
    ImGui::TextDisabled("Fixed timestep: %.2f Hz x %d substep(s) = %.3f s; 30 FPS output = 4 fixed steps/frame.",
                        m.physics.simulationFrequency, m.physics.substeps,
                        m.substepSeconds());
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderTimelineSection(bool locked) {
    if (!ImGui::CollapsingHeader("Timeline & Tracks", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationProject& project = controller_->project();
    AnimationSequence& seq = project.activeSequence();

    ImGui::SliderFloat("Zoom (px/frame)", &pixelsPerFrame_, 1.0f, 64.0f, "%.1f");
    ImGui::SameLine();
    ImGui::DragFloat("Scroll (frames)", &scrollFrames_, 1.0f, 0.0f, 100000.0f, "%.1f");
    ImGui::SameLine();
    if (ImGui::SmallButton("Fit")) {
        const float avail = std::max(400.0f, ImGui::GetContentRegionAvail().x - 240.0f);
        const double frames = static_cast<double>(controller_->clock().frameCount());
        if (frames > 0.0) {
            pixelsPerFrame_ = std::clamp(static_cast<float>(avail / frames), 1.0f, 64.0f);
            scrollFrames_ = 0.0f;
        }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Go To Playhead")) {
        scrollFrames_ = std::max(0.0f, static_cast<float>(controller_->clock().frame()) - 5.0f);
    }

    // Property picker driven by the registry (no hardcoded property lists).
    controller_->refreshPropertyRegistryIfNeeded();
    const auto& registry = controller_->registry();
    std::vector<std::string> categories;
    categories.push_back("All");
    for (const std::string& c : registry.categories()) categories.push_back(c);
    if (categoryFilter_ < 0 || categoryFilter_ >= static_cast<int>(categories.size())) categoryFilter_ = 0;
    const char* catItems[64];
    const int catCount = std::min<int>(static_cast<int>(categories.size()), 64);
    for (int i = 0; i < catCount; ++i) catItems[i] = categories[static_cast<size_t>(i)].c_str();
    ImGui::SetNextItemWidth(160.0f);
    ImGui::Combo("Category", &categoryFilter_, catItems, catCount);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170.0f);
    inputString("Filter##prop", propertyFilter_, 128);
    ImGui::SameLine();
    std::vector<const AnimationPropertyDescriptor*> filtered;
    for (const AnimationPropertyDescriptor& d : registry.descriptors()) {
        if (categoryFilter_ > 0 && d.category != categories[static_cast<size_t>(categoryFilter_)]) continue;
        if (!propertyFilter_.empty()) {
            std::string hay = d.id + " " + d.displayName;
            std::string needle = propertyFilter_;
            std::transform(hay.begin(), hay.end(), hay.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            std::transform(needle.begin(), needle.end(), needle.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (hay.find(needle) == std::string::npos) continue;
        }
        filtered.push_back(&d);
    }
    const AnimationPropertyDescriptor* selectedDesc = nullptr;
    std::string selectedLabel = selectedPropertyId_.empty() ? "(choose property)" : selectedPropertyId_;
    if (ImGui::BeginCombo("Animated Property", selectedLabel.c_str())) {
        int shown = 0;
        for (const AnimationPropertyDescriptor* d : filtered) {
            if (shown++ > 2000) break;
            const bool sel = d->id == selectedPropertyId_;
            std::string label = d->displayName + "  [" + d->id + "]";
            if (!d->supported) label += " (unsupported)";
            if (ImGui::Selectable(label.c_str(), sel)) {
                selectedPropertyId_ = d->id;
                selectedDesc = d;
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    for (const AnimationPropertyDescriptor* d : filtered)
        if (d->id == selectedPropertyId_) selectedDesc = d;
    ImGui::SameLine();
    ImGui::BeginDisabled(locked);
    if (ImGui::Button("Add Track") && selectedDesc) {
        AnimationTrack& track = seq.ensureTrack(selectedDesc->id, selectedDesc->defaultInterpolation);
        if (track.displayName.empty()) track.displayName = selectedDesc->displayName;
        selectedTrack_ = static_cast<int>(seq.tracks.size()) - 1;
        localStatus_ = "Added track " + selectedDesc->id;
    }
    ImGui::SameLine();
    if (ImGui::Button("Key Current Value") && selectedDesc) {
        const int trackBefore = static_cast<int>(seq.tracks.size());
        const int key = controller_->keyCurrentProperty(selectedDesc->id, controller_->clock().frame());
        if (key >= 0) {
            if (AnimationTrack* t = seq.findTrack(selectedDesc->id)) {
                for (int i = 0; i < static_cast<int>(seq.tracks.size()); ++i)
                    if (&seq.tracks[static_cast<size_t>(i)] == t) selectedTrack_ = i;
            }
            localStatus_ = "Keyed " + selectedDesc->id + " at frame " +
                std::to_string(controller_->clock().frame());
            (void)trackBefore;
        } else {
            localStatus_ = "Cannot read current value for " + selectedDesc->id;
            localStatusError_ = true;
        }
    }
    ImGui::EndDisabled();

    ImGui::BeginDisabled(locked);
    if (ImGui::Button("Add Keyframe (selected track)")) {
        if (selectedTrack_ >= 0 && selectedTrack_ < static_cast<int>(seq.tracks.size())) {
            const AnimationTrack& track = seq.tracks[static_cast<size_t>(selectedTrack_)];
            AnimationValue value;
            if (controller_->currentPropertyValue(track.propertyId, value)) {
                AnimationTrack& mutableTrack = seq.tracks[static_cast<size_t>(selectedTrack_)];
                mutableTrack.addKeyframe(controller_->clock().timeForFrame(controller_->clock().frame()), value);
                clearSelection();
            } else {
                localStatus_ = "No current value available for " + track.propertyId;
                localStatusError_ = true;
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete Keyframes")) deleteSelectedKeyframes();
    ImGui::SameLine();
    if (ImGui::Button("Copy")) copySelectedKeyframes(seq);
    ImGui::SameLine();
    if (ImGui::Button("Paste")) pasteKeyframes(seq, selectedTrack_);
    ImGui::SameLine();
    if (ImGui::Button("Duplicate")) duplicateSelectedKeyframes(seq, selectedTrack_);
    ImGui::SameLine();
    if (ImGui::Button("Remove Track") && selectedTrack_ >= 0 &&
        selectedTrack_ < static_cast<int>(seq.tracks.size())) {
        seq.tracks.erase(seq.tracks.begin() + selectedTrack_);
        selectedTrack_ = std::max(0, selectedTrack_ - 1);
        clearSelection();
    }
    ImGui::EndDisabled();

    renderTimelineCanvas(seq, locked);
}

void AnimationStudioWidget::renderTimelineCanvas(AnimationSequence& seq, bool locked) {
    if (!controller_) return;
    const float labelWidth = 245.0f;
    const float rulerHeight = 24.0f;
    const float trackHeight = 22.0f;
    const float audioLaneHeight = 34.0f;
    const int audioLanes = std::max(1, static_cast<int>(controller_->project().audioTracks.size()));
    const float canvasHeight = rulerHeight + std::max(1, static_cast<int>(seq.tracks.size())) * trackHeight +
                               audioLanes * audioLaneHeight + 12.0f;
    const float availW = std::max(480.0f, ImGui::GetContentRegionAvail().x);
    ImGui::BeginChild("##timelineCanvas", ImVec2(availW, canvasHeight), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float x0 = origin.x + labelWidth;
    const float x1 = origin.x + availW - 8.0f;
    const float y0 = origin.y;
    const float y1 = origin.y + canvasHeight;
    const double fps = controller_->project().frameRate();
    const int64_t frameCount = controller_->clock().frameCount();
    const int timelineFrames = static_cast<int>(std::max<int64_t>(1, frameCount));
    const float playheadFrame = static_cast<float>(controller_->clock().frame());

    // Background.
    dl->AddRectFilled(ImVec2(origin.x, y0), ImVec2(origin.x + labelWidth, y1), IM_COL32(32, 36, 46, 255));
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(22, 25, 32, 255));

    // Ruler ticks.
    dl->PushClipRect(ImVec2(x0, y0), ImVec2(x1, y1), true);
    int step = 1;
    while (pixelsPerFrame_ * step < 45.0f) step *= 2;
    const int firstTick = std::max(0, static_cast<int>(scrollFrames_ / step) * step);
    for (int f = firstTick; f <= timelineFrames; f += step) {
        const float x = x0 + (static_cast<float>(f) - scrollFrames_) * pixelsPerFrame_;
        if (x < x0 - 2.0f || x > x1 + 2.0f) continue;
        dl->AddLine(ImVec2(x, y0 + rulerHeight - 6.0f), ImVec2(x, y1), IM_COL32(255, 255, 255, 18));
        char label[32];
        std::snprintf(label, sizeof(label), "%d", f);
        dl->AddText(ImVec2(x + 2.0f, y0 + 3.0f), IM_COL32(190, 200, 215, 255), label);
        char tlabel[48];
        std::snprintf(tlabel, sizeof(tlabel), "%.2fs", static_cast<double>(f) / fps);
        dl->AddText(ImVec2(x + 2.0f, y0 + 12.0f), IM_COL32(130, 140, 155, 180), tlabel);
    }
    dl->AddLine(ImVec2(x0, y0 + rulerHeight), ImVec2(x1, y0 + rulerHeight), IM_COL32(90, 100, 115, 255));

    // Tracks.
    for (int ti = 0; ti < static_cast<int>(seq.tracks.size()); ++ti) {
        AnimationTrack& track = seq.tracks[static_cast<size_t>(ti)];
        const float ty = y0 + rulerHeight + ti * trackHeight;
        const ImU32 rowBg = (ti == selectedTrack_) ? IM_COL32(45, 62, 88, 255)
                            : ((ti & 1) ? IM_COL32(28, 31, 39, 255) : IM_COL32(24, 27, 34, 255));
        dl->AddRectFilled(ImVec2(x0, ty), ImVec2(x1, ty + trackHeight), rowBg);
        // Label column (outside horizontal clip).
        dl->PushClipRect(ImVec2(origin.x, y0), ImVec2(x0, y1), true);
        const bool enabled = track.enabled;
        const ImVec2 cbPos(origin.x + 5.0f, ty + 3.0f);
        dl->AddRectFilled(cbPos, ImVec2(cbPos.x + 12.0f, cbPos.y + 12.0f),
                          enabled ? IM_COL32(70, 160, 240, 255) : IM_COL32(70, 75, 85, 255));
        const std::string label = track.displayName.empty() ? track.propertyId : track.displayName;
        dl->AddText(ImVec2(origin.x + 22.0f, ty + 3.0f),
                    ti == selectedTrack_ ? IM_COL32(255, 255, 255, 255) : IM_COL32(205, 215, 230, 255),
                    label.c_str());
        dl->PopClipRect();

        // Keyframe diamonds.
        dl->PushClipRect(ImVec2(x0, y0), ImVec2(x1, y1), true);
        for (int ki = 0; ki < static_cast<int>(track.keyframes.size()); ++ki) {
            const AnimationKeyframe& key = track.keyframes[static_cast<size_t>(ki)];
            const float kx = x0 + (static_cast<float>(key.timeSeconds * fps) - scrollFrames_) * pixelsPerFrame_;
            if (kx < x0 - 8.0f || kx > x1 + 8.0f) continue;
            const float ky = ty + trackHeight * 0.5f;
            const float r = 5.0f;
            const bool selected = selectionHas(ti, ki);
            const ImU32 fill = selected ? IM_COL32(255, 190, 60, 255) : IM_COL32(120, 210, 255, 255);
            const ImVec2 pts[4] = {ImVec2(kx, ky - r), ImVec2(kx + r, ky),
                                   ImVec2(kx, ky + r), ImVec2(kx - r, ky)};
            dl->AddConvexPolyFilled(pts, 4, fill);
            dl->AddPolyline(pts, 4, IM_COL32(245, 250, 255, 255), ImDrawFlags_Closed, 1.2f);
        }
        dl->PopClipRect();
    }

    // Audio lanes with waveform peaks.
    for (int ai = 0; ai < audioLanes; ++ai) {
        const float ay = y0 + rulerHeight + std::max(1, static_cast<int>(seq.tracks.size())) * trackHeight +
                         ai * audioLaneHeight;
        dl->AddRectFilled(ImVec2(x0, ay), ImVec2(x1, ay + audioLaneHeight), IM_COL32(20, 34, 32, 255));
        dl->PushClipRect(ImVec2(origin.x, y0), ImVec2(x0, y1), true);
        std::string laneName = "Audio " + std::to_string(ai + 1);
        if (ai < static_cast<int>(controller_->project().audioTracks.size()))
            laneName = controller_->project().audioTracks[static_cast<size_t>(ai)].name;
        dl->AddText(ImVec2(origin.x + 6.0f, ay + 8.0f), IM_COL32(170, 220, 200, 255), laneName.c_str());
        dl->PopClipRect();
        dl->PushClipRect(ImVec2(x0, ay), ImVec2(x1, ay + audioLaneHeight), true);
        if (ai < static_cast<int>(controller_->project().audioTracks.size())) {
            const AudioTrack& at = controller_->project().audioTracks[static_cast<size_t>(ai)];
            for (const AudioClip& clip : at.clips) {
                const double dur = clip.clipDuration();
                if (dur <= 0.0) continue;
                const float cs = x0 + (static_cast<float>(clip.startTime * fps) - scrollFrames_) * pixelsPerFrame_;
                const float ce = x0 + (static_cast<float>((clip.startTime + dur) * fps) - scrollFrames_) * pixelsPerFrame_;
                if (ce < x0 || cs > x1) continue;
                dl->AddRectFilled(ImVec2(cs, ay + 2.0f), ImVec2(ce, ay + audioLaneHeight - 3.0f),
                                  IM_COL32(35, 80, 70, 150));
                if (!clip.waveformPeaks.empty() && ce > cs) {
                    const float mid = ay + audioLaneHeight * 0.5f;
                    const float halfH = audioLaneHeight * 0.42f;
                    const int buckets = static_cast<int>(clip.waveformPeaks.size());
                    for (float x = std::max(cs, x0); x < std::min(ce, x1); x += 1.0f) {
                        const float frac = (x - cs) / std::max(1.0f, ce - cs);
                        const int b = std::clamp(static_cast<int>(frac * buckets), 0, buckets - 1);
                        const float amp = clip.waveformPeaks[static_cast<size_t>(b)] *
                            std::clamp(clip.volume, 0.0f, 2.0f);
                        dl->AddLine(ImVec2(x, mid - amp * halfH), ImVec2(x, mid + amp * halfH),
                                    IM_COL32(120, 230, 190, 210));
                    }
                }
            }
        }
        dl->PopClipRect();
    }

    // Playhead.
    const float px = x0 + (playheadFrame - scrollFrames_) * pixelsPerFrame_;
    if (px >= x0 && px <= x1)
        dl->AddLine(ImVec2(px, y0), ImVec2(px, y1), IM_COL32(255, 80, 80, 255), 2.0f);
    dl->PopClipRect();

    // Interaction area over the right canvas.
    ImGui::SetCursorScreenPos(ImVec2(x0, y0));
    ImGui::InvisibleButton("##timelineInput", ImVec2(std::max(10.0f, x1 - x0), canvasHeight),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    const ImVec2 mouse = ImGui::GetIO().MousePos;

    if (hovered) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (ImGui::GetIO().KeyCtrl && std::fabs(wheel) > 0.01f) {
            const float oldScale = pixelsPerFrame_;
            const float frameAtMouse = (mouse.x - x0) / oldScale + scrollFrames_;
            pixelsPerFrame_ = std::clamp(pixelsPerFrame_ * (wheel > 0.0f ? 1.15f : 1.0f / 1.15f), 1.0f, 64.0f);
            scrollFrames_ = std::max(0.0f, frameAtMouse - (mouse.x - x0) / pixelsPerFrame_);
        } else if (std::fabs(wheel) > 0.01f) {
            scrollFrames_ = std::max(0.0f, scrollFrames_ - wheel * 4.0f);
        }
    }

    // Click / drag handling.
    const float tx = (mouse.x - x0) / pixelsPerFrame_ + scrollFrames_;
    const float clickedFrame = std::round(tx);
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        const float relY = mouse.y - (y0 + rulerHeight);
        const int ti = static_cast<int>(relY / trackHeight);
        if (ti >= 0 && ti < static_cast<int>(seq.tracks.size())) {
            selectedTrack_ = ti;
            const AnimationTrack& track = seq.tracks[static_cast<size_t>(ti)];
            int hitKey = -1;
            for (int ki = static_cast<int>(track.keyframes.size()) - 1; ki >= 0; --ki) {
                const float kx = x0 + (static_cast<float>(track.keyframes[static_cast<size_t>(ki)].timeSeconds * fps) -
                                       scrollFrames_) * pixelsPerFrame_;
                const float ky = y0 + rulerHeight + ti * trackHeight + trackHeight * 0.5f;
                if (std::fabs(mouse.x - kx) <= 7.0f && std::fabs(mouse.y - ky) <= 8.0f) {
                    hitKey = ki;
                    break;
                }
            }
            if (hitKey >= 0) {
                const bool additive = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift;
                toggleSelection(ti, hitKey, additive);
                // Prepare dragging only for left mouse.
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    draggingKeys_ = true;
                    dragKeys_ = selectedKeys_;
                    dragOriginalTimes_.clear();
                    for (const auto& [t, k] : dragKeys_) {
                        const AnimationTrack& tr = seq.tracks[static_cast<size_t>(t)];
                        dragOriginalTimes_.push_back(
                            (k >= 0 && k < static_cast<int>(tr.keyframes.size()))
                                ? tr.keyframes[static_cast<size_t>(k)].timeSeconds : 0.0);
                    }
                    dragStartMouse_ = mouse;
                    dragStartScroll_ = scrollFrames_;
                }
            } else if (!locked) {
                if (!(ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift)) clearSelection();
                const double t = static_cast<double>(clickedFrame) / fps;
                if (t >= 0.0) {
                    controller_->setCurrentFrame(static_cast<int64_t>(clickedFrame));
                }
            }
        } else if (!locked) {
            if (clickedFrame >= 0.0)
                controller_->setCurrentFrame(static_cast<int64_t>(clickedFrame));
        }
    }

    if (draggingKeys_ && active) {
        const float deltaPx = mouse.x - dragStartMouse_.x;
        const int deltaFrames = static_cast<int>(std::round(deltaPx / pixelsPerFrame_));
        for (size_t i = 0; i < dragKeys_.size() && i < dragOriginalTimes_.size(); ++i) {
            const int t = dragKeys_[i].first;
            const int k = dragKeys_[i].second;
            if (t < 0 || t >= static_cast<int>(seq.tracks.size())) continue;
            AnimationTrack& track = seq.tracks[static_cast<size_t>(t)];
            if (k < 0 || k >= static_cast<int>(track.keyframes.size())) continue;
            const double baseFrames = dragOriginalTimes_[i] * fps;
            const double newFrames = std::max(0.0, std::round(baseFrames) + deltaFrames);
            track.keyframes[static_cast<size_t>(k)].timeSeconds = newFrames / fps;
        }
    }
    if (draggingKeys_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        draggingKeys_ = false;
        for (auto& track : seq.tracks) track.sortKeyframes();
        dragKeys_.clear();
        dragOriginalTimes_.clear();
        clearSelection();
    }

    ImGui::EndChild();
}

void AnimationStudioWidget::renderTrackInspectorSection(bool locked) {
    if (!ImGui::CollapsingHeader("Keyframes & Track Inspector", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationSequence& seq = controller_->project().activeSequence();
    if (seq.tracks.empty()) {
        ImGui::TextDisabled("No tracks yet — add a property track above or apply a camera preset.");
        selectedTrack_ = 0;
        return;
    }
    selectedTrack_ = std::clamp(selectedTrack_, 0, static_cast<int>(seq.tracks.size()) - 1);
    AnimationTrack& track = seq.tracks[static_cast<size_t>(selectedTrack_)];
    ImGui::Text("Track %d: %s", selectedTrack_, track.propertyId.c_str());
    ImGui::SameLine();
    if (inputString("Display Name", track.displayName, 128)) {}
    ImGui::BeginDisabled(locked);
    ImGui::Checkbox("Track Enabled", &track.enabled);
    int interpIdx = static_cast<int>(track.defaultInterpolation);
    const InterpolationMode interpModes[] = {
        InterpolationMode::Constant, InterpolationMode::Linear, InterpolationMode::Smoothstep,
        InterpolationMode::EaseIn, InterpolationMode::EaseOut, InterpolationMode::EaseInOut,
        InterpolationMode::CubicBezier, InterpolationMode::Hermite, InterpolationMode::CatmullRom};
    const int interpCount = 9;
    if (interpIdx < 0 || interpIdx >= interpCount) interpIdx = 1;
    if (ImGui::BeginCombo("Default Interpolation",
                          interpolationLabel(interpModes[interpIdx]))) {
        for (int i = 0; i < interpCount; ++i) {
            const bool sel = interpModes[i] == track.defaultInterpolation;
            if (ImGui::Selectable(interpolationLabel(interpModes[i]), sel))
                track.defaultInterpolation = interpModes[i];
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::BeginDisabled(locked);
    if (track.targetId.empty()) track.targetId = track.propertyId;
    inputString("Stable Target ID", track.targetId, 128);
    ImGui::TextDisabled("Value type: %s | Effective target: %s",
                        animationValueTypeName(track.valueType), track.effectiveTarget().c_str());
    int extrap = static_cast<int>(track.extrapolation);
    const char* extrapNames[] = {"Hold", "Linear", "Loop", "Ping-Pong"};
    if (ImGui::Combo("Extrapolation", &extrap, extrapNames, 4))
        track.extrapolation = static_cast<AnimationExtrapolationMode>(std::clamp(extrap, 0, 3));
    if (ImGui::Button("Add Clamp Constraint [0,1]")) {
        AnimationTrackConstraint c;
        c.type = "clamp";
        geojson::Value minV; minV.type = geojson::Value::Type::Number; minV.number = 0.0;
        geojson::Value maxV; maxV.type = geojson::Value::Type::Number; maxV.number = 1.0;
        animationJsonSetMember(c.parameters, "min", minV);
        animationJsonSetMember(c.parameters, "max", maxV);
        track.constraints.push_back(std::move(c));
    }
    for (int ci = 0; ci < static_cast<int>(track.constraints.size()); ++ci) {
        ImGui::PushID(ci);
        AnimationTrackConstraint& c = track.constraints[static_cast<size_t>(ci)];
        ImGui::Checkbox("Enabled##constraint", &c.enabled);
        ImGui::SameLine();
        ImGui::Text("%s  %s", c.type.c_str(), animationJsonString(c.parameters).c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove##constraint")) {
            track.constraints.erase(track.constraints.begin() + ci);
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();

    // Edit selected keyframe(s).
    if (!selectedKeys_.empty()) {
        bool anyOnTrack = false;
        int kIndex = -1;
        for (const auto& [t, k] : selectedKeys_) {
            if (t == selectedTrack_) { anyOnTrack = true; kIndex = k; break; }
        }
        if (!anyOnTrack) {
            for (const auto& [t, k] : selectedKeys_) {
                if (t >= 0 && t < static_cast<int>(seq.tracks.size())) {
                    selectedTrack_ = t;
                    kIndex = k;
                    break;
                }
            }
        }
        if (selectedTrack_ >= 0 && selectedTrack_ < static_cast<int>(seq.tracks.size())) {
            AnimationTrack& t = seq.tracks[static_cast<size_t>(selectedTrack_)];
            if (kIndex >= 0 && kIndex < static_cast<int>(t.keyframes.size())) {
                AnimationKeyframe& key = t.keyframes[static_cast<size_t>(kIndex)];
                ImGui::SeparatorText("Selected Keyframe");
                ImGui::BeginDisabled(locked);
                double frame = key.timeSeconds * controller_->project().frameRate();
                if (inputDouble("Frame", frame, 0.25, 0.0, 1000000.0, "%.2f")) {
                    key.timeSeconds = std::max(0.0, frame / controller_->project().frameRate());
                }
                ImGui::Text("Time: %.5f s", key.timeSeconds);
                editAnimationValue("keyValue", key.value);
                int keyInterp = static_cast<int>(key.interpolation);
                const InterpolationMode allModes[] = {
                    InterpolationMode::Inherit, InterpolationMode::Constant, InterpolationMode::Linear,
                    InterpolationMode::Smoothstep, InterpolationMode::EaseIn, InterpolationMode::EaseOut,
                    InterpolationMode::EaseInOut, InterpolationMode::CubicBezier,
                    InterpolationMode::Hermite, InterpolationMode::CatmullRom};
                const int allCount = 10;
                if (keyInterp < 0 || keyInterp >= allCount) keyInterp = 0;
                if (ImGui::BeginCombo("Keyframe Interpolation", interpolationLabel(allModes[keyInterp]))) {
                    for (int i = 0; i < allCount; ++i) {
                        const bool sel = allModes[i] == key.interpolation;
                        if (ImGui::Selectable(interpolationLabel(allModes[i]), sel))
                            key.interpolation = allModes[i];
                        if (sel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                if (key.interpolation == InterpolationMode::CubicBezier) {
                    ImGui::DragFloat2("Bezier In Handle", &key.bezierIn.x, 0.01f, 0.01f, 0.99f);
                    ImGui::DragFloat2("Bezier Out Handle", &key.bezierOut.x, 0.01f, 0.01f, 0.99f);
                }
                if (key.interpolation == InterpolationMode::Hermite ||
                    key.interpolation == InterpolationMode::CatmullRom) {
                    ImGui::Checkbox("Custom Tangents", &key.useCustomTangents);
                    if (key.useCustomTangents) {
                        editAnimationValue("inTangent", key.inTangent);
                        editAnimationValue("outTangent", key.outTangent);
                    }
                }
                if (ImGui::Button("Delete Keyframe")) {
                    deleteSelectedKeyframes();
                }
                ImGui::EndDisabled();
            }
        }
    } else {
        ImGui::TextDisabled("Select keyframes in the timeline (Ctrl/Shift for multi-select).");
    }
}

void AnimationStudioWidget::renderModifiersSection(bool locked) {
    if (!ImGui::CollapsingHeader("Procedural Modifiers")) return;
    AnimationSequence& seq = controller_->project().activeSequence();
    if (seq.tracks.empty()) return;
    selectedTrack_ = std::clamp(selectedTrack_, 0, static_cast<int>(seq.tracks.size()) - 1);
    AnimationTrack& track = seq.tracks[static_cast<size_t>(selectedTrack_)];
    ImGui::Text("Modifiers on %s", track.propertyId.c_str());
    ImGui::BeginDisabled(locked);
    const char* modNames[] = {"Sinusoidal", "Oscillation", "Perlin Noise", "FBM",
                              "Circular", "Spring & Damping", "Smooth Random",
                              "Deterministic Random"};
    ImGui::Combo("Modifier Type", &selectedModifierType_, modNames, 8);
    ImGui::SameLine();
    if (ImGui::Button("Add Modifier")) {
        AnimationModifier m;
        m.type = static_cast<AnimationModifierType>(std::clamp(selectedModifierType_, 0, 7));
        m.seed = static_cast<uint32_t>(track.modifiers.size() * 7919 + 1);
        if (m.type == AnimationModifierType::Circular) {
            m.amplitude = glm::vec4(10.0f, 10.0f, 0.0f, 0.0f);
        }
        track.modifiers.push_back(m);
    }
    const char* blendNames[] = {"Add", "Multiply", "Replace"};
    for (int mi = 0; mi < static_cast<int>(track.modifiers.size()); ++mi) {
        ImGui::PushID(mi);
        AnimationModifier& m = track.modifiers[static_cast<size_t>(mi)];
        ImGui::Separator();
        ImGui::Checkbox("Enabled", &m.enabled);
        ImGui::SameLine();
        int type = static_cast<int>(m.type);
        if (ImGui::Combo("Type", &type, modNames, 8)) m.type = static_cast<AnimationModifierType>(type);
        ImGui::SameLine();
        int blend = static_cast<int>(m.blend);
        if (ImGui::Combo("Blend", &blend, blendNames, 3)) m.blend = static_cast<AnimationModifierBlend>(blend);
        ImGui::SameLine();
        if (ImGui::Button("Remove")) {
            track.modifiers.erase(track.modifiers.begin() + mi);
            ImGui::PopID();
            break;
        }
        ImGui::DragFloat4("Amplitude", &m.amplitude.x, 0.05f);
        ImGui::DragFloat4("Offset", &m.offset.x, 0.05f);
        ImGui::DragFloat("Frequency", &m.frequency, 0.01f, 0.0f, 1000.0f);
        ImGui::DragFloat("Phase", &m.phase, 0.01f);
        int seed = static_cast<int>(m.seed);
        if (ImGui::InputInt("Seed", &seed)) m.seed = static_cast<uint32_t>(std::max(0, seed));
        if (m.type == AnimationModifierType::Fbm || m.type == AnimationModifierType::PerlinNoise) {
            ImGui::SliderInt("Octaves", &m.octaves, 1, 8);
            ImGui::DragFloat("Lacunarity", &m.lacunarity, 0.05f, 1.0f, 8.0f);
            ImGui::DragFloat("Gain", &m.gain, 0.01f, 0.0f, 1.0f);
        }
        if (m.type == AnimationModifierType::SpringDamping)
            ImGui::DragFloat("Damping", &m.damping, 0.05f, 0.0f, 64.0f);
        ImGui::PopID();
    }
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderCameraSection(bool locked) {
    if (!ImGui::CollapsingHeader("Camera Animation & Presets")) return;
    AnimationSequence& seq = controller_->project().activeSequence();
    ImGui::BeginDisabled(locked);
    const char* presetNames[static_cast<int>(CameraPreset::Count)];
    for (int i = 0; i < static_cast<int>(CameraPreset::Count); ++i)
        presetNames[i] = cameraPresetName(static_cast<CameraPreset>(i));
    ImGui::Combo("Camera Preset", &selectedPreset_, presetNames,
                 static_cast<int>(CameraPreset::Count));
    if (ImGui::Button("Apply Preset (editable tracks)")) {
        glm::vec3 pos(0.0f);
        glm::quat orient(1.0f, 0.0f, 0.0f, 0.0f);
        controller_->animationCameraPose(pos, orient);
        CameraPresetFactory::apply(seq, static_cast<CameraPreset>(selectedPreset_), pos, orient,
                                   seq.durationSeconds, true);
        controller_->configureClockForActiveSequence();
        clearSelection();
        localStatus_ = std::string("Applied camera preset: ") + cameraPresetName(static_cast<CameraPreset>(selectedPreset_));
    }
    ImGui::SameLine();
    if (ImGui::Button("Key Position @ Frame")) {
        controller_->keyCurrentProperty("camera.position", controller_->clock().frame());
    }
    ImGui::SameLine();
    if (ImGui::Button("Key Rotation @ Frame")) {
        controller_->keyCurrentProperty("camera.rotation", controller_->clock().frame());
    }
    ImGui::SameLine();
    if (ImGui::Button("Key Target @ Frame")) {
        controller_->keyCurrentProperty("camera.target", controller_->clock().frame());
    }
    ImGui::SeparatorText("Camera Configuration");
    AnimationCameraConfig& c = seq.camera;
    ImGui::DragFloat3("Up Vector", &c.up.x, 0.05f, -10.0f, 10.0f);
    ImGui::DragFloat("Sensor Height (mm)", &c.sensorHeightMm, 0.1f, 1.0f, 100.0f);
    ImGui::DragFloat("Default Focal Length (mm)", &c.defaultFocalLengthMm, 0.5f, 4.0f, 400.0f);
    ImGui::DragFloat("Default FOV (deg)", &c.defaultFovDegrees, 0.5f, 5.0f, 170.0f);
    ImGui::Checkbox("Use Focal Length", &c.useFocalLength);
    ImGui::SameLine();
    ImGui::Checkbox("Look-At Target Active", &c.lookAtTargetActive);
    ImGui::Checkbox("Auto Orient Along Spline", &c.autoOrientAlongSpline);
    ImGui::SameLine();
    ImGui::Checkbox("Bank In Turns", &c.bankInTurns);
    ImGui::DragFloat("Bank Strength", &c.bankStrength, 0.02f, 0.0f, 2.0f);
    ImGui::Checkbox("Show Camera Path In Scene", &c.showPath);
    ImGui::TextDisabled("Camera properties use camera.position/rotation/target/focalLength/fov/roll/shake tracks.");
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderOverlaysSection(bool locked) {
    if (!ImGui::CollapsingHeader("2D Overlays (Image / Video / Text)", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationProject& project = controller_->project();
    AnimationSequence& seq = project.activeSequence();
    ImGui::BeginDisabled(locked);
    ImGui::TextDisabled("Composite layers rendered on top of every exported frame of this animation.");
    ImGui::TextDisabled("Coordinates are pixels from the LEFT and BOTTOM frame edges; opacity blends each layer over the scene.");

    auto uniqueId = [&](const char* prefix) {
        std::string candidate = prefix;
        int suffix = 1;
        auto exists = [&](const std::string& id) {
            for (const OverlayLayer& layer : seq.overlayLayers)
                if (layer.id == id) return true;
            return false;
        };
        if (!exists(candidate)) return candidate;
        for (;;) {
            candidate = std::string(prefix) + "-" + std::to_string(suffix++);
            if (!exists(candidate)) return candidate;
        }
    };

    if (ImGui::Button("Add Image Layer")) {
        OverlayLayer layer;
        layer.id = uniqueId("image");
        layer.name = "Image";
        layer.type = OverlayLayerType::Image;
        layer.imagePath = "assets/branding/logo.png";
        layer.x = 32.0f;
        layer.y = 32.0f;
        layer.width = 128.0f;
        layer.height = 128.0f;
        layer.opacity = 1.0f;
        seq.overlayLayers.push_back(std::move(layer));
        selectedOverlay_ = static_cast<int>(seq.overlayLayers.size()) - 1;
        localStatus_ = "Added image overlay layer";
        localStatusError_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Add Text Layer")) {
        OverlayLayer layer;
        layer.id = uniqueId("text");
        layer.name = "Text";
        layer.type = OverlayLayerType::Text;
        layer.text = "New text";
        layer.fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
        layer.fontSize = 32.0f;
        layer.lineHeight = 32.0f;
        layer.x = 32.0f;
        layer.y = 32.0f;
        layer.opacity = 1.0f;
        seq.overlayLayers.push_back(std::move(layer));
        selectedOverlay_ = static_cast<int>(seq.overlayLayers.size()) - 1;
        localStatus_ = "Added text overlay layer";
        localStatusError_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Add Video Layer")) {
        OverlayLayer layer;
        layer.id = uniqueId("video");
        layer.name = "Video";
        layer.type = OverlayLayerType::Video;
        layer.videoPath = "assets/branding/developed-by-banner.mp4";
        layer.videoLoop = true;
        layer.videoStartSeconds = 0.0f;
        layer.chromaKey = true;
        layer.chromaKeyColor = glm::vec3(0.0f, 1.0f, 0.0f);
        layer.chromaKeySimilarity = 0.60f;
        layer.chromaKeySmoothness = 0.20f;
        layer.x = 0.0f;
        layer.y = 0.0f;
        layer.width = 0.0f;
        layer.height = 480.0f;
        layer.opacity = 1.0f;
        seq.overlayLayers.push_back(std::move(layer));
        selectedOverlay_ = static_cast<int>(seq.overlayLayers.size()) - 1;
        localStatus_ = "Added video overlay layer (green-screen keyed)";
        localStatusError_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Branding Layers")) {
        seq.overlayLayers = OverlayLayer::brandingDefaults();
        selectedOverlay_ = 0;
        localStatus_ = "Restored default animated branding banner overlay";
        localStatusError_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Overlays")) {
        seq.overlayLayers.clear();
        selectedOverlay_ = 0;
        localStatus_ = "Cleared overlay layers for this animation";
        localStatusError_ = false;
    }

    if (seq.overlayLayers.empty()) {
        ImGui::TextDisabled("Sequence '%s' has no overlay layers.", seq.name.c_str());
        ImGui::EndDisabled();
        return;
    }
    selectedOverlay_ = std::clamp(selectedOverlay_, 0,
                                  static_cast<int>(seq.overlayLayers.size()) - 1);
    ImGui::SeparatorText("Overlay Layers");
    for (int i = 0; i < static_cast<int>(seq.overlayLayers.size()); ++i) {
        OverlayLayer& layer = seq.overlayLayers[static_cast<size_t>(i)];
        ImGui::PushID(i);
        if (ImGui::Checkbox("##enabled", &layer.enabled)) {}
        ImGui::SameLine();
        const char* typeName = layer.type == OverlayLayerType::Image ? "Image"
            : (layer.type == OverlayLayerType::Video ? "Video" : "Text");
        const std::string label = (layer.name.empty() ? layer.id : layer.name) +
            "  [" + typeName + "]  opacity " +
            std::to_string(static_cast<int>(layer.opacity * 100.0f + 0.5f)) + "%###overlay-row";
        if (ImGui::Selectable(label.c_str(), selectedOverlay_ == i))
            selectedOverlay_ = i;
        ImGui::PopID();
    }

    ImGui::SeparatorText("Selected Layer");
    int selected = selectedOverlay_;
    ImGui::PushID(selected);
    OverlayLayer& layer = seq.overlayLayers[static_cast<size_t>(selected)];
    inputString("Layer Name", layer.name, 128);
    int typeIndex = layer.type == OverlayLayerType::Image ? 0
        : (layer.type == OverlayLayerType::Video ? 2 : 1);
    const char* typeItems[] = {"Image", "Text", "Video"};
    if (ImGui::Combo("Layer Type", &typeIndex, typeItems, 3)) {
        layer.type = typeIndex == 0 ? OverlayLayerType::Image
            : (typeIndex == 2 ? OverlayLayerType::Video : OverlayLayerType::Text);
    }
    ImGui::Checkbox("Visible", &layer.enabled);
    ImGui::SameLine();
    if (ImGui::Button("Move Up") && selected > 0) {
        std::swap(seq.overlayLayers[static_cast<size_t>(selected)],
                  seq.overlayLayers[static_cast<size_t>(selected - 1)]);
        selectedOverlay_ = selected - 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Move Down") &&
        selected + 1 < static_cast<int>(seq.overlayLayers.size())) {
        std::swap(seq.overlayLayers[static_cast<size_t>(selected)],
                  seq.overlayLayers[static_cast<size_t>(selected + 1)]);
        selectedOverlay_ = selected + 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove Layer")) {
        seq.overlayLayers.erase(seq.overlayLayers.begin() + selected);
        selectedOverlay_ = std::max(0, selected - 1);
        ImGui::PopID();
        ImGui::EndDisabled();
        return;
    }
    ImGui::DragFloat("Opacity", &layer.opacity, 0.01f, 0.0f, 1.0f, "%.2f");
    ImGui::DragFloat("X (px from left)", &layer.x, 0.5f, -16384.0f, 16384.0f, "%.1f");
    ImGui::DragFloat("Y (px from bottom)", &layer.y, 0.5f, -16384.0f, 16384.0f, "%.1f");
    if (layer.type == OverlayLayerType::Image) {
        inputString("Image Path", layer.imagePath, 512);
        ImGui::DragFloat("Width (px, 0=auto)", &layer.width, 0.5f, 0.0f, 16384.0f, "%.1f");
        ImGui::DragFloat("Height (px, 0=auto)", &layer.height, 0.5f, 0.0f, 16384.0f, "%.1f");
        ImGui::TextDisabled("PNG/RGBA path, relative to the working directory (e.g. assets/branding/logo.png).");
    } else if (layer.type == OverlayLayerType::Video) {
        inputString("Video Path", layer.videoPath, 512);
        ImGui::Checkbox("Loop", &layer.videoLoop);
        ImGui::SameLine();
        ImGui::DragFloat("Start (s)", &layer.videoStartSeconds, 0.05f, 0.0f, 86400.0f, "%.2f");
        ImGui::DragFloat("Width (px, 0=auto)", &layer.width, 0.5f, 0.0f, 16384.0f, "%.1f");
        ImGui::DragFloat("Height (px, 0=auto)", &layer.height, 0.5f, 0.0f, 16384.0f, "%.1f");
        ImGui::TextDisabled("MP4 decoded with FFmpeg at sequence-local time (e.g. assets/branding/developed-by-banner.mp4).");
    } else {
        std::vector<char> textBuf(std::max<size_t>(256, layer.text.size() + 256), 0);
        std::memcpy(textBuf.data(), layer.text.data(),
                    std::min(layer.text.size(), textBuf.size() - 1));
        if (ImGui::InputTextMultiline("Text", textBuf.data(), textBuf.size(),
                                      ImVec2(-1.0f, 72.0f))) {
            layer.text = textBuf.data();
        }
        inputString("Font Path", layer.fontPath, 512);
        ImGui::DragFloat("Font Size (px)", &layer.fontSize, 0.5f, 1.0f, 512.0f, "%.1f");
        ImGui::DragFloat("Line Height (px)", &layer.lineHeight, 0.5f, 1.0f, 512.0f, "%.1f");
        float color[4] = {layer.color.x, layer.color.y, layer.color.z, layer.color.w};
        if (ImGui::ColorEdit4("Color", color)) {
            layer.color = glm::vec4(color[0], color[1], color[2], color[3]);
        }
        ImGui::Checkbox("Drop Shadow", &layer.shadow);
        ImGui::TextDisabled("Multiline text uses \n between lines; line height sets each line's pixel box.");
    }
    if (layer.type != OverlayLayerType::Text) {
        ImGui::SeparatorText("Chroma Key");
        ImGui::Checkbox("Remove Key Colour", &layer.chromaKey);
        if (layer.chromaKey) {
            float keyColor[3] = {layer.chromaKeyColor.x, layer.chromaKeyColor.y, layer.chromaKeyColor.z};
            if (ImGui::ColorEdit3("Key Colour", keyColor)) {
                layer.chromaKeyColor = glm::vec3(keyColor[0], keyColor[1], keyColor[2]);
            }
            ImGui::DragFloat("Key Similarity", &layer.chromaKeySimilarity, 0.01f, 0.0f, 1.0f, "%.2f");
            ImGui::DragFloat("Key Smoothness", &layer.chromaKeySmoothness, 0.01f, 0.0f, 1.0f, "%.2f");
            ImGui::TextDisabled("Keyed pixels become transparent with spill suppression, so final exports ignore the green.");
        }
    }
    ImGui::PopID();
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderAudioSection(bool locked) {
    if (!ImGui::CollapsingHeader("Audio Timeline")) return;
    AnimationProject& project = controller_->project();
    ImGui::Text("FFmpeg: %s", controller_->ffmpegAvailable() ? "available (decode + AAC)" : "unavailable (MP4/audio import disabled)");
    ImGui::BeginDisabled(locked);
    inputString("Audio File Path", audioPath_);
    ImGui::SameLine();
    if (ImGui::Button("Import Audio") && !audioPath_.empty()) {
        std::string err;
        if (controller_->importAudioFile(audioPath_, &err)) {
            localStatus_ = "Imported audio " + audioPath_;
            localStatusError_ = false;
        } else {
            localStatus_ = "Audio import failed: " + err;
            localStatusError_ = true;
        }
    }
    if (project.audioTracks.empty()) {
        ImGui::TextDisabled("No audio tracks yet.");
        if (ImGui::Button("Add Empty Audio Track")) project.audioTracks.emplace_back();
    }
    for (int ti = 0; ti < static_cast<int>(project.audioTracks.size()); ++ti) {
        ImGui::PushID(ti);
        AudioTrack& track = project.audioTracks[static_cast<size_t>(ti)];
        ImGui::SeparatorText("Audio Track");
        inputString("Track Name", track.name, 128);
        ImGui::Checkbox("Muted", &track.muted);
        ImGui::SameLine();
        ImGui::DragFloat("Track Gain", &track.gain, 0.01f, 0.0f, 4.0f);
        ImGui::SameLine();
        if (ImGui::Button("Remove Track")) {
            project.audioTracks.erase(project.audioTracks.begin() + ti);
            ImGui::PopID();
            break;
        }
        for (int ci = 0; ci < static_cast<int>(track.clips.size()); ++ci) {
            ImGui::PushID(ci);
            AudioClip& clip = track.clips[static_cast<size_t>(ci)];
            ImGui::Separator();
            ImGui::Text("%s  (%.3f s source)", clip.name.c_str(), clip.duration);
            double start = clip.startTime;
            if (ImGui::DragScalar("Start Time (s)", ImGuiDataType_Double, &start, 0.01f, nullptr, nullptr, "%.3f"))
                clip.startTime = std::max(0.0, start);
            double trimStart = clip.trimStart;
            if (ImGui::DragScalar("Trim Start (s)", ImGuiDataType_Double, &trimStart, 0.01f, nullptr, nullptr, "%.3f"))
                clip.trimStart = std::clamp(trimStart, 0.0, std::max(0.0, clip.effectiveTrimEnd()));
            double trimEnd = clip.trimEnd;
            if (ImGui::DragScalar("Trim End (s)", ImGuiDataType_Double, &trimEnd, 0.01f, nullptr, nullptr, "%.3f"))
                clip.trimEnd = std::clamp(trimEnd, clip.trimStart, std::max(clip.trimStart, clip.duration));
            ImGui::DragFloat("Volume", &clip.volume, 0.01f, 0.0f, 4.0f);
            ImGui::DragFloat("Fade In (s)", &clip.fadeIn, 0.01f, 0.0f, 60.0f);
            ImGui::DragFloat("Fade Out (s)", &clip.fadeOut, 0.01f, 0.0f, 60.0f);
            if (ImGui::Button("Remove Clip")) {
                track.clips.erase(track.clips.begin() + ci);
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderExportSection(bool locked) {
    if (!ImGui::CollapsingHeader("Export Settings", ImGuiTreeNodeFlags_DefaultOpen)) return;
    AnimationSequence& seq = controller_->project().activeSequence();
    RenderSettings& rs = seq.renderSettings;
    ImGui::BeginDisabled(locked);

    int mode = static_cast<int>(rs.outputMode);
    const char* modeNames[] = {"Image Sequence", "MP4 Video"};
    if (ImGui::Combo("Export Mode", &mode, modeNames, 2))
        rs.outputMode = static_cast<OutputMode>(mode);
    if (rs.outputMode == OutputMode::ImageSequence) {
        int fmt = static_cast<int>(rs.imageFormat);
        const char* fmtNames[] = {"PNG (sRGB 8-bit)", "EXR (linear half-float)"};
        if (ImGui::Combo("Image Format", &fmt, fmtNames, 2))
            rs.imageFormat = static_cast<ImageFormat>(fmt);
    } else {
        if (!controller_->ffmpegAvailable()) {
            ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1),
                "FFmpeg is unavailable in this build: MP4 encoding is unavailable. Use Image Sequence export.");
        }
        int codec = static_cast<int>(rs.videoCodec);
        const char* codecNames[] = {"H.264", "H.265 / HEVC"};
        if (ImGui::Combo("Video Codec", &codec, codecNames, 2))
            rs.videoCodec = static_cast<VideoCodec>(codec);
        ImGui::Checkbox("Streaming Encode (low disk)", &rs.streamingEncode);
        ImGui::SameLine();
        ImGui::Checkbox("Keep Image Sequence (two-stage)", &rs.keepImageSequence);
        ImGui::DragInt("CRF Quality (0=bitrate mode uses bitrate)", &rs.crf, 0.2f, 0, 51);
        ImGui::DragInt("Bitrate (kbps, 0 = CRF quality)", &rs.bitrateKbps, 50, 0, 200000);
        inputString("x264/x265 Preset", rs.preset, 64);
        ImGui::Checkbox("Encode Audio (AAC)", &rs.audioEnabled);
        ImGui::SameLine();
        ImGui::DragInt("Audio Bitrate (kbps)", &rs.audioBitrateKbps, 4, 32, 512);
    }

    ImGui::SeparatorText("Resolution & Frame Rate");
    struct ResPreset { const char* name; uint32_t w, h; };
    const ResPreset presets[] = {
        {"1280 x 720 (720p)", 1280, 720},
        {"1920 x 1080 (1080p)", 1920, 1080},
        {"2560 x 1440 (1440p)", 2560, 1440},
        {"3840 x 2160 (4K)", 3840, 2160},
        {"Custom", 0, 0}};
    int resIdx = 4;
    for (int i = 0; i < 4; ++i)
        if (rs.width == presets[i].w && rs.height == presets[i].h) resIdx = i;
    static const char* resNames[5] = {"1280 x 720 (720p)", "1920 x 1080 (1080p)",
        "2560 x 1440 (1440p)", "3840 x 2160 (4K)", "Custom"};
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::BeginCombo("Resolution", resNames[resIdx])) {
        for (int i = 0; i < 5; ++i) {
            if (ImGui::Selectable(resNames[i], i == resIdx)) {
                if (i < 4) { rs.width = presets[i].w; rs.height = presets[i].h; }
            }
        }
        ImGui::EndCombo();
    }
    int w = static_cast<int>(rs.width), h = static_cast<int>(rs.height);
    if (ImGui::DragInt("Output Width", &w, 1.0f, 16, 8192)) rs.width = static_cast<uint32_t>(std::clamp(w, 16, 8192));
    if (ImGui::DragInt("Output Height", &h, 1.0f, 16, 8192)) rs.height = static_cast<uint32_t>(std::clamp(h, 16, 8192));
    ImGui::TextDisabled("Frame rate: %lld/%lld (project-wide, default 30 FPS)",
        static_cast<long long>(controller_->project().frameRateNumerator),
        static_cast<long long>(controller_->project().frameRateDenominator));

    ImGui::SeparatorText("Quality");
    int quality = static_cast<int>(rs.qualityPreset);
    const char* qualityNames[] = {"Preview", "Standard", "High Quality", "Ultra", "Custom"};
    if (ImGui::Combo("Quality Preset", &quality, qualityNames, 5))
        rs.qualityPreset = static_cast<RenderQualityPreset>(quality);
    int debugPass = rs.debugPass;
    struct DebugItem { const char* name; int mode; };
    static const DebugItem debugItems[] = {
        {"Beauty (final composite)", 0},
        {"Shading Normals", 1},
        {"Geometric Normals", 2},
        {"Albedo", 4},
        {"Ambient Occlusion", 8},
        {"Material / Brush Index", 10},
        {"Shadow", 14},
        {"Scene Depth", 30},
        {"Octree SDF Raymarch", 50},
        {"SDF Normals", 101},
    };
    const char* debugLabel = "Beauty (final composite)";
    for (const auto& d : debugItems)
        if (d.mode == debugPass) debugLabel = d.name;
    if (ImGui::BeginCombo("Output Debug Pass", debugLabel)) {
        for (const auto& d : debugItems) {
            if (ImGui::Selectable(d.name, d.mode == debugPass)) rs.debugPass = d.mode;
        }
        ImGui::EndCombo();
    }
    if (rs.debugPass != 0)
        ImGui::TextDisabled("Debug passes use the existing shader debug views; Beauty is the default.");
    if (rs.qualityPreset == RenderQualityPreset::Custom) {
        ImGui::SeparatorText("Custom Quality Overrides (existing renderer settings)");
        ImGui::DragInt("Raycast Pixel Size (-1 = scene)", &rs.overrideRaycastPixelSize, 0.1f, -1, 8);
        ImGui::DragInt("SDF Max Steps (-1 = scene)", &rs.overrideSdfMaxSteps, 1, -1, 256);
        ImGui::DragInt("SDF Smoke Samples (-1 = scene)", &rs.overrideSdfSmokeSamples, 0.2f, -1, 12);
        ImGui::DragInt("Shadow Max Steps (-1 = scene)", &rs.overrideShadowMaxSteps, 1, -1, 256);
        ImGui::DragInt("Vegetation Scale % (-1 = scene)", &rs.overrideVegetationRenderScalePercent, 1, -1, 100);
        ImGui::DragInt("Cloud Raymarch Steps (-1 = scene)", &rs.overrideCloudRaymarchSteps, 1, -1, 32);
        ImGui::DragInt("Cloud Light Steps (-1 = scene)", &rs.overrideCloudLightSteps, 1, -1, 8);
        ImGui::DragInt("Reflections (-1/0/1)", &rs.overrideReflections, 0.1f, -1, 1);
        ImGui::DragInt("Refractions (-1/0/1)", &rs.overrideRefractions, 0.1f, -1, 1);
        ImGui::DragInt("Shadows (-1/0/1)", &rs.overrideShadows, 0.1f, -1, 1);
        ImGui::DragInt("Clouds (-1/0/1)", &rs.overrideClouds, 0.1f, -1, 1);
        ImGui::DragInt("Vegetation (-1/0/1)", &rs.overrideVegetation, 0.1f, -1, 1);
        ImGui::DragInt("Ray Marching (-1/0/1)", &rs.overrideRayMarching, 0.1f, -1, 1);
    }

    ImGui::SeparatorText("Temporal Sampling & Motion Blur");
    ImGui::Checkbox("Motion Blur / Temporal Supersampling", &rs.motionBlur);
    int samples = std::clamp(rs.temporalSamples, 1, 16);
    const char* sampleNames[] = {"1", "2", "4", "8", "16"};
    const int sampleValues[] = {1, 2, 4, 8, 16};
    int sampleIdx = 0;
    for (int i = 0; i < 5; ++i) if (sampleValues[i] == samples) sampleIdx = i;
    if (ImGui::Combo("Temporal Samples / Frame", &sampleIdx, sampleNames, 5))
        rs.temporalSamples = sampleValues[sampleIdx];
    ImGui::SliderFloat("Shutter Angle (deg)", &rs.shutterAngleDeg, 0.0f, 360.0f, "%.1f");
    if (!rs.motionBlur)
        ImGui::TextDisabled("Motion blur is disabled by default; samples are active when enabled.");

    ImGui::SeparatorText("Frame Range & Output Paths");
    ImGui::Checkbox("Render Full Range", &rs.frameRangeAll);
    if (!rs.frameRangeAll) {
        ImGui::DragInt("Start Frame", &rs.frameStart, 1, 0, 1000000);
        ImGui::DragInt("End Frame (-1 = last)", &rs.frameEnd, 1, -1, 1000000);
    } else {
        rs.frameStart = -1;
        rs.frameEnd = -1;
    }
    inputString("Output Directory", rs.outputDirectory);
    if (rs.outputMode == OutputMode::Mp4) inputString("Video Filename", rs.videoPath);
    inputString("Manifest Filename", rs.manifestPath);
    ImGui::DragInt("Encoder Queue Capacity", &rs.encoderQueueCapacity, 1, 1, 16);
    ImGui::DragInt("Readback Ring Size (1-3)", &rs.readbackRingSize, 0.1f, 1, 3);
    ImGui::Checkbox("Resume / Reuse Completed Frames", &rs.resume);
    ImGui::SameLine();
    ImGui::Checkbox("Overwrite Existing", &rs.overwriteExisting);
    ImGui::Checkbox("Deterministic Frame Cache (manifest reuse)", &rs.cacheEnabled);
    ImGui::TextDisabled("Color: PNG = sRGB; MP4 = BT.709 YUV420p; EXR = linear half-float.");
    ImGui::EndDisabled();
}

void AnimationStudioWidget::renderRenderSection() {
    if (!ImGui::CollapsingHeader("Render Progress & Diagnostics", ImGuiTreeNodeFlags_DefaultOpen)) return;
    if (!controller_->ffmpegAvailable()) {
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f),
            "MP4 encoding unavailable (FFmpeg not compiled in). Image sequence export still works.");
    }
    const auto d = controller_->diagnostics();
    ImGui::BeginDisabled(d.renderActive || d.mp4Encoding || d.offlineSessionActive);
    if (ImGui::Button("Start Offline Render")) {
        if (!controller_->startRender()) {
            localStatus_ = controller_->lastErrorMessage().empty()
                ? "Failed to start render" : controller_->lastErrorMessage();
            localStatusError_ = true;
        } else {
            localStatus_ = "Offline render started";
            localStatusError_ = false;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Render Active Sequence MP4##progress")) {
        if (!controller_->startRenderSequence(
                controller_->project().activeSequenceIndex, true)) {
            localStatus_ = controller_->lastErrorMessage().empty()
                ? "Failed to start sequence render" : controller_->lastErrorMessage();
            localStatusError_ = true;
        } else {
            localStatus_ = "Active sequence MP4 render started";
            localStatusError_ = false;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Render All Sequences MP4##progress")) {
        if (!controller_->startRenderAllSequences(true)) {
            localStatus_ = controller_->lastErrorMessage().empty()
                ? "Failed to start sequence batch render" : controller_->lastErrorMessage();
            localStatusError_ = true;
        } else {
            localStatus_ = "All sequences MP4 render queued";
            localStatusError_ = false;
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!(d.renderActive || d.mp4Encoding || d.offlineSessionActive));
    if (ImGui::Button("Cancel Render / Encode")) controller_->cancelRender();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(d.renderActive || d.mp4Encoding || d.offlineSessionActive);
    if (ImGui::Button("Encode Completed Image Sequence to MP4")) {
        if (!controller_->startEncodeCompletedSequence()) {
            localStatus_ = controller_->lastErrorMessage().empty()
                ? "Cannot encode sequence" : controller_->lastErrorMessage();
            localStatusError_ = true;
        } else {
            localStatus_ = "MP4 encoding started";
            localStatusError_ = false;
        }
    }
    ImGui::EndDisabled();

    const AnimationExportResumeInfo resume = controller_->exportResumeInfo();
    if (resume.detected &&
        (resume.recoverable || resume.identityMismatch || resume.manifestCorrupt)) {
        ImGui::SeparatorText("Interrupted Export");
        if (resume.recoverable) {
            const float resumeProgress = resume.totalFrames > 0
                ? static_cast<float>(resume.completedFrames) / resume.totalFrames : 0.0f;
            ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.5f, 1.0f),
                "Recoverable export detected: %s / %s",
                resume.animationName.c_str(),
                resume.sequenceName.empty() ? "(combined timeline)" : resume.sequenceName.c_str());
            char overlay[96];
            std::snprintf(overlay, sizeof(overlay), "%d / %d frames valid",
                          resume.completedFrames, resume.totalFrames);
            ImGui::ProgressBar(resumeProgress, ImVec2(-1.0f, 0.0f), overlay);
            ImGui::Text("Completed: %d  Remaining: %d%s%d",
                        resume.completedFrames, resume.remainingFrames,
                        resume.firstMissingFrame >= 0 ? "  First missing: " : "",
                        resume.firstMissingFrame >= 0 ? resume.firstMissingFrame : 0);
            if (resume.invalidFrameCount > 0)
                ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f),
                    "Invalid/missing frame files detected: %d (will be re-rendered)",
                    resume.invalidFrameCount);
            ImGui::Text("Previous export: %ux%u @ %lld/%lld FPS  format=%s  mode=%s",
                        resume.width, resume.height,
                        static_cast<long long>(resume.frameRateNumerator),
                        static_cast<long long>(resume.frameRateDenominator),
                        resume.outputFormat.c_str(), resume.outputMode.c_str());
            ImGui::Text("Quality: %s  temporal samples=%d  motion blur=%s  shutter=%.1f deg",
                        resume.qualityPreset.c_str(), resume.temporalSamples,
                        resume.motionBlur ? "on" : "off", resume.shutterAngleDeg);
            ImGui::Text("Frame range: %d..%d  Next stage: %s",
                        resume.startFrame, resume.endFrame,
                        resume.stage == AnimationExportStage::EncodeMp4
                            ? "Encode MP4 (no re-render)" : "Render remaining frames");
            ImGui::TextDisabled("Output: %s", resume.outputDirectory.c_str());
            ImGui::TextDisabled("Manifest: %s", resume.manifestPath.c_str());
            if (!resume.videoPath.empty())
                ImGui::TextDisabled("Video: %s", resume.videoPath.c_str());
            ImGui::TextDisabled("%s", resume.statusText.c_str());
            ImGui::BeginDisabled(d.renderActive || d.mp4Encoding || d.offlineSessionActive);
            if (ImGui::Button("Resume Export##interrupted")) {
                std::string err;
                if (!controller_->startResumeExport(&err)) {
                    localStatus_ = err.empty() ? "Failed to resume export" : err;
                    localStatusError_ = true;
                } else {
                    localStatus_ = "Resumed interrupted export";
                    localStatusError_ = false;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Restart Export##interrupted")) {
                openRestartConfirm_ = true;
            }
            ImGui::EndDisabled();
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.25f, 1.0f),
                "%s", resume.identityMismatch
                    ? "Previous export does not match the current animation/render settings"
                    : "Previous export manifest is unreadable");
            if (!resume.mismatchReason.empty())
                ImGui::TextWrapped("Mismatch: %s", resume.mismatchReason.c_str());
            if (!resume.statusText.empty())
                ImGui::TextWrapped("%s", resume.statusText.c_str());
            if (resume.detected) {
                ImGui::Text("Previous: %s / %s  %ux%u  %d/%d frames",
                            resume.animationName.c_str(),
                            resume.sequenceName.empty() ? "(combined timeline)" : resume.sequenceName.c_str(),
                            resume.width, resume.height,
                            resume.completedFrames, resume.totalFrames);
                ImGui::TextDisabled("Output: %s", resume.outputDirectory.c_str());
            }
            ImGui::BeginDisabled(d.renderActive || d.mp4Encoding || d.offlineSessionActive);
            if (ImGui::Button("Restart Export (Fresh)##mismatch")) {
                openRestartConfirm_ = true;
            }
            ImGui::EndDisabled();
        }
        if (openRestartConfirm_) {
            ImGui::OpenPopup("Confirm Restart Export##dialog");
            openRestartConfirm_ = false;
        }
        if (ImGui::BeginPopupModal("Confirm Restart Export##dialog", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("Discard the previous export progress and render from frame 0?");
            ImGui::TextDisabled("Completed frame images, manifest and partial video for this export will be removed.");
            ImGui::BeginDisabled(d.renderActive || d.mp4Encoding || d.offlineSessionActive);
            if (ImGui::Button("Confirm Restart##dialog")) {
                std::string err;
                if (!controller_->startRestartExport(&err)) {
                    localStatus_ = err.empty() ? "Failed to restart export" : err;
                    localStatusError_ = true;
                } else {
                    localStatus_ = "Restarted export from the beginning";
                    localStatusError_ = false;
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel##dialog")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    float progress = 0.0f;
    if (d.mp4Encoding && d.mp4Total > 0) progress = static_cast<float>(d.mp4Progress) / d.mp4Total;
    else if (d.totalFrames > 0) {
        const double done = static_cast<double>(std::max(d.encodedFrames, d.submittedFrames) + d.skippedFrames);
        progress = static_cast<float>(std::clamp(done / d.totalFrames, 0.0, 1.0));
    }
    ImGui::ProgressBar(progress, ImVec2(-1.0f, 0.0f),
                       d.mp4Encoding ? "Encoding MP4..." : (d.renderActive ? "Rendering..." : "Idle"));
    if (!d.errorMessage.empty())
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "Error: %s", d.errorMessage.c_str());
    ImGui::Text("Current frame: %d / total: %d  (range %d..%d)",
                d.currentFrame, d.totalFrames, d.exportStartFrame, d.exportEndFrame);
    ImGui::Text("Output: %ux%u @ %lld/%lld FPS  samples=%d  temporal=%s",
                d.width, d.height,
                static_cast<long long>(d.frameRateNumerator),
                static_cast<long long>(d.frameRateDenominator),
                d.temporalSamples, d.temporalSamples > 1 ? "on" : "off");
    ImGui::Text("Frames: submitted=%llu encoded=%llu skipped=%llu failed=%llu manifestComplete=%llu",
                static_cast<unsigned long long>(d.submittedFrames),
                static_cast<unsigned long long>(d.encodedFrames),
                static_cast<unsigned long long>(d.skippedFrames),
                static_cast<unsigned long long>(d.failedFrames),
                static_cast<unsigned long long>(d.manifestCompletedFrames));
    ImGui::Text("Queue: %u/%u  Ring: %u/%u  Last render=%.2f ms  readback=%.2f ms  encode=%.2f ms",
                d.queueOccupancy, d.queueCapacity, d.ringOccupancy, d.ringSize,
                d.lastRenderSeconds * 1000.0, d.lastReadbackSeconds * 1000.0,
                d.lastEncodeSeconds * 1000.0);
    ImGui::Text("Elapsed: %.2f s  ETA: %.2f s  FFmpeg: %s",
                d.elapsedSeconds, d.estimatedRemainingSeconds,
                d.ffmpegAvailable ? "available" : "unavailable");
    if (d.mp4Encoding)
        ImGui::Text("MP4 encode: %d / %d", d.mp4Progress, d.mp4Total);
    if (!d.outputDirectory.empty()) {
        ImGui::TextDisabled("Output dir: %s", d.outputDirectory.c_str());
        ImGui::TextDisabled("Manifest: %s", d.manifestPath.c_str());
        if (!d.videoPath.empty()) ImGui::TextDisabled("Video: %s", d.videoPath.c_str());
    }
    ImGui::TextDisabled("Status: %s", d.statusMessage.c_str());
    ImGui::TextDisabled("Diagnostics: offline session=%s preview=%s playing=%s",
        d.offlineSessionActive ? "active" : "off",
        d.previewEnabled ? "on" : "off",
        d.playing ? "yes" : "no");
}

void AnimationStudioWidget::renderCameraPathOverlay() {
    if (!controller_) return;
    const AnimationProject& project = controller_->project();
    const AnimationSequence& seq = project.activeSequence();
    if (!seq.camera.showPath) return;
    const AnimationTrack* posTrack = seq.findTrack("camera.position");
    if (!posTrack || posTrack->keyframes.size() < 2) return;
    glm::mat4 viewProj(1.0f);
    if (!controller_->animationCameraViewProjection(viewProj)) return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x < 1.0f || display.y < 1.0f) return;
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    const int samples = 64;
    glm::vec2 prev{0.0f};
    bool havePrev = false;
    for (int i = 0; i <= samples; ++i) {
        const double t = seq.durationSeconds * static_cast<double>(i) / samples;
        AnimationValue v;
        if (!posTrack->evaluate(t, v)) continue;
        const glm::vec3 p = v.vec3();
        const glm::vec4 clip = viewProj * glm::vec4(p, 1.0f);
        if (clip.w <= 1e-5f) { havePrev = false; continue; }
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (ndc.z < -1.0f || ndc.z > 1.0f) { havePrev = false; continue; }
        const glm::vec2 sp((ndc.x * 0.5f + 0.5f) * display.x,
                           (ndc.y * 0.5f + 0.5f) * display.y);
        if (havePrev)
            fg->AddLine(ImVec2(prev.x, prev.y), ImVec2(sp.x, sp.y),
                        IM_COL32(255, 190, 60, 210), 2.0f);
        fg->AddCircleFilled(ImVec2(sp.x, sp.y), (i == 0 || i == samples) ? 4.0f : 2.0f,
                            IM_COL32(255, 190, 60, 230));
        prev = sp;
        havePrev = true;
    }
}
