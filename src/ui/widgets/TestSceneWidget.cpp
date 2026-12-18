#include "src/ui/widgets/TestSceneWidget.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "src/render/gpu/resources/procedural/ProceduralMaterialGenerator.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"

#include <imgui.h>

#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/PaginatedTexturePicker.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

namespace {

constexpr float kMaterialPickerMaxWidth = 1024.0f;
constexpr float kMaterialPickerMinWidth = 320.0f;
constexpr float kMaterialThumb = 56.0f;
constexpr int kMaterialPickerRows = 4;
constexpr size_t kMaterialTileCount =
    static_cast<size_t>(kProceduralTextureBaseCount) * 2u;

size_t materialTileForBrush(int brush) {
    const int clamped = std::clamp(brushBaseIndex(brush), 0,
                                   static_cast<int>(kProceduralTextureBaseCount) - 1);
    return static_cast<size_t>(clamped) * 2u +
           (isProceduralBrush(brush) ? 1u : 0u);
}

int materialBrushForTile(size_t tile) {
    const int base = static_cast<int>(tile / 2u);
    return (tile % 2u) != 0 ? makeProceduralBrush(base) : base;
}

}  // namespace

TestSceneWidget::TestSceneWidget(ShapeCallback onShapeSelected,
                                 TextConfigCallback onTextConfigChanged,
                                 MaterialBrushCallback onMaterialBrushesChanged,
                                 ProceduralMaterialGenerator* proceduralMaterials,
                                 TextureArrayManager* textures)
    : Widget("Test Object Selector", WidgetCategory::Scene, u8"\uf1b2"),
      onShapeSelected_(std::move(onShapeSelected)),
      onTextConfigChanged_(std::move(onTextConfigChanged)),
      onMaterialBrushesChanged_(std::move(onMaterialBrushesChanged)),
      proceduralMaterials_(proceduralMaterials),
      textures_(textures) {
    open_ = false;
    setTextConfig(textConfig_);
}

int TestSceneWidget::currentBrushForRole(int role) const {
    if (role >= 0 && role < 2 &&
        materialBrushes_[static_cast<size_t>(role)] != kNoTestMaterialOverride) {
        return materialBrushes_[static_cast<size_t>(role)];
    }
    return testShapeMaterialRole(selected_, role).defaultBrush;
}

void TestSceneWidget::drawMaterialPickers() {
    const int roles = testShapeMaterialRoleCount(selected_);
    if (roles == 0) {
        ImGuiComponents::FieldLabel("Main texture",
            "This shape uses a video material; no texture-array material picker applies.");
        return;
    }
    if (proceduralMaterials_ && proceduralMaterials_->ready())
        proceduralMaterials_->requestThumbnails();

    for (int role = 0; role < roles && role < 2; ++role) {
        const TestShapeMaterialRole desc = testShapeMaterialRole(selected_, role);
        const int currentBrush = currentBrushForRole(role);
        const int currentBase = std::max(0, brushBaseIndex(currentBrush));
        const bool currentProc = isProceduralBrush(currentBrush);
        const bool usingDefault =
            materialBrushes_[static_cast<size_t>(role)] == kNoTestMaterialOverride;
        const char* currentName = proceduralTextureMaterialName(
            std::min<uint32_t>(static_cast<uint32_t>(currentBase),
                               kProceduralTextureBaseCount - 1u));
        const ProceduralTextureInfo* currentInfo = proceduralTextureInfo(
            std::min<uint32_t>(static_cast<uint32_t>(currentBase),
                               kProceduralTextureBaseCount - 1u));
        const char* currentFamily = currentInfo
            ? proceduralTextureFamilyName(currentInfo->family) : "?";

        char currentText[192];
        std::snprintf(currentText, sizeof(currentText),
                      "Current: %d  %s  (%s, %s)",
                      currentBase, currentName, currentFamily,
                      usingDefault
                          ? (currentProc ? "shape default / procedural"
                                         : "shape default / loaded")
                          : (currentProc ? "procedural" : "loaded"));
        char roleLabel[96];
        std::snprintf(roleLabel, sizeof(roleLabel), "%s", desc.label);
        ImGuiComponents::FieldLabel(
            roleLabel,
            "Thumbnail picker sorted by base brushIndex (ignoring the most-significant "
            "bit): loaded and procedural entries for the same base are adjacent for quick "
            "A/B comparison. Procedural samples are generated on the GPU from the shared "
            "3D material shaders.");
        ImGui::TextDisabled("%s", currentText);

        const size_t selectedTile = materialTileForBrush(currentBrush);
        size_t selection = selectedTile;
        int& page = materialPickerPages_[static_cast<size_t>(role)];
        const float availWidth = ImGui::GetContentRegionAvail().x;
        const float pickerWidth = availWidth > 1.0f
            ? std::clamp(availWidth, kMaterialPickerMinWidth, kMaterialPickerMaxWidth)
            : 640.0f;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const int columns = std::max(1, static_cast<int>(
            pickerWidth / (kMaterialThumb + spacing)));
        const size_t perPage = static_cast<size_t>(columns) * kMaterialPickerRows;
        if (!materialPickerPageInit_[static_cast<size_t>(role)] && perPage > 0) {
            page = static_cast<int>(selectedTile / perPage);
            materialPickerPageInit_[static_cast<size_t>(role)] = true;
        }

        ImGui::PushID(role);
        const bool changed = PaginatedTexturePicker::render(
            "##TestMaterialThumbnails", kMaterialTileCount, selection, page,
            {}, {},
            [this](size_t tile, const ImVec2& mn, const ImVec2& mx) {
                const uint32_t base = static_cast<uint32_t>(tile / 2u);
                const bool proc = (tile % 2u) != 0;
                ImTextureID tex = 0;
                if (proc) {
                    if (proceduralMaterials_ && proceduralMaterials_->ready() &&
                        proceduralMaterials_->thumbnailsReady()) {
                        tex = reinterpret_cast<ImTextureID>(
                            proceduralMaterials_->thumbnailDescriptorSet(base));
                    }
                } else if (textures_) {
                    tex = textures_->getImTexture(base, 0);
                }
                ImDrawList* draw = ImGui::GetWindowDrawList();
                if (tex) {
                    draw->AddImage(tex, mn, mx);
                } else {
                    draw->AddRectFilled(mn, mx,
                                        ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);
                    draw->AddText(ImVec2(mn.x + 5.0f, mn.y + 5.0f),
                                  ImGui::GetColorU32(ImGuiCol_TextDisabled),
                                  proc ? "GPU..." : "no tex");
                }
                if (proc) {
                    const ImVec2 b0(mn.x + 3.0f, mn.y + 3.0f);
                    const ImVec2 b1(mn.x + 19.0f, mn.y + 17.0f);
                    draw->AddRectFilled(b0, b1, IM_COL32(16, 20, 26, 205), 3.0f);
                    draw->AddText(ImVec2(mn.x + 7.0f, mn.y + 2.0f),
                                  IM_COL32(80, 255, 215, 255), "P");
                }
                if (ImGui::IsItemHovered()) {
                    const ProceduralTextureInfo* info = proceduralTextureInfo(base);
                    const char* family = info
                        ? proceduralTextureFamilyName(info->family) : "?";
                    ImGui::BeginTooltip();
                    ImGui::Text("%u  %s  (%s)", base,
                                proceduralTextureMaterialName(base), family);
                    if (proc) {
                        ImGui::TextDisabled(
                            "Procedural counterpart — GPU shader sample thumbnail");
                        ImGui::TextDisabled("Brush 0x%08X",
                            static_cast<unsigned>(makeProceduralBrush(
                                static_cast<int>(base))));
                    } else {
                        ImGui::TextDisabled("Loaded source albedo layer");
                        ImGui::TextDisabled("Brush %d", static_cast<int>(base));
                    }
                    ImGui::EndTooltip();
                }
            },
            kMaterialThumb, kMaterialPickerRows, pickerWidth);
        ImGui::PopID();
        if (changed) {
            materialBrushes_[static_cast<size_t>(role)] =
                materialBrushForTile(selection);
            if (onMaterialBrushesChanged_)
                onMaterialBrushesChanged_(materialBrushes_);
        }
        if (role + 1 < roles) ImGui::Spacing();
    }
    if (ImGui::Button("Reset Material Picks")) {
        materialBrushes_ = {kNoTestMaterialOverride, kNoTestMaterialOverride};
        materialPickerPages_ = {0, 0};
        materialPickerPageInit_ = {false, false};
        if (onMaterialBrushesChanged_)
            onMaterialBrushesChanged_(materialBrushes_);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Clears the per-role texture overrides and restores each shape's authored default material.");
    ImGui::TextDisabled(
        "Loaded tiles sample the source albedo layer; P tiles are 64x64 lit samples "
        "generated from the procedural material shaders. Entries are sorted by base "
        "brushIndex (MSB ignored); procedural counterparts set bit 31 (0x80000000).");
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

    WindowGuard wg(displayTitle().c_str(), &open_);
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
    drawMaterialPickers();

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
