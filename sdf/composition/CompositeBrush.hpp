#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "BrushOperand.hpp"
#include "CompositePrimitive.hpp"
#include "OperationNode.hpp"

// Authoritative recursive CPU composition. Primitives and operations live in
// index-addressed arenas; operands are indices into those arenas, so an edit
// touches only one record while the graph itself stays cheap to copy (undo
// snapshots and BrushEntry copies rely on value semantics).
//
// The flattened GPU program is always derived from this object; it is never
// edited independently.
class CompositeBrush {
public:
    uint32_t addPrimitive(const CompositePrimitive& primitive);
    uint32_t addOperation(CompositeOperationType type,
                          std::span<const BrushOperand> operands,
                          const OperationNode::Parameters& parameters);

    CompositePrimitive* primitive(uint32_t index);
    const CompositePrimitive* primitive(uint32_t index) const;
    OperationNode* operation(uint32_t index);
    const OperationNode* operation(uint32_t index) const;

    void setPrimitive(uint32_t index, const CompositePrimitive& primitive);
    void setParameters(uint32_t index, const OperationNode::Parameters& parameters);
    void setOperand(uint32_t operationIndex, uint32_t operandIndex, BrushOperand operand);
    void appendOperand(uint32_t operationIndex, BrushOperand operand);
    void removeOperand(uint32_t operationIndex, uint32_t operandIndex);

    void setRoot(BrushOperand operand);
    BrushOperand root() const { return root_; }
    bool hasRoot() const { return hasRoot_; }

    size_t primitiveCount() const { return primitives_.size(); }
    size_t operationCount() const { return operations_.size(); }
    const std::vector<CompositePrimitive>& primitives() const { return primitives_; }
    const std::vector<OperationNode>& operations() const { return operations_; }

    // Bumped on every structural or parameter change. A compiled program
    // records the revision it was built from and skips work when unchanged.
    uint64_t revision() const { return revision_; }
    uint64_t primitiveRevision(uint32_t index) const;
    uint64_t operationRevision(uint32_t index) const;

    void clear();

private:
    void touch(uint32_t operationIndex);

    std::vector<CompositePrimitive> primitives_;
    std::vector<uint64_t> primitiveRevisions_;
    std::vector<OperationNode> operations_;
    BrushOperand root_{};
    bool hasRoot_ = false;
    uint64_t revision_ = 0;
};
