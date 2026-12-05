#pragma once

// OSM highway classes kept by the Lisbon road network. The values follow the
// source tagging (motorway/trunk/primary plus their _link ramps); `Count` is
// only a sentinel for the per-class statistics arrays.
enum class HighwayClass {
    Motorway,
    Trunk,
    Primary,
    MotorwayLink,
    TrunkLink,
    PrimaryLink,
    Count
};
