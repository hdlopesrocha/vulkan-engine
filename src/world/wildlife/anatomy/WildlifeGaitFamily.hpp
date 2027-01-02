#pragma once

#include <cstdint>

// Explicit procedural gait family taxonomy (Task 04). Profiles select one or
// more of these families per species; no generic species-category fallback is
// used. Idle/Resting are represented as the rest/base pose outside the mode
// list, Flight is selected from flightWeight, and the remaining families are
// resolved by speed/behaviour in WildlifeGaitController.
enum class WildlifeGaitFamily : std::uint8_t {
    Idle = 0,
    QuadrupedWalk,
    QuadrupedTrot,
    QuadrupedGallop,
    HareBound,
    FrogHop,
    BirdWalk,
    DuckWaddle,
    RaptorWalk,
    ReptileUndulation,
    InsectTripod,
    Flight,
    Count
};

inline const char* wildlifeGaitFamilyName(WildlifeGaitFamily family) {
    switch (family) {
        case WildlifeGaitFamily::Idle: return "idle";
        case WildlifeGaitFamily::QuadrupedWalk: return "quadruped_walk";
        case WildlifeGaitFamily::QuadrupedTrot: return "quadruped_trot";
        case WildlifeGaitFamily::QuadrupedGallop: return "quadruped_gallop";
        case WildlifeGaitFamily::HareBound: return "hare_bound";
        case WildlifeGaitFamily::FrogHop: return "frog_hop";
        case WildlifeGaitFamily::BirdWalk: return "bird_walk";
        case WildlifeGaitFamily::DuckWaddle: return "duck_waddle";
        case WildlifeGaitFamily::RaptorWalk: return "raptor_walk";
        case WildlifeGaitFamily::ReptileUndulation: return "reptile_undulation";
        case WildlifeGaitFamily::InsectTripod: return "insect_tripod";
        case WildlifeGaitFamily::Flight: return "flight";
        default: return "?";
    }
}
