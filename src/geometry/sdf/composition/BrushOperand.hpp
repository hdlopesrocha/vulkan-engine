#pragma once

#include <cstdint>

// Index-based reference to an element of a CompositeBrush. Keeping references
// as indices (not owning pointers) makes the tree cheap to copy for undo and
// allows editing one element without rebuilding unrelated branches.
struct BrushOperand {
    uint32_t index = 0;
    bool isOperation = false;

    static BrushOperand primitive(uint32_t index) { return {index, false}; }
    static BrushOperand operation(uint32_t index) { return {index, true}; }

    friend bool operator==(const BrushOperand&, const BrushOperand&) = default;
};
