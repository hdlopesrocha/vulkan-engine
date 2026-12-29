#include "src/core/memory/MemoryRequestPriority.hpp"

const char* memoryRequestPriorityName(MemoryRequestPriority priority) {
    switch (priority) {
        case MemoryRequestPriority::Speculative: return "Speculative";
        case MemoryRequestPriority::Background: return "Background";
        case MemoryRequestPriority::Normal: return "Normal";
        case MemoryRequestPriority::High: return "High";
        case MemoryRequestPriority::Emergency: return "Emergency";
        default: return "Unknown";
    }
}
