#include "TestSceneWidget.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include <imgui.h>

#include "components/ColumnLayout.hpp"
#include "components/ColumnSection.hpp"
#include "components/WindowGuard.hpp"

TestSceneWidget::TestSceneWidget(ShapeCallback onShapeSelected,
                                 TextConfigCallback onTextConfigChanged)
    : Widget("Test Scene", u8"\uf1b2"),
      onShapeSelected_(std::move(onShapeSelected)),
      onTextConfigChanged_(std::move(onTextConfigChanged)) {
    isOpen = false;
    setTextConfig(textConfig_);
}

void TestSceneWidget::setTextConfig(const TestTextConfig& config) {
    const bool fontChanged = config.fontPath != textConfig_.fontPath;
    textConfig_ = config;
    std::snprintf(characterBuffer_, sizeof(characterBuffer_), "%s",
                  textConfig_.character.c_str());
    std::snprintf(fontPathBuffer_, sizeof(fontPathBuffer_), "%s",
                  textConfig_.fontPath.c_str());
    // Rebuild the font combo only when the path changed, so character edits do
    // not rescan assets/fonts/.
    if (fontChanged) fontsLoaded_ = false;
}

void TestSceneWidget::refreshFontList() {
    if (fontsLoaded_) return;
    fontsLoaded_ = true;
    fonts_.clear();

    const auto scan = [this](const std::filesystem::path& dir,
                             const std::string& prefix) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) return;
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end;
             it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string ext = it->path().extension().string();
            if (ext != ".ttf" && ext != ".otf" && ext != ".ttc") continue;
            const std::string path = prefix + it->path().filename().string();
            if (std::find(fonts_.begin(), fonts_.end(), path) == fonts_.end())
                fonts_.push_back(path);
        }
    };
    // The app runs from bin/, but keep the repo-root fallback for tools that
    // launch it elsewhere.
    scan("assets/fonts", "assets/fonts/");
    scan("../assets/fonts", "../assets/fonts/");
    if (fonts_.empty())
        fonts_.push_back("assets/fonts/Rajdhani-Medium.ttf");
    std::sort(fonts_.begin(), fonts_.end());
    if (std::find(fonts_.begin(), fonts_.end(), textConfig_.fontPath) == fonts_.end())
        fonts_.insert(fonts_.begin(), textConfig_.fontPath);

    fontLabels_.clear();
    fontLabels_.reserve(fonts_.size());
    for (const std::string& font : fonts_) fontLabels_.push_back(font.c_str());
}

void TestSceneWidget::render() {
    // Exclusive to TestScene tabs: the widget is neither drawn nor accessible
    // while another loader kind is active.
    if (!sceneActive_) return;

    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;

    ImGuiComponents::FieldLabel("Shape", "Single test shape placed at the origin");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    int index = static_cast<int>(selected_);
    if (ImGui::Combo("##TestShape", &index, kTestShapeNames,
                     static_cast<int>(TestShape::Count))) {
        selected_ = static_cast<TestShape>(index);
        if (onShapeSelected_) onShapeSelected_(selected_);
    }
    ImGui::TextDisabled("Rebuilds the active tab with only this shape.");

    if (selected_ != TestShape::Text) return;

    ImGui::Separator();
    ImGui::Text("Text glyph");
    ImGuiComponents::TooltipOnHover(
        "One extruded glyph generated from the engine's font-to-SDF path.\n"
        "The glyph is stamped as its own SDF volume with an exact AABB.");

    if (!ImGui::IsAnyItemActive()) {
        std::snprintf(characterBuffer_, sizeof(characterBuffer_), "%s",
                      textConfig_.character.c_str());
        std::snprintf(fontPathBuffer_, sizeof(fontPathBuffer_), "%s",
                      textConfig_.fontPath.c_str());
    }

    refreshFontList();
    bool changed = false;
    bool immediateChanged = false;

    ImGuiComponents::FieldLabel("Character", "Single UTF-8 character/glyph. The first shaped glyph is used.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::InputText("##TextCharacter", characterBuffer_,
                         sizeof(characterBuffer_))) {
        textConfig_.character = characterBuffer_;
        changed = true;
        immediateChanged = true; // one glyph: update while typing
    }

    ImGuiComponents::FieldLabel("Font", "TTF/OTF font file discovered under assets/fonts/.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    int fontIndex = -1;
    for (size_t i = 0; i < fonts_.size(); ++i) {
        if (fonts_[i] == textConfig_.fontPath) {
            fontIndex = static_cast<int>(i);
            break;
        }
    }
    if (ImGui::Combo("##TextFont", &fontIndex, fontLabels_.data(),
                     static_cast<int>(fontLabels_.size())) && fontIndex >= 0) {
        textConfig_.fontPath = fonts_[static_cast<size_t>(fontIndex)];
        changed = true;
        immediateChanged = true;
    }
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::InputText("##TextFontPath", fontPathBuffer_,
                         sizeof(fontPathBuffer_))) {
        textConfig_.fontPath = fontPathBuffer_;
        changed = true;
    }
    ImGuiComponents::TooltipOnHover("Custom font path (relative to bin/ or absolute).");

    changed |= ImGuiComponents::SliderFloatField("Height (m)", &textConfig_.heightMeters,
        0.1f, 512.0f, "%.2f",
        "Actual glyph bounding-box height in metres.");
    changed |= ImGuiComponents::SliderFloatField("Width (m, 0 = auto)", &textConfig_.widthMeters,
        0.0f, 512.0f, "%.2f",
        "Actual glyph bounding-box width in metres. 0 keeps the font's natural\n"
        "aspect ratio (uniform scale).");
    changed |= ImGuiComponents::SliderFloatField("Extrusion depth (m)", &textConfig_.depthMeters,
        0.1f, 256.0f, "%.2f",
        "Full front-to-back extrusion along local Z, in metres.");

    if (changed) textPending_ = true;
    if (textPending_ && (immediateChanged || !ImGui::IsAnyItemActive()) &&
        onTextConfigChanged_) {
        onTextConfigChanged_(textConfig_);
        textPending_ = false;
    }
}
