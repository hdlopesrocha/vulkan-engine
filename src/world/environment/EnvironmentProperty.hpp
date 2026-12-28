#pragma once

#include <cstdint>

// Selectable environmental channels. Consumers request only the channels they
// need; EnvironmentalField skips unrelated terrain queries and procedural work.
// Values are bit flags. Bits 17..24 are Phase 5 hydrology channels; bits
// 25..31 are Phase 8 spatial climate/weather/seasonal channels (attached
// ClimateField, neutral zero defaults when detached). All 32 bits are used.
enum class EnvironmentProperty : std::uint32_t {
    None = 0u,
    Elevation = 1u << 0,
    Slope = 1u << 1,
    Orientation = 1u << 2, // unit upward normal + steepest-descent aspect
    Curvature = 1u << 3,   // signed mean curvature, 1/m
    RidgeValley = 1u << 4, // curvature-derived ridge and valley scores
    GeologicalClass = 1u << 5,
    RockExposure = 1u << 6,
    Lithology = 1u << 7,
    RockHardness = 1u << 8,
    SoilClass = 1u << 9,
    SoilDepth = 1u << 10,
    Moisture = 1u << 11, // static terrain-only baseline, not live weather
    // Phase 2 geological formation metadata (requires formation enabled; neutral
    // defaults when disabled). Formation metadata needs only the center height.
    FormationClass = 1u << 12,
    FormationStructure = 1u << 13, // formation/regional/ridge/valley/erosion
    GeologicalLayer = 1u << 14,    // discrete analytic layer id
    GeologicalOrientation = 1u << 15, // unit geological/strata normal
    RefinementLevel = 1u << 16,    // active spatial frequency band (0..4)
    // Phase 5 hydrology-derived channels (filled by HydrologyField when
    // attached to the EnvironmentalField; neutral/zero when no hydrology).
    FlowDirection = 1u << 17,       // dominant D8 direction / outlet code
    FlowAccumulation = 1u << 18,    // contributing area, m^2
    Watershed = 1u << 19,           // watershed/drainage basin/stream ids
    ChannelPotential = 1u << 20,    // initiation potential, class, width
    WaterProximity = 1u << 21,      // distance/proximity to water bodies
    HydrologyMoisture = 1u << 22,   // hydrological moisture influence
    FloodWetland = 1u << 23,        // flood susceptibility + wetland class
    ErosionPotential = 1u << 24,    // channel erosion/sediment/runoff fields
    // Phase 8 climate-derived channels (filled when ClimateField is attached).
    Temperature = 1u << 25,         // mean/current temperature + snowline
    Precipitation = 1u << 26,       // precipitation potential/runoff input
    ClimateMoisture = 1u << 27,     // moisture/soil moisture/humidity/wetness
    Wind = 1u << 28,                // wind direction/intensity/exposure
    SolarExposure = 1u << 29,       // orientation/season solar exposure
    Snow = 1u << 30,                // snow probability/line/accumulation/coverage
    RainShadow = 1u << 31,          // windward/rain-shadow orographic factors
    All = 0xFFFFFFFFu
};

inline constexpr EnvironmentProperty operator|(EnvironmentProperty a,
                                                EnvironmentProperty b) {
    return static_cast<EnvironmentProperty>(
        static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}

inline constexpr EnvironmentProperty operator&(EnvironmentProperty a,
                                                EnvironmentProperty b) {
    return static_cast<EnvironmentProperty>(
        static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
}

inline constexpr EnvironmentProperty operator~ (EnvironmentProperty a) {
    return static_cast<EnvironmentProperty>(~static_cast<std::uint32_t>(a));
}

inline constexpr bool hasEnvironmentProperty(EnvironmentProperty mask,
                                             EnvironmentProperty property) {
    return (static_cast<std::uint32_t>(mask) &
            static_cast<std::uint32_t>(property)) != 0u;
}
