#pragma once

#include <algorithm>

#include <glm/glm.hpp>
#include <imgui.h>

#include "ImGuiHelpers.hpp"
#include "../../types/SecondarySdfPattern.hpp"

// Shared editor block for the sphere/cone/cylinder secondary-SDF primitives.
// Both the brush and the material panel call this so the parameter set, ranges
// and tooltips stay identical. The caller owns the storage and marks its own
// material/brush dirty flag.
namespace SecondarySdfControls {

inline bool drawPrimitiveGeometry(int type, const char* id,
                                  float* radius, float* height,
                                  float* topRadius, float* variation,
                                  bool* caps, glm::vec3* axis, int* axisMode,
                                  bool allowBrushAxis) {
    if (!secondary_sdf::isPrimitive(type)) return false;

    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Primitive Geometry");
    ImGui::TextDisabled("Radius and height are world units.");

    changed |= ImGui::DragFloat("Radius", radius, 0.1f, 0.01f, 10000.0f,
                                "%.3f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Radius of the sphere, or the base/lateral radius of the cone or "
        "cylinder. The GPU clamps it to fit inside one repeat cell.");

    if (type == secondary_sdf::kCone || type == secondary_sdf::kCylinder) {
        changed |= ImGui::DragFloat("Height", height, 0.1f, 0.01f, 10000.0f,
                                    "%.3f");
        ImGuiHelpers::SetTooltipIfHovered(
            "Finite height of the cone/cylinder along the pattern axis.");
    }

    if (type == secondary_sdf::kCone) {
        changed |= ImGui::DragFloat("Top Radius", topRadius, 0.1f, 0.0f,
                                    std::max(*radius, 0.0f), "%.3f");
        ImGuiHelpers::SetTooltipIfHovered(
            "0 makes a pointed cone; a positive value truncates it into a "
            "finite frustum.");
        *topRadius = std::clamp(*topRadius, 0.0f, std::max(*radius, 0.0f));
    }

    if (type == secondary_sdf::kCylinder) {
        changed |= ImGui::Checkbox("Capped ends", caps);
        ImGuiHelpers::SetTooltipIfHovered(
            "Displace mode uses an open lateral wall when off. CSG "
            "Union/Intersection/Subtraction keep a closed solid so the signed "
            "field remains well-defined.");
    }

    changed |= ImGui::SliderFloat("Variation", variation, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Per-cell position jitter and size variation. The jitter is bounded "
        "so the primitive stays inside its repeat cell.");

    static const char* axisModeNames[] = {
        "Stroke velocity", "Fixed axis", "Surface normal"};
    int modeCount = allowBrushAxis ? 3 : 2;
    *axisMode = std::clamp(*axisMode, 0, modeCount - 1);
    changed |= ImGui::Combo("Axis Mode", axisMode, axisModeNames, modeCount);
    ImGuiHelpers::SetTooltipIfHovered(
        "Stroke velocity follows the directional brush. Fixed axis keeps a "
        "stable world axis. Surface normal uses the Aim raycast hit normal and "
        "is resolved on the CPU before upload.");

    if (*axisMode == 1) {
        changed |= ImGui::DragFloat3("Fixed Axis", &axis->x, 0.02f, -1.0f,
                                     1.0f, "%.3f");
        ImGuiHelpers::SetTooltipIfHovered(
            "World-space axis of the cone/cylinder (sphere distribution also "
            "advects along this direction when it animates).");
        if (glm::dot(*axis, *axis) <= 1.0e-8f) *axis = glm::vec3(0.0f, 1.0f, 0.0f);
        *axis = glm::normalize(*axis);
    } else if (*axisMode == 2) {
        ImGui::TextDisabled("Axis follows the Aim surface normal.");
    }

    ImGui::PopID();
    return changed;
}

} // namespace SecondarySdfControls
