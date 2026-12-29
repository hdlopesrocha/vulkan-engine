#include "src/core/memory/MemoryPressureLevel.hpp"

const char* memoryPressureLevelName(MemoryPressureLevel level) {
    switch (level) {
        case MemoryPressureLevel::Normal: return "Normal";
        case MemoryPressureLevel::Elevated: return "Elevated";
        case MemoryPressureLevel::High: return "High";
        case MemoryPressureLevel::Critical: return "Critical";
        default: return "Unknown";
    }
}

const char* memoryPressureLevelKey(MemoryPressureLevel level) {
    switch (level) {
        case MemoryPressureLevel::Normal: return "normal";
        case MemoryPressureLevel::Elevated: return "elevated";
        case MemoryPressureLevel::High: return "high";
        case MemoryPressureLevel::Critical: return "critical";
        default: return "unknown";
    }
}
