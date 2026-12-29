#pragma once

#include <cstddef>
#include <cstdint>

// Data-driven ecological categories for Phase 16 small organisms. Categories
// select default interpretation of feeding/representation without hard-coding
// a particular species.
enum class InvertebrateCategory : std::uint8_t {
    PollinatingInsect = 0,
    Bee,
    ButterflyMoth,
    Beetle,
    Ant,
    Fly,
    HerbivorousInsect,
    PredatoryInsect,
    DecomposerInsect,
    Earthworm,
    SoilMicroorganism,
    FungiMycorrhiza,
    Count
};

inline constexpr std::size_t kInvertebrateCategoryCount =
    static_cast<std::size_t>(InvertebrateCategory::Count);

inline const char* invertebrateCategoryName(InvertebrateCategory c) {
    switch (c) {
        case InvertebrateCategory::PollinatingInsect:
            return "Pollinating Insect";
        case InvertebrateCategory::Bee: return "Bee/Bumblebee";
        case InvertebrateCategory::ButterflyMoth:
            return "Butterfly/Moth";
        case InvertebrateCategory::Beetle: return "Beetle";
        case InvertebrateCategory::Ant: return "Ant";
        case InvertebrateCategory::Fly: return "Fly";
        case InvertebrateCategory::HerbivorousInsect:
            return "Herbivorous Insect";
        case InvertebrateCategory::PredatoryInsect:
            return "Predatory Insect";
        case InvertebrateCategory::DecomposerInsect:
            return "Decomposer Insect";
        case InvertebrateCategory::Earthworm: return "Earthworm";
        case InvertebrateCategory::SoilMicroorganism:
            return "Soil Microorganism";
        case InvertebrateCategory::FungiMycorrhiza:
            return "Fungi/Mycorrhiza";
        default: return "?";
    }
}
