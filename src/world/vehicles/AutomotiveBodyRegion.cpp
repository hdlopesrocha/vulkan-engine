#include "src/world/vehicles/AutomotiveBodyRegion.hpp"

#include <cctype>

namespace {

std::string normalize(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == ' ' || c == '-' || c == '_' || c == '.') continue;
        out.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

} // namespace

const char* automotiveBodyRegionName(AutomotiveBodyRegion region) {
    switch (region) {
        case AutomotiveBodyRegion::Shell: return "shell";
        case AutomotiveBodyRegion::Windshield: return "windshield";
        case AutomotiveBodyRegion::RearWindow: return "rearWindow";
        case AutomotiveBodyRegion::SideFrontLeft: return "sideFrontLeft";
        case AutomotiveBodyRegion::SideFrontRight: return "sideFrontRight";
        case AutomotiveBodyRegion::SideRearLeft: return "sideRearLeft";
        case AutomotiveBodyRegion::SideRearRight: return "sideRearRight";
        case AutomotiveBodyRegion::QuarterLeft: return "quarterLeft";
        case AutomotiveBodyRegion::QuarterRight: return "quarterRight";
        case AutomotiveBodyRegion::Grille: return "grille";
        case AutomotiveBodyRegion::FrontIntake: return "frontIntake";
        case AutomotiveBodyRegion::FrontBumper: return "frontBumper";
        case AutomotiveBodyRegion::RearBumper: return "rearBumper";
        case AutomotiveBodyRegion::HeadlightLeft: return "headlightLeft";
        case AutomotiveBodyRegion::HeadlightRight: return "headlightRight";
        case AutomotiveBodyRegion::TaillightLeft: return "taillightLeft";
        case AutomotiveBodyRegion::TaillightRight: return "taillightRight";
        case AutomotiveBodyRegion::RearDiffuser: return "rearDiffuser";
        case AutomotiveBodyRegion::SideSkirts: return "sideSkirts";
        case AutomotiveBodyRegion::FrontPlate: return "frontPlate";
        case AutomotiveBodyRegion::RearPlate: return "rearPlate";
        case AutomotiveBodyRegion::DoorFrontLeft: return "doorFrontLeft";
        case AutomotiveBodyRegion::DoorFrontRight: return "doorFrontRight";
        case AutomotiveBodyRegion::DoorRearLeft: return "doorRearLeft";
        case AutomotiveBodyRegion::DoorRearRight: return "doorRearRight";
        case AutomotiveBodyRegion::HoodPanel: return "hoodPanel";
        case AutomotiveBodyRegion::TailgatePanel: return "tailgatePanel";
        case AutomotiveBodyRegion::BedLiner: return "bedLiner";
        case AutomotiveBodyRegion::Count: break;
    }
    return "shell";
}

bool automotiveBodyRegionFromName(const std::string& name,
                                  AutomotiveBodyRegion& out) {
    const std::string key = normalize(name);
    if (key == "shell" || key == "body" || key == "bodyshell") {
        out = AutomotiveBodyRegion::Shell;
        return true;
    }
    for (int i = 0; i < static_cast<int>(AutomotiveBodyRegion::Count); ++i) {
        const auto region = static_cast<AutomotiveBodyRegion>(i);
        if (normalize(automotiveBodyRegionName(region)) == key) {
            out = region;
            return true;
        }
    }
    return false;
}

int automotiveBodyRegionCount() {
    return static_cast<int>(AutomotiveBodyRegion::Count);
}
