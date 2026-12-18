#pragma once

// Consistent labelled ImGui helpers used by every editor widget: input fields
// (checkbox, slider, drag, input, combo, color, button, radio, selection menu)
// plus panel layout helpers. All functions are static members of the
// ImGuiComponents class so widgets refer to the class directly.
#include <imgui.h>
#include <algorithm>
#include <cstddef>
#include <cfloat>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

class ImGuiComponents {
public:
    static constexpr float kColumnWidth = ColumnSection::kDefaultWidth;


static inline void TooltipOnHover(const char* desc) {
    if (!desc || !*desc) return;
    ImGuiHelpers::SetTooltipIfHovered("%s", desc);
}

static inline void FieldLabel(const char* label, const char* desc = nullptr) {
    ImGui::TextUnformatted(label);
    TooltipOnHover(desc);
}

static inline void SeparatorField(float width = ImGuiComponents::kColumnWidth) {
    const ImVec2 sp = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(sp.x, sp.y), ImVec2(sp.x + width, sp.y),
        ImGui::GetColorU32(ImGuiCol_Separator));
    ImGui::Dummy(ImVec2(width, 1.0f));
}

static inline bool CheckboxField(const char* label, bool* value, const char* desc = nullptr) {
    const bool changed = ImGui::Checkbox(label, value);
    TooltipOnHover(desc);
    return changed;
}

static inline bool SliderFloatField(const char* label, float* value, float min, float max,
                             const char* format = "%.3f", const char* desc = nullptr,
                             ImGuiSliderFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::SliderFloat("##v", value, min, max, format, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool SliderFloat2Field(const char* label, float* value, float min, float max,
                              const char* format = "%.3f", const char* desc = nullptr,
                              ImGuiSliderFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::SliderFloat2("##v", value, min, max, format, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool SliderFloat3Field(const char* label, float* value, float min, float max,
                              const char* format = "%.3f", const char* desc = nullptr,
                              ImGuiSliderFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::SliderFloat3("##v", value, min, max, format, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool SliderFloat4Field(const char* label, float* value, float min, float max,
                              const char* format = "%.3f", const char* desc = nullptr,
                              ImGuiSliderFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::SliderFloat4("##v", value, min, max, format, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool SliderIntField(const char* label, int* value, int min, int max,
                           const char* format = "%d", const char* desc = nullptr,
                           ImGuiSliderFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::SliderInt("##v", value, min, max, format, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool SliderInt2Field(const char* label, int* value, int min, int max,
                            const char* format = "%d", const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::SliderInt2("##v", value, min, max, format);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool SliderInt3Field(const char* label, int* value, int min, int max,
                            const char* format = "%d", const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::SliderInt3("##v", value, min, max, format);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool DragFloatField(const char* label, float* value, float speed,
                           float min = 0.0f, float max = 0.0f,
                           const char* format = "%.3f", const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::DragFloat("##v", value, speed, min, max, format);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool DragFloat2Field(const char* label, float* value, float speed,
                                       float min = 0.0f, float max = 0.0f,
                                       const char* format = "%.3f", const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::DragFloat2("##v", value, speed, min, max, format);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool DragFloat3Field(const char* label, float* value, float speed,
                            float min = 0.0f, float max = 0.0f,
                            const char* format = "%.3f", const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::DragFloat3("##v", value, speed, min, max, format);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool DragIntField(const char* label, int* value, float speed,
                         int min = 0, int max = 0,
                         const char* format = "%d", const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::DragInt("##v", value, speed, min, max, format);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool ColorEdit3Field(const char* label, float* color, const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::ColorEdit3("##v", color);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool ColorEdit4Field(const char* label, float* color, const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::ColorEdit4("##v", color);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool ComboField(const char* label, int* current, const char* const* items,
                       int count, const char* desc = nullptr) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::Combo("##v", current, items, count);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool InputTextField(const char* label, char* buffer, std::size_t size,
                           const char* desc = nullptr,
                           ImGuiInputTextFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::InputText("##v", buffer, size, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool InputTextMultilineField(const char* label, char* buffer, std::size_t size,
                                    const ImVec2& box = ImVec2(ImGuiComponents::kColumnWidth, 120.0f),
                                    const char* desc = nullptr,
                                    ImGuiInputTextFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::PushID(label);
    const bool changed = ImGui::InputTextMultiline("##v", buffer, size, box, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool InputIntField(const char* label, int* value, int step = 1, int stepFast = 100,
                          const char* desc = nullptr,
                          ImGuiInputTextFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::InputInt("##v", value, step, stepFast, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool InputFloatField(const char* label, float* value, float step = 0.1f,
                            float stepFast = 1.0f, const char* format = "%.3f",
                            const char* desc = nullptr,
                            ImGuiInputTextFlags flags = 0) {
    FieldLabel(label, desc);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::PushID(label);
    const bool changed = ImGui::InputFloat("##v", value, step, stepFast, format, flags);
    ImGui::PopID();
    TooltipOnHover(desc);
    return changed;
}

static inline bool ButtonField(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f),
                        const char* desc = nullptr) {
    const bool pressed = ImGui::Button(label, size);
    TooltipOnHover(desc);
    return pressed;
}

static inline bool ToggleButtonField(const char* label, bool active, const char* desc = nullptr) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    const bool pressed = ImGui::Button(label);
    if (active) ImGui::PopStyleColor(2);
    TooltipOnHover(desc);
    return pressed;
}

static inline bool RadioField(const char* label, bool active, const char* desc = nullptr) {
    const bool pressed = ImGui::RadioButton(label, active);
    TooltipOnHover(desc);
    return pressed;
}

// Submenu-style selector: a button that opens a popup menu listing the options,
// replacing tab bars and long combo boxes. Returns true when the selection changes.
static inline bool SelectionMenuField(const char* label, int* current,
                               const char* const* items, int count,
                               const char* desc = nullptr,
                               float width = ImGuiComponents::kColumnWidth) {
    if (!current || !items || count <= 0) return false;
    int clamped = (*current >= 0 && *current < count) ? *current : 0;
    FieldLabel(label, desc);
    const std::string popupId = std::string("##") + label + "Popup";
    char buttonLabel[220];
    std::snprintf(buttonLabel, sizeof(buttonLabel), "%s  ##%sButton",
                  items[clamped], label);
    if (ImGui::Button(buttonLabel, ImVec2(width, 0.0f))) {
        ImGui::OpenPopup(popupId.c_str());
    }
    TooltipOnHover(desc);
    bool changed = false;
    if (ImGui::BeginPopup(popupId.c_str())) {
        for (int i = 0; i < count; ++i) {
            if (ImGui::MenuItem(items[i], nullptr, i == clamped)) {
                *current = i;
                changed = true;
            }
        }
        ImGui::EndPopup();
    }
    if (*current < 0 || *current >= count) *current = clamped;
    return changed;
}



static inline void ColSeparator(float width = ImGuiComponents::kColumnWidth) {
    const ImVec2 sp = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(sp.x, sp.y), ImVec2(sp.x + width, sp.y),
        ImGui::GetColorU32(ImGuiCol_Separator));
    ImGui::Dummy(ImVec2(width, 1.0f));
}

// Shared window setup for the resizable, horizontally scrolling multi-column
// panels. Keep the returned guard alive for the whole panel body:
//   auto wg = BeginColumnWindow(displayTitle().c_str(), &open_);
//   if (!wg.visible()) return;
static inline WindowGuard BeginColumnWindow(
    const char* title, bool* isOpen, const ImVec2& size = ImVec2(1280.0f, 680.0f)) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 24.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(320.0f, 300.0f), ImVec2(FLT_MAX, FLT_MAX));
    return WindowGuard(title, isOpen,
        ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}

static inline float EstimateSectionHeight(int controlRows) {
    return 26.0f + static_cast<float>(controlRows) * 42.0f;
}

static inline void LayoutSections(const std::vector<ColumnSection>& sections,
                           std::vector<float>& cachedH,
                           const std::vector<float>& estimates) {
    const int n = static_cast<int>(sections.size());
    if (n == 0) return;
    if (static_cast<int>(cachedH.size()) != n) {
        cachedH.assign(n, 170.0f);
        for (int i = 0; i < n && i < static_cast<int>(estimates.size()); ++i) {
            if (estimates[i] > 1.0f) cachedH[i] = estimates[i];
        }
    }

    float availH = ImGui::GetContentRegionAvail().y;
    if (availH < 50.0f) availH = 500.0f;
    const float flowH = availH - 4.0f;

    constexpr float kSectionGap = 8.0f;
    std::vector<int> colOf(n, 0);
    std::vector<float> colH(1, 0.0f);
    std::vector<float> colW(1, 0.0f);
    for (int i = 0; i < n; ++i) {
        const float h = cachedH[i] > 1.0f ? cachedH[i] : 170.0f;
        int best = -1;
        if (sections[i].forceNewColumn) {
            best = static_cast<int>(colH.size());
            colH.emplace_back(0.0f);
            colW.emplace_back(0.0f);
        }
        float bestRem = 1e30f;
        for (int c = 0; c < static_cast<int>(colH.size()); ++c) {
            const float rem = flowH - colH[c];
            if ((colH[c] <= 0.0f || rem >= h) && rem - h < bestRem) {
                best = c;
                bestRem = rem - h;
            }
        }
        if (best < 0) {
            best = static_cast<int>(colH.size());
            colH.emplace_back(0.0f);
            colW.emplace_back(0.0f);
        }
        colOf[i] = best;
        colH[best] += h + kSectionGap;
        colW[best] = std::max(colW[best], sections[i].width);
    }

    const float spacingX = ImGui::GetStyle().ItemSpacing.x;
    for (int c = 0; c < static_cast<int>(colH.size()); ++c) {
        if (c > 0) ImGui::SameLine(0.0f, spacingX);
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(colW[c], 0.0f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + colW[c]);
        bool first = true;
        for (int i = 0; i < n; ++i) {
            if (colOf[i] != c) continue;
            if (!first) {
                ImGui::Spacing();
                ColSeparator(colW[c]);
                ImGui::Spacing();
            }
            const float y0 = ImGui::GetCursorScreenPos().y;
            sections[i].draw();
            const float y1 = ImGui::GetCursorScreenPos().y;
            const float measured = y1 - y0;
            if (measured > 1.0f) cachedH[i] = measured;
            first = false;
        }
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
    }
}

};
