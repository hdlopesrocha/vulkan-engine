#pragma once

#include <cstdint>

enum class ProgressiveDeltaOperationKind : std::uint8_t {
    ReplaceDirectChildGroup = 0,
    InsertChildRecord = 1
};

inline constexpr const char* progressiveDeltaOperationKindName(
    ProgressiveDeltaOperationKind kind) {
    switch (kind) {
        case ProgressiveDeltaOperationKind::ReplaceDirectChildGroup:
            return "ReplaceDirectChildGroup";
        case ProgressiveDeltaOperationKind::InsertChildRecord:
            return "InsertChildRecord";
    }
    return "Unknown";
}
