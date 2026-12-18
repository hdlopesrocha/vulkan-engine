#pragma once

#include <algorithm>

#include <glm/glm.hpp>
#include <imgui.h>

#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"

// Shared editor block for the sphere/cone/cylinder secondary-SDF primitives.
// Both the brush and the material panel call this so the parameter set, ranges
// and tooltips stay identical. The caller owns the storage and marks its own
// material/brush dirty flag.
class SecondarySdfControls {
public:
    static inline bool drawPrimitiveGeometry(int type, const char* id,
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

// Shared smooth-blend editor. `sourceType` is the existing displacement
// pattern; `targetType` is 0 or another solid shape. The caller owns storage
// and its dirty flag. Target dimensions are initialized from the source when a
// destination is first selected, so enabling a blend never opens with a
// degenerate zero-size shape.
    static inline bool drawBlendControls(int sourceType, const char* id,
                              int* targetType, float* blend, float* easing,
                              float* ramp, float* rampOffset, float* rampLength,
                              float* targetRadius, float* targetHeight,
                              float* targetTopRadius,
                              float sourceRadius, float sourceHeight,
                              float sourceTopRadius) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Primitive Blending");
    if (!secondary_sdf::isSolid(sourceType)) {
        ImGui::TextDisabled(
            "Blending requires a solid source (Platonic, stellated "
            "icosahedron, sphere, cone or cylinder).");
        ImGui::PopID();
        return false;
    }

    int targetIndex = secondary_sdf::blendTargetIndex(*targetType);
    if (ImGui::Combo("Blend Target", &targetIndex,
                     secondary_sdf::kBlendTargetNames,
                     secondary_sdf::kBlendTargetCount)) {
        *targetType = secondary_sdf::blendTargetFromIndex(targetIndex);
        if (*targetType == 0) {
            *blend = 0.0f;
            *ramp = 0.0f;
        } else {
            *blend = 0.5f;
            *easing = 1.0f;
            *ramp = 0.0f;
            *rampOffset = 0.0f;
            *rampLength = 0.0f;
            if (secondary_sdf::isPrimitive(*targetType)) {
                *targetRadius = sourceRadius;
                *targetHeight = sourceHeight;
                *targetTopRadius = sourceTopRadius;
            } else {
                *targetRadius = sourceRadius > 0.0f ? sourceRadius : 8.0f;
                *targetHeight = sourceHeight;
                *targetTopRadius = 0.0f;
            }
        }
        changed = true;
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Both shapes are evaluated on the GPU in the same cell frame. The "
        "signed fields are mixed continuously inside the conservative CSG or "
        "displacement path; this is a geometric transformation, not a fade.");

    if (*targetType == 0) {
        ImGui::PopID();
        return changed;
    }

    changed |= ImGui::SliderFloat("Blend", blend, 0.0f, 1.0f, "%.3f");
    ImGuiHelpers::SetTooltipIfHovered(
        "0 = source, 0.25 = early transformation, 0.5 = intermediate, "
        "0.75 = advanced, 1 = destination.");
    changed |= ImGui::SliderFloat("Transition Easing", easing, 0.0f, 1.0f,
                                  "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "0 = linear blend; 1 = smoothstep ease. Intermediate values mix the "
        "two curves. The 0/1 endpoints are always exact.");
    changed |= ImGui::SliderFloat("Stroke Blend Ramp", ramp, 0.0f, 1.0f,
                                  "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Adds the blend amount along the pattern axis over the ramp length, "
        "so one stroke can start as the source and finish as the target. The "
        "ramp is evaluated in world space and is stable across cells.");
    if (*ramp > 0.001f) {
        changed |= ImGui::DragFloat("Ramp Offset", rampOffset, 0.5f,
                                    -100000.0f, 100000.0f, "%.2f");
        ImGuiHelpers::SetTooltipIfHovered(
            "World-space axis coordinate where the ramp starts.");
        changed |= ImGui::DragFloat("Ramp Length", rampLength, 1.0f,
                                    0.0f, 100000.0f, "%.2f");
        ImGuiHelpers::SetTooltipIfHovered(
            "World-space length of the ramp. 0 uses one repeat cell. The GPU "
            "clamps the CSG step for sharp ramps.");
    }

    ImGui::SeparatorText("Target Geometry");
    if (secondary_sdf::isPrimitive(*targetType)) {
        changed |= ImGui::DragFloat("Target Radius", targetRadius, 0.1f,
                                    0.01f, 10000.0f, "%.3f");
        ImGuiHelpers::SetTooltipIfHovered(
            "Destination sphere radius, or cone/cylinder base radius (world "
            "units).");
        if (*targetType == secondary_sdf::kCone ||
            *targetType == secondary_sdf::kCylinder) {
            changed |= ImGui::DragFloat("Target Height", targetHeight, 0.1f,
                                        0.01f, 10000.0f, "%.3f");
            ImGuiHelpers::SetTooltipIfHovered(
                "Destination finite cone/cylinder height (world units).");
        }
        if (*targetType == secondary_sdf::kCone) {
            changed |= ImGui::DragFloat("Target Top Radius", targetTopRadius,
                                        0.1f, 0.0f,
                                        std::max(*targetRadius, 0.0f), "%.3f");
            ImGuiHelpers::SetTooltipIfHovered(
                "0 = pointed destination cone; positive = truncated frustum.");
            *targetTopRadius = std::clamp(*targetTopRadius, 0.0f,
                                          std::max(*targetRadius, 0.0f));
        }
    } else {
        changed |= ImGui::DragFloat("Target Radius", targetRadius, 0.1f,
                                    0.01f, 10000.0f, "%.3f");
        ImGuiHelpers::SetTooltipIfHovered(
            "Destination circumradius (world units) for the Platonic or "
            "stellated solid. The GPU clamps it to fit one repeat cell.");
    }
    ImGui::PopID();
    return changed;
}

};
