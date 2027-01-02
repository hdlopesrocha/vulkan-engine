#pragma once

#include <string>

// Analytic body surface regions. One AutomotiveGeometry node carries a body
// design plus a region selector; the region partitions the same continuous
// outer body surface into the painted shell, glazing panels, lamps, grille,
// trim and moving panels so every material follows the sculpted body.
enum class AutomotiveBodyRegion {
    Shell = 0,
    Windshield,
    RearWindow,
    SideFrontLeft,
    SideFrontRight,
    SideRearLeft,
    SideRearRight,
    QuarterLeft,
    QuarterRight,
    Grille,
    FrontIntake,
    FrontBumper,
    RearBumper,
    HeadlightLeft,
    HeadlightRight,
    TaillightLeft,
    TaillightRight,
    RearDiffuser,
    SideSkirts,
    FrontPlate,
    RearPlate,
    DoorFrontLeft,
    DoorFrontRight,
    DoorRearLeft,
    DoorRearRight,
    HoodPanel,
    TailgatePanel,
    BedLiner,
    Count
};

const char* automotiveBodyRegionName(AutomotiveBodyRegion region);
bool automotiveBodyRegionFromName(const std::string& name,
                                  AutomotiveBodyRegion& out);
int automotiveBodyRegionCount();
