#include "TextWidget.hpp"

#include "components/ColumnLayout.hpp"
#include "vulkan/renderer/sdf/SdfRenderer.hpp"
#include "text/TextObject.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

TextWidget::TextWidget(SdfRenderer* sdf)
    : Widget("Text SDF", u8"\uf031"), sdfRenderer_(sdf) {}

void TextWidget::render() {
    if (!sdfRenderer_) return;
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;

    text::TextObject& object = sdfRenderer_->textObject();
    text::TextObject::Config& cfg = object.config();
    // External edits (agent/reset) refill the edit buffers; while an item is
    // active its own buffer is authoritative.
    if (!ImGui::IsAnyItemActive()) {
        std::snprintf(textBuffer_, sizeof(textBuffer_), "%s", cfg.text.c_str());
        std::snprintf(fontBuffer_, sizeof(fontBuffer_), "%s", cfg.fontPath.c_str());
    }
    bool changed = false;

    std::vector<ImGuiComponents::ColumnSection> sections;
    sections.reserve(4);

    // 0: Content + font.
    sections.push_back(ImGuiComponents::ColumnSection([&]() {
        ImGui::Text("Text");
        ImGuiComponents::ColSeparator();
        changed |= ImGuiComponents::CheckboxField("Enabled##text", &cfg.enabled,
            "Generate and ray-march the text object. Disabling it removes every\n"
            "glyph volume from the SDF scene; cached glyph SDFs stay available.");
        if (ImGui::Button("Reload font", ImVec2(ImGuiComponents::kColumnWidth, 0.0f))) {
            cfg.enabled = true;
            object.reloadFont();
            sdfRenderer_->applyText();
        }
        ImGuiComponents::TooltipOnHover("Reloads the font file and regenerates any missing glyphs.\n"
            "Cached glyphs from the same font content are reused.");
        ImGui::TextUnformatted("Font file (.ttf/.otf), relative to bin/");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::InputText("##fontpath", fontBuffer_, sizeof(fontBuffer_))) {
            cfg.fontPath = fontBuffer_;
            changed = true;
        }
        ImGui::TextUnformatted("UTF-8 text (line breaks supported)");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::InputTextMultiline("##textbody", textBuffer_, sizeof(textBuffer_),
                ImVec2(ImGuiComponents::kColumnWidth, 120.0f))) {
            cfg.text = textBuffer_;
            changed = true;
        }
        ImGui::TextWrapped("%s", object.error().empty()
            ? "Shaped with HarfBuzz; outlines from FreeType."
            : object.error().c_str());
    }));

    // 1: Physical dimensions (metres).
    sections.push_back(ImGuiComponents::ColumnSection([&]() {
        ImGui::Text("World dimensions (m)");
        ImGuiComponents::ColSeparator();
        changed |= ImGuiComponents::SliderFloatField("Em height (m)", &cfg.heightMeters,
            0.01f, 100.0f, "%.3f",
            "Typographic em size in metres: the requested font size. Actual glyph\n"
            "bounds can be smaller, exactly like normal typesetting.", ImGuiSliderFlags_Logarithmic);
        changed |= ImGuiComponents::SliderFloatField("Width (m, 0 = auto)", &cfg.widthMeters,
            0.0f, 100.0f, "%.3f",
            "Final world width. 0 preserves the font's natural proportions; a\n"
            "positive value applies an explicit horizontal stretch (non-uniform).");
        changed |= ImGuiComponents::SliderFloatField("Extrusion depth (m)", &cfg.depthMeters,
            0.001f, 10.0f, "%.3f",
            "Front-to-back thickness. Glyphs extrude symmetrically along local Z\n"
            "(the text lies in the local XY plane).", ImGuiSliderFlags_Logarithmic);
        changed |= ImGuiComponents::SliderFloatField("Letter spacing (em)", &cfg.letterSpacingEm,
            -0.5f, 1.0f, "%.3f", "Extra advance after every glyph, in em units.");
        changed |= ImGuiComponents::SliderFloatField("Word spacing (em)", &cfg.wordSpacingEm,
            -0.5f, 2.0f, "%.3f", "Extra advance after spaces, in em units.");
        changed |= ImGuiComponents::SliderFloatField("Line spacing", &cfg.lineSpacing,
            0.5f, 3.0f, "%.2f", "Multiplier on the font's natural line height.");
    }));

    // 2: Object transform + material.
    sections.push_back(ImGuiComponents::ColumnSection([&]() {
        ImGui::Text("Transform");
        ImGuiComponents::ColSeparator();
        changed |= ImGui::DragFloat3("Position (m)", &cfg.position.x, 0.05f, -10000.0f, 10000.0f, "%.3f");
        glm::vec3 rotationDeg = glm::degrees(cfg.rotation);
        if (ImGui::DragFloat3("Rotation (deg)", &rotationDeg.x, 0.5f, -720.0f, 720.0f, "%.1f")) {
            cfg.rotation = glm::radians(rotationDeg);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField("Object scale", &cfg.scale,
            0.01f, 100.0f, "%.3f", "Uniform scale on top of the em size.",
            ImGuiSliderFlags_Logarithmic);
        ImGui::Text("Material");
        ImGuiComponents::ColSeparator();
        if (ImGui::ColorEdit4("Base color", &cfg.color.x)) changed = true;
        changed |= ImGuiComponents::SliderFloatField("Roughness", &cfg.roughness, 0.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("Metallic", &cfg.metallic, 0.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("Emission", &cfg.emissionIntensity, 0.0f, 10.0f, "%.2f");
    }));

    // 3: Read-only diagnostics.
    sections.push_back(ImGuiComponents::ColumnSection([&]() {
        ImGui::Text("Glyph volumes");
        ImGuiComponents::ColSeparator();
        const text::TextStats& st = object.stats();
        ImGui::Text("Glyphs: %u  unique: %u", st.glyphCount, st.uniqueGlyphCount);
        ImGui::Text("Atlas: %ux%u (R16 SDF)", st.atlasWidth, st.atlasHeight);
        ImGui::Text("SDF: %u px/em", st.pixelsPerEm);
        ImGui::Text("Text bounds: %.3f x %.3f x %.3f m",
            st.widthMeters, st.heightMeters, st.depthMeters);
        ImGui::Text("Glyph AABBs: %zu", object.glyphs().size());
        ImGui::TextWrapped("Each glyph is an independent extruded SDF volume with its own\n"
            "container, grid cell, world AABB and material. Repeated characters share\n"
            "one cached SDF + atlas record.");
    }));

    // Best-fit column packing over the measured section heights.
    static std::vector<float> cachedHeights;
    static const std::vector<float> estimates = {300.0f, 330.0f, 320.0f, 190.0f};
    ImGuiComponents::LayoutSections(sections, cachedHeights, estimates);

    if (changed) rebuildPending_ = true;
    if (rebuildPending_ && !ImGui::IsAnyItemActive()) {
        sdfRenderer_->applyText();
        rebuildPending_ = false;
    }
}
