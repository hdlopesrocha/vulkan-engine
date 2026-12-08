#include "CompositeBrush.hpp"

#include <algorithm>
#include <unordered_set>

namespace {

bool references(const OperationNode& node, uint32_t operationIndex) {
    return std::any_of(node.operands.begin(), node.operands.end(),
                       [operationIndex](const BrushOperand& op) {
                           return op.isOperation && op.index == operationIndex;
                       });
}

} // namespace

uint32_t CompositeBrush::addPrimitive(const CompositePrimitive& primitive) {
    const uint32_t index = static_cast<uint32_t>(primitives_.size());
    primitives_.push_back(primitive);
    primitiveRevisions_.push_back(1);
    ++revision_;
    return index;
}

uint32_t CompositeBrush::addOperation(CompositeOperationType type,
                                      std::span<const BrushOperand> operands,
                                      const OperationNode::Parameters& parameters) {
    const uint32_t index = static_cast<uint32_t>(operations_.size());
    OperationNode node;
    node.type = type;
    node.parameters = parameters;
    node.operands.assign(operands.begin(), operands.end());
    operations_.push_back(std::move(node));
    ++revision_;
    return index;
}

CompositePrimitive* CompositeBrush::primitive(uint32_t index) {
    return index < primitives_.size() ? &primitives_[index] : nullptr;
}

const CompositePrimitive* CompositeBrush::primitive(uint32_t index) const {
    return index < primitives_.size() ? &primitives_[index] : nullptr;
}

OperationNode* CompositeBrush::operation(uint32_t index) {
    return index < operations_.size() ? &operations_[index] : nullptr;
}

const OperationNode* CompositeBrush::operation(uint32_t index) const {
    return index < operations_.size() ? &operations_[index] : nullptr;
}

void CompositeBrush::setPrimitive(uint32_t index, const CompositePrimitive& primitive) {
    if (index >= primitives_.size()) return;
    primitives_[index] = primitive;
    ++primitiveRevisions_[index];
    ++revision_;
}

void CompositeBrush::setParameters(uint32_t index, const OperationNode::Parameters& parameters) {
    if (index >= operations_.size()) return;
    operations_[index].parameters = parameters;
    touch(index);
}

void CompositeBrush::setOperand(uint32_t operationIndex, uint32_t operandIndex,
                                BrushOperand operand) {
    if (operationIndex >= operations_.size()) return;
    auto& operands = operations_[operationIndex].operands;
    if (operandIndex >= operands.size()) return;
    operands[operandIndex] = operand;
    touch(operationIndex);
}

void CompositeBrush::appendOperand(uint32_t operationIndex, BrushOperand operand) {
    if (operationIndex >= operations_.size()) return;
    operations_[operationIndex].operands.push_back(operand);
    touch(operationIndex);
}

void CompositeBrush::removeOperand(uint32_t operationIndex, uint32_t operandIndex) {
    if (operationIndex >= operations_.size()) return;
    auto& operands = operations_[operationIndex].operands;
    if (operandIndex >= operands.size()) return;
    operands.erase(operands.begin() + static_cast<std::ptrdiff_t>(operandIndex));
    touch(operationIndex);
}

void CompositeBrush::setRoot(BrushOperand operand) {
    root_ = operand;
    hasRoot_ = true;
    ++revision_;
}

uint64_t CompositeBrush::primitiveRevision(uint32_t index) const {
    return index < primitiveRevisions_.size() ? primitiveRevisions_[index] : 0;
}

uint64_t CompositeBrush::operationRevision(uint32_t index) const {
    return index < operations_.size() ? operations_[index].revision : 0;
}

void CompositeBrush::clear() {
    primitives_.clear();
    primitiveRevisions_.clear();
    operations_.clear();
    root_ = {};
    hasRoot_ = false;
    ++revision_;
}

// Propagate a change up through every operation that consumes this node. The
// visited set keeps a temporarily cyclic graph from looping forever; the
// validator rejects such graphs before they are compiled.
void CompositeBrush::touch(uint32_t operationIndex) {
    std::unordered_set<uint32_t> seen;
    std::vector<uint32_t> pending{operationIndex};
    while (!pending.empty()) {
        const uint32_t current = pending.back();
        pending.pop_back();
        if (!seen.insert(current).second) continue;
        if (current < operations_.size()) ++operations_[current].revision;
        for (uint32_t parent = 0; parent < operations_.size(); ++parent) {
            if (seen.count(parent)) continue;
            if (references(operations_[parent], current)) pending.push_back(parent);
        }
    }
    ++revision_;
}
