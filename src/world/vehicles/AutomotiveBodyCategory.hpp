#pragma once

#include <string>

// Seven automotive body design architectures with independent category
// profiles, proportions and surface masks. Used by the analytic automotive
// body SDF, the parametric recipe and the built-in vehicle documents.
enum class AutomotiveBodyCategory {
    Hatchback = 0,
    Sedan,
    SportsCoupe,
    StationWagon,
    Suv,
    Pickup,
    Supercar,
    Count
};

const char* automotiveBodyCategoryName(AutomotiveBodyCategory category);
// Display category label used by the vehicle library ("Sports Coupé", ...).
const char* automotiveBodyCategoryLabel(AutomotiveBodyCategory category);
bool automotiveBodyCategoryFromName(const std::string& name,
                                    AutomotiveBodyCategory& out);
int automotiveBodyCategoryCount();
