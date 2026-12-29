#include "src/world/vehicles/VehicleComponentCategory.hpp"

#include <algorithm>
#include <cctype>

namespace {

std::string normalized(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '-' || c == '_' || std::isspace(u)) continue;
        out.push_back(static_cast<char>(std::tolower(u)));
    }
    return out;
}

} // namespace

const char* vehicleComponentCategoryName(VehicleComponentCategory category) {
    switch (category) {
        case VehicleComponentCategory::Chassis: return "Chassis";
        case VehicleComponentCategory::Exterior: return "Exterior";
        case VehicleComponentCategory::Interior: return "Interior";
        case VehicleComponentCategory::Wheels: return "Wheels";
        case VehicleComponentCategory::Braking: return "Braking";
        case VehicleComponentCategory::Suspension: return "Suspension";
        case VehicleComponentCategory::Steering: return "Steering";
        case VehicleComponentCategory::Drivetrain: return "Drivetrain";
        case VehicleComponentCategory::Engine: return "Engine";
        case VehicleComponentCategory::Transmission: return "Transmission";
        case VehicleComponentCategory::Cooling: return "Cooling";
        case VehicleComponentCategory::FuelAir: return "FuelAir";
        case VehicleComponentCategory::Exhaust: return "Exhaust";
        case VehicleComponentCategory::Safety: return "Safety";
        case VehicleComponentCategory::Other: return "Other";
    }
    return "Other";
}

VehicleComponentCategory vehicleComponentCategoryFromName(
    const std::string& name) {
    const std::string key = normalized(name);
    if (key == "chassis" || key == "structure") return VehicleComponentCategory::Chassis;
    if (key == "exterior" || key == "body" || key == "bodywork") return VehicleComponentCategory::Exterior;
    if (key == "interior" || key == "cabin") return VehicleComponentCategory::Interior;
    if (key == "wheels" || key == "wheel" || key == "wheelsandtyres") return VehicleComponentCategory::Wheels;
    if (key == "braking" || key == "brakes" || key == "brakingsystem") return VehicleComponentCategory::Braking;
    if (key == "suspension") return VehicleComponentCategory::Suspension;
    if (key == "steering") return VehicleComponentCategory::Steering;
    if (key == "drivetrain" || key == "driveline") return VehicleComponentCategory::Drivetrain;
    if (key == "engine" || key == "mechanical") return VehicleComponentCategory::Engine;
    if (key == "transmission" || key == "gearbox") return VehicleComponentCategory::Transmission;
    if (key == "cooling" || key == "coolingsystem") return VehicleComponentCategory::Cooling;
    if (key == "fuelair" || key == "fuel" || key == "intake" || key == "air") return VehicleComponentCategory::FuelAir;
    if (key == "exhaust" || key == "exhaustsystem") return VehicleComponentCategory::Exhaust;
    if (key == "safety" || key == "restraints") return VehicleComponentCategory::Safety;
    return VehicleComponentCategory::Other;
}
