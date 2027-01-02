#include "src/core/planetary/PlanetaryReferenceFrame.hpp"

#include <cstring>

const char* planetaryReferenceFrameName(PlanetaryReferenceFrame frame) {
    switch (frame) {
        case PlanetaryReferenceFrame::AstronomicalInertial: return "astronomical-inertial";
        case PlanetaryReferenceFrame::EarthCentred: return "earth-centred";
        case PlanetaryReferenceFrame::EarthFixed: return "earth-fixed";
        case PlanetaryReferenceFrame::MoonCentred: return "moon-centred";
        case PlanetaryReferenceFrame::MoonFixed: return "moon-fixed";
        case PlanetaryReferenceFrame::LocalTangent: return "local-tangent";
        case PlanetaryReferenceFrame::CameraRelative: return "camera-relative";
    }
    return "astronomical-inertial";
}

bool planetaryReferenceFrameFromName(const char* name,
                                     PlanetaryReferenceFrame& out) {
    if (!name) return false;
    if (std::strcmp(name, "astronomical-inertial") == 0 ||
        std::strcmp(name, "astronomical") == 0 ||
        std::strcmp(name, "inertial") == 0) {
        out = PlanetaryReferenceFrame::AstronomicalInertial;
        return true;
    }
    if (std::strcmp(name, "earth-centred") == 0 ||
        std::strcmp(name, "earth-centered") == 0 ||
        std::strcmp(name, "earth-centre") == 0) {
        out = PlanetaryReferenceFrame::EarthCentred;
        return true;
    }
    if (std::strcmp(name, "earth-fixed") == 0) {
        out = PlanetaryReferenceFrame::EarthFixed;
        return true;
    }
    if (std::strcmp(name, "moon-centred") == 0 ||
        std::strcmp(name, "moon-centered") == 0 ||
        std::strcmp(name, "moon-centre") == 0) {
        out = PlanetaryReferenceFrame::MoonCentred;
        return true;
    }
    if (std::strcmp(name, "moon-fixed") == 0) {
        out = PlanetaryReferenceFrame::MoonFixed;
        return true;
    }
    if (std::strcmp(name, "local-tangent") == 0 ||
        std::strcmp(name, "surface-local") == 0) {
        out = PlanetaryReferenceFrame::LocalTangent;
        return true;
    }
    if (std::strcmp(name, "camera-relative") == 0 ||
        std::strcmp(name, "render") == 0) {
        out = PlanetaryReferenceFrame::CameraRelative;
        return true;
    }
    return false;
}
