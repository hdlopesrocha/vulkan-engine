#include "src/ui/widgets/CompositeBrushWidget.hpp"

#include <imgui.h>

#include <algorithm>
#include <string>

#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"

CompositeBrushWidget::CompositeBrushWidget(Brush3dManager& manager)
    : Widget("Composite Brush Editor", WidgetCategory::Geometry, u8"\uf1b3"), manager_(manager) {
    open_ = false;
}

void CompositeBrushWidget::render() {
    if (!open_) return;
    ImGui::SetNextWindowSize(ImVec2(720, 640), ImGuiCond_FirstUseEver);
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;

    BrushEntry* entry = manager_.getSelectedEntry();
    if (!entry) {
        ImGui::TextDisabled("No brush entry selected.");
        return;
    }
    ImGui::Text("Editing entry %d", manager_.getSelectedIndex());
    renderComposite(*entry);
}

void CompositeBrushWidget::renderComposite(BrushEntry& entry) {
    CompositeBrush& brush = entry.composite;
    ImGui::Checkbox("Use composite SDF", &entry.useComposite);
    ImGui::TextDisabled("CPU source of truth: %zu primitives, %zu operations",
                        brush.primitiveCount(), brush.operationCount());

    const CompositeBrushValidation validation = validateCompositeBrush(brush);
    ImGui::TextColored(validation.valid ? ImVec4(0.4f, 0.9f, 0.4f, 1.0f)
                                        : ImVec4(0.9f, 0.4f, 0.4f, 1.0f),
                       "%s", validation.valid ? "Composition valid"
                       : validation.message.c_str());

    if (ImGui::CollapsingHeader("Primitives", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (uint32_t i = 0; i < brush.primitiveCount(); ++i) {
            CompositePrimitive* p = brush.primitive(i);
            if (!p) continue;
            std::string label = "Primitive " + std::to_string(i) + " (type " +
                                std::to_string(p->sdfType) + ", material " +
                                std::to_string(p->materialIndex) + ")";
            if (ImGui::CollapsingHeader(label.c_str())) {
                int type = p->sdfType;
                if (ImGui::SliderInt("SDF type", &type, 0, 11)) {
                    p->sdfType = std::clamp(type, 0, 11);
                    brush.setPrimitive(i, *p);
                }
                int material = p->materialIndex;
                if (ImGui::InputInt("Material", &material)) {
                    p->materialIndex = std::max(0, material);
                    brush.setPrimitive(i, *p);
                }
                float x[3] = {p->translate.x, p->translate.y, p->translate.z};
                if (ImGui::InputFloat3("Translate", x)) {
                    p->translate = glm::vec3(x[0], x[1], x[2]);
                    brush.setPrimitive(i, *p);
                }
            }
        }
        if (ImGui::Button("Add primitive from current brush")) {
            CompositePrimitive p = compositePrimitiveFromEntry(entry);
            p.translate = entry.translate;
            brush.addPrimitive(p);
        }
    }

    if (ImGui::CollapsingHeader("Operations", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (uint32_t i = 0; i < brush.operationCount(); ++i) {
            OperationNode* node = brush.operation(i);
            if (!node) continue;
            std::string label = std::string(compositeOperationName(node->type)) +
                                " ##op" + std::to_string(i);
            if (!ImGui::CollapsingHeader(label.c_str())) continue;

            ImGui::Text("Operands: %zu", node->operands.size());
            for (size_t o = 0; o < node->operands.size(); ++o) {
                std::string operandLabel = "  " + std::string(node->operands[o].isOperation
                                                                  ? "op " : "prim ") +
                                           std::to_string(node->operands[o].index);
                ImGui::TextUnformatted(operandLabel.c_str());
            }
            if (ImGui::Button("Add first primitive")) {
                if (brush.primitiveCount() > 0)
                    brush.appendOperand(i, BrushOperand::primitive(0));
            }
            ImGui::SameLine();
            if (ImGui::Button("Remove last operand")) {
                if (!node->operands.empty())
                    brush.removeOperand(i, static_cast<uint32_t>(node->operands.size() - 1));
            }
            if (std::holds_alternative<SmoothOperationParameters>(node->parameters)) {
                float k = std::get<SmoothOperationParameters>(node->parameters).k;
                if (ImGui::SliderFloat("Smoothness", &k, 0.0f, 2.0f, "%.3f"))
                    brush.setParameters(i, SmoothOperationParameters{k});
            } else if (std::holds_alternative<BlendParameters>(node->parameters)) {
                float factor = std::get<BlendParameters>(node->parameters).factor;
                if (ImGui::SliderFloat("Blend factor (0=first, 1=second)",
                                       &factor, 0.0f, 1.0f, "%.3f"))
                    brush.setParameters(i, BlendParameters{factor});
            }
            if (ImGui::Button("Set as root")) brush.setRoot(BrushOperand::operation(i));
        }

        auto addPrimitivePair = [&]() -> std::vector<BrushOperand> {
            if (brush.primitiveCount() < 2) {
                CompositePrimitive p = compositePrimitiveFromEntry(entry);
                p.translate = entry.translate;
                brush.addPrimitive(p);
                CompositePrimitive q = p;
                q.translate = entry.translate + glm::vec3(64.0f, 0.0f, 0.0f);
                brush.addPrimitive(q);
            }
            return {BrushOperand::primitive(0), BrushOperand::primitive(1)};
        };
        struct OperationChoice {
            const char* label;
            CompositeOperationType type;
            OperationNode::Parameters parameters;
        };
        static const OperationChoice choices[] = {
            {"Add Union", CompositeOperationType::Union, UnionParameters{}},
            {"Add Intersection", CompositeOperationType::Intersection, IntersectionParameters{}},
            {"Add Subtraction", CompositeOperationType::Subtraction, SubtractionParameters{}},
            {"Add Smooth Union", CompositeOperationType::SmoothUnion, SmoothOperationParameters{0.5f}},
            {"Add Smooth Intersection", CompositeOperationType::SmoothIntersection, SmoothOperationParameters{0.5f}},
            {"Add Smooth Subtraction", CompositeOperationType::SmoothSubtraction, SmoothOperationParameters{0.5f}},
            {"Add Blend (two shapes)", CompositeOperationType::Blend, BlendParameters{0.5f}},
        };
        for (const OperationChoice& choice : choices) {
            if (ImGui::Button(choice.label)) {
                const std::vector<BrushOperand> operands = addPrimitivePair();
                const uint32_t id = brush.addOperation(choice.type, operands, choice.parameters);
                brush.setRoot(BrushOperand::operation(id));
            }
        }
    }

    int rootIndex = static_cast<int>(brush.root().index);
    bool rootIsOperation = brush.root().isOperation;
    if (ImGui::InputInt("Root index", &rootIndex)) {
        if (rootIndex >= 0)
            brush.setRoot(rootIsOperation ? BrushOperand::operation(static_cast<uint32_t>(rootIndex))
                                          : BrushOperand::primitive(static_cast<uint32_t>(rootIndex)));
    }
    if (ImGui::Checkbox("Root is operation", &rootIsOperation) && brush.hasRoot())
        brush.setRoot(rootIsOperation ? BrushOperand::operation(brush.root().index)
                                      : BrushOperand::primitive(brush.root().index));
}
