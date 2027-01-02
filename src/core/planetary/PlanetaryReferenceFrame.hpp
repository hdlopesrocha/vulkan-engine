#pragma once

// The seven minimum reusable physical/rendering reference frames. The enum
// lists frames in composition order from the common inertial frame down to the
// translation-only camera-relative render frame.
enum class PlanetaryReferenceFrame {
    AstronomicalInertial = 0,
    EarthCentred = 1,
    EarthFixed = 2,
    MoonCentred = 3,
    MoonFixed = 4,
    LocalTangent = 5,
    CameraRelative = 6,
};

const char* planetaryReferenceFrameName(PlanetaryReferenceFrame frame);
bool planetaryReferenceFrameFromName(const char* name,
                                     PlanetaryReferenceFrame& out);
