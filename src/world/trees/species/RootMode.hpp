#pragma once

namespace tree {

// Which root components are generated and represented.
enum class RootMode {
    UndergroundOnly = 0,
    VisibleOnly,
    Both,
    Count
};

inline const char* rootModeName(RootMode mode) {
    switch (mode) {
        case RootMode::UndergroundOnly: return "Underground only";
        case RootMode::VisibleOnly:     return "Visible / exposed only";
        case RootMode::Both:            return "Underground + exposed";
        default:                        return "?";
    }
}

} // namespace tree
