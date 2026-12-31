#pragma once

#include <cstdint>

// Caller-supplied logical work class carried on scheduling items. It is value
// metadata only; Task C does not implement geometry generation, refinement
// publication or rendering visibility transitions.
enum class WorkClass : std::uint8_t {
    Root = 0,
    Node = 1,
    Refinement = 2,
    Auxiliary = 3
};

inline constexpr const char* workClassName(WorkClass workClass) {
    switch (workClass) {
        case WorkClass::Root: return "Root";
        case WorkClass::Node: return "Node";
        case WorkClass::Refinement: return "Refinement";
        case WorkClass::Auxiliary: return "Auxiliary";
    }
    return "Unknown";
}
