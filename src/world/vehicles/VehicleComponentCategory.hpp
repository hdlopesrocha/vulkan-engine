#pragma once

#include <string>

// Organisational category of one vehicle component. Categories group a
// vehicle into logical systems for hierarchy inspection, visibility filters
// and future extension; they do not impose a rigid vehicle layout.
enum class VehicleComponentCategory {
    Chassis = 0,
    Exterior,
    Interior,
    Wheels,
    Braking,
    Suspension,
    Steering,
    Drivetrain,
    Engine,
    Transmission,
    Cooling,
    FuelAir,
    Exhaust,
    Safety,
    Other
};

const char* vehicleComponentCategoryName(VehicleComponentCategory category);
VehicleComponentCategory vehicleComponentCategoryFromName(const std::string& name);
inline int vehicleComponentCategoryCount() {
    return static_cast<int>(VehicleComponentCategory::Other) + 1;
}
