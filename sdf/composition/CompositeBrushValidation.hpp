#pragma once

#include <cstdint>
#include <string>

// Result of validating a recursive CPU composition before compilation.
struct CompositeBrushValidation {
    bool valid = false;
    std::string message;
    uint32_t elementIndex = 0; // offending operation primitive index, when known

    explicit operator bool() const { return valid; }
};
