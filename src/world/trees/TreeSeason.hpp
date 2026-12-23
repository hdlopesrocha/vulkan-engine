#pragma once

#include <cstddef>

namespace tree {

// Independent seasonal foliage/feature state. Summer is the neutral default
// preserving existing authored assets.
enum class TreeSeason {
    Spring = 0,
    Summer,
    Autumn,
    Winter,
    Count
};

inline constexpr std::size_t kTreeSeasonCount =
    static_cast<std::size_t>(TreeSeason::Count);

inline const char* treeSeasonName(TreeSeason season) {
    switch (season) {
        case TreeSeason::Spring: return "Spring";
        case TreeSeason::Summer: return "Summer";
        case TreeSeason::Autumn: return "Autumn";
        case TreeSeason::Winter: return "Winter";
        default:                 return "?";
    }
}

} // namespace tree
